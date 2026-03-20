/*****************************************************************
 * PI-POD v5.1
 * GPS + QMC5883L + MPU6050 + BLE V2V + Collision Alerts + Cloud Run
 *****************************************************************/

#include <Arduino.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>
#include <math.h>
#include <Wire.h>
#include <QMC5883LCompass.h>
#include <MPU6050.h>

#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEAdvertising.h>
#include <BLEScan.h>

#include <WiFi.h>
#include <WebServer.h>
#include <WiFiClientSecure.h>

/* ===================== CONFIG ===================== */

// ---- VEHICLE NUMERIC ID (for BLE) + PLATE STRING (for BigQuery) ----
#define VEHICLE_NUM 1                    // 1 on car 1, 2 on car 2, ...
#define VEHICLE_CODE "UP65BQ2235"        // plate string stored in BigQuery

// ---- GPS ----
#define GPS_RX 16
#define GPS_TX 17
#define GPS_BAUD 9600

// ---- BUZZER ----
#define BUZZER_PIN 25
#define BUZZER_CH   0
#define BUZZER_FREQ 2200
#define BUZZER_RES  8

// ---- BLE ----
#define COMPANY_ID 0x02E5
#define ADV_INTERVAL_MS 200
#define SCAN_INTERVAL_MS 1000

// ---- COLLISION THRESHOLDS ----
#define TIME_HORIZON_S 4.0f
#define DCPA_THRESH_M  6.0f
#define MIN_SPEED_KMPH 3.0f
#define MIN_RELSPD_MS  1.0f
#define CRITICAL_DIST_M 2.0f    // 2 m

// ---- I2C PINS ----
#define I2C_SDA 21
#define I2C_SCL 22

// ---- WIFI ----
const char* ssid     = "OnePlus";
const char* password = "77777770";

// Cloud Run
const char* CF_HOST = "upload-425480567968.europe-west1.run.app";
const int   CF_PORT = 443;
#define UPLOAD_PERIOD_MS 5000

// Vibration window
#define VIB_WIN_MS 200

/* ===================== STRUCTS ===================== */

struct GPSFix {
  double lat, lon;
  float spd;       // km/h
  int sats;
  bool valid;
  uint32_t timestamp; // ms
};

struct Neighbor {
  bool valid;
  uint8_t id;
  double lat, lon;
  float spd, hdg;       // km/h, degrees
  int rssi;
  uint32_t lastSeen;

  char plate[12];       // null terminated
  float distMeters;     // haversine distance
  float bearingDeg;     // bearing from me to neighbor (0..360)
  float relAngleDeg;    // neighbor bearing - my heading  (-180..+180)
};

/* ===================== GLOBALS ===================== */

TinyGPSPlus gps;
HardwareSerial gpsSerial(1);
QMC5883LCompass compass;
MPU6050 imu;

GPSFix cur{0,0,0,0,false,0};
GPSFix prev{0,0,0,0,false,0};
float headingDeg    = NAN;   // GPS derived A->B heading
float magHeadingDeg = NAN;   // Magnetometer heading

Neighbor neighbors[16];

BLEAdvertising* adv;
BLEScan* scanner;

WebServer server(80);

bool  collisionAlert       = false;
float collisionDCPA        = 0.0f;
float collisionTTC         = 0.0f;
uint8_t collisionVehicleID = 0;

bool  criticalAlert        = false;
float minDistance          = 9999.0f;

bool v1v2Announced = false;

// BLE debug counters
uint32_t advCount = 0, rxCount = 0;

// WiFi / Cloud Run
uint32_t lastUploadMs = 0;

// Vibration window
float vibSumSq=0, vibSum=0, vibPeak=0, vibPrev=0;
uint16_t vibCnt=0, vibZC=0;
uint32_t vibStart=0;

// Hazard summary
uint8_t lastHazardClass = 0;
float lastRmsZ = 0.0f, lastPeakZ = 0.0f, lastVarZ = 0.0f;
int   lastZeroCross = 0;

/* ===================== UTIL ===================== */

String getMyPlate() {
  // purely cosmetic, you can map VEHICLE_NUM to a human-readable plate
  if (VEHICLE_NUM == 1) return "UP65 AL 2235";
  if (VEHICLE_NUM == 2) return "UP65 DX 6696";
  return VEHICLE_CODE;
}

