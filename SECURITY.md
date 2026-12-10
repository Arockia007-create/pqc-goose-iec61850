# Security policy

## Status

This repository is a **research prototype**. It has not been audited, is not certified against IEC 62351, and must not be
used to protect real power-system equipment or protection functions.

## Reporting a vulnerability

Please report suspected vulnerabilities privately through GitHub's
[private vulnerability reporting](https://github.com/Arockia007-create/pqc-goose-iec61850/security/advisories/new)
rather than in a public issue (if that option is not enabled on the repository, contact the maintainer, GitHub user `Arockia007-create`, directly). Include the affected file, a description, and steps to reproduce. You can expect an
acknowledgement within 7 days. Vulnerabilities in liboqs, libiec61850 or OpenSSL should be reported to those projects.

## Known security limitations (by design of the prototype)

- Long-term signature keys are generated in memory for each run; there is no PKI, certificate validation or revocation.
- Pairwise handshake only; no multicast group-key management (IEC 62351-9 GDOI) and no key rollover.
- Replay protection does not handle publisher restarts.
- The security trailer mirrors IEC 62351-6 but is not byte-exact.
- `scripts/live_server.py` exposes `POST /api/run`, which runs `goose_e2e` as root, **without authentication**. It binds to
  `127.0.0.1` by default. Do not run it with `--host 0.0.0.0` on an untrusted network.
- Experiments need root (raw sockets, veth, netns). Run them in a VM or WSL2 instance you control.

## Secrets

The repository contains no keys, credentials or tokens. All key material is generated at run time and never written to disk.
Do not commit `.env` files, private keys or captured traffic from real substations.
