import json
import logging
from datetime import datetime, timezone
from google.cloud import bigquery

logging.basicConfig(level=logging.INFO)
client = bigquery.Client()

PROJECT = "planet-ai-480819"  # <-- update with your GCP project ID
V2V_TABLE    = f"{PROJECT}.planet_ai_data.v2v_events_v2"
HAZARD_TABLE = f"{PROJECT}.planet_ai_data.hazard_events"

CORS_HEADERS = {
    "Content-Type": "application/json",
    "Access-Control-Allow-Origin": "*",
    "Access-Control-Allow-Methods": "GET, OPTIONS",
    "Access-Control-Allow-Headers": "Content-Type",
}


def api(request):
    """
    Single Cloud Run function serving all dashboard GET requests.

    Routes:
      GET /api/vehicles  → latest position of each vehicle (last 2 min)
      GET /api/hazards   → recent hazard events (last 60 min)
      GET /api/summary   → fleet summary counts
      GET /health        → liveness check
    """

    if request.method == "OPTIONS":
        return ("", 204, CORS_HEADERS)

    path = request.path.rstrip("/")

    if path in ("/health", ""):
        return (json.dumps({"status": "ok", "time": datetime.now(timezone.utc).isoformat()}),
                200, CORS_HEADERS)

    if path == "/api/vehicles":
        return _get_vehicles()

    if path == "/api/hazards":
        return _get_hazards()

    if path == "/api/summary":
        return _get_summary()

    return (json.dumps({"error": "Not found", "path": path}), 404, CORS_HEADERS)


def _get_vehicles():
    """Latest position + speed + heading for each active vehicle (last 2 min)."""
    try:
        query = f"""
        SELECT
          vehicle_id,
          node1_lat   AS lat,
          node1_lon   AS lon,
          node1_altitude AS altitude,
          node1_speed AS speed,
          node1_ax_g, node1_ay_g, node1_az_g, node1_g_total,
          node2_g_total, node3_g_total, node4_g_total,
          event_time
        FROM (
          SELECT *,
            ROW_NUMBER() OVER (PARTITION BY vehicle_id ORDER BY event_time DESC) AS rn
          FROM `{V2V_TABLE}`
          WHERE event_time > TIMESTAMP_SUB(CURRENT_TIMESTAMP(), INTERVAL 2 MINUTE)
        )
        WHERE rn = 1
        ORDER BY event_time DESC
        LIMIT 20
        """
        rows = list(client.query(query).result())
        vehicles = []
        for r in rows:
            vehicles.append({
                "vehicle_id":  r.vehicle_id,
                "lat":         float(r.lat or 0),
                "lon":         float(r.lon or 0),
                "altitude":    float(r.altitude or 0),
                "speed":       float(r.speed or 0),
                "g_total":     float(r.node1_g_total or 0),
                "node2_g":     float(r.node2_g_total or 0),
                "node3_g":     float(r.node3_g_total or 0),
                "node4_g":     float(r.node4_g_total or 0),
                "timestamp":   r.event_time.isoformat() if r.event_time else None,
            })
        return (json.dumps({"vehicles": vehicles, "count": len(vehicles)}),
                200, CORS_HEADERS)
    except Exception as e:
        logging.error(f"vehicles query error: {e}")
        return (json.dumps({"error": str(e)}), 500, CORS_HEADERS)


def _get_hazards():
    """Recent hazard events from the last 60 minutes (excluding normal)."""
    try:
        query = f"""
        SELECT
          vehicle_id,
          lat, lon,
          hazard,
          confidence,
          timestamp
        FROM `{HAZARD_TABLE}`
        WHERE timestamp > TIMESTAMP_SUB(CURRENT_TIMESTAMP(), INTERVAL 60 MINUTE)
          AND hazard != 'normal'
        ORDER BY timestamp DESC
        LIMIT 100
        """
        rows = list(client.query(query).result())
        hazards = []
        for r in rows:
            hazards.append({
                "vehicle_id": r.vehicle_id,
                "lat":        float(r.lat or 0),
                "lon":        float(r.lon or 0),
                "hazard":     r.hazard,
                "confidence": round(float(r.confidence or 0), 3),
                "timestamp":  r.timestamp.isoformat() if r.timestamp else None,
            })
        return (json.dumps({"hazards": hazards, "count": len(hazards)}),
                200, CORS_HEADERS)
    except Exception as e:
        logging.error(f"hazards query error: {e}")
        return (json.dumps({"error": str(e)}), 500, CORS_HEADERS)


def _get_summary():
    """Fleet summary: active vehicles, hazard counts by type."""
    try:
        q_vehicles = f"""
        SELECT COUNT(DISTINCT vehicle_id) AS active
        FROM `{V2V_TABLE}`
        WHERE event_time > TIMESTAMP_SUB(CURRENT_TIMESTAMP(), INTERVAL 2 MINUTE)
        """
        q_hazards = f"""
        SELECT hazard, COUNT(*) AS cnt
        FROM `{HAZARD_TABLE}`
        WHERE timestamp > TIMESTAMP_SUB(CURRENT_TIMESTAMP(), INTERVAL 60 MINUTE)
        GROUP BY hazard
        """
        active = list(client.query(q_vehicles).result())[0].active
        haz_rows = list(client.query(q_hazards).result())
        hazard_counts = {r.hazard: r.cnt for r in haz_rows}

        return (json.dumps({
            "active_vehicles": active,
            "hazard_counts": hazard_counts,
            "total_hazards": sum(v for k, v in hazard_counts.items() if k != "normal"),
            "timestamp": datetime.now(timezone.utc).isoformat(),
        }), 200, CORS_HEADERS)
    except Exception as e:
        logging.error(f"summary query error: {e}")
        return (json.dumps({"error": str(e)}), 500, CORS_HEADERS)
