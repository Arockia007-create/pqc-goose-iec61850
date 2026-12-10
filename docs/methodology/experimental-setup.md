# Experimental setup

All published numbers in `results/` were measured on **one machine**, described below (`results/raw/environment.json`).
Numbers from any other machine, including the WSL2 quick start in the README, will differ and are not part of the published results.

| Item | Value |
|---|---|
| Machine | Cloud VM (Firecracker-style microVM), **not** a physical substation testbed |
| CPU | Intel Xeon @ 2.30 GHz, 4 vCPU; AES-NI, AVX2, AVX-512F, SHA-NI |
| Memory | 15.7 GB |
| OS / kernel | Ubuntu 24.04.5 LTS, kernel 6.18.44, non-RT (`PREEMPT_NONE`); hypervisor steal time observed |
| Compiler | gcc 13.3.0, `-O2 -g -Wall -Wextra` |
| Libraries | liboqs 0.18.0-dev (`e4d6d6c`), libiec61850 1.6.2 (`6e265c5` + encode patch), OpenSSL 3.0.13 |
| Clock | `clock_gettime(CLOCK_MONOTONIC)`, ns resolution |
| Measurement date | 2026-12-10 (UTC) |

## Network

| Link | Purpose | MTU |
|---|---|---|
| `veth0 ↔ veth1` | GOOSE layer-2 link, raw `AF_PACKET`, EtherType 0x88B8 | 1500 |
| `veth2 (10.61.0.1) ↔ veth3 (10.61.0.2, netns pqcsub)` | TCP handshake across a real kernel network path | 1500 |
| `veth4 ↔ veth5` | Per-frame ML-DSA-65 test only (outside the GOOSE standard) | 9000 |

Created by `sudo ./scripts/setup_net.sh`. **This is simulated Ethernet:** frames, headers and the kernel path are real, but
veth is an in-kernel virtual link with no PHY, cable, switch or serialisation delay. At 100 Mbit/s a 211-byte frame would add
about 17 µs per hop, which these numbers do not include.

## GOOSE configuration

| Setting | Value |
|---|---|
| VLAN priority / APPID | 4 / 0x1000 |
| Publishing period | 1 ms (Experiment D) |
| Data set `trip` | BOOLEAN + quality + timestamp, 183 B unprotected, 211 B with HMAC/GMAC |
| Data set `medium` | 24 values, 311 B unprotected |
| Data set `large` | 120 values, 1,048 B unprotected |
| Transfer time | from the publisher application handing over the data set (before encoding) to the subscriber's libiec61850 listener callback |

## Threads and scheduling

- Publisher thread pinned to CPU 1, subscriber thread to CPU 2, in one process.
- `rt` variants run under `chrt -f 80` (SCHED_FIFO). `load` variants start 3 busy-loop processes on the other cores.

## Sample sizes

| Experiment | Per trial | Trials |
|---|---|---|
| Primitives (A, B) | 5,000 | 3 |
| In-process handshakes | 5,000 | 3 |
| TCP handshakes | 500 | 3 |
| Per-frame MAC (C) | 20,000 | 3 |
| Per-frame signatures (C) | 2,000 | 3 |
| End-to-end (D) | 5,000 frames per run | 3 (single runs for some variants; see `results/RESULTS.md`) |
| End-to-end total | 459,000 frames delivered | |

## Reproducing

```bash
./scripts/build_deps.sh
sudo ./scripts/setup_net.sh
sudo ./scripts/run_all.sh     # about 10 minutes; REPEATS=n to change the trial count
```

`run_all.sh` overwrites `results/raw` with the new machine's data and regenerates `results/csv`, `results/results.json` and
`results/RESULTS.md`. Record the machine (`results/raw/environment.json` is written automatically) when you publish such numbers.
