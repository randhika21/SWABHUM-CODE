#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <time.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>

// Firebase Addons
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

// Firebase credentials
#define API_KEY "AIzaSyBVn18qGtv0ir75ZpMTr1xaDPhlN8CrFgQ"
#define DATABASE_URL "https://swabhum-default-rtdb.asia-southeast1.firebasedatabase.app/"

Preferences preferences;

// Output pins
const int output1 = 13;//kipas
const int output2 = 14;//humidifier
const int output3 = 27;//solenoid valve
const int output4 = 26; // Output indikator notifikasi siap

// Input Tombol (Pull-Up)
const int bselect = 32;  // pin selector threshold
const int bup = 33;        // pin naik nilai
const int bdown = 25;      // pin turun nilai
const int bmode = 23; // pin toggle auto/manual

const int mode_otomatis = 5;
int thresholdSelector = 0; // 0: max T, 1: min T, 2: max H, 3: min H
bool modeAutoOffline = true;
unsigned long lastButtonPress = 0;

bool notifNode1Enabled = true;
bool notifNode2Enabled = true;
bool notifNode3Enabled = true;
bool notifNode4Enabled = true;
bool offlineMode = false;

// LCD
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Serial Receiver (UART2)
HardwareSerial Receiver(2);
#define Receiver_Txd_pin 17
#define Receiver_Rxd_pin 16

// Firebase objects
FirebaseData stream;
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;
unsigned long sendDataPrevMillis = 0;

// Firebase paths
String uid;
String databasePath;
String tempmonPath, hummonPath, temp1monPath, hum1monPath, temp2monPath, hum2monPath, temp3monPath, hum3monPath, temp4monPath, hum4monPath, watermonPath;
String tempPath = "/temperature", humPath = "/humidity";
String temp1Path = "/temperature1", hum1Path = "/humidity1";
String temp2Path = "/temperature2", hum2Path = "/humidity2";
String temp3Path = "/temperature3", hum3Path = "/humidity3";
String temp4Path = "/temperature4", hum4Path = "/humidity4";
String fanstatePath = "/fan", humistatePath = "/humidifier", solestatePath = "/solenoid";
String waterPath = "/water";
String timePath = "/timestamp";
String output1Path, output2Path, output3Path, output4Path, listenerPath, sensorPath;

FirebaseJson json;

// Variabel WiFi dinamis
String receivedSSID = "";
String receivedPASS = "";
bool wifiConnected = false;
String receivedEmail = "";
String receivedAppPassword = "";

// Variable UART
float temperature = 0, temperature1 = 0, temperature2 = 0, temperature3 = 0, temperature4 = 0;
float humidity = 0, humidity1 = 0, humidity2 = 0, humidity3 = 0, humidity4 = 0;
int maxwater = 0, minwater = 0;
int maxthresholdTemp = 0, minthresholdTemp = 0, maxthresholdHum = 0, minthresholdHum = 0;
int alatKe = 0;
bool dataReceived = false;
String water = "";
int node_status1 = 1, node_status2 = 1, node_status3 = 1, node_status4 = 1;

// NTP Server & zona waktu
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 7 * 3600; // WIB (GMT+7)
const int daylightOffset_sec = 0;

// Variable Notification WA
bool notificationsEnabled = true;
String phoneNumber = "087742132626";   // default WA
unsigned long alertInterval = 1800000; // default 30 menit
unsigned long lastTempAlertTime = 0;
unsigned long lastHumAlertTime = 0;
unsigned long lastWaterAlertTime = 0;
unsigned long lastNode1ErrorTime = 0;
unsigned long lastNode2ErrorTime = 0;
unsigned long lastNode3ErrorTime = 0;
unsigned long lastNode4ErrorTime = 0;

float lastSentTemp = 0, lastSentHum = 0;
float lastSentTemp1 = 0, lastSentHum1 = 0;
float lastSentTemp2 = 0, lastSentHum2 = 0;
float lastSentTemp3 = 0, lastSentHum3 = 0;
float lastSentTemp4 = 0, lastSentHum4 = 0;
String lastSentWater = "";
unsigned long lastForcedSendTime = 0;
const unsigned long minSendInterval = 50000; // 50 seconds in milliseconds
const float minChangeThreshold = 0.01; // Minimum change to trigger immediate send

// ================== WiFi Dinamis ===================
void initWiFi(String ssid, String pass) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Connecting");
  lcd.setCursor(0, 1);
  lcd.print("to WiFi...");
  WiFi.begin(ssid.c_str(), pass.c_str());

  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startTime < 15000) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    lcd.clear();
    lcd.print("WiFi Connected!");
    Serial.println("\nWiFi connected to: " + ssid);
    Serial.println(WiFi.localIP());
  } else {
    wifiConnected = false;
    lcd.clear();
    lcd.print("WiFi Failed!");
    Serial.println("WiFi connection failed.");
  }

  delay(2000);
  lcd.clear();
}

// ============ Firebase Stream Callback ============

