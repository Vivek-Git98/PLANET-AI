# Contributing to PLANET-AI 🛣️

## Ways to Contribute

- 🐛 **Report bugs** — open a GitHub Issue
- 💡 **Suggest features** — open a GitHub Issue with label `enhancement`
- 🔧 **Fix bugs / add features** — fork → branch → PR
- 📖 **Improve docs** — edit any `.md` file and PR
- 🧪 **Add tests** — cloud function unit tests especially needed

---

## Development Setup

### Cloud Functions (Python)
```bash
pip install functions-framework google-cloud-bigquery google-cloud-aiplatform

# Test ingestion locally
cd cloud/ingestion
functions-framework --target upload_master --debug --port 8080

# Test with curl
curl -X POST http://localhost:8080/upload_master \
  -H "Content-Type: application/json" -d '{"test":1}'
```

### Firmware (Arduino)
- Board: **ESP32 Dev Module**, 240MHz, 4MB Flash
- Monitor baud: **115200**
- PlatformIO or Arduino IDE 2.x both work

---

## PR Guidelines

1. Fork the repo and create a branch: `git checkout -b feature/my-feature`
2. Make changes — keep commits focused and clear
3. Test on real hardware (firmware) or with mock data (cloud functions)
4. Update relevant `README.md` if behavior changes
5. Open Pull Request with clear description

### Commit message format
```
feat: add Kalman filter to heading estimation
fix: handle GPS no-fix gracefully in master firmware
docs: add wiring diagram for slave nodes
refactor: simplify JSON parsing in ingestion function
```

---

## ⚠️ Security Note

Before committing, make sure you have updated default WiFi credentials in firmware:
```cpp
// CHANGE THESE before sharing your firmware!
const char* WIFI_SSID     = "YOUR_NETWORK";
const char* WIFI_PASSWORD = "YOUR_PASSWORD";
```

Also never commit `service_account.json` or any GCP key files — they are in `.gitignore`.

---

## Areas Needing Help

| Area | Skill Needed | Priority |
|---|---|---|
| PI App (iOS/Android) | React Native / Flutter | 🔴 High |
| Unit tests for cloud functions | Python / pytest | 🟡 Medium |
| Road heatmap aggregation | Python / BigQuery SQL | 🟡 Medium |
| Cellular fallback (LTE-M) | Embedded C++ | 🟡 Medium |
| Power optimization | Embedded C++ | 🟢 Low |

Questions? Open a GitHub Discussion or email: nalinisrajput@gmail.com
