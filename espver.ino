/*
  Sistem Indikasi Gas & Atmosfer Pintar (SIGAP) / AGROSENSE - Versi ESP32 (Tanpa LCD)
  Fungsi: Deteksi gas (MQ2, MQ135, MQ6) dan Suhu/Kelembaban (DHT22) 
          menggunakan Serial Monitor.
*/

#include <DHT.h>

// ================= PENGATURAN PIN ESP32 =================
#define MQ2_PIN 32        // Pin analog untuk sensor MQ2
#define MQ135_PIN 33      // Pin analog untuk sensor MQ135
#define MQ6_PIN 34        // Pin analog untuk sensor MQ6
#define DHT_PIN 13        // Pin digital untuk DHT22 (Sangat aman di pin 13)
#define DHT_TYPE DHT22    // Jenis sensor DHT

// ================= AMBANG BATAS (THRESHOLD) =================
// PENTING: ESP32 membaca nilai Analog 0 - 4095.
// Kamu perlu kalibrasi nilai di bawah ini setelah alat menyala 10 menit.
const int THRESHOLD_MQ2 = 2400;      
const int THRESHOLD_MQ135 = 2400;    
const int THRESHOLD_MQ6 = 2400;      

DHT dht(DHT_PIN, DHT_TYPE);

void setup() {
  Serial.begin(9600);
  
  // Mengatur mode pin sebagai input
  pinMode(MQ2_PIN, INPUT);
  pinMode(MQ135_PIN, INPUT);
  pinMode(MQ6_PIN, INPUT);
  
  // Memulai sensor DHT
  dht.begin();
  
  Serial.println("Sistem SIGAP (ESP32) Memulai...");
  Serial.println("Memanaskan Sensor MQ (Tunggu sebentar)...");
  delay(3000); 
}

void loop() {
  // 1. Membaca data Analog (Nilai: 0 - 4095)
  int nilaiMQ2 = analogRead(MQ2_PIN);
  int nilaiMQ135 = analogRead(MQ135_PIN);
  int nilaiMQ6 = analogRead(MQ6_PIN);
  
  // 2. Membaca data Suhu dan Kelembaban
  float suhu = dht.readTemperature();
  float kelembaban = dht.readHumidity();

  // 3. Menampilkan data ke Serial Monitor
  Serial.print("MQ2: "); Serial.print(nilaiMQ2); Serial.print(" | ");
  Serial.print("MQ135: "); Serial.print(nilaiMQ135); Serial.print(" | ");
  Serial.print("MQ6: "); Serial.print(nilaiMQ6); Serial.print(" | ");
  
  // Cek apakah DHT berhasil terbaca
  if (isnan(suhu) || isnan(kelembaban)) {
    Serial.println("Gagal membaca DHT22!");
  } else {
    Serial.print("Suhu: "); Serial.print(suhu); Serial.print(" C | ");
    Serial.print("RH: "); Serial.print(kelembaban); Serial.println(" %");
  }

  // 4. LOGIKA EVALUASI UNTUK STATUS KESELAMATAN
  bool bahayaGas = (nilaiMQ2 > THRESHOLD_MQ2);
  bool bahayaUdara = (nilaiMQ135 > THRESHOLD_MQ135);
  bool bahayaLPG = (nilaiMQ6 > THRESHOLD_MQ6);

  if (bahayaGas || bahayaUdara || bahayaLPG) {
    Serial.println("  ---> [!!! STATUS: BAHAYA TERDETEKSI !!!]");
  } else {
    Serial.println("  ---> [STATUS: AMAN]");
  }

  // Jeda pembacaan selama 2 detik (Karena DHT22 butuh waktu untuk membaca ulang)
  delay(2000);
}
