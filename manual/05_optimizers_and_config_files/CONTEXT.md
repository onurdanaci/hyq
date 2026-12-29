---
title: "Manual 05: Optimizers & Reproducible Config Files"
description: "Compare SPSA, COBYLA, CMAES, Adam/L-BFGS + PSR, RotosolveOpt, and QNSPSA with JSON configs."
status: verified
level: 2
owner: "r028d (W5)"
---

# 05_optimizers_and_config_files (`status: verified`)

One job: compare classical and quantum-aware optimizers under equal circuit budgets using reusable JSON experiment configs.

## Inputs

- [Master TOC](../TOC.md)
- [optimizers.md](../../glossary/optimizers.md)
- [python-api.md](../../glossary/python-api.md)
- [wiki/06 — Optimizers & Algorithms](../../wiki/06-optimizers-and-algorithms.md)
- [wiki/13 — Gradients & Quantum-Aware Optimizers](../../wiki/13-gradients-and-quantum-aware-optimizers.md)
- [traps.md](../../_shared/traps.md) (`Trap #2`, `#8`, `#36`, `#38`, `#52`)
- [Tutorial 4.15](../../wiki/jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb)
- [examples/vqa_optimizer_shootout.py](../../examples/vqa_optimizer_shootout.py)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: verified`, cozy Level 2 guide with JSON factory, equal-budget receipts, and Trap `#52` checkpoint)
- [lesson.ipynb](lesson.ipynb) (live-executed CPU notebook, `HYQ_USE_GPU=0`, `0.633 s` runtime, `0` errors, `0` stderr, `2` embedded `dpi=140` PNGs)

## Check

Verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and manual checks with `python3 -I _tools/hyq_portal.py check --strict` (if present). Every C-backed handle closes via `ExitStack`, and `"qising" not in sys.modules` is asserted.
