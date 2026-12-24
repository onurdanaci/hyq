---
title: "r012: Phase 5 Full-Stack Acceptance & Domain Examples"
description: "Consumer-only acceptance suite (6 algs + 3 hardware snapshots + 10Q-12Q fold scaling) and C/Python domain examples"
status: in-polemos
phase: "5"
target_dir: "acceptance, examples"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r012-acceptance-examples — Full-Stack Acceptance & Domain Examples

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `acceptance/` and `examples/` with **zero edits** to frozen `include/hyq/*.h` (`HYQ_ABI = 3`) or any library (`core/`, `compile/`, `sim/`, `opt/`, `alg/`, `py/`).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | `03_polemos/output/check.md` |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
