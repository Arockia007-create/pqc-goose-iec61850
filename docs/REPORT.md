# Performance Evaluation of Post-Quantum Cryptography for Secure IEC 61850 GOOSE Communication in Smart Grids

Research prototype report. Every number below was measured with the code in this repository and can be traced to `results/raw/` (all raw output), `results/RESULTS.md` (all tables) and `results/results.json` (dashboard input). Measurement date: 2026-12-10.

---

## 1. Abstract

IEC 61850 GOOSE messages carry protection trips between substation devices and, for type 1A trip messages, must arrive within 3 ms. IEC 62351-6 secures them with symmetric per-frame MACs, but the keys for those MACs are agreed with classical public-key cryptography, which a future quantum computer could break. We built a prototype in C that keeps the expensive public-key work out of the time-critical path. A mutually authenticated handshake using ML-KEM-768 and ML-DSA-65 (liboqs) establishes a session key, and each GOOSE frame, encoded and parsed by libiec61850, then carries an IEC 62351-6-style trailer with a sequence number and an HMAC-SHA256 or AES-GMAC tag. We compared this against ECDH/ECDSA P-256, X25519/Ed25519 and hybrid baselines on the same machine.

On a 4-vCPU Xeon VM:

- **Handshake:** the post-quantum handshake took 248 µs of CPU (median, both parties), compared with 474 µs for ECDH/ECDSA P-256. It sent 8,986 bytes instead of 368.
- **Per-frame cost:** per-frame tags cost 0.18 to 0.77 µs and added 28 bytes to each frame.
- **End-to-end:** we sent 459,000 frames over a virtual Ethernet link. HMAC-protected trip frames reached a p99 transfer time of 134 µs against the 3 ms budget.
- **Tail latency:** 106 frames (0.023 %) exceeded 3 ms, protected and unprotected alike. In every one of them the delay came from OS or hypervisor scheduling, not from cryptography.
- **Per-frame signatures:** signing every frame with ML-DSA-65 produced 3.5 KB frames that could not be sent on a standard 1500-byte link (500 of 500 lost).
- **Security tests:** all 80 tests passed (tampering, invalid tags, replay, wrong session, impostor handshakes).

## 2. Problem statement

GOOSE frames are published as layer-2 multicast and processed within a strict time budget: 3 ms transfer time for type 1A "fast" trip messages (IEC 61850-5). IEC 62351-6 adds a per-frame MAC (HMAC-SHA256 or AES-GMAC) whose keys are distributed by IEC 62351-9 (GDOI), which relies on classical public-key cryptography: Diffie-Hellman/ECDH and RSA/ECDSA certificates. Shor's algorithm breaks these. Substations stay in service for decades, so "harvest-now, decrypt/forge-later" applies to keys that are agreed today. The question this project answers:

> Can quantum-resistant session establishment (ML-KEM-768 + ML-DSA-65), combined with lightweight symmetric per-frame authentication, protect GOOSE without violating the 3 ms deadline? And what does it cost compared with classical cryptography?

## 3. Research motivation

- NIST standardised ML-KEM (FIPS 203) and ML-DSA (FIPS 204) in 2024. Utilities need evidence on their cost in protection-class traffic before they adopt them.
- PQC objects are large: an ML-DSA-65 signature is 3,309 bytes, which is larger than one Ethernet frame. This matters for a protocol that is limited to single, unfragmented layer-2 frames.
- Existing PQC-for-GOOSE work either signs every frame (FALCON, Hussain et al. 2024) or reports round-trip times on a specific testbed (Gstür et al. 2026). A one-way measurement that separates the cryptographic cost of the control plane from the data-plane latency is useful complementary evidence.

## 4. Literature review

**Access note.** The KIT paper was read in full, through a text extraction of the open-access PDF. For the two IEEE papers only the abstracts and bibliographic records were reachable (no institutional access from this environment). Statements about them are limited to what their abstracts say, and their full results are **not** reproduced here.

