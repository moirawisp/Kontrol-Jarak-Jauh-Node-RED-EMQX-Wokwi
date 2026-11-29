/*
  CHALLENGE Level 2 - Kontrol PWM dan Alarm Suhu (Node-RED + EMQX + Wokwi)
  Tambahan dari Level 1:
  - Slider PWM (0-255) mengatur kecerahan LED di GPIO 2
  - Alarm dikirim ke iot/[NIM]/alarm/suhu saat suhu > 35 C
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

#define DHTPIN   15
#define DHTTYPE  DHT22
#define LED_PIN  2

#define ALARM_SUHU 35.0   // batas alarm (derajat Celsius)
#define PWM_FREQ   5000
#define PWM_RES    8      // 8 bit = nilai 0 sampai 255

const unsigned long INTERVAL_KIRIM = 5000;  // kirim suhu tiap 5 detik
// =========================

char TOPIC_SUHU[64];
char TOPIC_LED[64];
char TOPIC_STATUS_LED[64];
char TOPIC_PWM[64];
char TOPIC_STATUS_PWM[64];
char TOPIC_ALARM[64];

DHT dht(DHTPIN, DHTTYPE);
WiFiClient espClient;
PubSubClient mqtt(espClient);

String clientId;
bool ledOn = false;
int pwmValue = 255;        // kecerahan terakhir (0-255)
bool alarmAktif = false;
unsigned long lastSend = 0;
unsigned long lastReconnect = 0;

// ---------- PWM (kompatibel Arduino-ESP32 versi 2.x dan 3.x) ----------
void setupPwm() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LED_PIN, PWM_FREQ, PWM_RES);
#else
  ledcSetup(0, PWM_FREQ, PWM_RES);
  ledcAttachPin(LED_PIN, 0);
#endif
}

void tulisPwm(int nilai) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(LED_PIN, nilai);
#else
  ledcWrite(0, nilai);
#endif
}

// LED menyala dengan kecerahan pwmValue jika ledOn, mati jika tidak
void terapkanLed() {
  tulisPwm(ledOn ? pwmValue : 0);
}

bool hanyaAngka(const String& s) {
  if (s.length() == 0) return false;
  for (unsigned int i = 0; i < s.length(); i++) {
    if (s[i] < '0' || s[i] > '9') return false;
  }
  return true;
}

// ---------- Publish status (feedback) ----------
void publishStatusLed() {
  const char* status = ledOn ? "ON" : "OFF";
  mqtt.publish(TOPIC_STATUS_LED, status);
  Serial.printf("Publish status LED: %s -> %s\n", TOPIC_STATUS_LED, status);
}

void publishStatusPwm() {
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", pwmValue);
  mqtt.publish(TOPIC_STATUS_PWM, buf);
  Serial.printf("Publish status PWM: %s -> %s\n", TOPIC_STATUS_PWM, buf);
}

// ---------- Callback pesan masuk ----------
void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();
  Serial.printf("Pesan masuk [%s]: %s\n", topic, message.c_str());

  if (String(topic) == TOPIC_LED) {
    if (message == "ON") {
      ledOn = true;
      if (pwmValue == 0) pwmValue = 255;  // hindari "ON" tapi gelap
    } else if (message == "OFF") {
      ledOn = false;
    } else {
      Serial.println("Perintah LED tidak dikenal, diabaikan");
      return;
    }
    terapkanLed();
    publishStatusLed();
    publishStatusPwm();

  } else if (String(topic) == TOPIC_PWM) {
    if (!hanyaAngka(message)) {
      Serial.println("Nilai PWM bukan angka, diabaikan");
      return;
    }
    int nilai = message.toInt();
    if (nilai < 0 || nilai > 255) {
      Serial.println("Nilai PWM di luar rentang 0-255, diabaikan");
      return;
    }
    pwmValue = nilai;
    ledOn = (pwmValue > 0);  // slider 0 = padam, di atas 0 = menyala
    terapkanLed();
    Serial.printf("LED GPIO %d PWM = %d/255\n", LED_PIN, pwmValue);
    publishStatusPwm();
    publishStatusLed();
  }
}

// ---------- WiFi dan MQTT ----------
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

void connectMQTT() {
  Serial.printf("Menghubungkan ke broker %s ... ", MQTT_SERVER);
  if (mqtt.connect(clientId.c_str())) {
    Serial.println("berhasil");
    mqtt.subscribe(TOPIC_LED);
    mqtt.subscribe(TOPIC_PWM);
    Serial.printf("Subscribe: %s dan %s\n", TOPIC_LED, TOPIC_PWM);
    publishStatusLed();  // sinkronkan status setiap kali (re)connect
    publishStatusPwm();
  } else {
    Serial.printf("gagal, state=%d (coba lagi 5 detik)\n", mqtt.state());
  }
}

void setup() {
  Serial.begin(115200);
  setupPwm();
  terapkanLed();  // awal: LED mati
  dht.begin();

  snprintf(TOPIC_SUHU, sizeof(TOPIC_SUHU), "iot/%s/sensor/suhu", NIM);
  snprintf(TOPIC_LED, sizeof(TOPIC_LED), "iot/%s/aktuator/led", NIM);
  snprintf(TOPIC_STATUS_LED, sizeof(TOPIC_STATUS_LED), "iot/%s/status/led", NIM);
  snprintf(TOPIC_PWM, sizeof(TOPIC_PWM), "iot/%s/aktuator/pwm", NIM);
  snprintf(TOPIC_STATUS_PWM, sizeof(TOPIC_STATUS_PWM), "iot/%s/status/pwm", NIM);
  snprintf(TOPIC_ALARM, sizeof(TOPIC_ALARM), "iot/%s/alarm/suhu", NIM);

  setupWiFi();

  // Client ID harus unik di broker publik (MAC Wokwi sama untuk semua pengguna)
  clientId = String("esp32-") + NIM + "-" + String(random(0xffff), HEX);

  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setCallback(callback);
}

void loop() {
  if (!mqtt.connected()) {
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
    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f", t);
    mqtt.publish(TOPIC_SUHU, buf);
    Serial.printf("Publish suhu: %s -> %s C\n", TOPIC_SUHU, buf);

    // Alarm: kirim selama suhu di atas batas, dan "NORMAL" sekali saat kembali aman
    if (t > ALARM_SUHU) {
      snprintf(buf, sizeof(buf), "ALARM: %.1f C", t);
      mqtt.publish(TOPIC_ALARM, buf);
      Serial.printf("Publish alarm: %s -> %s\n", TOPIC_ALARM, buf);
      alarmAktif = true;
    } else if (alarmAktif) {
      mqtt.publish(TOPIC_ALARM, "NORMAL");
      Serial.printf("Publish alarm: %s -> NORMAL\n", TOPIC_ALARM);
      alarmAktif = false;
    }
  }
}
