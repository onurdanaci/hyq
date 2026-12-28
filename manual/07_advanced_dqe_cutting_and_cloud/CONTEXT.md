---
title: "Manual 07: DQE, Circuit Cutting, Shadows & Cloud QPUs"
description: "Explore parameter-free bath cooling, CutPlan/ForgedVQE/MuxBackend, ClassicalShadows, and JobManifest resume."
status: stub
level: 3
owner_after_r028b: "r028d (W7)"
---

# 07_advanced_dqe_cutting_and_cloud (`status: stub`)

One job: Introduce `DQELindblad`/`DQELocal`, `CutPlan`/`ForgedVQE`/`MuxBackend`, `ClassicalShadows`, and crash-safe `CloudQpuAdapter` manifests.

## Inputs

- [Master TOC](../TOC.md)
- [dissipative-quantum-eigensolver.md](../../glossary/dissipative-quantum-eigensolver.md)
- [circuit-cutting-and-forging.md](../../glossary/circuit-cutting-and-forging.md)
- [wiki/10 — Cloud QPU Blueprint](../../wiki/10-cloud-qpu-orchestration-blueprint.md)
- [wiki/14 — DQE](../../wiki/14-dissipative-quantum-eigensolver.md)
- [wiki/15 — Circuit Cutting & Forging](../../wiki/15-circuit-cutting-and-entanglement-forging.md)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: stub` placeholder until `r028d`)
- [lesson.ipynb](lesson.ipynb) (0-cell `nbformat: 4` stub until `r028d`)

## Check

Ownership transfers to **`r028d (W7)`** at `r028b` `04_aufhebung` (`Q6`). After `r028d` populates this folder, verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and executed notebook outputs.