const char* hazardToString(uint8_t cls){
  switch(cls){
    case 1: return "ROUGH";
    case 2: return "SPEED_BREAKER";
    case 3: return "POTHOLE";
    case 4: return "SEVERE";
    default: return "NORMAL";
  }
}

/* ===================== HAVERSINE ===================== */

float haversineDistance(double lat1, double lon1, double lat2, double lon2) {
  const float R = 6371000.0f;
  float dLat = (lat2 - lat1) * (float)M_PI / 180.0f;
  float dLon = (lon2 - lon1) * (float)M_PI / 180.0f;

  float a = sinf(dLat/2.0f) * sinf(dLat/2.0f) +
            cosf(lat1 * (float)M_PI / 180.0f) *
            cosf(lat2 * (float)M_PI / 180.0f) *
            sinf(dLon/2.0f) * sinf(dLon/2.0f);

  float c = 2.0f * atanf(sqrtf(a) / sqrtf(1.0f - a));
  return R * c;
}

/* ===================== MATH ===================== */

double deg2rad(double d) { return d * M_PI / 180.0; }

void velocityEN(float spdKmph, float hdgDeg, float& vE, float& vN) {
  float v = spdKmph / 3.6f;
  float h = (float)deg2rad(hdgDeg);
  vN = v * cosf(h);
  vE = v * sinf(h);
}

void deltaEN(double lat0, double lon0, double lat1, double lon1, float& dE, float& dN) {
  double R = 6371000.0;
  dN = (float)(R * deg2rad(lat1 - lat0));
  dE = (float)(R * cos(deg2rad(lat0)) * deg2rad(lon1 - lon0));
}

float headingDiff(float a, float b) {
  if (isnan(a) || isnan(b)) return NAN;
  float d = fmodf(b - a + 540.0f, 360.0f) - 180.0f;
  return fabsf(d);
}

/* ===================== SENSORS ===================== */

void magnetometer_init() {
  Serial.println("🧲 Initializing QMC5883L...");
  Wire.begin(I2C_SDA, I2C_SCL);
  compass.init();
  Serial.println("✅ QMC5883L initialized");
}

void magnetometer_read() {
  compass.read();
  magHeadingDeg = (float)compass.getAzimuth();
}

void imu_init(){
  imu.initialize();
  if (!imu.testConnection()) Serial.println("⚠️ MPU6050 connection failed!");
  else Serial.println("✅ MPU6050 connected");
}

/* ===================== HEADING FROM GPS ===================== */

void updateHeadingFromGPS() {
  if (!prev.valid || !cur.valid) return;
  if (cur.spd < MIN_SPEED_KMPH)  return;

  uint32_t dt = cur.timestamp - prev.timestamp;
  if (dt < 200) return;

  double dLat = cur.lat - prev.lat;
  double dLon = cur.lon - prev.lon;

  double lat1 = prev.lat * M_PI / 180.0;
  double lat2 = cur.lat  * M_PI / 180.0;
  double dLonRad = dLon  * M_PI / 180.0;

  double y = sin(dLonRad) * cos(lat2);
  double x = cos(lat1) * sin(lat2) -
             sin(lat1) * cos(lat2) * cos(dLonRad);

  double brg = atan2(y, x) * 180.0 / M_PI;
  if (brg < 0) brg += 360.0;
  headingDeg = (float)brg;
}

/* ===================== BUZZER ===================== */

void buzzerInit() {
  ledcSetup(BUZZER_CH, BUZZER_FREQ, BUZZER_RES);
  ledcAttachPin(BUZZER_PIN, BUZZER_CH);
}

void buzzerPattern(bool collision, bool critical) {
  if (critical) {
    ledcWrite(BUZZER_CH, 200);
    delay(80);
    ledcWrite(BUZZER_CH, 0);
    delay(40);
  } else if (collision) {
    ledcWrite(BUZZER_CH, 200);
    delay(200);
    ledcWrite(BUZZER_CH, 0);
    delay(200);
  } else {
    ledcWrite(BUZZER_CH, 0);
  }
}

/* ===================== GPS UPDATE ===================== */

void gpsUpdate() {
  while (gpsSerial.available()) {
    if (gps.encode(gpsSerial.read()) && gps.location.isValid()) {
      prev = cur;
      cur.lat  = gps.location.lat();
      cur.lon  = gps.location.lng();
      cur.spd  = gps.speed.kmph();
      cur.sats = gps.satellites.value();
      cur.valid = true;
      cur.timestamp = millis();
      updateHeadingFromGPS();
    }
  }
}

