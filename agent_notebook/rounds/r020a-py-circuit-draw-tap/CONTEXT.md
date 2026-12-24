---
title: "r020a: Phase 10A Python Circuit Draw, Tap & Eval Helpers"
description: "Pure-Python stdlib-only circuit snapshots, 3-tier ASCII/SVG/mpl drawing, CircuitTap interception, Compiler.to_qasm3/compile_snapshot, and Backend.eval_* helpers over frozen HYQ_ABI = 3"
status: done
phase: "10"
target_dir: "py"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r020a-py-circuit-draw-tap — Python Circuit Inspection, Tap & Draw (`py/hyq`)

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) to build zero-C-change circuit inspection, interception (`CircuitTap`), QASM3 export, high-level `Backend.eval_*` helpers, and 3-tier drawing (`text`, `svg`, lazy `mpl`) strictly inside `py/` and `Makefile`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (High) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
