import json
import logging
from datetime import datetime, timezone
from google.cloud import bigquery

logging.basicConfig(level=logging.INFO)
client = bigquery.Client()
V2V_TABLE = "planet-ai-480819.planet_ai_data.v2v_events_v2"

def upload_master(request):
    """HTTP Cloud Function – master ESP32 sends all 4 nodes (21 fields) in one JSON."""

    if request.method == "OPTIONS":
        headers = {
            "Access-Control-Allow-Origin": "*",
            "Access-Control-Allow-Methods": "POST, OPTIONS",
            "Access-Control-Allow-Headers": "Content-Type",
        }
        return ("", 204, headers)

    headers = {"Content-Type": "application/json",
               "Access-Control-Allow-Origin": "*"}

    try:
        data = request.get_json(silent=True)
    except Exception as e:
        logging.error(f"JSON parse error: {e}")
        return (json.dumps({"error": "Invalid JSON"}), 400, headers)

    if not data:
        return (json.dumps({"error": "No JSON body"}), 400, headers)

    # Simple test hook
    if data.get("test") == 1:
        return (json.dumps({"status": "alive"}), 200, headers)

    vehicle_id = data.get("vehicle_id", "UNKNOWN")

    def f(key, default=0.0):
        val = data.get(key)
        try:
            return float(val) if val is not None else float(default)
        except Exception:
            return float(default)

    event_time = datetime.now(timezone.utc).isoformat()

    row = {
        "event_time": event_time,
        "vehicle_id": str(vehicle_id),

        # Node 1 (master) – must include GPS + speed
        "node1_ax_g":    f("node1_ax_g"),
        "node1_ay_g":    f("node1_ay_g"),
        "node1_az_g":    f("node1_az_g"),
        "node1_g_total": f("node1_g_total"),
        "node1_lat":     f("node1_lat"),
        "node1_lon":     f("node1_lon"),
        "node1_altitude": f("node1_altitude"),
        "node1_speed":   f("node1_speed"),

        # Node 2
        "node2_ax_g":    f("node2_ax_g"),
        "node2_ay_g":    f("node2_ay_g"),
        "node2_az_g":    f("node2_az_g"),
        "node2_g_total": f("node2_g_total"),

        # Node 3
        "node3_ax_g":    f("node3_ax_g"),
        "node3_ay_g":    f("node3_ay_g"),
        "node3_az_g":    f("node3_az_g"),
        "node3_g_total": f("node3_g_total"),

        # Node 4
        "node4_ax_g":    f("node4_ax_g"),
        "node4_ay_g":    f("node4_ay_g"),
        "node4_az_g":    f("node4_az_g"),
        "node4_g_total": f("node4_g_total"),
    }

    logging.info(f"Inserting row for {vehicle_id}: {row}")

    try:
        errors = client.insert_rows_json(V2V_TABLE, [row])
        if errors:
            logging.error(f"BigQuery insert error: {errors}")
            return (json.dumps({"status": "error", "details": str(errors)}),
                    500, headers)

        return (json.dumps({"status": "ok", "timestamp": event_time}),
                200, headers)

    except Exception as e:
        logging.error(f"Exception during BigQuery insert: {e}")
        return (json.dumps({"status": "exception", "error": str(e)}),
                500, headers)
