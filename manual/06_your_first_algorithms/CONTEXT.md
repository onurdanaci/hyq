---
title: "Manual 06: Your First Hybrid Quantum Algorithms"
description: "Tour VQE, VQD, QSE, QAOA, VQLS, HHL, RTQKLS, SKQD, ShadowAdapt, VarQITE, and QKernel on 2Q-4Q systems."
status: verified
level: 2
owner: "r028d (W6)"
---

# 06_your_first_algorithms (`status: verified`)

One job: group `hyq`'s eleven core hybrid algorithms into four friendly problem families on transparent `2Q–4Q` CPU simulations, always paired with equal-budget classical controls and honesty receipts.

## Inputs

- [Master TOC](../TOC.md)
- [algorithms.md](../../glossary/algorithms.md)
- [wiki/06 — Optimizers & Algorithms](../../wiki/06-optimizers-and-algorithms.md)
- [wiki/11 — Excited States, VarQITE & ShadowAdapt](../../wiki/11-excited-states-varqite-and-shadow-adapt.md)
- [honesty-rules.md](../../_shared/honesty-rules.md)
- [examples/py_fault_tolerant_vqe.py](../../examples/py_fault_tolerant_vqe.py)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: verified`)
- [lesson.ipynb](lesson.ipynb) (`nbformat: 4`, live-executed on CPU `HYQ_USE_GPU=0`, `0` errors, `0` stderr, embedded `2×2` Algorithm Postcard PNG)

## Verification

Verified with `python3 -I _tools/links.py`, `python3 -B _tools/check_boundaries.py`, and `python3 -I _tools/hyq_portal.py check --strict` (`status: verified`, `29/29` C handles closed via `ExitStack`, `"qising" not in sys.modules`).
