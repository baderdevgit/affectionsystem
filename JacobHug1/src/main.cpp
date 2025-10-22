#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>
#include "SPIFFS.h"

// === Pin definitions ===
#define IR_PIN 27
#define RELAY1_PIN 14
#define RELAY2_PIN 13

// === Wi-Fi Access Point settings ===
const char* ssid = "AffectionHub";
const char* password = "12345678";

// === Game state variables ===
int hugCount = 0;
int affectionStacks = 0;
float stamina = 1000.0f;
bool irActive = false;

// === Hotdog Buff ===
bool hotdogActive = false;
unsigned long hotdogStart = 0;

// === Timers ===
unsigned long lastTick = 0;
unsigned long lastBroadcast = 0;

// === Web server and WebSocket ===
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

// === HTML ===
String htmlPage = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>Status Panel</title>
<style>
body {
  display:flex;
  flex-direction:column;
  align-items:center;
  justify-content:center;
  min-height:100vh;
  background:#f5f5f5;
  margin:0;
  font-family:Arial, sans-serif;
  gap:20px;
}
.top-section { display:flex; flex-direction:column; align-items:center; gap:15px; }
.square-row { display:flex; align-items:flex-end; gap:20px; }

.square-wrapper {
  position:relative;
  height:120px;
  width:120px;
  aspect-ratio:1/1;
  border:2px solid #000;
  cursor:pointer;
  transition:filter .2s ease;
  z-index:1;
  overflow: visible;
}
.square-wrapper:hover img { filter:brightness(80%); }
.square-wrapper img { width:100%; height:100%; object-fit:cover; }

.counter {
  position:absolute; bottom:5px; right:10px; font-size:36px; font-weight:bold;
  color:white; -webkit-text-stroke:1px black; text-shadow:0 0 4px rgba(0,0,0,.6);
}
.hug-text {
  position:absolute; top:100%; left:50%; transform:translateX(-50%);
  margin-top:4px; font-size:16px; font-weight:bold; color:#333; width: 100px; margin-left: 17px;
}

/* === Tooltip === */
.tooltip {
  position:absolute;
  bottom:110%;
  left:50%;
  transform:translateX(-50%) translateY(4px);
  background:rgba(0,0,0,0.85);
  color:white;
  padding:6px 10px;
  border-radius:6px;
  font-size:14px;
  white-space:nowrap;
  opacity:0;
  pointer-events:none;
  z-index:10;
  transition:opacity 0.2s ease, transform 0.2s ease;
}
.square-wrapper:hover .tooltip,
.ability-square:hover .tooltip {
  opacity:1;
  transform:translateX(-50%) translateY(-4px); overflow: visible;
}

.abilities { display:flex; justify-content:center; gap:15px; }
.ability-square {
  position:relative;
  width:90px;
  aspect-ratio:1/1;
  border:2px solid #000;
  background:#eaeaea;
  display:flex;
  justify-content:center;
  align-items:center;
  cursor:pointer;
  z-index:1;
}
.ability-square img {
  width:100%;
  height:100%;
  object-fit:cover;
  transition:filter .2s ease;
}
.ability-square:hover img { filter:brightness(80%); }
.ability-label {
  position:absolute; bottom:5px; right:8px; font-weight:bold; font-size:20px; color:white; -webkit-text-stroke:.5px black;
}

/* === Progress bar === */
.bar {
  height:20px; width:600px; border:2px solid #000; background:#ccc; position:relative; overflow:hidden; margin-top: 10px;
}
.bar-fill {
  position:absolute; left:0; top:0; height:100%; background:green; transition:width .2s linear;
}
.bar-text {
  position:absolute; inset:0; display:flex; justify-content:center; align-items:center;
  font-weight:bold; color:white; -webkit-text-stroke:.5px black;
}