/* ===================== BLE ADVERTISING ===================== */

void advertiseSelf() {
  float hdgToSend = !isnan(headingDeg) ? headingDeg : magHeadingDeg;
  if (!cur.valid || cur.sats < 4 || isnan(hdgToSend)) return;

  uint8_t core[15] = {0xA1, VEHICLE_NUM};
  int32_t lat = (int32_t)(cur.lat * 1e7);
  int32_t lon = (int32_t)(cur.lon * 1e7);
  uint16_t spd = (uint16_t)(cur.spd * 27.78f);
  uint16_t hdg = (uint16_t)(hdgToSend * 100.0f);

  memcpy(core + 2,  &lat, 4);
  memcpy(core + 6,  &lon, 4);
  memcpy(core + 10, &spd, 2);
  memcpy(core + 12, &hdg, 2);
  core[14] = (uint8_t)cur.sats;

  String plate = getMyPlate();
  plate.replace(" ", "");
  if (plate.length() > 10) plate = plate.substring(0, 10);

  std::string m;
  m.push_back(COMPANY_ID & 0xFF);
  m.push_back((COMPANY_ID >> 8) & 0xFF);
  m.append((char*)core, 15);
  for (int i = 0; i < plate.length(); i++) m.push_back((char)plate[i]);

  BLEAdvertisementData d;
  d.setManufacturerData(m);
  d.setFlags(0x06);
  adv->setAdvertisementData(d);
  adv->start();

  advCount++;
}

/* ===================== COLLISION PREDICTION ===================== */

bool checkCollisionWithNeighbor(const Neighbor& n,
                                float& outTTC,
                                float& outDCPA) {
  if (!cur.valid || !n.valid)     return false;
  if (isnan(headingDeg) || isnan(n.hdg)) return false;

  float rE, rN;
  deltaEN(cur.lat, cur.lon, n.lat, n.lon, rE, rN);

  float vEs, vNs, vEo, vNo;
  velocityEN(cur.spd, headingDeg, vEs, vNs);
  velocityEN(n.spd,  n.hdg,       vEo, vNo);

  float vE = vEo - vEs;
  float vN = vNo - vNs;
  float v2 = vE * vE + vN * vN;
  if (v2 < MIN_RELSPD_MS * MIN_RELSPD_MS) return false;

  float t = -(rE * vE + rN * vN) / v2;
  if (t < 0.0f || t > TIME_HORIZON_S) return false;

  float cE = rE + vE * t;
  float cN = rN + vN * t;
  float d  = sqrtf(cE * cE + cN * cN);

  outTTC  = t;
  outDCPA = d;
  return d < DCPA_THRESH_M;
}

/* ===================== BLE SCAN CALLBACK ===================== */

class RXCB : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) override {
    rxCount++;
    if (!dev.haveManufacturerData()) return;
    std::string m = dev.getManufacturerData();
    if (m.size() < 17) return;
    if ((uint8_t)m[2] != 0xA1) return;

    uint8_t id = (uint8_t)m[3];
    if (id == VEHICLE_NUM) return;

    Neighbor& n = neighbors[id % 16];
    n.valid    = true;
    n.id       = id;
    n.lastSeen = millis();
    n.rssi     = dev.getRSSI();

    int32_t la, lo;
    uint16_t sp, hd;
    memcpy(&la, &m[4],  4);
    memcpy(&lo, &m[8],  4);
    memcpy(&sp, &m[12], 2);
    memcpy(&hd, &m[14], 2);

    n.lat = (double)la / 1e7;
    n.lon = (double)lo / 1e7;
    n.spd = (float)sp * 0.036f;
    n.hdg = (float)hd / 100.0f;

    int plateStart = 2 + 15;
    int plateLen   = (int)m.size() - plateStart;
    if (plateLen > 10) plateLen = 10;
    for (int i = 0; i < plateLen; i++) n.plate[i] = m[plateStart + i];
    n.plate[plateLen] = '\0';
    if (plateLen == 0) strcpy(n.plate, "UNKNOWN");

