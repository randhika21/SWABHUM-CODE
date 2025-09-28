#include <esp_now.h>
#include <WiFi.h>
#include <Wire.h>
#include "SHT2x.h"
#include <WiFiManager.h>
#include <SPIFFS.h>
#include <ArduinoJson.h>
#include <Preferences.h>

// ========== Pin Konfigurasi ==========
#define MAXWATER_PIN 14
#define MINWATER_PIN 13
#define Sender_Txd_pin 17
#define Sender_Rxd_pin 16
#define RESET_PIN 5
#define RESETWA_PIN 26
#define MODE_PIN 27

SHT2x sht;
HardwareSerial Sender(1);
Preferences preferences;

// ========== Data Struct ==========
typedef struct struct_message {
  float temperature;
  float humidity;
} struct_message;

// Variabel untuk menyimpan konfigurasi
String saved_ssid = "";
String saved_password = "";
String saved_email = "";
String saved_app_password = "";

int alat_ke = 1;

String saved_mac_node2_str = "C8:C9:A3:5B:E0:B3";
String saved_mac_node3_str = "C8:C9:A3:5D:96:59";
String saved_mac_node4_str = "C8:C9:A3:13:0C:C0";

struct_message data_node1;
struct_message data_node2;
struct_message data_node3;
struct_message data_node4;
struct_message data_average;

uint8_t mac_node2[6];
uint8_t mac_node3[6];
uint8_t mac_node4[6];

int node_status[4] = {1, 1, 1, 1}; // Index: 0 = node1, 1 = node2, 2 = node3, 3 = node4

unsigned long last_received_device2 = 0;
unsigned long last_received_device3 = 0;
unsigned long last_received_device4 = 0;

// ========== Callback ESP-NOW ==========
void cb_terima(const esp_now_recv_info *info, const uint8_t *incomingData, int len) {
  if (memcmp(info->src_addr, mac_node2, 6) == 0) {
    memcpy(&data_node2, incomingData, sizeof(data_node2));
    last_received_device2 = millis();
  } else if (memcmp(info->src_addr, mac_node3, 6) == 0) {
    memcpy(&data_node3, incomingData, sizeof(data_node3));
    last_received_device3 = millis();
  } else if (memcmp(info->src_addr, mac_node4, 6) == 0) {
    memcpy(&data_node4, incomingData, sizeof(data_node4));
    last_received_device4 = millis();
  }
}

bool macStrToBytes(const String& macStr, uint8_t* macBytes) {
  if (macStr.length() != 17) return false; // format "XX:XX:XX:XX:XX:XX"

  for (int i = 0; i < 6; i++) {
    String byteStr = macStr.substring(i * 3, i * 3 + 2);
    macBytes[i] = (uint8_t) strtol(byteStr.c_str(), NULL, 16);
  }
  return true;
}

void saveConfigCallback() {
  Serial.println("Config perlu disimpan");
}

// Simpan konfigurasi WiFi
void saveWiFiConfig() {
  preferences.begin("wifi-config", false);
  preferences.putString("ssid", WiFi.SSID());
  preferences.putString("password", WiFi.psk());
  preferences.putBool("configured", true);
  preferences.end();

  Serial.println("WiFi config disimpan ke Preferences");
}

// Simpan konfigurasi akun
void saveAccountConfig() {
  preferences.begin("account-config", false);
  preferences.putString("email", saved_email);
  preferences.putString("app_pass", saved_app_password);
  preferences.end();

  Serial.println("Account config disimpan ke Preferences");
}

void saveMacConfig() {
  preferences.begin("mac-config", false);
  preferences.putString("mac_node2", saved_mac_node2_str);
  preferences.putString("mac_node3", saved_mac_node3_str);
  preferences.putString("mac_node4", saved_mac_node4_str);
  preferences.end();
  Serial.println("MAC config disimpan ke Preferences");
}

void saveAlatConfig() {
  preferences.begin("alat-config", false);
  preferences.putInt("alat_ke", alat_ke);
  preferences.end();
  Serial.println("Alat config disimpan ke Preferences");
}

