---
title: "r022a: Phase 12A Local Clifford Classical Shadows & Hadamard/SWAP Primitives"
description: "Additive include/hyq/shadows.h + include/hyq/primitives.h, pure-C99 implementations in alg/src/, stdlib Python wrappers in py/hyq/, full tests on Air/laptop-02/laptop-01 CUDA"
status: done
phase: "12"
target_dir: "alg"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r022a-shadows-primitives — Classical Shadows & Hadamard/SWAP Primitives

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) to build additive `include/hyq/shadows.h` and `include/hyq/primitives.h` (pure C99 in `alg/src/{shadows,primitives}.c` + Python `py/hyq/{shadows,primitives}.py`), with **zero edits** to frozen `HYQ_ABI = 3` headers or `py/hyq/_abi.py`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon (`5ee5a481`) | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (High) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
