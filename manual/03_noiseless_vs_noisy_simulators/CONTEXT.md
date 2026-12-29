---
title: "Manual 03: Noiseless vs Noisy Simulators"
description: "Compare NATIVE_SV, PTM_PAULI, SUPEROP_2N, DENSITY_MAT, TRAJECTORIES, honesty flags, and optional GPU parity."
status: verified
level: 1
owner: "r028c (W3)"
---

# 03_noiseless_vs_noisy_simulators (`status: verified`)

One job: compare `hyq`'s five active simulator engines, exact expectations versus sampled shots, honesty flags, and optional CUDA acceleration behind one frozen `hyq_backend` interface.

## Inputs

- [Master TOC](../TOC.md)
- [Install Guide](../../INSTALL.md)
- [simulators.md](../../glossary/simulators.md)
- [abi-types.md](../../glossary/abi-types.md)
- [wiki/03 — Noise Physics & CP](../../wiki/03-noise-physics-and-cp.md)
- [wiki/04 — Simulators (SV, PTM, Superop, Traj)](../../wiki/04-simulators-sv-ptm-superop-traj.md)
- [wiki/07 — Honesty & Reproducibility](../../wiki/07-honesty-and-reproducibility.md)
- [wiki/08 — GPU Acceleration & Benchmarks](../../wiki/08-gpu-acceleration-and-benchmarks.md)
- [synthetic-heron-14q/hardware.json](../../hardware_configs/synthetic-heron-14q/hardware.json)
- [ibmq-ourense-2019-09-29/hardware.json](../../hardware_configs/ibmq-ourense-2019-09-29/hardware.json)
- [examples/py_gpu_quickstart.py](../../examples/py_gpu_quickstart.py)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: verified` — cozy Level 1 walkthrough, 3-beat arc, honesty-flag receipts, Portal Jump Box)
- [lesson.ipynb](lesson.ipynb) (`status: verified` — live-executed on CPU with `HYQ_USE_GPU=0`, `0` errors, `0` stderr, two `dpi=140` plots)

## Hard Invariants

- Track: `hyq` (`HYQ_ABI = 3`); assert `"qising" not in sys.modules`.
- Close every `Compiler` and simulator handle with `contextlib.ExitStack` and verify `handle.closed is True`.
- Print decoded `flag_names`, `qpu_equivalent`, and `Cost` receipts on every evaluation.
- Use the `HYQ_USE_GPU == "1"` guard helper when selecting `GpuNoisySim` or `GpuNoiselessSim`.

## Check

Verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and zero errors/stderr in [lesson.ipynb](lesson.ipynb).