| | Gstür, Ramadan, Hagenmeyer (KIT), *Quantum-Resistant Crypto-Agile Inline Authentication and Encryption Framework for IEC 61850 Digital Substations*, ACM Sustainability Week Companion 2026 | Rodríguez, Lázaro, Bidarte, Jiménez, Astarloa, *A Fixed-Latency Architecture to Secure GOOSE and Sampled Value Messages in Substation Systems*, IEEE Access 9, 2021 | Hussain, Aftab, Zaery, Amrr, Konstantinou, Abido, *FALCON based Quantum Attack Secure Digital Signature Scheme for IEC 61850 GOOSE Messages*, IEEE IAS 2024 |
|---|---|---|---|
| Problem | (EC)DH key agreement in IEC 62351 is not quantum-safe; GOOSE/SV need ≤ 3 ms | Adding IEC 62351-6 security without breaking the 3 ms budget | Symmetric HMAC/GMAC in IEC 62351-6 needs key distribution; quantum threat to existing schemes |
| Architecture | Bump-in-the-wire Cryptography Enforcement Points plus an Identity Authority. Unidirectional sessions. KEM-encapsulated DEM key piggybacked on the first frame. Authenticated-encryption and authentication-only modes | Wire-speed inline architecture with predictable, fixed latency; authentication and confidentiality | Digital signature per GOOSE message (FDSS) |
| Algorithms | ML-KEM (parameter set not stated) and ML-DSA for key establishment; DEM: HMAC-SHA256, AES-256-GMAC/GCM/CCM, ChaCha20-Poly1305, ML-DSA-44/65/87 | IEC 62351-6:2020 mechanisms (specific algorithms not in the abstract) | FALCON |
| Implementation | Java 25 plus Bouncy Castle, open source (QIRA) | Hardware design (details not in abstract) | Not in abstract |
| Environment | Raspberry Pi 5 devices, TP-Link switch; lab demo with GE, SEL, Hitachi ABB, Siemens IEDs and an OMICRON test set | Not in abstract | Not in abstract |
| Results | Mean RTT: control 0.64 ms, HMAC 1.99 ms, AES-GMAC 2.14 ms, ML-DSA-65 8.25 ms. 100 % of symmetric-protected frames under 6 ms RTT, 0 % for ML-DSA-65 | Authenticates and encrypts in < 7 µs, compliant with IEC 62351:2020 | "Viable" for time-sensitive GOOSE (numbers not in abstract) |
| Limitations | RTT rather than one-way time; no cost of key establishment reported in the text available to us; frame sizes not reported; no formal proof; DEM key lifetime out of scope | Classical key management (no PQC) | Not assessable from abstract |

Context from the standard: IEC 62351-6:2020 already separates control plane and data plane. It uses HMAC/GMAC per frame and GDOI (IEC 62351-9) for keys.

## 5. Research gap

Each candidate contribution from the brief, checked against the papers above:

| # | Candidate contribution | Assessment |
|---|---|---|
| 1 | ML-KEM-768 vs ECDH for session establishment | Generic KEM-vs-ECDH benchmarks are common. In the GOOSE literature we could access, the cost of PQC key establishment is **not quantified** (KIT measures only the per-frame DEM). This is a modest, context-specific contribution. |
| 2 | ML-DSA-65 vs ECDSA for device authentication | Same as above. Not novel as a benchmark; useful as the authentication cost of a GOOSE session. |
| 3 | Separating public-key operations from the data plane | **Not novel.** It is the design of IEC 62351-6/-9, and of KIT's KEM/DEM split. We adopt it. |
| 4 | Per-frame HMAC-SHA256 / AES-GMAC | **Not novel** (IEC 62351-6). We implement and measure it. |
| 5 | Crypto time measured separately from network time and end-to-end time | **Partially differentiating.** KIT reports RTT only. We measure one-way transfer time on a single clock and split it into publisher, network and subscriber stages. |
| 6 | Deadline compliance, jitter, P95/P99 | **Incremental.** KIT reports mean, median, σ, min, max and compliance on RTT. We add one-way p95/p99/max, jitter, and attribution of each miss to a stage. |
| 7 | Replay and tamper detection | **Not novel.** It is a property of IEC 62351-6. Our tests verify the implementation; they are not a research result. |
| 8 | Live dashboard | **Engineering artefact**, not a research contribution. |

