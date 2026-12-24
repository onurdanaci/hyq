---
title: "r017: Phase 8A ICM Glossary & Undergraduate Pedagogical Wiki"
description: "Create ICM glossary/ shelf and undergrad-level pedagogical wiki/ shelf (incl. jupyter_tutorials/ landing card) using Helium writers in parallel with Opus r015, cold-audited by Carbon"
status: done
phase: "8"
target_dir: "glossary, wiki"
strike_agent: "helium-writer"
polemos_agent: "carbon"
---

# r017-glossary-wiki — ICM Glossary & Undergraduate Pedagogical Wiki

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) using **Gemini Helium** writers (`glossary/` and `wiki/` in parallel, 100% disjoint from Claude Opus's `r015` WIP), cold-audited by **Carbon (High)**.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Helium Writers (`helium_writer`) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (High) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
