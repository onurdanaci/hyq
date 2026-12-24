---
title: "r013: Phase 6 Fast Computational-Basis 2n-Qubit Superoperator Engine"
description: "Implement HYQ_SIM_SUPEROP_2N column-major vec(rho) cache-blocked SIMD Hermitian-mirrored engine in sim/"
status: briefed
phase: "6"
target_dir: "sim"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r013-sim-superop-2n — Computational-Basis `vec(rho)` Superoperator Engine

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `sim/` to implement `HYQ_SIM_SUPEROP_2N = 5` with **zero edits** to frozen `include/hyq/*.h` (`HYQ_ABI = 3`) or any other library.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | `03_polemos/output/check.md` |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
