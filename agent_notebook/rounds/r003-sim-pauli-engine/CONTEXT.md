---
title: "r003: Phase 1B Cache-Blocked Pauli-PTM & Density-Matrix Simulators"
description: "Build libhyq_sim PTM_PAULI, DENSITY_MAT, and NATIVE_SV engines with exact noise math and WHT sampling"
status: in-polemos
phase: "1"
target_dir: "sim"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r003-sim-pauli-engine — Phase 1B Pauli-PTM & density-matrix simulators

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `sim/`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | `03_polemos/output/check.md` |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
