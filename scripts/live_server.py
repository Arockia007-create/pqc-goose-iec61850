"""Live backend for the dashboard (needs root for raw Ethernet sockets).

Serves the built dashboard (frontend/dist) and two endpoints:
  GET  /api/status -> {"ok": true, "interfaces": [...]}
  POST /api/run    -> runs bin/goose_e2e now on veth0 -> veth1 and returns {"summary": {...}, "frames": [...]}
usage: sudo python3 scripts/live_server.py [--port 8061]   then open http://127.0.0.1:8061/
"""
import argparse, csv, http.server, json, os, subprocess, tempfile, threading

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIST = os.path.join(ROOT, "frontend", "dist")
RESULTS = os.path.join(ROOT, "results", "results.json")  # always served from here, so the dashboard shows the latest run
LOCK = threading.Lock()


def binary_version():
    exe = os.path.join(ROOT, "bin", "goose_e2e")
    try:
        out = subprocess.run([exe, "--version"], capture_output=True, text=True, timeout=10).stdout.strip()
    except OSError as e:
        return f"{exe}: {e}"
    # binaries built before the OpenSSL 3.5 fix don't know --version and print a usage error instead
    return out if out.startswith("goose_e2e built") else f"{exe} is an old build (no --version): run 'make clean && make' in {ROOT}"


def run_e2e(p):
    mode = int(p.get("mode", 1)); ds = int(p.get("dataset", 0))
    n = int(p.get("frames", 3000)); period = int(p.get("period_us", 1000)); attack = int(p.get("attack_every", 100))
    if not (0 <= mode <= 4 and 0 <= ds <= 2 and 10 <= n <= 20000 and 100 <= period <= 100000 and 0 <= attack <= 10000):
        raise ValueError("parameter out of range")
    env = dict(os.environ, ATTACK_EVERY=str(attack), HANDSHAKE="classic" if p.get("handshake") == "classic" else "pqc")
    with tempfile.NamedTemporaryFile(suffix=".csv", delete=False) as tf:
        env["FRAME_LOG"] = tf.name
    with LOCK:
        r = subprocess.run([os.path.join(ROOT, "bin", "goose_e2e"), "veth0", "veth1", str(mode), str(ds), str(n), str(period)],
                           env=env, capture_output=True, text=True, timeout=120)
    summ = next((l[8:] for l in r.stderr.splitlines() if l.startswith("SUMMARY ")), None)
    if not summ:
        raise RuntimeError((r.stderr[-500:] or "goose_e2e produced no summary") + " | " + binary_version())
    frames = []
    with open(env["FRAME_LOG"]) as fh:
        for row in csv.DictReader(fh):
            frames.append({k: (float(row[k]) if row[k] else None) for k in ("total_us", "publisher_us", "network_us", "subscriber_us")})
    os.unlink(env["FRAME_LOG"])
    return {"summary": json.loads(summ), "frames": frames}


class H(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **kw):
        super().__init__(*a, directory=DIST, **kw)

    def _json(self, code, obj):
        b = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        if self.path.split("?")[0] in ("/results.json", "/./results.json"):
            if not os.path.isfile(RESULTS):
                return self._json(404, {"error": "results/results.json missing: run sudo ./scripts/run_all.sh"})
            b = open(RESULTS, "rb").read()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(b)))
            self.end_headers()
            return self.wfile.write(b)
        if self.path.startswith("/api/status"):
            ifs = sorted(os.listdir("/sys/class/net"))
            return self._json(200, {"ok": "veth0" in ifs and "veth1" in ifs, "interfaces": ifs, "binary": binary_version(), "root": ROOT})
        return super().do_GET()

    def do_POST(self):
        if not self.path.startswith("/api/run"):
            return self._json(404, {"error": "not found"})
        try:
            p = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))) or b"{}")
            return self._json(200, run_e2e(p))
        except Exception as e:  # report the failure to the dashboard instead of hiding it
            return self._json(500, {"error": str(e)})


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8061)
    ap.add_argument("--host", default="127.0.0.1", help="address to listen on (0.0.0.0 to reach it from Windows via the WSL IP)")
    a = ap.parse_args()
    if not os.path.isdir(DIST):
        raise SystemExit("frontend/dist not found: run 'npm install && npm run build' in frontend/ first")
    print(f"project folder: {ROOT}")
    print(f"backend binary: {binary_version()}")
    print(f"dashboard + live backend on http://localhost:{a.port}/  (Ctrl+C to stop)")
    http.server.ThreadingHTTPServer((a.host, a.port), H).serve_forever()
