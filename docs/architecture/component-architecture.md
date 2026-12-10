# Component architecture

![Component architecture](img/component-architecture.png)

<details><summary>Mermaid source (renders on GitHub)</summary>

```mermaid
flowchart TB
  subgraph EXT["External libraries, pinned by scripts/build_deps.sh"]
    direction LR
    OQS["liboqs e4d6d6c<br/>ML-KEM-768, ML-DSA-65"] ~~~ SSL
    SSL["OpenSSL 3 libcrypto<br/>ECDH, X25519, ECDSA, Ed25519,<br/>HMAC, AES-GCM, SHA-256"] ~~~ IEC
    IEC["libiec61850 6e265c5<br/>+ GoosePublisher_encode patch"]
  end
  subgraph CORE["Core library code: backend/"]
    direction LR
    CRY["crypto/crypto.c<br/>kex_alg_t, sig_alg_t,<br/>mac_ctx_t, hkdf_sha256"]
    HSK["crypto/handshake.c<br/>handshake_run,<br/>handshake_fault"]
    SEC["security/secure_goose.c<br/>sec_new, goose_protect,<br/>goose_unprotect"]
    GU["communication/goose_util.h<br/>pub_create, data sets"]
    COMMON["common.h<br/>now_ns, compute_stats"]
    CRY --> HSK
    CRY --> SEC
  end
  subgraph BIN["Executables: bin/"]
    direction LR
    BC["bench_crypto<br/>Exp. A, B"] ~~~ HN
    HN["handshake_net<br/>Exp. A+B over TCP"] ~~~ BM
    BM["bench_mac<br/>Exp. C"] ~~~ E2E
    E2E["goose_e2e<br/>Exp. D + attacks"] ~~~ ST
    ST["security_tests<br/>Exp. E"] ~~~ UT
    UT["unit_tests<br/>KATs"]
  end
  subgraph TOOLS["Orchestration and presentation: scripts/, frontend/"]
    direction LR
    NET["setup_net.sh"] --> RUN["run_all.sh"] --> AGG["aggregate.py<br/>capture_env.py"] --> LS["live_server.py<br/>:8061"] --> UI["React dashboard<br/>App.jsx, charts.jsx,<br/>ui.jsx, data.js"]
  end
  EXT -- "linked statically (liboqs, libiec61850)<br/>and dynamically (libcrypto)" --> CORE
  CORE -- "compiled into every binary" --> BIN
  TOOLS -- "run_all.sh and POST /api/run execute" --> BIN
```
</details>

## Layers

| Layer | Component | Depends on | Responsibility |
|---|---|---|---|
| External | liboqs (`e4d6d6c`) | – | ML-KEM-768 encapsulation, ML-DSA-65 signatures (static library) |
| External | OpenSSL 3 libcrypto | – | ECDH P-256, X25519, ECDSA P-256, Ed25519, HMAC-SHA256, AES-GCM, SHA-256, CSPRNG (shared library) |
| External | libiec61850 (`6e265c5` + patch) | – | GOOSE BER encoding, `GooseReceiver` parsing (static library) |
| Core | `backend/common.h` | libc | `now_ns()` (CLOCK_MONOTONIC), `compute_stats()`, CSV printing |
| Core | `backend/crypto/crypto.c` | liboqs, OpenSSL | Uniform algorithm objects `kex_alg_t`, `sig_alg_t`, `mac_ctx_t`; RFC 5869 `hkdf_sha256` |
| Core | `backend/crypto/handshake.c` | crypto.c | 3-message authenticated key establishment, key confirmation, fault injection |
| Core | `backend/security/secure_goose.c` | crypto.c, common.h | Trailer encode/verify, replay window, rejection codes |
| Core | `backend/communication/goose_util.h` | libiec61850 | Publisher set-up and the trip / medium / large data sets |
| Binary | `bench_crypto` | crypto, handshake | Experiments A and B, in-process handshakes |
| Binary | `handshake_net` | crypto, handshake | Handshake over TCP into netns `pqcsub` |
| Binary | `bench_mac` | secure_goose, goose_util | Experiment C: per-frame cost on real frames |
| Binary | `goose_e2e` | all core modules | Experiment D: publisher and subscriber threads, attack injection |
| Binary | `security_tests` | all core modules | Experiment E: 80 attack cases |
| Binary | `unit_tests` | crypto, secure_goose | 19 known-answer and round-trip tests |
| Tooling | `scripts/*.sh`, `scripts/*.py` | binaries | Network set-up, runs, aggregation, HTTP server |
| Presentation | `frontend/` | `results.json`, `/api/*` | Dashboard sections A–H |

All binaries are built by one generic `Makefile` rule that compiles the binary's own `.c` file together with
`crypto.c`, `handshake.c` and `secure_goose.c`.