**Defensible contribution statement.**
> We provide an open, reproducible C prototype that combines libiec61850 GOOSE encoding with liboqs ML-KEM-768/ML-DSA-65 session establishment and IEC 62351-6-style symmetric frame protection. We use it to measure, under identical conditions against classical and hybrid baselines:
> - the CPU, wall-clock and byte cost of a post-quantum authenticated GOOSE session,
> - the per-frame cost of HMAC-SHA256 and AES-GMAC on real GOOSE frames, and
> - the one-way transfer-time distribution against the 3 ms deadline, with every miss attributed to the stage that caused it.
>
> We also show that per-frame ML-DSA-65 signatures cannot be carried in a standard GOOSE frame. The novelty lies in this combination and in the measurement method, not in any single mechanism.

## 6. Proposed methodology

1. Implement control plane and data plane as separate modules, with the classical and PQC variants sharing the same protocol code. Only the algorithm objects differ.
2. Measure primitives (Experiments A, B) and full handshakes, both in-process (CPU time) and over TCP across a real network-namespace link (wall-clock time).
3. Measure per-frame protection on frames produced by libiec61850 for three data-set sizes (Experiment C).
4. Measure end-to-end transfer time over a veth Ethernet link at a 1 ms publishing period, with attacks injected on the wire (Experiment D). Variants cover CPU load, real-time scheduling, back-to-back throughput and per-frame signatures.
5. Run security tests that inject faults into the handshake and the frames (Experiment E).
6. Repeat each benchmark in 3 independent trials. Report medians across trials, and pool per-frame logs for percentiles.

## 7. System architecture

```
                       CONTROL PLANE (once per session, off the time-critical path)
  +----------------------+   m1: ML-KEM-768 pk (1184 B) || nonce            +-----------------------+
  |  Publisher IED       | ------------------------------------------------> |  Subscriber IED       |
  |  (initiator A)       |   m2: ML-KEM ct (1088 B) || nonce ||              |  (responder B)        |
  |  ML-DSA-65 identity  | <------------------------------------------------ |  ML-DSA-65 identity   |
  |                      |       Sig_B(H(m1||m2||"B"))  (3309 B)             |                       |
  |                      |   m3: Sig_A(H(m1||m2||"A")) || HMAC_K("finished") |                       |
  |                      | ------------------------------------------------> |  key confirmation     |
  +----------+-----------+   K = HKDF-SHA256(ss, H(m1||m2), "GOOSE key")     +-----------+-----------+
             |                                                                           |
             |  K -> HKDF -> MAC key (+ GMAC IV salt)                                    |
             v               DATA PLANE (every frame, must fit in 3 ms)                  v
  libiec61850 encode ---> [Eth hdr | 802.1Q | 88B8 | APPID | Len | Res1 | Res2 | APDU | trailer]
                                          Res1 = trailer length;   trailer = alg | keyId | tagLen | secSeq(64) | tag(16)
                           tag = HMAC-SHA256-128 or AES-128-GMAC over the frame without the VLAN tag
             |                                                                           ^
             +----- raw Ethernet (AF_PACKET) on veth0 ===== veth link ===== veth1 -------+
                                                                                         |
                       subscriber: verify tag -> check secSeq > last -> restore plain frame -> libiec61850 parse
```

Module map (`backend/`):
- `crypto/crypto.c`: KEM, signature and MAC wrappers.
- `crypto/handshake.c`: the control plane.
- `security/secure_goose.c`: the frame trailer, replay window, and rejection codes (`malformed`, `bad_tag`, `replay`, `wrong_session`).
- `communication/goose_util.h`: libiec61850 publisher/subscriber set-up.
- `benchmarking/*`: the experiments.
- `tests/security_tests.c`: Experiment E.