// Callback function that runs on database changes
void streamCallback(FirebaseStream data) {
  Serial.printf("stream path, %s\nevent path, %s\ndata type, %s\nevent type, %s\n\n",
                data.streamPath().c_str(),
                data.dataPath().c_str(),
                data.dataType().c_str(),
                data.eventType().c_str());
  printResult(data);
  Serial.println();

  // Get the path that triggered the function
  String streamPath = String(data.dataPath());

  // When it first runs, it is triggered on the root (/) path
  if (data.dataTypeEnum() == fb_esp_rtdb_data_type_json) {
    FirebaseJson *json = data.to<FirebaseJson *>();
    FirebaseJsonData result;

    // Get the digital output1 value
    if (json->get(result, "/digital/" + String(output1), false)) {
      bool state = result.to<bool>();
      digitalWrite(output1, state);
    }

    if (json->get(result, "/digital/" + String(output2), false)) {
      bool state = result.to<bool>();
      digitalWrite(output2, state);
    }
    
    if (json->get(result, "/digital/" + String(output3), false)) {
      bool state = result.to<bool>();
      digitalWrite(output3, state);
    }

    if (json->get(result, "/digital/" + String(output4), false)) {
      bool state = result.to<bool>();
      digitalWrite(mode_otomatis, state);
    }

    // Get the digital mode_otomatis value
    if (json->get(result, "/digital/" + String(mode_otomatis), false)) {
      bool state = result.to<bool>();
      digitalWrite(mode_otomatis, state);
    }

    // Get the maxthresholdTemp value
    if (json->get(result, "/maxthresholdTemp", false)) {
      maxthresholdTemp = result.to<int>();  // Store the maxthresholdTemp value
      Serial.print("maxthresholdTemp: ");
      Serial.println(maxthresholdTemp);
      preferences.begin("thresholds", false);
      preferences.putInt("maxTemp", maxthresholdTemp);
      preferences.end();
    }

    // Get the minthresholdTemp value
    if (json->get(result, "/minthresholdTemp", false)) {
      minthresholdTemp = result.to<int>();  // Store the minthresholdTemp value
      Serial.print("minthresholdTemp: ");
      Serial.println(minthresholdTemp);
      preferences.begin("thresholds", false);
      preferences.putInt("minTemp", minthresholdTemp);
      preferences.end();
    }

    // Get the maxthresholdHum value
    if (json->get(result, "/maxthresholdHum", false)) {
      maxthresholdHum = result.to<int>();  // Store the maxthresholdHum value
      Serial.print("maxthresholdHum: ");
      Serial.println(maxthresholdHum);
      preferences.begin("thresholds", false);
      preferences.putInt("maxHum", maxthresholdHum);
      preferences.end();
    }

    // Get the minthresholdHum value
    if (json->get(result, "/minthresholdHum", false)) {
      minthresholdHum = result.to<int>();  // Store the minthresholdHum value
      Serial.print("minthresholdHum: ");
      Serial.println(minthresholdHum);
      preferences.begin("thresholds", false);
      preferences.putInt("minHum", minthresholdHum);
      preferences.end();
    }

    if (json->get(result, "/notificationSettings/phoneNumber", false)) {
      phoneNumber = result.to<String>();
      Serial.print("PhoneNumber updated: ");
      Serial.println(phoneNumber);
    }

    if (json->get(result, "/notificationSettings/enable", false)) {
      notificationsEnabled = result.to<bool>();
      Serial.print("notificationsEnabled updated: ");
      Serial.println(notificationsEnabled);
    }

    if (json->get(result, "/notificationSettings/customDelay", false)) {
      alertInterval = result.to<int>();
      Serial.print("alertInterval updated: ");
      Serial.println(alertInterval);
    }

    if (json->get(result, "/notificationSettings/node1", false)) {
      notifNode1Enabled = result.to<bool>();
      Serial.print("notifNode1Enabled: ");
      Serial.println(notifNode1Enabled);
    }

    if (json->get(result, "/notificationSettings/node2", false)) {
      notifNode2Enabled = result.to<bool>();
      Serial.print("notifNode2Enabled: ");
      Serial.println(notifNode2Enabled);
    }

    if (json->get(result, "/notificationSettings/node3", false)) {
      notifNode3Enabled = result.to<bool>();
      Serial.print("notifNode3Enabled: ");
      Serial.println(notifNode3Enabled);
    }

    if (json->get(result, "/notificationSettings/node4", false)) {
      notifNode4Enabled = result.to<bool>();
      Serial.print("notifNode4Enabled: ");
      Serial.println(notifNode4Enabled);
    }
  }

  // Check for changes in the digital output values
  if (streamPath.indexOf("/digital/") >= 0) {
    int stringLen = streamPath.length();
    int lastSlash = streamPath.lastIndexOf("/");
    String gpio = streamPath.substring(lastSlash + 1, stringLen);
    Serial.print("DIGITAL GPIO: ");
    Serial.println(gpio);
    if (data.dataType() == "int") {
      bool gpioState = data.intData();
      Serial.print("VALUE: ");
      Serial.println(gpioState);
      digitalWrite(gpio.toInt(), gpioState);
    }
    Serial.println();
  }

  // Check for changes in the message
  else if (streamPath.indexOf("/maxthresholdTemp") >= 0) {
    if (data.dataType() == "int") {
      maxthresholdTemp = data.intData();
      Serial.print("maxthresholdTemp: ");
      Serial.println(maxthresholdTemp);

      // Simpan
      preferences.begin("thresholds", false);
      preferences.putInt("maxTemp", maxthresholdTemp);
      preferences.end();
    }
  }

  // Check for changes in the message
  else if (streamPath.indexOf("/minthresholdTemp") >= 0) {
    if (data.dataType() == "int") {
      minthresholdTemp = data.intData();
      Serial.print("minthresholdTemp: ");
      Serial.println(minthresholdTemp);

      // Simpan
      preferences.begin("thresholds", false);
      preferences.putInt("minTemp", minthresholdTemp);
      preferences.end();
    }
  }

  // Check for changes in the message
  else if (streamPath.indexOf("/maxthresholdHum") >= 0) {
    if (data.dataType() == "int") {
      maxthresholdHum = data.intData();
      Serial.print("maxthresholdHum: ");
      Serial.println(maxthresholdHum);

      // Simpan
      preferences.begin("thresholds", false);
      preferences.putInt("maxHum", maxthresholdHum);
      preferences.end();
    }
  }

  // Check for changes in the message
  else if (streamPath.indexOf("/minthresholdHum") >= 0) {
    if (data.dataType() == "int") {
      minthresholdHum = data.intData();
      Serial.print("minthresholdHum: ");
      Serial.println(minthresholdHum);

      // Simpan
      preferences.begin("thresholds", false);
      preferences.putInt("minHum", minthresholdHum);
      preferences.end();
    }
  }

  else if (streamPath.indexOf("/notificationSettings/customDelay") >= 0) {
    if (data.dataType() == "int") {
      alertInterval = data.intData();
      Serial.print("alertInterval updated: ");
      Serial.println(alertInterval);
    }
  }

  else if (streamPath.indexOf("/notificationSettings/enable") >= 0) {
    if (data.dataType() == "boolean") {
      notificationsEnabled = data.boolData();
      Serial.print("notificationsEnabled updated: ");
      Serial.println(notificationsEnabled);
    }
  }

  else if (streamPath.indexOf("/notificationSettings/phoneNumber") >= 0) {
    if (data.dataType() == "string") {
      phoneNumber = data.stringData();
      Serial.print("phoneNumber updated: ");
      Serial.println(phoneNumber);
    }
  }

  else if (streamPath.indexOf("/notificationSettings/node1") >= 0) {
    if (data.dataType() == "boolean") {
      notifNode1Enabled = data.boolData();
      Serial.print("notifNode1Enabled updated: ");
      Serial.println(notifNode1Enabled);
    }
  }

  else if (streamPath.indexOf("/notificationSettings/node2") >= 0) {
    if (data.dataType() == "boolean") {
      notifNode2Enabled = data.boolData();
      Serial.print("notifNode2Enabled updated: ");
      Serial.println(notifNode2Enabled);
    }
  }

  else if (streamPath.indexOf("/notificationSettings/node3") >= 0) {
    if (data.dataType() == "boolean") {
      notifNode3Enabled = data.boolData();
      Serial.print("notifNode3Enabled updated: ");
      Serial.println(notifNode3Enabled);
    }
  }

  else if (streamPath.indexOf("/notificationSettings/node4") >= 0) {
    if (data.dataType() == "boolean") {
      notifNode4Enabled = data.boolData();
      Serial.print("notifNode4Enabled updated: ");
      Serial.println(notifNode4Enabled);
    }
  }

  Serial.printf("Received stream payload size: %d (Max. %d)\n\n", data.payloadLength(), data.maxPayloadLength());
}

