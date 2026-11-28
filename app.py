"""
SIGAP - Aplikasi Pusat Pengolahan Data (Sisi PC)
==================================================
Fungsi:
1. Subscribe ke semua topic MQTT "sigap/+/data" dari node-node ESP32
2. Simpan tiap data masuk ke database SQLite (riwayat + status terkini)
3. Sajikan dashboard web sederhana (auto-refresh) untuk memantau semua ruangan

CARA PAKAI:
1. Pastikan broker MQTT (mis. Mosquitto) sudah jalan di PC ini, port 1883.
2. Install dependency:
     pip install paho-mqtt flask
3. Jalankan:
     python app.py
4. Buka browser: http://localhost:5000
"""

import json
import sqlite3
import threading
import time
from datetime import datetime, timedelta

import paho.mqtt.client as mqtt
from flask import Flask, render_template_string, jsonify

# ================= KONFIGURASI =================
MQTT_BROKER = "localhost"   # broker jalan di PC yang sama dengan skrip ini
MQTT_PORT = 1883
MQTT_TOPIC_SUB = "sigap/+/data"     # '+' wildcard -> semua ruangan
MQTT_TOPIC_STATUS_SUB = "sigap/+/status"

DB_PATH = "sigap_data.db"
FLASK_PORT = 5000

# Berapa detik tanpa data sebelum node dianggap OFFLINE di dashboard
NODE_TIMEOUT_SECONDS = 10

# ================= KONFIGURASI PEMBERSIHAN DATABASE =================
# Best practice untuk data telemetri/sensor: retensi BERBASIS WAKTU, bukan
# berbasis ukuran file. Alasannya:
#  - Dapat diprediksi: "data 30 hari terakhir" selalu jelas maknanya,
#    sedangkan batas ukuran (mis. "hapus jika >500MB") bisa terpicu kapan
#    saja tergantung jumlah node & frekuensi kirim, sehingga tidak konsisten.
#  - Sesuai pola pemakaian dashboard: yang dipantau adalah kondisi TERKINI;
#    data mentah yang sudah sangat lama nilainya semakin kecil untuk
#    pemantauan real-time.
#  - Mudah dikomunikasikan/diaudit ("kami simpan histori 30 hari").
RETENTION_DAYS = 30        # data mentah lebih tua dari ini akan dihapus
CLEANUP_HOUR = 2           # jam (0-23) kapan pembersihan harian dijalankan
VACUUM_WEEKDAY = 6         # 0=Senin ... 6=Minggu; VACUUM dijalankan mingguan
CLEANUP_CHECK_SECONDS = 300  # seberapa sering thread cleanup mengecek jam

# ================= DATABASE =================
db_lock = threading.Lock()


def init_db():
    with sqlite3.connect(DB_PATH) as conn:
        conn.execute("""
            CREATE TABLE IF NOT EXISTS readings (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                node TEXT NOT NULL,
                mq2 INTEGER,
                mq135 INTEGER,
                mq6 INTEGER,
                suhu REAL,
                kelembaban REAL,
                bahaya INTEGER,
                received_at TEXT NOT NULL
            )
        """)
        conn.commit()


def save_reading(data: dict):
    with db_lock, sqlite3.connect(DB_PATH) as conn:
        conn.execute(
            """INSERT INTO readings
               (node, mq2, mq135, mq6, suhu, kelembaban, bahaya, received_at)
               VALUES (?, ?, ?, ?, ?, ?, ?, ?)""",
            (
                data.get("node"),
                data.get("mq2"),
                data.get("mq135"),
                data.get("mq6"),
                data.get("suhu"),
                data.get("kelembaban"),
                1 if data.get("bahaya") else 0,
                datetime.now().isoformat(timespec="seconds"),
            ),
        )
        conn.commit()