libiec61850 needed one small addition, `GoosePublisher_encode()` (in `patches/`), which encodes the next frame without sending it so that the trailer can be appended.

## 8. Algorithm descriptions

| Role | PQC configuration | Classical configuration | Notes |
|---|---|---|---|
| Key establishment | ML-KEM-768 (FIPS 203, NIST category 3) | ECDH P-256 (≈128-bit classical); X25519 also measured | Hybrid X25519+ML-KEM-768 measured too (concatenated secrets into HKDF, as in the TLS hybrid draft) |
| Device authentication | ML-DSA-65 (FIPS 204, category 3) | ECDSA P-256 with SHA-256; Ed25519 also measured | Hybrid Ed25519+ML-DSA-65: both signatures must verify |
| Key derivation | HKDF-SHA256 | same | Salt = transcript hash; separate MAC key and GMAC salt derived from K |
| Per-frame MAC | HMAC-SHA256 truncated to 128 bits; AES-128-GMAC (96-bit IV = salt ‖ 64-bit counter) | same | Symmetric primitives with 128-bit tags are considered quantum-resistant at this strength (Grover only halves key search) |

**Comparing security levels.** ML-KEM-768 and ML-DSA-65 target NIST category 3 (about AES-192), while P-256 gives about 128-bit classical security and **no** quantum security. The comparison is therefore deployment-realistic (P-256 is what IEC 62351 profiles use today), not an equal-strength comparison. ML-KEM-512/ML-DSA-44 would be the category-1 counterparts and would be faster still.

## 9. Experimental setup

| Item | Value |
|---|---|
| CPU | Intel Xeon @ 2.30 GHz, 4 vCPU (AES-NI, AVX2, AVX-512F, SHA-NI), 15.7 GB RAM |
| Platform | Cloud VM (Firecracker-style microVM), Ubuntu 24.04.5, kernel 6.18.44, non-RT (`PREEMPT_NONE`); hypervisor steal time observed |
| Compiler | gcc 13.3.0, `-O2 -g` |
| Libraries | liboqs 0.18.0-dev (commit e4d6d6c, distributable build with runtime AVX2 dispatch), libiec61850 1.6.2 (commit 6e265c5 + encode patch), OpenSSL 3.0.13 |
| Network | `veth0↔veth1` layer-2 GOOSE link (MTU 1500); `veth2↔veth3` with veth3 in network namespace `pqcsub` for TCP handshakes; `veth4↔veth5` MTU 9000 for the out-of-standard ML-DSA per-frame test |
| Clock | `clock_gettime(CLOCK_MONOTONIC)`. Publisher and subscriber are threads of one process pinned to different cores, so one-way times need no clock synchronisation |
| GOOSE frames | VLAN priority 4, APPID 0x1000. Data sets: trip (BOOLEAN + quality + timestamp, 183 B), medium (24 values, 311 B), large (120 values, 1,048 B) |
| Repetitions | 3 trials. Primitives n = 5,000 per trial; per-frame MAC n = 20,000; per-frame signatures n = 2,000; TCP handshakes n = 500; end-to-end 5,000 frames per run at a 1 ms period |
| Transfer time | Taken from the moment the publisher application hands over the data set (before encoding) until the subscriber's libiec61850 listener callback runs |

**Simulated vs real.** The GOOSE frames, the crypto, the libiec61850 stacks and the kernel network path are real. The physical medium is not: veth is an in-kernel virtual link, so there is no PHY, no switch and no serialisation delay. At 100 Mbit/s a 211-byte frame would add about 17 µs per hop.

## 10. Results and discussion

All times are in µs; medians unless stated otherwise. Full tables are in `results/RESULTS.md`.

### Experiment A: key establishment

