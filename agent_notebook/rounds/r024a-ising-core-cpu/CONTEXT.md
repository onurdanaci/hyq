---
title: "r024a: Phase 14A Sibling qising Core C99 ABI, QPBO Presolve & CPU Samplers"
description: "Standalone include/qising/core.h (QISING_ABI=1), BQM/HUBO IR, Boros-Hammer-Sun QPBO presolve, and SplitMix64 OpenMP SA/Tabu/SQA-PIMC"
status: done
phase: "14"
target_dir: "ising"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r024a-ising-core-cpu — `qising` Core C99 ABI, QPBO Presolve & CPU Samplers

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `ising` (sibling track, zero `hyq` coupling).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
