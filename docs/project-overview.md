# Project overview

**Title:** Performance Evaluation of Post-Quantum Cryptography for Secure IEC 61850 GOOSE Communication in Smart Grids

**Type:** research prototype with a reproducible measurement pipeline. It is not a product and not a certified IEC 62351 implementation.

## The question

> Can quantum-resistant session establishment (ML-KEM-768 + ML-DSA-65), combined with lightweight symmetric per-frame
> authentication, protect GOOSE without violating the 3 ms deadline? And what does it cost compared with classical cryptography?

## Why it matters

- GOOSE carries protection trips between substation devices (IEDs). Type 1A trip messages must arrive within **3 ms** (IEC 61850-5).
- IEC 62351-6 protects GOOSE with per-frame HMAC or GMAC tags. The keys behind those tags are agreed with classical
  public-key cryptography (ECDH, RSA/ECDSA), which Shor's algorithm breaks.
- Substation equipment stays in service for decades, so keys agreed today must resist a future quantum adversary.
- NIST standardised ML-KEM (FIPS 203) and ML-DSA (FIPS 204) in 2024, but their sizes (an ML-DSA-65 signature is 3,309 bytes)
  clash with a protocol limited to single, unfragmented Ethernet frames.

## What was built

| Layer | What it does | Where |
|---|---|---|
| Control plane | Mutually authenticated SIGMA-style handshake (3 messages, key confirmation). PQC, classical and hybrid configurations share one protocol implementation | `backend/crypto/handshake.c` |
| Crypto wrappers | ML-KEM-768, ML-DSA-65 (liboqs); ECDH P-256, X25519, ECDSA P-256, Ed25519, HMAC, GMAC, HKDF (OpenSSL) | `backend/crypto/crypto.c` |
| Data plane | IEC 62351-6-style trailer on real libiec61850 GOOSE frames: 64-bit sequence counter and 128-bit tag; tamper, replay, wrong-session rejection | `backend/security/secure_goose.c` |
| Experiments A–E | Primitives, handshakes, per-frame cost, end-to-end transfer time, security tests | `backend/benchmarking/`, `backend/tests/` |
| Dashboard | React + Recharts; replays recorded results and runs live measurements | `frontend/`, `scripts/live_server.py` |

## Headline findings (cloud VM, Xeon 2.3 GHz, 4 vCPU)

- The post-quantum handshake used **248 µs** of CPU (median, both parties) against **474 µs** for ECDH/ECDSA P-256,
  but sent **8,986 bytes** instead of **368**.
- HMAC-SHA256-128 and AES-128-GMAC tags cost **0.18–0.77 µs** per frame and add **28 bytes**.
- HMAC-protected trip frames had a p99 one-way transfer time of **134 µs** (15,000 frames, 0 misses).
- Across all runs, **106 of 459,000 frames (0.023 %) exceeded 3 ms**, protected and unprotected alike; each miss was
  attributed to OS or hypervisor scheduling, not cryptography. **The 3 ms deadline is therefore not met at 100 % on this platform.**
- Per-frame ML-DSA-65 signatures produce 3.5 KB frames that **cannot cross a 1500-byte link** (500 of 500 lost).
- 80/80 security tests and 19/19 unit tests pass.

Details: [results-analysis.md](results-analysis.md). Full write-up: [REPORT.md](REPORT.md).

## What is real and what is not

Real: GOOSE encoding/parsing (libiec61850), all cryptography, the Linux kernel network path, raw Ethernet frames with EtherType 0x88B8.
Not real: the physical medium. The link is a Linux **veth pair** (virtual Ethernet) inside one VM; there is no PHY, switch, or IED hardware.
See [limitations.md](limitations.md).
