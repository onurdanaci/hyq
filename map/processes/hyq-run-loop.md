---
title: "hyq_run & Composable Wrapper Loop"
description: "Pre-request budget check, lossless %a replay, ZNE, readout fix, sim/GPU engines, CircuitTap, and shadow_collect"
type: process
status: verified
consumes: [../objects/abi/hyq-core-vtables.md, ../objects/abi/hyq-shadows.md, ../objects/device/hyq-gpu-backend.md]
produces: [../objects/abi/hyq-core-vtables.md, ../objects/abi/hyq-shadows.md]
---

# hyq_run & wrapper pipeline (`core/src/hyq_run.c`)

Drives any `hyq_alg` (including `hyq_qaoa_new`, `hyq_qkernel_ext_new`, and `hyq_shadow_collector_new` / `shadow_collect`) against any `hyq_backend` (composable wrappers, CPU OpenMP engines, CUDA GPU vtables, or Python `CircuitTap` / QPU adapters) until `HYQ_DONE` or pre-request `HYQ_E_BUDGET`.

## Input → Movement → Output
1. Queries `alg->next` for a `hyq_request` batch (`shadow_collect` emits adjacent `HYQ_COUNTS` items sharing `(circuit, theta, fold)` with content-hashed basis tails), calls `backend->quote` (if non-NULL; wrappers compose quotes including `replay` REQ-header peek and `readout_fix` sub-request expansion), and checks overflow-safe `hyq_budget` *before* dispatching `backend->run`.
2. Passes request down composable wrappers (`zne` sorts folds ascending, validates `EXP_ASYMPTOTIC` 3-point equal spacing, uses cancellation-free Prony + analytical Jacobian, and sets `HYQ_FLAG_ZNE_FALLBACK` on fallback; `readout_fix` expands asymmetric sub-Paulis and rejects out-of-range bits / NaN calibrations; `record`/`replay` persists IEEE-754 `%a` hex-floats with shape validation and failed-item NULL safety; Python `CircuitTap._execute` observes items via `_snap_item` before forwarding via `_forward(req)`, optionally compiling slots via `_compile_slot`).
3. Dispatches state evolution inside `sim/src/hyq_sim.cpp`:
   - `HYQ_SIM_PTM_PAULI` (CPU or GPU), `HYQ_SIM_SUPEROP_2N` (`so_simulate` on CPU or `gpu_so` on device), `HYQ_SIM_DENSITY_MAT`, `HYQ_SIM_NATIVE_SV`, or `HYQ_SIM_TRAJECTORIES` (`traj_item` on CPU / `gpu_traj_item` on device, requiring `shots > 0`).
   - Multi-sample noisy twirl sweeps enforce `TwirlShape::same` (`act == act0 && layout == layout0`, Trap #50) across samples before accumulating on host or device (`hyq_gpu_accumulate`).
4. Validates `reply->request_id == req->id`, finite non-negative `cost.seconds`, overflow-safe `hyq_cost` accumulation, and feeds `alg->feed`.

## Why this shape
Checking budget prior to `backend->run` prevents an expensive QPU batch from launching over budget; `%a` hex-float logging guarantees bitwise-exact deterministic resume without custom algorithm serializers; keeping host validation, keyed shot RNG, and honesty flags outside GPU kernels ensures CPU/GPU parity across identical seeds.

## Steps
1. Pre-request quote & budget guard: `core/src/hyq_run.c:58`, `core/src/hyq_run.c:86`
2. Reply ID and item-status validation: `core/src/hyq_run.c:117`, `core/src/hyq_run.c:130`
3. Hex-float `%a` record & partial-log replay fallback: `core/src/wrappers.c:86`, `core/src/wrappers.c:130`, `core/src/wrappers.c:187`, `core/src/wrappers.c:336`, `core/src/wrappers.c:350`, `core/src/wrappers.c:611`
4. Richardson/linear/Prony ZNE & asymmetric readout tensor inversion: `core/src/wrappers.c:651`, `core/src/wrappers.c:837`, `core/src/wrappers.c:982`, `core/src/wrappers.c:1092`, `core/src/wrappers.c:1281`, `core/src/wrappers.c:1452`
5. `SUPEROP_2N`, `TRAJECTORIES`, twirl-shape check & GPU accumulator dispatch: `sim/src/hyq_sim.cpp:976`, `sim/src/hyq_sim.cpp:1109`, `sim/src/hyq_sim.cpp:1346`, `sim/src/hyq_sim.cpp:1374`, `sim/src/hyq_sim.cpp:1677`, `sim/src/superop_2n.hpp:349`, `sim/src/trajectories.hpp:606`
6. Python `CircuitTap` in-loop snapshot hook, standalone pre-run `peek_circuits`, & `shadow_collect` driver: `py/hyq/tap.py:24`, `py/hyq/tap.py:109`, `py/hyq/tap.py:125`, `py/hyq/tap.py:216`, `alg/src/shadows.c:576`, `py/hyq/shadows.py:509`

## If you change this
- **Hits:** `core/tests/test_core.c`, `core/tests/test_ctypes_parity.py`, `HYQ_LOG_V2` replay files, GPU/CPU twirl parity (`sim/src/hyq_sim.cpp`), and `CircuitTap` / `ShadowCollector` wrappers.
- **Does not hit:** Internal optimizer math in `opt/` or offline calibration parsing in `cal/`.

## Surfaces
| Surface | Role |
|---|---|
| C callers & Python `ctypes` | invokes `hyq_run`, `shadow_collect`, or steps vtable directly |
| `CircuitTap` (`py/hyq/tap.py`) | wraps any backend to record `CircuitSnapshot`s during `hyq_run` |

## See
- Objects: [hyq-core-vtables](../objects/abi/hyq-core-vtables.md), [hyq-shadows](../objects/abi/hyq-shadows.md), [hyq-gpu-backend](../objects/device/hyq-gpu-backend.md)
- Source: `core/src/hyq_run.c`, `sim/src/hyq_sim.cpp`
