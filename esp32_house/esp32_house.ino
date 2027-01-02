#include <WiFi.h>
#include <ESPmDNS.h>
#include <WiFiClientSecure.h>
#include <WebServer.h>
#include <Preferences.h>
#include <Wire.h>
#include <time.h>
#include <sys/time.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

/*
 * Firmware ESP32 Sensor & IoT Gateway - Nha kinh Thong minh (PLC_House)
 * Dong bo hoan toan voi so_do_dau_noi.html va PLC Siemens S7-1200 (192.168.0.2:502)
 *
 * SO DO CHAN ESP32 DEVKIT V1 (KHONG CAN THU VIEN NGOAI - NGUON CAM BIEN 5V):
 * - DHT22 #1 (Trong nha kinh): GPIO 4   (VCC -> 5V, GND -> GND, OUT bao ve muc 3.3V / phan ap neu module keo 5V)
 * - DHT22 #2 (Ngoai / Vung 2): GPIO 18  (VCC -> 5V, GND -> GND, OUT bao ve muc 3.3V / phan ap neu module keo 5V)
 * - BH1750FVI (Anh sang I2C):  SDA = GPIO 21, SCL = GPIO 22, ADDR -> GND (0x23), VCC -> 5V (mach co on ap 3.3V)
 * - Do am dat dien dung V2.0:  GPIO 34 (ADC1) (VCC -> 5V, AOUT qua cau phan ap 10k/10k -> GPIO 34 de <= 3.3V!)
 * - Nguon ESP32:               5V (tu Buck 5V vao VIN hoac cap USB) | GND noi chung 0V (M)
 * - LED trang thai onboard:    GPIO 2
 */

// ==================== CAU HINH CHAN CAM BIEN ====================
const uint8_t PIN_DHT1       = 4;   // DHT22 #1 (Trong nha)
const uint8_t PIN_DHT2       = 18;  // DHT22 #2 (Ngoai / Vung 2)
const uint8_t PIN_I2C_SDA    = 21;  // BH1750 SDA
const uint8_t PIN_I2C_SCL    = 22;  // BH1750 SCL
const uint8_t PIN_SOIL_ADC   = 34;  // Soil Moisture V1.2/V2.0 AOUT qua phan ap 10k/10k -> ADC1_CH6 (<=3.3V)
const uint8_t PIN_STATUS_LED = 2;   // LED onboard ESP32

// ==================== THAM SO MAC DINH & HIEU CHUAN ====================
uint16_t soilDryRaw = 2550; // Gia tri ADC khi cam bien 5V + phan ap 10k/10k de KHO (chot lai bang CAL_DRY)
uint16_t soilWetRaw = 850;  // Gia tri ADC khi cam bien 5V + phan ap 10k/10k nhung NUOC (chot lai bang CAL_WET)

Preferences prefs;
WebServer webServer(80);
WiFiClient plcClient;
WiFiClient mqttClient;

String wifiSsid       = "";
String wifiPass       = "";
String staticIpStr    = "";
String gatewayIpStr   = "192.168.1.1";
String subnetMaskStr  = "255.255.255.0";
String mdnsHost       = "houseplc";
bool   mdnsStarted    = false;
String plcIp          = "192.168.1.200";
uint16_t plcPort      = 502;
uint8_t plcUnitId     = 1;
bool plcSyncEnabled   = true;
bool plcAutoIp        = true;

// Cau hinh IoT tu xa (tuy chon, de trong neu chi chay noi bo)
String mqttHost       = "";
uint16_t mqttPort     = 1883;
String mqttTopic      = "plc_house/telemetry";
String tgToken        = "";
String tgChatId       = "";

const char* AP_SSID   = "ESP32-HOUSE-SETUP";
const char* AP_PASS   = "12345678";

// ==================== BIEN DU LIEU CAM BIEN & PLC ====================
struct SensorData {
  float temp1 = 0.0f;
  float hum1  = 0.0f;
  bool  dht1Ok = false;

  float temp2 = 0.0f;
  float hum2  = 0.0f;
  bool  dht2Ok = false;

  uint16_t lux = 0;
  bool  bh1750Ok = false;
  uint8_t bh1750Addr = 0x23;

  uint16_t soilRaw = 0;
  uint8_t  soilPct = 0;
  bool  soilOk = false;
} sensors;

bool plcConnected         = false;
uint16_t plcOutputsReg    = 0;   // HR[10]
uint16_t plcAlarmsReg     = 0;   // HR[11]
uint16_t plcPiPct         = 0;   // HR[12] (0..100%)
int16_t  plcTempDiff10    = 0;   // HR[13] ((T2 - T1)*10)
int16_t  plcTargetTemp10  = 280; // HR[14] (Target*10)
uint16_t plcInBandPct10   = 0;   // HR[15] (%*10)

// Lenh dieu khien tu Web Dashboard -> PLC (HR[9])
bool     webAutoMode      = true;
bool     webManFan        = false;
bool     webManPump       = false;
bool     webManLight      = false;
bool     webAlarmRst      = false;
uint8_t  webCtrlSeq       = 0;   // 0 = chua ra lenh tu Web; 1..15 khi co lenh moi

// Lich tuoi tu dong tren Web Dashboard (luu Flash NVS, dong bo gio UTC+7)
bool     sched1En         = true;
uint8_t  sched1Hour       = 6;   // Mac dinh 06:00 sang
uint8_t  sched1Min        = 0;
bool     sched2En         = true;
uint8_t  sched2Hour       = 17;  // Mac dinh 17:00 chieu
uint8_t  sched2Min        = 0;
uint16_t schedDurS        = 15;  // Thoi gian tuoi (giay)
uint8_t  schedSoilMax     = 65;  // Chi tuoi theo lich neu dat < 65%
bool     webSchedActive   = false;
unsigned long webSchedStartMs = 0;
uint16_t webSchedActiveDurS   = 15;
int      lastSchedKey1    = -1;
int      lastSchedKey2    = -1;
bool     ntpStarted       = false;

// Nguong dieu khien tu dong tren Web (luu Flash NVS, chay qua HR[9])
bool     customThresh     = false;
float    thTempOn         = 30.0f;
float    thTempOff        = 28.0f;
uint8_t  thSoilLow        = 40;
uint8_t  thSoilHigh       = 65;
uint16_t thLuxOn          = 500;
uint16_t thLuxOff         = 1200;
bool     webAutoLoop      = true;
bool     latchFan         = false;
bool     latchPump        = false;
bool     latchLight       = false;
bool     pumpLocked40s    = false;
unsigned long pumpRunStartMs = 0;

// ==================== RING BUFFER LICH SU (CSV & DO THI) ====================
const int HIST_CAP = 360; // 360 mau x 10s = 60 phut du lieu
struct HistSample {
  uint32_t sec;
  int16_t  t1_10;
  uint16_t h1_10;
  int16_t  t2_10;
  uint16_t h2_10;
  uint16_t lux;
  uint8_t  soil;
  uint8_t  piPct;
  uint16_t outReg;
  uint16_t almReg;
  uint16_t inBand10;
};
HistSample histBuf[HIST_CAP];
int histHead  = 0;
int histCount = 0;

uint16_t plcTxId             = 1;
uint16_t hbCounter           = 0;
unsigned long lastSensorMs   = 0;
unsigned long lastPlcPollMs  = 0;
unsigned long lastPlcRetryMs = 0;
unsigned long lastWifiTryMs  = 0;
unsigned long lastHbMs       = 0;
unsigned long lastLogMs      = 0;
unsigned long lastHistMs     = 0;
unsigned long lastMqttMs     = 0;
unsigned long lastTgMs       = 0;
uint16_t prevAlarmNotified   = 0;

const unsigned long SENSOR_INTERVAL_MS     = 2000;
const unsigned long PLC_POLL_INTERVAL_MS   = 500;
const unsigned long PLC_RETRY_BACKOFF_MS   = 3000;
const unsigned long WIFI_RETRY_INTERVAL_MS = 15000;
const unsigned long HIST_INTERVAL_MS       = 10000;
const unsigned long MQTT_INTERVAL_MS       = 10000;

String serialBuffer = "";
portMUX_TYPE dhtMux = portMUX_INITIALIZER_UNLOCKED;

// ==================== DOC DHT22 KHONG CAN THU VIEN NGOAI ====================
uint32_t waitPulseLevel(uint8_t pin, int level, uint32_t timeoutUs) {
  uint32_t start = micros();
  while (digitalRead(pin) == level) {
    if ((uint32_t)(micros() - start) >= timeoutUs) return 0;
  }
  return (uint32_t)(micros() - start);
}

bool readDHT22(uint8_t pin, float &outTemp, float &outHum) {
  uint8_t data[5] = {0, 0, 0, 0, 0};

  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  delayMicroseconds(1200);
  digitalWrite(pin, HIGH);
  delayMicroseconds(30);
  pinMode(pin, INPUT_PULLUP);

  bool ok = false;
  portENTER_CRITICAL(&dhtMux);
  if (waitPulseLevel(pin, HIGH, 100) &&
      waitPulseLevel(pin, LOW, 120) &&
      waitPulseLevel(pin, HIGH, 120)) {
    ok = true;
    for (int i = 0; i < 40; i++) {
      if (waitPulseLevel(pin, LOW, 85) == 0) {
        ok = false;
        break;
      }
      uint32_t highUs = waitPulseLevel(pin, HIGH, 110);
      if (highUs == 0) {
        ok = false;
        break;
      }
      data[i / 8] <<= 1;
      if (highUs > 45) data[i / 8] |= 1;
    }
  }
  portEXIT_CRITICAL(&dhtMux);

  if (!ok) return false;

  uint8_t sum = (uint8_t)(data[0] + data[1] + data[2] + data[3]);
  if (sum != data[4]) return false;

  uint16_t rawH = ((uint16_t)data[0] << 8) | data[1];
  uint16_t rawT = ((uint16_t)(data[2] & 0x7F) << 8) | data[3];
  float hum = rawH * 0.1f;
  float temp = rawT * 0.1f;
  if (data[2] & 0x80) temp = -temp;

  if (hum < 0.0f || hum > 100.0f || temp < -40.0f || temp > 80.0f) return false;
  outHum = hum;
  outTemp = temp;
  return true;
}

