---
title: "r024c: Phase 14C Stream-Isolated CUDA bSB/dSB & Graph-Colored Parallel Tempering"
description: "sm_86 cuSPARSE/cuBLAS bSB/dSB (homogenized h, factored SpMM), graph-colored CUDA PT, VRAM guard, and libhyq+libqising coexistence"
status: done
phase: "14"
target_dir: "ising"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r024c-ising-cuda-kernels — CUDA `bSB` / `dSB` & Parallel Tempering

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `ising`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