    if (cur.valid) {
      n.distMeters = haversineDistance(cur.lat, cur.lon, n.lat, n.lon);

      double dLat = (n.lat - cur.lat) * M_PI / 180.0;
      double dLon = (n.lon - cur.lon) * M_PI / 180.0;
      double lat1 = cur.lat * M_PI / 180.0;
      double lat2 = n.lat  * M_PI / 180.0;

      double y = sin(dLon) * cos(lat2);
      double x = cos(lat1) * sin(lat2) -
                 sin(lat1) * cos(lat2) * cos(dLon);
      double brg = atan2(y, x) * 180.0 / M_PI;
      if (brg < 0) brg += 360.0;
      n.bearingDeg = (float)brg;

      if (!isnan(headingDeg)) {
        float rel = n.bearingDeg - headingDeg;
        while (rel > 180.0f)  rel -= 360.0f;
        while (rel < -180.0f) rel += 360.0f;
        n.relAngleDeg = rel;
      } else {
        n.relAngleDeg = NAN;
      }
    }
  }
};

/* ===================== HTTP /api/data ===================== */

void handleAPI() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");

  minDistance   = 9999.0f;
  criticalAlert = false;

  for (auto &n : neighbors) {
    if (!n.valid) continue;
    float d = haversineDistance(cur.lat, cur.lon, n.lat, n.lon);
    n.distMeters = d;
    if (d < minDistance) minDistance = d;
    if (d < CRITICAL_DIST_M) criticalAlert = true;
  }

  String json = "{";
  json += "\"id\":" + String(VEHICLE_NUM);
  json += ",\"lat\":" + String(cur.lat, 7);
  json += ",\"lon\":" + String(cur.lon, 7);
  json += ",\"spd\":" + String(cur.spd, 2);
  json += ",\"hdg\":" + String(isnan(headingDeg) ? magHeadingDeg : headingDeg, 2);
  json += ",\"sats\":" + String(cur.sats);
  json += ",\"alert\":" + String(collisionAlert ? 1 : 0);
  json += ",\"alert_id\":" + String((int)collisionVehicleID);
  json += ",\"alert_dcpa\":" + String(collisionDCPA, 2);
  json += ",\"alert_ttc\":" + String(collisionTTC, 2);
  json += ",\"min_dist\":" + String(minDistance, 2);
  json += ",\"critical\":" + String(criticalAlert ? 1 : 0);

  json += ",\"neighbors\":[";
  bool first = true;
  for (auto &n : neighbors) {
    if (!n.valid) continue;
    if (!first) json += ",";
    first = false;
    json += "{";
    json += "\"id\":"   + String(n.id);
    json += ",\"lat\":" + String(n.lat, 7);
    json += ",\"lon\":" + String(n.lon, 7);
    json += ",\"spd\":" + String(n.spd, 2);
    json += ",\"hdg\":" + String(n.hdg, 1);
    json += ",\"dist\":" + String(n.distMeters, 2);
    json += "}";
  }
  json += "]}";

  server.send(200, "application/json", json);
}

void handleOptions() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  server.send(200);
}

/* ===================== WIFI + CLOUD RUN ===================== */

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.printf("📶 Connecting to WiFi: %s\n", ssid);
  WiFi.begin(ssid, password);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("✅ WiFi Connected");
    Serial.print("🌐 IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("❌ WiFi connection failed");
  }
}

void sendToCloud() {
  uint32_t now = millis();
  if (now - lastUploadMs < UPLOAD_PERIOD_MS) return;
  lastUploadMs = now;

  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
    if (WiFi.status() != WL_CONNECTED) return;
  }
  if (!cur.valid) return;

  float heading_use = !isnan(headingDeg) ? headingDeg :
                      (!isnan(magHeadingDeg) ? magHeadingDeg : 0.0f);

  String body = "{";
  body += "\"vehicle_id\":\""; body += VEHICLE_CODE; body += "\",";
  body += "\"lat\":" + String(cur.lat, 7) + ",";
  body += "\"lon\":" + String(cur.lon, 7) + ",";
  body += "\"speed_kmph\":" + String(cur.spd, 2) + ",";
  body += "\"heading_deg\":" + String(heading_use, 2) + ",";
  body += "\"sats\":" + String(cur.sats) + ",";
  body += "\"collision_alert\":" + String(collisionAlert ? 1 : 0) + ",";
  body += "\"critical_alert\":" + String(criticalAlert ? 1 : 0) + ",";
  body += "\"min_dist_m\":" + String(minDistance, 2) + ",";
  body += "\"hazard_class\":\""; body += hazardToString(lastHazardClass); body += "\",";
  body += "\"rms_z\":" + String(lastRmsZ, 3) + ",";
  body += "\"peak_z\":" + String(lastPeakZ, 3) + ",";
  body += "\"var_z\":" + String(lastVarZ, 3) + ",";
  body += "\"zero_crossings\":" + String(lastZeroCross);
  body += "}";

  WiFiClientSecure client;
  client.setInsecure();

  if (!client.connect(CF_HOST, CF_PORT)) return;

  client.println("POST / HTTP/1.1");
  client.print("Host: "); client.println(CF_HOST);
  client.println("Content-Type: application/json");
  client.print("Content-Length: "); client.println(body.length());
  client.println("Connection: close");
  client.println();
  client.print(body);

  client.readStringUntil('\n');
  while (client.connected()) while (client.available()) client.read();
  client.stop();
}

