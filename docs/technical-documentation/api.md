# Live backend HTTP API

Implemented in [`scripts/live_server.py`](../../scripts/live_server.py) (Python standard library `http.server`).
It serves the built dashboard from `frontend/dist/` and three endpoints. Default bind address `127.0.0.1:8061`
(`--host`, `--port`). It must run as root, because `goose_e2e` opens raw `AF_PACKET` sockets.

| Method | Path | Purpose |
|---|---|---|
| GET | `/results.json` | Recorded results (`results/results.json`), sent with `Cache-Control: no-store` |
| GET | `/api/status` | Whether the veth link exists and which binary will run |
| POST | `/api/run` | Run `bin/goose_e2e` now on `veth0 → veth1` and return its summary and per-frame times |
| GET | anything else | Static files from `frontend/dist/` |

## GET /results.json

`200` with the file, or `404 {"error": "results/results.json missing: run sudo ./scripts/run_all.sh"}`.

## GET /api/status

```json
{"ok": true,
 "interfaces": ["eth0", "lo", "veth0", "veth1", "veth2", "veth4", "veth5"],
 "binary": "goose_e2e built Dec 10 2026 09:03:20, hkdf=rfc5869-hmac, OpenSSL runtime: OpenSSL 3.0.13 30 Jan 2024, liboqs 0.18.0-dev",
 "root": "/root/pqc-goose"}
```

`ok` is true when both `veth0` and `veth1` exist. `binary` reports an old build explicitly if `--version` is missing.

## POST /api/run

Request body (JSON, all fields optional):

| Field | Default | Allowed | Meaning |
|---|---|---|---|
| `mode` | 1 | 0–4 | 0 none, 1 HMAC-SHA256-128, 2 AES-128-GMAC, 3 Ed25519 per frame, 4 ECDSA-P256 per frame |
| `dataset` | 0 | 0–2 | trip, medium, large |
| `frames` | 3000 | 10–20000 | frames to publish |
| `period_us` | 1000 | 100–100000 | publishing period |
| `attack_every` | 100 | 0–10000 | inject 4 attack frames every n frames (0 = off) |
| `handshake` | `"pqc"` | `"pqc"`, `"classic"` | ML-KEM-768 + ML-DSA-65, or ECDH + ECDSA P-256 |

ML-DSA-65 per frame (mode 5) is not offered through the API because its frames cannot cross the 1500-byte link.

Response `200`:

```json
{"summary": {"mode": "HMAC-SHA256-128", "sent": 3000, "received": 3000, "lost": 0,
             "deadline_misses": 2, "p99_us": 219.5, "...": "..."},
 "frames": [{"total_us": 41.2, "publisher_us": 1.9, "network_us": 37.0, "subscriber_us": 2.3}, "..."]}
```

`summary` is the `SUMMARY` JSON line that `goose_e2e` prints on stderr. Errors return `500 {"error": "..."}` with the
end of `goose_e2e`'s stderr and the binary version, so a failure is shown in the dashboard rather than hidden.
Requests are serialised with a lock, so two runs never share the link.

## Security note

There is no authentication. Keep the default `127.0.0.1` binding; see [security.md](security.md).