// Fungsi untuk membaca konfigurasi dari Preferences
void loadWiFiConfig() {
  preferences.begin("wifi-config", true);
  saved_ssid = preferences.getString("ssid", "");
  saved_password = preferences.getString("password", "");
  bool configured = preferences.getBool("configured", false);
  preferences.end();

  if (configured) {
    Serial.println("WiFi config ditemukan:");
    Serial.println("SSID: " + saved_ssid);
    Serial.println("Password: " + saved_password);
  } else {
    Serial.println("WiFi config belum ada");
  }
}

void loadAccountConfig() {
  preferences.begin("account-config", true);
  saved_email = preferences.getString("email", "");
  saved_app_password = preferences.getString("app_pass", "");
  preferences.end();

  Serial.println("Account config ditemukan:");
  Serial.println("Email: " + saved_email);
  Serial.println("APP Password: " + saved_app_password);
}

void loadMacConfig() {
  preferences.begin("mac-config", true);
  saved_mac_node2_str = preferences.getString("mac_node2", saved_mac_node2_str);
  saved_mac_node3_str = preferences.getString("mac_node3", saved_mac_node3_str);
  saved_mac_node4_str = preferences.getString("mac_node4", saved_mac_node4_str);
  preferences.end();

  Serial.println("MAC config ditemukan:");
  Serial.println("MAC Node 2: " + saved_mac_node2_str);
  Serial.println("MAC Node 3: " + saved_mac_node3_str);
  Serial.println("MAC Node 4: " + saved_mac_node4_str);

  macStrToBytes(saved_mac_node2_str, mac_node2);
  macStrToBytes(saved_mac_node3_str, mac_node3);
  macStrToBytes(saved_mac_node4_str, mac_node4);
}

void loadAlatConfig() {
  preferences.begin("alat-config", true);
  alat_ke = preferences.getInt("alat_ke", 1); // default 1 jika belum ada
  preferences.end();
  Serial.println("Alat config ditemukan: alat_ke = " + String(alat_ke));
}

// Fungsi untuk mereset konfigurasi
void resetWiFiConfig() {
  preferences.begin("wifi-config", false);
  preferences.clear();
  preferences.end();
  Serial.println("WiFi config telah direset");
}

void resetAccountConfig() {
  preferences.begin("account-config", false);
  preferences.clear();
  preferences.end();
  Serial.println("Account config telah direset");
}

void resetAlatConfig() {
  preferences.begin("alat-config", false);
  preferences.clear();
  preferences.end();
  Serial.println("Alat config telah direset");
}

