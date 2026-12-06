import threading
import serial
from flask import Flask, jsonify

app = Flask(__name__)
latest_data = {"raw": "Waiting for Pico..."}

def read_pico_serial():
    ser = serial.Serial("/dev/ttyACM0", 115200, timeout=1)
    while True:
        line = ser.readline().decode("utf-8", errors="ignore").strip()
        if line:
            latest_data["raw"] = line

@app.route("/api/status")
def status():
    return jsonify(latest_data)

@app.route("/")
def index():
    return f"<h1>Live Pico 2 W Telemetry</h1><p>{latest_data['raw']}</p>"

if __name__ == "__main__":
    threading.Thread(target=read_pico_serial, daemon=True).start()
    app.run(host="0.0.0.0", port=5000)