| Algorithm | keygen | encaps | decaps | sum | public key (B) | ciphertext (B) |
|---|---|---|---|---|---|---|
| ECDH P-256 | 25.6 | 134.8 | 109.4 | 269.8 | 65 | 65 |
| X25519 | 33.8 | 66.7 | 32.8 | 133.4 | 32 | 32 |
| **ML-KEM-768** | **7.0** | **7.6** | **9.0** | **23.6** | 1,184 | 1,088 |
| X25519 + ML-KEM-768 | 41.2 | 74.8 | 42.4 | 158.4 | 1,216 | 1,120 |

ML-KEM-768 is about 11× faster than ECDH P-256 here. Part of the gap comes from OpenSSL 3.0's EVP object overhead, which affects the classical numbers; the same overhead is why X25519 looks slower than its raw cost. The price of ML-KEM is size: about 17× more bytes.

### Experiment B: device authentication

| Algorithm | keygen | sign | sign p99 | verify | public key (B) | signature (B) |
|---|---|---|---|---|---|---|
| ECDSA P-256 | 25.5 | 21.5 | 40.0 | 61.8 | 65 | ≤ 72 |
| Ed25519 | 34.5 | 33.6 | 57.1 | 90.0 | 32 | 64 |
| **ML-DSA-65** | **23.8** | **66.5** | **273.7** | **23.6** | 1,952 | 3,309 |
| Ed25519 + ML-DSA-65 | 59.1 | 102.2 | 308.5 | 115.0 | 1,984 | 3,373 |

ML-DSA-65 verifies 2.6× faster than ECDSA but signs about 3× slower. Its signing time also has a long tail (p99 274 µs), because ML-DSA uses rejection sampling. Its signature is 46× larger.

### Session establishment (mutually authenticated handshake, key confirmation)

| Configuration | CPU (both sides) | CPU p99 | TCP across veth, wall-clock | TCP p99 | Bytes on the wire |
|---|---|---|---|---|---|
| ECDH-P256 + ECDSA-P256 | 474.1 | 778.2 | 618.0 | 1,058.1 | 368 |
| X25519 + Ed25519 | 410.0 | 692.2 | 500.6 | 733.5 | 288 |
| **ML-KEM-768 + ML-DSA-65** | **248.4** | **505.2** | **379.9** | **846.0** | **8,986** |
| Hybrid | 651.8 | 1,207.2 | 818.6 | 1,403.4 | 9,178 |

The post-quantum handshake is not slower on this CPU; it is about 1.9× faster in CPU time. It is 24× larger on the wire: about 9 KB, which TCP carries in about 8 segments across the three messages. Session set-up takes under 1 ms even at p99 for every configuration except the hybrid (1.4 ms). Because it happens once per session, not per frame, it never enters the 3 ms GOOSE budget. On embedded IED processors without AVX2 these figures will be several times higher, and that needs separate measurement.

### Experiment C: per-frame authentication (libiec61850 frames)

| Data set | Protection | Frame (B) | Added (B) | Tag gen. | Verify | Publisher (encode+tag) | Subscriber (verify+parse) |
|---|---|---|---|---|---|---|---|
| trip | none | 183 | 0 | – | – | 0.15 | 0.20 |
| trip | HMAC-SHA256-128 | 211 | 28 | 0.33 | 0.33 | 0.47 | 0.52 |
| trip | AES-128-GMAC | 211 | 28 | 0.18 | 0.18 | 0.32 | 0.36 |
| large | HMAC-SHA256-128 | 1,076 | 28 | 0.77 | 0.77 | 2.00 | 1.63 |
| large | AES-128-GMAC | 1,076 | 28 | 0.22 | 0.23 | 1.47 | 1.11 |
| trip | ECDSA-P256 per frame | 267 | 84 | 21.6 | 61.8 | 21.7 | 62.1 |
| trip | Ed25519 per frame | 259 | 76 | 34.1 | 90.4 | 34.3 | 90.6 |
| trip | **ML-DSA-65 per frame** | **3,504** | **3,321** | 65.9 | 23.7 | 66.1 | 23.9 |