// ========== Setup ==========
void setup() {
  Serial.begin(115200);
  Sender.begin(115200, SERIAL_8N1, Sender_Txd_pin, Sender_Rxd_pin);

  pinMode(MAXWATER_PIN, INPUT_PULLUP);
  pinMode(MINWATER_PIN, INPUT_PULLUP);
  pinMode(RESET_PIN, INPUT_PULLUP);
  pinMode(RESETWA_PIN, INPUT_PULLUP);
  pinMode(MODE_PIN, INPUT_PULLUP);

  delay(100);

  bool skipWiFiManager = false;

  if (digitalRead(MODE_PIN) == LOW) {
    Serial.println("Tombol MODE ditekan: Lewati WiFiManager, masuk ke mode ESP-NOW + UART langsung");
    skipWiFiManager = true;
  }

  // Cek tombol reset saat startup
  if (digitalRead(RESET_PIN) == LOW) {
    Serial.println("Tombol reset ditekan, reset konfigurasi...");
    resetWiFiConfig();
    resetAccountConfig();
    delay(1000); // Debounce
  }

  // Load konfigurasi yang tersimpan
  loadWiFiConfig();
  loadAccountConfig();
  loadMacConfig();
  loadAlatConfig();

  if (skipWiFiManager) {
    WiFi.disconnect(true, true);
    delay(1000);
    WiFi.mode(WIFI_STA);

    if (esp_now_init() != ESP_OK) {
      Serial.println("Gagal inisialisasi ESP-NOW");
      return;
    }
    esp_now_register_recv_cb(cb_terima);

    Wire.begin();
    sht.begin();

    Sender.println("");
    Sender.println("OFFLINE");
    delay(500);

    return; // Lewati sisa setup
  }

  WiFiManager wifiManager;
  
  // Hanya jika belum ada konfigurasi yang tersimpan
  if ((saved_ssid == "" || saved_password == "") && !skipWiFiManager) {

    WiFiManagerParameter custom_email("email", "Email", saved_email.c_str(), 40);
    WiFiManagerParameter custom_app_pass("app_pass", "App Password", saved_app_password.c_str(), 20);
    WiFiManagerParameter custom_alat_ke("alat_ke", "Alat ke", String(alat_ke).c_str(), 3);
    WiFiManagerParameter custom_mac_node2("mac_node2", "MAC Node 2 (XX:XX:XX:XX:XX:XX)", saved_mac_node2_str.c_str(), 17);
    WiFiManagerParameter custom_mac_node3("mac_node3", "MAC Node 3 (XX:XX:XX:XX:XX:XX)", saved_mac_node3_str.c_str(), 17);
    WiFiManagerParameter custom_mac_node4("mac_node4", "MAC Node 4 (XX:XX:XX:XX:XX:XX)", saved_mac_node4_str.c_str(), 17);
    
    wifiManager.addParameter(&custom_email);
    wifiManager.addParameter(&custom_app_pass);
    wifiManager.addParameter(&custom_alat_ke);
    wifiManager.addParameter(&custom_mac_node2);
    wifiManager.addParameter(&custom_mac_node3);
    wifiManager.addParameter(&custom_mac_node4);
    wifiManager.setSaveConfigCallback(saveConfigCallback);

    // Timeout 5 menit
    wifiManager.setConfigPortalTimeout(300);
    
    if (wifiManager.autoConnect("SWABHUM")) {
      // Koneksi sukses, baru ambil input dari parameter
      saved_email = custom_email.getValue();
      saved_app_password = custom_app_pass.getValue();
      alat_ke = String(custom_alat_ke.getValue()).toInt();

      saved_mac_node2_str = String(custom_mac_node2.getValue());
      saved_mac_node3_str = String(custom_mac_node3.getValue());
      saved_mac_node4_str = String(custom_mac_node4.getValue());

      macStrToBytes(saved_mac_node2_str, mac_node2);
      macStrToBytes(saved_mac_node3_str, mac_node3);
      macStrToBytes(saved_mac_node4_str, mac_node4);
      
      saveWiFiConfig();
      saveAccountConfig();
      saveMacConfig();
      saveAlatConfig();
    } else {
      // Gagal atau timeout: JANGAN AKSES custom_xxx.getValue()
      Serial.println("Gagal konek dan timeout. Masuk Mode Offline");
      delay(1000);
      Sender.println("");
      Sender.print("OFFLINE");
    }


  } else if (!skipWiFiManager) {
    // Coba konek dengan konfigurasi yang tersimpan
    WiFi.begin(saved_ssid.c_str(), saved_password.c_str());
    Serial.println("Mencoba konek ke WiFi tersimpan: " + saved_ssid);

    unsigned long startTime = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startTime < 20000) { // Timeout 20 detik
      delay(500);
      Serial.print(".");
    }

    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("\nGagal konek ke WiFi tersimpan. Buka portal config...");
      
      WiFiManager wifiManager;
      WiFiManagerParameter custom_email("email", "Email", saved_email.c_str(), 40);
      WiFiManagerParameter custom_app_pass("app_pass", "App Password", saved_app_password.c_str(), 20);
      WiFiManagerParameter custom_alat_ke("alat_ke", "Alat ke", String(alat_ke).c_str(), 3);
      WiFiManagerParameter custom_mac_node2("mac_node2", "MAC Node 2 (XX:XX:XX:XX:XX:XX)", saved_mac_node2_str.c_str(), 17);
      WiFiManagerParameter custom_mac_node3("mac_node3", "MAC Node 3 (XX:XX:XX:XX:XX:XX)", saved_mac_node3_str.c_str(), 17);
      WiFiManagerParameter custom_mac_node4("mac_node4", "MAC Node 4 (XX:XX:XX:XX:XX:XX)", saved_mac_node4_str.c_str(), 17);
      
      wifiManager.addParameter(&custom_email);
      wifiManager.addParameter(&custom_app_pass);
      wifiManager.addParameter(&custom_alat_ke);
      wifiManager.addParameter(&custom_mac_node2);
      wifiManager.addParameter(&custom_mac_node3);
      wifiManager.addParameter(&custom_mac_node4);
      wifiManager.setSaveConfigCallback(saveConfigCallback);
      
      wifiManager.setConfigPortalTimeout(300);

      if (!wifiManager.startConfigPortal("SWABHUM")) {
        Serial.println("Gagal konek WiFi dan timeout. Masuk Mode Offline");
        delay(1000);
        Sender.println("");
        Sender.print("OFFLINE");
      }

      // Simpan data baru jika ada perubahan
      saved_email = custom_email.getValue();
      saved_app_password = custom_app_pass.getValue();
      alat_ke = String(custom_alat_ke.getValue()).toInt();
      saved_mac_node2_str = String(custom_mac_node2.getValue());
      saved_mac_node3_str = String(custom_mac_node3.getValue());
      saved_mac_node4_str = String(custom_mac_node4.getValue());

      macStrToBytes(saved_mac_node2_str, mac_node2);
      macStrToBytes(saved_mac_node3_str, mac_node3);
      macStrToBytes(saved_mac_node4_str, mac_node4);
      
      // Simpan semua konfigurasi
      saveWiFiConfig();
      saveAccountConfig();
      saveMacConfig();
      saveAlatConfig();
    }
    
    Serial.println("\nBerhasil konek ke WiFi tersimpan!");
  }

  // Kirim data konfigurasi via UART
  Sender.println("");
  Sender.print("SSID:"); Sender.print(WiFi.SSID());
  Sender.print("|Password:"); Sender.println(WiFi.psk());
  delay(500);

  Sender.print("Email:"); Sender.print(saved_email);
  Sender.print("|App Password:"); Sender.println(saved_app_password);
  delay(500);

  // Tambahkan pengiriman alatKe
  Sender.print("AlatKe:"); Sender.println(alat_ke);  // pastikan 'alatKe' sudah diset nilainya
  delay(500);

  // Nonaktifkan WiFi dan ganti ke ESP-NOW
  WiFi.disconnect(true, true);
  delay(1000);
  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK) {
    Serial.println("Gagal inisialisasi ESP-NOW");
    return;
  }

  esp_now_register_recv_cb(cb_terima);

  Wire.begin();
  sht.begin();
}

