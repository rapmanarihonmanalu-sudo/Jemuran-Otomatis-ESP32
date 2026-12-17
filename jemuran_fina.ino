/*
  Jemuran Otomatis IoT - ESP32  (sesuai gambar: modul LDR pakai pin AO)
  -----------------------------------------------
  Servo SG90         : oranye -> D13, merah -> VIN, coklat -> GND
  Sensor hujan       : AO -> D34, VCC -> 3V3, GND -> GND  (DO tidak dipakai)
  Modul LDR          : AO -> D35, VCC -> 3V3, GND -> GND  (DO tidak dipakai)

  Logika:
    Hujan ATAU gelap -> servo 90 derajat (jemuran masuk)
    Cerah DAN terang -> servo 0 derajat  (jemuran keluar)

  Library: ESP32Servo, Blynk, PubSubClient (Library Manager)
  Board  : ESP32 Dev Module
*/

// ===== TAMBAHAN: BLYNK (harus di atas #include) =====
#define BLYNK_TEMPLATE_ID   "TMPL6QBUhfR51"
#define BLYNK_TEMPLATE_NAME "Jemuran Otomatis"
#define BLYNK_AUTH_TOKEN    "VAxmD7Z0gbgWa8G2qXenw2iptRVNNeni"
#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>
#include <BlynkSimpleEsp32.h>   // TAMBAHAN
#include <PubSubClient.h>       // TAMBAHAN

// ================== PENGATURAN WIFI (2.4 GHz) ==================
const char* WIFI_SSID     = "OPPO A9 2020";
const char* WIFI_PASSWORD = "11111110";

// ================== TAMBAHAN: MQTT ==================
const char* MQTT_SERVER   = "broker.hivemq.com";
const char* TOPIK_SENSOR  = "iakn/ti/kelompok05/sensor";
const char* TOPIK_KONTROL = "iakn/ti/kelompok05/kontrol";

// ================== PIN (sesuai gambar) ==================
#define PIN_SERVO 13   // D13 -> kabel oranye servo
#define PIN_HUJAN 34   // D34 -> AO sensor hujan
#define PIN_LDR   35   // D35 -> AO modul LDR

// ================== KALIBRASI HUJAN ==================
const int AMBANG_HUJAN = 2500;   // nilai AO di bawah ini = hujan
const int HISTERESIS_HUJAN = 300;

// ================== KALIBRASI LDR ==================
// Lihat nilai LDR di Serial Monitor saat terang dan saat ditutup rapat,
// lalu isi AMBANG_GELAP di antara kedua nilai itu.
const int AMBANG_GELAP     = 2000;
const int HISTERESIS_LDR   = 300;

// true  = makin gelap, nilai makin BESAR  (umum di modul LDR)
// false = makin gelap, nilai makin KECIL
// Kalau terbalik di Serial Monitor, ganti true <-> false.
const bool GELAP_NILAI_NAIK = true;

const int POSISI_TERBUKA  = 0;    // jemuran keluar
const int POSISI_TERTUTUP = 90;   // jemuran masuk

const unsigned long JEDA_GERAK    = 3000;  // jeda minimum antar gerakan servo (ms)
const unsigned long INTERVAL_BACA = 500;   // interval baca sensor (ms)

// ================== VARIABEL ==================
Servo servo;
WebServer server(80);

bool modeOtomatis = true;
bool sedangHujan  = false;
bool sedangGelap  = false;
int  nilaiHujan   = 4095;
int  nilaiLDR     = 0;
int  posisiServo  = -1;
unsigned long terakhirBaca  = 0;
unsigned long terakhirGerak = 0;

// TAMBAHAN
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
unsigned long terakhirKirim = 0;
unsigned long terakhirMqtt  = 0;
int kodeStatusLama = -1;

// ================== SERVO ==================
void gerakServo(int sudut, bool paksa = false) {
  if (sudut == posisiServo) return;
  if (!paksa && posisiServo != -1 && millis() - terakhirGerak < JEDA_GERAK) return;
  servo.write(sudut);
  posisiServo = sudut;
  terakhirGerak = millis();
  Serial.print("Servo -> ");
  Serial.println(sudut);
}

// ================== SENSOR ==================
int bacaRataRata(int pin) {
  long total = 0;
  for (int i = 0; i < 10; i++) {
    total += analogRead(pin);
    delay(2);
  }
  return total / 10;
}

