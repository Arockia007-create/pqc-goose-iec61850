# Limitations

Stated plainly so that results are not over-read.

## Platform

- **One machine, one VM.** All published numbers come from a 4-vCPU Xeon cloud VM. Hypervisor steal time was non-zero and
  explains much of the tail latency.
- **Simulated Ethernet.** GOOSE travels over a Linux veth pair. There is no PHY, switch, cable, PRP/HSR or real IED, so
  absolute network latency is optimistic and tail behaviour is that of a VM, not of substation hardware.
- **Server CPU.** AES-NI, SHA-NI and AVX2 make both symmetric crypto and liboqs fast. IED-class ARM processors will be
  slower, PQC proportionally more so. Not measured.
- **Non-real-time kernel.** `PREEMPT_NONE`. The 3 ms deadline was missed by 0.023 % of frames; a hard guarantee was not shown.

## Protocol scope

- The trailer mirrors IEC 62351-6 (extension after the APDU, length in Reserved1) but is **not byte-exact** and has not been
  tested against commercial IEDs.
- **No group keying.** The handshake is pairwise (one publisher, one subscriber). GOOSE is multicast; a real deployment needs
  IEC 62351-9 GDOI-style group key distribution and rollover. Not implemented.
- Replay protection is a strictly increasing counter. Publisher restart, key rollover and stNum/sqNum semantics are not handled.
- Long-term signature keys are generated in memory and assumed pre-provisioned. There is no PKI, certificate parsing or revocation.
- Signature algorithms were compared at different security levels: ML-DSA-65/ML-KEM-768 (NIST category 3) against P-256
  (about 128-bit classical, no quantum security). This is a deployment-realistic, not an equal-strength, comparison.

## Measurement

- 3 trials per benchmark on one machine; no long soak test, no physical fault injection, no confidence intervals beyond percentiles.
- Classical timings go through OpenSSL 3.0 EVP, whose per-call overhead inflates them relative to leaner implementations.
- Publisher and subscriber share one process and kernel, so the "network" stage includes thread wake-up on the same host.

## Literature

- The KIT 2026 paper was read in full. The IEEE Access 2021 and IEEE IAS 2024 papers were only available as abstracts, so
  statements about them are limited to their abstracts.

## Software

- Research prototype: not hardened, not audited, not for production or protection-relay use. See [../SECURITY.md](../../SECURITY.md).
- The dashboard's live mode runs `goose_e2e` as root through a local HTTP endpoint without authentication; bind it to
  localhost only.
