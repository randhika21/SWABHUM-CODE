#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <EEPROM.h>
#include <espnow.h>
#include <DHT.h>

#define DHTPIN D4
#define DHTTYPE DHT22
#define BUTTON_PIN D3
#define EEPROM_SIZE 6

DHT dht(DHTPIN, DHTTYPE);
ESP8266WebServer server(80);
DNSServer dnsServer;
const byte DNS_PORT = 53;

bool apMode = false;
unsigned long lastSendTime = 0;
unsigned long interval = 2000;
unsigned long buttonPressTime = 0;

uint8_t mac_default[6] = {0xC8, 0xF0, 0x9E, 0x75, 0x29, 0x60};
uint8_t mac_addr_tujuan[6];

typedef struct {
  float temperature;
  float humidity;
} struct_message;

struct_message data_kirim;

void cb_kirim(uint8_t *mac_addr, uint8_t status) {
  Serial.print("Status Pengiriman: ");
  Serial.println(status == 0 ? "Sukses" : "Gagal");
}

void simpanMacEEPROM(uint8_t *mac) {
  for (int i = 0; i < 6; i++) EEPROM.write(i, mac[i]);
  EEPROM.commit();
}

void bacaMacEEPROM(uint8_t *mac) {
  for (int i = 0; i < 6; i++) mac[i] = EEPROM.read(i);
}

bool isEEPROMKosong() {
  for (int i = 0; i < 6; i++) if (EEPROM.read(i) != 0xFF) return false;
  return true;
}