void bacaSensor() {
  nilaiHujan = bacaRataRata(PIN_HUJAN);
  nilaiLDR   = bacaRataRata(PIN_LDR);

  // Hujan dengan histeresis
  if (!sedangHujan && nilaiHujan < AMBANG_HUJAN) {
    sedangHujan = true;
  } else if (sedangHujan && nilaiHujan > AMBANG_HUJAN + HISTERESIS_HUJAN) {
    sedangHujan = false;
  }

  // Gelap dengan histeresis
  if (GELAP_NILAI_NAIK) {
    if (!sedangGelap && nilaiLDR > AMBANG_GELAP + HISTERESIS_LDR) {
      sedangGelap = true;
    } else if (sedangGelap && nilaiLDR < AMBANG_GELAP - HISTERESIS_LDR) {
      sedangGelap = false;
    }
  } else {
    if (!sedangGelap && nilaiLDR < AMBANG_GELAP - HISTERESIS_LDR) {
      sedangGelap = true;
    } else if (sedangGelap && nilaiLDR > AMBANG_GELAP + HISTERESIS_LDR) {
      sedangGelap = false;
    }
  }
}

// ================== HALAMAN WEB ==================
String halamanWeb() {
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset='utf-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<meta http-equiv='refresh' content='3'>";
  html += "<title>Jemuran Otomatis</title>";
  html += "<style>body{font-family:sans-serif;max-width:420px;margin:20px auto;padding:0 12px}";
  html += ".k{border:1px solid #ccc;border-radius:10px;padding:12px;margin:10px 0}";
  html += "a.b{display:inline-block;padding:10px 16px;margin:4px 2px;border-radius:8px;";
  html += "background:#185FA5;color:#fff;text-decoration:none}</style></head><body>";
  html += "<h2>Jemuran Otomatis</h2>";

  html += "<div class='k'><b>Cuaca:</b> ";
  html += sedangHujan ? "HUJAN" : "Tidak hujan";
  html += "<br><b>Nilai sensor hujan:</b> " + String(nilaiHujan);
  html += "<br><b>Cahaya:</b> ";
  html += sedangGelap ? "GELAP" : "Terang";
  html += "<br><b>Nilai LDR:</b> " + String(nilaiLDR);
  html += "</div>";

  html += "<div class='k'><b>Jemuran:</b> ";
  html += (posisiServo == POSISI_TERTUTUP) ? "MASUK (tertutup)" : "KELUAR (terbuka)";
  html += "<br><b>Mode:</b> ";
  html += modeOtomatis ? "Otomatis" : "Manual";
  html += "</div>";

  html += "<a class='b' href='/auto'>Mode otomatis</a>";
  html += "<a class='b' href='/buka'>Keluarkan</a>";
  html += "<a class='b' href='/tutup'>Masukkan</a>";
  html += "</body></html>";
  return html;
}

void kembaliKeBeranda() {
  server.sendHeader("Location", "/");
  server.send(303);
}

// TAMBAHAN: data JSON dipakai oleh /status dan MQTT
String dataJson() {
  String json = "{\"hujan\":";
  json += sedangHujan ? "true" : "false";
  json += ",\"gelap\":";
  json += sedangGelap ? "true" : "false";
  json += ",\"nilai_hujan\":" + String(nilaiHujan);
  json += ",\"nilai_ldr\":" + String(nilaiLDR);
  json += ",\"servo\":" + String(posisiServo);
  json += ",\"mode\":\"";
  json += modeOtomatis ? "otomatis" : "manual";
  json += "\"}";
  return json;
}

void aturServer() {
  server.on("/", []() { server.send(200, "text/html", halamanWeb()); });

  server.on("/auto", []() {
    modeOtomatis = true;
    kembaliKeBeranda();
  });

  server.on("/buka", []() {
    modeOtomatis = false;
    gerakServo(POSISI_TERBUKA, true);
    kembaliKeBeranda();
  });

  server.on("/tutup", []() {
    modeOtomatis = false;
    gerakServo(POSISI_TERTUTUP, true);
    kembaliKeBeranda();
  });

  server.on("/status", []() {
    server.send(200, "application/json", dataJson());
  });

  server.begin();
}

// ================== TAMBAHAN: BLYNK ==================
BLYNK_WRITE(V5) {   // 1 = otomatis, 0 = manual
  modeOtomatis = (param.asInt() == 1);
}

