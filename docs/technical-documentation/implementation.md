# Implementation

Source tree: `backend/` (C11, built with gcc `-O2 -g -Wall -Wextra`). The folder is called `backend/` rather than `src/`
for historical reasons; it was kept so existing scripts, paths and documentation stay valid.

## Dependencies (pinned)

| Library | Version / commit | Use |
|---|---|---|
| liboqs | 0.18.0-dev, commit `e4d6d6c` (`OQS_DIST_BUILD`, runtime AVX2 dispatch) | ML-KEM-768, ML-DSA-65 |
| libiec61850 | 1.6.2, commit `6e265c5` + `patches/libiec61850-goose-encode.patch` | GOOSE encode / receive |
| OpenSSL | system libcrypto (3.0.13 for published results; 3.5 also tested) | ECDH, X25519, ECDSA, Ed25519, HMAC, AES-GCM, SHA-256 |
| Node.js | 22 (Vite 8, React 19, Recharts 3) | dashboard only |

`scripts/build_deps.sh` clones both libraries at these commits, applies the patch, installs them into `./deps` and runs `make`.

## Crypto layer (`backend/crypto/crypto.[ch]`)

- `kex_alg_t` exposes `keygen / encaps / decaps` for ML-KEM-768, ECDH P-256, X25519 and hybrid X25519+ML-KEM-768.
  For ECDH-style algorithms, "encaps" generates an ephemeral key and returns its public value as the ciphertext.
  `ecdh_load_pub` returns NULL for an invalid curve point, so a corrupted share fails the handshake.
- `sig_alg_t` exposes `keygen / sign / verify` for ML-DSA-65, ECDSA P-256, Ed25519 and hybrid Ed25519+ML-DSA-65
  (both signatures must verify).
- `hkdf_sha256` implements RFC 5869 directly on HMAC-SHA256 (an absent salt becomes 32 zero bytes). It replaced the
  OpenSSL `EVP_PKEY_HKDF` path, which OpenSSL 3.5 rejects for an empty salt. Known-answer tests: RFC 5869 cases 1 and 3.

## Handshake (`backend/crypto/handshake.[ch]`)

`handshake_run(kex, A, B, result)` runs both parties in one process and records CPU time per side, KEM time, signature time
and bytes per message. `handshake_fault` (0–4) injects the faults used in Experiment E: corrupt B's signature, corrupt the
ciphertext/share in transit, impostor key, corrupt A's signature. `handshake_net.c` runs the same messages over TCP between
the root namespace and namespace `pqcsub`.

## Secure GOOSE (`backend/security/secure_goose.[ch]`)

| Function | Purpose |
|---|---|
| `sec_new(mode, key)` | Derive the frame MAC key and 4-byte GMAC salt from the 32-byte session key with HKDF; aborts with a clear message if HKDF fails |
| `goose_protect(s, frame, len, bufsize)` | Append trailer in place, set Length and Reserved1, compute tag over the whole frame (MACs, header, APDU, trailer header) minus the 802.1Q tag |
| `goose_unprotect(s, frame, len)` | Check structure, algorithm and key id, tag, then the replay counter; strip the trailer and return the plain frame length or a `SECERR_*` code |
| `sec_share_sig_key(pub, sub)` | Per-frame signature modes only (comparison baseline) |

Rejection codes: `SECERR_MALFORMED -1`, `SECERR_BAD_TAG -2`, `SECERR_REPLAY -3`, `SECERR_WRONG_KEY -4`.
The replay counter is checked **after** the tag, so an attacker cannot advance it with forged frames.

Protection modes: 0 none, 1 HMAC-SHA256-128, 2 AES-128-GMAC, 3 Ed25519 per frame, 4 ECDSA-P256 per frame, 5 ML-DSA-65 per frame.
Modes 3–5 exist to quantify why per-frame public-key signatures are a poor fit; they are not the proposed design.

## libiec61850 patch

`GoosePublisher_encode()` encodes the next GOOSE frame into a buffer and advances sqNum without sending it. This lets
`secure_goose` append the trailer and lets the experiments send the raw frame on an `AF_PACKET` socket. libiec61850 writes
the pre-increment sqNum into the frame, which the end-to-end harness accounts for when matching send and receive timestamps.

## Benchmark harnesses

| Binary | Usage | Output |
|---|---|---|
| `bench_crypto` | `./bin/bench_crypto N` | CSV rows per primitive and handshake |
| `handshake_net` | `sudo NETNS=/var/run/netns/pqcsub ./bin/handshake_net N 10.61.0.2` | CSV rows per configuration |
| `bench_mac` | `sudo ./bin/bench_mac veth0 N_MAC N_SIG` | CSV rows per data set and mode |
| `goose_e2e` | `sudo ./bin/goose_e2e <pub_if> <sub_if> <mode> <dataset> <frames> <period_us>` | CSV per stage on stdout, `SUMMARY {json}` on stderr |
| `goose_e2e --version` | build date, HKDF implementation, OpenSSL and liboqs runtime versions | one line |

`goose_e2e` environment variables: `ATTACK_EVERY=n` (inject 4 attack frames every n frames), `FRAME_LOG=path`
(per-frame CSV), `HANDSHAKE=classic` (ECDH/ECDSA P-256 session), `BUSY_POLL`.

## Scripts

| Script | Purpose |
|---|---|
| `scripts/build_deps.sh` | Pinned dependency build, then `make` |
| `scripts/setup_net.sh` | Create veth0↔veth1 (MTU 1500), veth2↔veth3 with veth3 in netns `pqcsub`, veth4↔veth5 (MTU 9000); idempotent |
| `scripts/run_all.sh` | All experiments, `REPEATS` trials (default 3) |
| `scripts/aggregate.py` | Raw output → `results/csv/*`, `results/results.json`, `results/RESULTS.md` |
| `scripts/capture_env.py` | CPU, kernel, compiler and library versions → `results/raw/environment.json` |
| `scripts/live_server.py` | Serves `frontend/dist` and `results.json`; `/api/status`; `POST /api/run` runs `goose_e2e` (needs root); see [api.md](api.md) |
| `scripts/make_figures.py` | Draws the result figures in `docs/research/figures/` from `results/csv` and `results/raw/frames` (matplotlib) |

## Dashboard (`frontend/`)

- `src/services/data.js` loads `results.json` and talks to the live API.
- `src/components/charts.jsx` and `ui.jsx` hold the Recharts wrappers and panels.
- `src/App.jsx` lays out sections A–H. Every panel carries a badge: *MEASURED · BENCHMARK*, *RECORDED RUN · REPLAYED*,
  or *LIVE · MEASURED NOW*.
- `scripts/copy-results.mjs` copies `results/results.json` into `public/` before `dev` and `build`.

## Tests

- `bin/unit_tests` (19): RFC 5869 HKDF, RFC 4231 HMAC, GCM test case 1, KEM and signature round trips, frame round trip and
  replay rejection per protection mode. No privileges needed.
- `bin/security_tests` (80): handshake faults for 4 configurations, 10 frame attacks for 5 protection modes, valid traffic
  accepted and parsed. Needs a raw socket (root or `CAP_NET_RAW`).
- `make test` runs both. `.github/workflows/ci.yml` runs them plus a 500-frame veth smoke test on every push and PR.