void handleRoot() {
  String html = R"rawliteral(
    <!DOCTYPE html><html><head><meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>Konfigurasi MAC Address</title>
    <style>
      body {
        background: #fff;
        color: #004455;
        font-family: Arial, sans-serif;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      form {
        background: #f9f9f9;
        padding: 20px;
        border-radius: 10px;
        box-shadow: 0 4px 6px rgba(0,0,0,0.1);
        text-align: center;
      }
      h2 {
        margin-bottom: 20px;
      }
      .mac-input {
        display: flex;
        justify-content: center;
        gap: 10px;
        margin-bottom: 10px;
      }
      .mac-input input {
        width: 40px;
        text-align: center;
        font-size: 18px;
        padding: 10px;
        border: 1px solid #ccc;
        border-radius: 5px;
        text-transform: uppercase;
      }
      .example {
        font-size: 14px;
        color: #555;
        margin-bottom: 20px;
      }
      input[type="submit"] {
        background-color: #004455;
        color: white;
        border: none;
        padding: 10px 20px;
        font-size: 16px;
        border-radius: 5px;
        cursor: pointer;
      }
      input[type="submit"]:hover {
        background-color: #006677;
      }
    </style>
    </head><body>
    <form onsubmit="return formatMAC()" method="GET" action="/setmac">
      <h2>Masukkan MAC Address</h2>
      <div class="mac-input">
        <input type="text" maxlength="2" required oninput="moveNext(this)" />
        <input type="text" maxlength="2" required oninput="moveNext(this)" />
        <input type="text" maxlength="2" required oninput="moveNext(this)" />
        <input type="text" maxlength="2" required oninput="moveNext(this)" />
        <input type="text" maxlength="2" required oninput="moveNext(this)" />
        <input type="text" maxlength="2" required oninput="moveNext(this)" />
      </div>
      <div class="example">Contoh: C8:F0:9E:75:29:60</div>
      <input type="hidden" name="mac" id="mac-hidden">
      <input type="submit" value="Simpan">
    </form>
    <script>
      const inputs = document.querySelectorAll('.mac-input input');
      function moveNext(el) {
        el.value = el.value.toUpperCase().replace(/[^0-9A-F]/g, '');
        if (el.value.length == 2) {
          let next = el.nextElementSibling;
          if (next) next.focus();
        }
      }
      function formatMAC() {
        let mac = '';
        inputs.forEach((input, i) => {
          mac += input.value.toUpperCase();
          if (i < 5) mac += ':';
        });
        document.getElementById('mac-hidden').value = mac;
        return true;
      }
    </script>
    </body></html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleSetMac() {
  String macStr = server.arg("mac");
  if (macStr.length() == 17) {
    for (int i = 0; i < 6; i++) {
      mac_addr_tujuan[i] = strtol(macStr.substring(i * 3, i * 3 + 2).c_str(), NULL, 16);
    }
    simpanMacEEPROM(mac_addr_tujuan);
    server.send(200, "text/html", "<h2>MAC Address disimpan!</h2>");
    delay(2000);
    ESP.restart();
  } else {
    server.send(400, "text/plain", "Format MAC salah.");
  }
}

void startAPMode() {
  apMode = true;
  WiFi.softAP("Konfigurasi-Node");
  IPAddress apIP = WiFi.softAPIP();
  dnsServer.start(DNS_PORT, "*", apIP);

  server.on("/", handleRoot);
  server.on("/setmac", handleSetMac);

  // Captive portal URL handling
  server.on("/generate_204", handleRoot);            // Android
  server.on("/gen_204", handleRoot);                 // Chrome
  server.on("/hotspot-detect.html", handleRoot);     // Apple
  server.on("/ncsi.txt", handleRoot);                // Windows
  server.on("/connecttest.txt", handleRoot);         // Windows 10+
  server.on("/redirect", handleRoot);                // fallback
  server.onNotFound(handleRoot);                     // catch all

  server.begin();
  Serial.println("AP & Web Server Aktif. SSID: Konfigurasi-MAC");
}

void initESPNow() {
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != 0) {
    Serial.println("Gagal inisialisasi ESP-NOW");
    return;
  }
  esp_now_set_self_role(ESP_NOW_ROLE_CONTROLLER);
  esp_now_register_send_cb(cb_kirim);
  esp_now_add_peer(mac_addr_tujuan, ESP_NOW_ROLE_SLAVE, 1, NULL, 0);
}

void setup() {
  Serial.begin(115200);
  dht.begin();
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  EEPROM.begin(EEPROM_SIZE);

  if (isEEPROMKosong()) {
    memcpy(mac_addr_tujuan, mac_default, 6);
    simpanMacEEPROM(mac_default);
  } else {
    bacaMacEEPROM(mac_addr_tujuan);
  }

  initESPNow();
}

void loop() {
  if (apMode) {
    dnsServer.processNextRequest();
    server.handleClient();
    return;
  }

  if (digitalRead(BUTTON_PIN) == LOW) {
    if (buttonPressTime == 0) {
      buttonPressTime = millis();
    } else if (millis() - buttonPressTime >= 3000) {
      Serial.println("Tombol ditekan 3 detik. Masuk AP Mode.");
      for (int i = 0; i < 6; i++) EEPROM.write(i, 0xFF);
      EEPROM.commit();
      startAPMode();
    }
  } else {
    buttonPressTime = 0;
  }

  if (millis() - lastSendTime >= interval) {
    lastSendTime = millis();

    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (isnan(t) || isnan(h)) {
      Serial.println("Gagal membaca dari DHT!");
      return;
    }

    float dhtTempCal = (t + 2.6923) / 1.0648;;
    float dhtHumCal  = (h - 3.751)  / 1.1285;

    data_kirim.temperature = dhtTempCal;
    data_kirim.humidity = dhtHumCal;

    esp_now_send(mac_addr_tujuan, (uint8_t *)&data_kirim, sizeof(data_kirim));

    Serial.printf("Kirim ke: %02X:%02X:%02X:%02X:%02X:%02X\n",
                  mac_addr_tujuan[0], mac_addr_tujuan[1], mac_addr_tujuan[2],
                  mac_addr_tujuan[3], mac_addr_tujuan[4], mac_addr_tujuan[5]);

    Serial.printf("Payload %d byte | Suhu: %.2f°C | Hum: %.2f%%\n",
                  sizeof(data_kirim),
                  dhtTempCal, dhtHumCal);
    Serial.println("------------------------");
  }
}