// ==================== DOC BH1750FVI (I2C) ====================
bool initBH1750(uint8_t &addrOut) {
  uint8_t addrs[2] = {0x23, 0x5C};
  for (int i = 0; i < 2; i++) {
    Wire.beginTransmission(addrs[i]);
    Wire.write(0x01);
    if (Wire.endTransmission() == 0) {
      delay(10);
      Wire.beginTransmission(addrs[i]);
      Wire.write(0x10);
      if (Wire.endTransmission() == 0) {
        addrOut = addrs[i];
        return true;
      }
    }
  }
  return false;
}

bool readBH1750(uint8_t &addr, uint16_t &luxOut) {
  Wire.beginTransmission(addr);
  if (Wire.endTransmission() != 0) {
    if (!initBH1750(addr)) return false;
    delay(130);
  }
  if (Wire.requestFrom((int)addr, 2) != 2) return false;
  uint8_t hi = Wire.read();
  uint8_t lo = Wire.read();
  uint16_t raw = ((uint16_t)hi << 8) | lo;
  float lx = raw / 1.2f;
  if (lx > 65535.0f) lx = 65535.0f;
  luxOut = (uint16_t)(lx + 0.5f);
  return true;
}

// ==================== DOC DO AM DAT V1.2/V2.0 (GPIO 34) ====================
void readSoilSensor(uint16_t &rawOut, uint8_t &pctOut, bool &okOut) {
  uint32_t sum = 0;
  const int SAMPLES = 16;
  for (int i = 0; i < SAMPLES; i++) {
    sum += analogRead(PIN_SOIL_ADC);
    delayMicroseconds(200);
  }
  rawOut = (uint16_t)(sum / SAMPLES);
  okOut = (rawOut > 50 && rawOut < 4050);

  if (soilDryRaw == soilWetRaw) {
    pctOut = 0;
    return;
  }
  long pct = map((long)rawOut, (long)soilDryRaw, (long)soilWetRaw, 0L, 100L);
  pctOut = (uint8_t)constrain(pct, 0L, 100L);
}

void updateAllSensors() {
  float t = 0, h = 0;
  if (readDHT22(PIN_DHT1, t, h)) {
    sensors.temp1 = t;
    sensors.hum1 = h;
    sensors.dht1Ok = true;
  } else {
    sensors.dht1Ok = false;
  }

  if (readDHT22(PIN_DHT2, t, h)) {
    sensors.temp2 = t;
    sensors.hum2 = h;
    sensors.dht2Ok = true;
  } else {
    sensors.dht2Ok = false;
  }

  uint16_t lx = 0;
  if (readBH1750(sensors.bh1750Addr, lx)) {
    sensors.lux = lx;
    sensors.bh1750Ok = true;
  } else {
    sensors.bh1750Ok = false;
  }

  readSoilSensor(sensors.soilRaw, sensors.soilPct, sensors.soilOk);
}

// ==================== LUU / NAP CAU HINH NVS ====================
void loadSettings() {
  prefs.begin("house", true);
  wifiSsid       = prefs.getString("ssid", "");
  wifiPass       = prefs.getString("pass", "");
  staticIpStr    = prefs.getString("staticip", "192.168.1.201");
  gatewayIpStr   = prefs.getString("gwip", "192.168.1.1");
  subnetMaskStr  = prefs.getString("subnet", "255.255.255.0");
  mdnsHost       = prefs.getString("mdnshost", "houseplc");
  if (mdnsHost.length() == 0) mdnsHost = "houseplc";
  plcIp          = prefs.getString("plcip", "192.168.1.200");
  plcPort        = prefs.getUShort("plcport", 502);
  plcUnitId      = prefs.getUChar("plcunit", 1);
  plcSyncEnabled = prefs.getBool("plcsync", true);
  plcAutoIp      = prefs.getBool("plcauto", true);
  soilDryRaw     = prefs.getUShort("soildry", 2550);
  soilWetRaw     = prefs.getUShort("soilwet", 850);
  mqttHost       = prefs.getString("mqtthost", "");
  mqttPort       = prefs.getUShort("mqttport", 1883);
  mqttTopic      = prefs.getString("mqtttop", "plc_house/telemetry");
  tgToken        = prefs.getString("tgtok", "");
  tgChatId       = prefs.getString("tgchat", "");
  sched1En       = prefs.getBool("s1en", true);
  sched1Hour     = prefs.getUChar("s1h", 6);
  sched1Min      = prefs.getUChar("s1m", 0);
  sched2En       = prefs.getBool("s2en", true);
  sched2Hour     = prefs.getUChar("s2h", 17);
  sched2Min      = prefs.getUChar("s2m", 0);
  schedDurS      = prefs.getUShort("sdur", 15);
  schedSoilMax   = prefs.getUChar("ssoil", 65);
  customThresh   = prefs.getBool("cust", false);
  thTempOn       = prefs.getFloat("t_on", 30.0f);
  thTempOff      = prefs.getFloat("t_off", 28.0f);
  thSoilLow      = prefs.getUChar("s_on", 40);
  thSoilHigh     = prefs.getUChar("s_off", 65);
  thLuxOn        = prefs.getUShort("l_on", 500);
  thLuxOff       = prefs.getUShort("l_off", 1200);
  prefs.end();
}

void saveSettings() {
  prefs.begin("house", false);
  prefs.putString("ssid", wifiSsid);
  prefs.putString("pass", wifiPass);
  prefs.putString("staticip", staticIpStr);
  prefs.putString("gwip", gatewayIpStr);
  prefs.putString("subnet", subnetMaskStr);
  prefs.putString("mdnshost", mdnsHost);
  prefs.putString("plcip", plcIp);
  prefs.putUShort("plcport", plcPort);
  prefs.putUChar("plcunit", plcUnitId);
  prefs.putBool("plcsync", plcSyncEnabled);
  prefs.putBool("plcauto", plcAutoIp);
  prefs.putUShort("soildry", soilDryRaw);
  prefs.putUShort("soilwet", soilWetRaw);
  prefs.putString("mqtthost", mqttHost);
  prefs.putUShort("mqttport", mqttPort);
  prefs.putString("mqtttop", mqttTopic);
  prefs.putString("tgtok", tgToken);
  prefs.putString("tgchat", tgChatId);
  prefs.putBool("s1en", sched1En);
  prefs.putUChar("s1h", sched1Hour);
  prefs.putUChar("s1m", sched1Min);
  prefs.putBool("s2en", sched2En);
  prefs.putUChar("s2h", sched2Hour);
  prefs.putUChar("s2m", sched2Min);
  prefs.putUShort("sdur", schedDurS);
  prefs.putUChar("ssoil", schedSoilMax);
  prefs.putBool("cust", customThresh);
  prefs.putFloat("t_on", thTempOn);
  prefs.putFloat("t_off", thTempOff);
  prefs.putUChar("s_on", thSoilLow);
  prefs.putUChar("s_off", thSoilHigh);
  prefs.putUShort("l_on", thLuxOn);
  prefs.putUShort("l_off", thLuxOff);
  prefs.end();
}

void applyStaticIpConfig() {
  IPAddress ip, gw, sn;
  if (staticIpStr.length() > 0 && ip.fromString(staticIpStr) &&
      gw.fromString(gatewayIpStr) && sn.fromString(subnetMaskStr)) {
    WiFi.config(ip, gw, sn, gw, IPAddress(8, 8, 8, 8));
  } else {
    WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
  }
}

void initClockTz() {
  if (!ntpStarted) {
    configTime(7 * 3600, 0, "pool.ntp.org", "time.google.com", "vn.pool.ntp.org");
    ntpStarted = true;
  }
}

bool getLocalClock(struct tm &tOut) {
  time_t nowSec = time(nullptr);
  if (nowSec < 1700000000L) return false;
  localtime_r(&nowSec, &tOut);
  return (tOut.tm_year + 1900 >= 2024);
}

