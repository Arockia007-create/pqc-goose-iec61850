<p align="center">
  <img src="assets/banner.svg" alt="Post-Quantum Cryptography for Secure IEC 61850 GOOSE" width="100%">
</p>

<h1 align="center">Performance Evaluation of Post-Quantum Cryptography for Secure IEC 61850 GOOSE Communication in Smart Grids</h1>

<p align="center">
  <a href=".github/workflows/ci.yml"><img alt="CI: build and test" src="https://img.shields.io/badge/CI-build%20%2B%20tests-2ea44f?logo=githubactions&logoColor=white"></a>
  <img alt="Tests" src="https://img.shields.io/badge/tests-19%20unit%20%7C%2080%20security-2ea44f">
  <a href="LICENSE"><img alt="License: GPL-3.0" src="https://img.shields.io/badge/license-GPL--3.0-blue"></a>
  <img alt="Status" src="https://img.shields.io/badge/status-research%20prototype-orange">
</p>

A C prototype that protects IEC 61850 GOOSE messages with a **post-quantum session** (ML-KEM-768 + ML-DSA-65) and
**symmetric per-frame authentication** (HMAC-SHA256 / AES-GMAC), and measures what that costs against classical
cryptography and the **3 ms** type 1A trip deadline.

> **Honesty statement.** Every number in this repository was measured with this code on **one cloud VM**
> (Intel Xeon 2.3 GHz, 4 vCPU, Ubuntu 24.04) over a **Linux veth pair (simulated Ethernet)**, not on a physical substation
> network. The 3 ms deadline was **not** met for 100 % of frames: 106 of 459,000 frames (0.023 %) exceeded it, all
> attributed to OS or hypervisor scheduling. Raw data: [`results/raw/`](results/raw/).

---

## Table of contents

