# Deployment architecture

![Deployment](img/deployment.png)

<details><summary>Mermaid source (renders on GitHub)</summary>

```mermaid
flowchart TB
  subgraph EVAL["Evaluated: one Linux host (cloud VM; also runs on WSL2)"]
    direction LR
    P["goose_e2e<br/>publisher"] -- veth0 --> V{{"veth0 ⇄ veth1<br/>MTU 1500"}} -- veth1 --> Q["goose_e2e<br/>subscriber"]
    J{{"veth4 ⇄ veth5<br/>MTU 9000, ML-DSA test"}}
    HI["handshake_net initiator<br/>veth2 10.61.0.1"] -- TCP --> HR["responder in netns pqcsub<br/>veth3 10.61.0.2"]
    BR["browser"] -- "HTTP 127.0.0.1:8061" --> LS["live_server.py"]
  end
  subgraph TGT["Target substation deployment: NOT evaluated"]
    direction LR
    IED1["protection IED"] --> SW["Ethernet switch<br/>VLAN prio 4, PRP/HSR"] --> IED2["breaker IED"]
  end
  EVAL -. "future work: physical testbed" .-> TGT
```
</details>

**Evaluated.** One Linux host. Publisher and subscriber are threads of `goose_e2e` connected through a veth pair;
handshakes over TCP cross into network namespace `pqcsub`; the dashboard is served on `127.0.0.1:8061`.
All published numbers come from a cloud VM (Xeon 2.3 GHz, 4 vCPU). The same set-up also runs under WSL2.

**Not evaluated.** Physical IEDs on a substation station bus with switches, PRP/HSR redundancy and PTP time
synchronisation. See [../research/future-enhancements.md](../research/future-enhancements.md).
