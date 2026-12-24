---
title: "r020b: Phase 10B Pedagogy, Onboarding, Wiki Figures & Tutorial Visuals"
description: "Root README, wiki conceptual PNGs & circuit diagrams, glossary quickstarts, examples quickstart (Wave 1), and 8-notebook circuit/plot upgrades & ctypes cleanup (Wave 2 after r020a)"
status: done
phase: "10"
target_dir: "wiki"
strike_agent: "helium-writer"
polemos_agent: "carbon"
---

# r020b-pedagogy-docs-visuals — Pedagogy, Onboarding & Visuals

One job: make `hyq`'s documentation, `examples/`, `wiki/`, `glossary/`, and all 8 Jupyter tutorials (`4.1`–`4.8`) visual, undergrad-pedagogical, and plug-and-play in two disjoint waves:
- **Wave 1 (parallel with Opus `r020a`):** `README.md`, root `CONTEXT.md`, `alg/CONTEXT.md`, `cal/CONTEXT.md`, `examples/`, `wiki/` (incl. `wiki/assets/`), `glossary/`, and `wiki/jupyter_tutorials/CONTEXT.md` header fix.
- **Wave 2 (after `r020a` closes):** Upgrade all 8 Jupyter tutorials (`4.1`–`4.8`) with real `hyq` circuit diagrams (`CircuitTap` / `draw` / `Compiler.draw`), remove raw `ctypes` cells, add high-impact analytical plots, and re-execute cleanly.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Helium Writers (`helium_writer`) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (High, `2afcebac`) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
