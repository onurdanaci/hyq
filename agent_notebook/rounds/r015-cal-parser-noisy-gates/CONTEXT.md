---
title: "r015: Phase 7A Calibration Data Parser & Pre-Fused Noisy-Gate Cache"
description: "Standalone C99 cal/ library, additive include/hyq/cal.h, and py/hyq/cal.py for 4-format IBM-Q parsing and pre-fused PTM/vec(rho) noisy-gate tables"
status: done
phase: "7"
target_dir: "cal"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r015-cal-parser-noisy-gates — Calibration Parser & Pre-Fused Noisy-Gate Superoperator Cache

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) to build `cal/`, additive `include/hyq/cal.h`, and `py/hyq/cal.py` with **zero edits** to frozen `HYQ_ABI = 3` headers (`include/hyq/{core,device,opt,compile,sim,alg}.h`).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