// ========== Loop ==========
void loop() {

  if (digitalRead(RESET_PIN) == LOW) {
    Serial.println("Tombol reset ditekan, reset konfigurasi dan restart...");
    resetWiFiConfig();
    delay(1000);
    ESP.restart();
  }

  unsigned long current_time = millis();

  if (current_time - last_received_device2 > 5000) {
    Serial.println("NODE 2 (ESP8266 (1)) tidak mengirim data!");
    data_node2.temperature = 0.00;
    data_node2.humidity = 0.00;
    node_status[1] = 0; // Node 2 tidak aktif
  } else {
    node_status[1] = 1; // Node 2 aktif
  }


  if (current_time - last_received_device3 > 5000) {
    Serial.println("NODE 3 (ESP8266 (2)) tidak mengirim data!");
    data_node3.temperature = 0.00;
    data_node3.humidity = 0.00;
    node_status[2] = 0; // Node 3 tidak aktif
  } else {
    node_status[2] = 1; // Node 3 aktif
  }

  if (current_time - last_received_device4 > 5000) {
    Serial.println("NODE 4 (ESP8266 (generic)) tidak mengirim data!");
    data_node4.temperature = 0.00;
    data_node4.humidity = 0.00;
    node_status[3] = 0; // Node 4 tidak aktif
  } else {
    node_status[3] = 1; // Node 4 aktif
  }

  // Baca SHT Sensor
  sht.read();
  float shtTemp = sht.getTemperature();
  float shtHum = sht.getHumidity();

  float shtTempCal = (shtTemp - (-3.8309)) / 1.1515;
  float shtHumCal  = (shtHum - 10.247) / 0.9056;

  if (!isnan(shtTemp) && !isnan(shtHum)) {
    data_node1.temperature = shtTempCal;
    data_node1.humidity = shtHumCal;
    node_status[0] = 1;
  } else {
    data_node1.temperature = 0.00;
    data_node1.humidity = 0.00;
    node_status[0] = 0;
  }

  
  bool MAXWATER = digitalRead(MAXWATER_PIN) == LOW;
  bool MINWATER = digitalRead(MINWATER_PIN) == LOW;

  // Hitung rata-rata hanya dari data valid
  float temp_sum = 0, hum_sum = 0;
  int valid_nodes = 0;

  struct_message nodes[] = {data_node1, data_node2, data_node3, data_node4};

  for (int i = 0; i < 4; i++) {
    float t = nodes[i].temperature;
    float h = nodes[i].humidity;
    if (!isnan(t) && !isnan(h) && t > 0 && h > 0) {
      temp_sum += t;
      hum_sum += h;
      valid_nodes++;
    }
  }

  if (valid_nodes > 0) {
    data_average.temperature = temp_sum / valid_nodes;
    data_average.humidity = hum_sum / valid_nodes;
  } else {
    data_average.temperature = 0.00;
    data_average.humidity = 0.00;
  }

  // Kirim data via UART
  Sender.print(data_node1.temperature); Sender.print(", ");
  Sender.print(data_node2.temperature); Sender.print(", ");
  Sender.print(data_node3.temperature); Sender.print(", ");
  Sender.print(data_node4.temperature); Sender.print(", ");
  Sender.print(data_average.temperature); Sender.print(" | ");

  Sender.print(data_node1.humidity); Sender.print(", ");
  Sender.print(data_node2.humidity); Sender.print(", ");
  Sender.print(data_node3.humidity); Sender.print(", ");
  Sender.print(data_node4.humidity); Sender.print(", ");
  Sender.print(data_average.humidity); Sender.print(" | ");

  Sender.print(MAXWATER ? 1 : 0); Sender.print(", ");
  Sender.print(MINWATER ? 1 : 0); Sender.print(" | ");

  Sender.print(alat_ke); Sender.print(" | ");

  Sender.print(node_status[0]); Sender.print(", ");
  Sender.print(node_status[1]); Sender.print(", ");
  Sender.print(node_status[2]); Sender.print(", ");
  Sender.println(node_status[3]);

  // Debug Serial
  Serial.println("................");
  Serial.print("Temperature: ");
  Serial.print(data_node1.temperature); Serial.print(", ");
  Serial.print(data_node2.temperature); Serial.print(", ");
  Serial.print(data_node3.temperature); Serial.print(", ");
  Serial.print(data_node4.temperature); Serial.print(", ");
  Serial.println(data_average.temperature);

  Serial.print("Humidity: ");
  Serial.print(data_node1.humidity); Serial.print(", ");
  Serial.print(data_node2.humidity); Serial.print(", ");
  Serial.print(data_node3.humidity); Serial.print(", ");
  Serial.print(data_node4.humidity); Serial.print(", ");
  Serial.println(data_average.humidity);

  Serial.print("ketinggian air: ");
  Serial.print(MAXWATER ? 1 : 0);
  Serial.print(", ");
  Serial.println(MINWATER ? 1 : 0);

  Serial.println("Alat ke: " + String(alat_ke));

  Serial.println("Jumlah node digunakan: " + String(valid_nodes));

  Serial.print("Node Status: ");
  Serial.print("Node1="); Serial.print(node_status[0]); Serial.print(", ");
  Serial.print("Node2="); Serial.print(node_status[1]); Serial.print(", ");
  Serial.print("Node3="); Serial.print(node_status[2]); Serial.print(", ");
  Serial.print("Node4="); Serial.println(node_status[3]);

  // Tombol reset ESP
  if (digitalRead(RESETWA_PIN) == LOW) {
    ESP.restart();
  }

  delay(1000);
}