def delete_old_readings():
    """Hapus data mentah yang lebih tua dari RETENTION_DAYS (retensi berbasis waktu)."""
    cutoff = (datetime.now() - timedelta(days=RETENTION_DAYS)).isoformat(timespec="seconds")
    with db_lock, sqlite3.connect(DB_PATH) as conn:
        cur = conn.execute("DELETE FROM readings WHERE received_at < ?", (cutoff,))
        deleted = cur.rowcount
        conn.commit()
    if deleted:
        print(f"[CLEANUP] {deleted} baris data lebih lama dari {RETENTION_DAYS} hari dihapus.")
    else:
        print(f"[CLEANUP] Tidak ada data yang lebih tua dari {RETENTION_DAYS} hari.")
    return deleted


def vacuum_db():
    """Kembalikan ruang disk yang dibebaskan DELETE ke sistem operasi.
    Dijalankan mingguan saja karena VACUUM menulis ulang seluruh file database."""
    with db_lock, sqlite3.connect(DB_PATH) as conn:
        conn.execute("VACUUM")
    print("[CLEANUP] VACUUM database selesai, ruang disk dikembalikan ke OS.")


def cleanup_worker():
    """Thread latar belakang: jalankan pembersihan sekali saat start (jaga-jaga
    kalau aplikasi baru dinyalakan setelah lama mati), lalu jalankan otomatis
    setiap hari jam CLEANUP_HOUR, dan VACUUM sekali seminggu."""
    delete_old_readings()  # pembersihan awal saat aplikasi baru dijalankan

    last_cleanup_date = datetime.now().date()
    last_vacuum_date = None

    while True:
        time.sleep(CLEANUP_CHECK_SECONDS)
        now = datetime.now()

        if now.hour == CLEANUP_HOUR and now.date() != last_cleanup_date:
            delete_old_readings()
            last_cleanup_date = now.date()

            if now.weekday() == VACUUM_WEEKDAY and now.date() != last_vacuum_date:
                vacuum_db()
                last_vacuum_date = now.date()


def get_latest_per_node():
    with db_lock, sqlite3.connect(DB_PATH) as conn:
        conn.row_factory = sqlite3.Row
        rows = conn.execute("""
            SELECT r.* FROM readings r
            INNER JOIN (
                SELECT node, MAX(id) AS max_id FROM readings GROUP BY node
            ) latest ON r.node = latest.node AND r.id = latest.max_id
            ORDER BY r.node ASC
        """).fetchall()
        return [dict(row) for row in rows]


# ================= MQTT CLIENT =================
def on_connect(client, userdata, flags, rc):
    if rc == 0:
        print(f"[MQTT] Terhubung ke broker {MQTT_BROKER}:{MQTT_PORT}")
        client.subscribe(MQTT_TOPIC_SUB)
        client.subscribe(MQTT_TOPIC_STATUS_SUB)
    else:
        print(f"[MQTT] Gagal konek, rc={rc}")


def on_message(client, userdata, msg):
    if msg.topic.endswith("/status"):
        print(f"[STATUS] {msg.topic}: {msg.payload.decode()}")
        return
    try:
        data = json.loads(msg.payload.decode())
    except json.JSONDecodeError:
        print(f"[WARN] Payload bukan JSON valid dari {msg.topic}: {msg.payload}")
        return

    save_reading(data)
    tanda = "BAHAYA" if data.get("bahaya") else "aman"
    print(f"[DATA] node={data.get('node')} | mq2={data.get('mq2')} "
          f"mq135={data.get('mq135')} mq6={data.get('mq6')} | "
          f"suhu={data.get('suhu')} rh={data.get('kelembaban')} | status={tanda}")


def start_mqtt_thread():
    client = mqtt.Client()
    client.on_connect = on_connect
    client.on_message = on_message

    while True:
        try:
            client.connect(MQTT_BROKER, MQTT_PORT, keepalive=30)
            client.loop_forever()
        except Exception as e:
            print(f"[MQTT] Koneksi terputus/gagal ({e}), coba lagi dalam 5 detik...")
            time.sleep(5)


# ================= WEB DASHBOARD =================
app = Flask(__name__)