Symmetric tags cost well under 1 µs, about 0.03 % of the 3 ms budget. AES-GMAC benefits from AES-NI and scales better with frame size than HMAC.

### Experiment D: end-to-end transfer time over the veth link (3 ms deadline)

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

Back-to-back throughput (trip frames, no pacing): 531k frames/s unprotected, 397k with HMAC, 406k with GMAC, with no losses.

**Interpreting the deadline result.**

- **What the measurements show.**
  - With symmetric per-frame protection and a post-quantum session, the p99 transfer time is 134 to 141 µs, under 5 % of the 3 ms budget. The crypto adds about 2 µs per frame end to end (the publisher and subscriber stage medians, compared with no protection).
  - Per-frame latency is the same whether the session was set up with PQC or classical crypto. This is expected, because the data plane is identical.
- **What the measurements do not show.** They do not show that 100 % of frames meet 3 ms on this platform. Across all runs, 106 of 459,000 frames (0.023 %) exceeded 3 ms:
  - 91 waited in kernel delivery or thread wake-up, 8 had the publisher thread descheduled, and 7 had the subscriber descheduled.
  - The cryptographic work in a delayed frame is at most about 0.1 ms, even with per-frame signatures, and under 1 µs with HMAC/GMAC. The rest of the delay was waiting for the OS.
  - Unprotected frames missed as well (11 in the baseline run), and hypervisor steal time was non-zero.
  - SCHED_FIFO priority removed the misses on an idle system (0 of 30,000). Under background CPU load, misses still occurred.
- **Conclusion.** The cryptography fits the deadline by two orders of magnitude. Guaranteed determinism needs a real-time platform (PREEMPT_RT, isolated cores, or dedicated hardware as in Rodríguez et al. 2021). Cryptography is not the limiting factor.
- **Frame size is a hard constraint.** Per-frame ML-DSA-65 makes frames of 3.5 to 4.4 KB. These cannot be sent on a standard 1500-byte Ethernet link, and GOOSE has no fragmentation. All 500 such frames were lost. KIT's RTT results (0 % of ML-DSA-65 frames within 6 ms) and our size result point the same way. FALCON-512 (Hussain et al.) has signatures of at most 666 bytes and would fit in a frame, which is a reason that line of work uses it.

### Experiment E: security tests

**All 80 tests passed** (`results/csv/expE_security_tests.csv`).

- **Handshakes.** For each of the 4 configurations, the valid case established a session, and each of these faults rejected it:
  - a tampered responder signature,
  - a tampered KEM ciphertext or ECDH share,
  - an impostor holding a valid but unprovisioned key,
  - a tampered initiator signature.
- **Frames.** For each of the 5 protection modes:
  - 1,000 valid frames were accepted and parsed by libiec61850.
  - Each of these attacks was rejected with the expected reason:
    - an APDU bit flip,
    - a modified APPID,
    - a corrupted tag,
    - a forged sequence number,
    - a replay of the last frame,
    - a replay of an older frame,
    - a frame from another session with the same key id,
    - a stale key id,
    - an unauthenticated frame,
    - a truncated frame.
- **On the wire.** During Experiment D, an attacker injected 4 attack frames every 100 legitimate frames. Every one was rejected (for example 150 replay, 150 tamper, 150 wrong-session and 150 unauthenticated in the HMAC trip run), and no attack frame reached the application.

## 11. Limitations

