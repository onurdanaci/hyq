---
title: "r004: Phase 1C Ask/Tell SPSA & Damped Gauss-Newton Optimizer"
description: "Build libhyq_opt SPSA and augmented-QR damped Gauss-Newton with strict ask/tell protocol"
status: in-polemos
phase: "1"
target_dir: "opt"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r004-opt-spsa-gn — Phase 1C SPSA & damped Gauss-Newton optimizer

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `opt/`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | `03_polemos/output/check.md` |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
