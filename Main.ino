#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>   // Library ArduinoJson (install via Library Manager)
#include <WiFiManager.h>
#include <Preferences.h> // Built-in ESP32 library to save data permanently
#include <MQ135.h>

// ================= IDENTITAS NODE =================
// UBAH INI DI SETIAP NODE agar tiap ruangan punya ID unik!
const char* NODE_ID = "kamar3";   // contoh: "ruang1", "dapur", "gudang"


// ================= PENGATURAN WIFI =================
const char* WIFI_SSID     = "TP-Link_7E93";
const char* WIFI_PASSWORD = "Vaddhano1";


// ================= PENGATURAN MQTT =================
char MQTT_BROKER[40] = "192.168.0.111"; // Default fallback IP
const int MQTT_PORT = 1883;
Preferences preferences; // Create an instance to save our custom IP


// Topic akan otomatis jadi: sigap/<NODE_ID>/data  dan  sigap/<NODE_ID>/status
char topicData[50];
char topicStatus[50];

WiFiClient espClient;
PubSubClient mqttClient(espClient);


// ================= PENGATURAN PIN ESP32 =================
#define MQ2_PIN 33
#define MQ135_PIN 32
#define MQ6_PIN 34
#define DHT_PIN 26
#define DHT_TYPE DHT22

// ================= AMBANG BATAS =================
const int THRESHOLD_MQ2 = 2400;
const int MQ135_CO2_THRESHOLD = 2000;
const int THRESHOLD_MQ6 = 2400;

DHT dht(DHT_PIN, DHT_TYPE);
LiquidCrystal_I2C lcd(0x13, 16, 2);

unsigned long lastSend = 0;
const unsigned long SEND_INTERVAL = 1500; // sama seperti delay lama

// Global Variables
float R0_MQ135 = 0.0;

// Just some organizing
void setupWiFi();
void reconnectMQTT();
float MQ135_read_CO2();

void setup() {
  Serial.begin(9600);

  pinMode(MQ2_PIN, INPUT);
  pinMode(MQ135_PIN, INPUT);
  pinMode(MQ6_PIN, INPUT);

  dht.begin();
  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("SIGAP System");
  lcd.setCursor(0, 1);
  lcd.print("Node: ");
  lcd.print(NODE_ID);
  delay(1500);
  lcd.clear();

  delay(1000);
  float ADC_CO2 = analogRead(MQ135_PIN);
  if(ADC_CO2 >= 4095.0) ADC_CO2 = 4094.0;

  float Rs_clean = 1.0 * (ADC_CO2 / (4095 - ADC_CO2));
  R0_MQ135 = Rs_clean / 0.642;

  // Susun topic MQTT berdasarkan NODE_ID
  snprintf(topicData, sizeof(topicData), "sigap/%s/data", NODE_ID);
  snprintf(topicStatus, sizeof(topicStatus), "sigap/%s/status", NODE_ID);

  setupWiFi();
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);

  Serial.println("Sistem SIGAP (Node WiFi) Memulai...");
}

void loop() {
  // --- Jaga koneksi WiFi & MQTT tetap hidup ---
  if (WiFi.status() != WL_CONNECTED) {
    setupWiFi();
  }
  if (!mqttClient.connected()) {
    reconnectMQTT();
  }
  mqttClient.loop();

  // --- Baca sensor ---
  int nilaiMQ2 = analogRead(MQ2_PIN);
  int nilaiMQ6 = analogRead(MQ6_PIN);
  float MQ135_CO2_Score = MQ135_read_CO2(); // THIS IS ONLY FOR CO2 FOR NOW
  float suhu = dht.readTemperature();
  float kelembaban = dht.readHumidity();

  bool sensorDHTError = isnan(suhu) || isnan(kelembaban);

  Serial.print("MQ2: "); Serial.print(nilaiMQ2); Serial.print(" | ");
  Serial.print("MQ135 (C02): "); Serial.printf("%.1f", MQ135_CO2_Score); Serial.print(" PPM | ");
  Serial.print("MQ6: "); Serial.print(nilaiMQ6); Serial.print(" | ");

  if (sensorDHTError) {
    Serial.println("Gagal membaca DHT22!");
  } else {
    Serial.print("Suhu: "); Serial.print(suhu); Serial.print(" C | ");
    Serial.print("RH: "); Serial.print(kelembaban); Serial.println(" %");
  }

  bool bahayaGas = (nilaiMQ2 > THRESHOLD_MQ2);
  bool bahayaUdara = (MQ135_CO2_Score > MQ135_CO2_THRESHOLD);
  bool bahayaLPG = (nilaiMQ6 > THRESHOLD_MQ6);
  bool bahaya = bahayaGas || bahayaUdara || bahayaLPG;

  // --- Tampilkan di LCD (tetap jalan walau WiFi/MQTT terputus) ---
  lcd.setCursor(0, 0);
  if (bahaya) {
    Serial.println("  ---> [!!! STATUS: BAHAYA !!!]");
    lcd.print("STATUS: BAHAYA! ");
  } else {
    Serial.println("  ---> [STATUS: AMAN]");
    lcd.print("STATUS: AMAN    ");
  }

  lcd.setCursor(0, 1);
  if (sensorDHTError) {
    lcd.print("Sensor DHT Error");
  } else {
    lcd.print("T:"); lcd.print(suhu, 1); lcd.print("C H:"); lcd.print(kelembaban, 1); lcd.print("%");
  }

  // --- Kirim data ke PC utama via MQTT ---
  unsigned long now = millis();
  if (now - lastSend >= SEND_INTERVAL) {
    lastSend = now;

    if (mqttClient.connected()) {
      StaticJsonDocument<256> doc;
      doc["node"] = NODE_ID;
      doc["mq2"] = nilaiMQ2;
      doc["mq135"] = MQ135_CO2_Score;
      doc["mq6"] = nilaiMQ6;
      if (!sensorDHTError) {
        doc["suhu"] = suhu;
        doc["kelembaban"] = kelembaban;
      }
      doc["bahaya"] = bahaya;
      doc["timestamp"] = now;

      char payload[256];
      serializeJson(doc, payload);

      mqttClient.publish(topicData, payload);
      Serial.print("Data terkirim ke MQTT: ");
      Serial.println(payload);
    } else {
      Serial.println("MQTT belum tersambung, data tidak terkirim (LCD tetap update).");
    }
  }

  delay(200); // loop lebih cepat dari SEND_INTERVAL agar WiFi/MQTT tetap responsif
}

