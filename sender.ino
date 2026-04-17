#include <WiFi.h>
#include <WebServer.h>
#include <esp_now.h>

uint8_t receiverMAC[] = {0x3C, 0x0F, 0x02, 0xD7, 0xA5, 0x94};

const char* AP_SSID = "ESP32_Sender";
const char* AP_PASS = "12345678";

WebServer server(80);

typedef struct {
  char message[128];
  char mac_code[16];
} Message_t;

Message_t outgoing;

String computeMAC(const String& msg, const String& key) {
  uint32_t hash = 0;
  int keyLen = key.length();

  if (keyLen == 0) return "00000000";

  for (int i = 0; i < (int)msg.length(); i++) {
    uint8_t m = (uint8_t)msg[i];
    uint8_t k = (uint8_t)key[i % keyLen];
    hash += (uint32_t)(m ^ k) * (i + 1);
  }

  char buf[9];
  snprintf(buf, sizeof(buf), "%08X", hash);
  return String(buf);
}

void onDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  Serial.print("\r\n[ESP-NOW] Send Status: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "Success" : "Fail");
}

const char HTML_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>ESP32 MAC Sender</title>
  <style>
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: Arial, sans-serif;
      background: #0d1117;
      color: #c9d1d9;
      display: flex;
      justify-content: center;
      align-items: center;
      min-height: 100vh;
      padding: 20px;
    }
    .card {
      background: #161b22;
      border: 1px solid #30363d;
      border-radius: 12px;
      padding: 28px;
      width: 100%;
      max-width: 500px;
    }
    h1 {
      font-size: 24px;
      margin-bottom: 10px;
      color: #e6edf3;
    }
    p {
      color: #8b949e;
      margin-bottom: 20px;
      font-size: 14px;
    }
    label {
      display: block;
      margin-bottom: 8px;
      margin-top: 14px;
      font-size: 14px;
      color: #c9d1d9;
    }
    input, textarea {
      width: 100%;
      background: #0d1117;
      border: 1px solid #30363d;
      color: white;
      border-radius: 8px;
      padding: 12px;
      font-size: 14px;
      outline: none;
    }
    textarea {
      min-height: 100px;
      resize: vertical;
    }
    button {
      width: 100%;
      margin-top: 18px;
      padding: 14px;
      font-size: 16px;
      border: none;
      border-radius: 8px;
      background: #1f6feb;
      color: white;
      cursor: pointer;
    }
    #status {
      margin-top: 16px;
      padding: 12px;
      border-radius: 8px;
      display: none;
      font-size: 14px;
    }
    .ok {
      background: #0f2a1a;
      border: 1px solid #238636;
      color: #3fb950;
    }
    .fail {
      background: #2a0f0f;
      border: 1px solid #da3633;
      color: #f85149;
    }
    .info {
      background: #0d1b2a;
      border: 1px solid #1f6feb;
      color: #79c0ff;
    }
    .mono {
      font-family: monospace;
      color: #d2a8ff;
      word-break: break-all;
    }
  </style>
</head>
<body>
  <div class="card">
    <h1>ESP32 MAC Sender</h1>
    <p>Enter the message and secret key, then send to the receiver.</p>

    <label for="secret">Secret Key</label>
    <input id="secret" type="text" placeholder="Enter secret key" />

    <label for="msg">Message</label>
    <textarea id="msg" placeholder="Type your message here..."></textarea>

    <div style="margin-top:12px; font-size:13px;">
      Computed MAC: <span class="mono" id="mac_preview">-</span>
    </div>

    <button onclick="sendMsg()">Send Message</button>
    <div id="status"></div>
  </div>

  <script>
    function computeMAC(msg, key) {
      if (!key.length) return "00000000";
      let hash = 0;
      for (let i = 0; i < msg.length; i++) {
        hash += (msg.charCodeAt(i) ^ key.charCodeAt(i % key.length)) * (i + 1);
        hash = hash >>> 0;
      }
      return hash.toString(16).toUpperCase().padStart(8, '0');
    }

    function updatePreview() {
      const msg = document.getElementById('msg').value;
      const key = document.getElementById('secret').value;
      const mac = msg && key ? computeMAC(msg, key) : "-";
      document.getElementById('mac_preview').textContent = mac;
    }

    document.getElementById('msg').addEventListener('input', updatePreview);
    document.getElementById('secret').addEventListener('input', updatePreview);

    async function sendMsg() {
      const msg = document.getElementById('msg').value.trim();
      const key = document.getElementById('secret').value.trim();
      const status = document.getElementById('status');

      if (!msg) {
        status.className = 'fail';
        status.style.display = 'block';
        status.textContent = 'Enter a message';
        return;
      }

      if (!key) {
        status.className = 'fail';
        status.style.display = 'block';
        status.textContent = 'Enter a secret key';
        return;
      }

      status.className = 'info';
      status.style.display = 'block';
      status.textContent = 'Sending...';

      try {
        const resp = await fetch('/send?msg=' + encodeURIComponent(msg) + '&key=' + encodeURIComponent(key));
        const txt = await resp.text();
        status.className = 'ok';
        status.textContent = txt;
      } catch (e) {
        status.className = 'fail';
        status.textContent = 'Error: ' + e.message;
      }
    }
  </script>
</body>
</html>
)rawliteral";

void handleRoot() {
  server.send(200, "text/html", HTML_PAGE);
}

void handleSend() {
  if (!server.hasArg("msg") || !server.hasArg("key")) {
    server.send(400, "text/plain", "Missing msg or key");
    return;
  }

  String msg = server.arg("msg");
  String key = server.arg("key");

  if (msg.length() > 127) msg = msg.substring(0, 127);
  if (key.length() == 0) {
    server.send(400, "text/plain", "Secret key cannot be empty");
    return;
  }

  String mac = computeMAC(msg, key);

  msg.toCharArray(outgoing.message, 128);
  mac.toCharArray(outgoing.mac_code, 16);

  esp_now_send(receiverMAC, (uint8_t*)&outgoing, sizeof(outgoing));

  Serial.println("================================");
  Serial.println("[WEB] Message: " + msg);
  Serial.println("[WEB] Key    : " + key);
  Serial.println("[WEB] MAC    : " + mac);
  Serial.println("================================");

  server.send(200, "text/plain", "Sent! MAC: " + mac);
}

void setup() {
  Serial.begin(115200);

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASS);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW Init Failed");
    return;
  }

  esp_now_register_send_cb((esp_now_send_cb_t)onDataSent);

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, receiverMAC, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);

  server.on("/", handleRoot);
  server.on("/send", handleSend);
  server.begin();

  Serial.println("Sender Ready. Access via http://192.168.4.1");
}

void loop() {
  server.handleClient();
}