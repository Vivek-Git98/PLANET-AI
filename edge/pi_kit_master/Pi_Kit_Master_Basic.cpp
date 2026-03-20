#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include "MPU6050.h"
#include <HTTPClient.h>

const char* WIFI_SSID     = "OnePlus";
const char* WIFI_PASSWORD = "77777770";
const int   HTTP_PORT     = 8080;

// Your Cloud Run upload URL
const char* CLOUD_RUN_URL = "https://upload-425480567968.europe-west1.run.app/";

// -------- IMU on Master (Node1) --------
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

// -------- GPS stub (replace with real GPS) --------
bool gps_has_fix = false;
double gps_lat = 0.0, gps_lon = 0.0, gps_alt = 0.0, gps_speed = 0.0;

void gps_update() {
  gps_has_fix = true;
  gps_lat = 25.263123;
  gps_lon = 82.990456;
  gps_alt = 150.0;
  gps_speed = 35.0;
}

// -------- Slave data storage --------
struct NodeData {
  float ax_g = 0;
  float ay_g = 0;
  float az_g = 0;
  float g_total = 0;
};

NodeData node2;
NodeData node3;
NodeData node4;

// -------- HTTP server --------
WebServer server(HTTP_PORT);

void handleRoot() {
  server.send(200, "text/plain", "PIPOD Master HTTP OK");
}

void handleSlavePost() {
  if (server.method() != HTTP_POST) {
    server.send(405, "text/plain", "Use POST");
    return;
  }

  String body = server.arg("plain");
  Serial.println("Received from slave: " + body);

  int node_id = 0;
  float ax = 0, ay = 0, az = 0, g = 0;

  // crude parsing
  int idx = body.indexOf("\"node_id\"");
  if (idx >= 0) {
    int colon = body.indexOf(":", idx);
    int comma = body.indexOf(",", colon);
    node_id = body.substring(colon + 1, comma < 0 ? body.length() : comma).toInt();
  }

  idx = body.indexOf("\"ax_g\"");
  if (idx >= 0) {
    int colon = body.indexOf(":", idx);
    int comma = body.indexOf(",", colon);
    ax = body.substring(colon + 1, comma < 0 ? body.length() : comma).toFloat();
  }

  idx = body.indexOf("\"ay_g\"");
  if (idx >= 0) {
    int colon = body.indexOf(":", idx);
    int comma = body.indexOf(",", colon);
    ay = body.substring(colon + 1, comma < 0 ? body.length() : comma).toFloat();
  }

  idx = body.indexOf("\"az_g\"");
  if (idx >= 0) {
    int colon = body.indexOf(":", idx);
    int comma = body.indexOf(",", colon);
    az = body.substring(colon + 1, comma < 0 ? body.length() : comma).toFloat();
  }

  idx = body.indexOf("\"g_total\"");
  if (idx >= 0) {
    int colon = body.indexOf(":", idx);
    int comma = body.indexOf(",", colon);
    g = body.substring(colon + 1, comma < 0 ? body.length() : comma).toFloat();
  }

  Serial.printf("Parsed: node=%d ax=%.3f ay=%.3f az=%.3f g=%.3f\n", node_id, ax, ay, az, g);

  if (node_id == 2) {
    node2.ax_g = ax; node2.ay_g = ay; node2.az_g = az; node2.g_total = g;
  } else if (node_id == 3) {
    node3.ax_g = ax; node3.ay_g = ay; node3.az_g = az; node3.g_total = g;
  } else if (node_id == 4) {
    node4.ax_g = ax; node4.ay_g = ay; node4.az_g = az; node4.g_total = g;
  }

  server.send(200, "application/json", "{\"status\":\"ok\"}");
}

// -------- WiFi and Cloud Run --------
void wifi_connect() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Master WiFi connecting");
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
  }
  Serial.print("\nMaster IP: ");
  Serial.println(WiFi.localIP());
}

void sendToCloud() {
  if (WiFi.status() != WL_CONNECTED) {
    wifi_connect();
  }

  gps_update();

  float n1_ax, n1_ay, n1_az, n1_g;
  imu_read(n1_ax, n1_ay, n1_az, n1_g);

  String json = "{";
  json += "\"vehicle_id\":\"CAR01\",";

  json += "\"node1_ax_g\":"    + String(n1_ax, 3) + ",";
  json += "\"node1_ay_g\":"    + String(n1_ay, 3) + ",";
  json += "\"node1_az_g\":"    + String(n1_az, 3) + ",";
  json += "\"node1_g_total\":" + String(n1_g, 3) + ",";
  json += "\"node1_lat\":"     + String(gps_lat, 6) + ",";
  json += "\"node1_lon\":"     + String(gps_lon, 6) + ",";
  json += "\"node1_altitude\":" + String(gps_alt, 2) + ",";
  json += "\"node1_speed\":"   + String(gps_speed, 2) + ",";

  json += "\"node2_ax_g\":"    + String(node2.ax_g, 3) + ",";
  json += "\"node2_ay_g\":"    + String(node2.ay_g, 3) + ",";
  json += "\"node2_az_g\":"    + String(node2.az_g, 3) + ",";
  json += "\"node2_g_total\":" + String(node2.g_total, 3) + ",";

  json += "\"node3_ax_g\":"    + String(node3.ax_g, 3) + ",";
  json += "\"node3_ay_g\":"    + String(node3.ay_g, 3) + ",";
  json += "\"node3_az_g\":"    + String(node3.az_g, 3) + ",";
  json += "\"node3_g_total\":" + String(node3.g_total, 3) + ",";

  json += "\"node4_ax_g\":"    + String(node4.ax_g, 3) + ",";
  json += "\"node4_ay_g\":"    + String(node4.ay_g, 3) + ",";
  json += "\"node4_az_g\":"    + String(node4.az_g, 3) + ",";
  json += "\"node4_g_total\":" + String(node4.g_total, 3);

  json += "}";

  Serial.println("POST to Cloud Run:");
  Serial.println(json);

  HTTPClient http;
  http.begin(CLOUD_RUN_URL);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST((uint8_t*)json.c_str(), json.length());

  Serial.print("HTTP code: ");
  Serial.println(code);
  if (code > 0) {
    String payload = http.getString();
    Serial.println(payload);
  }
  http.end();
}

unsigned long lastSend = 0;

void setup() {
  Serial.begin(115200);
  Wire.begin();

  if (!imu_init()) {
    Serial.println("Master MPU6050 init failed");
  } else {
    Serial.println("Master MPU6050 OK");
  }

  wifi_connect();

  server.on("/", HTTP_GET, handleRoot);
  server.on("/slave", HTTP_POST, handleSlavePost);
  server.begin(HTTP_PORT);

  Serial.print("Master HTTP server on http://");
  Serial.print(WiFi.localIP());
  Serial.print(":");
  Serial.println(HTTP_PORT);
}

void loop() {
  server.handleClient();

  if (millis() - lastSend > 5000) {
    lastSend = millis();
    sendToCloud();
  }
}