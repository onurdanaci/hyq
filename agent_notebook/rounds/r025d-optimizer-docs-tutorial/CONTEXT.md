---
title: "r025d: Phase 15D Optimizer Wiki, Glossary, Map & Tutorial 4.15"
description: "Wave 1 (parallel): draft wiki/13. Wave 2 (after r025a-c): live wiki/13, wiki/06, glossary, map, CONTEXTs, and live CPU+GPU Tutorial 4.15"
status: done
phase: "15"
target_dir: "wiki"
strike_agent: "helium-writer"
polemos_agent: "carbon"
---

# r025d-optimizer-docs-tutorial — Optimizer Docs, Map & Tutorial `4.15`

Two zero-conflict waves:
- **Wave 1 (parallel with Opus `r025a`–`r025b`):** Draft `wiki/13-gradients-and-quantum-aware-optimizers.md` ONLY (pedagogical chapter clearly marking live snippet slots awaiting `r025c`).
- **Wave 2 (after `r025a`–`r025c` close):** Finalize `wiki/13` with live snippets, update `wiki/06`, `wiki/CONTEXT.md`, `glossary/{optimizers,algorithms,python-api,CONTEXT}.md`, `map/objects/abi/hyq-optimizers-grad.md`, `map/{objects,effects}/CONTEXT.md`, `{opt,alg,include/hyq,py}/CONTEXT.md`, `README.md`, `AGENTS.md`, `CONTEXT.md`, and execute **Tutorial `4.15`** (`15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb`) live on Air CPU + `laptop-01` RTX 3050 Ti (`HYQ_USE_GPU=1`).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Helium Writers (`helium_writer`) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
