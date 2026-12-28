---
title: "r026b: Phase 16B Python DQE Bindings, Demo & CPU/GPU Verification"
description: "Stdlib-only py/hyq/dqe.py, _layout_check() (128B/88B), CircuitTap/draw parity, and examples/dqe_cooling_demo.py across CPU + RTX 3050 Ti GPU"
status: done
phase: "16"
target_dir: "py"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r026b-py-dqe — Python DQE Bindings & Demo

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `py` (depends on `r026a` `02_strike` passing).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
