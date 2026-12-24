---
title: "r018: Phase 8B Executable Jupyter Tutorials (4.1-4.6)"
description: "Six undergrad-level, verified Jupyter notebooks in wiki/jupyter_tutorials/ with 8-arm ZNE/DD/Twirl ablations, HYQ_SIM_TRAJECTORIES sampling, and classical controls"
status: done
phase: "8"
target_dir: "wiki/jupyter_tutorials"
strike_agent: "helium-writer"
polemos_agent: "carbon"
---

# r018-jupyter-tutorials — Executable Jupyter Tutorials (`4.1`–`4.6`)

One job: build and execute the 6 Roadmap v2 Jupyter tutorials in [wiki/jupyter_tutorials/](../../../wiki/jupyter_tutorials/CONTEXT.md) using parallel **Gemini Helium** authors against frozen `HYQ_ABI = 3` (Wave 1: `_tutorial_utils.py`, `4.3`–`4.6`; Wave 2 after `r015`/`r016` close: `4.1` with `cal`, `4.2` with `qaoa`), cold-audited by **Carbon (High)**.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Helium Writers (`helium_writer`) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (High) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