void setupWiFi() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Mode Setup WiFi");
  Serial.println("Memulai WiFiManager...");

  // 1. Load the saved MQTT IP from the ESP32's permanent memory
  preferences.begin("sigap-app", false);
  String saved_mqtt = preferences.getString("mqtt_ip", "192.168.0.105");
  strlcpy(MQTT_BROKER, saved_mqtt.c_str(), sizeof(MQTT_BROKER));

  // 2. Initialize WiFiManager and create a custom text box for the IP
  WiFiManager wm;
  WiFiManagerParameter custom_mqtt_server("server", "IP PC Utama (Broker)", MQTT_BROKER, 40);
  wm.addParameter(&custom_mqtt_server);
  // wm.resetSettings(); // DELETE THIS WHEN DONE, it's only used to showcase the captive portal

  // 3. Launch the captive portal if not connected
  if (!wm.autoConnect("SIGAP_Setup")) {
    Serial.println("Gagal koneksi, restart ESP32...");
    delay(3000);
    ESP.restart();
  }

  // 4. If connected, save the newly typed IP address to memory
  strlcpy(MQTT_BROKER, custom_mqtt_server.getValue(), sizeof(MQTT_BROKER));
  preferences.putString("mqtt_ip", MQTT_BROKER);
  preferences.end();

  // 5. Update the LCD
  Serial.print("WiFi Terhubung! IP: ");
  Serial.println(WiFi.localIP());
  lcd.clear();
  lcd.print("WiFi Tersambung!");
  lcd.setCursor(0, 1);
  lcd.print(WiFi.localIP());
  delay(2000);
  lcd.clear();
}

void reconnectMQTT(){
  // Coba sambung ulang ke broker MQTT tanpa memblokir terlalu lama
  if (!mqttClient.connected()) {
    Serial.print("Menyambung ke MQTT broker...");
    String clientId = "SIGAP-" + String(NODE_ID);
    if (mqttClient.connect(clientId.c_str())) {
      Serial.println(" berhasil!");
      mqttClient.publish(topicStatus, "online", true); // retained message
    } else {
      Serial.print(" gagal, rc=");
      Serial.println(mqttClient.state());
    }
  }
}

float MQ135_read_CO2(){

  float adcRaw = analogRead(MQ135_PIN);

  if(adcRaw <= 0.0) adcRaw = 1.0;
  if(adcRaw >= 4095.0) adcRaw = 4094.0;
 
  // Soldered resistor is only 1 Kilo-Ohm (102)
  float Rs = 1.0 * (adcRaw / (4095.0 - adcRaw));
  float ratio = Rs / R0_MQ135;

  // b = 2.769
  // a = 116.602
  float CO2 = 116.602 * pow(ratio, -2.769);

  return CO2;
}

/*
  Sistem Indikasi Gas & Atmosfer Pintar (SIGAP)
  Versi Node WiFi + MQTT
  - Setiap unit ESP32 = 1 node ruangan (tidak perlu terhubung ke laptop)
  - Data tetap tampil di LCD lokal
  - Data dikirim via WiFi (MQTT) ke PC utama untuk diolah

  PERSIAPAN DI SISI PC:
  1. Install broker MQTT, misalnya Mosquitto:
     - Windows: https://mosquitto.org/download/
     - Setelah install, jalankan: mosquitto -v  (mode verbose, port default 1883)
  2. Pastikan PC dan ESP32 berada di jaringan WiFi yang SAMA.
  3. Cari tahu IP address PC (misal via `ipconfig` di Windows / `ifconfig` di Linux/Mac).
  4. Aplikasi pengolah data di PC (Python/Node-RED/dsb) subscribe ke topic MQTT
     yang sama dengan yang dipakai node ini (lihat MQTT_TOPIC_DATA di bawah).

     Contoh subscriber sederhana pakai Python (paho-mqtt):
     -------------------------------------------------------
     import paho.mqtt.client as mqtt

     def on_message(client, userdata, msg):
         print(f"{msg.topic}: {msg.payload.decode()}")

     client = mqtt.Client()
     client.on_message = on_message
     client.connect("localhost", 1883)  # jalankan di PC yang sama dgn broker
     client.subscribe("sigap/+/data")   # '+' = wildcard, terima semua ruangan
     client.loop_forever()
     -------------------------------------------------------
*/