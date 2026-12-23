---
title: "r009: Phase 3C Quantum Kernels (Fidelity, Projected, Swap-Test Helstrom)"
description: "Build hyq_qkernel with exact adjoint fidelity, projected RBF, Blank et al. swap classifier, KRR, and SMO SVM"
status: in-polemos
phase: "3"
target_dir: "alg"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r009-alg-qkernel — Phase 3C Quantum Kernels & Helstrom Classifier

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `alg/src/qkernel.c`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | `03_polemos/output/check.md` |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
