#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>

// === Pin definitions ===
#define IR_PIN 27

// === Wi-Fi Access Point settings ===
const char* ssid = "AffectionHub";
const char* password = "hugtime";

// === Game state variables ===
int hugCount = 0;           // 0–3 hugs
int affectionStacks = 0;    // main counter
int stamina = 1000;         // 0–1000 stamina
bool irActive = false;

// === Timers ===
unsigned long lastUpdate = 0;

// === Web server and WebSocket ===
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

String htmlPage = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>Status Panel</title>
<style>
body {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  min-height: 100vh;
  background-color: #f5f5f5;
  margin: 0;
  font-family: Arial, sans-serif;
  gap: 20px;
}
.top-section { display: flex; align-items: flex-end; gap: 20px; position: relative; }
.square-wrapper { position: relative; width: 120px; aspect-ratio: 1 / 1; border: 2px solid #000; overflow: hidden; cursor: pointer; transition: filter 0.2s ease; }
.square-wrapper:hover img { filter: brightness(80%); }
.square-wrapper img { width: 100%; height: 100%; object-fit: cover; }
.counter { position: absolute; bottom: 5px; right: 10px; font-size: 36px; font-weight: bold; color: white; -webkit-text-stroke: 1px black; text-shadow: 0 0 4px rgba(0, 0, 0, 0.6); pointer-events: none; z-index: 5; }
.hug-text { position: absolute; top: 100%; left: 50%; transform: translateX(-50%); margin-top: 4px; font-size: 16px; font-weight: bold; color: #333; pointer-events: none; }
.poof { position: absolute; top: 50%; left: 50%; pointer-events: none; transform: translate(-50%, -50%); overflow: visible; }
.poof span { position: absolute; font-size: 18px; opacity: 0; animation: floatUp 1s ease-out forwards; }
@keyframes floatUp {
  0% { transform: translate(0, 0) scale(1); opacity: 1; }
  50% { transform: translate(var(--x), var(--y)) scale(1.3); opacity: 1; }
  100% { transform: translate(var(--x), calc(var(--y) - 30px)) scale(0.8); opacity: 0; }
}
.abilities { display: flex; justify-content: center; gap: 15px; align-items: flex-end; }
.ability-square { position: relative; width: 90px; aspect-ratio: 1 / 1; border: 2px solid #000; background-color: #eaeaea; display: flex; justify-content: center; align-items: center; }
.ability-label { position: absolute; bottom: 5px; right: 8px; font-weight: bold; font-size: 20px; pointer-events: none; }
.bar { height: 20px; width: 600px; border: 2px solid #000; background-color: #ccc; position: relative; overflow: hidden; }
.bar-fill { position: absolute; left: 0; top: 0; height: 100%; background-color: green; transition: width 0.2s linear; z-index: 1; }
.bar-text { position: absolute; width: 100%; height: 100%; display: flex; justify-content: center; align-items: center; font-weight: bold; color: white; -webkit-text-stroke: 0.5px black; text-shadow: 0 0 3px rgba(0, 0, 0, 0.6); pointer-events: none; z-index: 2; }
.tooltip { position: fixed; background: rgba(0, 0, 0, 1); color: white; padding: 10px 14px; border-radius: 6px; pointer-events: none; opacity: 0; transition: opacity 0.15s ease; font-size: 14px; max-width: 220px; z-index: 100; }
.tooltip-header { font-weight: bold; font-size: 16px; margin-bottom: 4px; }
</style>
</head>
<body>
<div id="tooltip" class="tooltip"></div>
<div class="top-section">
  <div class="square-wrapper" id="square" data-header="Affection Stacks" data-desc="Used to cast affection skills.<br>(Every 3 hugs grants 1 AS)">
    <img src="https://i.imgur.com/ZHAgz7G.png" alt="Main Square" />
    <div class="counter" id="asCounter">0</div>
    <div class="hug-text" id="hugText">(0/3 hugs)</div>
  </div>
  <div class="abilities">
    <div class="ability-square"><div class="ability-label">Q</div></div>
    <div class="ability-square"><div class="ability-label">W</div></div>
    <div class="ability-square"><div class="ability-label">E</div></div>
    <div class="ability-square"><div class="ability-label">R</div></div>
  </div>
</div>
<div class="bar stamina">
  <div class="bar-fill" id="barFill"></div>
  <div class="bar-text" id="barText">1000/1000</div>
</div>
<script>
let socket = new WebSocket(`ws://${window.location.host}/ws`);
socket.onmessage = (event) => {
  const data = JSON.parse(event.data);
  document.getElementById("asCounter").textContent = data.affection;
  document.getElementById("hugText").textContent = `(${data.hugs}/3 hugs)`;
  document.getElementById("barFill").style.width = (data.stamina / 10) + "%";
  document.getElementById("barText").textContent = `${data.stamina}/1000`;
};
</script>
</body>
</html>
)rawliteral";

// Send updates to all clients
void broadcastState() {
  String json = "{\"hugs\":" + String(hugCount) +
                ",\"affection\":" + String(affectionStacks) +
                ",\"stamina\":" + String(stamina) + "}";
  ws.textAll(json);
}

void setup() {
  pinMode(IR_PIN, INPUT);
  Serial.begin(115200);

  // Start Access Point
  WiFi.softAP(ssid, password);
  Serial.println("Access Point started!");
  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());

  // WebSocket handler
  ws.onEvent([](AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type, void *arg, uint8_t *data, size_t len) {});
  server.addHandler(&ws);

  // Serve HTML
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(200, "text/html", htmlPage);
  });

  server.begin();
}

void loop() {
  ws.cleanupClients();

  unsigned long now = millis();
  if (now - lastUpdate >= 1000 / 30) { // ~30fps logic tick
    lastUpdate = now;

    int sensorValue = digitalRead(IR_PIN);
    bool detected = (sensorValue == LOW); // adjust if needed

    if (detected && !irActive) {
      irActive = true;
      hugCount++;
      if (hugCount >= 3) {
        hugCount = 0;
        affectionStacks++;
      }
    } else if (!detected && irActive) {
      irActive = false;
    }

    // Update stamina
    if (detected) {
      stamina -= 33.0 / 30.0;
    } else {
      stamina += 3.0 / 30.0;
    }
    stamina = constrain(stamina, 0, 1000);

    broadcastState();
  }
}
