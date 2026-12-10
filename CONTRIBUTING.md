# Contributing

Thanks for your interest. This is a research prototype, so the bar for changes is: **keep every published number
traceable to a measurement.**

## Ground rules

1. **No fabricated or edited results.** Numbers in `results/`, `docs/` and the README must come from running the code in
   this repository. If you add results from another machine, put them in a separate folder (for example
   `results/<machine-name>/`) together with its `environment.json`, and label them with the machine everywhere they appear.
2. **Label simulated vs real.** veth links are simulated Ethernet. Say so for any network measurement.
3. **Report misses.** Never filter out deadline misses or lost frames.
4. **No secrets.** Never commit keys, credentials, `.env` files or captures from real substations.

## Development setup

```bash
./scripts/build_deps.sh          # pinned liboqs + libiec61850 into ./deps, then make
make test                        # unit tests + security tests (security tests need sudo for a raw socket)
sudo ./scripts/setup_net.sh      # veth links for experiments
cd frontend && npm install && npm run dev
```

## Making a change

1. Fork and create a branch: `git checkout -b feature/short-name`.
2. Keep C code warning-free with `-Wall -Wextra` (the default `make` flags).
3. Add or update tests in `backend/tests/` for any change to `crypto/`, `handshake` or `secure_goose`.
4. Run `make test`. For changes that affect timing, rerun the relevant experiment and update `results/` with real output.
5. Update `CHANGELOG.md` under an *Unreleased* heading.
6. Open a pull request describing what changed, how it was tested, and on which machine any new numbers were measured.

## Code layout

See [docs/implementation.md](docs/technical-documentation/implementation.md). The C source tree is `backend/`; please do not rename it, as scripts,
CI and documentation refer to it.

## License

By contributing you agree that your contributions are licensed under GPL-3.0, the license of this repository.

## Reporting bugs

Open an issue with: OS and kernel (`uname -a`), `./bin/goose_e2e --version`, the exact command, and the full output.
Security issues: see [SECURITY.md](SECURITY.md).
