# Results and analysis

Machine: the cloud VM in [experimental-setup.md](../methodology/experimental-setup.md). All times in µs, medians unless stated.
Figures in `figures/` are generated from these files by `python3 scripts/make_figures.py`; nothing is typed in by hand.
Sources: `results/csv/*.csv` (per experiment), `results/RESULTS.md` (every table), `results/raw/` (raw output).
The link is a veth pair (simulated Ethernet), not a physical network.

## Experiment A: key establishment

| Algorithm | keygen | encaps | decaps | sum | public key (B) | ciphertext (B) |
|---|---|---|---|---|---|---|
| ECDH P-256 | 25.6 | 134.8 | 109.4 | 269.8 | 65 | 65 |
| X25519 | 33.8 | 66.7 | 32.8 | 133.4 | 32 | 32 |
| **ML-KEM-768** | **7.0** | **7.6** | **9.0** | **23.6** | 1,184 | 1,088 |
| X25519 + ML-KEM-768 | 41.2 | 74.8 | 42.4 | 158.4 | 1,216 | 1,120 |

ML-KEM-768 is about 11× faster than ECDH P-256 on this CPU and about 17× larger on the wire. Part of the gap is OpenSSL 3.0
EVP overhead on the classical side, so the ratio is specific to these libraries.

## Experiment B: device authentication

| Algorithm | keygen | sign | sign p99 | verify | public key (B) | signature (B) |
|---|---|---|---|---|---|---|
| ECDSA P-256 | 25.5 | 21.5 | 40.0 | 61.8 | 65 | ≤ 72 |
| Ed25519 | 34.5 | 33.6 | 57.1 | 90.0 | 32 | 64 |
| **ML-DSA-65** | **23.8** | **66.5** | **273.7** | **23.6** | 1,952 | 3,309 |
| Ed25519 + ML-DSA-65 | 59.1 | 102.2 | 308.5 | 115.0 | 1,984 | 3,373 |

ML-DSA-65 verifies 2.6× faster than ECDSA but signs about 3× slower, with a long signing tail (rejection sampling) and a
46× larger signature.

## Session establishment

| Configuration | CPU, both sides | CPU p99 | TCP over veth (wall clock) | TCP p99 | Bytes |
|---|---|---|---|---|---|
| ECDH-P256 + ECDSA-P256 | 474.1 | 778.2 | 618.0 | 1,058.1 | 368 |
| X25519 + Ed25519 | 410.0 | 692.2 | 500.6 | 733.5 | 288 |
| **ML-KEM-768 + ML-DSA-65** | **248.4** | **505.2** | **379.9** | **846.0** | **8,986** |
| Hybrid | 651.8 | 1,207.2 | 818.6 | 1,403.4 | 9,178 |

![PQC vs classical](../screenshots/experiments/03_pqc_vs_classical_benchmarks.png)

![Handshake cost chart](figures/handshake_cost.png)

**Analysis.** On this x86 CPU the PQC handshake is not the slow option; its cost is bandwidth (24× more bytes). It happens
once per session, so it does not enter the per-frame 3 ms budget. IED-class processors without AVX2 will be slower; that was
not measured.

## Experiment C: per-frame protection

| Data set | Protection | Frame (B) | Added (B) | Tag | Verify | Publisher (encode+tag) | Subscriber (verify+parse) |
|---|---|---|---|---|---|---|---|
| trip | none | 183 | 0 | – | – | 0.15 | 0.20 |
| trip | HMAC-SHA256-128 | 211 | 28 | 0.33 | 0.33 | 0.47 | 0.52 |
| trip | AES-128-GMAC | 211 | 28 | 0.18 | 0.18 | 0.32 | 0.36 |
| large | HMAC-SHA256-128 | 1,076 | 28 | 0.77 | 0.77 | 2.00 | 1.63 |
| large | AES-128-GMAC | 1,076 | 28 | 0.22 | 0.23 | 1.47 | 1.11 |
| trip | ECDSA-P256 per frame | 267 | 84 | 21.6 | 61.8 | 21.7 | 62.1 |
| trip | Ed25519 per frame | 259 | 76 | 34.1 | 90.4 | 34.3 | 90.6 |
| trip | **ML-DSA-65 per frame** | **3,504** | **3,321** | 65.9 | 23.7 | 66.1 | 23.9 |

![Per-frame cost chart](figures/per_frame_cost.png)

![Per-frame authentication](../screenshots/experiments/04_per_frame_authentication.png)

## Experiment D: end-to-end transfer time against 3 ms

