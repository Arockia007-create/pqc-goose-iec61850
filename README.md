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

## Build (Ubuntu 22.04/24.04, root needed only for running)

```bash
sudo apt-get install -y build-essential cmake ninja-build git libssl-dev iproute2 python3 nodejs npm
mkdir -p third_party && cd third_party
git clone https://github.com/open-quantum-safe/liboqs.git
git clone https://github.com/mz-automation/libiec61850.git
(cd liboqs && cmake -GNinja -B build -DCMAKE_BUILD_TYPE=Release -DOQS_BUILD_ONLY_LIB=ON \
   -DOQS_MINIMAL_BUILD="KEM_ml_kem_768;SIG_ml_dsa_65" -DCMAKE_INSTALL_PREFIX=$PWD/../../deps && ninja -C build install)
(cd libiec61850 && git apply ../../patches/libiec61850-goose-encode.patch && \
   cmake -GNinja -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_EXAMPLES=OFF -DBUILD_TESTS=OFF \
   -DCMAKE_INSTALL_PREFIX=$PWD/../../deps && ninja -C build install)
cd .. && make
```

Versions used for the published results are pinned in `results/raw/environment.json` (liboqs e4d6d6c, libiec61850 6e265c5, OpenSSL 3.0.13).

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
cp ../results/results.json public/
npm run build                         # -> frontend/dist (static; open with any web server)
sudo python3 ../scripts/live_server.py   # serves dist + live API on http://127.0.0.1:8061/
```

Without the live backend the dashboard shows the recorded benchmark (badges say *MEASURED · BENCHMARK* or *RECORDED RUN*).
With it, "Run live measurement" runs `goose_e2e` and the panels switch to *LIVE · MEASURED NOW*.
