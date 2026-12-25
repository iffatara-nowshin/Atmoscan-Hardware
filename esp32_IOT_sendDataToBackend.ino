#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <DHT.h>
#include <U8g2lib.h>
#include <MQ135.h>

// ---------------- PINS ----------------
#define DHTPIN 4
#define DHTTYPE DHT11

#define MQ135_PIN 34
#define BUZZER_PIN 5
#define RELAY_PIN 23

// ---------------- WIFI ----------------
const char* ssid = "nowshin";
const char* password = "20005***";

// ---------------- API ----------------
const char* apiUrl = "https://atmoscan-1ly5.vercel.app/api/air-quality";

// ---------------- DEVICES ----------------
DHT dht(DHTPIN, DHTTYPE);
MQ135 mq135_sensor(MQ135_PIN);
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0);

// ---------------- TIMER ----------------
unsigned long lastUpload = 0;
const unsigned long uploadInterval = 5000;

// ---------------- WIFI CONNECT ----------------
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true, true);
  delay(1000);

  WiFi.begin(ssid, password);

  Serial.print("Connecting WiFi");

  int count = 0;
  while (WiFi.status() != WL_CONNECTED && count < 30) {
    delay(500);
    Serial.print(".");
    count++;
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi Connected");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("WiFi FAILED");
  }
}

// ---------------- SEND DATA ----------------
void sendData(float t, float h, float ppm) {
  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  if (!http.begin(client, apiUrl)) return;

  http.addHeader("Content-Type", "application/json");

  String json =
    "{"
    "\"aqi\":" + String(ppm) + ","
    "\"co2\":" + String(ppm) + ","
    "\"co\":" + String(ppm / 10.0, 2) + ","
    "\"temperature\":" + String(t, 1) + ","
    "\"humidity\":" + String(h, 1) +
    "}";

  int code = http.POST(json);
  Serial.print("HTTP: ");
  Serial.println(code);

  http.end();
}

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);

  dht.begin();

  Wire.begin(21, 22);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RELAY_PIN, OUTPUT);

  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(RELAY_PIN, LOW);

  // IMPORTANT FIX FOR MQ135 ON ESP32
  analogSetPinAttenuation(MQ135_PIN, ADC_11db);

  u8g2.begin();

  connectWiFi();
}

// ---------------- LOOP ----------------
void loop() {

  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) return;

  // ---------------- MQ135 VALUES ----------------
  float rzero = mq135_sensor.getRZero();
  float correctedRZero = mq135_sensor.getCorrectedRZero(t, h);
  float resistance = mq135_sensor.getResistance();
  float ppm = mq135_sensor.getPPM();
  float correctedPPM = mq135_sensor.getCorrectedPPM(t, h);

  int raw = analogRead(MQ135_PIN);

  // ---------------- ALARM ----------------
  bool danger = correctedPPM > 20000;

  digitalWrite(BUZZER_PIN, danger ? HIGH : LOW);
  digitalWrite(RELAY_PIN, danger ? HIGH : LOW);

  // ---------------- SERIAL ----------------
  Serial.print("T: "); Serial.print(t);
  Serial.print(" H: "); Serial.print(h);
  Serial.print(" RAW: "); Serial.print(raw);
  Serial.print(" PPM: "); Serial.println(correctedPPM);

  // ---------------- OLED FULL VIEW (PAGE STYLE) ----------------
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);

  u8g2.setCursor(0, 10);
  u8g2.print("T:"); u8g2.print(t);
  u8g2.print(" H:"); u8g2.print(h);

  u8g2.setCursor(0, 22);
  u8g2.print("RAW:"); u8g2.print(raw);

  u8g2.setCursor(0, 34);
  u8g2.print("PPM:"); u8g2.print(correctedPPM);

  u8g2.setCursor(0, 46);
  u8g2.print("RZ:"); u8g2.print(correctedRZero);

  u8g2.setCursor(0, 58);
  u8g2.print(danger ? "!!! DANGER !!!" : "AIR OK");

  u8g2.sendBuffer();

  // ---------------- WIFI ----------------
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.reconnect();
  }

  // ---------------- UPLOAD ----------------
  if (millis() - lastUpload > uploadInterval) {
    lastUpload = millis();
    sendData(t, h, correctedPPM);
  }

  delay(1000);
}