/* === Hotdog UI === */
.hotdog-container {
  width:600px;
  display:flex;
  justify-content:flex-end;
  align-items:center;
}
#hotdogSquare {
  position:relative;
  width:60px;
  height:60px;
  border:2px solid #000;
  background:#eaeaea;
  display:none;
  justify-content:center;
  align-items:center;
}
#hotdogSquare img { width:100%; height:100%; object-fit:cover; }
#hotdogTimer {
  position:absolute;
  bottom:2px; right:5px;
  font-weight:bold; font-size:14px; color:white;
  -webkit-text-stroke:.5px black; text-shadow:0 0 3px rgba(0,0,0,.6);
}

/* === Hearts and Sparkles === */
.poof { position:absolute; left:0; top:0; width:100%; height:100%; pointer-events:none; }
.poof span {
  position:absolute; font-size:18px; opacity:0;
  animation:floatUp 1000ms ease-out forwards;
  filter:drop-shadow(0 0 4px rgba(255,90,130,0.8));
}
.poof span.heart { color:#ff4d88; }
.poof span.sparkle { color:#ffd166; }

@keyframes floatUp {
  0%{transform:translate(0,0)scale(1);opacity:0;}
  10%{opacity:1;}
  50%{transform:translate(var(--x),var(--y))scale(1.2);opacity:1;}
  100%{transform:translate(calc(var(--x)),calc(var(--y) - 30px))scale(0.9);opacity:0;}
}
</style>
</head>
<body>

<div class="top-section">
  <div class="square-row">
    <!-- === Main Hug Square === -->
    <div class="square-wrapper" id="square">
      <img src="/hug.png" alt="Main Square" />
      <div class="tooltip">Affection Energy</div>
      <div class="counter" id="asCounter">0</div>
      <div class="hug-text" id="hugText">(0/3 hugs)</div>
      <div class="poof" id="poof"></div>
    </div>

    <!-- === Abilities === -->
    <div class="abilities">
      <div class="ability-square">
        <img src="/q.png" alt="Q Ability" />
        <div class="tooltip">Balcony Smoke Break</div>
        <div class="ability-label">Q</div>
      </div>
      <div class="ability-square">
        <img src="/w.png" alt="W Ability" />
        <div class="tooltip">Circle K Run</div>
        <div class="ability-label">W</div>
      </div>
      <div class="ability-square">
        <img src="/e.png" alt="E Ability" />
        <div class="tooltip">Talking in an Italian Accent for 2 min</div>
        <div class="ability-label">E</div>
      </div>
      <div class="ability-square">
        <img src="/r.png" alt="R Ability" />
        <div class="tooltip">Platonic Jork</div>
        <div class="ability-label">R</div>
      </div>
    </div>
  </div>

  <!-- === Stamina Bar === -->
  <div class="bar stamina">
    <div class="bar-fill" id="barFill"></div>
    <div class="bar-text" id="barText">1000/1000</div>
  </div>

  <!-- === Hotdog Buff === -->
  <div class="hotdog-container">
    <div id="hotdogSquare">
      <img src="/hotdog.png" alt="Hotdog Buff" />
      <div id="hotdogTimer">10</div>
    </div>
  </div>
</div>

<script>
let socket = new WebSocket(`ws://${window.location.host}/ws`);
let lastAffection = 0;
let hotdogUiActive = false;

// === Hearts ===
function burstHearts() {
  const poof = document.getElementById("poof");
  const N = 14;
  for (let i = 0; i < N; i++) {
    const span = document.createElement("span");
    const isHeart = i % 2 === 0;
    span.textContent = isHeart ? "♥" : "✨";
    span.className = isHeart ? "heart" : "sparkle";
    span.style.left = "50%";
    span.style.top  = "50%";
    span.style.transform = "translate(-50%, -50%)";
    span.style.setProperty("--x", (Math.random() - 0.5) * 80 + "px");
    span.style.setProperty("--y", (-20 - Math.random() * 50) + "px");
    poof.appendChild(span);
    setTimeout(() => span.remove(), 1000);
  }
}

// === WebSocket ===
socket.onmessage = (event) => {
  const data = JSON.parse(event.data);
  document.getElementById("asCounter").textContent = data.affection;
  document.getElementById("hugText").textContent = `(${data.hugs}/3 hugs)`;
  document.getElementById("barFill").style.width = (data.stamina / 10) + "%";
  document.getElementById("barText").textContent = `${data.stamina}/1000`;

  if (data.affection > lastAffection) burstHearts();
  lastAffection = data.affection;

  const hotdog = document.getElementById("hotdogSquare");
  const timer = document.getElementById("hotdogTimer");
  if (data.hotdog) {
    hotdog.style.display = "flex";
    timer.textContent = data.time;
    hotdogUiActive = true;
  } else if (hotdogUiActive) {
    hotdog.style.display = "none";
    hotdogUiActive = false;
  }
};
</script>
</body>
</html>
)rawliteral";

// === Broadcast Game State ===
void broadcastState() {
  int timeLeft = 0;
  if (hotdogActive) {
    unsigned long elapsed = (millis() - hotdogStart) / 1000;
    timeLeft = 10 - elapsed;
    if (timeLeft <= 0) {
      hotdogActive = false;
      timeLeft = 0;
      digitalWrite(RELAY1_PIN, LOW);
      digitalWrite(RELAY2_PIN, LOW);
      Serial.println("🌭 Hotdog buff ended — relays off.");
    }
  }

  String json = "{";
  json += "\"hugs\":" + String(hugCount) + ",";
  json += "\"affection\":" + String(affectionStacks) + ",";
  json += "\"stamina\":" + String((int)stamina) + ",";
  json += "\"hotdog\":" + String(hotdogActive ? "true" : "false") + ",";
  json += "\"time\":" + String(timeLeft);
  json += "}";
  ws.textAll(json);
}

void setup() {
  Serial.begin(115200);
  pinMode(IR_PIN, INPUT_PULLUP);

  pinMode(RELAY1_PIN, OUTPUT);
  pinMode(RELAY2_PIN, OUTPUT);
  digitalWrite(RELAY1_PIN, LOW);
  digitalWrite(RELAY2_PIN, LOW);

  if (!SPIFFS.begin(true)) {
    Serial.println("❌ SPIFFS Mount Failed");
    return;
  }

  WiFi.softAP(ssid, password);
  Serial.println("Access Point started!");
  Serial.println(WiFi.softAPIP());

  ws.onEvent([](AsyncWebSocket*, AsyncWebSocketClient*, AwsEventType, void*, uint8_t*, size_t){});
  server.addHandler(&ws);
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){ request->send(200, "text/html", htmlPage); });
  server.serveStatic("/", SPIFFS, "/");
  server.begin();
}

