/*
  CHALLENGE Level 1 - Sistem Kontrol Jarak Jauh (Node-RED + EMQX + Wokwi)
  - Membaca DHT22 dan publish suhu tiap 5 detik
  - Subscribe perintah LED ("ON"/"OFF") dan mengendalikan LED di GPIO 2
  - Publish status LED sebagai feedback
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

// ====== KONFIGURASI ======
const char* WIFI_SSID     = "Wokwi-GUEST";  // WiFi bawaan Wokwi
const char* WIFI_PASSWORD = "";
const char* MQTT_SERVER   = "broker.emqx.io";
const int   MQTT_PORT     = 1883;
const char* NIM           = "2410020174";   // ganti jika NIM yang diminta berbeda

#define DHTPIN   15      // pin DATA DHT22
#define DHTTYPE  DHT22
#define LED_PIN  2       // LED di GPIO 2

const unsigned long INTERVAL_KIRIM = 5000;  // kirim suhu tiap 5 detik
// =========================

char TOPIC_SUHU[64];
char TOPIC_LED[64];
char TOPIC_STATUS_LED[64];

DHT dht(DHTPIN, DHTTYPE);
WiFiClient espClient;
PubSubClient mqtt(espClient);

String clientId;
bool ledOn = false;
unsigned long lastSend = 0;
unsigned long lastReconnect = 0;

void setupWiFi() {
  Serial.print("Menghubungkan ke WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD, 6);  // channel 6 untuk Wokwi-GUEST
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.print("\nWiFi terhubung, IP: ");
  Serial.println(WiFi.localIP());
}

void publishStatusLed() {
  const char* status = ledOn ? "ON" : "OFF";
  mqtt.publish(TOPIC_STATUS_LED, status);
  Serial.printf("Publish status LED: %s -> %s\n", TOPIC_STATUS_LED, status);
}

// Dipanggil setiap ada pesan pada topik yang di-subscribe
void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();
  Serial.printf("Pesan masuk [%s]: %s\n", topic, message.c_str());

  if (String(topic) == TOPIC_LED) {
    if (message == "ON") {
      digitalWrite(LED_PIN, HIGH);
      ledOn = true;
    } else if (message == "OFF") {
      digitalWrite(LED_PIN, LOW);
      ledOn = false;
    } else {
      Serial.println("Perintah LED tidak dikenal, diabaikan");
      return;
    }
    publishStatusLed();  // feedback ke dashboard
  }
}

void connectMQTT() {
  Serial.printf("Menghubungkan ke broker %s ... ", MQTT_SERVER);
  if (mqtt.connect(clientId.c_str())) {
    Serial.println("berhasil");
    mqtt.subscribe(TOPIC_LED);
    Serial.printf("Subscribe: %s\n", TOPIC_LED);
    publishStatusLed();  // sinkronkan status setiap kali (re)connect
  } else {
    Serial.printf("gagal, state=%d (coba lagi 5 detik)\n", mqtt.state());
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  dht.begin();

  snprintf(TOPIC_SUHU, sizeof(TOPIC_SUHU), "iot/%s/sensor/suhu", NIM);
  snprintf(TOPIC_LED, sizeof(TOPIC_LED), "iot/%s/aktuator/led", NIM);
  snprintf(TOPIC_STATUS_LED, sizeof(TOPIC_STATUS_LED), "iot/%s/status/led", NIM);

  setupWiFi();

  // Client ID harus unik di broker publik (MAC Wokwi sama untuk semua pengguna)
  clientId = String("esp32-") + NIM + "-" + String(random(0xffff), HEX);

  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setCallback(callback);
}

void loop() {
  if (!mqtt.connected()) {
    // Reconnect tanpa blocking: coba lagi tiap 5 detik
    if (lastReconnect == 0 || millis() - lastReconnect > 5000) {
      lastReconnect = millis();
      connectMQTT();
    }
    return;
  }
  mqtt.loop();

  if (millis() - lastSend >= INTERVAL_KIRIM) {
    lastSend = millis();
    float t = dht.readTemperature();
    if (isnan(t)) {
      Serial.println("Gagal membaca sensor DHT22!");
      return;
    }
    char buf[16];
    snprintf(buf, sizeof(buf), "%.1f", t);
    mqtt.publish(TOPIC_SUHU, buf);
    Serial.printf("Publish suhu: %s -> %s C\n", TOPIC_SUHU, buf);
  }
}