String getClockText() {
  struct tm t;
  if (!getLocalClock(t)) return "--:--:--";
  char buf[16];
  snprintf(buf, sizeof(buf), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
  return String(buf);
}

void syncAutoPlcIp() {
  if (!plcAutoIp || WiFi.status() != WL_CONNECTED) return;
  IPAddress ip = WiFi.localIP();
  if (ip[0] == 0) return;
  String target = String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + ".200";
  if (plcIp != target) {
    plcIp = target;
    if (plcClient.connected()) plcClient.stop();
    plcConnected = false;
  }
}

void ensureMdnsStarted() {
  if (WiFi.status() != WL_CONNECTED) {
    if (mdnsStarted) {
      MDNS.end();
      mdnsStarted = false;
    }
    return;
  }
  initClockTz();
  syncAutoPlcIp();
  if (!mdnsStarted && mdnsHost.length() > 0) {
    if (MDNS.begin(mdnsHost.c_str())) {
      MDNS.addService("http", "tcp", 80);
      mdnsStarted = true;
      Serial.print(F("MDNS_OK:http://"));
      Serial.print(mdnsHost);
      Serial.println(F(".local"));
    }
  }
}

void startWifiConnection() {
  MDNS.end();
  mdnsStarted = false;
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  WiFi.setHostname(mdnsHost.c_str());
  WiFi.setTxPower(WIFI_POWER_15dBm); // Giam dinh dong RF tranh sut ap USB
  WiFi.softAP(AP_SSID, AP_PASS);
  if (wifiSsid.length() > 0) {
    applyStaticIpConfig();
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
    Serial.print(F("WIFI_CONNECTING:"));
    Serial.println(wifiSsid);
  }
}

// ==================== MODBUS TCP CLIENT KET NOI S7-1200 ====================
bool ensurePlcConnected() {
  syncAutoPlcIp();
  if (plcClient.connected()) {
    plcConnected = true;
    return true;
  }
  plcConnected = false;
  unsigned long now = millis();
  if (now - lastPlcRetryMs < PLC_RETRY_BACKOFF_MS) return false;
  lastPlcRetryMs = now;

  IPAddress ip;
  if (!ip.fromString(plcIp)) return false;

  if (plcClient.connect(ip, plcPort, 120)) {
    plcClient.setTimeout(150);
    plcConnected = true;
    Serial.print(F("PLC_CONNECTED:"));
    Serial.println(plcIp);
    return true;
  }
  return false;
}

bool modbusReadExact(uint8_t *buf, size_t len, unsigned long timeoutMs = 150) {
  unsigned long start = millis();
  size_t got = 0;
  while (got < len && (millis() - start) < timeoutMs) {
    int avail = plcClient.available();
    if (avail > 0) {
      int r = plcClient.read(buf + got, len - got);
      if (r > 0) got += (size_t)r;
    } else {
      delay(1);
    }
  }
  return got == len;
}

bool modbusWriteMultipleRegisters(uint16_t startAddr, const uint16_t *regs, uint16_t qty) {
  if (!ensurePlcConnected()) return false;
  if (qty == 0 || qty > 32) return false;

  uint8_t pkt[13 + 64];
  uint16_t tx = plcTxId++;
  uint16_t lenField = 7 + qty * 2;

  pkt[0] = (tx >> 8) & 0xFF;
  pkt[1] = tx & 0xFF;
  pkt[2] = 0x00;
  pkt[3] = 0x00;
  pkt[4] = (lenField >> 8) & 0xFF;
  pkt[5] = lenField & 0xFF;
  pkt[6] = plcUnitId;
  pkt[7] = 0x10;
  pkt[8] = (startAddr >> 8) & 0xFF;
  pkt[9] = startAddr & 0xFF;
  pkt[10] = (qty >> 8) & 0xFF;
  pkt[11] = qty & 0xFF;
  pkt[12] = (uint8_t)(qty * 2);

  for (uint16_t i = 0; i < qty; i++) {
    pkt[13 + i * 2]     = (regs[i] >> 8) & 0xFF;
    pkt[13 + i * 2 + 1] = regs[i] & 0xFF;
  }

  while (plcClient.available()) plcClient.read();
  size_t totalLen = 13 + qty * 2;
  if (plcClient.write(pkt, totalLen) != totalLen) {
    plcClient.stop();
    plcConnected = false;
    return false;
  }

  uint8_t resp[12];
  if (!modbusReadExact(resp, 12)) {
    plcClient.stop();
    plcConnected = false;
    return false;
  }
  return (resp[7] == 0x10);
}

bool modbusReadHoldingRegisters(uint16_t startAddr, uint16_t qty, uint16_t *outRegs) {
  if (!ensurePlcConnected()) return false;
  if (qty == 0 || qty > 32) return false;

  uint8_t req[12];
  uint16_t tx = plcTxId++;
  req[0] = (tx >> 8) & 0xFF;
  req[1] = tx & 0xFF;
  req[2] = 0x00;
  req[3] = 0x00;
  req[4] = 0x00;
  req[5] = 0x06;
  req[6] = plcUnitId;
  req[7] = 0x03;
  req[8] = (startAddr >> 8) & 0xFF;
  req[9] = startAddr & 0xFF;
  req[10] = (qty >> 8) & 0xFF;
  req[11] = qty & 0xFF;

  while (plcClient.available()) plcClient.read();
  if (plcClient.write(req, 12) != 12) {
    plcClient.stop();
    plcConnected = false;
    return false;
  }

  uint8_t hdr[9];
  if (!modbusReadExact(hdr, 9)) {
    plcClient.stop();
    plcConnected = false;
    return false;
  }
  if (hdr[7] != 0x03 || hdr[8] != qty * 2) return false;

  uint8_t data[64];
  if (!modbusReadExact(data, qty * 2)) {
    plcClient.stop();
    plcConnected = false;
    return false;
  }
  for (uint16_t i = 0; i < qty; i++) {
    outRegs[i] = ((uint16_t)data[i * 2] << 8) | data[i * 2 + 1];
  }
  return true;
}

void syncWithPlc() {
  if (!plcSyncEnabled || WiFi.status() != WL_CONNECTED) {
    if (plcClient.connected()) plcClient.stop();
    plcConnected = false;
    return;
  }

  unsigned long now = millis();
  if (now - lastHbMs >= 1000) {
    lastHbMs = now;
    hbCounter++;
  }
  if (now - lastPlcPollMs < PLC_POLL_INTERVAL_MS) return;
  lastPlcPollMs = now;

  uint16_t sensorBits = 0;
  if (sensors.dht1Ok)   sensorBits |= (1 << 0);
  if (sensors.dht2Ok)   sensorBits |= (1 << 1);
  if (sensors.bh1750Ok) sensorBits |= (1 << 2);
  if (sensors.soilOk)   sensorBits |= (1 << 3);

  uint16_t txRegs[10];
  txRegs[0] = (uint16_t)((int16_t)roundf(sensors.temp1 * 10.0f));
  txRegs[1] = (uint16_t)roundf(sensors.hum1 * 10.0f);
  txRegs[2] = (uint16_t)((int16_t)roundf(sensors.temp2 * 10.0f));
  txRegs[3] = (uint16_t)roundf(sensors.hum2 * 10.0f);
  txRegs[4] = sensors.lux;
  txRegs[5] = sensors.soilPct;
  txRegs[6] = sensors.soilRaw;
  txRegs[7] = sensorBits;
  txRegs[8] = hbCounter;

  uint16_t ctrlReg = ((uint16_t)(webCtrlSeq & 0x0F) << 8);
  if (webAutoMode) ctrlReg |= 0x0001;
  if (webManFan)   ctrlReg |= 0x0002;
  if (webManPump)  ctrlReg |= 0x0004;
  if (webManLight) ctrlReg |= 0x0008;
  if (webAlarmRst) ctrlReg |= 0x0010;
  txRegs[9] = ctrlReg;

  if (!modbusWriteMultipleRegisters(0, txRegs, 10)) return;
  webAlarmRst = false;

  uint16_t rxRegs[6] = {0, 0, 0, 0, 280, 0};
  if (modbusReadHoldingRegisters(10, 6, rxRegs)) {
    plcOutputsReg   = rxRegs[0];
    plcAlarmsReg    = rxRegs[1];
    plcPiPct        = rxRegs[2];
    plcTempDiff10   = (int16_t)rxRegs[3];
    plcTargetTemp10 = (int16_t)rxRegs[4];
    plcInBandPct10  = rxRegs[5];
  }
}

// ==================== RING BUFFER LICH SU & JSON/CSV ====================
void pushHistorySample() {
  HistSample s;
  s.sec      = millis() / 1000UL;
  s.t1_10    = (int16_t)roundf(sensors.temp1 * 10.0f);
  s.h1_10    = (uint16_t)roundf(sensors.hum1 * 10.0f);
  s.t2_10    = (int16_t)roundf(sensors.temp2 * 10.0f);
  s.h2_10    = (uint16_t)roundf(sensors.hum2 * 10.0f);
  s.lux      = sensors.lux;
  s.soil     = sensors.soilPct;
  s.piPct    = (uint8_t)min<uint16_t>(plcPiPct, 100);
  s.outReg   = plcOutputsReg;
  s.almReg   = plcAlarmsReg;
  s.inBand10 = plcInBandPct10;

  histBuf[histHead] = s;
  histHead = (histHead + 1) % HIST_CAP;
  if (histCount < HIST_CAP) histCount++;
}

String buildTelemetryJson() {
  String json = "{";
  json += "\"t1\":" + String(sensors.temp1, 1) + ",";
  json += "\"h1\":" + String(sensors.hum1, 1) + ",";
  json += "\"dht1_ok\":" + String(sensors.dht1Ok ? "true" : "false") + ",";
  json += "\"t2\":" + String(sensors.temp2, 1) + ",";
  json += "\"h2\":" + String(sensors.hum2, 1) + ",";
  json += "\"dht2_ok\":" + String(sensors.dht2Ok ? "true" : "false") + ",";
  json += "\"lux\":" + String(sensors.lux) + ",";
  json += "\"bh_ok\":" + String(sensors.bh1750Ok ? "true" : "false") + ",";
  json += "\"soil_pct\":" + String(sensors.soilPct) + ",";
  json += "\"soil_raw\":" + String(sensors.soilRaw) + ",";
  json += "\"dry\":" + String(soilDryRaw) + ",";
  json += "\"wet\":" + String(soilWetRaw) + ",";
  json += "\"wifi_ok\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
  json += "\"sta_ip\":\"" + WiFi.localIP().toString() + "\",";
  json += "\"ap_ip\":\"" + WiFi.softAPIP().toString() + "\",";
  json += "\"ssid\":\"" + wifiSsid + "\",";
  json += "\"static_ip\":\"" + staticIpStr + "\",";
  json += "\"gw_ip\":\"" + gatewayIpStr + "\",";
  json += "\"subnet\":\"" + subnetMaskStr + "\",";
  json += "\"mdns_host\":\"" + mdnsHost + "\",";
  json += "\"plc_ip\":\"" + plcIp + "\",";
  json += "\"plc_port\":" + String(plcPort) + ",";
  json += "\"plcauto\":" + String(plcAutoIp ? "true" : "false") + ",";
  json += "\"plc_ok\":" + String(plcConnected ? "true" : "false") + ",";
  json += "\"plc_out\":" + String(plcOutputsReg) + ",";
  json += "\"plc_alm\":" + String(plcAlarmsReg) + ",";
  json += "\"pi_pct\":" + String(plcPiPct) + ",";
  json += "\"tdiff\":" + String(plcTempDiff10 / 10.0f, 1) + ",";
  json += "\"tset\":" + String(plcTargetTemp10 / 10.0f, 1) + ",";
  json += "\"inband\":" + String(plcInBandPct10 / 10.0f, 1) + ",";
  json += "\"mqtthost\":\"" + mqttHost + "\",";
  json += "\"mqttport\":" + String(mqttPort) + ",";
  json += "\"mqtttop\":\"" + mqttTopic + "\",";
  json += "\"tg_set\":" + String(tgToken.length() > 0 && tgChatId.length() > 0 ? "true" : "false") + ",";
  json += "\"tgchat\":\"" + tgChatId + "\",";
  struct tm tClk;
  bool timeOk = getLocalClock(tClk);
  uint16_t remS = 0;
  if (webSchedActive) {
    unsigned long el = (millis() - webSchedStartMs) / 1000UL;
    remS = (el < webSchedActiveDurS) ? (uint16_t)(webSchedActiveDurS - el) : 0;
  }
  json += "\"time_ok\":" + String(timeOk ? "true" : "false") + ",";
  json += "\"clock\":\"" + getClockText() + "\",";
  json += "\"s1en\":" + String(sched1En ? "true" : "false") + ",";
  json += "\"s1h\":" + String(sched1Hour) + ",";
  json += "\"s1m\":" + String(sched1Min) + ",";
  json += "\"s2en\":" + String(sched2En ? "true" : "false") + ",";
  json += "\"s2h\":" + String(sched2Hour) + ",";
  json += "\"s2m\":" + String(sched2Min) + ",";
  json += "\"sdur\":" + String(schedDurS) + ",";
  json += "\"ssoil\":" + String(schedSoilMax) + ",";
  json += "\"sact\":" + String(webSchedActive ? "true" : "false") + ",";
  json += "\"srem\":" + String(remS) + ",";
  json += "\"cust\":" + String(customThresh ? "true" : "false") + ",";
  json += "\"wauto\":" + String((customThresh && webAutoLoop) ? "true" : "false") + ",";
  json += "\"ton\":" + String(thTempOn, 1) + ",";
  json += "\"toff\":" + String(thTempOff, 1) + ",";
  json += "\"slon\":" + String(thSoilLow) + ",";
  json += "\"sloff\":" + String(thSoilHigh) + ",";
  json += "\"lxon\":" + String(thLuxOn) + ",";
  json += "\"lxoff\":" + String(thLuxOff);
  json += "}";
  return json;
}

void processWebAutoControl() {
  if (!plcConnected || webSchedActive || !webAutoLoop) return;
  if (!customThresh) {
    if ((plcOutputsReg & 32) == 0 && (!webAutoMode || webCtrlSeq == 0)) {
      webAutoMode = true;
      webManFan = false;
      webManPump = false;
      webManLight = false;
      webCtrlSeq = (webCtrlSeq >= 15) ? 1 : (uint8_t)(webCtrlSeq + 1);
      lastPlcPollMs = 0;
      syncWithPlc();
    }
    return;
  }

  if (!sensors.dht1Ok) latchFan = false;
  else if (sensors.temp1 >= thTempOn) latchFan = true;
  else if (sensors.temp1 <= thTempOff) latchFan = false;

  bool floatOk = (plcOutputsReg & 16) != 0;
  if (!sensors.soilOk || !floatOk || pumpLocked40s) {
    latchPump = false;
    pumpRunStartMs = 0;
  } else {
    if (sensors.soilPct <= thSoilLow) latchPump = true;
    else if (sensors.soilPct >= thSoilHigh) {
      latchPump = false;
      pumpRunStartMs = 0;
    }
    if (latchPump) {
      if (pumpRunStartMs == 0) pumpRunStartMs = millis();
      else if (millis() - pumpRunStartMs >= 40000UL) {
        latchPump = false;
        pumpLocked40s = true;
      }
    } else {
      pumpRunStartMs = 0;
    }
  }

  if (!sensors.bh1750Ok) latchLight = false;
  else if (sensors.lux <= thLuxOn) latchLight = true;
  else if (sensors.lux >= thLuxOff) latchLight = false;

  bool plcNativeAuto = (plcOutputsReg & 32) != 0;
  if (plcNativeAuto || webCtrlSeq == 0 || webAutoMode ||
      webManFan != latchFan || webManPump != latchPump || webManLight != latchLight) {
    webAutoMode = false;
    webManFan   = latchFan;
    webManPump  = latchPump;
    webManLight = latchLight;
    webCtrlSeq = (webCtrlSeq >= 15) ? 1 : (uint8_t)(webCtrlSeq + 1);
    lastPlcPollMs = 0;
    syncWithPlc();
  }
}

void startWebWatering(bool ignoreSoilLimit) {
  if (!plcConnected) return;
  if (!ignoreSoilLimit && sensors.soilPct >= schedSoilMax) return;
  webAutoMode = false;
  webManFan   = (plcOutputsReg & 1) != 0;
  webManPump  = true;
  webManLight = (plcOutputsReg & 8) != 0;
  webSchedActive = true;
  webSchedStartMs = millis();
  webSchedActiveDurS = max<uint16_t>(schedDurS, 1);
  webCtrlSeq = (webCtrlSeq >= 15) ? 1 : (uint8_t)(webCtrlSeq + 1);
  lastPlcPollMs = 0;
  syncWithPlc();
}

void stopWebWatering(bool backToAuto) {
  webSchedActive = false;
  if (backToAuto) {
    webAutoLoop = true;
    if (customThresh) {
      processWebAutoControl();
    } else {
      webAutoMode = true;
      webManFan   = false;
      webManPump  = false;
      webManLight = false;
      webCtrlSeq = (webCtrlSeq >= 15) ? 1 : (uint8_t)(webCtrlSeq + 1);
      lastPlcPollMs = 0;
      syncWithPlc();
    }
  }
}

void processWebSchedule() {
  if (webSchedActive) {
    if ((millis() - webSchedStartMs) >= (unsigned long)webSchedActiveDurS * 1000UL) {
      stopWebWatering(true);
    }
    return;
  }
  struct tm t;
  if (!getLocalClock(t)) return;
  int key = t.tm_yday * 1440 + t.tm_hour * 60 + t.tm_min;
  bool isAutoNow = ((plcOutputsReg & 32) != 0) || (customThresh && webAutoLoop);
  bool floatOk = (plcOutputsReg & 16) != 0;
  if (sched1En && t.tm_hour == sched1Hour && t.tm_min == sched1Min && key != lastSchedKey1) {
    lastSchedKey1 = key;
    if (plcConnected && isAutoNow && floatOk && sensors.soilPct < schedSoilMax) {
      startWebWatering(false);
      return;
    }
  }
  if (sched2En && t.tm_hour == sched2Hour && t.tm_min == sched2Min && key != lastSchedKey2) {
    lastSchedKey2 = key;
    if (plcConnected && isAutoNow && floatOk && sensors.soilPct < schedSoilMax) {
      startWebWatering(false);
      return;
    }
  }
}

// ==================== IoT MQTT 3.1.1 (KHONG CAN THU VIEN) ====================
void appendMqttStr(uint8_t *buf, int &idx, const String &s) {
  uint16_t l = (uint16_t)s.length();
  buf[idx++] = (l >> 8) & 0xFF;
  buf[idx++] = l & 0xFF;
  memcpy(buf + idx, s.c_str(), l);
  idx += l;
}

void publishMqttTelemetry() {
  if (mqttHost.length() == 0 || WiFi.status() != WL_CONNECTED) return;

  if (!mqttClient.connected()) {
    if (!mqttClient.connect(mqttHost.c_str(), mqttPort, 300)) return;
    // Gui MQTT CONNECT (3.1.1)
    uint8_t conn[64];
    int idx = 2;
    conn[idx++] = 0x00; conn[idx++] = 0x04;
    conn[idx++] = 'M'; conn[idx++] = 'Q'; conn[idx++] = 'T'; conn[idx++] = 'T';
    conn[idx++] = 0x04; // Protocol level 4
    conn[idx++] = 0x02; // Clean session
    conn[idx++] = 0x00; conn[idx++] = 60; // Keepalive 60s
    appendMqttStr(conn, idx, "ESP32_PLC_House");
    conn[0] = 0x10;
    conn[1] = (uint8_t)(idx - 2);
    mqttClient.write(conn, idx);
    delay(40);
    while (mqttClient.available()) mqttClient.read();
  }

  String payload = "{\"t1\":" + String(sensors.temp1, 1)
                 + ",\"h1\":" + String(sensors.hum1, 1)
                 + ",\"t2\":" + String(sensors.temp2, 1)
                 + ",\"h2\":" + String(sensors.hum2, 1)
                 + ",\"lux\":" + String(sensors.lux)
                 + ",\"soil\":" + String(sensors.soilPct)
                 + ",\"plc\":" + String(plcConnected ? 1 : 0)
                 + ",\"out\":" + String(plcOutputsReg)
                 + ",\"alm\":" + String(plcAlarmsReg)
                 + ",\"inband\":" + String(plcInBandPct10 / 10.0f, 1) + "}";

  uint16_t topLen = (uint16_t)mqttTopic.length();
  uint32_t remLen = 2 + topLen + payload.length();
  if (remLen > 127) {
    // Ho tro MQTT remaining length 2 byte
    uint8_t hdr[4];
    hdr[0] = 0x30;
    hdr[1] = (uint8_t)((remLen & 0x7F) | 0x80);
    hdr[2] = (uint8_t)((remLen >> 7) & 0x7F);
    mqttClient.write(hdr, 3);
  } else {
    uint8_t hdr[2] = {0x30, (uint8_t)remLen};
    mqttClient.write(hdr, 2);
  }
  uint8_t tlen[2] = {(uint8_t)(topLen >> 8), (uint8_t)(topLen & 0xFF)};
  mqttClient.write(tlen, 2);
  mqttClient.print(mqttTopic);
  mqttClient.print(payload);
}

// ==================== CANH BAO TELEGRAM (TUY CHON) ====================
String urlEncodeSimple(const String &s) {
  String out;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.') out += c;
    else if (c == ' ') out += "%20";
    else if (c == '\n') out += "%0A";
    else {
      char buf[4];
      snprintf(buf, sizeof(buf), "%%%02X", (unsigned char)c);
      out += buf;
    }
  }
  return out;
}

