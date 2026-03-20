#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include "MPU6050.h"
#include <HTTPClient.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>

#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <QMC5883LCompass.h>
#include <math.h>

/* ===================== CONFIG ===================== */

const char* WIFI_SSID     = "OnePlus";
const char* WIFI_PASSWORD = "77777770";
const int   HTTP_PORT     = 8080;

// Cloud Run
const char* CLOUD_RUN_URL = "https://upload-425480567968.europe-west1.run.app/";

// ---- VEHICLE ----
#define VEHICLE_ID 1

// ---- SPEAKER ----
#define SPEAKER_PIN 26
#define SPEAKER_CH  1
#define SPEAKER_FREQ 2200
#define SPEAKER_RES  8

// ---- BLE ----
#define NEAR_DIST_M      5.0
#define HEADON_MIN_DEG 150.0
#define BLE_SCAN_PERIOD_MS 1500

/* ===================== GPS CONFIG ===================== */
TinyGPSPlus gps;
HardwareSerial gpsSerial(2);  // RX=GPIO16, TX=GPIO17

/* ===================== GLOBALS ===================== */

// IMU
MPU6050 mpu;

// Compass
QMC5883LCompass compass;
float myHeadingDeg = NAN;

// BLE
BLEScan* bleScan;
bool nearCollision = false;

// HTTP server
WebServer server(HTTP_PORT);

// Timing
unsigned long lastSend = 0;
unsigned long lastBleScan = 0;

/* ===================== REAL GPS DATA ===================== */
bool gps_has_fix = false;
double gps_lat = 0, gps_lon = 0, gps_alt = 0, gps_speed = 0, gps_heading = 0;
uint32_t gps_satellites = 0;

/* ===================== SLAVE DATA ===================== */
struct NodeData {
  float ax_g = 0, ay_g = 0, az_g = 0, g_total = 0;
};

NodeData node2, node3, node4;

/* ===================== SPEAKER ===================== */

void speakerInit() {
  ledcSetup(SPEAKER_CH, SPEAKER_FREQ, SPEAKER_RES);
  ledcAttachPin(SPEAKER_PIN, SPEAKER_CH);
}

void speakerAlert() {
  for (int i = 0; i < 2; i++) {
    ledcWrite(SPEAKER_CH, 200);
    delay(180);
    ledcWrite(SPEAKER_CH, 0);
    delay(80);
  }
}

/* ===================== IMU ===================== */

bool imu_init() {
  Wire.begin();
  mpu.initialize();
  return mpu.testConnection();
}

void imu_read(float &ax_g, float &ay_g, float &az_g, float &g_total) {
  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  ax_g = ax / 16384.0f;
  ay_g = ay / 16384.0f;
  az_g = az / 16384.0f;
  g_total = sqrtf(ax_g * ax_g + ay_g * ay_g + az_g * az_g);
}

/* ===================== REAL GPS UPDATE ===================== */

void gps_update() {
  // Read GPS data from serial
  while (gpsSerial.available() > 0) {
    if (gps.encode(gpsSerial.read())) {
      if (gps.location.isUpdated()) {
        gps_has_fix = gps.location.isValid();
        gps_lat = gps.location.lat();
        gps_lon = gps.location.lng();
        gps_alt = gps.altitude.meters();
        gps_speed = gps.speed.kmph();
        gps_heading = gps.course.deg();
        gps_satellites = gps.satellites.value();
        
        Serial.print("📍 GPS FIX: ");
        Serial.print(gps_lat, 6);
        Serial.print(", ");
        Serial.print(gps_lon, 6);
        Serial.print(" | Speed: ");
        Serial.print(gps_speed, 1);
        Serial.print(" km/h | Sats: ");
        Serial.println(gps_satellites);
      }
    }
  }
}

/* ===================== HTTP HANDLERS ===================== */

void handleRoot() {
  server.send(200, "text/plain", "PIPOD Master HTTP OK - GPS Active");
}

void handleSlavePost() {
  String body = server.arg("plain");
  int node_id = body.substring(body.indexOf("\"node_id\":") + 10).toInt();

  float ax = body.substring(body.indexOf("\"ax_g\":") + 7).toFloat();
  float ay = body.substring(body.indexOf("\"ay_g\":") + 7).toFloat();
  float az = body.substring(body.indexOf("\"az_g\":") + 7).toFloat();
  float g  = body.substring(body.indexOf("\"g_total\":") + 11).toFloat();

  if (node_id == 2) node2 = {ax, ay, az, g};
  if (node_id == 3) node3 = {ax, ay, az, g};
  if (node_id == 4) node4 = {ax, ay, az, g};

  server.send(200, "application/json", "{\"status\":\"ok\"}");
}

