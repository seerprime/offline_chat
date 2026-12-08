#include <WiFi.h>
#include <WebServer.h>
#include <SPI.h>
#include <LoRa.h>

// =====================================================
// ESP32-S3 — Web Chat <-> LoRa  (DEVICE 2)
// =====================================================
// Pin map (RA-02 -> ESP32-S3):
//   VCC   -> 3V3
//   GND   -> GND
//   SCK   -> GPIO 12
//   MISO  -> GPIO 13
//   MOSI  -> GPIO 11
//   NSS   -> GPIO 10
//   RESET -> GPIO 6
//   DIO0  -> GPIO 7
// =====================================================

const char* AP_SSID = "LoRa-Chat-2";
const char* AP_PASS = "12345678";

WebServer server(80);

#define LORA_SCK   12
#define LORA_MISO  13
#define LORA_MOSI  11
#define LORA_CS    10
#define LORA_RST   6
#define LORA_DIO0  7
#define LORA_FREQ  433E6

String lastReceived = "";
unsigned long messageID = 0;

const char MAIN_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>LoRa Chat</title>
<style>
body { margin:0; background:#111; color:white; font-family:Arial, sans-serif; }
.container { max-width:600px; margin:auto; padding:20px; }
h1 { text-align:center; }
.status { text-align:center; color:#00ff88; margin-bottom:15px; }
.chat { height:400px; overflow-y:auto; border:1px solid #444; border-radius:12px; padding:12px; background:#181818; }
.msg { padding:10px; margin:8px 0; border-radius:10px; max-width:80%; }
.sent { background:#075e54; margin-left:auto; }
.received { background:#333; margin-right:auto; }
.inputArea { display:flex; gap:8px; margin-top:12px; }
input { flex:1; padding:14px; border-radius:10px; border:none; font-size:16px; }
button { padding:14px 18px; border:none; border-radius:10px; background:#00aa66; color:white; font-weight:bold; }
</style>
</head>
<body>
<div class="container">
<h1>LoRa Chat</h1>
<div class="status" id="status">Connected to ESP32-S3</div>
<div class="chat" id="chat"></div>
<div class="inputArea">
<input id="message" placeholder="Type message..." maxlength="120" onkeydown="if(event.key==='Enter') sendMessage();">
<button onclick="sendMessage()">SEND</button>
</div>
</div>
<script>
let previousReceived = "";
function addMessage(text, type) {
  let chat = document.getElementById("chat");
  let div = document.createElement("div");
  div.className = "msg " + type;
  div.innerText = text;
  chat.appendChild(div);
  chat.scrollTop = chat.scrollHeight;
}
function sendMessage() {
  let input = document.getElementById("message");
  let message = input.value.trim();
  if (message.length === 0) return;
  fetch("/send?msg=" + encodeURIComponent(message))
    .then(r => r.text())
    .then(result => {
      if (result === "OK") { addMessage(message, "sent"); input.value = ""; }
    });
}
function checkMessages() {
  fetch("/receive")
    .then(r => r.text())
    .then(message => {
      if (message.length > 0 && message !== previousReceived) {
        addMessage(message, "received");
        previousReceived = message;
      }
    });
}
setInterval(checkMessages, 500);
</script>
</body>
</html>
)rawliteral";

void sendLoRaMessage(String message) {
  Serial.println();
  Serial.print("Sending: ");
  Serial.println(message);

  LoRa.beginPacket();
  LoRa.print("MSG|");
  LoRa.print(messageID++);
  LoRa.print("|");
  LoRa.print(message);
  LoRa.endPacket();

  Serial.println("Message transmitted.");
}

void handleSend() {
  if (!server.hasArg("msg")) {
    server.send(400, "text/plain", "NO MESSAGE");
    return;
  }
  String message = server.arg("msg");
  if (message.length() == 0) {
    server.send(400, "text/plain", "EMPTY");
    return;
  }
  if (message.length() > 120) message = message.substring(0, 120);

  sendLoRaMessage(message);
  server.send(200, "text/plain", "OK");
}

void handleReceive() {
  server.send(200, "text/plain", lastReceived);
  lastReceived = "";
}

void handleRoot() {
  server.send_P(200, "text/html", MAIN_PAGE);
}

void checkLoRa() {
  int packetSize = LoRa.parsePacket();
  if (packetSize) {
    String packet = "";
    while (LoRa.available()) packet += (char)LoRa.read();

    Serial.print("Received: ");
    Serial.println(packet);
    Serial.print("RSSI: ");
    Serial.println(LoRa.packetRssi());

    if (packet.startsWith("MSG|")) {
      int first = packet.indexOf('|');
      int second = packet.indexOf('|', first + 1);
      if (second > 0) {
        String message = packet.substring(second + 1);
        lastReceived = message;
        Serial.print("Message = ");
        Serial.println(message);
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("==========================");
  Serial.println("LoRa Chat - DEVICE 2");
  Serial.println("==========================");

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);

  Serial.println("WiFi AP started.");
  Serial.print("SSID: "); Serial.println(AP_SSID);
  Serial.print("Password: "); Serial.println(AP_PASS);
  Serial.print("Open browser at: "); Serial.println(WiFi.softAPIP());

  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);
  LoRa.setPins(LORA_CS, LORA_RST, LORA_DIO0);

  Serial.println("Starting LoRa...");

  if (!LoRa.begin(LORA_FREQ)) {
    Serial.println("LoRa FAILED!");
    while (true) delay(1000);
  }

  LoRa.setTxPower(17);
  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125E3);
  LoRa.setCodingRate4(5);
  LoRa.enableCrc();

  Serial.println("LoRa OK.");

  server.on("/", handleRoot);
  server.on("/send", handleSend);
  server.on("/receive", handleReceive);
  server.begin();

  Serial.println("Web server started.");
  Serial.print("Connect to Wi-Fi 'LoRa-Chat-2' then open: http://");
  Serial.println(WiFi.softAPIP());
}

void loop() {
  server.handleClient();
  checkLoRa();
  delay(2);
}
