---
title: "r025a: Phase 15A Classical Gradient & Derivative-Free Optimizers"
description: "Additive include/hyq/opt_ext.h (HYQ_ABI=3 untouched): hyq_grad_opt, Adam/AMSGrad/AdamW, SGD/Nesterov, L-BFGS/L-BFGS-B, FD bridge, 2-SPSA, Powell, Gao-Han Nelder-Mead"
status: done
phase: "15"
target_dir: "opt"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r025a-opt-grad-dfree — Classical Gradient & Derivative-Free Optimizers

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `opt` (Layer A, pure scalar/gradient, zero circuit dependency).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
