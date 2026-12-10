# Changelog

All notable changes to this project. Format based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [1.1.0] - 2026-12-10

### Added
- `backend/tests/unit_tests.c`: 19 known-answer and round-trip tests (RFC 5869 HKDF, RFC 4231 HMAC, GCM test case 1,
  KEM/signature round trips, frame round trip and replay rejection per protection mode).
- `make test` target; GitHub Actions workflow (`.github/workflows/ci.yml`) that builds pinned dependencies, runs both test
  suites and a 500-frame veth smoke test.
- Documentation under `docs/`: `research/` (report, overview, results analysis with figures, limitations, future work),
  `methodology/`, `architecture/` (6 pages, 7 Mermaid diagrams with rendered PNGs), `technical-documentation/`
  (implementation, algorithms, API, configuration and deployment, testing, security/threat model), and real dashboard
  screenshots in `docs/screenshots/`.
- `scripts/make_figures.py`: result figures drawn only from `results/csv` and `results/raw/frames`.
- `CITATION.cff`, `CONTRIBUTING.md`, `SECURITY.md`, this changelog, README banner.
- `LICENSE`: GNU GPL v3.0.

### Changed
- README rewritten as a full project description (overview, proposed solution, feature status, technology stack,
  algorithms, workflow, screenshots, results, baseline comparison); WSL2 quick start kept.
- Dashboard: log-scale bar charts start at a data-derived minimum; tail-latency chart labels shortened and explained.

### Fixed
- Unused-variable warning for `ds_names` in `goose_util.h`.

### Removed
- `docs/img/` (older screenshots, replaced by `docs/screenshots/`).

### Moved
- `docs/REPORT.md` → `docs/research/REPORT.md`.

## [1.0.3] - 2026-12-10
### Added
- `goose_e2e --version` (build date, HKDF implementation, OpenSSL and liboqs runtime); binary version shown by `live_server.py`.

## [1.0.2] - 2026-12-10
### Fixed
- `hkdf` failure on OpenSSL 3.5 (Ubuntu 26.04): HKDF reimplemented per RFC 5869 on HMAC.
- `setup_net.sh` recreates a stale `pqcsub` network namespace.

## [1.0.1] - 2026-12-10
### Fixed
- Dashboard `results.json: HTTP 404` on fresh clones (served by `live_server.py`, copied into the build).
### Added
- `scripts/build_deps.sh` with pinned liboqs and libiec61850 commits; WSL2 quick start.

## [1.0.0] - 2026-12-10
### Added
- Initial prototype: ML-KEM/ML-DSA, classical and hybrid sessions; HMAC/GMAC per-frame protection; experiments A–E;
  React + Recharts dashboard; research report.
