<p align="center">
  <img src="assets/banner.svg" alt="Post-Quantum Cryptography for Secure IEC 61850 GOOSE" width="100%">
</p>

<h1 align="center">Performance Evaluation of Post-Quantum Cryptography for Secure IEC 61850 GOOSE Communication in Smart Grids</h1>

<p align="center">
  <img alt="Language: C11" src="https://img.shields.io/badge/backend-C11-blue">
  <img alt="liboqs" src="https://img.shields.io/badge/liboqs-0.18.0--dev-6f42c1">
  <img alt="libiec61850" src="https://img.shields.io/badge/libiec61850-1.6.2-0a7bbb">
  <img alt="OpenSSL" src="https://img.shields.io/badge/OpenSSL-3.0%20%7C%203.5-721412">
  <img alt="Dashboard" src="https://img.shields.io/badge/dashboard-React%2019%20%2B%20Recharts-61dafb">
  <img alt="Tests" src="https://img.shields.io/badge/tests-19%20unit%20%2B%2080%20security-success">
  <img alt="License: GPL-3.0" src="https://img.shields.io/badge/license-GPL--3.0-blue">
  <img alt="Status" src="https://img.shields.io/badge/status-research%20prototype-orange">
</p>

A C prototype that protects IEC 61850 GOOSE messages with a **post-quantum session** (ML-KEM-768 + ML-DSA-65) and
**symmetric per-frame authentication** (HMAC-SHA256 / AES-GMAC), and measures, honestly, what that costs against
classical cryptography and the **3 ms** type 1A trip deadline.

> **Honesty statement.** Every number in this README was measured with the code in this repository on **one cloud VM**
> (Intel Xeon 2.3 GHz, 4 vCPU, Ubuntu 24.04) over a **Linux veth pair (simulated Ethernet)**, not on a physical substation
> network. The 3 ms deadline was **not** met for 100 % of frames: 106 of 459,000 frames (0.023 %) exceeded it, all due to OS or
> hypervisor scheduling. Raw data: [`results/raw/`](results/raw/).

---

## Table of contents

