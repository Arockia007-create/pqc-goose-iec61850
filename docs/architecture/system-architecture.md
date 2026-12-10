# System architecture

Mermaid sources are in [`diagrams/`](diagrams/); rendered PNGs in [`img/`](img/). Related pages: [component architecture](component-architecture.md), [data flow](data-flow.md), [workflow](workflow.md), [sequence diagrams](sequence-diagram.md), [deployment](deployment.md).

![High-level system architecture](img/system-architecture.png)

<details><summary>Mermaid source (renders on GitHub)</summary>

```mermaid
flowchart TB
  subgraph CP["Control plane: once per session (liboqs + OpenSSL 3)"]
    direction LR
    ID["Pre-provisioned identities<br/>ML-DSA-65 / ECDSA P-256 / Ed25519"] --> HS["SIGMA-style handshake<br/>3 messages + key confirmation<br/>ML-KEM-768 / ECDH P-256 / X25519"]
    HS --> KDF["HKDF-SHA256<br/>frame MAC key + GMAC salt"]
  end
  subgraph DP["Data plane: every GOOSE frame, inside the 3 ms budget"]
    direction LR
    PUB["Publisher IED<br/>libiec61850 encode"] --> PROT["goose_protect<br/>trailer + HMAC / GMAC tag"]
    PROT -- "raw Ethernet<br/>EtherType 0x88B8" --> LINK{{"veth0 ⇄ veth1<br/>virtual Ethernet"}}
    LINK --> VER["goose_unprotect<br/>tag, key id, replay"]
    VER --> SUB["Subscriber IED<br/>libiec61850 parse + callback"]
  end
  subgraph EV["Evaluation and presentation"]
    direction LR
    CSV["results/raw<br/>CSV + SUMMARY JSON"] --> AGG["aggregate.py"] --> JSON["results.json"] --> DASH["React + Recharts dashboard<br/>(live_server.py)"]
  end
  CP -- "session key to publisher and subscriber" --> DP
  DP -- "per-frame timestamps, verdicts" --> EV
```
</details>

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

Full message sequence: [sequence-diagram.md](sequence-diagram.md).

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

Per-frame processing and every rejection path: [data-flow.md](data-flow.md).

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

Component dependencies: [component-architecture.md](component-architecture.md).

## Deployment

![Deployment](img/deployment.png)

The evaluated deployment is a single Linux host. Publisher and subscriber are two threads of one process, pinned to
different cores, so one-way latency is measured on one monotonic clock without clock synchronisation. The target
deployment (IEDs on a physical station bus) was **not** evaluated.

## Persistence

There is **no database**. All measurement data are plain files: CSV and JSON under `results/raw/`, aggregated into `results/csv/*.csv`, `results/results.json` and `results/RESULTS.md`. A database architecture diagram therefore does not apply.