void checkAndSendTelegramAlert() {
  if (tgToken.length() == 0 || tgChatId.length() == 0 || WiFi.status() != WL_CONNECTED) return;

  uint16_t newBits = plcAlarmsReg & (~prevAlarmNotified);
  if (plcAlarmsReg == 0) {
    prevAlarmNotified = 0;
    return;
  }
  if (newBits == 0 || (millis() - lastTgMs < 60000UL && prevAlarmNotified != 0)) return;

  String msg = "[NHA KINH PLC] CANH BAO:\n";
  if (plcAlarmsReg & 0x01) msg += "- Can nuoc be tuoi (Phao CTP5)\n";
  if (plcAlarmsReg & 0x02) msg += "- Qua nhiet (" + String(sensors.temp1, 1) + " C)\n";
  if (plcAlarmsReg & 0x04) msg += "- Mat ket noi ESP32-PLC\n";
  if (plcAlarmsReg & 0x08) msg += "- Loi cam bien moi truong\n";
  if (plcAlarmsReg & 0x10) msg += "- Bom chay qua thoi gian an toan!\n";
  if (plcAlarmsReg & 0x20) msg += "- Nhiet do qua thap (" + String(sensors.temp1, 1) + " C)\n";

  WiFiClientSecure client;
  client.setInsecure();
  if (client.connect("api.telegram.org", 443, 3000)) {
    String url = "/bot" + tgToken + "/sendMessage?chat_id=" + tgChatId + "&text=" + urlEncodeSimple(msg);
    client.print(String("GET ") + url + " HTTP/1.1\r\nHost: api.telegram.org\r\nConnection: close\r\n\r\n");
    lastTgMs = millis();
    prevAlarmNotified = plcAlarmsReg;
    client.stop();
  }
}

