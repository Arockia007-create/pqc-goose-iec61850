# Screenshots

All images are real captures; nothing is mocked or edited.

- **Dashboard and experiment screenshots** were taken with headless Chrome (Playwright, 1440×900 viewport, device scale 1.5)
  of the dashboard served by `scripts/live_server.py` on the cloud VM described in
  [docs/experimental-setup.md](../docs/experimental-setup.md), on 2026-12-10.
- Panels badged **MEASURED · BENCHMARK** or **RECORDED RUN · REPLAYED** show `results/results.json` (the published runs).
- Panels badged **LIVE · MEASURED NOW** show a single live run started with *Run live measurement* (HMAC-SHA256-128, trip
  data set, ML-KEM-768 + ML-DSA-65, 3,000 frames at 1 ms) on the same VM: 0 lost, 120/120 attack frames rejected,
  p99 219.5 µs, max 4,311.7 µs, 2 frames over 3 ms (99.93 %). Live numbers change on every run.
- **Architecture images** are rendered from the Mermaid sources in [`../diagrams/`](../diagrams/) with `@mermaid-js/mermaid-cli`.

| Folder | File | Content |
|---|---|---|
| `dashboard/` | `01_main_dashboard_recorded.png` | Sections A–B with the recorded benchmark |
| `dashboard/` | `02_live_measurement_hmac_pqc.png` | Sections A–B after a live run |
| `dashboard/` | `08_research_results.png` | Section H: research summary |
| `experiments/` | `03_pqc_vs_classical_benchmarks.png` | Section C: ML-KEM/ML-DSA vs ECDH/ECDSA, handshake cost and size |
| `experiments/` | `04_per_frame_authentication.png` | Section D: per-frame tag cost and frame size |
| `experiments/` | `06_security_monitoring.png` | Section F: security tests and attack rejection |
| `analytics/` | `05_deadline_analysis.png` | Section E: 3 ms deadline, miss attribution (recorded) |
| `analytics/` | `07_performance_analytics.png` | Section G: distribution, CPU, memory, throughput |
| `analytics/` | `09_live_deadline_hmac_pqc.png` | Section E after the live run |
| `architecture/` | `*.png` | Rendered Mermaid diagrams |

To regenerate the diagram images:

```bash
npx -p @mermaid-js/mermaid-cli mmdc -i diagrams/architecture.mmd -o screenshots/architecture/architecture.png -b white -s 2
```
