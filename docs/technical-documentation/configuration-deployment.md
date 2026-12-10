# Configuration and deployment

## Requirements

| Component | Requirement |
|---|---|
| OS | Linux with veth and network namespaces (tested: Ubuntu 24.04 cloud VM; Ubuntu 26.04 on WSL2 builds and runs) |
| Toolchain | gcc or clang, cmake, ninja, git, `libssl-dev` (OpenSSL 3.0 or later), `iproute2`, Python 3 |
| Dashboard | Node.js 22 (Vite 8) |
| Privileges | root or `CAP_NET_RAW` + `CAP_NET_ADMIN` for raw sockets, veth and netns |

## Build configuration

| Variable | Default | Effect |
|---|---|---|
| `DEPS` | `./deps` | where `build_deps.sh` installs liboqs and libiec61850, and where `make` looks for them |
| `CC` | `gcc` | compiler |
| `CFLAGS` | `-O2 -g -Wall -Wextra -Wno-unused-function` | compiler flags (include paths are always added) |

Pinned dependency commits live in `scripts/build_deps.sh`; changing them changes the measured system, so record it.

## Runtime configuration

| Where | Setting | Default |
|---|---|---|
| `scripts/run_all.sh` | `REPEATS` | 3 trials |
| `scripts/run_all.sh` | `PREFIX` | empty; `chrt -f 80` for SCHED_FIFO variants |
| `goose_e2e` | `ATTACK_EVERY`, `FRAME_LOG`, `HANDSHAKE=classic`, `BUSY_POLL=1` | off |
| `handshake_net` | `NETNS=/var/run/netns/pqcsub` | loopback without it |
| `live_server.py` | `--host`, `--port` | `127.0.0.1`, `8061` |

## Network set-up

`sudo ./scripts/setup_net.sh` is idempotent and recreates:

| Link | Addresses | MTU | Used by |
|---|---|---|---|
| veth0 ⇄ veth1 | none (layer 2) | 1500 | GOOSE experiments, dashboard live runs |
| veth2 ⇄ veth3 (veth3 in netns `pqcsub`) | 10.61.0.1 / 10.61.0.2 | 1500 | TCP handshakes |
| veth4 ⇄ veth5 | none | 9000 | ML-DSA-65 per-frame test only |

veth links do not survive a reboot or `wsl --shutdown`; run the script again.

## Deployment modes

| Mode | How | Use |
|---|---|---|
| Static dashboard | `npm run build`, serve `frontend/dist/` with any web server | view recorded results; live button disabled |
| Live dashboard | `sudo python3 scripts/live_server.py` | recorded results + live runs |
| Headless experiments | `sudo ./scripts/run_all.sh` | regenerate all results |
| CI | GitHub Actions | build + tests on every push/PR |


Architecture of the evaluated deployment: [../architecture/deployment.md](../architecture/deployment.md).
