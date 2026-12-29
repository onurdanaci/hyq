---
title: "r028d: Phase 18D Cozy Practitioner-to-Researcher Manuals 05-08 (Optimizers, Core Algs, DQE/Cutting & Sibling qising)"
description: "Four disjoint Helium writers build manual/05_optimizers_and_config_files through manual/08_sibling_ising_qubo_dwave (08 zero hyq import) + full --require-manuals & portal verification; reciprocally audited by Opus"
status: done
phase: "18"
target_dir: "manual"
strike_agent: "helium-writer"
polemos_agent: "claude-opus-hitman"
---

# r028d-manuals-algorithms-05-08 — Cozy Practitioner-to-Researcher Manuals `05`–`08` & Final Portal Closeout

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) in Wave 2B across four strictly disjoint writers (`W5`–`W8`) replacing the `r028b`-transferred stubs in `manual/05_optimizers_and_config_files` through `manual/08_sibling_ising_qubo_dwave` (`08` strictly isolated on `qising` with zero `hyq` imports), followed by full `--require-manuals` and `make docs-build` verification across all `9` manuals.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `helium-writer` (`4x` disjoint `W5`–`W8`) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `claude-opus-hitman` (cross-vendor reciprocal!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
