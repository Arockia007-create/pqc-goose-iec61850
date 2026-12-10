# Measured results

Generated from `results/raw/` by `scripts/aggregate.py`. 3 trials per micro-benchmark; values are the median over trials of each statistic. All times in microseconds (µs).

Environment: Intel(R) Xeon(R) Processor @ 2.30GHz, 4 vCPU, Ubuntu 24.04.5 LTS, kernel 6.18.44-fc-v1478, gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0, `-O2 -g -Wall -Wextra -Wno-unused-function`, OpenSSL 3.0.13 30 Jan 2024, liboqs 0.18.0-dev (e4d6d6c), libiec61850 6e265c5. cloud VM (Firecracker-style microVM); links are Linux veth pairs, not physical NICs.

## Experiment A: key establishment

| Algorithm | keygen | encaps | decaps | sum | p99 encaps | public key (B) | ciphertext (B) |
|---|---|---|---|---|---|---|---|
| X25519 | 33.8 | 66.7 | 32.8 | 133.4 | 130.0 | 32 | 32 |
| ECDH-P256 | 25.6 | 134.8 | 109.4 | 269.8 | 215.6 | 65 | 65 |
| ML-KEM-768 | 7.0 | 7.6 | 9.0 | 23.6 | 20.9 | 1184 | 1088 |
| X25519+ML-KEM-768 | 41.2 | 74.8 | 42.4 | 158.4 | 110.7 | 1216 | 1120 |

For ECDH, 'encaps' = generate an ephemeral key + derive; 'ciphertext' = the ephemeral public key.

## Experiment B: signatures (device authentication)

| Algorithm | keygen | sign | verify | p99 sign | p99 verify | public key (B) | signature (B) |
|---|---|---|---|---|---|---|---|
| Ed25519 | 34.5 | 33.6 | 90.0 | 57.1 | 155.6 | 32 | 64 |
| ECDSA-P256 | 25.5 | 21.5 | 61.8 | 40.0 | 88.2 | 65 | 72 |
| ML-DSA-65 | 23.8 | 66.5 | 23.6 | 273.7 | 41.7 | 1952 | 3309 |
| Ed25519+ML-DSA-65 | 59.1 | 102.2 | 115.0 | 308.5 | 183.5 | 1984 | 3373 |

## Session establishment (mutually authenticated handshake)

| Configuration | CPU total median | CPU p99 | TCP loopback median | TCP veth median | TCP veth p99 | bytes on wire |
|---|---|---|---|---|---|---|
| Classical X25519 + Ed25519 | 410.0 | 692.2 | 489.5 | 500.6 | 733.5 | 288 |
| Classical ECDH-P256 + ECDSA-P256 | 474.1 | 778.2 | 651.3 | 618.0 | 1058.1 | 368 |
| PQC ML-KEM-768 + ML-DSA-65 | 248.4 | 505.2 | 327.2 | 379.9 | 846.0 | 8986 |
| Hybrid X25519+ML-KEM-768 + Ed25519+ML-DSA-65 | 651.8 | 1207.2 | 865.5 | 818.6 | 1403.4 | 9178 |

## Experiment C: per-frame protection (libiec61850 frames)

