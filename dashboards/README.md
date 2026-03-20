# Dashboards

Two standalone HTML dashboards — **no server required**, open directly in browser.

---

## 1. V2V Collision Dashboard
**File:** `v2v_collision_dashboard.html`
**Map:** Leaflet.js + OpenStreetMap (free, no API key)

### Features
- Live vehicle positions with direction arrows (rotates with heading)
- Real-time distance calculation (Haversine formula, ±1m accuracy)
- Safety zone circle (200m radius)
- Alert panel:
  - 🟢 **SAFE** — distance > 150m
  - 🟡 **WARNING** — 50–150m
  - 🔴 **CRITICAL** — < 50m (panel flashes red)
- Distance history line chart (last 60 readings, Chart.js)
- Hazard markers with popup info
- 500ms polling refresh

### Setup
Edit the file and update the API endpoint:
```javascript
// Find this line near the top of the script
const API_ENDPOINT = "https://YOUR-CLOUD-RUN-URL";
```

---

## 2. Google Maps Hazard Dashboard
**File:** `pi_pod_google_map_dashboard.html`
**Map:** Google Maps API (requires API key)

### Features
- Satellite-view map with hazard markers
- Color-coded by hazard type
- Road quality overlay
- Multi-vehicle tracking panel (lat, lon, speed, satellites, last update)
- Distance line between vehicles

### Setup
Replace the Google Maps API key:
```html
<!-- Find near bottom of file -->
<script src="https://maps.googleapis.com/maps/api/js?key=YOUR_API_KEY&callback=initMap"></script>
```
Get a free API key at: https://console.cloud.google.com/apis/credentials

---

## Running Locally
```bash
# Option 1: Python built-in server (recommended)
cd PLANET-AI
python -m http.server 8080
# Open: http://localhost:8080/dashboards/v2v_collision_dashboard.html

# Option 2: Just double-click the .html file
# (works for V2V dashboard; Google Maps dashboard needs HTTPS for GPS)
```

## Deploy to Cloud Storage (free static hosting)
```bash
gsutil mb gs://planet-ai-dashboard
gsutil cp dashboards/*.html gs://planet-ai-dashboard/
gsutil iam ch allUsers:objectViewer gs://planet-ai-dashboard
gsutil web set -m v2v_collision_dashboard.html gs://planet-ai-dashboard
```