DASHBOARD_HTML = """
<!DOCTYPE html>
<html lang="id">
<head>
  <meta charset="UTF-8">
  <title>SIGAP - Dashboard Pusat</title>
  <meta http-equiv="refresh" content="3">   
<style>
  body { font-family: Arial, sans-serif; background:#111827; color:#e5e7eb; margin:0; padding:24px; }
  h1 { margin-bottom: 4px; }
  .sub { color:#9ca3af; margin-bottom: 24px; }
  .grid { display:grid; grid-template-columns: repeat(auto-fill, minmax(260px, 1fr)); gap:16px; }
  .card { border-radius:12px; padding:16px 18px; background:#1f2937; border:1px solid #374151; }
  .card.bahaya { background:#7f1d1d; border-color:#ef4444; }
  .card.offline { opacity:0.5; }
  .node-name { font-size:1.1em; font-weight:bold; margin-bottom:8px; text-transform:capitalize; }
  .status { display:inline-block; padding:2px 10px; border-radius:999px; font-size:0.8em; font-weight:bold; }
  .status.aman { background:#065f46; color:#a7f3d0; }
  .status.bahaya { background:#991b1b; color:#fecaca; }
  .status.offline { background:#374151; color:#9ca3af; }
  .row { margin-top:8px; font-size:0.9em; color:#d1d5db; }
  .row b { color:#f9fafb; }
  .time { margin-top:10px; font-size:0.75em; color:#9ca3af; }
</style>
</head>
<body>
  <h1>SIGAP - Dashboard Pusat</h1>
  <div class="sub">Memantau {{ nodes|length }} node ruangan &middot; auto-refresh tiap 3 detik</div>
  <div class="grid">
  {% for n in nodes %}
    <div class="card {{ 'bahaya' if n.bahaya and n.online else '' }} {{ 'offline' if not n.online else '' }}">
      <div class="node-name">{{ n.node }}</div>
      {% if n.online %}
        <span class="status {{ 'bahaya' if n.bahaya else 'aman' }}">
          {{ 'BAHAYA' if n.bahaya else 'AMAN' }}
        </span>
      {% else %}
        <span class="status offline">OFFLINE</span>
      {% endif %}
      <div class="row">MQ2: <b>{{ n.mq2 }}</b> &nbsp; MQ135: <b>{{ n.mq135 }}</b> &nbsp; MQ6: <b>{{ n.mq6 }}</b></div>
      <div class="row">Suhu: <b>{{ n.suhu }}&deg;C</b> &nbsp; Kelembaban: <b>{{ n.kelembaban }}%</b></div>
      <div class="time">Update terakhir: {{ n.received_at }}</div>
    </div>
  {% else %}
    <p>Belum ada data masuk dari node manapun.</p>
  {% endfor %}
  </div>
</body>
</html>
"""


@app.route("/")
def dashboard():
    rows = get_latest_per_node()
    now = datetime.now()
    for r in rows:
        try:
            last_time = datetime.fromisoformat(r["received_at"])
            r["online"] = (now - last_time).total_seconds() <= NODE_TIMEOUT_SECONDS
        except ValueError:
            r["online"] = False
    return render_template_string(DASHBOARD_HTML, nodes=rows)


@app.route("/api/latest")
def api_latest():
    return jsonify(get_latest_per_node())


# ================= MAIN =================
if __name__ == "__main__":
    init_db()

    mqtt_thread = threading.Thread(target=start_mqtt_thread, daemon=True)
    mqtt_thread.start()

    cleanup_thread = threading.Thread(target=cleanup_worker, daemon=True)
    cleanup_thread.start()

    print(f"[WEB] Dashboard berjalan di http://localhost:{FLASK_PORT}")
    print(f"[CLEANUP] Retensi data: {RETENTION_DAYS} hari | VACUUM tiap hari ke-{VACUUM_WEEKDAY} (0=Senin)")
    app.run(host="0.0.0.0", port=FLASK_PORT, debug=False)