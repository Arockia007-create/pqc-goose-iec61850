# Methodology

![Experiment workflow](../screenshots/architecture/experiment-workflow.png)

## Principles

1. **Same code, different algorithms.** PQC, classical and hybrid sessions run through one handshake implementation; only
   the algorithm objects differ. The data plane is identical whatever handshake created the key.
2. **Crypto time is measured separately from network time.** Primitive and handshake CPU times are measured in-process.
   End-to-end transfer time is split into *publisher* (encode + tag), *network* (kernel + veth + wake-up) and
   *subscriber* (verify + parse) stages for every frame.
3. **One clock.** Publisher and subscriber are threads of one process (CPU 1 and CPU 2), timestamped with
   `clock_gettime(CLOCK_MONOTONIC)`. No PTP or NTP error enters the one-way numbers.
4. **Repetition.** Every benchmark runs in 3 independent trials (`REPEATS` in `scripts/run_all.sh`). Medians are reported
   across trials; per-frame logs are pooled for percentiles.
5. **No hidden filtering.** Lost frames count as non-compliant. Every frame above 3 ms is counted and attributed to the stage
   that took longest.

## Experiments

| ID | Question | Binary | Sample size per trial |
|---|---|---|---|
| A | Cost of key establishment: ML-KEM-768 vs ECDH P-256 / X25519 / hybrid | `bench_crypto` | 5,000 |
| B | Cost of device authentication: ML-DSA-65 vs ECDSA P-256 / Ed25519 / hybrid | `bench_crypto` | 5,000 |
| A+B | Full authenticated handshake, in-process (CPU) and over TCP across a veth link into a network namespace (wall clock), bytes on the wire | `bench_crypto`, `handshake_net` | 5,000 / 500 |
| C | Per-frame protection cost on libiec61850 frames for 3 data-set sizes and 5 protection modes | `bench_mac` | 20,000 (MAC), 2,000 (signatures) |
| D | One-way transfer time over veth at a 1 ms period, with attack frames injected on the wire | `goose_e2e` | 5,000 frames per run |
| E | Rejection of tampering, replay, wrong session, impostor handshakes | `security_tests` | 80 cases |

Experiment D variants:

| Variant | Meaning |
|---|---|
| baseline | default scheduler, idle machine |
| rt | publisher and subscriber at `SCHED_FIFO` priority 80 |
| load | 3 busy processes on the other cores |
| loadrt | load and SCHED_FIFO together |
| classic | session from ECDH/ECDSA P-256 instead of PQC |
| maxrate | back-to-back publishing without pacing (throughput ceiling, not an operating point) |
| mtu1500 | ML-DSA-65 signature on every frame, standard link |
| jumbo | same on an MTU 9000 link (outside the GOOSE standard) |

## Metrics

- Latency: min, median, mean, p95, p99, p99.9, max, standard deviation.
- Jitter: mean absolute difference between consecutive transfer times.
- Deadline compliance: share of sent frames received within 3 ms.
- Miss attribution: for each frame above 3 ms, the stage (publisher / network / subscriber) that took longest; hypervisor steal ticks since boot are recorded from `/proc/stat` as platform evidence (not per run).
- Overhead: frame bytes, handshake bytes, CPU µs per frame, peak RSS, throughput.

## Attack model for Experiments D/E

An on-path attacker on the GOOSE link can inject, replay, modify and truncate frames, and can replay frames from an older
session. It does not hold the session key or a provisioned signing key. During Experiment D the attacker injects 4 attack
frames (replay, tamper, wrong session, unauthenticated) every 100 legitimate frames (`ATTACK_EVERY=100`).
