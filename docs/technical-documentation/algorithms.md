# Algorithms and how they are used

## Summary

| Role | Algorithm | Library | Standard | Where |
|---|---|---|---|---|
| Key establishment (PQC) | ML-KEM-768 | liboqs | FIPS 203, NIST category 3 | `crypto.c` `kex_alg_t` |
| Key establishment (classical) | ECDH P-256, X25519 | OpenSSL | SP 800-56A, RFC 7748 | `crypto.c` |
| Key establishment (hybrid) | X25519 ‖ ML-KEM-768 | both | concatenated secrets, as in draft-ietf-tls-ecdhe-mlkem | `crypto.c` |
| Authentication (PQC) | ML-DSA-65 | liboqs | FIPS 204, category 3 | `crypto.c` `sig_alg_t` |
| Authentication (classical) | ECDSA P-256 / SHA-256, Ed25519 | OpenSSL | FIPS 186-5, RFC 8032 | `crypto.c` |
| Authentication (hybrid) | Ed25519 + ML-DSA-65, both must verify | both | – | `crypto.c` |
| Key derivation | HKDF-SHA256 | own code on OpenSSL HMAC | RFC 5869 | `crypto.c` `hkdf_sha256` |
| Frame authentication | HMAC-SHA256 truncated to 128 bits | OpenSSL | RFC 2104, FIPS 198-1 | `crypto.c` `mac_ctx_t` |
| Frame authentication | AES-128-GMAC | OpenSSL | SP 800-38D | `crypto.c` `mac_ctx_t` |
| Tag comparison | constant-time `CRYPTO_memcmp` | OpenSSL | – | `crypto.c` |
| Hash for transcripts | SHA-256 | OpenSSL | FIPS 180-4 | `handshake.c` |

## 1. Authenticated key establishment (`handshake.c`)

A SIGMA-style protocol in three messages. A is the publisher, B the subscriber.

1. A generates an ephemeral key pair `(esk, epk_A)` and a 32-byte nonce, and sends `m1 = epk_A ‖ nonce_A`.
2. B encapsulates to `epk_A` (or, for ECDH/X25519, generates its own ephemeral key and computes the shared point),
   obtaining `ss` and `ct_B`. B sends `m2 = ct_B ‖ nonce_B` and `sig_B = Sign(sk_B, SHA-256(m1 ‖ m2 ‖ "B"))`.
3. A verifies `sig_B` with B's provisioned public key, decapsulates to `ss`, derives
   `K = HKDF-SHA256(ikm = ss, salt = SHA-256(m1 ‖ m2), info = "IEC61850 GOOSE group key", 32 bytes)`.
4. A sends `m3 = sig_A ‖ fin_A`, with `sig_A = Sign(sk_A, SHA-256(m1 ‖ m2 ‖ "A"))` and `fin_A = HMAC(K, "finished" ‖ SHA-256(m1 ‖ m2))`.
5. B verifies `sig_A` and `fin_A`. The session exists only if both agree on K (key confirmation).

Properties: mutual authentication from the signatures; forward secrecy from the ephemeral KEM/DH key; binding of all
messages through the transcript hash; role separation through the `"A"`/`"B"` labels. Not provided: identity hiding,
formal proof, multicast group keying.

## 2. Frame-key derivation (`secure_goose.c`, `sec_new`)

`k[0..35] = HKDF-SHA256(ikm = K, salt = none, info = "GOOSE frame MAC", 36 bytes)`.
HMAC uses `k[0..31]` as its key; GMAC uses `k[0..15]` as the AES-128 key. `k[32..35]` is the 4-byte GMAC IV salt.

## 3. Per-frame authentication (`goose_protect` / `goose_unprotect`)

Trailer appended after the APDU: `alg(1) ‖ keyId(1) ‖ tagLen(2) ‖ secSeq(8) ‖ tag(tagLen)`.
The GOOSE Length field grows by the trailer size and Reserved1 carries the trailer length.

- **Input to the MAC:** the whole Ethernet frame from destination MAC up to (not including) the tag, minus any 802.1Q
  tag. Addresses, APPID, Length, Reserved fields, the APDU (with stNum/sqNum) and the trailer header are all covered.
- **HMAC-SHA256-128:** `tag = first 16 bytes of HMAC-SHA256(k, input)`.
- **AES-128-GMAC:** `IV = salt(4) ‖ secSeq(8)` (96 bits), `tag = GHASH-based tag with input as AAD and empty plaintext`.
  Because `secSeq` strictly increases per key, an IV never repeats under one key.
- **Replay protection:** `secSeq` is a 64-bit per-session counter; the subscriber keeps the last accepted value and
  accepts only larger values, and only after the tag verified.

## 4. Per-frame signatures (comparison baseline only)

Modes 3–5 replace the MAC with Ed25519, ECDSA P-256 or ML-DSA-65 signatures on the same input. They exist to measure
why this is a poor fit: ML-DSA-65 adds 3,321 bytes and makes 3,504-byte trip frames that cannot cross a 1500-byte link.

## 5. Statistics (`common.h`)

- Percentiles by sorting all samples and taking nearest-rank values (p50, p95, p99, p99.9).
- Jitter (in `goose_e2e`): mean absolute difference between consecutive transfer times (RFC 3550-style).
- Deadline compliance: frames received within 3 ms divided by frames sent; lost frames count as misses.