void streamTimeoutCallback(bool timeout) {
  if (timeout) Serial.println("Stream timeout, resuming...");
  if (!stream.httpConnected()) {
    Serial.printf("Error: %d, %s\n", stream.httpCode(), stream.errorReason().c_str());
  }
}

void sendWA(String phone, String message) {
  const char* host = "api.fonnte.com";
  const int httpsPort = 443;
  const char* token = "SYisRAMvd6YjmdkWvGnM"; // Ganti jika token berubah

  WiFiClientSecure client;
  client.setInsecure();  // Non-produktif, untuk testing

  if (!client.connect(host, httpsPort)) {
    Serial.println("Fonnte connection failed");
    return;
  }

  String url = "/send";
  String postData = "target=" + phone + "&message=" + message;

  client.println("POST " + url + " HTTP/1.1");
  client.println("Host: " + String(host));
  client.println("Authorization: " + String(token)); // Gunakan "Bearer <token>" jika diminta
  client.println("Content-Type: application/x-www-form-urlencoded");
  client.println("Content-Length: " + String(postData.length()));
  client.println();
  client.print(postData);

  Serial.println("WA Notification Sent:");
  Serial.println(postData);

  while (client.connected()) {
    String line = client.readStringUntil('\n');
    if (line == "\r") break;
  }

  String response;
  while (client.available()) {
    response += client.readString();
  }

  Serial.println("Fonnte Response:");
  Serial.println(response);
}

