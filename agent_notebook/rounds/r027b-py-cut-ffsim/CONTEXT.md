---
title: "r027b: Phase 17B Python Circuit Cutting & Lazy ffsim/Qiskit Interop"
description: "Stdlib-only py/hyq/cut.py (_layout_check 7 structs, CircuitTap/draw, ParallelMultiQpuDispatcher) + lazy py/hyq/cut_ffsim.py (ffsim + USE_QISKIT_C=1 + blocked-JW + mock)"
status: done
phase: "17"
target_dir: "py"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r027b-py-cut-ffsim — Python Cutting Bindings & Lazy `ffsim` Adapter

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `py` (depends on `r027a` `02_strike` passing).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
