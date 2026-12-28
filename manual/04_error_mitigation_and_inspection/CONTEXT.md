---
title: "Manual 04: Error Mitigation, Circuit Inspection & Replay"
description: "Compose ReadoutFix, DD, Pauli twirling, ZNE, CircuitTap, and Record/Replay deterministically."
status: stub
level: 2
owner_after_r028b: "r028c (W4)"
---

# 04_error_mitigation_and_inspection (`status: stub`)

One job: Compose `ReadoutFix`, dynamical decoupling, Pauli twirling, `ZNE`, `CircuitTap`, and `Record`/`Replay` safely.

## Inputs

- [Master TOC](../TOC.md)
- [compiler-wrappers.md](../../glossary/compiler-wrappers.md)
- [wiki/05 — Error Mitigation](../../wiki/05-error-mitigation-zne-dd-twirl-ro.md)
- [wiki/07 — Honesty & Reproducibility](../../wiki/07-honesty-and-reproducibility.md)
- [examples/py_ourense_qkernel.py](../../examples/py_ourense_qkernel.py)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: stub` placeholder until `r028c`)
- [lesson.ipynb](lesson.ipynb) (0-cell `nbformat: 4` stub until `r028c`)

## Check

Ownership transfers to **`r028c (W4)`** at `r028b` `04_aufhebung` (`Q6`). After `r028c` populates this folder, verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and executed notebook outputs.
