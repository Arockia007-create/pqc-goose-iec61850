# PQC for secure IEC 61850 GOOSE: prototype and measurements

Research prototype for *"Performance Evaluation of Post-Quantum Cryptography for Secure IEC 61850 GOOSE Communication in Smart Grids"*.

- **Control plane:** a mutually authenticated 3-message handshake (SIGMA-style, with key confirmation) establishes a per-session key.
  It runs with ML-KEM-768 + ML-DSA-65 (liboqs), with ECDH-P256 + ECDSA-P256 or X25519 + Ed25519 (OpenSSL), or as a hybrid of the two.
- **Data plane:** real GOOSE frames are encoded and parsed by libiec61850. Each frame gets an IEC 62351-6-style security trailer
  holding a 64-bit sequence counter and a 128-bit HMAC-SHA256 or AES-128-GMAC tag. The subscriber verifies the tag, rejects replays
  and stale-session frames, and passes the clean frame to the libiec61850 parser.
- **Experiments A–E:** key establishment, signatures, per-frame cost, end-to-end transfer time against the 3 ms type-1A deadline,
  and security tests. All numbers come from `results/raw/`.
- **Dashboard:** React + Recharts (`frontend/`). It reads `results.json` and, with the live backend running, runs new measurements on demand.

See `docs/REPORT.md` for the write-up and `results/RESULTS.md` for every measured table.

## Layout

```
backend/
  common.h                    timing (CLOCK_MONOTONIC) and statistics (median, p95, p99, p99.9, max, stddev)
  crypto/crypto.[ch]          KEM / signature / MAC wrappers: liboqs (ML-KEM-768, ML-DSA-65), OpenSSL (ECDH, X25519, ECDSA, Ed25519, HMAC, GMAC)
  crypto/handshake.[ch]       authenticated key establishment + key confirmation + fault injection
  security/secure_goose.[ch]  per-frame trailer: tag, sequence number, replay / tamper / wrong-session rejection
  communication/goose_util.h  libiec61850 publisher/subscriber set-up and data sets (trip, medium, large)
  benchmarking/bench_crypto.c Experiments A+B: primitives and in-process handshakes
  benchmarking/handshake_net.c Experiments A+B over TCP (loopback, or across a veth link into a network namespace)
  benchmarking/bench_mac.c    Experiment C: per-frame protection cost on libiec61850 frames
  benchmarking/goose_e2e.c    Experiment D (+E on the wire): publisher -> veth -> subscriber, with attack injection
  tests/security_tests.c      Experiment E: 80 control- and data-plane security tests
patches/libiec61850-goose-encode.patch   adds GoosePublisher_encode() (encode without sending)
scripts/setup_net.sh  run_all.sh  aggregate.py  capture_env.py  live_server.py
frontend/             React + Recharts dashboard
results/              raw/ (every run), csv/ (per experiment), results.json, RESULTS.md
docs/REPORT.md        research write-up
```

## Quick start on Windows 11 with WSL2 (Ubuntu)

Run everything **inside the Ubuntu (WSL2) terminal**, and keep the project in your Linux home folder (`~/`).
Don't use `/mnt/c/...`: building there is much slower, and file permissions behave differently.

```bash
# 1. tools (once). Node 22 comes from nvm because Ubuntu's own nodejs is too old for Vite.
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build git libssl-dev iproute2 python3
curl -o- https://raw.githubusercontent.com/nvm-sh/nvm/v0.40.3/install.sh | bash
source ~/.bashrc && nvm install 22

# 2. get the code and build (no sudo needed; builds liboqs + libiec61850 at the pinned commits)
cd ~
git clone https://github.com/Arockia007-create/pqc-goose-iec61850.git
cd pqc-goose-iec61850
./scripts/build_deps.sh

# 3. virtual Ethernet links + experiments (raw sockets and veth need sudo)
sudo ./scripts/setup_net.sh
sudo ./bin/security_tests            # 80 security tests, prints PASS/FAIL
sudo ./scripts/run_all.sh            # all experiments, about 10 minutes -> results/

# 4. dashboard
cd frontend && npm install
npm run build                        # also copies results/results.json into the build
cd .. && sudo python3 scripts/live_server.py
```

Then open **http://localhost:8061/** in your normal Windows browser (Edge or Chrome). WSL2 forwards `localhost` from
Windows to Linux automatically. The **Run live measurement** button works while `live_server.py` is running.
Press Ctrl+C in the terminal to stop it.

WSL2 notes:
- veth pairs are created again after every WSL restart (`wsl --shutdown` or a reboot), so run `sudo ./scripts/setup_net.sh` again then.
- If `localhost:8061` doesn't open from Windows, run `wsl hostname -I` in PowerShell and use that IP instead.
  You may also need to start the server with `--host 0.0.0.0`. See `scripts/live_server.py --help`.
- WSL2 is itself a VM, so expect tail-latency outliers like the ones documented in `docs/REPORT.md`.
  Your numbers will differ from the published ones, which came from a 4-vCPU Xeon cloud VM.
- `results/` already holds the published measurements. `run_all.sh` overwrites `results/raw` with your own.

## Build on other Linux systems (Ubuntu 22.04/24.04)

```bash
sudo apt-get install -y build-essential cmake ninja-build git libssl-dev iproute2 python3
./scripts/build_deps.sh      # fetches liboqs e4d6d6c and libiec61850 6e265c5, applies patches/, installs to ./deps, runs make
```

Versions used for the published results are recorded in `results/raw/environment.json` (liboqs e4d6d6c, libiec61850 6e265c5, OpenSSL 3.0.13).

## Run

```bash
sudo ./scripts/setup_net.sh          # veth0<->veth1 (GOOSE), veth2<->veth3 in netns pqcsub (TCP handshake), veth4<->veth5 MTU 9000
sudo ./bin/security_tests            # Experiment E, prints PASS/FAIL per test, exit code 0 = all pass
sudo ./scripts/run_all.sh            # all experiments, 3 trials (REPEATS=n to change), about 10 minutes
                                     # -> results/raw, results/csv, results/results.json, results/RESULTS.md

# single runs
./bin/bench_crypto 5000
sudo NETNS=/var/run/netns/pqcsub ./bin/handshake_net 500 10.61.0.2
sudo ./bin/bench_mac veth0 20000 2000
sudo ATTACK_EVERY=100 FRAME_LOG=/tmp/f.csv ./bin/goose_e2e veth0 veth1 1 0 5000 1000   # HMAC, trip, 5000 frames, 1 ms
```

## Dashboard

```bash
cd frontend && npm install
npm run build                         # copies ../results/results.json into the build automatically                         # -> frontend/dist (static; open with any web server)
cd .. && sudo python3 scripts/live_server.py   # serves dist + live API on http://localhost:8061/
```

Without the live backend the dashboard shows the recorded benchmark (badges say *MEASURED · BENCHMARK* or *RECORDED RUN*).
With it, "Run live measurement" runs `goose_e2e` and the panels switch to *LIVE · MEASURED NOW*.
