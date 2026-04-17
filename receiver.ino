#include <esp_now.h>
#include <WiFi.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_W   128
#define SCREEN_H    64
#define OLED_RESET  -1   
#define OLED_ADDR  0x3C

const String SECRET_KEY = "MySecretKey123";

#define LED_PIN  2  

Adafruit_SSD1306 display(SCREEN_W, SCREEN_H, &Wire, OLED_RESET);

typedef struct {
  char message[128];
  char mac_code[16];
} Message_t;

String computeMAC(const String& msg, const String& key) {
  uint32_t hash = 0;
  int keyLen = key.length();
  for (int i = 0; i < (int)msg.length(); i++) {
    uint8_t m = (uint8_t)msg[i];
    uint8_t k = (uint8_t)key[i % keyLen];
    hash += (uint32_t)(m ^ k) * (i + 1);
  }
  char buf[9];
  snprintf(buf, sizeof(buf), "%08X", hash);
  return String(buf);
}

void printWrapped(const char* label, const String& val, int& y, int lineH = 9) {
  display.setCursor(0, y);
  display.print(label);
  y += lineH;
  int maxChars = 21;
  for (int i = 0; i < (int)val.length(); i += maxChars) {
    display.setCursor(4, y);
    display.print(val.substring(i, i + maxChars));
    y += lineH;
    if (y > SCREEN_H - lineH) break; 
  }
}

void showOnOLED(const String& msg,
                const String& rxMAC,
                const String& calcMAC,
                bool authentic) {

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  int y = 0;

  display.fillRect(0, 0, SCREEN_W, 10, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setCursor(14, 1);
  display.print("MAC VERIFIER v1.0");
  display.setTextColor(SSD1306_WHITE);
  y = 12;

  display.setCursor(0, y);
  display.print("MSG:");
  display.print(msg.substring(0, 17));
  y += 9;

  display.setCursor(0, y);
  display.print("RX :");
  display.print(rxMAC);
  y += 9;

  display.setCursor(0, y);
  display.print("CAL:");
  display.print(calcMAC);
  y += 9;

  display.drawLine(0, y, SCREEN_W, y, SSD1306_WHITE);
  y += 3;

  display.setTextSize(2);
  if (authentic) {
    display.setCursor(6, y);
    display.print("AUTHENTIC");
  } else {
    display.setCursor(10, y);
    display.print("TAMPERED!");
  }

  display.display();
}

void onDataReceived(const esp_now_recv_info_t* info, const uint8_t* data, int len) {

  if (len != sizeof(Message_t)) {
    Serial.printf("[RX] Bad packet size %d (expected %d)\n",
                  len, sizeof(Message_t));
    return;
  }

  Message_t incoming;
  memcpy(&incoming, data, sizeof(incoming));

  incoming.message[127] = '\0';
  incoming.mac_code[15] = '\0';

  String msg     = String(incoming.message);
  String rxMAC   = String(incoming.mac_code);
  String calcMAC = computeMAC(msg, SECRET_KEY);

  bool authentic = (rxMAC == calcMAC);

  Serial.println("==============================");
  Serial.printf("[RX] Message   : %s\n", msg.c_str());
  Serial.printf("[RX] Rcvd MAC  : %s\n", rxMAC.c_str());
  Serial.printf("[RX] Calc MAC  : %s\n", calcMAC.c_str());
  Serial.printf("[RX] Result    : %s\n", authentic ? "AUTHENTIC ✓" : "TAMPERED ✗");
  Serial.println("==============================");


  if (authentic) {
    for (int i = 0; i < 3; i++) {
      digitalWrite(LED_PIN, HIGH); delay(100);
      digitalWrite(LED_PIN, LOW);  delay(100);
    }
  } else {
    digitalWrite(LED_PIN, HIGH); delay(800);
    digitalWrite(LED_PIN, LOW);
  }


  showOnOLED(msg, rxMAC, calcMAC, authentic);
}


void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

 
  Wire.begin(8, 9);  
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("[OLED] Init failed — check wiring & I2C address");
    while (true) delay(1000);
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("MAC Receiver Ready");
  display.println("Waiting for data...");
  display.display();

 
  WiFi.mode(WIFI_STA);
  Serial.printf("[WiFi] Receiver MAC: %s\n", WiFi.macAddress().c_str());

  if (esp_now_init() != ESP_OK) {
    Serial.println("[ESP-NOW] Init failed — halting");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onDataReceived);

  Serial.println("[ESP-NOW] Receiver ready — waiting for messages");
}

void loop() {
  
  delay(10);
}