| Understand | Build and run | Evidence | Reference |
|---|---|---|---|
| [1. Overview](#1-project-overview) | [12. Installation](#12-installation) | [15. Screenshots](#15-screenshots) | [21. Project structure](#21-project-structure) |
| [2. Problem statement](#2-problem-statement) | [13. Configuration](#13-configuration) | [16. Results](#16-experimental-results-and-performance-evaluation) | [22. Documentation](#22-documentation) |
| [3. Motivation and background](#3-motivation-and-research-background) | [14. Execution](#14-execution) | [17. Baseline comparison](#17-comparison-with-baseline-approaches) | [23. References](#23-references-and-research-resources) |
| [4. Objectives](#4-research-objectives) | | [18. Security considerations](#18-security-considerations) | [24. Citation](#24-citation) |
| [5. Research gap](#5-research-gap) | | [19. Limitations](#19-limitations) | [25. Author](#25-author) |
| [6. Proposed solution](#6-proposed-solution) | | [20. Future enhancements](#20-future-enhancements) | [26. License](#26-license) |
| [7. Contributions and novelty](#7-key-contributions-and-novelty) | | | |
| [8. Features and status](#8-system-features-and-implementation-status) | | | |
| [9. Technology stack](#9-technology-stack) | | | |
| [10. Architecture](#10-system-architecture) | | | |
| [11. Methodology, workflow and algorithms](#11-methodology-workflow-and-algorithms) | | | |

---

## 1. Project overview

| Question | Short answer |
|---|---|
| What does it solve? | It replaces the quantum-vulnerable public-key part of GOOSE security (key agreement and device authentication) with ML-KEM-768 and ML-DSA-65, while keeping the per-frame work symmetric and fast. |
| Why does it matter? | Protection trips must arrive within 3 ms, substation equipment lives for decades, and PQC objects are large; nobody wants to trade a quantum risk for a missed trip. |
| How does it work? | A 3-message authenticated handshake sets up a session key once; every GOOSE frame then carries a 28-byte trailer with a counter and a 128-bit HMAC or GMAC tag. |
| What was measured? | Primitive and handshake cost (CPU, wall clock, bytes), per-frame cost on real libiec61850 frames, one-way transfer time over a veth link with attacks injected, and 80 security tests. |
| Main result | PQC session set-up took 248 µs CPU vs 474 µs for ECDH/ECDSA P-256 but 8,986 vs 368 bytes; per-frame tags cost under 1 µs; HMAC trip frames reached p99 134 µs; 0.023 % of all frames missed 3 ms because of the platform, not cryptography. |

## 2. Problem statement

GOOSE carries protection trips between substation devices as layer-2 multicast, and type 1A trip messages must arrive within
**3 ms** (IEC 61850-5). IEC 62351-6 authenticates each frame with HMAC or GMAC, but the keys behind those tags are agreed with
classical public-key cryptography (ECDH, ECDSA/RSA via IEC 62351-9), which a cryptographically relevant quantum computer
would break.

> Can quantum-resistant session establishment (ML-KEM-768 + ML-DSA-65), combined with lightweight symmetric per-frame
> authentication, protect GOOSE without violating the 3 ms deadline? And what does it cost compared with classical cryptography?

## 3. Motivation and research background

- **Standards are ready.** NIST published ML-KEM (FIPS 203) and ML-DSA (FIPS 204) in 2024. Utilities need evidence of their
  cost in protection-class traffic before adopting them.
- **Long-lived assets.** Substation equipment stays in service for decades; keys agreed today face "harvest now, forge later" risk.
- **Size clashes with GOOSE.** An ML-DSA-65 signature is 3,309 bytes, and GOOSE frames are single, unfragmented Ethernet frames.
- **Existing work.** IEC 62351-6 already separates a key-management control plane from symmetric per-frame tags. Recent
  PQC-for-GOOSE studies either sign every frame (Hussain et al., FALCON, 2024) or report round-trip times on one testbed
  (Gstür et al., KIT, 2026). A one-way, stage-separated measurement is useful complementary evidence.

Full literature review: [docs/research/REPORT.md §4](docs/research/REPORT.md#4-literature-review).

## 4. Research objectives

1. Implement a mutually authenticated session with **ML-KEM-768 + ML-DSA-65**, and the same protocol with ECDH/ECDSA P-256,
   X25519/Ed25519 and hybrids, for a like-for-like comparison.
2. Protect real libiec61850 GOOSE frames with **HMAC-SHA256-128** or **AES-128-GMAC** plus a replay counter.
3. Measure **crypto time separately from network time**: primitives, handshakes (CPU, wall clock, bytes), per-frame cost,
   and one-way end-to-end transfer time.
4. Evaluate the **3 ms deadline** with p95/p99/max, jitter and per-miss attribution, without hiding misses.
5. Verify rejection of tampering, replay, wrong-session and impostor attacks.
6. Present the results in a **React + Recharts dashboard**, figures and a research report.

## 5. Research gap

Checked against Gstür et al. (KIT, 2026, read in full), Rodríguez et al. (IEEE Access, 2021) and Hussain et al. (IEEE IAS, 2024);
the two IEEE papers were only available as abstracts.

| Aspect | Status in accessible literature | This project |
|---|---|---|
| Cost of PQC **key establishment** for a GOOSE session | Not quantified in the text we could read | CPU, wall clock over TCP, bytes |
| One-way, stage-separated transfer time | KIT reports round-trip time | Publisher / network / subscriber split on one clock |
| Attribution of deadline misses | Not reported | Each miss assigned to a stage |
| Per-frame PQC signatures vs MTU | KIT: 0 % of ML-DSA-65 frames within 6 ms RTT | Shown not to fit a 1500 B link at all |

The control/data-plane split and per-frame HMAC/GMAC are **not** novel; they are IEC 62351-6/-9 design. Full assessment:
[docs/research/REPORT.md §5](docs/research/REPORT.md#5-research-gap).

## 6. Proposed solution

Keep every public-key operation in a **control plane** that runs once per session, and keep the **data plane**, which runs
on every frame inside the 3 ms budget, purely symmetric.

| Plane | When | What happens | Cost measured |
|---|---|---|---|
| Control | once per session | SIGMA-style handshake: ML-KEM-768 key encapsulation, ML-DSA-65 signatures over the transcript, HKDF-SHA256 key derivation, HMAC key confirmation | 248 µs CPU, 8,986 bytes |
| Data | every GOOSE frame | 28-byte trailer: algorithm, key id, tag length, 64-bit sequence counter, 128-bit HMAC-SHA256 or AES-GMAC tag | 0.18–0.33 µs per tag (trip frame), +28 bytes |
| Receive | every GOOSE frame | structure → key id → tag (constant time) → replay counter → libiec61850 parse | 0.36–0.52 µs incl. parsing |

## 7. Key contributions and novelty

The novelty lies in the **combination and the measurement method**, not in any single mechanism:

1. An open, reproducible C prototype integrating libiec61850, liboqs and OpenSSL with PQC, classical and hybrid sessions
   and IEC 62351-6-style frame protection, verified by 80 security tests and 19 known-answer/unit tests.
2. A side-by-side cost of ML-KEM-768 + ML-DSA-65 vs ECDH/ECDSA P-256 for GOOSE session establishment (CPU, wall clock, bytes).
3. One-way GOOSE transfer-time distributions split by stage, with every 3 ms miss attributed.
4. Measured evidence that per-frame ML-DSA-65 cannot be carried in a standard GOOSE frame.

## 8. System features and implementation status

| Feature | Status | Where / evidence |
|---|---|---|
| ML-KEM-768, ECDH P-256, X25519, hybrid X25519+ML-KEM-768 key establishment | Implemented | `backend/crypto/crypto.c`; unit tests |
| ML-DSA-65, ECDSA P-256, Ed25519, hybrid signatures | Implemented | `backend/crypto/crypto.c`; unit tests |
| Mutually authenticated 3-message handshake with key confirmation | Implemented | `backend/crypto/handshake.c`; 20 handshake security tests |
| Handshake over TCP across a network namespace | Implemented | `backend/benchmarking/handshake_net.c` |
| HMAC-SHA256-128 and AES-128-GMAC per-frame tags with 64-bit replay counter | Implemented | `backend/security/secure_goose.c`; 60 frame security tests |
| Per-frame Ed25519 / ECDSA / ML-DSA-65 signatures | Implemented as a comparison baseline | `secure_goose.c` modes 3–5 |
| Real GOOSE encoding and parsing (libiec61850) | Implemented (small patch adds `GoosePublisher_encode`) | `patches/` |
| On-the-wire attack injection (replay, tamper, wrong session, unauthenticated) | Implemented | `goose_e2e` `ATTACK_EVERY` |
| Experiments A–E, 3 trials, aggregation to CSV/JSON | Implemented | `scripts/run_all.sh`, `scripts/aggregate.py` |
| Dashboard with recorded and live modes, JSON/CSV export | Implemented | `frontend/`, `scripts/live_server.py` |
| Result figures generated from measured data | Implemented | `scripts/make_figures.py` |
| Unit tests, security tests, CI | Implemented | `make test`, `.github/workflows/ci.yml` |
| IEC 62351-6 security extension | **Partial**: same structure (trailer after APDU, length in Reserved1), not byte-exact | `secure_goose.h` |
| Live dashboard runs | **Partial**: modes 0–4 only, needs root, no authentication | `live_server.py` |
| Multicast group keying (IEC 62351-9 GDOI), key rollover, PKI | **Planned** | [future work](docs/research/future-enhancements.md) |
| Physical testbed, PREEMPT_RT, IED-class CPUs | **Planned** | [future work](docs/research/future-enhancements.md) |
| R-GOOSE, Sampled Values | **Planned** | [future work](docs/research/future-enhancements.md) |

## 9. Technology stack

| Layer | Technology |
|---|---|
| Language | <img alt="C" src="https://img.shields.io/badge/C11-A8B9CC?logo=c&logoColor=black"> <img alt="Python" src="https://img.shields.io/badge/Python%203-3776AB?logo=python&logoColor=white"> <img alt="JavaScript" src="https://img.shields.io/badge/JavaScript-F7DF1E?logo=javascript&logoColor=black"> |
| Post-quantum crypto | <img alt="liboqs" src="https://img.shields.io/badge/liboqs-0.18.0--dev%20(e4d6d6c)-6f42c1"> ML-KEM-768, ML-DSA-65 |
| Classical and symmetric crypto | <img alt="OpenSSL" src="https://img.shields.io/badge/OpenSSL-3.0%20%7C%203.5-721412?logo=openssl&logoColor=white"> ECDH P-256, X25519, ECDSA P-256, Ed25519, HMAC-SHA256, AES-GCM; HKDF per RFC 5869 |
| GOOSE stack | <img alt="libiec61850" src="https://img.shields.io/badge/libiec61850-1.6.2%20(6e265c5)-0a7bbb"> + `GoosePublisher_encode` patch |
| Platform and network | <img alt="Linux" src="https://img.shields.io/badge/Linux-FCC624?logo=linux&logoColor=black"> <img alt="Ubuntu" src="https://img.shields.io/badge/Ubuntu%2024.04-E95420?logo=ubuntu&logoColor=white"> `AF_PACKET`, veth, network namespaces, TCP |
| Build | <img alt="Make" src="https://img.shields.io/badge/GNU%20Make-427819?logo=gnu&logoColor=white"> <img alt="CMake" src="https://img.shields.io/badge/CMake-064F8C?logo=cmake&logoColor=white"> gcc 13 |
| Dashboard | <img alt="React" src="https://img.shields.io/badge/React%2019-20232A?logo=react&logoColor=61DAFB"> <img alt="Vite" src="https://img.shields.io/badge/Vite%208-646CFF?logo=vite&logoColor=white"> <img alt="Recharts" src="https://img.shields.io/badge/Recharts%203-22b5bf"> |
| Analysis and figures | <img alt="matplotlib" src="https://img.shields.io/badge/matplotlib-11557c"> Python `csv`, `json` |
| CI | <img alt="GitHub Actions" src="https://img.shields.io/badge/GitHub%20Actions-2088FF?logo=githubactions&logoColor=white"> ubuntu-24.04 |

There is no database: all data are CSV and JSON files under `results/`.

## 10. System architecture

![High-level system architecture](docs/architecture/img/system-architecture.png)

The control plane runs once per session and hands a session key to both sides; the data plane protects and verifies
every frame; the evaluation layer turns per-frame timestamps into results and the dashboard.

| Diagram | Shows |
|---|---|
| [Component architecture](docs/architecture/component-architecture.md) | Libraries, core modules, binaries and tooling, and how they depend on each other |
| [Data flow](docs/architecture/data-flow.md) | One frame from value change to callback, every rejection path, where timestamps are taken |
| [System workflow](docs/architecture/workflow.md) | Build → verify → measure → analyse → present |
| [Sequence diagrams](docs/architecture/sequence-diagram.md) | Handshake messages and one experiment run |
| [Deployment](docs/architecture/deployment.md) | Evaluated single-host set-up vs the (not evaluated) substation target |

<details>
<summary>Component architecture</summary>

![Component architecture](docs/architecture/img/component-architecture.png)
</details>

<details>
<summary>Data flow of one GOOSE frame</summary>

![Data flow](docs/architecture/img/data-flow.png)
</details>

<details>
<summary>Handshake sequence</summary>

![Handshake sequence](docs/architecture/img/sequence-handshake.png)
</details>

<details>
<summary>Deployment</summary>

![Deployment](docs/architecture/img/deployment.png)
</details>

## 11. Methodology, workflow and algorithms

### Methodology

| Experiment | Measures | Binary |
|---|---|---|
| A | KEM / key agreement primitives | `bench_crypto` |
| B | Signature primitives | `bench_crypto` |
| A+B | Full handshake: in-process CPU, TCP across a veth + netns link, bytes | `bench_crypto`, `handshake_net` |
| C | Per-frame tag/verify cost on libiec61850 frames, 3 data-set sizes | `bench_mac` |
| D | One-way transfer time at a 1 ms period with attack injection; variants: baseline, SCHED_FIFO, CPU load, both, classical session, max rate, MTU 1500 and 9000 | `goose_e2e` |
| E | 80 security tests | `security_tests` |

Publisher and subscriber are threads of one process pinned to CPU 1 and CPU 2 and timestamped with `CLOCK_MONOTONIC`, so
one-way times need no clock synchronisation. Every benchmark runs in 3 trials. Details:
[methodology](docs/methodology/methodology.md), [experimental set-up](docs/methodology/experimental-setup.md).

### End-to-end execution workflow

![System workflow](docs/architecture/img/workflow.png)

1. `./scripts/build_deps.sh` clones liboqs and libiec61850 at pinned commits, applies the patch, installs them into `./deps` and runs `make`.
2. `make test` runs 19 known-answer/unit tests and 80 security tests.
3. `sudo ./scripts/setup_net.sh` creates the veth links and the `pqcsub` namespace.
4. `sudo ./scripts/run_all.sh` runs experiments A–E (3 trials, about 10 minutes) and calls `aggregate.py`, producing `results/`.
5. `python3 scripts/make_figures.py` draws the figures; `npm run build` + `live_server.py` serve the dashboard.

### Important algorithms

| Algorithm | Role here | Why |
|---|---|---|
| **ML-KEM-768** (FIPS 203) | Ephemeral key encapsulation in handshake message 1/2 | Quantum-resistant key agreement; NIST category 3 |
| **ML-DSA-65** (FIPS 204) | Signs the transcript hash in messages 2 and 3 | Quantum-resistant device authentication |
| **HKDF-SHA256** (RFC 5869) | `K = HKDF(ss, salt = SHA-256(m1‖m2), "IEC61850 GOOSE group key")`, then frame keys from K | Binds the key to the transcript; separates MAC key and GMAC salt |
| **HMAC** key confirmation | `fin_A = HMAC(K, "finished" ‖ SHA-256(m1‖m2))` | Proves both sides derived the same K |
| **HMAC-SHA256-128** | Per-frame tag over the frame minus 802.1Q | IEC 62351-6 mechanism; 128-bit tags are adequate against Grover |
| **AES-128-GMAC** | Alternative per-frame tag, IV = salt(4) ‖ secSeq(8) | Faster with AES-NI; IV never repeats under one key |
| **64-bit replay window** | Accept only `secSeq` > last accepted, after tag verification | Blocks replay and reordering without letting forgeries advance it |
| ECDH P-256, X25519, ECDSA P-256, Ed25519 | Classical baselines through the same protocol code | Like-for-like comparison |

```
A -> B : m1 = epk_A || nonce_A
B -> A : m2 = ct_B || nonce_B,  sig_B = Sign(sk_B, H(m1||m2||"B"))
A -> B : m3 = sig_A = Sign(sk_A, H(m1||m2||"A")) || fin_A = HMAC(K, "finished" || H(m1||m2))
frame  : [Eth | 802.1Q | 0x88B8 | APPID | Len | Res1=|trailer| | Res2 | APDU | alg | keyId | tagLen | secSeq(8) | tag(16)]
```

Full description: [docs/technical-documentation/algorithms.md](docs/technical-documentation/algorithms.md).

## 12. Installation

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

### Other Linux distributions (published results: Ubuntu 24.04; OpenSSL 3.5 compatibility checked with a source build)

```bash
sudo apt-get install -y build-essential cmake ninja-build git libssl-dev iproute2 python3
./scripts/build_deps.sh      # fetches liboqs e4d6d6c and libiec61850 6e265c5, applies patches/, installs to ./deps, runs make
```

## 13. Configuration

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

## 14. Execution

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

### Testing

```bash
make test        # 19 unit tests (no privileges) + 80 security tests (raw socket, sudo)
```

Last local result: **19/19 unit tests passed, 80/80 security tests passed.** CI on GitHub runs the same suites plus a
500-frame veth smoke test; it passed on its first run. Details: [docs/technical-documentation/testing.md](docs/technical-documentation/testing.md).

### Sample outputs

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

## 15. Screenshots

Real captures of the running dashboard on the measurement VM (headless Chrome, all 1806 px wide). Panels marked
*RECORDED* show the published results; panels marked *LIVE* show one separate live run. Capture details:
[docs/screenshots/README.md](docs/screenshots/README.md).

![Main dashboard with recorded results](docs/screenshots/dashboard/01_main_dashboard_recorded.png)

**Main dashboard (recorded results).** Configuration bar, system overview of publisher, subscriber, session and data plane,
and GOOSE monitoring for the recorded HMAC + ML-KEM/ML-DSA trip run.

![Live measurement](docs/screenshots/dashboard/02_live_measurement_hmac_pqc.png)

**Live measurement.** After *Run live measurement* the badges switch to *LIVE · MEASURED NOW*. This run: 3,000 frames,
0 lost, 120 of 120 injected attack frames rejected, p99 219.5 µs. The per-frame trace shows the scheduling spikes that cause misses.

![PQC vs classical](docs/screenshots/experiments/03_pqc_vs_classical_benchmarks.png)

**PQC vs classical.** Primitive timings, handshake CPU and wall-clock time, and bytes on the wire for all four session configurations.

![Per-frame authentication](docs/screenshots/experiments/04_per_frame_authentication.png)

**Per-frame authentication.** Tag and verify cost and frame size for each protection mode and data set.

![3 ms deadline analysis](docs/screenshots/analytics/05_deadline_analysis.png)

**3 ms deadline analysis (recorded).** Percentiles, latency budget split by stage, miss attribution across all runs, tail
latency under scheduling variants, and the table of every end-to-end run.

![Security monitoring](docs/screenshots/experiments/06_security_monitoring.png)

**Security monitoring.** Rejections by reason during the run and the 80 security test results.

![Performance analytics](docs/screenshots/analytics/07_performance_analytics.png)

**Performance analytics.** Jitter, CPU per frame, memory, transfer-time histogram and back-to-back throughput.

![Research results](docs/screenshots/dashboard/08_research_results.png)

**Research results.** The dashboard's summary of findings, each tied to the measured values.

## 16. Experimental results and performance evaluation

Environment: cloud VM, Intel Xeon 2.3 GHz, 4 vCPU, 15.7 GB, Ubuntu 24.04.5, kernel 6.18 (non-RT), gcc 13.3, OpenSSL 3.0.13,
liboqs `e4d6d6c`, libiec61850 `6e265c5`; GOOSE over veth (simulated Ethernet). Metrics: median, p95, p99, max, jitter,
deadline compliance (lost frames count as misses), bytes, CPU per frame. Medians in µs unless stated.
Full tables: [docs/research/results-analysis.md](docs/research/results-analysis.md) and [results/RESULTS.md](results/RESULTS.md).
Figures are drawn from `results/` by [`scripts/make_figures.py`](scripts/make_figures.py).

![Handshake cost](docs/research/figures/handshake_cost.png)

| Session configuration | CPU (both parties) | CPU p99 | TCP over veth | Bytes on the wire |
|---|---|---|---|---|
| ECDH-P256 + ECDSA-P256 | 474.1 | 778.2 | 618.0 | 368 |
| X25519 + Ed25519 | 410.0 | 692.2 | 500.6 | 288 |
| **ML-KEM-768 + ML-DSA-65** | **248.4** | **505.2** | **379.9** | **8,986** |
| Hybrid | 651.8 | 1,207.2 | 818.6 | 9,178 |

Primitives: ML-KEM-768 keygen/encaps/decaps 7.0 / 7.6 / 9.0 vs ECDH P-256 25.6 / 134.8 / 109.4.
ML-DSA-65 keygen/sign/verify 23.8 / 66.5 (p99 273.7) / 23.6 vs ECDSA P-256 25.5 / 21.5 / 61.8.

![Per-frame cost](docs/research/figures/per_frame_cost.png)

![End-to-end p99 and max](docs/research/figures/e2e_p99_max.png)

| End-to-end run (1 ms period) | Frames | Median | P99 | Max | > 3 ms | Within 3 ms |
|---|---|---|---|---|---|---|
| No protection, trip | 15,000 | 30.6 | 289.7 | 6,674.1 | 11 | 99.93 % |
| **HMAC, trip, PQC session** | 15,000 | 38.6 | **134.0** | 2,963.7 | **0** | **100.00 %** |
| **GMAC, trip, PQC session** | 15,000 | 46.9 | **140.9** | 3,847.7 | **3** | **99.98 %** |
| HMAC, SCHED_FIFO | 15,000 | 37.2 | 118.1 | 2,496.0 | 0 | 100.00 % |
| GMAC, CPU load + SCHED_FIFO | 15,000 | 27.7 | 93.8 | 24,275.6 | 26 | 99.83 % |
| ML-DSA-65 per frame, MTU 1500 | 500 | – | – | – | 500 lost | **0.00 %** |
| **All delivered frames, all runs** | **459,000** | | | | **106** | **99.977 %** |

![Transfer-time tail](docs/research/figures/transfer_time_ccdf.png)

**Observations.**
- **PQC is not the slow part on this CPU.** The ML-KEM-768 + ML-DSA-65 handshake used about half the CPU time of
  ECDH/ECDSA P-256. Its cost is size (24× more bytes), paid once per session, outside the per-frame budget.
- **Per-frame crypto is negligible.** HMAC/GMAC cost under 1 µs per frame (about 0.03 % of 3 ms) and add 28 B.
- **The deadline is limited by the platform.** p99 is under 5 % of the budget, but 0.023 % of frames exceeded 3 ms,
  protected and unprotected alike; 91 of 106 misses waited in kernel delivery or wake-up, 15 had a thread descheduled.
  SCHED_FIFO removed misses on an idle system (0 of 30,000) but not under load.
- **Per-frame PQC signatures do not fit GOOSE.** 3.5 KB frames cannot cross a 1500-byte link (500/500 lost).
- **Security.** 80/80 tests passed; every attack frame injected on the wire was rejected with the expected reason.

**Reproducibility.** `./scripts/build_deps.sh && sudo ./scripts/setup_net.sh && sudo ./scripts/run_all.sh` regenerates
every table on your machine; `results/raw/environment.json` records the platform. Expect different absolute numbers on
other hardware.

## 17. Comparison with baseline approaches

All baselines were run with the same code, on the same machine, in the same session.

| Baseline | Compared against | Outcome on this platform |
|---|---|---|
| Classical session (ECDH + ECDSA P-256) | PQC session (ML-KEM-768 + ML-DSA-65) | PQC 1.9× less CPU, 24× more bytes; identical per-frame latency (data plane unchanged) |
| Classical session (X25519 + Ed25519) | PQC session | PQC 1.7× less CPU, 31× more bytes |
| Hybrid (X25519+ML-KEM-768, Ed25519+ML-DSA-65) | PQC session | Hybrid 2.6× more CPU, 9,178 bytes; p99 1.2 ms, still once per session |
| No frame protection | HMAC / GMAC | +28 B per frame, under 1 µs CPU; tail dominated by scheduling in both |
| Per-frame ECDSA / Ed25519 signatures | HMAC / GMAC | 84–125 µs CPU per frame; ECDSA run p99 319 µs |
| Per-frame ML-DSA-65 signatures | HMAC / GMAC | Cannot be sent on a 1500-byte link; on MTU 9000, p99 440 µs |

Related literature (different platforms, so not numerically comparable): KIT 2026 reports mean RTTs of 1.99 ms (HMAC)
and 8.25 ms (ML-DSA-65 per frame) on Raspberry Pi 5 with a switch. See [docs/research/results-analysis.md](docs/research/results-analysis.md#comparison-with-related-work).

## 18. Security considerations

- Research prototype: not audited, not certified, **not for protecting real equipment**.
- Adversary in scope: on-path injection, modification, truncation and replay of frames, and tampering or impersonation
  during the handshake. Out of scope: compromised IEDs, denial of service, side channels.
- No secrets are stored in the repository; all key material is generated at run time.
- `live_server.py` runs measurements as root via an unauthenticated endpoint and binds to `127.0.0.1` by default.
- Missing for production: PKI, multicast group keying (IEC 62351-9), key rollover, publisher-restart handling,
  byte-exact IEC 62351-6 encoding.

Threat model and controls: [docs/technical-documentation/security.md](docs/technical-documentation/security.md).
Reporting: [SECURITY.md](SECURITY.md).

## 19. Limitations

- One cloud VM; simulated Ethernet (veth), no physical switch, PHY or IED hardware.
- x86 server CPU with AES-NI/SHA-NI/AVX2; embedded IED CPUs not measured.
- Non-RT kernel; 0.023 % of frames missed 3 ms.
- Pairwise handshake only; trailer not byte-exact IEC 62351-6.
- 3 trials; no long soak test; two of three reference papers assessed from abstracts only.

Full list: [docs/research/limitations.md](docs/research/limitations.md).

## 20. Future enhancements

Physical testbed with PTP and IED-class ARM boards; PREEMPT_RT with isolated cores; PQC-authenticated group key distribution
(IEC 62351-9); ML-KEM-512 / ML-DSA-44 / FN-DSA (FALCON); byte-exact IEC 62351-6 and IED interoperability; Sampled Values and
R-GOOSE; formal verification of the handshake; fuzzing of the frame parser.
See [docs/research/future-enhancements.md](docs/research/future-enhancements.md).

## 21. Project structure

```
pqc-goose-iec61850/
├── backend/                         C source tree (name kept; Makefile, scripts and CI depend on it)
│   ├── common.h                     timing (CLOCK_MONOTONIC) and statistics
│   ├── crypto/                      crypto.[ch] KEM/SIG/MAC/HKDF wrappers, handshake.[ch] control plane
│   ├── security/                    secure_goose.[ch] trailer, tag, replay window
│   ├── communication/               goose_util.h libiec61850 publisher/subscriber, data sets
│   ├── benchmarking/                bench_crypto.c, handshake_net.c, bench_mac.c, goose_e2e.c
│   └── tests/                       unit_tests.c (19), security_tests.c (80)
├── patches/                         libiec61850-goose-encode.patch
├── scripts/                         build_deps.sh, setup_net.sh, run_all.sh, aggregate.py, capture_env.py,
│                                    live_server.py, make_figures.py
├── frontend/                        React + Recharts dashboard (package.json, src/App.jsx, components/, services/)
├── results/                         raw/ (all output), csv/ (per experiment), results.json, RESULTS.md
├── docs/
│   ├── README.md                    documentation index
│   ├── architecture/                6 pages, diagrams/ (Mermaid sources), img/ (rendered PNGs)
│   ├── research/                    REPORT.md, overview, results analysis, limitations, future work, figures/
│   ├── methodology/                 methodology, experimental set-up
│   ├── technical-documentation/     implementation, algorithms, API, configuration and deployment, testing, security
│   └── screenshots/                 dashboard/, experiments/, analytics/ (real captures)
├── assets/banner.svg
├── .github/workflows/ci.yml         build + tests + veth smoke test
├── Makefile                         make, make test, make clean
├── LICENSE (GPL-3.0)  CITATION.cff  CHANGELOG.md  CONTRIBUTING.md  SECURITY.md
└── README.md
```

## 22. Documentation

Start at [docs/README.md](docs/README.md). Most-used pages:

| Document | Content |
|---|---|
| [docs/research/REPORT.md](docs/research/REPORT.md) | Complete research report with literature review |
| [docs/research/results-analysis.md](docs/research/results-analysis.md) | All result tables, figures, interpretation |
| [docs/architecture/README.md](docs/architecture/README.md) | All architecture diagrams |
| [docs/technical-documentation/implementation.md](docs/technical-documentation/implementation.md) | Modules, functions, binaries, scripts |
| [docs/technical-documentation/algorithms.md](docs/technical-documentation/algorithms.md) | Algorithms and exactly how they are used |
| [docs/technical-documentation/api.md](docs/technical-documentation/api.md) | Live backend HTTP API |
| [docs/methodology/experimental-setup.md](docs/methodology/experimental-setup.md) | Machine, network, sample sizes, reproduction |

## 23. References and research resources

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

## 25. Author

**Arockia Joshwa V**, GitHub [Arockia007-create](https://github.com/Arockia007-create)

Contributions are welcome; see [CONTRIBUTING.md](CONTRIBUTING.md).

## 26. License

This project is licensed under the **GNU General Public License v3.0** ([LICENSE](LICENSE)), chosen because the prototype
statically links and patches libiec61850, which is GPLv3. Third-party components keep their own licenses: libiec61850
(GPLv3), liboqs (MIT), OpenSSL 3 (Apache-2.0).