| Data set | Protection | frame (B) | +B | ≤1500 B MTU | tag | verify | publisher (encode+tag) | subscriber (verify+parse) |
|---|---|---|---|---|---|---|---|---|
| trip (3 values) | none | 183 | 0 | yes | 0.03 | 0.03 | 0.15 | 0.20 |
| trip (3 values) | HMAC-SHA256-128 | 211 | 28 | yes | 0.33 | 0.33 | 0.47 | 0.52 |
| trip (3 values) | AES-128-GMAC | 211 | 28 | yes | 0.18 | 0.18 | 0.32 | 0.36 |
| trip (3 values) | Ed25519-per-frame | 259 | 76 | yes | 34.09 | 90.36 | 34.29 | 90.61 |
| trip (3 values) | ECDSA-P256-per-frame | 267 | 84 | yes | 21.56 | 61.82 | 21.74 | 62.06 |
| trip (3 values) | ML-DSA-65-per-frame | 3504 | 3321 | **no** | 65.93 | 23.68 | 66.12 | 23.93 |
| medium (24 values) | none | 311 | 0 | yes | 0.03 | 0.03 | 0.32 | 0.32 |
| medium (24 values) | HMAC-SHA256-128 | 339 | 28 | yes | 0.40 | 0.40 | 0.71 | 0.71 |
| medium (24 values) | AES-128-GMAC | 339 | 28 | yes | 0.19 | 0.19 | 0.49 | 0.50 |
| medium (24 values) | Ed25519-per-frame | 387 | 76 | yes | 34.38 | 90.42 | 34.81 | 90.83 |
| medium (24 values) | ECDSA-P256-per-frame | 395 | 84 | yes | 21.55 | 61.73 | 21.96 | 62.13 |
| medium (24 values) | ML-DSA-65-per-frame | 3632 | 3321 | **no** | 65.23 | 23.71 | 65.89 | 24.18 |
| large (120 values) | none | 1048 | 0 | yes | 0.03 | 0.03 | 1.22 | 0.85 |
| large (120 values) | HMAC-SHA256-128 | 1076 | 28 | yes | 0.77 | 0.77 | 2.00 | 1.63 |
| large (120 values) | AES-128-GMAC | 1076 | 28 | yes | 0.22 | 0.23 | 1.47 | 1.11 |
| large (120 values) | Ed25519-per-frame | 1124 | 76 | yes | 36.27 | 91.53 | 37.99 | 92.53 |
| large (120 values) | ECDSA-P256-per-frame | 1132 | 84 | yes | 21.99 | 62.18 | 23.66 | 63.16 |
| large (120 values) | ML-DSA-65-per-frame | 4369 | 3321 | **no** | 69.57 | 25.45 | 71.42 | 26.45 |

## Experiment D: end-to-end GOOSE transfer time over the veth link (3 ms budget)