BLYNK_WRITE(V6) {   // 1 = masukkan, 0 = keluarkan
  modeOtomatis = false;
  gerakServo(param.asInt() == 1 ? POSISI_TERTUTUP : POSISI_TERBUKA, true);
}

// ================== TAMBAHAN: MQTT ==================
void terimaMqtt(char* topik, byte* isi, unsigned int panjang) {
  String pesan = "";
  for (unsigned int i = 0; i < panjang; i++) pesan += (char)isi[i];
  pesan.trim();
  pesan.toUpperCase();

  if (pesan == "AUTO") {
    modeOtomatis = true;
  } else if (pesan == "BUKA") {
    modeOtomatis = false;
    gerakServo(POSISI_TERBUKA, true);
  } else if (pesan == "TUTUP") {
    modeOtomatis = false;
    gerakServo(POSISI_TERTUTUP, true);
  }
}

void sambungMqtt() {
  if (mqtt.connected() || millis() - terakhirMqtt < 5000) return;
  terakhirMqtt = millis();
  String id = "jemuran-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  if (mqtt.connect(id.c_str())) {
    Serial.println("MQTT tersambung");
    mqtt.subscribe(TOPIK_KONTROL);
  }
}

// ================== TAMBAHAN: KIRIM DATA ==================
void kirimData() {
  int kode = sedangHujan + 2 * sedangGelap + 4 * modeOtomatis
             + 8 * (posisiServo == POSISI_TERTUTUP);
  unsigned long sejak = millis() - terakhirKirim;
  // kirim jika status berubah (maks. 1x per detik) atau tiap 5 detik
  if (!((kode != kodeStatusLama && sejak >= 1000) || sejak >= 5000)) return;
  terakhirKirim = millis();
  kodeStatusLama = kode;

  if (Blynk.connected()) {
    Blynk.virtualWrite(V0, nilaiHujan);
    Blynk.virtualWrite(V1, nilaiLDR);
    Blynk.virtualWrite(V2, sedangHujan ? "HUJAN" : "Tidak hujan");
    Blynk.virtualWrite(V3, sedangGelap ? "GELAP" : "Terang");
    Blynk.virtualWrite(V4, posisiServo == POSISI_TERTUTUP ? "MASUK" : "KELUAR");
    Blynk.virtualWrite(V5, modeOtomatis ? 1 : 0);
    Blynk.virtualWrite(V6, posisiServo == POSISI_TERTUTUP ? 1 : 0);
  }
  if (mqtt.connected()) {
    mqtt.publish(TOPIK_SENSOR, dataJson().c_str());
  }
}

// ================== SETUP ==================
void setup() {
  Serial.begin(115200);
  delay(500);

  analogReadResolution(12);   // 0 - 4095

  servo.setPeriodHertz(50);
  servo.attach(PIN_SERVO, 500, 2400);
  gerakServo(POSISI_TERBUKA, true);

  Serial.print("Menyambung WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int percobaan = 0;
  while (WiFi.status() != WL_CONNECTED && percobaan < 40) {
    delay(500);
    Serial.print(".");
    percobaan++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi tersambung!");
    Serial.print("Buka di browser: http://");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWiFi gagal, alat tetap jalan mode otomatis tanpa web.");
  }

  // TAMBAHAN
  Blynk.config(BLYNK_AUTH_TOKEN);
  mqtt.setServer(MQTT_SERVER, 1883);
  mqtt.setCallback(terimaMqtt);
  mqtt.setSocketTimeout(3);

  aturServer();
}

// ================== LOOP ==================
void loop() {
  server.handleClient();

  // TAMBAHAN
  if (WiFi.status() == WL_CONNECTED) {
    Blynk.run();
    sambungMqtt();
    mqtt.loop();
  }

  if (millis() - terakhirBaca >= INTERVAL_BACA) {
    terakhirBaca = millis();
    bacaSensor();

    Serial.print("Hujan(AO)=");
    Serial.print(nilaiHujan);
    Serial.print(" | LDR(AO)=");
    Serial.print(nilaiLDR);
    Serial.print(" | hujan=");
    Serial.print(sedangHujan);
    Serial.print(" gelap=");
    Serial.println(sedangGelap);

    if (modeOtomatis) {
      if (sedangHujan || sedangGelap) {
        gerakServo(POSISI_TERTUTUP);
      } else {
        gerakServo(POSISI_TERBUKA);
      }
    }
  }

  kirimData();   // TAMBAHAN
}