- One host and one VM. The link is a veth pair, not a physical NIC, switch or IED, so absolute network latency is optimistic. Tail behaviour is affected by the hypervisor.
- x86-64 server CPU with AES-NI, SHA-NI and AVX2. IED-class processors will be slower, and PQC (which relies on AVX2 here) proportionally more so.
- The trailer mirrors the structure of IEC 62351-6 (extension after the APDU, length in Reserved1) but is not its byte-exact encoding. Neither IEC 62351-9 GDOI nor group-key management is implemented. The handshake is pairwise (publisher and one subscriber), whereas GOOSE is multicast and needs a group-key distribution step.
- The replay window is strictly monotonic. Real deployments also need handling of publisher restarts and key rollover (stNum/sqNum semantics, key lifetimes).
- Classical timings go through OpenSSL 3.0's EVP layer. Leaner implementations would narrow the gap to ML-KEM.
- The IEEE papers were assessed from abstracts only.
- 3 trials on one machine. There was no long-duration soak test and no physical-network fault injection.

## 12. Research contributions

1. An open, modular C prototype that integrates libiec61850 with liboqs and OpenSSL. It provides a PQC, classical and hybrid authenticated session plus IEC 62351-6-style per-frame protection with replay protection, and is verified by 80 automated security tests.
2. A side-by-side measurement of ML-KEM-768 + ML-DSA-65 against ECDH/ECDSA P-256 (and X25519/Ed25519, hybrid) for GOOSE session establishment, covering CPU time, wall-clock time over a real kernel network path, and bytes on the wire.
3. One-way GOOSE transfer-time measurements decomposed into publisher, network and subscriber stages, with p95/p99/max, jitter, deadline compliance and per-miss attribution. These show that the crypto cost is under 1 µs per frame and that the residual deadline misses come from the platform.
4. Measured evidence that per-frame ML-DSA-65 cannot be carried in a standard GOOSE frame. This supports keeping PQC public-key operations in the control plane.

## 13. Future enhancements

- Run on IED-class hardware (ARM Cortex-A53/A72, e.g. Raspberry Pi 4/5) with a physical switch and two machines synchronised by PTP. Compare with KIT's Raspberry Pi 5 numbers.
- Run on a PREEMPT_RT kernel with isolated cores, to test hard 3 ms compliance.
- Use group keying: a PQC-authenticated GDOI-style key distribution centre (IEC 62351-9) for multicast subscribers, with key rollover.
- Measure ML-KEM-512 and ML-DSA-44, and FN-DSA (FALCON) for per-frame signatures that fit in one frame.
- Implement the byte-exact IEC 62351-6 extension, and test interoperability with commercial IEDs.
- Add R-GOOSE (routable, IEC 61850-90-5) and Sampled Values (4 kHz streams, tighter budget).

## 14. References

1. M. Gstür, M. Ramadan, V. Hagenmeyer, "Quantum-Resistant Crypto-Agile Inline Authentication and Encryption Framework for IEC 61850 Digital Substations," ACM Sustainability Week Companion '26, 2026. https://publikationen.bibliothek.kit.edu/1000194715/183997169
2. M. Rodríguez, J. Lázaro, U. Bidarte, J. Jiménez, A. Astarloa, "A Fixed-Latency Architecture to Secure GOOSE and Sampled Value Messages in Substation Systems," IEEE Access, vol. 9, pp. 51646–51658, 2021. https://doi.org/10.1109/ACCESS.2021.3069088
3. S. M. S. Hussain, M. A. Aftab, M. Zaery, S. M. Amrr, C. Konstantinou, M. A. Abido, "FALCON based Quantum Attack Secure Digital Signature Scheme for IEC 61850 GOOSE Messages," IEEE IAS Annual Meeting, 2024. https://doi.org/10.1109/IAS55788.2024.11023830
4. NIST FIPS 203, Module-Lattice-Based Key-Encapsulation Mechanism Standard, 2024.
5. NIST FIPS 204, Module-Lattice-Based Digital Signature Standard, 2024.
6. IEC 62351-6:2020, Security for IEC 61850; IEC 62351-9, Cyber security key management; IEC 61850-5, Communication requirements for functions and device models.
7. Open Quantum Safe, liboqs. https://github.com/open-quantum-safe/liboqs
8. MZ Automation, libiec61850. https://github.com/mz-automation/libiec61850