/* ===================== WIFI ===================== */

void wifi_connect() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("🔗 Connecting WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("📶 IP: ");
  Serial.println(WiFi.localIP());
}

/* ===================== COMPASS ===================== */

void updateHeading() {
  compass.read();
  myHeadingDeg = compass.getAzimuth();
  if (!isnan(myHeadingDeg)) {
    Serial.print("🧭 Heading: ");
    Serial.print(myHeadingDeg, 1);
    Serial.println("°");
  }
}

/* ===================== BLE CALLBACK ===================== */

class V2VCallback : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) override {
    int rssi = dev.getRSSI();
    float dist = pow(10.0, (-59 - rssi) / (10.0 * 2.0));

    if (dist > NEAR_DIST_M) return;

    if (!isnan(myHeadingDeg)) {
      float rel = fabs(180.0 - myHeadingDeg);
      if (rel > HEADON_MIN_DEG) {
        nearCollision = true;
        speakerAlert();
        Serial.println("🚨 HEAD-ON COLLISION ALERT!");
      }
    }
  }
};

/* ===================== BLE INIT ===================== */

void ble_init() {
  BLEDevice::init("PIPOD_MASTER");
  bleScan = BLEDevice::getScan();
  bleScan->setAdvertisedDeviceCallbacks(new V2VCallback());
  bleScan->setActiveScan(true);
  Serial.println("✓ BLE Scanner initialized");
}

/* ===================== CLOUD UPLOAD ===================== */

void sendToCloud() {
  gps_update();  // Update GPS first

  float n1_ax, n1_ay, n1_az, n1_g;
  imu_read(n1_ax, n1_ay, n1_az, n1_g);

  // Create JSON with REAL GPS data
  String json = "{";
  json += "\"vehicle_id\":\"CAR01\",";
  json += "\"lat\":" + String(gps_lat, 6) + ",";
  json += "\"lon\":" + String(gps_lon, 6) + ",";
  json += "\"alt\":" + String(gps_alt, 1) + ",";
  json += "\"speed\":" + String(gps_speed, 1) + ",";
  json += "\"heading\":" + String(myHeadingDeg, 1) + ",";
  json += "\"satellites\":" + String(gps_satellites) + ",";
  json += "\"gps_fix\":" + String(gps_has_fix ? "true" : "false") + ",";
  json += "\"ax_g\":" + String(n1_ax, 2) + ",";
  json += "\"ay_g\":" + String(n1_ay, 2) + ",";
  json += "\"az_g\":" + String(n1_az, 2) + ",";
  json += "\"g_total\":" + String(n1_g, 2);
  json += "}";

  Serial.print("☁️  Uploading to cloud: ");
  Serial.println(json);

  HTTPClient http;
  http.begin(CLOUD_RUN_URL);
  http.addHeader("Content-Type", "application/json");
  int httpCode = http.POST(json);
  
  if (httpCode == 200) {
    Serial.println("✓ Cloud upload successful");
  } else {
    Serial.print("✗ Cloud upload failed: ");
    Serial.println(httpCode);
  }
  http.end();
}

/* ===================== SETUP ===================== */

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n🚀 PIPOD MASTER v2.0 - Starting...");

  // Initialize GPS Serial (GPIO16 RX, GPIO17 TX)
  gpsSerial.begin(9600, SERIAL_8N1, 16, 17);
  Serial.println("✓ GPS Serial initialized (RX=16, TX=17)");

  // Initialize sensors
  imu_init();
  compass.init();
  speakerInit();
  ble_init();
  wifi_connect();

  // HTTP endpoints
  server.on("/", handleRoot);
  server.on("/slave", HTTP_POST, handleSlavePost);
  server.begin(HTTP_PORT);

  Serial.println("\n✅ PIPOD MASTER READY");
  Serial.println("📡 WiFi Server: http://" + WiFi.localIP().toString() + ":" + String(HTTP_PORT));
  Serial.println("📍 GPS Active - Waiting for fix...");
}

/* ===================== LOOP ===================== */

void loop() {
  server.handleClient();
  
  // Update compass every 100ms
  static unsigned long lastCompass = 0;
  if (millis() - lastCompass > 100) {
    updateHeading();
    lastCompass = millis();
  }

  // BLE scan every 1.5s
  if (millis() - lastBleScan > BLE_SCAN_PERIOD_MS) {
    lastBleScan = millis();
    nearCollision = false;
    bleScan->start(1, false);
  }

  // Cloud upload every 5s
  if (millis() - lastSend > 5000) {
    lastSend = millis();
    sendToCloud();
  }

  delay(10);
}
