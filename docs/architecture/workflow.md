# System workflow

The end-to-end workflow from a fresh checkout to published results.

![System workflow](img/workflow.png)

<details><summary>Mermaid source (renders on GitHub)</summary>

```mermaid
flowchart TB
  subgraph BUILD["1. Build"]
    direction LR
    S0["scripts/build_deps.sh<br/>clone pinned liboqs + libiec61850"] --> S0b["apply patches/<br/>install to ./deps"] --> S1["make → bin/*"]
  end
  subgraph VERIFY["2. Verify"]
    direction LR
    T1["bin/unit_tests<br/>19 known-answer tests"] --> T2["bin/security_tests<br/>80 attack cases"]
  end
  subgraph MEASURE["3. Measure (sudo)"]
    direction LR
    N["setup_net.sh<br/>veth + netns"] --> R["run_all.sh<br/>3 trials"] --> X["bench_crypto · handshake_net<br/>bench_mac · goose_e2e (8 variants)"]
  end
  subgraph ANALYSE["4. Analyse"]
    direction LR
    AG["capture_env.py<br/>aggregate.py"] --> J["results.json<br/>results/csv · RESULTS.md"]
  end
  subgraph PRESENT["5. Present"]
    direction LR
    D["dashboard<br/>recorded + live"] --- REP["report, charts,<br/>docs"]
  end
  BUILD --> VERIFY --> MEASURE --> ANALYSE --> PRESENT
```
</details>

| Step | Command | Privileges | Output |
|---|---|---|---|
| 1. Build | `./scripts/build_deps.sh` | user | `deps/`, `bin/*` |
| 2. Verify | `make test` | sudo for security tests | `# 19/19 unit tests passed`, `# 80/80 security tests passed` |
| 3. Network | `sudo ./scripts/setup_net.sh` | root | veth0–5, netns `pqcsub` |
| 3. Measure | `sudo ./scripts/run_all.sh` | root | `results/raw/*` (about 10 minutes) |
| 4. Analyse | run automatically by `run_all.sh` | user | `results/csv/*`, `results/results.json`, `results/RESULTS.md` |
| 5. Present | `cd frontend && npm run build`, then `sudo python3 scripts/live_server.py` | root for live runs | dashboard on `http://localhost:8061/` |
