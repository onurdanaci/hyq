---
title: "r016: Phase 7B Pure-C99 QAOA Algorithm"
description: "Additive include/hyq/qaoa.h, alg/src/qaoa.c, and py/hyq/algorithms.py QAOA binding for weighted Max-Cut, QUBO, and k-SAT/Exact-Cover"
status: done
phase: "7"
target_dir: "alg"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r016-alg-qaoa — Pure-C99 QAOA (`alg/src/qaoa.c`)

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) to build additive `include/hyq/qaoa.h`, `alg/src/qaoa.c`, and Python `QAOA` wrapper in `py/hyq/algorithms.py` with **zero edits** to frozen `HYQ_ABI = 3` headers (`include/hyq/{core,device,opt,compile,sim,alg}.h`).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
