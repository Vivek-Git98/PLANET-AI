# Cloud Functions

## Structure

```
cloud/
├── ingestion/
│   ├── main.py           ← BigQuery ingestion endpoint
│   └── requirements.txt
└── inference/
    ├── main.py           ← Vertex AI inference pipeline
    └── requirements.txt
```

---

## ingestion/main.py

**Function:** `upload_master`
**Trigger:** HTTP POST from ESP32 master
**Action:** Validates 21-field JSON → inserts into BigQuery `v2v_events_v2`

### Deploy
```bash
cd cloud/ingestion
gcloud run deploy planet-ai-ingestion \
  --source . \
  --region us-central1 \
  --allow-unauthenticated \
  --memory 256Mi \
  --timeout 30
```

### Test
```bash
# Liveness check
curl -X POST "YOUR_URL/upload_master" \
  -H "Content-Type: application/json" \
  -d '{"test": 1}'
# → {"status":"alive"}

# Real data test
curl -X POST "YOUR_URL/upload_master" \
  -H "Content-Type: application/json" \
  -d '{
    "vehicle_id":"CAR01",
    "node1_lat":25.262915,"node1_lon":82.990311,
    "node1_altitude":150.0,"node1_speed":35.5,
    "node1_ax_g":0.12,"node1_ay_g":0.08,"node1_az_g":0.95,"node1_g_total":0.97,
    "node2_ax_g":0.15,"node2_ay_g":0.10,"node2_az_g":0.92,"node2_g_total":0.96,
    "node3_ax_g":0.11,"node3_ay_g":0.09,"node3_az_g":0.94,"node3_g_total":0.95,
    "node4_ax_g":0.13,"node4_ay_g":0.07,"node4_az_g":0.91,"node4_g_total":0.92
  }'
# → {"status":"ok","timestamp":"2025-12-19T03:47:00.123456Z"}
```

---

## inference/main.py

**Function:** `classifier`
**Trigger:** Cloud Scheduler (every 5 seconds)
**Action:** Queries latest BigQuery row → builds 16-field vector → Vertex AI CNN → writes `hazard_events`

### Before deploying — update these lines in `main.py`:
```python
PROJECT_ID  = "YOUR-PROJECT-ID"       # line 13
REGION      = "us-central1"           # line 14
ENDPOINT_ID = "YOUR-ENDPOINT-ID"      # line 15 — from Vertex AI console
```

### Deploy
```bash
cd cloud/inference
gcloud run deploy planet-ai-inference \
  --source . \
  --region us-central1 \
  --memory 512Mi \
  --timeout 60 \
  --no-allow-unauthenticated
```

### Set up Cloud Scheduler (triggers every minute, runs inference pipeline)
```bash
gcloud scheduler jobs create http planet-ai-classifier \
  --schedule="* * * * *" \
  --uri="https://YOUR-INFERENCE-URL/classifier" \
  --message-body="{}" \
  --location=us-central1 \
  --oidc-service-account-email=SERVICE_ACCOUNT@PROJECT.iam.gserviceaccount.com
```

---

## Hazard Classes Output

| Class | Trigger Condition | Typical Confidence |
|---|---|---|
| `pothole` | g_total > 1.5g, short duration | 0.85–0.97 |
| `speed_breaker` | Periodic G oscillation 1–2s | 0.80–0.95 |
| `rough_road` | Sustained 0.3–0.8g vibration | 0.75–0.90 |
| `normal` | Baseline G ≈ 0.95–1.0g | 0.90–0.99 |

**Fallback:** If Vertex AI is unavailable → `hazard="normal"`, `confidence=0.01`. Never returns `"unknown"` or `0.0`.
