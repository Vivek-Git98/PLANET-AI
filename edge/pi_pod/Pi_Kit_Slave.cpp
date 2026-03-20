#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include "MPU6050.h"

const char* WIFI_SSID     = "OnePlus";
const char* WIFI_PASSWORD = "77777770";

// REPLACE with IP shown on master Serial Monitor
String MASTER_IP = "10.121.142.38";  // example
const int MASTER_PORT = 8080;

#define NODE_ID 2    // set to 2, 3, or 4 for each slave

MPU6050 mpu;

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

void wifi_connect() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Slave WiFi connecting");
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
  }
  Serial.print("\nSlave WiFi connected, IP: ");
  Serial.println(WiFi.localIP());
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Wire.begin();
  if (!imu_init()) {
    Serial.println("MPU6050 init FAILED");
  } else {
    Serial.println("MPU6050 init OK");
  }

  wifi_connect();
  Serial.println("Slave ready, sending REAL IMU to master HTTP server...");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    wifi_connect();
  }

  float ax, ay, az, g;
  imu_read(ax, ay, az, g);

  String url = "http://" + MASTER_IP + ":" + String(MASTER_PORT) + "/slave";
  String json = "{";
  json += "\"node_id\":" + String(NODE_ID) + ",";
  json += "\"ax_g\":" + String(ax, 3) + ",";
  json += "\"ay_g\":" + String(ay, 3) + ",";
  json += "\"az_g\":" + String(az, 3) + ",";
  json += "\"g_total\":" + String(g, 3);
  json += "}";

  Serial.println("POST to master: " + url);
  Serial.println(json);

  HTTPClient http;
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST((uint8_t*)json.c_str(), json.length());

  Serial.print("HTTP code: ");
  Serial.println(code);
  if (code > 0) {
    String payload = http.getString();
    Serial.println("Response: " + payload);
  }
  http.end();

  delay(500);
}