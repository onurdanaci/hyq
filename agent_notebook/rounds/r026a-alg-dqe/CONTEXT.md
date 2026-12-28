---
title: "r026a: Phase 16A Dissipative Quantum Eigensolver (C99 Core & Tests)"
description: "Additive include/hyq/dqe.h (HYQ_ABI=3 untouched): Ding-Chen-Lin filtered Lindbladian cooling + Cubitt weak-measurement local-projector DQE via unrolled Stinespring ancillas"
status: done
phase: "16"
target_dir: "alg"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r026a-alg-dqe — Dissipative Quantum Eigensolver (C99 Core)

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `alg` (additive `include/hyq/dqe.h`; frozen `HYQ_ABI = 3` untouched).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