| Run | Protection | Data set | Variant | sent | lost | median | p95 | p99 | max | jitter | misses > 3 ms | within 3 ms | throughput (frames/s) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| m0_d0 | none | trip (3 values) | baseline | 15000 | 0 | 30.6 | 79.9 | 289.7 | 6674.1 | 26.5 | 11 | 99.93 % | 1000 |
| m0_d0_maxrate | none | trip (3 values) | maxrate | 50000 | 0 | 5.9 | 22.6 | 37.4 | 89.4 | 0.8 | 0 | 100.00 % | 531397 |
| m0_d1 | none | medium (24 values) | baseline | 15000 | 0 | 41.7 | 81.3 | 123.8 | 2891.1 | 13.8 | 0 | 100.00 % | 1000 |
| m0_d2 | none | large (120 values) | baseline | 15000 | 0 | 37.2 | 84.3 | 124.5 | 9390.0 | 17.0 | 3 | 99.98 % | 1000 |
| m1_d0 | HMAC-SHA256-128 | trip (3 values) | baseline | 15000 | 0 | 38.6 | 85.0 | 134.0 | 2963.7 | 17.4 | 0 | 100.00 % | 1000 |
| m1_d0_classic | HMAC-SHA256-128 | trip (3 values) | classic | 5000 | 0 | 40.6 | 98.3 | 109.9 | 2007.1 | 13.3 | 0 | 100.00 % | 1000 |
| m1_d0_load | HMAC-SHA256-128 | trip (3 values) | load | 5000 | 0 | 24.1 | 48.8 | 153.7 | 3961.1 | 15.4 | 11 | 99.78 % | 1000 |
| m1_d0_loadrt | HMAC-SHA256-128 | trip (3 values) | loadrt | 15000 | 0 | 30.7 | 72.1 | 117.2 | 3276.8 | 12.1 | 1 | 99.99 % | 1000 |
| m1_d0_maxrate | HMAC-SHA256-128 | trip (3 values) | maxrate | 50000 | 0 | 5.5 | 28.9 | 142.0 | 801.2 | 1.5 | 0 | 100.00 % | 397479 |
| m1_d0_rt | HMAC-SHA256-128 | trip (3 values) | rt | 15000 | 0 | 37.2 | 83.9 | 118.1 | 2496.0 | 15.0 | 0 | 100.00 % | 1000 |
| m1_d1 | HMAC-SHA256-128 | medium (24 values) | baseline | 15000 | 0 | 36.1 | 89.3 | 127.7 | 2881.8 | 14.4 | 0 | 100.00 % | 1000 |
| m1_d2 | HMAC-SHA256-128 | large (120 values) | baseline | 15000 | 0 | 39.6 | 87.5 | 137.0 | 1995.7 | 14.6 | 0 | 100.00 % | 1000 |
| m2_d0 | AES-128-GMAC | trip (3 values) | baseline | 15000 | 0 | 46.9 | 95.2 | 140.9 | 3847.7 | 15.7 | 3 | 99.98 % | 1000 |
| m2_d0_classic | AES-128-GMAC | trip (3 values) | classic | 5000 | 0 | 37.1 | 69.5 | 107.5 | 732.7 | 11.0 | 0 | 100.00 % | 1000 |
| m2_d0_load | AES-128-GMAC | trip (3 values) | load | 5000 | 0 | 22.8 | 53.9 | 1240.0 | 3326.8 | 28.1 | 15 | 99.70 % | 1000 |
| m2_d0_loadrt | AES-128-GMAC | trip (3 values) | loadrt | 15000 | 0 | 27.7 | 54.5 | 93.8 | 24275.6 | 12.1 | 26 | 99.83 % | 1000 |
| m2_d0_maxrate | AES-128-GMAC | trip (3 values) | maxrate | 50000 | 0 | 4.7 | 19.1 | 126.9 | 1192.3 | 1.8 | 0 | 100.00 % | 405867 |
| m2_d0_rt | AES-128-GMAC | trip (3 values) | rt | 15000 | 0 | 36.7 | 87.2 | 154.8 | 2119.8 | 18.9 | 0 | 100.00 % | 1000 |
| m2_d1 | AES-128-GMAC | medium (24 values) | baseline | 15000 | 0 | 35.6 | 98.9 | 157.2 | 2318.1 | 15.9 | 0 | 100.00 % | 1000 |
| m2_d2 | AES-128-GMAC | large (120 values) | baseline | 15000 | 0 | 41.9 | 95.7 | 134.3 | 2415.9 | 18.8 | 0 | 100.00 % | 1000 |
| m3_d0 | Ed25519-per-frame | trip (3 values) | baseline | 15000 | 0 | 206.2 | 317.3 | 393.1 | 21132.8 | 29.4 | 25 | 99.83 % | 1000 |
| m3_d1 | Ed25519-per-frame | medium (24 values) | baseline | 15000 | 0 | 226.5 | 337.5 | 380.1 | 2583.0 | 19.5 | 0 | 100.00 % | 1000 |
| m3_d2 | Ed25519-per-frame | large (120 values) | baseline | 15000 | 0 | 203.5 | 336.9 | 408.2 | 3628.6 | 33.2 | 1 | 99.99 % | 1000 |
| m4_d0 | ECDSA-P256-per-frame | trip (3 values) | baseline | 15000 | 0 | 149.3 | 237.2 | 319.4 | 5064.4 | 28.1 | 3 | 99.98 % | 1000 |
| m4_d1 | ECDSA-P256-per-frame | medium (24 values) | baseline | 15000 | 0 | 154.1 | 231.4 | 314.6 | 3076.1 | 28.7 | 2 | 99.99 % | 1000 |
| m4_d2 | ECDSA-P256-per-frame | large (120 values) | baseline | 15000 | 0 | 137.1 | 243.7 | 317.8 | 9476.5 | 25.4 | 4 | 99.97 % | 1000 |
| m5_d0_jumbo | ML-DSA-65-per-frame | trip (3 values) | jumbo | 2000 | 0 | 176.9 | 319.9 | 440.2 | 3080.1 | 68.3 | 1 | 99.95 % | 500 |
| m5_d0_mtu1500 | ML-DSA-65-per-frame | trip (3 values) | mtu1500 | 500 | 500 | – | – | – | – | – | – | 0.00 % | – |
| m5_d2_jumbo | ML-DSA-65-per-frame | large (120 values) | jumbo | 2000 | 0 | 184.6 | 376.1 | 533.5 | 2587.9 | 78.8 | 0 | 100.00 % | 500 |

