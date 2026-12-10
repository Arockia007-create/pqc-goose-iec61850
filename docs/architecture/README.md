# Architecture documentation

| Page | Diagram | Type |
|---|---|---|
| [system-architecture.md](system-architecture.md) | [img/system-architecture.png](img/system-architecture.png) | High-level architecture, wire format, modules |
| [component-architecture.md](component-architecture.md) | [img/component-architecture.png](img/component-architecture.png) | Detailed component dependencies |
| [data-flow.md](data-flow.md) | [img/data-flow.png](img/data-flow.png) | Per-frame data flow and rejection paths |
| [workflow.md](workflow.md) | [img/workflow.png](img/workflow.png) | Build → verify → measure → analyse → present |
| [sequence-diagram.md](sequence-diagram.md) | [img/sequence-handshake.png](img/sequence-handshake.png), [img/sequence-experiment-run.png](img/sequence-experiment-run.png) | Handshake and experiment-run sequences |
| [deployment.md](deployment.md) | [img/deployment.png](img/deployment.png) | Evaluated vs target deployment |

No database is used, so there is no database diagram. Mermaid sources: [diagrams/](diagrams/). To re-render:

```bash
npx -p @mermaid-js/mermaid-cli mmdc -i docs/architecture/diagrams/data-flow.mmd -o docs/architecture/img/data-flow.png -b white -s 2 --size 1600
```
