---
title: "r025c: Phase 15C Python Optimizer Bindings & CPU/GPU Shootout"
description: "Stdlib-only py/hyq/optimizers.py, adaptive/excited enum updates, Trap #38/#47 validation, cross-algorithm CPU + RTX 3050 Ti GPU benchmark harness"
status: done
phase: "15"
target_dir: "py"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r025c-py-optimizers-benchmarks — Python Optimizer Bindings & Shootout

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `py` (starts after `r025b` `02_strike` `pass:`).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
