# agent_notebook — inter-agent handshakes, Polemos rounds, and proposals

One job: coordinate **Orchestrator (Neon)**, **Carbon**, **Helium**, and **Claude Opus ("The Hitman")** entirely on disk so every agent operates with a clean <8,000-token context window.

## Shelves in This Notebook

| Folder | Role | Index |
|---|---|---|
| `rounds/` | 4-stage Polemos engineering rounds (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) | [rounds/_index.md](rounds/_index.md) |
| `proposals/` | Requests to modify frozen `include/hyq/*.h` contracts after Phase 0 | [proposals/_index.md](proposals/_index.md) |

## Handshake & Directory-Lock Rules

1. **One round owns one target folder at a time:** Check [rounds/_index.md](rounds/_index.md) before starting; two active rounds never write to the same library directory simultaneously.
2. **Stage ownership:**
   - `01_brief/`: written by **Orchestrator (Neon)** (with **Carbon** for analytical math/ABI).
   - `02_strike/`: written by the assigned builder (**Claude Opus Hitman** for C/C++ kernels, or **Helium**/**Carbon**).
   - `03_polemos/`: written by the **cross-vendor opponent** in a fresh session (never the `02_strike` builder!).
   - `04_aufhebung/`: written by **Orchestrator (Neon) + Carbon** after `03_polemos/output/check.md` says `pass`.
3. **Instantiate by copying:** Stamp new rounds from `_templates/round-template/` and rerun `python3 -I _tools/index.py agent_notebook/rounds`.
