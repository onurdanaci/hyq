---
title: "r025b: Phase 15B Circuit-Aware PSR, QN-SPSA, Rotosolve/NFT & GradVQE"
description: "Additive include/hyq/grad.h (HYQ_ABI=3 untouched): spectrum inspector, 1-req PSR & Fubini-Study, Wierichs PSR hyq_opt, 3-pt/DFT Rotosolve, O(1) QN-SPSA, GradVQE, ShadowAdapt/VQD opt enums"
status: done
phase: "15"
target_dir: "alg"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r025b-alg-psr-qnspsa-rotosolve — Circuit-Aware PSR, `QN-SPSA`, Rotosolve/NFT & `GradVQE`

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `alg` (Layer B, circuit-aware; starts after `r025a` `02_strike` `pass:`).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