// ====================== SETUP ======================
void setup() {
  Serial.begin(115200);
  Receiver.begin(115200, SERIAL_8N1, Receiver_Txd_pin, Receiver_Rxd_pin);

  lcd.init();
  lcd.backlight();
  Wire.begin();

  pinMode(output1, OUTPUT);
  pinMode(output2, OUTPUT);
  pinMode(output3, OUTPUT);
  pinMode(output4, OUTPUT);
  digitalWrite(output4, HIGH);
  
  // Pin tombol
  pinMode(mode_otomatis, OUTPUT);
  pinMode(bselect, INPUT_PULLUP); // selector
  pinMode(bup, INPUT_PULLUP); // up
  pinMode(bdown, INPUT_PULLUP); // down
  pinMode(bmode, INPUT_PULLUP);  // mode auto/manual toggle                   

  // Terima SSID, Password, Email, dan App Password dari UART
  String line;
  bool ssidReceived = false;
  bool emailReceived = false;
  bool alatKeReceived = false;
  bool offlineReceived = false;

  unsigned long uartTimeout = millis();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Menunggu Data...");
  lcd.setCursor(0, 1);
  lcd.print("WiFi & Email");

  // Buka namespace penyimpanan "thresholds"
  preferences.begin("thresholds", true);  // true = read-only

  // Baca nilai yang tersimpan, atau pakai default jika belum pernah disimpan
  maxthresholdTemp = preferences.getInt("maxTemp", 26);
  minthresholdTemp = preferences.getInt("minTemp", 29);
  maxthresholdHum  = preferences.getInt("maxHum", 75);
  minthresholdHum  = preferences.getInt("minHum", 95);

  preferences.end();

  Serial.println("Loaded thresholds from storage:");
  Serial.printf("TMin=%d TMax=%d HMin=%d HMax=%d\n",
                minthresholdTemp, maxthresholdTemp, minthresholdHum, maxthresholdHum);

  while (millis() - uartTimeout < 310000) {  // timeout 5 menit
    if (Receiver.available()) {
      line = Receiver.readStringUntil('\n');
      line.trim();

      Serial.println("UART Line: " + line); // DEBUG

      if (line == "OFFLINE") {
          offlineMode = true;
          offlineReceived = true;
          Serial.println("OFFLINE MODE RECEIVED IN SETUP");
          lcd.clear();
          lcd.print("OFFLINE MODE");
          break; // keluar dari loop UART
      }

      if (!ssidReceived && line.startsWith("SSID:") && line.indexOf("Password:") != -1) {
        int ssidStart = line.indexOf("SSID:") + 5;
        int passStart = line.indexOf("Password:");
        receivedSSID = line.substring(ssidStart, line.indexOf('|'));
        receivedSSID.trim();
        receivedPASS = line.substring(passStart + 9);
        receivedPASS.trim();
        ssidReceived = true;
      }

      if (!emailReceived && line.startsWith("Email:") && line.indexOf("App Password:") != -1) {
        int emailStart = line.indexOf("Email:") + 6;
        int passAppStart = line.indexOf("App Password:");
        receivedEmail = line.substring(emailStart, line.indexOf('|'));
        receivedEmail.trim();
        receivedAppPassword = line.substring(passAppStart + 13);
        receivedAppPassword.trim();
        emailReceived = true;
      }

      if (!alatKeReceived && line.startsWith("AlatKe:")) {
        alatKe = line.substring(7).toInt();
        alatKeReceived = true;
        Serial.print("AlatKe received: ");
        Serial.println(alatKe);
      }

      // Keluar kalau semua sudah diterima
      if (ssidReceived && emailReceived && alatKeReceived) break;
    }
  }

  if (offlineMode) {
      Serial.println("Skipping WiFi and Firebase setup (OFFLINE MODE).");
      lcd.clear();
      lcd.print("OFFLINE MODE");
      delay(2000);
      return; // keluar dari setup()
  }

  Serial.println("SSID: " + receivedSSID);
  Serial.println("PASS: " + receivedPASS);
  Serial.println("EMAIL: " + receivedEmail);
  Serial.println("APP PASS: " + receivedAppPassword);

  initWiFi(receivedSSID, receivedPASS);
  if (!wifiConnected) {
    lcd.print("Check SSID/Pass");
    while (true);
  }

  // Setup Firebase
  config.api_key = API_KEY;
  auth.user.email = receivedEmail;
  auth.user.password = receivedAppPassword;
  config.database_url = DATABASE_URL;
  config.token_status_callback = tokenStatusCallback;

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  fbdo.setResponseSize(4096);

  while ((auth.token.uid) == "") {
    delay(1000);
    Serial.print(".");
  }
  
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    Serial.println("Failed to obtain time");
    return;
  }

  uid = auth.token.uid.c_str();
  databasePath = "/UsersData/" + uid + "/devices/" + String(alatKe);
  listenerPath = databasePath + "/outputs/";
  tempmonPath = databasePath + "/monitoring/temperature";
  hummonPath = databasePath + "/monitoring/humidity";
  temp1monPath = databasePath + "/monitoring/temperature1";
  hum1monPath = databasePath + "/monitoring/humidity1";
  temp2monPath = databasePath + "/monitoring/temperature2";
  hum2monPath = databasePath + "/monitoring/humidity2";
  temp3monPath = databasePath + "/monitoring/temperature3";
  hum3monPath = databasePath + "/monitoring/humidity3";
  temp4monPath = databasePath + "/monitoring/temperature4";
  hum4monPath = databasePath + "/monitoring/humidity4";
  watermonPath = databasePath + "/monitoring/water";
  output1Path = databasePath + "/outputs/digital/13";
  output2Path = databasePath + "/outputs/digital/14";
  output3Path = databasePath + "/outputs/digital/27";
  output4Path = databasePath + "/outputs/digital/26";
  sensorPath = databasePath + "/sensor/";

  if (!Firebase.RTDB.beginStream(&stream, listenerPath.c_str())) {
    Serial.printf("Stream error: %s\n", stream.errorReason().c_str());
  }

  Firebase.RTDB.setStreamCallback(&stream, streamCallback, streamTimeoutCallback);

}

