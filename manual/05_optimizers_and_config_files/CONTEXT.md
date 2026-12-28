---
title: "Manual 05: Optimizers & Reproducible Config Files"
description: "Compare SPSA, COBYLA, CMAES, Adam/L-BFGS + PSR, RotosolveOpt, and QNSPSA with JSON configs."
status: stub
level: 2
owner_after_r028b: "r028d (W5)"
---

# 05_optimizers_and_config_files (`status: stub`)

One job: Compare classical and quantum-aware optimizers under equal circuit budgets using reusable JSON experiment configs.

## Inputs

- [Master TOC](../TOC.md)
- [optimizers.md](../../glossary/optimizers.md)
- [wiki/06 — Optimizers & Algorithms](../../wiki/06-optimizers-and-algorithms.md)
- [wiki/13 — Gradients & Quantum-Aware Optimizers](../../wiki/13-gradients-and-quantum-aware-optimizers.md)
- [Tutorial 4.15](../../wiki/jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb)
- [examples/vqa_optimizer_shootout.py](../../examples/vqa_optimizer_shootout.py)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: stub` placeholder until `r028d`)
- [lesson.ipynb](lesson.ipynb) (0-cell `nbformat: 4` stub until `r028d`)

## Check

Ownership transfers to **`r028d (W5)`** at `r028b` `04_aufhebung` (`Q6`). After `r028d` populates this folder, verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and executed notebook outputs.
