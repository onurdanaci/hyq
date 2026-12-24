---
title: "r019: Phase 9 QML Jupyter Tutorials (4.7 & 4.8)"
description: "Two executable QML tutorials in wiki/jupyter_tutorials/ sharing a 6Q 3-layer data-reuploading ansatz and Huang-Preskill 1-RDM PQK across statevector, SUPEROP_2N, and TRAJECTORIES"
status: done
phase: "9"
target_dir: "wiki/jupyter_tutorials"
strike_agent: "helium-writer"
polemos_agent: "carbon"
---

# r019-qml-tutorials — QML Jupyter Tutorials (`4.7` & `4.8`)

One job: build, execute, and cold-audit two QML Jupyter tutorials in [wiki/jupyter_tutorials/](../../../wiki/jupyter_tutorials/CONTEXT.md) sharing a 6-qubit, 3-layer data-reuploading ansatz and the Huang–Preskill 1-RDM Projected Quantum Kernel (`HYQ_KERNEL_PROJECTED`), progressing from `NoiselessSim` (statevector) → `NoisySim(HYQ_SIM_SUPEROP_2N)` (column-major Kraus superoperator) → `NoisySim(HYQ_SIM_TRAJECTORIES)` (Kraus trajectories).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon (`8db210fe`) | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Helium Writers (`helium_writer`) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (High, `2afcebac`) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
