---
title: "Manual 03: Noiseless vs Noisy Simulators"
description: "Compare NATIVE_SV, PTM_PAULI, SUPEROP_2N, DENSITY_MAT, TRAJECTORIES, honesty flags, and optional GPU parity."
status: stub
level: 1
owner_after_r028b: "r028c (W3)"
---

# 03_noiseless_vs_noisy_simulators (`status: stub`)

One job: Compare `hyq`'s five core simulator engines, exact expectations vs sampled shots, honesty flags, and optional CUDA acceleration.

## Inputs

- [Master TOC](../TOC.md)
- [simulators.md](../../glossary/simulators.md)
- [abi-types.md](../../glossary/abi-types.md)
- [wiki/04 — Simulators](../../wiki/04-simulators-sv-ptm-superop-traj.md)
- [wiki/08 — GPU Acceleration](../../wiki/08-gpu-acceleration-and-benchmarks.md)
- [examples/py_gpu_quickstart.py](../../examples/py_gpu_quickstart.py)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: stub` placeholder until `r028c`)
- [lesson.ipynb](lesson.ipynb) (0-cell `nbformat: 4` stub until `r028c`)

## Check

Ownership transfers to **`r028c (W3)`** at `r028b` `04_aufhebung` (`Q6`). After `r028c` populates this folder, verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and executed notebook outputs.
