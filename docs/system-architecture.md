# System architecture

Diagram sources are in [`../diagrams/`](../diagrams/) (Mermaid); rendered PNGs are in [`../screenshots/architecture/`](../screenshots/architecture/).

![Architecture](../screenshots/architecture/architecture.png)

## Two planes

**Control plane (once per session, off the time-critical path).** A publisher (initiator A) and subscriber (responder B)
run a 3-message SIGMA-style handshake:

```
A -> B : m1 = epk_A || nonce_A
B -> A : m2 = ct_B || nonce_B,  sig_B = Sign(sk_B, H(m1||m2||"B"))
A -> B : m3 = sig_A = Sign(sk_A, H(m1||m2||"A")) || fin_A = HMAC(K, "finished" || H(m1||m2))
K = HKDF-SHA256(ss, salt = H(m1||m2), info = "IEC61850 GOOSE group key")
```

B accepts only if `sig_A` verifies and `fin_A` proves A derived the same K. Long-term signature public keys are assumed
pre-provisioned, as IEC 62351-9 certificates would be. The KEM/key-agreement and signature algorithms are pluggable objects
(`kex_alg_t`, `sig_alg_t`), so PQC, classical and hybrid runs use identical protocol code.

![Crypto workflow](../screenshots/architecture/crypto-workflow.png)

**Data plane (every frame, inside the 3 ms budget).** The session key K is expanded with HKDF into a MAC key and a GMAC IV
salt. Every GOOSE frame produced by libiec61850 gets a trailer:

```
[Eth hdr | 802.1Q | 0x88B8 | APPID | Len | Reserved1 | Reserved2 | APDU | trailer]
Reserved1 = trailer length
trailer   = alg(1) | keyId(1) | tagLen(2) | secSeq(8) | tag(16)
tag       = HMAC-SHA256-128 or AES-128-GMAC (IV = salt(4) || secSeq(8))
            computed over the frame without the 802.1Q tag (veth/NICs may strip it)
```

The subscriber checks, in order: trailer well-formed → key id → tag (constant-time compare) → `secSeq` strictly greater
than the last accepted value. Only then is the original frame handed to libiec61850's `GooseReceiver`.

![Data flow](../screenshots/architecture/data-flow.png)

## Components

| Component | File | Responsibility |
|---|---|---|
| Timing and statistics | `backend/common.h` | `now_ns()` (CLOCK_MONOTONIC), min/median/mean/p95/p99/p99.9/max/stddev, CSV output |
| Crypto wrappers | `backend/crypto/crypto.[ch]` | KEM, signature and MAC objects; RFC 5869 HKDF built on HMAC |
| Handshake | `backend/crypto/handshake.[ch]` | Control plane, key confirmation, fault injection for tests |
| Secure GOOSE | `backend/security/secure_goose.[ch]` | Trailer, tag, replay window, rejection codes |
| GOOSE helpers | `backend/communication/goose_util.h` | libiec61850 publisher/subscriber set-up, data sets |
| libiec61850 patch | `patches/libiec61850-goose-encode.patch` | Adds `GoosePublisher_encode()` so a trailer can be appended before sending |
| Experiments | `backend/benchmarking/*.c` | `bench_crypto`, `handshake_net`, `bench_mac`, `goose_e2e` |
| Tests | `backend/tests/*.c` | `unit_tests` (known-answer), `security_tests` (80 attack cases) |
| Orchestration | `scripts/*.sh`, `scripts/*.py` | Build, network set-up, runs, aggregation, live server |
| Dashboard | `frontend/` | Vite + React 19 + Recharts 3 |

![Component interaction](../screenshots/architecture/component-interaction.png)

## Deployment

![Deployment](../screenshots/architecture/deployment.png)

The evaluated deployment is a single Linux host. Publisher and subscriber are two threads of one process, pinned to
different cores, so one-way latency is measured on one monotonic clock without clock synchronisation. The target
deployment (IEDs on a physical station bus) was **not** evaluated.
