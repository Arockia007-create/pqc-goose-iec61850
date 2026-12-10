# Testing methodology

## Test suites

| Suite | Source | Count | Command | Needs |
|---|---|---|---|---|
| Unit / known-answer | `backend/tests/unit_tests.c` | 19 | `./bin/unit_tests` | nothing |
| Security (Experiment E) | `backend/tests/security_tests.c` | 80 | `sudo ./bin/security_tests` | raw socket on `lo` |
| End-to-end smoke | `.github/workflows/ci.yml` | 1 run | `sudo ATTACK_EVERY=100 ./bin/goose_e2e veth0 veth1 1 0 500 1000` | veth pair |

`make test` runs the first two. Each test prints `PASS`/`FAIL`, the suite prints a `# n/m ... passed` line, and the
exit code is non-zero if any test fails.

## Unit tests (19)

| Group | Tests | Reference |
|---|---|---|
| HKDF-SHA256 | RFC 5869 test case 1 (salt + info) and case 3 (no salt, no info) | RFC 5869 Appendix A |
| HMAC-SHA256-128 | RFC 4231 test case 2 truncated to 128 bits; verify accepts correct tag; verify rejects modified tag | RFC 4231 |
| AES-128-GMAC | GCM test case 1 (zero key, empty input) tag `58e2fccefa7e3061367f1d57a4e7455a` | McGrew & Viega, GCM spec |
| Key establishment | X25519, ECDH-P256, ML-KEM-768, X25519+ML-KEM-768: both sides derive the same secret | round trip |
| Signatures | Ed25519, ECDSA-P256, ML-DSA-65, Ed25519+ML-DSA-65: verify, and reject a modified message | round trip |
| Frame protection | HMAC, GMAC, Ed25519, ECDSA, ML-DSA-65 per frame: round trip and replay rejected | round trip |

Known-answer tests pin the primitives to published vectors, so a library or build change that alters a result (as OpenSSL 3.5 did for the old HKDF code path) fails the suite.

## Security tests (80)

Results: [`results/csv/expE_security_tests.csv`](../../results/csv/expE_security_tests.csv).

**Handshake, 4 configurations × 5 = 20:** valid handshake; tampered responder signature; tampered KEM ciphertext / ECDH
share in transit; impostor with a valid but unprovisioned key; tampered initiator signature. Faults are injected through
`handshake_fault` (1–4).

**Frames, 5 protection modes × 12 = 60:**

| # | Case | Expected verdict |
|---|---|---|
| 1 | 1,000 valid frames | all accepted and parsed by libiec61850 |
| 2 | APDU bit flip | `bad_tag` |
| 3 | modified APPID | `bad_tag` |
| 4 | invalid tag | `bad_tag` |
| 5 | forged sequence number | `bad_tag` |
| 6 | genuine frame after the attacks | accepted |
| 7 | replay of the last accepted frame | `replay` |
| 8 | replay of an older frame | `replay` |
| 9 | frame from another session with the same key id | `bad_tag` |
| 10 | stale key id | `wrong_session` |
| 11 | unauthenticated frame (no trailer) | `malformed` |
| 12 | truncated frame | `malformed` |

## On-the-wire attack injection (Experiment D)

With `ATTACK_EVERY=n`, `goose_e2e` injects a replay, a tampered frame, a wrong-session frame and an unauthenticated frame
every n legitimate frames, on the real link. The `SUMMARY` reports `attacks_injected`, `rejected` per reason and
`duplicates_accepted`, which must be 0.

## Continuous integration

`.github/workflows/ci.yml` (ubuntu-24.04): install toolchain → restore cached `deps/` keyed on `build_deps.sh` and
`patches/` → build → unit tests → security tests → 500-frame veth smoke test. First GitHub run on PR #1: passed.

## Not covered

No fuzzing of the frame parser, no coverage measurement, no sanitizer (ASan/UBSan) build in CI, no interoperability tests
with third-party IEC 62351-6 implementations.
