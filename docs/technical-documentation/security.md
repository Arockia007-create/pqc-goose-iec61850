# Security considerations and threat model

The repository-level policy and vulnerability reporting are in [../../SECURITY.md](../../SECURITY.md).
This page describes what the prototype protects against, how, and what it does not cover.

## Assets

- Integrity and authenticity of GOOSE trip and status messages.
- Freshness: an old trip must not be replayable.
- Long-term device identities (signature keys) and session keys.

## Adversary

| Capability | In scope | How it is tested |
|---|---|---|
| Inject, modify, truncate frames on the station bus | yes | Experiment E cases 2–5, 11–12; on-wire injection in Experiment D |
| Replay recent or old frames | yes | cases 7–8; on-wire replays |
| Replay frames from an earlier session | yes | cases 9–10 |
| Tamper with or impersonate during the handshake | yes | handshake faults 1–4 |
| Record today, break classical public-key crypto later with a quantum computer | yes (motivation) | design: ML-KEM-768 + ML-DSA-65 session |
| Compromise an IED and steal its keys | no | – |
| Denial of service (flooding, jamming) | no | – |
| Side channels (timing beyond tag comparison, power, EM) | no | – |
| Confidentiality of GOOSE content | no (GOOSE is normally authenticated, not encrypted) | – |

## Controls

| Control | Implementation |
|---|---|
| Mutual authentication of the session | ML-DSA-65 (or ECDSA/Ed25519) signatures over the transcript |
| Quantum-resistant key agreement | ML-KEM-768 (hybrid X25519 + ML-KEM-768 optional) |
| Key confirmation | `fin_A = HMAC(K, "finished" ‖ transcript hash)` |
| Per-frame integrity and origin | 128-bit HMAC-SHA256 or AES-128-GMAC tag over the whole frame minus 802.1Q |
| Replay and reordering protection | strictly increasing 64-bit `secSeq`, checked after the tag |
| Session separation | key id in the trailer and session-specific keys |
| Nonce safety for GMAC | IV = per-session salt ‖ `secSeq`, never repeated under one key |
| Constant-time tag check | `CRYPTO_memcmp` |
| Fail closed | any failure returns a negative `SECERR_*` code; the frame never reaches libiec61850 |

Symmetric 128-bit tags remain adequate against quantum adversaries at this strength (Grover's algorithm only halves the
effective key search), so only the public-key part of IEC 62351 needs replacing.

## Known gaps

- No PKI: long-term keys are generated in memory and treated as provisioned.
- Pairwise sessions only; GOOSE multicast needs group keys (IEC 62351-9 GDOI) and rollover.
- Publisher restart resets `secSeq` and would be rejected as a replay until a new session is set up.
- The trailer is IEC 62351-6-like, not byte-exact; no interoperability testing.
- The frame parser has not been fuzzed.
- `live_server.py` exposes `POST /api/run` (runs a root process) without authentication; it binds to localhost by default.