void loop() {
  ws.cleanupClients();
  unsigned long now = millis();

  if (now - lastTick >= 33) {
    float dt = (now - lastTick) / 1000.0f;
    lastTick = now;

    int sensorValue = digitalRead(IR_PIN);
    bool detected = (sensorValue == LOW);

    if (detected && !irActive && stamina >= 99.0f) {
      hugCount++;
      if (hugCount >= 3) { hugCount = 0; affectionStacks++; }
      Serial.println("💖 Hug registered");
    } else if (detected && !irActive && stamina < 99.0f) {
      Serial.println("⛔ Not enough stamina for hug.");
    }
    irActive = detected;

    if (detected) stamina -= 179.0f * dt;
    else stamina += 33.0f * dt;
    stamina = constrain(stamina, 0, 1000);

    if (stamina <= 0 && !hotdogActive) {
      hotdogActive = true;
      hotdogStart = now;
      Serial.println("🌭 Hotdog buff activated!");
      digitalWrite(RELAY1_PIN, HIGH);
      digitalWrite(RELAY2_PIN, HIGH);
    }

    if (hotdogActive) {
      unsigned long elapsed = now - hotdogStart;
      if (elapsed >= 10000) {
        hotdogActive = false;
        digitalWrite(RELAY1_PIN, LOW);
        digitalWrite(RELAY2_PIN, LOW);
        Serial.println("🌭 Hotdog buff ended — relays off.");
      }
    }
  }

  if (now - lastBroadcast >= 200) {
    lastBroadcast = now;
    broadcastState();
  }
}
