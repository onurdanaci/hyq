---
title: "r022b: Phase 12B Ansatz, Feature-Map & Extended Quantum Kernel Library"
description: "Additive include/hyq/ansatz.h, alg/src/{ansatz,qkernel_ext}.c, py/hyq/ansatz.py: HEA, RY-CZ, NP-Fabric (QNP), algebraic-JW UCCSD, 5 feature maps + bilinear expander, 6-mode qkernel_ext (incl. 2n SWAP & Shadow-PQK), state-prep, Trotter, Warm-Start QAOA, custom VQLS"
status: done
phase: "12"
target_dir: "alg"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r022b-ansatz-kernel-library — Ansatz, Feature-Map & Kernel Library

One job: after `r022a` lands, run the 4-stage Polemos cycle to deliver additive `include/hyq/ansatz.h`, `alg/src/{ansatz,qkernel_ext}.c`, and `py/hyq/ansatz.py` reusing `shadows.h` and `primitives.h` — with **zero edits** to frozen `HYQ_ABI = 3` headers or `py/hyq/_abi.py`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon (`5ee5a481`) | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman (after `r022a`) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (High) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
