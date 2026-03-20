# Edge Firmware

## Which file to flash?

| File | Flash to | Description |
|---|---|---|
| `pi_kit_master/Pi_Kit_Master_V2V.cpp` | **Master ESP32** | ⭐ Main firmware — GPS + 4-node IMU + BLE V2V + Cloud upload |
| `pi_kit_master/Pi_Kit_Master_Basic.cpp` | Master ESP32 | Simplified — no V2V, no compass, GPS stub |
| `pi_pod/Pi_Kit_Slave.cpp` | **Slave ESP32 ×3** | Reads IMU, POSTs to master via HTTP |
| `pi_pod/Pi_Pod_Universal_V2V.cpp` | Any ESP32 | Standalone PI Pod with V2V BLE |
| `edge_model/edgemodel_pi_pod_pi_kit.cpp` | Master ESP32 | Run TFLite INT8 model locally on-device |

---

## Required Arduino Libraries

Install via **Tools → Manage Libraries** in Arduino IDE:

| Library | Install Name | Purpose |
|---|---|---|
| TinyGPS++ | `TinyGPS++` | Parse GPS NMEA sentences |
| QMC5883LCompass | `QMC5883LCompass` | Magnetometer heading |
| MPU6050 | `MPU6050` (Electronic Cats) | Accelerometer/Gyroscope |

Built-in (no install needed): `WiFi`, `HTTPClient`, `BLEDevice`, `WebServer`

---

## Configuration Before Flashing

### Master (`Pi_Kit_Master_V2V.cpp`)
```cpp
// Line ~15 — set your network
const char* WIFI_SSID     = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Line ~20 — set your Cloud Run URL
const char* CLOUD_RUN_URL = "https://YOUR-PROJECT.run.app/upload_master";
```

### Slave (`Pi_Kit_Slave.cpp`)
```cpp
// Line ~10 — same WiFi as master
const char* WIFI_SSID     = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Line ~14 — IP shown in master Serial Monitor
String MASTER_IP = "192.168.X.X";

// Line ~17 — change for each slave: 2, 3, or 4
#define NODE_ID 2
```

---

## Flashing Steps (Arduino IDE)

1. Open Arduino IDE → **File → Open** → select `.cpp` file
2. Go to **Tools → Board → ESP32 Dev Module**
3. Set **Upload Speed:** 115200
4. Set **Flash Size:** 4MB
5. Click **Upload** (→ arrow button)
6. Open **Serial Monitor** at **115200 baud** to verify

### Flash Order
```
1. Flash Master first — note IP printed on Serial Monitor
2. Update MASTER_IP in Pi_Kit_Slave.cpp
3. Flash Slave 2 (NODE_ID=2)
4. Flash Slave 3 (NODE_ID=3)
5. Flash Slave 4 (NODE_ID=4)
```

---

## Wiring

### Master ESP32 (node 1 + GPS + compass)
```
MPU6050 VCC  → 3.3V
MPU6050 GND  → GND
MPU6050 SDA  → GPIO 21
MPU6050 SCL  → GPIO 22
MPU6050 AD0  → GND (address 0x68)

GPS VCC      → 3.3V
GPS GND      → GND
GPS TX       → GPIO 16 (RX2)
GPS RX       → GPIO 17 (TX2)

QMC5883L VCC → 3.3V
QMC5883L GND → GND
QMC5883L SDA → GPIO 21
QMC5883L SCL → GPIO 22

Buzzer (+)   → GPIO 26
Buzzer (-)   → GND
```

### Slave ESP32 (nodes 2, 3, 4 — just MPU6050)
```
MPU6050 VCC  → 3.3V
MPU6050 GND  → GND
MPU6050 SDA  → GPIO 21
MPU6050 SCL  → GPIO 22
```

---

## Serial Monitor Output (what you should see)

### Master
```
🚀 PIPOD MASTER v2.0 - Starting...
✓ GPS Serial initialized (RX=16, TX=17)
✓ BLE Scanner initialized
📶 IP: 192.168.1.45
✅ PIPOD MASTER READY
📍 GPS FIX: 25.262915, 82.990311 | Speed: 35.5 km/h | Sats: 6
🧭 Heading: 270.0°
☁️  Uploading to cloud: {"vehicle_id":"CAR01",...}
✓ Cloud upload successful
```

### Slave
```
MPU6050 init OK
Slave WiFi connected, IP: 192.168.1.50
POST to master: http://192.168.1.45:8080/slave
HTTP code: 200
Response: {"status":"ok"}
```
