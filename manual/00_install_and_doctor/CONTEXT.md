---
title: "Manual 00: Install, Environment Doctor & First Handshake"
description: "Confirm a healthy machine with hyq_doctor.py and run a 2-line Python handshake against libhyq."
status: verified
level: 0
owner_after_r028b: "r028c (W0)"
---

# 00_install_and_doctor (`status: verified`)

One job: Orient newcomers to `hyq`, check the local environment with `_tools/hyq_doctor.py`, and run a friendly Python handshake against `libhyq`.

## Inputs

- [Master TOC](../TOC.md)
- [INSTALL.md](../../INSTALL.md)
- [abi-types.md](../../glossary/abi-types.md)
- [python-api.md](../../glossary/python-api.md)
- [wiki/01 — Architecture & ABI](../../wiki/01-architecture-and-abi.md)
- [wiki/07 — Honesty & Reproducibility](../../wiki/07-honesty-and-reproducibility.md)
- [Tutorial 4.10 — CPU vs GPU Fair Benchmark](../../wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb)
- [examples/py_quickstart.py](../../examples/py_quickstart.py)
- [examples/py_gpu_quickstart.py](../../examples/py_gpu_quickstart.py)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: verified`, cozy prose guide with safety checkpoint and Jump Box)
- [lesson.ipynb](lesson.ipynb) (live-executed `nbformat: 4` notebook, `0` errors/stderr, `dpi=140` PNG figure)

## Check

Verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and onboarding rules with `python3 -I _tools/hyq_portal.py check --strict`.
