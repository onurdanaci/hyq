---
title: "Manual 00: Install, Environment Doctor & First Handshake"
description: "Confirm a healthy machine with hyq_doctor.py and run a 2-line Python handshake against libhyq."
status: stub
level: 0
owner_after_r028b: "r028c (W0)"
---

# 00_install_and_doctor (`status: stub`)

One job: Orient newcomers to hyq, check the local environment with `_tools/hyq_doctor.py`, and run a 2-line Python handshake against `libhyq`.

## Inputs

- [Master TOC](../TOC.md)
- [abi-types.md](../../glossary/abi-types.md)
- [python-api.md](../../glossary/python-api.md)
- [wiki/01 — Architecture & ABI](../../wiki/01-architecture-and-abi.md)
- [wiki/07 — Honesty & Reproducibility](../../wiki/07-honesty-and-reproducibility.md)
- [examples/py_quickstart.py](../../examples/py_quickstart.py)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: stub` placeholder until `r028c`)
- [lesson.ipynb](lesson.ipynb) (0-cell `nbformat: 4` stub until `r028c`)

## Check

Ownership transfers to **`r028c (W0)`** at `r028b` `04_aufhebung` (`Q6`). After `r028c` populates this folder, verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and executed notebook outputs.
