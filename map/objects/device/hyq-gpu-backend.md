---
title: "hyq_gpu_info & GPU Backend Constructors"
description: "Additive CUDA GPU execution vtables and CPU-only stub contract in libhyq_sim"
type: object
cluster: device
universe: live
status: verified
entity: include/hyq/gpu.h
---

# hyq_gpu_info & GPU Backends (`include/hyq/gpu.h`)

Additive CUDA backend surface of `libhyq_sim` (not part of the frozen `HYQ_ABI = 3` set). Exposes ordinary `hyq_backend` vtables (`abi = HYQ_ABI`) while keeping validation, calibration, compile cache, readout inversion, and honesty flags on the host; CPU-only builds link the same symbols via `gpu_stub.c` (`available = 0`, constructors return `NULL`).

## Why this shape
Running only state evolution and small readouts on the device guarantees bitwise-matching host validation and keyed shot RNG across CPU and GPU runs, and a fixed 176-byte LP64 `hyq_gpu_info` struct with explicit padding preserves `ctypes` parity across builds without changing `sim.h`.

## Shape
- `hyq_gpu_info`: `struct_size` (`176` on LP64, `0` accepted on input), `available`, `device_count`, `device_id`, `compute_major`, `compute_minor`, explicit `reserved` pad (offset 28), `total_vram_bytes` (offset 32), `free_vram_bytes` (offset 40), `name[128]` (offset 48).
- Supported methods: noiseless `HYQ_SIM_NATIVE_SV` (`1..26Q`), `HYQ_SIM_PTM_PAULI` (`1..13Q`), `HYQ_SIM_SUPEROP_2N` (`1..13Q`); noisy `HYQ_SIM_PTM_PAULI` (`1..13Q` active), `HYQ_SIM_SUPEROP_2N` (`1..13Q` active), `HYQ_SIM_TRAJECTORIES` (`1..24Q` active).
- Entry points: `hyq_gpu_available`, `hyq_gpu_query` (restores caller's CUDA device), `hyq_sim_gpu_noiseless_new`, `hyq_sim_gpu_noisy_new`. Free-memory shortfall (minus 128 MiB reserve) fails `HYQ_E_MEMORY` without poisoning the backend.
- Multi-sample twirl accumulation uses `hyq_gpu_accumulate` guarded by `TwirlShape::same` (`act == act0 && layout == layout0`, Trap #50).
- Python wrapper: `HyqGpuInfo`, `GpuInfo`, `gpu_available`, `gpu_info`, `GpuNoiselessSim`, `GpuNoisySim` (`py/hyq/gpu.py`).

Citations: `include/hyq/gpu.h:22`, `include/hyq/gpu.h:33`, `include/hyq/gpu.h:36`, `include/hyq/gpu.h:41`, `include/hyq/gpu.h:44`, `include/hyq/gpu.h:45`, `sim/src/hyq_sim.cpp:521`, `sim/src/hyq_sim.cpp:1109`, `sim/src/hyq_sim.cpp:1374`, `sim/src/hyq_sim.cpp:1476`, `sim/src/hyq_sim.cpp:2012`, `sim/src/hyq_sim.cpp:2017`, `sim/src/sim_gpu_iface.h:96`, `sim/src/gpu_stub.c:10`, `sim/src/gpu_stub.c:12`, `sim/src/gpu_kernels.cu:1036`, `sim/src/gpu_kernels.cu:1038`, `py/hyq/gpu.py:34`, `py/hyq/gpu.py:60`, `py/hyq/gpu.py:109`, `py/hyq/gpu.py:122`

## Connected to
- **joins:** [hyq-core-vtables](../abi/hyq-core-vtables.md), [hyq-run-loop](../../processes/hyq-run-loop.md)
- **looks-like-but-is-not:** `hyq_sim_noiseless_new` / `hyq_sim_noisy_new` (CPU OpenMP engines in `sim.h`)

## If you change this
- **Hits:** `sim/src/hyq_sim.cpp`, `sim/src/gpu_kernels.cu`, `sim/src/gpu_stub.c`, `sim/src/sim_gpu_iface.h`, and `py/hyq/gpu.py` (`HyqGpuInfo` layout).
- **Does not hit:** `core/`, `opt/`, `alg/`, or `cal/` (additive header includes only `sim.h`).

## Surfaces
| Surface | Role |
|---|---|
| `sim/src/gpu_kernels.cu` / `gpu_stub.c` | CUDA device kernels vs CPU-only stub symbols |
| `sim/src/hyq_sim.cpp` | host validation, twirl-shape check, GPU dispatch |
| `py/hyq/gpu.py` | Python `ctypes` wrapper (`GpuNoiselessSim`, `GpuNoisySim`) |

## See
- Source: `include/hyq/gpu.h`
