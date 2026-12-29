---
title: "Manual 02: Compiling Circuits & Hardware Configs"
description: "Compile a 3Q circuit onto real coupling graphs with Compiler, OpenQASM 3, and CalBundle."
status: verified
level: 1
track: hyq
abi: 3
est_read_minutes: 14
est_run_seconds: 2
---

# 02_compiling_and_hardware_configs (`status: verified`)

One job: explain why real superconducting chips only connect neighbor wires, compile a `3Q` non-adjacent circuit onto `hardware_configs/` topologies with `Compiler`, export OpenQASM 3, and inspect noisy-gate caches with `CalBundle`.

## Inputs

- [Master TOC](../TOC.md)
- [compiler-wrappers.md](../../glossary/compiler-wrappers.md)
- [cal.md](../../glossary/cal.md)
- [wiki/02 — Compilation & Routing](../../wiki/02-compilation-and-routing.md)
- [wiki/03 — Noise Physics & CP](../../wiki/03-noise-physics-and-cp.md)
- [hardware_configs/CONTEXT.md](../../hardware_configs/CONTEXT.md)
- [Traps ledger (`Trap #6`, `Trap #12`, `Trap #27`, `Trap #28`, `Trap #38`)](../../_shared/traps.md)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: verified`, cozy Level 1 walkthrough with exact live outputs)
- [lesson.ipynb](lesson.ipynb) (live-executed on CPU with `HYQ_USE_GPU=0`, `0` errors, `0` stderr, `9/9` handles closed via `ExitStack`, `2` `dpi=140` `matplotlib` figures)

## Check

- Executed runtime: `1.83 s` end-to-end Jupyter kernel (`0.46 s` in-notebook timer; limit `< 10 s`).
- Handle audit: `9/9` C-backed handles closed cleanly; `"qising" not in sys.modules` asserted.
- Links & boundaries: verify with `python3 -I _tools/links.py` and `python3 -B _tools/check_boundaries.py`.
