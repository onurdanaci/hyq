---
title: "r006: Phase 2B VQE (QWC + ZNE/Readout) & SKQD Krylov Solver"
description: "Build hyq_vqe with QWC tail grouping and hyq_skqd with Pauli-rot Trotter + sparse Lanczos"
status: in-polemos
phase: "2"
target_dir: "alg"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r006-alg-vqe-skqd — Phase 2B VQE & SKQD solvers

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `alg/src/vqe.c` and `alg/src/skqd.c`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | `03_polemos/output/check.md` |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
