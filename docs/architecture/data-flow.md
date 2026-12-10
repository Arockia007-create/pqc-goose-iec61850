# Data flow

How one GOOSE frame moves from the publishing application to the subscriber's callback, and where each
timestamp is taken.

![Data flow](img/data-flow.png)

<details><summary>Mermaid source (renders on GitHub)</summary>

```mermaid
flowchart TB
  subgraph P["Publisher thread (CPU 1)"]
    direction LR
    A["value change<br/>t0 = now_ns()"] --> B["GoosePublisher_encode<br/>BER APDU, stNum, sqNum"]
    B --> C["append trailer<br/>alg, keyId, tagLen, secSeq"]
    C --> D["tag over frame minus 802.1Q<br/>HMAC-SHA256-128 / AES-128-GMAC"]
    D --> E["Reserved1 = trailer length<br/>send on AF_PACKET (veth0)"]
  end
  K[["Linux kernel + veth link"]]
  subgraph S["Subscriber thread (CPU 2)"]
    direction LR
    F["recv on AF_PACKET (veth1)"] --> G{"trailer<br/>well formed?"}
    G -- yes --> H{"alg + keyId<br/>match?"}
    H -- yes --> I{"tag valid?<br/>CRYPTO_memcmp"}
    I -- yes --> J{"secSeq ><br/>last accepted?"}
    J -- yes --> L["strip trailer,<br/>GooseReceiver parse"]
    L --> M["listener callback<br/>t1 = now_ns()"]
    G -- no --> R1["reject MALFORMED (-1)"]
    H -- no --> R2["reject WRONG_KEY (-4)"]
    I -- no --> R3["reject BAD_TAG (-2)"]
    J -- no --> R4["reject REPLAY (-3)"]
  end
  OUT[("per-frame CSV: publisher / network / subscriber µs")]
  P --> K --> S --> OUT
```
</details>

## Stages and timestamps

| Stage | Starts | Ends | Contains |
|---|---|---|---|
| publisher | `t0`: application hands over the data set | frame passed to `send()` | libiec61850 encode, trailer, tag |
| network | `send()` | subscriber has the frame from `recv()` | kernel `AF_PACKET` path, veth, thread wake-up |
| subscriber | `recv()` returns | `t1`: listener callback runs | `goose_unprotect`, libiec61850 parse |
| total | `t0` | `t1` | one-way transfer time compared with 3 ms |

All timestamps come from `clock_gettime(CLOCK_MONOTONIC)` in one process, so no clock synchronisation error is involved.

## Verification order and why it matters

1. **Structure** first, so malformed input is rejected cheaply (`SECERR_MALFORMED`).
2. **Algorithm and key id**, so frames from another or stale session are rejected (`SECERR_WRONG_KEY`).
3. **Tag**, compared with `CRYPTO_memcmp` in constant time (`SECERR_BAD_TAG`).
4. **Replay counter** only after the tag verified, so a forged frame cannot advance the window (`SECERR_REPLAY`).
5. Only then is the trailer stripped and the plain frame handed to libiec61850.

## Data at rest

Per-frame stage times are written as CSV (`FRAME_LOG`), per-run statistics as CSV on stdout and a `SUMMARY` JSON
line on stderr. `scripts/aggregate.py` turns these into `results/results.json`, which the dashboard reads.