| Run | Frames | Median | P95 | P99 | Max | Misses > 3 ms | Within 3 ms |
|---|---|---|---|---|---|---|---|
| no protection, trip | 15,000 | 30.6 | 79.9 | 289.7 | 6,674.1 | 11 | 99.93 % |
| **HMAC, trip (PQC session)** | 15,000 | 38.6 | 85.0 | **134.0** | 2,963.7 | **0** | **100.00 %** |
| HMAC, trip (classical session) | 5,000 | 40.6 | 98.3 | 109.9 | 2,007.1 | 0 | 100.00 % |
| **GMAC, trip (PQC session)** | 15,000 | 46.9 | 95.2 | **140.9** | 3,847.7 | **3** | **99.98 %** |
| GMAC, trip (classical session) | 5,000 | 37.1 | 69.5 | 107.5 | 732.7 | 0 | 100.00 % |
| HMAC, large | 15,000 | 39.6 | 87.5 | 137.0 | 1,995.7 | 0 | 100.00 % |
| GMAC, large | 15,000 | 41.9 | 95.7 | 134.3 | 2,415.9 | 0 | 100.00 % |
| HMAC, SCHED_FIFO | 15,000 | 37.2 | 83.9 | 118.1 | 2,496.0 | 0 | 100.00 % |
| GMAC, SCHED_FIFO | 15,000 | 36.7 | 87.2 | 154.8 | 2,119.8 | 0 | 100.00 % |
| HMAC, CPU load | 5,000 | 24.1 | 48.8 | 153.7 | 3,961.1 | 11 | 99.78 % |
| GMAC, CPU load + SCHED_FIFO | 15,000 | 27.7 | 54.5 | 93.8 | 24,275.6 | 26 | 99.83 % |
| ECDSA per frame, trip | 15,000 | 149.3 | 237.2 | 319.4 | 5,064.4 | 3 | 99.98 % |
| ML-DSA-65 per frame, MTU 1500 | 500 | – | – | – | – | 500 lost | **0.00 %** |
| ML-DSA-65 per frame, MTU 9000 (non-standard) | 2,000 | 176.9 | 319.9 | 440.2 | 3,080.1 | 1 | 99.95 % |

Back-to-back throughput (trip, no pacing): 531k frames/s unprotected, 397k with HMAC, 406k with GMAC, 0 lost.

![p99 and worst frame per run](figures/e2e_p99_max.png)

![Transfer-time tail (CCDF)](figures/transfer_time_ccdf.png)

The CCDF pools all 15,000 frames per configuration (3 trials). Above about 120 µs the protected curves sit *below* the unprotected one: the tail is set by scheduling, not by the 1 µs of crypto.

![Deadline analysis](../screenshots/analytics/05_deadline_analysis.png)

### Interpreting the deadline result

- **Shown:** with symmetric per-frame tags and a PQC session, p99 transfer time is 134–141 µs, under 5 % of 3 ms. Crypto
  adds about 2 µs per frame end to end. Per-frame latency is the same for PQC and classical sessions, as expected, because the
  data plane is identical.
- **Not shown:** 100 % compliance. **106 of 459,000 frames (0.023 %) exceeded 3 ms** across all runs: 91 waited in kernel
  delivery or thread wake-up, 8 had the publisher descheduled, 7 had the subscriber descheduled. Crypto work in a missed
  frame was at most about 0.1 ms (under 1 µs for HMAC/GMAC). Unprotected frames missed too.
- **Scheduling helps but does not guarantee:** SCHED_FIFO removed misses on an idle system (0 of 30,000), not under load.
- **Conclusion:** the cryptography fits the deadline by two orders of magnitude; deterministic 3 ms needs a real-time
  platform (PREEMPT_RT, isolated cores or hardware offload), which was not tested.
- **Frame size is a hard limit:** per-frame ML-DSA-65 (3.5 KB) cannot be carried on a standard link and GOOSE has no
  fragmentation. PQC public-key operations belong in the control plane.

## Experiment E: security

All 80 tests passed (`results/csv/expE_security_tests.csv`): 4 handshake configurations × (valid + 4 faults) and
5 protection modes × (2 valid-traffic checks + 10 attacks). On the wire in Experiment D, every injected attack frame was rejected
with the expected reason and none reached the application.

![Security monitoring](../screenshots/experiments/06_security_monitoring.png)

## Live dashboard run (separate, single run)

`docs/screenshots/dashboard/02_live_measurement_hmac_pqc.png` and `docs/screenshots/analytics/09_live_deadline_hmac_pqc.png` show one
live run started from the dashboard on the same VM on 2026-12-10 (HMAC-SHA256-128, trip, ML-KEM-768 + ML-DSA-65,
3,000 frames at 1 ms): 0 lost, 120/120 attack frames rejected, median 46.1 µs, p99 219.5 µs, max 4,311.7 µs,
**2 misses (99.93 %)**. It is a single run and is not part of the aggregated tables above; it illustrates the same
platform-induced tail.

## Comparison with related work

| | This work | Gstür et al. (KIT) 2026 |
|---|---|---|
| Metric | one-way transfer time, stage-separated | round-trip time |
| HMAC | p99 134 µs one-way (veth, VM) | mean RTT 1.99 ms (Raspberry Pi 5, switch) |
| ML-DSA-65 per frame | cannot be sent at MTU 1500 | 0 % within 6 ms RTT |
| PQC key establishment cost | measured (CPU, wall clock, bytes) | not reported in the text we read |

Platforms differ (server VM vs Raspberry Pi with a physical switch), so absolute values are **not** directly comparable.
The IEEE Access 2021 and IAS 2024 papers were only available as abstracts and are not compared numerically.
