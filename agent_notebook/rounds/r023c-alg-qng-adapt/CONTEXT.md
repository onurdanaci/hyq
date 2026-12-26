---
title: "r023c: Phase 13C QNG, McLachlan VarQITE & Shadow-Pool ADAPT-VQE"
description: "Additive include/hyq/adaptive.h, alg/src/{qng_varqite,shadow_adapt}.c, and py/hyq/adaptive.py with exact metric tensors and shadow screening"
status: done
phase: "13"
target_dir: "alg"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r023c-alg-qng-adapt — QNG, VarQITE & Shadow-Pool ADAPT-VQE

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `alg`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