## Experiment E: security tests

80/80 tests passed.

| Suite | Test | Expected | Observed | Result |
|---|---|---|---|---|
| handshake ML-KEM-768+ML-DSA-65 | valid handshake | session established | session established | PASS |
| handshake ML-KEM-768+ML-DSA-65 | tampered responder signature | session rejected | session rejected | PASS |
| handshake ML-KEM-768+ML-DSA-65 | tampered KEM ciphertext / ECDH share | session rejected | session rejected | PASS |
| handshake ML-KEM-768+ML-DSA-65 | impostor responder (unprovisioned key) | session rejected | session rejected | PASS |
| handshake ML-KEM-768+ML-DSA-65 | tampered initiator signature | session rejected | session rejected | PASS |
| handshake ECDH-P256+ECDSA-P256 | valid handshake | session established | session established | PASS |
| handshake ECDH-P256+ECDSA-P256 | tampered responder signature | session rejected | session rejected | PASS |
| handshake ECDH-P256+ECDSA-P256 | tampered KEM ciphertext / ECDH share | session rejected | session rejected | PASS |
| handshake ECDH-P256+ECDSA-P256 | impostor responder (unprovisioned key) | session rejected | session rejected | PASS |
| handshake ECDH-P256+ECDSA-P256 | tampered initiator signature | session rejected | session rejected | PASS |
| handshake X25519+Ed25519 | valid handshake | session established | session established | PASS |
| handshake X25519+Ed25519 | tampered responder signature | session rejected | session rejected | PASS |
| handshake X25519+Ed25519 | tampered KEM ciphertext / ECDH share | session rejected | session rejected | PASS |
| handshake X25519+Ed25519 | impostor responder (unprovisioned key) | session rejected | session rejected | PASS |
| handshake X25519+Ed25519 | tampered initiator signature | session rejected | session rejected | PASS |
| handshake hybrid | valid handshake | session established | session established | PASS |
| handshake hybrid | tampered responder signature | session rejected | session rejected | PASS |
| handshake hybrid | tampered KEM ciphertext / ECDH share | session rejected | session rejected | PASS |
| handshake hybrid | impostor responder (unprovisioned key) | session rejected | session rejected | PASS |
| handshake hybrid | tampered initiator signature | session rejected | session rejected | PASS |
| HMAC-SHA256-128 | valid frames | 1000/1000 accepted; 1000 parsed | 1000/1000 accepted; 1000 parsed | PASS |
| HMAC-SHA256-128 | modified payload (APDU bit flip) | bad_tag | bad_tag | PASS |
| HMAC-SHA256-128 | modified GOOSE header (APPID) | bad_tag | bad_tag | PASS |
| HMAC-SHA256-128 | invalid tag | bad_tag | bad_tag | PASS |
| HMAC-SHA256-128 | forged sequence number | bad_tag | bad_tag | PASS |
| HMAC-SHA256-128 | genuine frame after attacks | accepted | accepted | PASS |
| HMAC-SHA256-128 | replay of accepted frame | replay | replay | PASS |
| HMAC-SHA256-128 | replay of older frame | replay | replay | PASS |
| HMAC-SHA256-128 | frame from other session (same key id) | bad_tag | bad_tag | PASS |
| HMAC-SHA256-128 | frame with stale key id | wrong_session | wrong_session | PASS |
| HMAC-SHA256-128 | unauthenticated frame (no trailer) | malformed | malformed | PASS |
| HMAC-SHA256-128 | truncated frame | malformed | malformed | PASS |
| AES-128-GMAC | valid frames | 1000/1000 accepted; 1000 parsed | 1000/1000 accepted; 1000 parsed | PASS |
| AES-128-GMAC | modified payload (APDU bit flip) | bad_tag | bad_tag | PASS |
| AES-128-GMAC | modified GOOSE header (APPID) | bad_tag | bad_tag | PASS |
| AES-128-GMAC | invalid tag | bad_tag | bad_tag | PASS |
| AES-128-GMAC | forged sequence number | bad_tag | bad_tag | PASS |
| AES-128-GMAC | genuine frame after attacks | accepted | accepted | PASS |
| AES-128-GMAC | replay of accepted frame | replay | replay | PASS |
| AES-128-GMAC | replay of older frame | replay | replay | PASS |
| AES-128-GMAC | frame from other session (same key id) | bad_tag | bad_tag | PASS |
| AES-128-GMAC | frame with stale key id | wrong_session | wrong_session | PASS |
| AES-128-GMAC | unauthenticated frame (no trailer) | malformed | malformed | PASS |
| AES-128-GMAC | truncated frame | malformed | malformed | PASS |
| Ed25519-per-frame | valid frames | 1000/1000 accepted; 1000 parsed | 1000/1000 accepted; 1000 parsed | PASS |
| Ed25519-per-frame | modified payload (APDU bit flip) | bad_tag | bad_tag | PASS |
| Ed25519-per-frame | modified GOOSE header (APPID) | bad_tag | bad_tag | PASS |
| Ed25519-per-frame | invalid tag | bad_tag | bad_tag | PASS |
| Ed25519-per-frame | forged sequence number | bad_tag | bad_tag | PASS |
| Ed25519-per-frame | genuine frame after attacks | accepted | accepted | PASS |
| Ed25519-per-frame | replay of accepted frame | replay | replay | PASS |
| Ed25519-per-frame | replay of older frame | replay | replay | PASS |
| Ed25519-per-frame | frame from other session (same key id) | bad_tag | bad_tag | PASS |
| Ed25519-per-frame | frame with stale key id | wrong_session | wrong_session | PASS |
| Ed25519-per-frame | unauthenticated frame (no trailer) | malformed | malformed | PASS |
| Ed25519-per-frame | truncated frame | malformed | malformed | PASS |
| ECDSA-P256-per-frame | valid frames | 1000/1000 accepted; 1000 parsed | 1000/1000 accepted; 1000 parsed | PASS |
| ECDSA-P256-per-frame | modified payload (APDU bit flip) | bad_tag | bad_tag | PASS |
| ECDSA-P256-per-frame | modified GOOSE header (APPID) | bad_tag | bad_tag | PASS |
| ECDSA-P256-per-frame | invalid tag | bad_tag | bad_tag | PASS |
| ECDSA-P256-per-frame | forged sequence number | bad_tag | bad_tag | PASS |
| ECDSA-P256-per-frame | genuine frame after attacks | accepted | accepted | PASS |
| ECDSA-P256-per-frame | replay of accepted frame | replay | replay | PASS |
| ECDSA-P256-per-frame | replay of older frame | replay | replay | PASS |
| ECDSA-P256-per-frame | frame from other session (same key id) | bad_tag | bad_tag | PASS |
| ECDSA-P256-per-frame | frame with stale key id | wrong_session | wrong_session | PASS |
| ECDSA-P256-per-frame | unauthenticated frame (no trailer) | malformed | malformed | PASS |
| ECDSA-P256-per-frame | truncated frame | malformed | malformed | PASS |
| ML-DSA-65-per-frame | valid frames | 1000/1000 accepted; 1000 parsed | 1000/1000 accepted; 1000 parsed | PASS |
| ML-DSA-65-per-frame | modified payload (APDU bit flip) | bad_tag | bad_tag | PASS |
| ML-DSA-65-per-frame | modified GOOSE header (APPID) | bad_tag | bad_tag | PASS |
| ML-DSA-65-per-frame | invalid tag | bad_tag | bad_tag | PASS |
| ML-DSA-65-per-frame | forged sequence number | bad_tag | bad_tag | PASS |
| ML-DSA-65-per-frame | genuine frame after attacks | accepted | accepted | PASS |
| ML-DSA-65-per-frame | replay of accepted frame | replay | replay | PASS |
| ML-DSA-65-per-frame | replay of older frame | replay | replay | PASS |
| ML-DSA-65-per-frame | frame from other session (same key id) | bad_tag | bad_tag | PASS |
| ML-DSA-65-per-frame | frame with stale key id | wrong_session | wrong_session | PASS |
| ML-DSA-65-per-frame | unauthenticated frame (no trailer) | malformed | malformed | PASS |
| ML-DSA-65-per-frame | truncated frame | malformed | malformed | PASS |
