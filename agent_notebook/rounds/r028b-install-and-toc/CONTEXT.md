---
title: "r028b: Phase 18B Cross-Platform INSTALL.md, manual/ Master TOC & 00-08 Stub Scaffolds"
description: "Cozy cross-platform INSTALL.md (macOS, Linux CPU/CUDA, Windows WSL2 + [BUILD-SPEC ONLY] DLL rules, no-sudo Slurm HPC), manual/CONTEXT.md + manual/TOC.md, 00-08 stub scaffolds (transferred to r028c/d at aufhebung), and root pointers"
status: done
phase: "18"
target_dir: "manual"
strike_agent: "helium-writer"
polemos_agent: "claude-opus-hitman"
---

# r028b-install-and-toc — Cross-Platform `INSTALL.md`, `manual/TOC.md` & `00`–`08` Stub Scaffolds

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `manual` and root `INSTALL.md` in Wave 1 (100% file-disjoint from parallel `r028a-ux-portal-doctor`), explicitly transferring stub folder ownership (`00`–`04` -> `r028c`, `05`–`08` -> `r028d`) at `04_aufhebung`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `helium-writer` (`B1` + `B2`) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `claude-opus-hitman` (cross-vendor reciprocal!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
