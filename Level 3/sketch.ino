/*
  CHALLENGE Level 3 - Multi-aktuator dengan mode AUTO/MANUAL
  (Node-RED + EMQX + Wokwi)

  Aktuator:
  - LED   GPIO 2  : ON/OFF dan PWM 0-255 (dari Level 1 dan 2)
  - Buzzer GPIO 4 : ON/OFF
  - Servo  GPIO 13: sudut 0-180 derajat

  Mode AUTO   : suhu > 35 C  -> buzzer ON dan servo 90 derajat
                suhu <= 35 C -> buzzer OFF dan servo 0 derajat
  Mode MANUAL : buzzer dan servo dikontrol penuh dari dashboard

  Semua keluaran PWM (LED, buzzer, servo) memakai library ESP32Servo
  agar alokasi timer dan channel tidak saling bentrok.
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <ESP32Servo.h>

// ====== KONFIGURASI ======
const char* WIFI_SSID     = "Wokwi-GUEST";  // WiFi bawaan Wokwi
const char* WIFI_PASSWORD = "";
const char* MQTT_SERVER   = "broker.emqx.io";
const int   MQTT_PORT     = 1883;
const char* NIM           = "2410020174";   // ganti jika NIM yang diminta berbeda

#define DHTPIN      15
#define DHTTYPE     DHT22
#define LED_PIN     2
#define BUZZER_PIN  4
#define SERVO_PIN   13

#define ALARM_SUHU  35.0   // batas alarm dan batas mode AUTO (derajat Celsius)
#define SERVO_AUTO_ON   90 // sudut servo saat mode AUTO dan suhu tinggi
#define SERVO_AUTO_OFF  0  // sudut servo saat suhu normal

const unsigned long INTERVAL_KIRIM = 5000;  // kirim suhu tiap 5 detik
// =========================

char TOPIC_SUHU[64];
char TOPIC_LED[64];
char TOPIC_STATUS_LED[64];
char TOPIC_PWM[64];
char TOPIC_STATUS_PWM[64];
char TOPIC_ALARM[64];
char TOPIC_MODE[64];
char TOPIC_STATUS_MODE[64];
char TOPIC_BUZZER[64];
char TOPIC_STATUS_BUZZER[64];
char TOPIC_SERVO[64];
char TOPIC_STATUS_SERVO[64];

DHT dht(DHTPIN, DHTTYPE);
WiFiClient espClient;
PubSubClient mqtt(espClient);

Servo servo;
ESP32PWM ledPwm;
ESP32PWM buzzerPwm;

String clientId;
bool ledOn = false;
int pwmValue = 255;         // kecerahan LED terakhir (0-255)
bool buzzerOn = false;
int servoAngle = 0;
bool autoMode = false;      // false = MANUAL, true = AUTO
bool alarmAktif = false;
float lastTemp = NAN;
unsigned long lastSend = 0;
unsigned long lastReconnect = 0;

// ---------- Penerapan ke perangkat keras ----------
void terapkanLed()    { ledPwm.write(ledOn ? pwmValue : 0); }
void terapkanBuzzer() { buzzerPwm.write(buzzerOn ? 128 : 0); }  // 128 = duty 50% (bunyi)
void terapkanServo()  { servo.write(servoAngle); }

bool hanyaAngka(const String& s) {
  if (s.length() == 0) return false;
  for (unsigned int i = 0; i < s.length(); i++) {
    if (s[i] < '0' || s[i] > '9') return false;
  }
  return true;
}

// ---------- Publish status (feedback) ----------
void publishStatusLed() {
  mqtt.publish(TOPIC_STATUS_LED, ledOn ? "ON" : "OFF");
  Serial.printf("Publish status LED: %s\n", ledOn ? "ON" : "OFF");
}
void publishStatusPwm() {
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", pwmValue);
  mqtt.publish(TOPIC_STATUS_PWM, buf);
  Serial.printf("Publish status PWM: %s\n", buf);
}
void publishStatusMode() {
  mqtt.publish(TOPIC_STATUS_MODE, autoMode ? "AUTO" : "MANUAL");
  Serial.printf("Publish status mode: %s\n", autoMode ? "AUTO" : "MANUAL");
}
void publishStatusBuzzer() {
  mqtt.publish(TOPIC_STATUS_BUZZER, buzzerOn ? "ON" : "OFF");
  Serial.printf("Publish status buzzer: %s\n", buzzerOn ? "ON" : "OFF");
}
void publishStatusServo() {
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", servoAngle);
  mqtt.publish(TOPIC_STATUS_SERVO, buf);
  Serial.printf("Publish status servo: %s derajat\n", buf);
}
void publishSemuaStatus() {
  publishStatusMode();
  publishStatusLed();
  publishStatusPwm();
  publishStatusBuzzer();
  publishStatusServo();
}

// ---------- Logika mode AUTO ----------
void evaluasiAuto() {
  if (!autoMode || isnan(lastTemp)) return;
  bool tinggi = lastTemp > ALARM_SUHU;
  bool buzzerBaru = tinggi;
  int sudutBaru = tinggi ? SERVO_AUTO_ON : SERVO_AUTO_OFF;

  if (buzzerBaru != buzzerOn) {
    buzzerOn = buzzerBaru;
    terapkanBuzzer();
    publishStatusBuzzer();
  }
  if (sudutBaru != servoAngle) {
    servoAngle = sudutBaru;
    terapkanServo();
    publishStatusServo();
  }
}

// ---------- Callback pesan masuk ----------
void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();
  Serial.printf("Pesan masuk [%s]: %s\n", topic, message.c_str());
  String t = String(topic);

  if (t == TOPIC_MODE) {
    if (message == "AUTO") {
      autoMode = true;
    } else if (message == "MANUAL") {
      autoMode = false;
    } else {
      Serial.println("Mode tidak dikenal, diabaikan");
      return;
    }
    publishStatusMode();
    evaluasiAuto();  // langsung terapkan aturan jika masuk mode AUTO

  } else if (t == TOPIC_LED) {
    if (message == "ON") {
      ledOn = true;
      if (pwmValue == 0) pwmValue = 255;
    } else if (message == "OFF") {
      ledOn = false;
    } else {
      Serial.println("Perintah LED tidak dikenal, diabaikan");
      return;
    }
    terapkanLed();
    publishStatusLed();
    publishStatusPwm();

  } else if (t == TOPIC_PWM) {
    if (!hanyaAngka(message) || message.toInt() > 255) {
      Serial.println("Nilai PWM tidak valid (0-255), diabaikan");
      return;
    }
    pwmValue = message.toInt();
    ledOn = (pwmValue > 0);
    terapkanLed();
    publishStatusPwm();
    publishStatusLed();

  } else if (t == TOPIC_BUZZER) {
    if (autoMode) {
      Serial.println("Mode AUTO aktif, perintah buzzer manual diabaikan");
      publishStatusBuzzer();  // kembalikan status asli ke dashboard
      return;
    }
    if (message == "ON") {
      buzzerOn = true;
    } else if (message == "OFF") {
      buzzerOn = false;
    } else {
      Serial.println("Perintah buzzer tidak dikenal, diabaikan");
      return;
    }
    terapkanBuzzer();
    publishStatusBuzzer();

  } else if (t == TOPIC_SERVO) {
    if (autoMode) {
      Serial.println("Mode AUTO aktif, perintah servo manual diabaikan");
      publishStatusServo();
      return;
    }
    if (!hanyaAngka(message) || message.toInt() > 180) {
      Serial.println("Sudut servo tidak valid (0-180), diabaikan");
      return;
    }
    servoAngle = message.toInt();
    terapkanServo();
    publishStatusServo();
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
    mqtt.subscribe(TOPIC_MODE);
    mqtt.subscribe(TOPIC_BUZZER);
    mqtt.subscribe(TOPIC_SERVO);
    Serial.println("Subscribe: led, pwm, mode, buzzer, servo");
    publishSemuaStatus();  // sinkronkan dashboard setiap kali (re)connect
  } else {
    Serial.printf("gagal, state=%d (coba lagi 5 detik)\n", mqtt.state());
  }
}

void setup() {
  Serial.begin(115200);

  // Alokasi semua timer PWM sekali di awal (dibutuhkan ESP32Servo)
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);

  ledPwm.attachPin(LED_PIN, 5000, 8);        // LED: 5 kHz, 8 bit (0-255)
  buzzerPwm.attachPin(BUZZER_PIN, 2000, 8);  // buzzer: nada 2 kHz
  servo.setPeriodHertz(50);                  // servo: 50 Hz
  servo.attach(SERVO_PIN, 500, 2400);        // rentang pulsa servo Wokwi

  terapkanLed();
  terapkanBuzzer();
  terapkanServo();
  dht.begin();

  snprintf(TOPIC_SUHU, sizeof(TOPIC_SUHU), "iot/%s/sensor/suhu", NIM);
  snprintf(TOPIC_LED, sizeof(TOPIC_LED), "iot/%s/aktuator/led", NIM);
  snprintf(TOPIC_STATUS_LED, sizeof(TOPIC_STATUS_LED), "iot/%s/status/led", NIM);
  snprintf(TOPIC_PWM, sizeof(TOPIC_PWM), "iot/%s/aktuator/pwm", NIM);
  snprintf(TOPIC_STATUS_PWM, sizeof(TOPIC_STATUS_PWM), "iot/%s/status/pwm", NIM);
  snprintf(TOPIC_ALARM, sizeof(TOPIC_ALARM), "iot/%s/alarm/suhu", NIM);
  snprintf(TOPIC_MODE, sizeof(TOPIC_MODE), "iot/%s/mode", NIM);
  snprintf(TOPIC_STATUS_MODE, sizeof(TOPIC_STATUS_MODE), "iot/%s/status/mode", NIM);
  snprintf(TOPIC_BUZZER, sizeof(TOPIC_BUZZER), "iot/%s/aktuator/buzzer", NIM);
  snprintf(TOPIC_STATUS_BUZZER, sizeof(TOPIC_STATUS_BUZZER), "iot/%s/status/buzzer", NIM);
  snprintf(TOPIC_SERVO, sizeof(TOPIC_SERVO), "iot/%s/aktuator/servo", NIM);
  snprintf(TOPIC_STATUS_SERVO, sizeof(TOPIC_STATUS_SERVO), "iot/%s/status/servo", NIM);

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
    lastTemp = t;

    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f", t);
    mqtt.publish(TOPIC_SUHU, buf);
    Serial.printf("Publish suhu: %s C\n", buf);

    // Alarm (dari Level 2)
    if (t > ALARM_SUHU) {
      snprintf(buf, sizeof(buf), "ALARM: %.1f C", t);
      mqtt.publish(TOPIC_ALARM, buf);
      Serial.printf("Publish alarm: %s\n", buf);
      alarmAktif = true;
    } else if (alarmAktif) {
      mqtt.publish(TOPIC_ALARM, "NORMAL");
      Serial.println("Publish alarm: NORMAL");
      alarmAktif = false;
    }

    // Mode AUTO: buzzer dan servo mengikuti suhu
    evaluasiAuto();
  }
}
