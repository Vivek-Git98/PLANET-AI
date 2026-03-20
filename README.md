# 🛣️ PLANET-AI — Full System Repository

> Predictive Learning and Networked Edge Technologies for AI Mobility  
> **GCP × KFUPM Hackathon — December 2025**

---

## Live Website
🌐 **https://YOUR_USERNAME.github.io/PLANET-AI/**  
*(Goes live 2 minutes after you enable GitHub Pages)*

| Page | URL | Description |
|---|---|---|
| Landing Page | `/` | Project overview, stats, architecture |
| Setup | `/setup.html` | Connect your Cloud Run backend (one-time) |
| V2V Dashboard | `/dashboards/v2v-collision.html` | Real-time collision avoidance map |
| Hazard Map | `/dashboards/hazard-map.html` | Google Maps hazard visualization |

---

## Repository Structure

```
PLANET-AI/
│
├── site/                         ← 🌐 FRONTEND (served by GitHub Pages)
│   ├── index.html                    Landing page
│   ├── setup.html                    One-time Cloud Run URL config
│   ├── .nojekyll                     Bypass Jekyll processing
│   ├── js/
│   │   └── config.js                 Shared config (saves Cloud Run URL)
│   └── dashboards/
│       ├── v2v-collision.html        V2V Leaflet collision dashboard
│       └── hazard-map.html           Google Maps hazard dashboard
│
├── cloud/                        ← ☁️ BACKEND (deployed to GCP Cloud Run)
│   ├── ingestion/
│   │   ├── main.py                   Receives ESP32 telemetry → BigQuery
│   │   └── requirements.txt
│   ├── inference/
│   │   ├── main.py                   Pulls BigQuery → Vertex AI → hazard_events
│   │   └── requirements.txt
│   └── api/                      ← NEW: serves dashboard data
│       ├── main.py                   GET /api/vehicles, /api/hazards, /api/summary
│       └── requirements.txt
│
├── edge/                         ← 🔌 FIRMWARE (flash to ESP32)
│   ├── pi_kit_master/
│   │   ├── Pi_Kit_Master_V2V.cpp     Master + V2V (main firmware)
│   │   └── Pi_Kit_Master_Code.cpp    Basic master (no V2V)
│   ├── pi_pod/
│   │   ├── Pi_Pod_Universal_V2V.cpp  Slave node with BLE
│   │   └── Pi_Kit_Slave.cpp          Basic slave
│   └── edge_model/
│       └── edgemodel_pi_pod_pi_kit.cpp  TFLite INT8 on ESP32
│
├── ml/                           ← 🧠 MACHINE LEARNING
│   ├── training/
│   │   ├── train_pi_kit_model.py     CNN training (cloud model)
│   │   └── train_edge_model.py       MLP training (edge model)
│   └── models/
│       ├── road_event_cnn_int8.tflite
│       ├── road_event_cnn_model.h
│       ├── label_encoder.pkl
│       └── model_metadata.pkl
│
└── docs/
    ├── architecture.md
    ├── deployment.md
    └── api_reference.md
```

---

## 🚀 Full Deployment Guide

### Step 1 — Fork & Clone
```bash
git clone https://github.com/YOUR_USERNAME/PLANET-AI.git
cd PLANET-AI
```

### Step 2 — Deploy all three Cloud Run services
```bash
# 2a. Telemetry ingestion (receives ESP32 data)
cd cloud/ingestion
gcloud run deploy planet-ai-ingestion \
  --source . --region us-central1 --allow-unauthenticated

# 2b. AI inference (BigQuery → Vertex AI → hazard_events)
cd ../inference
gcloud run deploy planet-ai-inference \
  --source . --region us-central1

# 2c. Dashboard API (BigQuery → dashboards)  ← NEW
cd ../api
gcloud run deploy planet-ai-api \
  --source . --region us-central1 --allow-unauthenticated
```

Save the `planet-ai-api` URL — you'll need it in Step 4.

### Step 3 — Enable GitHub Pages
1. Repo → **Settings → Pages**
2. Source: **GitHub Actions**
3. The `deploy.yml` workflow deploys automatically on every push to `main`

### Step 4 — Connect backend to frontend
1. Open your live site: `https://YOUR_USERNAME.github.io/PLANET-AI/`
2. Click **"⚙ Connect Backend"** or go to `/setup.html`
3. Paste your `planet-ai-api` Cloud Run URL
4. Click **Test** — when green, click the dashboard buttons

### Step 5 — Flash ESP32 firmware
See [`edge/README.md`](edge/README.md) for wiring and flashing instructions.  
Update the ingestion URL in the firmware:
```cpp
const char* serverURL = "https://YOUR-planet-ai-ingestion-URL/upload_master";
```

---

## System Flow

```
[ESP32 Vehicle]
    │ POST every 5s (21-field JSON)
    ▼
[Cloud Run: planet-ai-ingestion]
    │ writes
    ▼
[BigQuery: v2v_events_v2]
    │ queried every 5s
    ▼
[Cloud Run: planet-ai-inference]  ←→  [Vertex AI CNN]
    │ writes
    ▼
[BigQuery: hazard_events]
    │ queried by
    ▼
[Cloud Run: planet-ai-api]  ←──────────────────────────────┐
    │ GET /api/vehicles                                      │
    │ GET /api/hazards                                       │
    │ GET /api/summary                                       │
    ▼                                                        │
[GitHub Pages: dashboards]  ──────── fetch every 500ms ────┘
```

---

## Performance (verified)

| Metric | Value |
|---|---|
| Sensor → Dashboard latency | 7–10 seconds |
| Hazard classification accuracy | 92–99% |
| Cloud uptime (72h test) | 99.9% |
| Monthly cost (50 vehicles) | ~$700 |
| Hardware cost per vehicle | ~$60 |

---

## Team
**Nalini Singh Rajput** — Team Lead  
nalinisrajput@gmail.com

© 2025 PLANET-AI · MIT License
