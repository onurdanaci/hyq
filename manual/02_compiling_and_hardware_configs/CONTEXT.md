---
title: "Manual 02: Compiling Circuits & Hardware Configs"
description: "Compile a 3Q circuit onto real coupling graphs with Compiler, OpenQASM 3, and CalBundle."
status: stub
level: 1
owner_after_r028b: "r028c (W2)"
---

# 02_compiling_and_hardware_configs (`status: stub`)

One job: Show why real chips only connect neighbors, compile a `3Q` GHZ circuit onto `hardware_configs/` topologies, and inspect `CalBundle`.

## Inputs

- [Master TOC](../TOC.md)
- [compiler-wrappers.md](../../glossary/compiler-wrappers.md)
- [cal.md](../../glossary/cal.md)
- [wiki/02 — Compilation & Routing](../../wiki/02-compilation-and-routing.md)
- [wiki/03 — Noise Physics & CP](../../wiki/03-noise-physics-and-cp.md)
- [hardware_configs/CONTEXT.md](../../hardware_configs/CONTEXT.md)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: stub` placeholder until `r028c`)
- [lesson.ipynb](lesson.ipynb) (0-cell `nbformat: 4` stub until `r028c`)

## Check

Ownership transfers to **`r028c (W2)`** at `r028b` `04_aufhebung` (`Q6`). After `r028c` populates this folder, verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and executed notebook outputs.
