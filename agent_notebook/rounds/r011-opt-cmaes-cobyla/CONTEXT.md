---
title: "r011: Phase 4B CMA-ES & COBYLA Classical Optimizers"
description: "Implement pure-C99 hyq_cmaes_new and hyq_cobyla_new in opt/src/cmaes_cobyla.c closing deferred r004b stubs"
status: in-polemos
phase: "4"
target_dir: "opt"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r011-opt-cmaes-cobyla — Pure-C99 CMA-ES & Powell COBYLA

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `opt/src/cmaes_cobyla.c`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | `03_polemos/output/check.md` |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