1. [Problem statement](#1-problem-statement)
2. [Motivation](#2-motivation)
3. [Objectives](#3-objectives)
4. [Research gap](#4-research-gap)
5. [Novelty and contribution](#5-novelty-and-contribution)
6. [Features](#6-features)
7. [System architecture](#7-system-architecture)
8. [Technology stack](#8-technology-stack)
9. [Methodology](#9-methodology)
10. [Project structure](#10-project-structure)
11. [Installation](#11-installation)
12. [Configuration](#12-configuration)
13. [Execution](#13-execution)
14. [Testing](#14-testing)
15. [Results](#15-results)
16. [Analysis](#16-analysis)
17. [Screenshots](#17-screenshots)
18. [Sample outputs](#18-sample-outputs)
19. [Security considerations](#19-security-considerations)
20. [Limitations](#20-limitations)
21. [Future work](#21-future-work)
22. [Documentation](#22-documentation)
23. [References](#23-references)
24. [Citation](#24-citation)
25. [License](#25-license)
26. [Author](#26-author)

---

## 1. Problem statement

GOOSE carries protection trips between substation devices as layer-2 multicast, and type 1A trip messages must arrive within
**3 ms** (IEC 61850-5). IEC 62351-6 authenticates each frame with HMAC or GMAC, but the keys behind those tags are agreed with
classical public-key cryptography (ECDH, ECDSA/RSA via IEC 62351-9), which a cryptographically relevant quantum computer
would break.

> Can quantum-resistant session establishment (ML-KEM-768 + ML-DSA-65), combined with lightweight symmetric per-frame
> authentication, protect GOOSE without violating the 3 ms deadline? And what does it cost compared with classical cryptography?

## 2. Motivation

- NIST standardised **ML-KEM (FIPS 203)** and **ML-DSA (FIPS 204)** in 2024. Utilities need evidence of their cost in
  protection-class traffic before adopting them.
- Substation assets live for decades: keys agreed today face "harvest now, forge later" risk.
- PQC objects are large (an ML-DSA-65 signature is 3,309 B), and GOOSE frames cannot be fragmented.
- Published PQC-for-GOOSE work either signs every frame or reports round-trip times on one testbed; a one-way,
  stage-separated measurement is useful complementary evidence.

## 3. Objectives

1. Implement a mutually authenticated session with **ML-KEM-768 + ML-DSA-65**, and the same protocol with ECDH/ECDSA P-256,
   X25519/Ed25519 and hybrids.
2. Protect real libiec61850 GOOSE frames with **HMAC-SHA256-128** or **AES-128-GMAC** plus a replay counter.
3. Measure **crypto time separately from network time**: primitives, handshakes (CPU, wall clock, bytes), per-frame cost,
   and one-way end-to-end transfer time.
4. Evaluate the **3 ms deadline** with p95/p99/max, jitter and per-miss attribution, without hiding misses.
5. Verify rejection of tampering, replay, wrong-session and impostor attacks.
6. Present the results in a **React + Recharts dashboard** and a research report.

## 4. Research gap

Checked against Gstür et al. (KIT, 2026), Rodríguez et al. (IEEE Access, 2021) and Hussain et al. (IEEE IAS, 2024):

| Aspect | Status in accessible literature | This project |
|---|---|---|
| Cost of PQC **key establishment** for a GOOSE session | Not quantified in the text we could read | CPU, wall-clock over TCP, bytes |
| One-way, stage-separated transfer time | KIT reports round-trip time | Publisher / network / subscriber split on one clock |
| Attribution of deadline misses | Not reported | Each miss assigned to a stage |
| Per-frame PQC signatures vs MTU | KIT: 0 % of ML-DSA-65 frames within 6 ms RTT | Shown not to fit a 1500 B link at all |

The control/data-plane split and per-frame HMAC/GMAC are **not** novel; they are IEC 62351-6/-9 design. Full assessment:
[docs/REPORT.md §5](docs/REPORT.md#5-research-gap). The two IEEE papers were only available as abstracts.

## 5. Novelty and contribution

The novelty lies in the **combination and the measurement method**, not in any single mechanism:

1. An open, reproducible C prototype integrating libiec61850, liboqs and OpenSSL with PQC, classical and hybrid sessions
   and IEC 62351-6-style frame protection, verified by 80 security tests and 19 known-answer/unit tests.
2. Side-by-side cost of ML-KEM-768 + ML-DSA-65 vs ECDH/ECDSA P-256 for GOOSE session establishment (CPU, wall clock, bytes).
3. One-way GOOSE transfer-time distributions split by stage, with every 3 ms miss attributed.
4. Measured evidence that per-frame ML-DSA-65 cannot be carried in a standard GOOSE frame.

## 6. Features

- **Control plane:** SIGMA-style 3-message handshake with key confirmation; pluggable KEM/signature objects; fault injection.
- **Data plane:** trailer `[alg][keyId][tagLen][secSeq 64-bit][tag 128-bit]`, Reserved1 = trailer length, MAC excludes the
  802.1Q tag; constant-time tag compare; strict replay window checked after the tag.
- **Protection modes:** none, HMAC-SHA256-128, AES-128-GMAC, and per-frame Ed25519 / ECDSA / ML-DSA-65 (comparison only).
- **Experiments A–E** with 3 trials, CSV + JSON output and an environment record.
- **Attack injection** on the wire: replay, tamper, wrong session, unauthenticated.
- **Dashboard** with sections A–H, every panel badged *measured*, *recorded* or *live*; JSON/CSV export; live runs.
- **Pinned, reproducible build** (`scripts/build_deps.sh`) and **CI** (`.github/workflows/ci.yml`).

## 7. System architecture

![Architecture](screenshots/architecture/architecture.png)

```mermaid
flowchart LR
  A["Publisher IED<br/>libiec61850 encode"] --> B["secure_goose<br/>HMAC / GMAC tag + secSeq"]
  B -- "raw Ethernet 0x88B8<br/>veth0 → veth1" --> C["secure_goose<br/>verify tag → replay check"]
  C --> D["Subscriber IED<br/>libiec61850 parse"]
  H["Handshake<br/>ML-KEM-768 + ML-DSA-65<br/>(or ECDH/ECDSA P-256)"] -- "HKDF session key" --> B
  H -- "HKDF session key" --> C
```

More: [docs/system-architecture.md](docs/system-architecture.md) and the six diagrams in [`diagrams/`](diagrams/)
(architecture, data flow, component interaction, crypto workflow, experiment workflow, deployment).

## 8. Technology stack

| Area | Technology |
|---|---|
| Language | C11 (gcc 13, `-O2 -Wall -Wextra`), Python 3 (scripts), JavaScript (dashboard) |
| GOOSE stack | libiec61850 1.6.2 (commit `6e265c5`) + `GoosePublisher_encode` patch |
| Post-quantum | liboqs 0.18.0-dev (commit `e4d6d6c`): ML-KEM-768, ML-DSA-65 |
| Classical / symmetric | OpenSSL 3 libcrypto: ECDH P-256, X25519, ECDSA P-256, Ed25519, HMAC-SHA256, AES-GCM; HKDF per RFC 5869 |
| Network | Linux `AF_PACKET`, veth pairs, network namespaces, TCP |
| Dashboard | Vite 8, React 19, Recharts 3, Python `http.server` backend |
| CI | GitHub Actions (ubuntu-24.04) |

## 9. Methodology

![Experiment workflow](screenshots/architecture/experiment-workflow.png)

| Experiment | Measures | Binary |
|---|---|---|
| A | KEM / key agreement primitives | `bench_crypto` |
| B | Signature primitives | `bench_crypto` |
| A+B | Full handshake: in-process CPU, TCP across a veth + netns link, bytes | `bench_crypto`, `handshake_net` |
| C | Per-frame tag/verify cost on libiec61850 frames, 3 data-set sizes | `bench_mac` |
| D | One-way transfer time at a 1 ms period, with attack injection; baseline, SCHED_FIFO, CPU load, throughput, MTU variants | `goose_e2e` |
| E | 80 security tests | `security_tests` |

Publisher and subscriber are threads of one process pinned to different cores and timestamped with `CLOCK_MONOTONIC`, so
one-way times need no clock synchronisation. 3 trials per benchmark. Details: [docs/methodology.md](docs/methodology.md),
[docs/experimental-setup.md](docs/experimental-setup.md).

## 10. Project structure

```
pqc-goose-iec61850/
├── backend/                      C source tree (kept as "backend/"; scripts and CI depend on the path)
│   ├── common.h                  timing (CLOCK_MONOTONIC) and statistics
│   ├── crypto/                   crypto.[ch] KEM/SIG/MAC/HKDF wrappers, handshake.[ch] control plane
│   ├── security/                 secure_goose.[ch] trailer, tag, replay window
│   ├── communication/            goose_util.h libiec61850 publisher/subscriber, data sets
│   ├── benchmarking/             bench_crypto.c, handshake_net.c, bench_mac.c, goose_e2e.c
│   └── tests/                    unit_tests.c (19), security_tests.c (80)
├── patches/                      libiec61850-goose-encode.patch
├── scripts/                      build_deps.sh, setup_net.sh, run_all.sh, aggregate.py, capture_env.py, live_server.py
├── frontend/                     React + Recharts dashboard (src/App.jsx, components/, services/)
├── results/                      raw/ (all output), csv/ (per experiment), results.json, RESULTS.md
├── docs/                         REPORT.md + 8 topic documents
├── diagrams/                     Mermaid sources (6)
├── screenshots/                  dashboard/, experiments/, analytics/, architecture/
├── assets/                       banner.svg
├── .github/workflows/ci.yml      build + tests + veth smoke test
├── Makefile                      make, make test, make clean
├── CITATION.cff  CHANGELOG.md  CONTRIBUTING.md  SECURITY.md
└── README.md
```

## 11. Installation

### Windows 11 with WSL2 (Ubuntu)

Run everything **inside the Ubuntu (WSL2) terminal** and keep the project in your Linux home folder (`~/`), not `/mnt/c/...`.

```bash
# 1. tools (once). Node 22 via nvm because Ubuntu's nodejs is too old for Vite.
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build git libssl-dev iproute2 python3
curl -o- https://raw.githubusercontent.com/nvm-sh/nvm/v0.40.3/install.sh | bash
source ~/.bashrc && nvm install 22

# 2. code + pinned dependencies + build (no sudo needed)
cd ~
git clone https://github.com/Arockia007-create/pqc-goose-iec61850.git
cd pqc-goose-iec61850
./scripts/build_deps.sh

# 3. dashboard build
cd frontend && npm install && npm run build && cd ..
```

If you download the ZIP instead of cloning, unzip it into `~/` and `cd` into the extracted folder before step 2.

WSL2 notes:
- veth links disappear after `wsl --shutdown` or a reboot; run `sudo ./scripts/setup_net.sh` again.
- If `localhost:8061` does not open from Windows, start the server with `--host 0.0.0.0` and use the IP from `wsl hostname -I`.
- WSL2 is a VM; expect tail-latency outliers. Your numbers will differ from the published ones.
- Check which binary you are running with `./bin/goose_e2e --version` (it should say `hkdf=rfc5869-hmac`).

### Other Linux (Ubuntu 22.04 / 24.04 / 26.04)

```bash
sudo apt-get install -y build-essential cmake ninja-build git libssl-dev iproute2 python3
./scripts/build_deps.sh      # fetches liboqs e4d6d6c and libiec61850 6e265c5, applies patches/, installs to ./deps, runs make
```

## 12. Configuration

| Setting | Where | Default |
|---|---|---|
| Trials per benchmark | `REPEATS=n ./scripts/run_all.sh` | 3 |
| Real-time priority for a run | `PREFIX="chrt -f 80"` (used inside `run_all.sh`) | off |
| Attack injection | `ATTACK_EVERY=n` for `goose_e2e` (4 attack frames every n frames) | off (100 in `run_all.sh`) |
| Per-frame log | `FRAME_LOG=/path.csv` for `goose_e2e` | off |
| Classical session | `HANDSHAKE=classic` for `goose_e2e` | ML-KEM-768 + ML-DSA-65 |
| Busy polling | `BUSY_POLL=1` for `goose_e2e` | off (`poll()`) |
| TCP handshake namespace | `NETNS=/var/run/netns/pqcsub` for `handshake_net` | none (loopback) |
| Dashboard host/port | `scripts/live_server.py --host 127.0.0.1 --port 8061` | 127.0.0.1:8061 |
| Dependency prefix | `make DEPS=/path` | `./deps` |

`goose_e2e` arguments: `<pub_if> <sub_if> <mode> <dataset> <frames> <period_us>`, where mode is 0 none, 1 HMAC, 2 GMAC,
3 Ed25519, 4 ECDSA, 5 ML-DSA-65 per frame, and dataset is 0 trip, 1 medium, 2 large.

## 13. Execution

```bash
sudo ./scripts/setup_net.sh          # veth0<->veth1 (GOOSE), veth2<->veth3 in netns pqcsub (TCP), veth4<->veth5 (MTU 9000)
sudo ./scripts/run_all.sh            # all experiments, 3 trials, about 10 minutes
                                     # -> results/raw, results/csv, results/results.json, results/RESULTS.md

# single runs
./bin/bench_crypto 5000
sudo NETNS=/var/run/netns/pqcsub ./bin/handshake_net 500 10.61.0.2
sudo ./bin/bench_mac veth0 20000 2000
sudo ATTACK_EVERY=100 FRAME_LOG=/tmp/f.csv ./bin/goose_e2e veth0 veth1 1 0 5000 1000   # HMAC, trip, 5000 frames, 1 ms

# dashboard (recorded results + live runs)
sudo python3 scripts/live_server.py  # http://localhost:8061/
```

Without the live server the built dashboard (`frontend/dist`) shows the recorded results. With it, **Run live measurement**
runs `goose_e2e` and the panels switch to *LIVE · MEASURED NOW*. For development: `cd frontend && npm run dev`.

## 14. Testing

```bash
make test
```

| Suite | Count | Covers | Privileges |
|---|---|---|---|
| `bin/unit_tests` | 19 | RFC 5869 HKDF cases 1 and 3, RFC 4231 HMAC case 2, GCM test case 1, KEM and signature round trips, frame round trip + replay rejection per mode | none |
| `bin/security_tests` | 80 | 4 handshake configurations × (valid + 4 faults); 5 protection modes × (valid traffic + 10 attacks) | raw socket (sudo) |
| CI veth smoke test | 1 | 500 HMAC frames over veth | runner sudo |

Last local result on the measurement VM: **19/19 unit tests passed, 80/80 security tests passed.** The CI workflow is new in
this version; check the repository's *Actions* tab for its status.

## 15. Results

Cloud VM, medians in µs unless stated. Full tables: [docs/results-analysis.md](docs/results-analysis.md), [results/RESULTS.md](results/RESULTS.md).

**Session establishment (both parties)**

| Configuration | CPU | CPU p99 | TCP over veth | Bytes on the wire |
|---|---|---|---|---|
| ECDH-P256 + ECDSA-P256 | 474.1 | 778.2 | 618.0 | 368 |
| X25519 + Ed25519 | 410.0 | 692.2 | 500.6 | 288 |
| **ML-KEM-768 + ML-DSA-65** | **248.4** | **505.2** | **379.9** | **8,986** |
| Hybrid | 651.8 | 1,207.2 | 818.6 | 9,178 |

**Primitives:** ML-KEM-768 keygen/encaps/decaps 7.0/7.6/9.0 vs ECDH P-256 25.6/134.8/109.4. ML-DSA-65 keygen/sign/verify
23.8/66.5 (p99 273.7)/23.6 vs ECDSA P-256 25.5/21.5/61.8.

**Per-frame protection (trip frame, 183 B → 211 B):** HMAC tag 0.33, GMAC tag 0.18; ML-DSA-65 per frame makes a 3,504 B frame.

**End-to-end transfer time (1 ms period, veth)**

| Run | Frames | Median | P99 | Max | > 3 ms | Within 3 ms |
|---|---|---|---|---|---|---|
| No protection, trip | 15,000 | 30.6 | 289.7 | 6,674.1 | 11 | 99.93 % |
| **HMAC, trip, PQC session** | 15,000 | 38.6 | **134.0** | 2,963.7 | **0** | **100.00 %** |
| **GMAC, trip, PQC session** | 15,000 | 46.9 | **140.9** | 3,847.7 | **3** | **99.98 %** |
| HMAC, SCHED_FIFO | 15,000 | 37.2 | 118.1 | 2,496.0 | 0 | 100.00 % |
| GMAC, CPU load + SCHED_FIFO | 15,000 | 27.7 | 93.8 | 24,275.6 | 26 | 99.83 % |
| ML-DSA-65 per frame, MTU 1500 | 500 | – | – | – | 500 lost | **0.00 %** |
| **All delivered frames, all runs** | **459,000** | | | | **106** | **99.977 %** |

Throughput ceiling (no pacing): 531k frames/s unprotected, 397k HMAC, 406k GMAC, 0 lost. Security: **80/80** tests passed;
every injected attack frame was rejected.

## 16. Analysis

- **PQC is not the slow part on this CPU.** The ML-KEM-768 + ML-DSA-65 handshake used about half the CPU time of ECDH/ECDSA
  P-256. Its cost is **size** (24× more bytes), paid once per session, outside the per-frame budget.
- **Per-frame crypto is negligible.** HMAC/GMAC tags cost well under 1 µs (about 0.03 % of 3 ms) and add 28 B.
- **The deadline is limited by the platform, not cryptography.** p99 is under 5 % of the budget, but 0.023 % of frames
  exceeded 3 ms, protected and unprotected alike; 91 of 106 misses waited in kernel delivery/wake-up, 15 had a thread
  descheduled. SCHED_FIFO removed misses on an idle system but not under load. Hard 3 ms compliance needs a real-time
  platform, which was not tested.
- **Per-frame PQC signatures do not fit GOOSE.** 3.5 KB frames cannot cross a 1500 B link (500/500 lost), so PQC public-key
  operations belong in the control plane.

Details and comparison with related work: [docs/results-analysis.md](docs/results-analysis.md).

## 17. Screenshots

Real captures of the dashboard on the measurement VM ([screenshots/README.md](screenshots/README.md) explains each one).
"Recorded" panels show the published results; "live" panels show one separate live run (3,000 frames, p99 219.5 µs,
2 frames over 3 ms).

| | |
|---|---|
| ![Main dashboard](screenshots/dashboard/01_main_dashboard_recorded.png) Recorded results, system overview | ![Live run](screenshots/dashboard/02_live_measurement_hmac_pqc.png) Live measurement, HMAC + PQC session |
| ![PQC vs classical](screenshots/experiments/03_pqc_vs_classical_benchmarks.png) PQC vs classical | ![Per-frame](screenshots/experiments/04_per_frame_authentication.png) Per-frame authentication |
| ![Deadline](screenshots/analytics/05_deadline_analysis.png) 3 ms deadline analysis | ![Security](screenshots/experiments/06_security_monitoring.png) Security monitoring |
| ![Analytics](screenshots/analytics/07_performance_analytics.png) Performance analytics | ![Research](screenshots/dashboard/08_research_results.png) Research results |

## 18. Sample outputs

Captured on the measurement VM on 2026-12-10 (output trimmed with `...`).

`make test`

```
HKDF-SHA256 RFC 5869 case 1 (salt + info)                    PASS
HKDF-SHA256 RFC 5869 case 3 (no salt, no info)               PASS
HMAC-SHA256 RFC 4231 case 2 (first 128 bits)                 PASS
...
AES-128-GMAC GCM spec test case 1                            PASS
...
ML-DSA-65-per-frame: round trip, replay rejected             PASS
# 19/19 unit tests passed
# 80/80 security tests passed
```

`./bin/goose_e2e --version`

```
goose_e2e built Dec 10 2026 09:03:20, hkdf=rfc5869-hmac, OpenSSL runtime: OpenSSL 3.0.13 30 Jan 2024, liboqs 0.18.0-dev
```

`./bin/bench_crypto 300` (300 iterations; the published tables use 5,000 × 3 trials)

```
# handshake Classical ECDH-P256 + ECDSA-P256         m1=97 m2=168 m3=104 total=369 bytes
# handshake PQC ML-KEM-768 + ML-DSA-65               m1=1216 m2=4429 m3=3341 total=8986 bytes
group,name,n,bytes,min_us,median_us,mean_us,p95_us,p99_us,p999_us,max_us,stddev_us
kex,ECDH-P256 encaps,300,65,126.534,133.908,137.214,154.480,162.136,164.175,164.175,7.690
kex,ML-KEM-768 encaps,300,1088,7.428,7.563,7.799,8.407,9.607,27.024,27.024,1.189
sig,ECDSA-P256 sign,300,72,21.005,21.448,22.169,23.647,36.967,42.440,42.440,2.629
sig,ML-DSA-65 sign,300,3309,33.285,64.049,81.185,178.073,252.841,345.512,345.512,49.676
...
```

(ECDSA signatures are DER-encoded and vary in length by a byte or two, so the classical handshake is 368 or 369 bytes.)

`sudo ATTACK_EVERY=100 ./bin/goose_e2e veth0 veth1 1 0 2000 1000` (stderr summary of one run, line-wrapped)

```
SUMMARY {"mode":"HMAC-SHA256-128","dataset":"trip (3 values)","handshake":"ML-KEM-768+ML-DSA-65","handshake_cpu_us":325.8,
"handshake_bytes":8986,"frame_bytes":211,"period_us":1000,"sent":2000,"received":2000,"lost":0,"deadline_ms":3,
"deadline_misses":0,"compliance_pct":100.0000,"max_us":1184.2,"p95_us":89.4,"p99_us":150.4,"median_us":36.4, ...
"attacks_injected":{"replay":20,"tamper":20,"wrong_session":20,"unauthenticated":20},
"rejected":{"malformed":20,"bad_tag":20,"replay":20,"wrong_session":20},"duplicates_accepted":0}
```

## 19. Security considerations

- Research prototype: not audited, not certified, **not for protecting real equipment**.
- No secrets are stored in the repository; all key material is generated at run time.
- `live_server.py` runs measurements as root via an unauthenticated local endpoint and binds to `127.0.0.1` by default.
- Missing for production: PKI/certificates, multicast group keying (IEC 62351-9), key rollover, publisher-restart handling,
  byte-exact IEC 62351-6 encoding.

See [SECURITY.md](SECURITY.md) for reporting and the full list.

## 20. Limitations

- One cloud VM; simulated Ethernet (veth), no physical switch, PHY or IED hardware.
- x86 server CPU with AES-NI/SHA-NI/AVX2; embedded IED CPUs not measured.
- Non-RT kernel; 0.023 % of frames missed 3 ms.
- Pairwise handshake only; trailer not byte-exact IEC 62351-6.
- 3 trials; no long soak test. Two of three reference papers assessed from abstracts only.

Full list: [docs/limitations.md](docs/limitations.md).

## 21. Future work

Physical testbed with PTP and IED-class ARM boards; PREEMPT_RT with isolated cores; PQC-authenticated group key distribution
(IEC 62351-9); ML-KEM-512 / ML-DSA-44 / FN-DSA (FALCON); byte-exact IEC 62351-6 and IED interoperability; Sampled Values and
R-GOOSE; formal verification of the handshake. See [docs/future-enhancements.md](docs/future-enhancements.md).

## 22. Documentation

| Document | Content |
|---|---|
| [docs/project-overview.md](docs/project-overview.md) | Question, scope, headline findings |
| [docs/system-architecture.md](docs/system-architecture.md) | Planes, wire format, components, deployment |
| [docs/methodology.md](docs/methodology.md) | Experiments, variants, metrics, attack model |
| [docs/implementation.md](docs/implementation.md) | Modules, APIs, binaries, scripts, dashboard |
| [docs/experimental-setup.md](docs/experimental-setup.md) | Machine, network, sample sizes, reproduction |
| [docs/results-analysis.md](docs/results-analysis.md) | All result tables and interpretation |
| [docs/limitations.md](docs/limitations.md) | What the results do not show |
| [docs/future-enhancements.md](docs/future-enhancements.md) | Next steps |
| [docs/REPORT.md](docs/REPORT.md) | Complete research report (literature review included) |
| [results/RESULTS.md](results/RESULTS.md) | Every measured table |

## 23. References

1. M. Gstür, M. Ramadan, V. Hagenmeyer, "Quantum-Resistant Crypto-Agile Inline Authentication and Encryption Framework for IEC 61850 Digital Substations," ACM Sustainability Week Companion '26, 2026. https://publikationen.bibliothek.kit.edu/1000194715/183997169
2. M. Rodríguez, J. Lázaro, U. Bidarte, J. Jiménez, A. Astarloa, "A Fixed-Latency Architecture to Secure GOOSE and Sampled Value Messages in Substation Systems," IEEE Access, vol. 9, pp. 51646–51658, 2021. https://doi.org/10.1109/ACCESS.2021.3069088
3. S. M. S. Hussain, M. A. Aftab, M. Zaery, S. M. Amrr, C. Konstantinou, M. A. Abido, "FALCON based Quantum Attack Secure Digital Signature Scheme for IEC 61850 GOOSE Messages," IEEE IAS Annual Meeting, 2024. https://doi.org/10.1109/IAS55788.2024.11023830
4. NIST FIPS 203, *Module-Lattice-Based Key-Encapsulation Mechanism Standard*, 2024.
5. NIST FIPS 204, *Module-Lattice-Based Digital Signature Standard*, 2024.
6. IEC 62351-6:2020; IEC 62351-9; IEC 61850-5.
7. H. Krawczyk, P. Eronen, RFC 5869, *HMAC-based Extract-and-Expand Key Derivation Function (HKDF)*, 2010.
8. Open Quantum Safe, liboqs. https://github.com/open-quantum-safe/liboqs
9. MZ Automation, libiec61850. https://github.com/mz-automation/libiec61850

## 24. Citation

If you use this work, please cite it using [CITATION.cff](CITATION.cff) (GitHub shows a "Cite this repository" button).

## 25. License

This project is licensed under the **GNU General Public License v3.0** ([LICENSE](LICENSE)). GPL-3.0 was chosen because the
prototype statically links and patches libiec61850, which is GPLv3.

Third-party components keep their own licenses: libiec61850 (GPLv3, statically linked and patched by this project),
liboqs (MIT), OpenSSL 3 (Apache-2.0).

## 26. Author

**Arockia Joshwa V**, GitHub [Arockia007-create](https://github.com/Arockia007-create)

Contributions are welcome; see [CONTRIBUTING.md](CONTRIBUTING.md).