// ======================= LOOP =======================
void loop() {

  if (offlineMode) {
    // Debounce
    unsigned long now = millis();
    if (now - lastButtonPress > 300) {
      if (digitalRead(bmode) == LOW) {
        modeAutoOffline = !modeAutoOffline;
        Serial.print("Mode Auto/Manual sekarang: ");
        Serial.println(modeAutoOffline ? "AUTO" : "MANUAL");
        lastButtonPress = now;
      }

      if (digitalRead(bselect) == LOW) {
        thresholdSelector = (thresholdSelector + 1) % 4;
        Serial.print("Selector sekarang: ");
        switch (thresholdSelector) {
          case 0: Serial.println("TMax"); 
                  lcd.clear();
                  lcd.setCursor(0,0);
                  lcd.print("Set TMax");
                  delay(1000);
                  break;
          case 1: Serial.println("TMin"); 
                  lcd.clear();
                  lcd.setCursor(0,0);
                  lcd.print("Set TMin");
                  delay(1000);
                  break;
          case 2: Serial.println("HMax");
                  lcd.clear();
                  lcd.setCursor(0,0);
                  lcd.print("Set HMax");
                  delay(1000);
                  break;
          case 3: Serial.println("HMin");
                  lcd.clear();
                  lcd.setCursor(0,0);
                  lcd.print("Set HMin");
                  delay(1000);
                  break;
        }
        lastButtonPress = now;
      }

      if (digitalRead(bup) == LOW) {
        // Tombol UP
        switch (thresholdSelector) {
          case 0:
            maxthresholdTemp++;
            Serial.print("TMax naik: ");
            Serial.println(maxthresholdTemp);
            preferences.begin("thresholds", false);
            preferences.putInt("maxTemp", maxthresholdTemp);
            preferences.end();
            lcd.clear();
            lcd.setCursor(0,0);
            lcd.print("Set TMax = ");
            lcd.print(maxthresholdTemp);
            lcd.print("C");
            delay(1000);
            break;

          case 1:
            minthresholdTemp++;
            Serial.print("TMin naik: ");
            Serial.println(minthresholdTemp);
            preferences.begin("thresholds", false);
            preferences.putInt("minTemp", minthresholdTemp);
            preferences.end();
            lcd.clear();
            lcd.setCursor(0,0);
            lcd.print("Set TMin = ");
            lcd.print(minthresholdTemp);
            lcd.print("C");
            delay(1000);
            break;

          case 2:
            maxthresholdHum++;
            Serial.print("HMax naik: ");
            Serial.println(maxthresholdHum);
            preferences.begin("thresholds", false);
            preferences.putInt("maxHum", maxthresholdHum);
            preferences.end();
            lcd.clear();
            lcd.setCursor(0,0);
            lcd.print("Set HMax = ");
            lcd.print(maxthresholdHum);
            lcd.print("%");
            delay(1000);
            break;

          case 3:
            minthresholdHum++;
            Serial.print("HMin naik: ");
            Serial.println(minthresholdHum);
            preferences.begin("thresholds", false);
            preferences.putInt("minHum", minthresholdHum);
            preferences.end();
            lcd.clear();
            lcd.setCursor(0,0);
            lcd.print("Set HMin = ");
            lcd.print(minthresholdHum);
            lcd.print("%");
            delay(1000);
            break;
        }
        lastButtonPress = now;
      }

      if (digitalRead(bdown) == LOW) {
        // Tombol DOWN
        switch (thresholdSelector) {
          case 0:
            if (maxthresholdTemp > 0) maxthresholdTemp--;
            Serial.print("TMax turun: ");
            Serial.println(maxthresholdTemp);
            preferences.begin("thresholds", false);
            preferences.putInt("maxTemp", maxthresholdTemp);
            preferences.end();
            lcd.clear();
            lcd.setCursor(0,0);
            lcd.print("Set TMax = ");
            lcd.print(maxthresholdTemp);
            lcd.print("C");
            break;

          case 1:
            if (minthresholdTemp > 0) minthresholdTemp--;
            Serial.print("TMin turun: ");
            Serial.println(minthresholdTemp);
            preferences.begin("thresholds", false);
            preferences.putInt("minTemp", minthresholdTemp);
            preferences.end();
            lcd.clear();
            lcd.setCursor(0,0);
            lcd.print("Set TMin = ");
            lcd.print(minthresholdTemp);
            lcd.print("C");
            delay(1000);
            break;

          case 2:
            if (maxthresholdHum > 0) maxthresholdHum--;
            Serial.print("HMax turun: ");
            Serial.println(maxthresholdHum);
            preferences.begin("thresholds", false);
            preferences.putInt("maxHum", maxthresholdHum);
            preferences.end();
            lcd.clear();
            lcd.setCursor(0,0);
            lcd.print("Set HMax = ");
            lcd.print(maxthresholdHum);
            lcd.print("%");
            delay(1000);
            break;

          case 3:
            if (minthresholdHum > 0) minthresholdHum--;
            Serial.print("HMin turun: ");
            Serial.println(minthresholdHum);
            preferences.begin("thresholds", false);
            preferences.putInt("minHum", minthresholdHum);
            preferences.end();
            lcd.clear();
            lcd.setCursor(0,0);
            lcd.print("Set HMin = ");
            lcd.print(minthresholdHum);
            lcd.print("%");
            delay(1000);
            break;
        }
        lastButtonPress = now;
      }
    }
  }

  while (Receiver.available()) {
    String received_data = Receiver.readStringUntil('\n');
    received_data.trim();

    if (received_data == "OFFLINE") {
      offlineMode = true;
      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("OFFLINE MODE");
      Serial.println("OFFLINE MODE ACTIVATED");

      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      delay(1000);
    }

    Serial.print("[UART] Data diterima: ");
    Serial.println(received_data);

    // Parsing berdasarkan tanda "|"
    int firstPipe = received_data.indexOf('|');
    int secondPipe = received_data.indexOf('|', firstPipe + 1);
    int thirdPipe = received_data.indexOf('|', secondPipe + 1);
    int fourthPipe = received_data.indexOf('|', thirdPipe + 1);
    int fifthPipe = received_data.indexOf('|', fourthPipe + 1);

    if (firstPipe != -1 && secondPipe != -1 && thirdPipe != -1 && fourthPipe != -1 && fifthPipe != -1) {
      String temperature_data = received_data.substring(firstPipe + 1, secondPipe);
      String humidity_data = received_data.substring(secondPipe + 1, thirdPipe);
      String water_data = received_data.substring(thirdPipe + 1, fourthPipe);
      String alatke_data = received_data.substring(fourthPipe + 1, fifthPipe);
      String node_status_data = received_data.substring(fifthPipe + 1);

      // --------- PARSE TEMPERATURE (5 values) ---------
      int idx = 0;
      temperature1 = temperature_data.substring(0, idx = temperature_data.indexOf(',')).toFloat();
      temperature_data = temperature_data.substring(idx + 1);
      temperature2 = temperature_data.substring(0, idx = temperature_data.indexOf(',')).toFloat();
      temperature_data = temperature_data.substring(idx + 1);
      temperature3 = temperature_data.substring(0, idx = temperature_data.indexOf(',')).toFloat();
      temperature_data = temperature_data.substring(idx + 1);
      temperature4 = temperature_data.substring(0, idx = temperature_data.indexOf(',')).toFloat();
      temperature_data = temperature_data.substring(idx + 1);
      temperature = temperature_data.toFloat();  // nilai kelima adalah "temperature"

      // --------- PARSE HUMIDITY (5 values) ---------
      idx = 0;
      humidity1 = humidity_data.substring(0, idx = humidity_data.indexOf(',')).toFloat();
      humidity_data = humidity_data.substring(idx + 1);
      humidity2 = humidity_data.substring(0, idx = humidity_data.indexOf(',')).toFloat();
      humidity_data = humidity_data.substring(idx + 1);
      humidity3 = humidity_data.substring(0, idx = humidity_data.indexOf(',')).toFloat();
      humidity_data = humidity_data.substring(idx + 1);
      humidity4 = humidity_data.substring(0, idx = humidity_data.indexOf(',')).toFloat();
      humidity_data = humidity_data.substring(idx + 1);
      humidity = humidity_data.toFloat();  // nilai kelima adalah "humidity"

      // --------- PARSE MAXWATER, MINWATER ---------
      idx = water_data.indexOf(',');
      maxwater = water_data.substring(0, idx).toInt();
      minwater = water_data.substring(idx + 1).toInt();

      // --------- PARSE AlatKe ---------
      alatKe = alatke_data.toInt();

      // --------- PARSE NODE STATUS (4 values) ---------
      idx = 0;
      node_status1 = node_status_data.substring(0, idx = node_status_data.indexOf(',')).toInt();
      node_status_data = node_status_data.substring(idx + 1);
      node_status2 = node_status_data.substring(0, idx = node_status_data.indexOf(',')).toInt();
      node_status_data = node_status_data.substring(idx + 1);
      node_status3 = node_status_data.substring(0, idx = node_status_data.indexOf(',')).toInt();
      node_status_data = node_status_data.substring(idx + 1);
      node_status4 = node_status_data.toInt();

      dataReceived = true;
    }
  }

  if (maxwater == 0 && minwater == 0) {
    water = "Habis";
  } else if (maxwater == 1 && minwater == 1) {
    water = "Penuh";
  } else {
    water = "Berisi";
  }

  if (!offlineMode && Firebase.ready() && dataReceived) {
    bool shouldSend = false;
    unsigned long currentTime = millis();
    
    // Check if any value has changed significantly or if 50 seconds have passed
    if (abs(temperature - lastSentTemp) >= minChangeThreshold ||
    abs(humidity - lastSentHum) >= minChangeThreshold ||
    abs(temperature1 - lastSentTemp1) >= minChangeThreshold ||
    abs(humidity1 - lastSentHum1) >= minChangeThreshold ||
    abs(temperature2 - lastSentTemp2) >= minChangeThreshold ||
    abs(humidity2 - lastSentHum2) >= minChangeThreshold ||
    abs(temperature3 - lastSentTemp3) >= minChangeThreshold ||
    abs(humidity3 - lastSentHum3) >= minChangeThreshold ||
    abs(temperature4 - lastSentTemp4) >= minChangeThreshold ||
    abs(humidity4 - lastSentHum4) >= minChangeThreshold ||
    water != lastSentWater ||
    (currentTime - lastForcedSendTime) >= minSendInterval) {
        
      shouldSend = true;
      sendDataPrevMillis = millis();
        
      // Update last sent values
      lastSentTemp = temperature;
      lastSentHum = humidity;
      lastSentTemp1 = temperature1;
      lastSentHum1 = humidity1;
      lastSentTemp2 = temperature2;
      lastSentHum2 = humidity2;
      lastSentTemp3 = temperature3;
      lastSentHum3 = humidity3;
      lastSentTemp4 = temperature4;
      lastSentHum4 = humidity4;
      lastSentWater = water;
        
      if ((currentTime - lastForcedSendTime) >= minSendInterval) {
        lastForcedSendTime = currentTime;
      }
    }

    if (shouldSend) {
      time_t now;
      time(&now);

      json.clear();
      json.set(tempPath.c_str(), temperature);
      json.set(humPath.c_str(), humidity);
      json.set(temp1Path.c_str(), temperature1);
      json.set(hum1Path.c_str(), humidity1);
      json.set(temp2Path.c_str(), temperature2);
      json.set(hum2Path.c_str(), humidity2);
      json.set(temp3Path.c_str(), temperature3);
      json.set(hum3Path.c_str(), humidity3);
      json.set(temp4Path.c_str(), temperature4);
      json.set(hum4Path.c_str(), humidity4);
      json.set(waterPath.c_str(), water);
      json.set(fanstatePath.c_str(), digitalRead(output1));
      json.set(humistatePath.c_str(), digitalRead(output2));
      json.set(solestatePath.c_str(), digitalRead(output3));
      json.set(timePath.c_str(), now);

        // Always update monitoring paths
      Firebase.RTDB.setFloat(&fbdo, tempmonPath.c_str(), temperature);
      Firebase.RTDB.setFloat(&fbdo, hummonPath.c_str(), humidity);
      Firebase.RTDB.setFloat(&fbdo, temp1monPath.c_str(), temperature1);
      Firebase.RTDB.setFloat(&fbdo, hum1monPath.c_str(), humidity1);
      Firebase.RTDB.setFloat(&fbdo, temp2monPath.c_str(), temperature2);
      Firebase.RTDB.setFloat(&fbdo, hum2monPath.c_str(), humidity2);
      Firebase.RTDB.setFloat(&fbdo, temp3monPath.c_str(), temperature3);
      Firebase.RTDB.setFloat(&fbdo, hum3monPath.c_str(), humidity3);
      Firebase.RTDB.setFloat(&fbdo, temp4monPath.c_str(), temperature4);
      Firebase.RTDB.setFloat(&fbdo, hum4monPath.c_str(), humidity4);
      Firebase.RTDB.setString(&fbdo, watermonPath.c_str(), water);

      if (Firebase.RTDB.pushJSON(&fbdo, sensorPath.c_str(), &json)) {
        Serial.println("Data sent successfully!");
      } else {
        Serial.printf("Failed to send data: %s\n", fbdo.errorReason().c_str());
        Serial.println("Switching to OFFLINE MODE in 5 minutes...");

        // Delay 5 minutes
        for (int i = 0; i < 5; i++) {
          Serial.print(".");
          delay(60000);  // Delay 1 minute
        }
        Serial.println("\nOFFLINE MODE ACTIVATED!");

        // Activate offline mode
        offlineMode = true;

        // Disconnect WiFi to be truly offline
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);

        // Display on LCD
        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("OFFLINE MODE");
      }
    
    }
    // ========== NOTIFIKASI JIKA MELEWATI BATAS ==========
    if (notificationsEnabled) {
      // Suhu melebihi atau kurang dari batas
      bool tempOutOfRange = (temperature > maxthresholdTemp || temperature < minthresholdTemp);
      if (tempOutOfRange) {
        if (millis() - lastTempAlertTime >= alertInterval || lastTempAlertTime == 0) {
          sendWA(phoneNumber, "🌡 ALERT: Suhu tidak normal!\nT: " + String(temperature, 1) + "°C\nBatas: " +
                              String(minthresholdTemp) + " - " + String(maxthresholdTemp) + "°C");
          lastTempAlertTime = millis();
        }
      } else {
        lastTempAlertTime = 0;
      }

      // Kelembapan melebihi atau kurang dari batas
      bool humOutOfRange = (humidity > maxthresholdHum || humidity < minthresholdHum);
      if (humOutOfRange) {
        if (millis() - lastHumAlertTime >= alertInterval || lastHumAlertTime == 0) {
          sendWA(phoneNumber, "💧 ALERT: Kelembapan tidak normal!\nH: " + String(humidity, 1) + "%\nBatas: " +
                              String(minthresholdHum) + " - " + String(maxthresholdHum) + "%");
          lastHumAlertTime = millis();
        }
      } else {
        lastHumAlertTime = 0;
      }

      // Air habis
      bool waterOutOfRange = (maxwater == 0 && minwater == 0);
      if (waterOutOfRange) {
        if (millis() - lastWaterAlertTime >= alertInterval || lastWaterAlertTime == 0) {
          sendWA(phoneNumber, "🚰 ALERT: Tangki air habis! Mohon segera isi ulang.");
          lastWaterAlertTime = millis();
        }
      } else {
        lastWaterAlertTime = 0;
      }

      // ==== NOTIFIKASI SENSOR ERROR NODE 1 - 4 ====
      bool node1_error = (temperature1 < 10 || humidity1 < 30);
      if (notifNode1Enabled && node1_error && (millis() - lastNode1ErrorTime >= alertInterval || lastNode1ErrorTime == 0)) {
        sendWA(phoneNumber, "⚠️ Node 1 (SHT) Sensor Error\nT: " + String(temperature1, 1) + "°C\nH: " + String(humidity1, 1) + "%");
        lastNode1ErrorTime = millis();
      } else if (!node1_error) {
        lastNode1ErrorTime = 0;
      }

      bool node2_error = (temperature2 < 10 || humidity2 < 30);
      if (notifNode2Enabled && node2_error && (millis() - lastNode2ErrorTime >= alertInterval || lastNode2ErrorTime == 0)) {
        String msg = (node_status2 == 0) ?
          "🚫 Node 2 Tidak Terhubung atau Sensor Error" :
          "⚠️ Node 2 Sensor Error";
        msg += "\nT: " + String(temperature2, 1) + "°C\nH: " + String(humidity2, 1) + "%";
        sendWA(phoneNumber, msg);
        lastNode2ErrorTime = millis();
      } else if (!node2_error) {
        lastNode2ErrorTime = 0;
      }

      bool node3_error = (temperature3 < 10 || humidity3 < 30);
      if (notifNode3Enabled && node3_error && (millis() - lastNode3ErrorTime >= alertInterval || lastNode3ErrorTime == 0)) {
        String msg = (node_status3 == 0) ?
          "🚫 Node 3 Tidak Terhubung atau Sensor Error" :
          "⚠️ Node 3 Sensor Error";
        msg += "\nT: " + String(temperature3, 1) + "°C\nH: " + String(humidity3, 1) + "%";
        sendWA(phoneNumber, msg);
        lastNode3ErrorTime = millis();
      } else if (!node3_error) {
        lastNode3ErrorTime = 0;
      }

      bool node4_error = (temperature4 < 10 || humidity4 < 30);
      if (notifNode4Enabled && node4_error && (millis() - lastNode4ErrorTime >= alertInterval || lastNode4ErrorTime == 0)) {
        String msg = (node_status4 == 0) ?
          "🚫 Node 4 Tidak Terhubung atau Sensor Error" :
          "⚠️ Node 4 Sensor Error";
        msg += "\nT: " + String(temperature4, 1) + "°C\nH: " + String(humidity4, 1) + "%";
        sendWA(phoneNumber, msg);
        lastNode4ErrorTime = millis();
      } else if (!node4_error) {
        lastNode4ErrorTime = 0;
      }
    }
    dataReceived = false;
  }

  if ((!offlineMode && digitalRead(mode_otomatis) == HIGH) || (offlineMode && modeAutoOffline)) {

    // Logika distance sensor untuk output3
    if (maxwater == 0 && minwater == 0) {
      lcd.clear();
      water = "Habis";
      digitalWrite(output3, LOW);
    } else if (maxwater == 1 && minwater == 1) {
      lcd.clear();
      water = "Penuh";
      digitalWrite(output3, HIGH);
    } else {
      lcd.clear();
      water = "Berisi";
    }

    lcd.setCursor(0, 0);
    lcd.print("Auto   W:");
    lcd.print(water);

    // Suhu dan kelembaban normal (Aksi: kipas & humidifier mati)
    if (temperature >= minthresholdTemp && temperature <= maxthresholdTemp && humidity >= minthresholdHum && humidity <= maxthresholdHum) {
      digitalWrite(output1, LOW); // kipas OFF
      digitalWrite(output2, LOW); // humidifier OFF
    }

    // Suhu dan kelembaban terlalu tinggi (Aksi: kipas hidup, humidifier mati)
    else if (temperature > maxthresholdTemp && humidity > maxthresholdHum) {
      digitalWrite(output1, HIGH); // kipas ON
      digitalWrite(output2, LOW);  // humidifier OFF
    }

    // Suhu tinggi dan kelembaban normal (Aksi: kipas hidup, humidifier mati)
    else if (temperature > maxthresholdTemp && humidity >= minthresholdHum && humidity <= maxthresholdHum) {
      digitalWrite(output1, HIGH); // kipas ON
      digitalWrite(output2, LOW);  // humidifier OFF
    }

    // Suhu tinggi dan kelembaban rendah (Aksi: kipas & humidifier hidup)
    else if (temperature > maxthresholdTemp && humidity < minthresholdHum) {
      digitalWrite(output1, HIGH); // kipas ON
      digitalWrite(output2, HIGH); // humidifier ON
    }

    // Suhu normal dan kelembaban tinggi (Aksi: kipas & humidifier mati)
    else if (temperature >= minthresholdTemp && temperature <= maxthresholdTemp && humidity > maxthresholdHum) {
      digitalWrite(output1, LOW); // kipas OFF
      digitalWrite(output2, LOW); // humidifier OFF
    }

    // Suhu normal dan kelembaban rendah (Aksi: kipas & humidifier hidup)
    else if (temperature >= minthresholdTemp && temperature <= maxthresholdTemp && humidity < minthresholdHum) {
      digitalWrite(output1, HIGH); // kipas ON
      digitalWrite(output2, HIGH); // humidifier ON
    }

    // Suhu rendah dan kelembaban tinggi (Aksi: kipas & humidifier mati)
    else if (temperature < minthresholdTemp && humidity > maxthresholdHum) {
      digitalWrite(output1, LOW); // kipas OFF
      digitalWrite(output2, LOW); // humidifier OFF
    }

    // Suhu rendah dan kelembaban normal (Aksi: kipas & humidifier mati)
    else if (temperature < minthresholdTemp && humidity >= minthresholdHum && humidity <= maxthresholdHum) {
      digitalWrite(output1, LOW); // kipas OFF
      digitalWrite(output2, LOW); // humidifier OFF
    }

    // Suhu rendah dan kelembaban rendah (Aksi: kipas & humidifier hidup)
    else if (temperature < minthresholdTemp && humidity < minthresholdHum) {
      digitalWrite(output1, HIGH); // kipas ON
      digitalWrite(output2, HIGH); // humidifier ON
    }

    // Update Firebase
    Firebase.RTDB.setFloat(&fbdo, output1Path.c_str(), digitalRead(output1));
    Firebase.RTDB.setFloat(&fbdo, output2Path.c_str(), digitalRead(output2));
    Firebase.RTDB.setFloat(&fbdo, output3Path.c_str(), digitalRead(output3));

  } else {
    if (offlineMode && !modeAutoOffline) {
      digitalWrite(output1, LOW);
      digitalWrite(output2, LOW);
      digitalWrite(output3, LOW);

      Serial.println("[MANUAL-OFFLINE] Semua output dimatikan.");
    }
    
    lcd.setCursor(0, 0);
    lcd.print("Manual W:");
    lcd.print(water);
  }

  lcd.setCursor(0, 1);
  lcd.printf("T:%.1fC  H:%.1f%", temperature, humidity);

  // Restart jika output4 LOW
  if (digitalRead(output4) == LOW) {
    ESP.restart();
  }

  // Tampilkan status ke Serial Monitor
  Serial.print("Mode: ");
  if (offlineMode) {
    Serial.print("OFFLINE-");
    Serial.print(modeAutoOffline ? "AUTO" : "MANUAL");
  } else {
    Serial.print(digitalRead(mode_otomatis) ? "AUTO" : "MANUAL");
  }
  Serial.print(" | Temp: ");
  Serial.print(temperature, 1);
  Serial.print("°C");
  Serial.print(" | Hum: ");
  Serial.print(humidity, 1);
  Serial.print("%");
  Serial.print(" | Water: ");
  Serial.print(water);
  Serial.print(" | TMin=");
  Serial.print(minthresholdTemp);
  Serial.print("°C TMax=");
  Serial.print(maxthresholdTemp);
  Serial.print("°C HMin=");
  Serial.print(minthresholdHum);
  Serial.print("% HMax=");
  Serial.print(maxthresholdHum);
  Serial.println("%");

  delay(3000);
}