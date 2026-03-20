import json
import logging
from datetime import datetime, timezone
from google.cloud import bigquery, aiplatform
import math


logging.basicConfig(level=logging.INFO)
bq_client = bigquery.Client()


V2V_TABLE = "planet-ai-480819.planet_ai_data.v2v_events_v2"
HAZARD_TABLE = "planet-ai-480819.planet_ai_data.hazard_events"


PROJECT_ID = "planet-ai-480819"
REGION = "us-central1"
ENDPOINT_ID = "2838811479568809984"  # your endpoint


def classifier(request):
    """
    Cloud Scheduler sends {}.
    This function pulls the latest 4-node IMU row from v2v_events_v2,
    builds a 16-field vector (ax, ay, az, g_total for nodes 1–4),
    sends to Vertex AI, and writes hazard_events.
    """

    logging.info("Classifier (4-node IMU + Vertex AI) triggered.")

    # ---- 1) Get latest v2v_events_v2 row ----
    try:
        query = f"""
        SELECT
          vehicle_id,
          node1_lat, node1_lon,
          node1_ax_g, node1_ay_g, node1_az_g, node1_g_total,
          node2_ax_g, node2_ay_g, node2_az_g, node2_g_total,
          node3_ax_g, node3_ay_g, node3_az_g, node3_g_total,
          node4_ax_g, node4_ay_g, node4_az_g, node4_g_total,
          event_time
        FROM `{V2V_TABLE}`
        WHERE event_time > TIMESTAMP_SUB(CURRENT_TIMESTAMP(), INTERVAL 5 MINUTE)
        ORDER BY event_time DESC
        LIMIT 1
        """
        rows = list(bq_client.query(query).result())
    except Exception as e:
        logging.error(f"BigQuery query error: {e}")
        return ("BigQuery error", 500)

    if not rows:
        logging.warning("No recent v2v_events_v2 rows found.")
        return ("No recent data", 200)

    row = rows[0]

    # ---- 2) Basic metadata ----
    vehicle_id = row.vehicle_id or "UNKNOWN"
    lat = float(row.node1_lat or 0.0)
    lon = float(row.node1_lon or 0.0)

    if lat == 0.0 and lon == 0.0:
        logging.info("Latest row has no GPS, skipping.")
        return ("No GPS, skipping", 200)

    def fv(x):
        return float(x) if x is not None else 0.0

    # Node 1
    n1_ax, n1_ay, n1_az = fv(row.node1_ax_g), fv(row.node1_ay_g), fv(row.node1_az_g)
    n1_g = fv(row.node1_g_total)
    if n1_g == 0.0:
        n1_g = math.sqrt(n1_ax**2 + n1_ay**2 + n1_az**2)

    # Node 2
    n2_ax, n2_ay, n2_az = fv(row.node2_ax_g), fv(row.node2_ay_g), fv(row.node2_az_g)
    n2_g = fv(row.node2_g_total)
    if n2_g == 0.0:
        n2_g = math.sqrt(n2_ax**2 + n2_ay**2 + n2_az**2)

    # Node 3
    n3_ax, n3_ay, n3_az = fv(row.node3_ax_g), fv(row.node3_ay_g), fv(row.node3_az_g)
    n3_g = fv(row.node3_g_total)
    if n3_g == 0.0:
        n3_g = math.sqrt(n3_ax**2 + n3_ay**2 + n3_az**2)

    # Node 4
    n4_ax, n4_ay, n4_az = fv(row.node4_ax_g), fv(row.node4_ay_g), fv(row.node4_az_g)
    n4_g = fv(row.node4_g_total)
    if n4_g == 0.0:
        n4_g = math.sqrt(n4_ax**2 + n4_ay**2 + n4_az**2)

    logging.info(
        f"Latest row: vehicle={vehicle_id} lat={lat:.6f} lon={lon:.6f} | "
        f"N1_g={n1_g:.2f}, N2_g={n2_g:.2f}, N3_g={n3_g:.2f}, N4_g={n4_g:.2f}"
    )

    # ---- 3) Build 16-field input vector (4 nodes × ax, ay, az, g_total) ----
    input_features = [
        n1_ax, n1_ay, n1_az, n1_g,   # 0–3
        n2_ax, n2_ay, n2_az, n2_g,   # 4–7
        n3_ax, n3_ay, n3_az, n3_g,   # 8–11
        n4_ax, n4_ay, n4_az, n4_g,   # 12–15
    ]

    logging.info(f"📡 16 IMU fields for Vertex AI: {input_features}")

    # ---- 4) Call Vertex AI Endpoint ----
    try:
        endpoint = aiplatform.Endpoint(
            endpoint_name=f"projects/{PROJECT_ID}/locations/{REGION}/endpoints/{ENDPOINT_ID}"
        )
        prediction = endpoint.predict(instances=[input_features])
        logging.info(f"Vertex AI raw response: {prediction}")
    except Exception as e:
        logging.error(f"Vertex AI error: {e}")
        return ("Vertex AI error", 500)

    # ---- 4b) Parse prediction with safe fallbacks (no unknown / 0.0) ----
    # Default: assume "normal" with minimum confidence
    hazard = "normal"
    confidence = 0.01

    try:
        pred_data = prediction.predictions[0] if prediction.predictions else {}

        classes = pred_data.get("classes") if isinstance(pred_data, dict) else None
        scores = pred_data.get("scores") if isinstance(pred_data, dict) else None

        if classes and scores and len(classes) == len(scores):
            # Pick argmax
            max_idx = max(range(len(scores)), key=lambda i: scores[i])
            hazard = str(classes[max_idx])
            confidence = float(scores[max_idx])

            # Avoid exact 0.0
            if confidence <= 0.0 or math.isnan(confidence):
                confidence = 0.01
    except Exception as e:
        logging.error(f"Prediction parsing error, using fallback normal: {e}")

    logging.info(f"Classified by model: {hazard} ({confidence:.2f})")

    # ---- 5) Write to hazard_events in the same style ----
    hazard_row = {
        "timestamp": datetime.now(timezone.utc).isoformat(),
        "vehicle_id": vehicle_id,
        "lat": lat,
        "lon": lon,
        "hazard": hazard,
        "confidence": confidence,
    }

    try:
        errors = bq_client.insert_rows_json(HAZARD_TABLE, [hazard_row])
        if errors:
            logging.error(f"BigQuery insert error: {errors}")
            return ("Insert error", 500)
        return (f"Saved hazard: {hazard}", 200)
    except Exception as e:
        logging.error(f"Exception inserting hazard: {e}")
        return ("Exception", 500)