// ==================== LENH SERIAL 115200 BAUD ====================
void printStatus() {
  Serial.print(F("HOUSE|T1="));   Serial.print(sensors.temp1, 1);
  Serial.print(F("|H1="));        Serial.print(sensors.hum1, 1);
  Serial.print(F("|DHT1="));      Serial.print(sensors.dht1Ok ? 1 : 0);
  Serial.print(F("|T2="));        Serial.print(sensors.temp2, 1);
  Serial.print(F("|H2="));        Serial.print(sensors.hum2, 1);
  Serial.print(F("|DHT2="));      Serial.print(sensors.dht2Ok ? 1 : 0);
  Serial.print(F("|LUX="));       Serial.print(sensors.lux);
  Serial.print(F("|BH="));        Serial.print(sensors.bh1750Ok ? 1 : 0);
  Serial.print(F("|SOIL="));      Serial.print(sensors.soilPct);
  Serial.print(F("%(RAW="));     Serial.print(sensors.soilRaw);
  Serial.print(F(")|WIFI="));     Serial.print(WiFi.status() == WL_CONNECTED ? 1 : 0);
  Serial.print(F("|IP="));        Serial.print(WiFi.localIP().toString());
  Serial.print(F("|PLC="));       Serial.print(plcConnected ? 1 : 0);
  Serial.print(F("|OUT=0x"));     Serial.print(plcOutputsReg, HEX);
  Serial.print(F("|ALM=0x"));     Serial.print(plcAlarmsReg, HEX);
  Serial.print(F("|PI="));        Serial.print(plcPiPct);
  Serial.print(F("%|INBAND="));   Serial.println(plcInBandPct10 / 10.0f, 1);
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd.equalsIgnoreCase("PING")) {
    Serial.println(F("PONG"));
  } else if (cmd.equalsIgnoreCase("STATUS")) {
    printStatus();
  } else if (cmd.equalsIgnoreCase("CLEAR_HIST")) {
    histHead = 0;
    histCount = 0;
    Serial.println(F("HIST_CLEARED"));
  } else if (cmd.equalsIgnoreCase("CAL_DRY")) {
    uint16_t r = 0; uint8_t p = 0; bool ok = false;
    readSoilSensor(r, p, ok);
    soilDryRaw = r;
    saveSettings();
    Serial.print(F("CAL_DRY_OK:")); Serial.println(soilDryRaw);
  } else if (cmd.equalsIgnoreCase("CAL_WET")) {
    uint16_t r = 0; uint8_t p = 0; bool ok = false;
    readSoilSensor(r, p, ok);
    soilWetRaw = r;
    saveSettings();
    Serial.print(F("CAL_WET_OK:")); Serial.println(soilWetRaw);
  } else if (cmd.startsWith("SET_SOIL_CAL:")) {
    int comma = cmd.indexOf(',', 13);
    if (comma > 13) {
      soilDryRaw = (uint16_t)constrain(cmd.substring(13, comma).toInt(), 0, 4095);
      soilWetRaw = (uint16_t)constrain(cmd.substring(comma + 1).toInt(), 0, 4095);
      saveSettings();
      Serial.print(F("SOIL_CAL_OK:"));
      Serial.print(soilDryRaw); Serial.print(','); Serial.println(soilWetRaw);
    }
  } else if (cmd.startsWith("SET_WIFI:")) {
    int comma = cmd.indexOf(',', 9);
    if (comma > 9) {
      wifiSsid = cmd.substring(9, comma);
      wifiPass = cmd.substring(comma + 1);
      saveSettings();
      startWifiConnection();
      Serial.print(F("WIFI_SAVED:")); Serial.println(wifiSsid);
    }
  } else if (cmd.startsWith("SET_NET:")) {
    // SET_NET:<staticIp>,<gateway>,<subnet>,<mdnsHost>
    String rest = cmd.substring(8);
    int c1 = rest.indexOf(',');
    int c2 = (c1 >= 0) ? rest.indexOf(',', c1 + 1) : -1;
    int c3 = (c2 >= 0) ? rest.indexOf(',', c2 + 1) : -1;
    if (c1 >= 0 && c2 > c1) {
      staticIpStr = rest.substring(0, c1);
      gatewayIpStr = rest.substring(c1 + 1, c2);
      subnetMaskStr = (c3 > c2) ? rest.substring(c2 + 1, c3) : rest.substring(c2 + 1);
      if (c3 > c2 && rest.substring(c3 + 1).length() > 0) mdnsHost = rest.substring(c3 + 1);
      saveSettings();
      startWifiConnection();
      Serial.print(F("NET_SAVED:")); Serial.print(staticIpStr);
      Serial.print('|'); Serial.print(mdnsHost); Serial.println(F(".local"));
    }
  } else if (cmd.startsWith("SET_PLC:")) {
    String rest = cmd.substring(8);
    int c1 = rest.indexOf(',');
    if (c1 > 0) {
      plcIp = rest.substring(0, c1);
      plcPort = (uint16_t)constrain(rest.substring(c1 + 1).toInt(), 1, 65535);
    } else {
      plcIp = rest;
    }
    if (plcClient.connected()) plcClient.stop();
    plcConnected = false;
    saveSettings();
    Serial.print(F("PLC_SAVED:")); Serial.print(plcIp); Serial.print(':'); Serial.println(plcPort);
  } else if (cmd.startsWith("PLC_SYNC:")) {
    plcSyncEnabled = (cmd.substring(9).toInt() != 0);
    saveSettings();
    Serial.print(F("PLC_SYNC:")); Serial.println(plcSyncEnabled ? 1 : 0);
  }
}

void readSerialCommands() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (serialBuffer.length() > 0) {
        handleCommand(serialBuffer);
        serialBuffer = "";
      }
    } else if (serialBuffer.length() < 96) {
      serialBuffer += c;
    }
  }
}

