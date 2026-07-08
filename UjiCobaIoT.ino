/*
  Sistem Indikasi Gas & Atmosfer Pintar (SIGAP) / AGROSENSE - Versi Modifikasi
  Fungsi: Deteksi dini gas mudah terbakar (MQ2) dan gas beracun/kualitas udara (MQ135).
  Catatan: Versi ini dijalankan tanpa sensor suhu/kelembaban dan tanpa buzzer fisik.
           Peringatan akan dimunculkan melalui Serial Monitor.
*/

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ================= PENGATURAN PIN =================
#define MQ2_PIN A0        // Pin analog untuk sensor MQ2 (Gas mudah terbakar/Metana)
#define MQ135_PIN A1      // Pin analog untuk sensor MQ135 (Amonia, H2S, kualitas udara)
#define MQ6_PIN A2        // Pin analog untuk sensor MQ6 (LPG, Butana, Propana) - DIUBAH KE A3
#define DHT_22 A3

// ================= AMBANG BATAS (THRESHOLD) =================
// CARA KALIBRASI (Tuning): 
// 1. Biarkan alat menyala 10-15 menit di udara bersih (Pemanasan).
// 2. Lihat rata-rata angka yang muncul di Serial Monitor. 
// 3. Tambahkan angka rata-rata tersebut dengan +200 untuk dijadikan batas bahaya di bawah ini.
// Contoh: Jika di udara bersih rata-ratanya 300, maka ubah nilainya jadi 500.

const int THRESHOLD_MQ2 = 600;      // Batas bahaya gas mudah terbakar (Dinaikkan sementara)
const int THRESHOLD_MQ135 = 600;    // Batas bahaya udara kotor (Amonia/H2S dll)
const int THRESHOLD_MQ6 = 600;      // Batas bahaya gas LPG/Propana
LiquidCrystal_I2C lcd(0x27, 16, 2); 

void setup() {
  // Memulai komunikasi dengan komputer agar bisa melihat Serial Monitor
  Serial.begin(9600);
  
  // Mengatur mode pin sebagai input pembaca data
  pinMode(MQ2_PIN, INPUT);
  pinMode(MQ135_PIN, INPUT);
  pinMode(MQ6_PIN, INPUT);
  pinMode(DHT_22, INPUT);
  
  Serial.println("Sistem SIGAP (Mode MQ2, MQ135 & MQ6) Memulai...");
  Serial.println("Memanaskan Sensor MQ (Tunggu 3 detik agar stabil)...");
  delay(3000); // Jeda awal 

  lcd.init();         // Initialize the LCD screen
  lcd.backlight();    // Turn on the blue/green background light
  
  lcd.setCursor(0, 0);       // Move cursor to column 0, row 0 (top line)
}

void loop() {
  // 1. Membaca data analog dari sensor MQ
  int nilaiMQ2 = analogRead(MQ2_PIN);
  int nilaiMQ135 = analogRead(MQ135_PIN);
  int nilaiMQ6 = analogRead(MQ6_PIN);
  int nilaiDHT22 = analogRead(DHT_22);

  // 2. Menampilkan data ke Serial Monitor agar bisa diamati
  Serial.print("MQ2 (Metana): "); 
  Serial.print(nilaiMQ2); 
  Serial.print(" | ");
  Serial.print("MQ135 (Udara): "); 
  Serial.print(nilaiMQ135);
  Serial.print(" | ");
  Serial.print("MQ6 (LPG): "); 
  Serial.print(nilaiMQ6);
  Serial.print(" | ");
  Serial.print("DHT22 (Kelembapan): ");
  Serial.println(nilaiDHT22);
  
  lcd.print("MQ2: ");
  lcd.print(nilaiMQ2);
  delay(2000);
  lcd.clear();
  delay(2000);

  // 3. LOGIKA EVALUASI (OR) UNTUK STATUS KESELAMATAN
  // Akan bernilai True (Benar) jika sensor melewati batas threshold yang ditentukan
  bool bahayaGas = (nilaiMQ2 > THRESHOLD_MQ2);
  bool bahayaUdara = (nilaiMQ135 > THRESHOLD_MQ135);
  bool bahayaLPG = (nilaiMQ6 > THRESHOLD_MQ6);

  // Jika salah satu dari sensor mendeteksi gas di atas batas
  if (bahayaGas || bahayaUdara || bahayaLPG) {
    // Tampilkan Peringatan Bahaya
    Serial.println("  ---> [!!! STATUS: BAHAYA GAS/UDARA TERDETEKSI !!!]");
  } else {
    // Tampilkan Status Aman
    Serial.println("  ---> [STATUS: AMAN]");
  }

  // 4. Jeda pembacaan selama 1 detik (1000 milidetik)
  delay(1000);
}