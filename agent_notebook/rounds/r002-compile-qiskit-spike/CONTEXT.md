---
title: "r002: Phase 1A Symbolic Compiler, 6-Step Pass Order & Qiskit C Spike"
description: "Build libhyq_compile 6-step pass pipeline, affine CSR angles, QASM3 export, and Qiskit C 2.6.3 linkage spike"
status: in-polemos
phase: "1"
target_dir: "compile"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r002-compile-qiskit-spike — Phase 1A symbolic compiler & Qiskit C spike

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `compile/`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | `03_polemos/output/check.md` |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