/* ===================== SETUP ===================== */

void setup() {
  Serial.begin(115200);
  delay(800);

  Wire.begin(I2C_SDA, I2C_SCL);
  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX, GPS_TX);
  buzzerInit();
  magnetometer_init();
  imu_init();

  char deviceName[32];
  snprintf(deviceName, sizeof(deviceName), "PI_POD_%d", VEHICLE_NUM);
  BLEDevice::init(std::string(deviceName));
  adv     = BLEDevice::getAdvertising();
  scanner = BLEDevice::getScan();
  scanner->setAdvertisedDeviceCallbacks(new RXCB(), true);
  scanner->setActiveScan(true);

  connectWiFi();

  server.on("/api/data", HTTP_GET,      handleAPI);
  server.on("/api/data", HTTP_OPTIONS,  handleOptions);
  server.begin();

  vibStart = millis();
}

/* ===================== LOOP ===================== */

void loop() {
  server.handleClient();
  gpsUpdate();
  magnetometer_read();

  // Vibration
  int16_t ax,ay,az;
  imu.getAcceleration(&ax,&ay,&az);
  float azg = az / 16384.0f - 1.0f;
  vibSumSq += azg * azg;
  vibSum   += azg;
  vibPeak   = max(vibPeak, fabs(azg));
  if ((azg > 0 && vibPrev < 0) || (azg < 0 && vibPrev > 0)) vibZC++;
  vibPrev = azg;
  vibCnt++;

  if (millis() - vibStart > VIB_WIN_MS && vibCnt > 5 && cur.valid) {
    float mean = vibSum / vibCnt;
    float rms  = sqrt(vibSumSq / vibCnt);
    float var  = (vibSumSq / vibCnt) - (mean * mean);
    uint8_t cls = 0;
    if(vibPeak>1.5f&&rms>0.6f) cls=4;
    else if(vibPeak>1.0f&&var>0.3f) cls=3;
    else if(vibPeak>0.9f&&var<0.25f) cls=2;
    else if(rms>0.35f||vibZC>25) cls=1;

    lastHazardClass = cls;
    lastRmsZ        = rms;
    lastPeakZ       = vibPeak;
    lastVarZ        = var;
    lastZeroCross   = vibZC;

    vibSumSq = vibSum = vibPeak = 0;
    vibCnt = vibZC = 0;
    vibPrev = 0;
    vibStart = millis();
  }

  static uint32_t tAdv   = 0;
  static uint32_t tScan  = 0;
  static uint32_t tChk   = 0;

  if (millis() - tAdv > ADV_INTERVAL_MS) {
    tAdv = millis();
    advertiseSelf();
  }

  if (millis() - tScan > SCAN_INTERVAL_MS) {
    tScan = millis();
    scanner->start(1, false);
  }

  if (millis() - tChk > 500) {
    tChk = millis();
    collisionAlert = false;
    criticalAlert  = false;
    minDistance    = 9999.0f;

    for (auto &n : neighbors) {
      if (!n.valid) continue;
      if (millis() - n.lastSeen > 5000) { n.valid=false; continue; }

      float dNow = haversineDistance(cur.lat, cur.lon, n.lat, n.lon);
      n.distMeters = dNow;
      if (dNow < minDistance) minDistance = dNow;
      if (dNow < CRITICAL_DIST_M) criticalAlert = true;

      float t, d;
      if (checkCollisionWithNeighbor(n, t, d)) {
        collisionAlert      = true;
        collisionDCPA       = d;
        collisionTTC        = t;
        collisionVehicleID  = n.id;
        break;
      }
    }
    if (criticalAlert || collisionAlert) buzzerPattern(collisionAlert, criticalAlert);
    else ledcWrite(BUZZER_CH, 0);
  }

  sendToCloud();
  delay(10);
}