// ==================== WEB DASHBOARD (PORT 80) ====================
const char WEB_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32 Nha Kinh + PLC S7-1200</title>
<style>
  body{margin:0;font-family:system-ui,sans-serif;background:#0f172a;color:#f8fafc;padding:16px}
  .wrap{max-width:940px;margin:0 auto}
  .card{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:16px;margin-bottom:14px}
  h2{margin:0 0 10px;font-size:1.06rem;color:#38bdf8}
  .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(160px,1fr));gap:10px}
  .stat{background:#0f172a;border:1px solid #334155;border-radius:8px;padding:10px}
  .lbl{font-size:0.78rem;color:#94a3b8}
  .val{font-size:1.12rem;font-weight:700;margin-top:3px}
  .sub{font-size:0.75rem;color:#64748b;margin-top:2px}
  .btns{display:flex;flex-wrap:wrap;gap:8px;margin-top:10px}
  button,a.btn{padding:8px 13px;border:0;border-radius:8px;font-weight:700;cursor:pointer;background:#38bdf8;color:#0f172a;text-decoration:none;font-size:0.86rem;display:inline-block}
  button.sec,a.sec{background:#334155;color:#f8fafc}
  button.ctrl{background:#1e293b;color:#cbd5e1;border:1px solid #475569}
  button.ctrl.active{background:#22c55e;color:#052e16;border-color:#4ade80}
  button.ctrl.warnbtn{background:#ef4444;color:#fff;border-color:#f87171}
  .ctrlbox{margin-top:12px;padding:12px;background:#0f172a;border:1px solid #334155;border-radius:10px}
  .row{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin:6px 0}
  .row input[type=number]{width:68px;margin:0;padding:6px 8px}
  .row input[type=checkbox]{width:18px;height:18px;margin:0}
  input{width:100%;padding:8px 10px;border-radius:8px;border:1px solid #475569;background:#0f172a;color:#f8fafc;box-sizing:border-box;margin:4px 0 10px}
  label{font-size:0.83rem;color:#cbd5e1}
  .pill{display:inline-block;padding:4px 10px;border-radius:999px;font-size:0.79rem;font-weight:600;margin:4px 4px 0 0;background:#0f172a;border:1px solid #334155}
  .on{background:rgba(34,197,94,.18);border-color:#22c55e;color:#86efac}
  .warn{background:rgba(239,68,68,.18);border-color:#ef4444;color:#fca5a5}
  canvas{width:100%;height:210px;background:#0f172a;border:1px solid #334155;border-radius:8px;display:block}
</style>
</head>
<body>
<div class="wrap">
  <div class="card">
    <h2>1. Giam sat Moi truong &amp; Trang thai PLC S7-1200</h2>
    <div class="grid">
      <div class="stat"><div class="lbl">DHT22 #1 (Trong nha)</div><div class="val" id="d1">--</div><div class="sub" id="d1s">--</div></div>
      <div class="stat"><div class="lbl">DHT22 #2 (Ngoai/Vung 2)</div><div class="val" id="d2">--</div><div class="sub" id="d2s">--</div></div>
      <div class="stat"><div class="lbl">BH1750 Anh sang</div><div class="val" id="lx">--</div><div class="sub" id="lxs">--</div></div>
      <div class="stat"><div class="lbl">Do am dat V2.0</div><div class="val" id="sl">--</div><div class="sub" id="sls">--</div></div>
      <div class="stat"><div class="lbl">Wi-Fi STA</div><div class="val" id="wf">--</div><div class="sub" id="wfs">--</div></div>
      <div class="stat"><div class="lbl">PLC S7-1200 (Modbus)</div><div class="val" id="pl">--</div><div class="sub" id="pls">--</div></div>
    </div>
    <div style="margin-top:10px">
      <span class="pill" id="p_mode">Che do: -</span>
      <span class="pill" id="p_fan">Quat (Q0.0): -</span>
      <span class="pill" id="p_pump">Bom (Q0.1): -</span>
      <span class="pill" id="p_light">Den LED (Q0.3): -</span>
      <span class="pill" id="p_float">Phao CTP5 (I0.0): -</span>
      <span class="pill" id="p_alm">Canh bao: -</span>
    </div>
    <div class="ctrlbox">
      <div class="lbl" style="margin-bottom:6px">Dieu khien Tai 12V / Relay 24V (qua PLC S7-1200)</div>
      <div class="btns" style="margin-top:0">
        <button class="ctrl" id="btn_auto" onclick="ctrl('mode','auto')">Che do: AUTO</button>
        <button class="ctrl" id="btn_man" onclick="ctrl('mode','manual')">Che do: MANUAL</button>
        <button class="ctrl" id="btn_fan" onclick="ctrl('dev','fan')">Quat 12V (Q0.0): -</button>
        <button class="ctrl" id="btn_pump" onclick="ctrl('dev','pump')">Bom 12V (Q0.1): -</button>
        <button class="ctrl" id="btn_light" onclick="ctrl('dev','light')">Den LED 12V (Q0.3): -</button>
        <button class="sec" onclick="ctrl('dev','alloff')">Tat het (Manual)</button>
        <button class="sec" onclick="ctrl('dev','rst')">Reset Canh bao</button>
      </div>
      <div class="sub" id="ctrl_note" style="margin-top:6px">Bam Quat / Bom / Den se tu chuyen sang MANUAL de bat/tat tay ngay. Rieng Bom chi chay khi Phao DU NUOC (I0.0=1).</div>
    </div>
    <div class="ctrlbox">
      <div class="row" style="justify-content:space-between;margin-top:0">
        <div class="lbl">Hen gio Tuoi Tu Dong (Dong ho UTC+7: <strong id="clk" style="color:#38bdf8">--:--:--</strong>)</div>
        <span class="pill" id="p_sched" style="margin:0">Cho lich...</span>
      </div>
      <div class="row">
        <label><input type="checkbox" id="s1en" checked> Lich 1 (Sang):</label>
        <input type="number" id="s1h" min="0" max="23" value="6"><span>:</span><input type="number" id="s1m" min="0" max="59" value="0">
        <label style="margin-left:10px"><input type="checkbox" id="s2en" checked> Lich 2 (Chieu):</label>
        <input type="number" id="s2h" min="0" max="23" value="17"><span>:</span><input type="number" id="s2m" min="0" max="59" value="0">
      </div>
      <div class="row">
        <label>Thoi gian tuoi (giay):</label><input type="number" id="sdur" min="3" max="120" value="15">
        <label style="margin-left:10px">Bo qua neu dat &gt;= (%):</label><input type="number" id="ssoil" min="10" max="100" value="65">
      </div>
      <div class="btns" style="margin-top:6px">
        <button onclick="saveSched(0)">Luu Lich Tuoi</button>
        <button class="sec" onclick="saveSched(1)">Tuoi thu ngay theo lich</button>
        <button class="sec" onclick="stopSched()">Dung tuoi / Ve AUTO</button>
        <button class="sec" onclick="syncTime()">Dong bo gio may tinh</button>
      </div>
      <div class="sub" id="sched_msg" style="margin-top:6px;color:#86efac"></div>
    </div>
    <div class="ctrlbox">
      <div class="row" style="justify-content:space-between;margin-top:0">
        <div class="lbl">Cai dat Nguong Tu Dong (Quat / Bom / Den LED)</div>
        <span class="pill" id="p_thresh" style="margin:0">Mac dinh PLC</span>
      </div>
      <div class="row">
        <label>Quat (C): Bat &gt;=</label><input type="number" step="0.5" id="ton" min="10" max="60" value="30">
        <label>Tat &lt;=</label><input type="number" step="0.5" id="toff" min="5" max="55" value="28">
      </div>
      <div class="row">
        <label>Bom (Am dat %): Bat &lt;=</label><input type="number" id="slon" min="0" max="95" value="40">
        <label>Tat &gt;=</label><input type="number" id="sloff" min="5" max="100" value="65">
      </div>
      <div class="row">
        <label>Den (Anh sang Lux): Bat &lt;=</label><input type="number" id="lxon" min="0" max="10000" value="500">
        <label>Tat &gt;=</label><input type="number" id="lxoff" min="10" max="20000" value="1200">
      </div>
      <div class="btns" style="margin-top:6px">
        <button onclick="saveThresh(0)">Luu &amp; Ap dung Nguong</button>
        <button class="sec" onclick="saveThresh(1)">Mac dinh PLC (30C / 40% / 500lx)</button>
      </div>
      <div class="sub" id="thresh_msg" style="margin-top:6px;color:#86efac"></div>
    </div>
    <div class="btns">
      <button class="sec" onclick="cal('CAL_DRY')">Chot diem KHO (0%)</button>
      <button class="sec" onclick="cal('CAL_WET')">Chot diem UOT (100%)</button>
      <a class="btn" href="/api/history.csv" download="greenhouse_log.csv">Tai File CSV Danh gia</a>
      <button class="sec" onclick="cal('CLEAR_HIST')">Xoa Log do moi</button>
    </div>
  </div>

  <div class="card">
    <h2>2. Danh gia Kha nang Duy tri Thong so Dat &amp; Do thi (60 phut gan nhat)</h2>
    <div class="grid" style="margin-bottom:10px">
      <div class="stat"><div class="lbl">Muc tieu nhiet do dat</div><div class="val" id="ev_tset">--</div><div class="sub">Tu PLC S7-1200</div></div>
      <div class="stat"><div class="lbl">Chenh lech Ngoai - Trong</div><div class="val" id="ev_diff">--</div><div class="sub">Delta T = T2 - T1</div></div>
      <div class="stat"><div class="lbl">Ty le duy tri dat chuan</div><div class="val" id="ev_band">--</div><div class="sub">Thoi gian trong dai dat</div></div>
      <div class="stat"><div class="lbl">Cong suat PI Quat</div><div class="val" id="ev_pi">--</div><div class="sub">PWM chu ky 10s</div></div>
    </div>
    <canvas id="chart" width="880" height="210"></canvas>
    <div class="sub" style="margin-top:6px">Chu thich: <span style="color:#f87171">T1 Trong nha (C)</span> | <span style="color:#fbbf24">T2 Ngoai/V2 (C)</span> | <span style="color:#38bdf8">Do am KK (%)</span> | <span style="color:#4ade80">Do am dat (%)</span></div>
  </div>

  <div class="card">
    <h2>3. Cau hinh Wi-Fi, PLC S7-1200 &amp; IoT (MQTT / Telegram)</h2>
    <form onsubmit="return saveCfg(event)">
      <div class="grid">
        <div><label>Wi-Fi SSID (cung Router voi PLC)</label><input id="ssid" placeholder="Ten Wi-Fi"></div>
        <div><label>Wi-Fi Password</label><input id="pass" type="password" placeholder="De trong neu giu cu"></div>
        <div><label>IP tinh ESP32 (de trong = DHCP)</label><input id="staticip" placeholder="192.168.1.201"></div>
        <div><label>Gateway / Subnet</label><input id="gwip" placeholder="192.168.1.1"></div>
        <div><label>Ten mien mDNS (.local)</label><input id="mdnshost" placeholder="houseplc"></div>
        <div><label>IP PLC S7-1200</label><input id="plcip" value="192.168.1.200"></div>
        <div><label>Port Modbus TCP</label><input id="plcport" type="number" value="502"></div>
        <div class="row" style="grid-column:1/-1;margin:0 0 8px"><label><input type="checkbox" id="plcauto" checked> Tu dong tim IP PLC (.200 theo mang Wi-Fi hien tai)</label></div>
        <div><label>MQTT Broker (tuy chon)</label><input id="mqtthost" placeholder="vd: broker.hivemq.com"></div>
        <div><label>MQTT Port / Topic</label><input id="mqtttop" placeholder="plc_house/telemetry"></div>
        <div><label>Telegram Bot Token (tuy chon)</label><input id="tgtok" type="password" placeholder="De trong neu khong doi"></div>
        <div><label>Telegram Chat ID</label><input id="tgchat" placeholder="vd: 123456789"></div>
      </div>
      <div class="btns" style="margin-top:0">
        <button type="submit">Luu &amp; Ket noi lai</button>
        <button type="button" class="sec" onclick="useAutoNet()">Che do Tu dong DHCP + PLC (.200)</button>
      </div>
    </form>
    <div id="msg" style="margin-top:8px;font-size:.86rem;color:#86efac"></div>
  </div>
</div>
<script>
function setPill(el,txt,cls){ el.textContent=txt; el.className='pill '+(cls||''); }
function alarmText(a){
  if(!a) return 'BINH THUONG';
  let t=[];
  if(a&1) t.push('CAN NUOC');
  if(a&2) t.push('QUA NHIET');
  if(a&4) t.push('MAT ESP32');
  if(a&8) t.push('LOI CAM BIEN');
  if(a&16) t.push('TIMEOUT BOM');
  if(a&32) t.push('QUA LANH');
  return t.join(' + ');
}
function drawChart(pts){
  const cv=document.getElementById('chart'), ctx=cv.getContext('2d');
  const W=cv.width, H=cv.height;
  ctx.clearRect(0,0,W,H);
  ctx.strokeStyle='#1e293b'; ctx.lineWidth=1;
  for(let y=20;y<H;y+=40){ ctx.beginPath(); ctx.moveTo(0,y); ctx.lineTo(W,y); ctx.stroke(); }
  if(!pts || pts.length<2){
    ctx.fillStyle='#64748b'; ctx.font='13px sans-serif';
    ctx.fillText('Dang thu thap du lieu lich su (10s/mau)...', 20, 40);
    return;
  }
  const plot=(arr,maxV,col)=>{
    ctx.strokeStyle=col; ctx.lineWidth=2; ctx.beginPath();
    arr.forEach((v,i)=>{
      const x=10+(W-20)*i/(arr.length-1);
      const y=H-15-(H-30)*Math.min(Math.max(v,0),maxV)/maxV;
      if(i===0) ctx.moveTo(x,y); else ctx.lineTo(x,y);
    });
    ctx.stroke();
  };
  plot(pts.map(p=>p.t1), 50, '#f87171');
  plot(pts.map(p=>p.t2), 50, '#fbbf24');
  plot(pts.map(p=>p.h1), 100, '#38bdf8');
  plot(pts.map(p=>p.s),  100, '#4ade80');
}
let cfgLoaded=false, timeSynced=false;
async function refresh(){
  try{
    const r=await fetch('/api/status'); const d=await r.json();
    if(!cfgLoaded){
      cfgLoaded=true;
      ssid.value=d.ssid||''; staticip.value=d.static_ip||''; gwip.value=d.gw_ip||'192.168.1.1'; mdnshost.value=d.mdns_host||'houseplc';
      plcip.value=d.plc_ip||'192.168.1.200'; plcport.value=d.plc_port||502; plcauto.checked=(d.plcauto!==false);
      mqtthost.value=d.mqtthost||''; mqtttop.value=d.mqtttop||'plc_house/telemetry'; tgchat.value=d.tgchat||'';
      s1en.checked=!!d.s1en; s1h.value=d.s1h; s1m.value=d.s1m;
      s2en.checked=!!d.s2en; s2h.value=d.s2h; s2m.value=d.s2m;
      sdur.value=d.sdur; ssoil.value=d.ssoil;
      ton.value=d.ton; toff.value=d.toff;
      slon.value=d.slon; sloff.value=d.sloff;
      lxon.value=d.lxon; lxoff.value=d.lxoff;
    }
    if(!d.time_ok && !timeSynced){ timeSynced=true; syncTime(true); }
    clk.textContent=d.clock||'--:--:--';
    setPill(p_sched, d.sact?('DANG TUOI THEO LICH ('+d.srem+'s)'):'Cho dung gio ('+(d.s1en?String(d.s1h).padStart(2,'0')+':'+String(d.s1m).padStart(2,'0'):'Tat')+' / '+(d.s2en?String(d.s2h).padStart(2,'0')+':'+String(d.s2m).padStart(2,'0'):'Tat')+')', d.sact?'on':'');
    setPill(p_thresh, d.cust?('Nguong Web: '+d.ton+'/'+d.toff+'C | '+d.slon+'/'+d.sloff+'% | '+d.lxon+'/'+d.lxoff+'lx'):'Mac dinh PLC (30/28C | 40/65% | 500/1200lx)', d.cust?'on':'');
    d1.textContent=d.t1.toFixed(1)+' C / '+d.h1.toFixed(1)+' %'; d1s.textContent=d.dht1_ok?'GPIO4 OK':'LOI/CHUA CAM';
    d2.textContent=d.t2.toFixed(1)+' C / '+d.h2.toFixed(1)+' %'; d2s.textContent=d.dht2_ok?'GPIO18 OK':'LOI/CHUA CAM';
    lx.textContent=d.lux+' lx'; lxs.textContent=d.bh_ok?'I2C 21/22 OK':'LOI/CHUA CAM';
    sl.textContent=d.soil_pct+' %'; sls.textContent='ADC='+d.soil_raw+' (Dry:'+d.dry+' Wet:'+d.wet+')';
    wf.textContent=d.wifi_ok?d.sta_ip:'Chua ket noi'; wfs.textContent='http://'+(d.mdns_host||'houseplc')+'.local | AP: '+d.ap_ip;
    pl.textContent=d.plc_ok?'ONLINE':'OFFLINE'; pls.textContent=d.plc_ip+':'+d.plc_port;
    ev_tset.textContent=d.tset.toFixed(1)+' C';
    ev_diff.textContent=(d.tdiff>=0?'+':'')+d.tdiff.toFixed(1)+' C';
    ev_band.textContent=d.inband.toFixed(1)+' %';
    ev_pi.textContent=d.pi_pct+' %'+(d.plc_out&64?' (PI)':' (ON/OFF)');
    const o=d.plc_out, a=d.plc_alm;
    const isAuto=!!(d.sact || d.wauto || (o&32));
    const modeTxt=d.sact?'AUTO [TUOI LICH]':(d.wauto?'AUTO (Nguong Web)':((o&32)?'AUTO':'MANUAL'))+(o&128?' [LICH PLC]':'');
    setPill(p_mode, modeTxt, isAuto?'on':'');
    setPill(p_fan,'Quat (Q0.0): '+(o&1?'BAT':'TAT'),(o&1)?'on':'');
    setPill(p_pump,'Bom (Q0.1): '+(o&2?'BAT':'TAT'),(o&2)?'on':'');
    setPill(p_light,'Den LED (Q0.3): '+(o&8?'BAT':'TAT'),(o&8)?'on':'');
    setPill(p_float,'Phao CTP5 (I0.0): '+(o&16?'DU NUOC':'CAN NUOC'),(o&16)?'on':'warn');
    setPill(p_alm,'Canh bao: '+alarmText(a),a?'warn':'on');
    updateCtrlBtns(d);
  }catch(e){}
}
function updateCtrlBtns(d){
  const o=d.plc_out, isAuto=!!(d.sact || d.wauto || (o&32)), fan=(o&1)!==0, pump=(o&2)!==0, light=(o&8)!==0, floatOk=(o&16)!==0;
  btn_auto.className='ctrl'+(isAuto?' active':'');
  btn_man.className='ctrl'+(!isAuto?' warnbtn':'');
  btn_fan.className='ctrl'+(fan?' active':'');
  btn_fan.textContent='Quat 12V (Q0.0): '+(fan?'DANG BAT':'DANG TAT');
  btn_pump.className='ctrl'+(pump?' active':'');
  btn_pump.textContent='Bom 12V (Q0.1): '+(pump?'DANG BAT':'DANG TAT')+(floatOk?'':' [Khoa phao]');
  btn_light.className='ctrl'+(light?' active':'');
  btn_light.textContent='Den LED 12V (Q0.3): '+(light?'DANG BAT':'DANG TAT');
}
async function ctrl(k,v){
  try{
    const r=await fetch('/api/ctrl?'+encodeURIComponent(k)+'='+encodeURIComponent(v),{method:'POST'});
    const d=await r.json();
    updateCtrlBtns(d);
    await refresh();
  }catch(e){}
}
async function saveSched(testRun){
  try{
    const body=new URLSearchParams({
      s1en:s1en.checked?'1':'0', s1h:s1h.value, s1m:s1m.value,
      s2en:s2en.checked?'1':'0', s2h:s2h.value, s2m:s2m.value,
      sdur:sdur.value, ssoil:ssoil.value, test:testRun?'1':'0'
    });
    const r=await fetch('/api/sched',{method:'POST',body});
    const d=await r.json();
    sched_msg.textContent=testRun?'Dang tuoi thu trong '+d.sdur+'s (se tu ve AUTO)...':'Da luu lich tuoi vao ESP32!';
    await refresh();
  }catch(e){}
}
async function stopSched(){
  try{
    await fetch('/api/sched?stop=1',{method:'POST'});
    sched_msg.textContent='Da dung tuoi theo lich va dua ve AUTO.';
    await refresh();
  }catch(e){}
}
async function syncTime(silent){
  try{
    const ep=Math.floor(Date.now()/1000);
    await fetch('/api/time?epoch='+ep,{method:'POST'});
    if(!silent) sched_msg.textContent='Da dong bo gio may tinh xuong ESP32!';
    await refresh();
  }catch(e){}
}
async function saveThresh(rst){
  try{
    const body=rst?new URLSearchParams({reset:'1'}):new URLSearchParams({
      ton:ton.value, toff:toff.value, slon:slon.value, sloff:sloff.value, lxon:lxon.value, lxoff:lxoff.value
    });
    const r=await fetch('/api/thresh',{method:'POST',body});
    const d=await r.json();
    ton.value=d.ton; toff.value=d.toff; slon.value=d.slon; sloff.value=d.sloff; lxon.value=d.lxon; lxoff.value=d.lxoff;
    thresh_msg.textContent=rst?'Da khoi phuc nguong mac dinh PLC (30/28C, 40/65%, 500/1200lx).':'Da luu & ap dung nguong moi len PLC!';
    await refresh();
  }catch(e){}
}
async function loadHist(){
  try{ const r=await fetch('/api/history'); drawChart(await r.json()); }catch(e){}
}
async function cal(c){ const r=await fetch('/api/cmd?c='+c,{method:'POST'}); msg.textContent=await r.text(); setTimeout(()=>{refresh();loadHist();},200); }
async function saveCfg(e){
  e.preventDefault();
  const body=new URLSearchParams({
    ssid:ssid.value, pass:pass.value, staticip:staticip.value, gwip:gwip.value, mdnshost:mdnshost.value,
    plcip:plcip.value, plcport:plcport.value, plcauto:plcauto.checked?'1':'0',
    mqtthost:mqtthost.value, mqtttop:mqtttop.value, tgtok:tgtok.value, tgchat:tgchat.value
  });
  const r=await fetch('/api/config',{method:'POST',body});
  msg.textContent=await r.text();
  setTimeout(refresh,1500);
}
function useAutoNet(){
  staticip.value='';
  plcauto.checked=true;
  saveCfg(new Event('submit'));
}
refresh();
setTimeout(loadHist,400);
setInterval(refresh,1500);
setInterval(loadHist,5000);
</script>
</body></html>
)rawliteral";

void setupWebServer() {
  webServer.on("/", HTTP_GET, []() {
    webServer.send_P(200, "text/html", WEB_HTML);
  });

  webServer.on("/favicon.ico", HTTP_GET, []() {
    webServer.send(204, "text/plain", "");
  });

  webServer.on("/api/status", HTTP_GET, []() {
    webServer.send(200, "application/json", buildTelemetryJson());
  });

  webServer.on("/api/history", HTTP_GET, []() {
    String json = "[";
    int start = (histCount == HIST_CAP) ? histHead : 0;
    for (int i = 0; i < histCount; i++) {
      int idx = (start + i) % HIST_CAP;
      const HistSample &s = histBuf[idx];
      if (i > 0) json += ",";
      json += "{\"s\":" + String(s.soil)
            + ",\"t1\":" + String(s.t1_10 / 10.0f, 1)
            + ",\"t2\":" + String(s.t2_10 / 10.0f, 1)
            + ",\"h1\":" + String(s.h1_10 / 10.0f, 1)
            + ",\"lx\":" + String(s.lux) + "}";
    }
    json += "]";
    webServer.send(200, "application/json", json);
  });

  webServer.on("/api/history.csv", HTTP_GET, []() {
    String csv = "Time_s,T1_C,H1_Pct,T2_C,H2_Pct,Lux,Soil_Pct,Fan,Pump,Light,FloatOk,Auto,PI_Pct,InBand_Pct,AlarmsHex\r\n";
    int start = (histCount == HIST_CAP) ? histHead : 0;
    for (int i = 0; i < histCount; i++) {
      int idx = (start + i) % HIST_CAP;
      const HistSample &s = histBuf[idx];
      csv += String(s.sec) + ","
          + String(s.t1_10 / 10.0f, 1) + ","
          + String(s.h1_10 / 10.0f, 1) + ","
          + String(s.t2_10 / 10.0f, 1) + ","
          + String(s.h2_10 / 10.0f, 1) + ","
          + String(s.lux) + ","
          + String(s.soil) + ","
          + String((s.outReg & 1) ? 1 : 0) + ","
          + String((s.outReg & 2) ? 1 : 0) + ","
          + String((s.outReg & 8) ? 1 : 0) + ","
          + String((s.outReg & 16) ? 1 : 0) + ","
          + String((s.outReg & 32) ? 1 : 0) + ","
          + String(s.piPct) + ","
          + String(s.inBand10 / 10.0f, 1) + ",0x"
          + String(s.almReg, HEX) + "\r\n";
    }
    webServer.sendHeader("Content-Disposition", "attachment; filename=\"greenhouse_log.csv\"");
    webServer.send(200, "text/csv", csv);
  });

  webServer.on("/api/cmd", HTTP_POST, []() {
    if (webServer.hasArg("c")) {
      handleCommand(webServer.arg("c"));
      webServer.send(200, "text/plain", "Da thuc thi: " + webServer.arg("c"));
    } else {
      webServer.send(400, "text/plain", "Missing c");
    }
  });

  webServer.on("/api/ctrl", HTTP_POST, []() {
    if (webCtrlSeq == 0) {
      webAutoMode = (plcOutputsReg & 32) != 0;
      webManFan   = (plcOutputsReg & 1) != 0;
      webManPump  = (plcOutputsReg & 2) != 0;
      webManLight = (plcOutputsReg & 8) != 0;
    }
    if (webServer.hasArg("mode")) {
      String m = webServer.arg("mode");
      if (m == "auto") {
        webSchedActive = false;
        webAutoLoop = true;
        pumpLocked40s = false;
        pumpRunStartMs = 0;
        if (customThresh) {
          processWebAutoControl();
          webServer.send(200, "application/json", buildTelemetryJson());
          return;
        } else {
          webAutoMode = true;
          webManFan = false;
          webManPump = false;
          webManLight = false;
        }
      } else if (m == "manual") {
        webAutoLoop = false;
        webAutoMode = false;
      }
    }
    if (webServer.hasArg("dev")) {
      String dv = webServer.arg("dev");
      if (dv == "rst") {
        pumpLocked40s = false;
        pumpRunStartMs = 0;
        webAlarmRst = true;
      } else if (dv == "alloff") {
        webSchedActive = false;
        webAutoLoop = false;
        webAutoMode = false;
        webManFan = false;
        webManPump = false;
        webManLight = false;
      } else {
        if (dv == "pump") webSchedActive = false;
        webAutoLoop = false;
        webAutoMode = false;
        if (dv == "fan")   webManFan   = !webManFan;
        if (dv == "pump")  webManPump  = !webManPump;
        if (dv == "light") webManLight = !webManLight;
      }
    }
    webCtrlSeq = (webCtrlSeq >= 15) ? 1 : (uint8_t)(webCtrlSeq + 1);
    lastPlcPollMs = 0;
    syncWithPlc();
    webServer.send(200, "application/json", buildTelemetryJson());
  });

  webServer.on("/api/thresh", HTTP_POST, []() {
    if (webServer.hasArg("reset") && webServer.arg("reset") == "1") {
      customThresh = false;
      thTempOn = 30.0f; thTempOff = 28.0f;
      thSoilLow = 40; thSoilHigh = 65;
      thLuxOn = 500; thLuxOff = 1200;
      webAutoLoop = true;
      webSchedActive = false;
      pumpLocked40s = false;
      pumpRunStartMs = 0;
      webAutoMode = true;
      webManFan = false; webManPump = false; webManLight = false;
      saveSettings();
      webCtrlSeq = (webCtrlSeq >= 15) ? 1 : (uint8_t)(webCtrlSeq + 1);
      lastPlcPollMs = 0;
      syncWithPlc();
      webServer.send(200, "application/json", buildTelemetryJson());
      return;
    }
    if (webServer.hasArg("ton"))   thTempOn   = constrain(webServer.arg("ton").toFloat(), 10.0f, 60.0f);
    if (webServer.hasArg("toff"))  thTempOff  = constrain(webServer.arg("toff").toFloat(), 5.0f, 55.0f);
    if (thTempOff >= thTempOn)     thTempOff  = max(5.0f, thTempOn - 0.5f);
    if (webServer.hasArg("slon"))  thSoilLow  = (uint8_t)constrain(webServer.arg("slon").toInt(), 0, 95);
    if (webServer.hasArg("sloff")) thSoilHigh = (uint8_t)constrain(webServer.arg("sloff").toInt(), 5, 100);
    if (thSoilHigh <= thSoilLow)   thSoilHigh = (uint8_t)min(100, (int)thSoilLow + 5);
    if (webServer.hasArg("lxon"))  thLuxOn    = (uint16_t)constrain(webServer.arg("lxon").toInt(), 0, 10000);
    if (webServer.hasArg("lxoff")) thLuxOff   = (uint16_t)constrain(webServer.arg("lxoff").toInt(), 10, 20000);
    if (thLuxOff <= thLuxOn)       thLuxOff   = (uint16_t)min(20000, (int)thLuxOn + 20);
    customThresh = true;
    webAutoLoop = true;
    webSchedActive = false;
    pumpLocked40s = false;
    pumpRunStartMs = 0;
    saveSettings();
    processWebAutoControl();
    webServer.send(200, "application/json", buildTelemetryJson());
  });

  webServer.on("/api/time", HTTP_POST, []() {
    if (webServer.hasArg("epoch")) {
      long long ep = atoll(webServer.arg("epoch").c_str());
      if (ep > 1700000000LL) {
        struct timeval tv;
        tv.tv_sec = (time_t)ep;
        tv.tv_usec = 0;
        settimeofday(&tv, nullptr);
      }
    }
    webServer.send(200, "application/json", buildTelemetryJson());
  });

  webServer.on("/api/sched", HTTP_POST, []() {
    if (webServer.hasArg("stop") && webServer.arg("stop") == "1") {
      stopWebWatering(true);
      webServer.send(200, "application/json", buildTelemetryJson());
      return;
    }
    if (webServer.hasArg("s1en")) sched1En = (webServer.arg("s1en") == "1");
    if (webServer.hasArg("s1h"))  sched1Hour = (uint8_t)constrain(webServer.arg("s1h").toInt(), 0, 23);
    if (webServer.hasArg("s1m"))  sched1Min  = (uint8_t)constrain(webServer.arg("s1m").toInt(), 0, 59);
    if (webServer.hasArg("s2en")) sched2En = (webServer.arg("s2en") == "1");
    if (webServer.hasArg("s2h"))  sched2Hour = (uint8_t)constrain(webServer.arg("s2h").toInt(), 0, 23);
    if (webServer.hasArg("s2m"))  sched2Min  = (uint8_t)constrain(webServer.arg("s2m").toInt(), 0, 59);
    if (webServer.hasArg("sdur")) schedDurS  = (uint16_t)constrain(webServer.arg("sdur").toInt(), 3, 120);
    if (webServer.hasArg("ssoil")) schedSoilMax = (uint8_t)constrain(webServer.arg("ssoil").toInt(), 10, 100);
    lastSchedKey1 = -1;
    lastSchedKey2 = -1;
    saveSettings();
    if (webServer.hasArg("test") && webServer.arg("test") == "1") {
      startWebWatering(true);
    }
    webServer.send(200, "application/json", buildTelemetryJson());
  });

  webServer.on("/api/config", HTTP_POST, []() {
    if (webServer.hasArg("ssid")) wifiSsid = webServer.arg("ssid");
    if (webServer.hasArg("pass") && webServer.arg("pass").length() > 0) wifiPass = webServer.arg("pass");
    if (webServer.hasArg("staticip")) { staticIpStr = webServer.arg("staticip"); staticIpStr.trim(); }
    if (webServer.hasArg("gwip") && webServer.arg("gwip").length() > 0) { gatewayIpStr = webServer.arg("gwip"); gatewayIpStr.trim(); }
    if (webServer.hasArg("subnet") && webServer.arg("subnet").length() > 0) { subnetMaskStr = webServer.arg("subnet"); subnetMaskStr.trim(); }
    if (webServer.hasArg("mdnshost") && webServer.arg("mdnshost").length() > 0) {
      mdnsHost = webServer.arg("mdnshost");
      mdnsHost.trim();
      mdnsHost.replace(".local", "");
    }
    if (webServer.hasArg("plcip") && webServer.arg("plcip").length() > 0) plcIp = webServer.arg("plcip");
    if (webServer.hasArg("plcport")) plcPort = (uint16_t)constrain(webServer.arg("plcport").toInt(), 1, 65535);
    if (webServer.hasArg("plcauto")) plcAutoIp = (webServer.arg("plcauto") == "1");
    if (webServer.hasArg("mqtthost")) mqttHost = webServer.arg("mqtthost");
    if (webServer.hasArg("mqtttop") && webServer.arg("mqtttop").length() > 0) mqttTopic = webServer.arg("mqtttop");
    if (webServer.hasArg("tgtok") && webServer.arg("tgtok").length() > 0) tgToken = webServer.arg("tgtok");
    if (webServer.hasArg("tgchat")) tgChatId = webServer.arg("tgchat");
    saveSettings();
    if (plcClient.connected()) plcClient.stop();
    if (mqttClient.connected()) mqttClient.stop();
    plcConnected = false;
    startWifiConnection();
    webServer.send(200, "text/plain", "Da luu cau hinh & dang ket noi lai Wi-Fi/PLC/IoT...");
  });

  webServer.begin();
}

// ==================== SETUP & LOOP ====================
void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0); // Chong reset Brownout khi cap nguon qua cap USB yeu
  delay(250);
  Serial.begin(115200);
  delay(100);

  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(PIN_STATUS_LED, LOW);

  pinMode(PIN_DHT1, INPUT_PULLUP);
  pinMode(PIN_DHT2, INPUT_PULLUP);

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_SOIL_ADC, ADC_11db);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  initBH1750(sensors.bh1750Addr);

  loadSettings();
  startWifiConnection();
  setupWebServer();

  updateAllSensors();
  pushHistorySample();
  Serial.println(F("READY:ESP32_PLC_HOUSE_MODBUS_TCP_V2"));
  printStatus();
}

void loop() {
  readSerialCommands();
  webServer.handleClient();

  unsigned long now = millis();

  if (wifiSsid.length() > 0 && WiFi.status() != WL_CONNECTED && (now - lastWifiTryMs >= WIFI_RETRY_INTERVAL_MS)) {
    lastWifiTryMs = now;
    applyStaticIpConfig();
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  }
  ensureMdnsStarted();

  if (now - lastSensorMs >= SENSOR_INTERVAL_MS) {
    lastSensorMs = now;
    updateAllSensors();
  }

  syncWithPlc();
  processWebSchedule();
  processWebAutoControl();

  if (now - lastHistMs >= HIST_INTERVAL_MS) {
    lastHistMs = now;
    pushHistorySample();
  }

  if (now - lastMqttMs >= MQTT_INTERVAL_MS) {
    lastMqttMs = now;
    publishMqttTelemetry();
  }

  checkAndSendTelegramAlert();

  if (now - lastLogMs >= 5000) {
    lastLogMs = now;
    printStatus();
  }

  digitalWrite(PIN_STATUS_LED, plcConnected ? HIGH : ((now / 500) % 2 == 0));
}
