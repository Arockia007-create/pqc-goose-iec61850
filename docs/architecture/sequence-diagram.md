# Sequence diagrams

## Session establishment and per-frame protection

![Handshake sequence](img/sequence-handshake.png)

<details><summary>Mermaid source (renders on GitHub)</summary>

```mermaid
sequenceDiagram
  autonumber
  participant A as Publisher (initiator A)
  participant B as Subscriber (responder B)
  Note over A,B: Long-term signature keys pre-provisioned (ML-DSA-65, ECDSA P-256 or Ed25519), as with IEC 62351-9 certificates
  A->>A: ephemeral keygen (ML-KEM-768, ECDH P-256, X25519 or hybrid)
  A->>B: m1 = epk_A ‖ nonce_A
  B->>B: encapsulate (or ECDH) -> ss
  B->>B: sig_B = Sign(sk_B, H(m1 ‖ m2 ‖ "B"))
  B->>A: m2 = ct_B ‖ nonce_B, sig_B
  A->>A: verify sig_B, decapsulate -> ss
  A->>A: K = HKDF-SHA256(ss, salt = H(m1 ‖ m2), info = "IEC61850 GOOSE group key")
  A->>B: m3 = sig_A = Sign(sk_A, H(m1 ‖ m2 ‖ "A")) ‖ fin_A = HMAC(K, "finished" ‖ H(m1 ‖ m2))
  B->>B: verify sig_A and fin_A (key confirmation)
  Note over A,B: Session established. Frame key = HKDF(K). Data plane uses only symmetric crypto.
  loop every GOOSE frame
    A->>B: frame ‖ trailer(alg, keyId, tagLen, secSeq) ‖ tag (HMAC-SHA256-128, or AES-128-GMAC with IV = salt ‖ secSeq)
    B->>B: verify tag, then require secSeq > last accepted
  end
```
</details>

Message sizes measured for ML-KEM-768 + ML-DSA-65: m1 = 1,216 B, m2 = 4,429 B, m3 = 3,341 B (8,986 B total).
For ECDH-P256 + ECDSA-P256: 97 / 168 / 104 B (368–369 B; DER signatures vary by a byte).

## One experiment run

![Experiment run sequence](img/sequence-experiment-run.png)

<details><summary>Mermaid source (renders on GitHub)</summary>

```mermaid
sequenceDiagram
  autonumber
  participant SH as scripts/run_all.sh
  participant E2E as bin/goose_e2e
  participant HS as handshake.c
  participant SG as secure_goose.c
  participant LIB as libiec61850
  participant NET as veth0/veth1
  participant AGG as scripts/aggregate.py
  participant UI as dashboard (live_server.py)
  SH->>E2E: run(iface, mode, dataset, period, frames)
  E2E->>HS: handshake_run(kex, sig)
  HS-->>E2E: session secret, timings, bytes
  E2E->>SG: sec_new(secret) -> HKDF frame key
  loop every period (1 ms)
    E2E->>LIB: GoosePublisher_encode
    E2E->>SG: protect(frame)
    E2E->>NET: send raw frame
    NET-->>E2E: subscriber thread receives
    E2E->>SG: verify(frame)
    SG-->>E2E: OK or SECERR_*
    E2E->>LIB: GooseReceiver parse + callback
  end
  E2E-->>SH: per-frame CSV + SUMMARY JSON
  SH->>AGG: aggregate trials
  AGG-->>UI: results/results.json
  UI->>E2E: POST /api/run (live mode, root only)
```
</details>
