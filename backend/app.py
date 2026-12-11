"""Flask REST API + static file server for the MIPS Pipeline Simulator.

Local:       python backend/app.py            -> http://127.0.0.1:5000
Production:  gunicorn --chdir backend app:app (see Dockerfile)
"""
from __future__ import annotations

import os
from pathlib import Path

from flask import Flask, jsonify, request, send_from_directory

import simulator_service as svc

FRONTEND = Path(__file__).resolve().parent.parent / "frontend"
EXAMPLES = Path(__file__).resolve().parent.parent / "examples"

app = Flask(__name__, static_folder=str(FRONTEND), static_url_path="")
app.config["MAX_CONTENT_LENGTH"] = 512 * 1024  # 512 KB request limit
app.json.sort_keys = False


def _payload() -> dict:
    data = request.get_json(silent=True)
    if not isinstance(data, dict):
        raise ValueError("Request body must be a JSON object.")
    return data


@app.errorhandler(ValueError)
def _bad_request(exc):
    return jsonify({"ok": False, "errors": [{"line": 0, "message": str(exc)}]}), 400


@app.errorhandler(svc.EngineError)
def _engine_error(exc):
    return jsonify({"ok": False, "errors": [{"line": 0, "message": str(exc)}]}), 500


@app.get("/")
def index():
    return send_from_directory(FRONTEND, "index.html")


@app.get("/api/health")
def health():
    ok = svc.engine_available()
    return jsonify({"status": "ok" if ok else "degraded", "engine": ok}), (200 if ok else 503)


@app.get("/api/modes")
def modes():
    return jsonify(svc.MODES)


@app.get("/api/examples")
def examples():
    """Return the bundled .asm example files (name -> source)."""
    out = {}
    if EXAMPLES.is_dir():
        for f in sorted(EXAMPLES.glob("*.asm")):
            out[f.stem] = f.read_text(encoding="utf-8")
    return jsonify(out)


@app.post("/api/validate")
def validate():
    data = _payload()
    return jsonify(svc.validate(data.get("code", ""), data))


@app.post("/api/simulate")
def simulate():
    """Run one mode ({"mode": "1".."4"}) or, by default, all four modes."""
    data = _payload()
    mode = str(data.get("mode", "all"))
    if mode == "all":
        return jsonify(svc.simulate_all(data.get("code", ""), data))
    if mode not in svc.MODES:
        raise ValueError("mode must be one of 1, 2, 3, 4 or 'all'.")
    return jsonify(svc.simulate_mode(data.get("code", ""), mode, data))


if __name__ == "__main__":
    port = int(os.environ.get("PORT", "5000"))
    host = os.environ.get("HOST", "127.0.0.1")
    print(f"MIPS Pipeline Simulator running at http://{host}:{port}")
    app.run(host=host, port=port, debug=False, threaded=True)
