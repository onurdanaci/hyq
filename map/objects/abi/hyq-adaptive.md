---
title: "QNG, VarQITE & Shadow-Pool ADAPT-VQE"
description: "Untied Pauli-rotation lowering, Fubini-Study metric solvers, and shadow-screened ADAPT-VQE"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/adaptive.h
---

# QNG, VarQITE & Shadow-Pool ADAPT-VQE (`include/hyq/adaptive.h`)

Additive `core.h`/`opt.h`/`shadows.h`/`primitives.h`-based C99 library (`r023c`) providing Quantum Natural Gradient (`QNG`), McLachlan variational imaginary-time evolution (`VarQITE`), and shadow-pool `ADAPT-VQE` (`ShadowAdapt`).

## Why this shape
Lowering every active parameterized gate occurrence (`PRX`, `U3`, `RX`/`RY`/`RZ`/`RZZ`/`PAULI_ROT`) to untied Pauli rotations gives exact parameter-shift gradients and Fubini-Study metric tensors via a single batched request per step. Sharing `qn_solve` lets `QNG` (`alpha = eta`) and McLachlan `VarQITE` (`alpha = dtau / 2`) reuse PSD clipping and damping (Trap #30). `ShadowAdapt` precomputes `C_k = (i/2)[A_k, H]` via exact mod-4 Pauli algebra so one `HYQ_COUNTS` classical-shadow batch screens the entire operator pool per macro-step (Trap #8).

## Shape
- Metric modes: `HYQ_METRIC_{DIAG,BLOCK_DIAG,FULL}` (`1`, `2`, `3`).
- Inner optimizers (`ShadowAdapt`): `HYQ_ADAPT_INNER_{COBYLA,SPSA,CMAES,QNG}` (`1..4`; `QNG` uses `BLOCK_DIAG`).
- Option structs: `hyq_qng_options` (`metric_kind` default `BLOCK_DIAG` for `QNG`, `FULL` for `VarQITE`; `clip_psd`, `enforce_monotonic`, `max_backtracks`, `reg_lambda`, `grad_tol`), `hyq_shadow_adapt_options` (`max_ops`, `use_exact_gradients`, `allow_repeat_adjacent`, `mom_k`, `n_snapshots`, `shadow_reps`, optional `ro_u`/`ro_d`).
- Constructors & accessors: `hyq_qng_new`, `hyq_varqite_new`, `hyq_shadow_adapt_new`, `hyq_qng_trajectory`, `hyq_shadow_adapt_circuit`, `hyq_shadow_adapt_history`.
- Python wrapper: `QNG`, `VarQITE`, `ShadowAdapt` (`py/hyq/adaptive.py`).

Citations: `include/hyq/adaptive.h:62`, `include/hyq/adaptive.h:63`, `include/hyq/adaptive.h:64`, `include/hyq/adaptive.h:68`, `include/hyq/adaptive.h:71`, `include/hyq/adaptive.h:89`, `include/hyq/adaptive.h:109`, `include/hyq/adaptive.h:111`, `include/hyq/adaptive.h:116`, `include/hyq/adaptive.h:118`, `include/hyq/adaptive.h:122`, `include/hyq/adaptive.h:129`, `include/hyq/adaptive.h:132`, `include/hyq/adaptive.h:138`, `alg/src/qng_varqite.c:122`, `alg/src/qng_varqite.c:468`, `alg/src/qng_varqite.c:630`, `alg/src/qng_varqite.c:752`, `alg/src/qng_varqite.c:756`, `alg/src/qng_varqite.c:760`, `alg/src/shadow_adapt.c:78`, `alg/src/shadow_adapt.c:160`, `alg/src/shadow_adapt.c:415`, `alg/src/shadow_adapt.c:497`, `alg/src/shadow_adapt.c:503`, `py/hyq/adaptive.py:176`, `py/hyq/adaptive.py:187`, `py/hyq/adaptive.py:196`

## Connected to
- **joins:** [hyq-shadows](hyq-shadows.md) (`hyq_shadow_collector_new`), [hyq-primitives](hyq-primitives.md) (`hyq_owned_circuit`), [hyq-core-vtables](hyq-core-vtables.md)
- **looks-like-but-is-not:** `hyq_gauss_newton_step` in `include/hyq/opt.h` (classical VQLS residual Gauss-Newton vs quantum Fubini-Study metric step)

## If you change this
- **Hits:** `alg/src/qng_varqite.c`, `alg/src/shadow_adapt.c`, `alg/src/adaptive_internal.h`, `py/hyq/adaptive.py`, `alg/CMakeLists.txt`, root `CMakeLists.txt`, root `Makefile`, `alg/Makefile`.
- **Does not hit:** `core/`, `compile/`, `sim/`, `cal/`.

## Surfaces
| Surface | Role |
|---|---|
| `alg/src/qng_varqite.c` | untied Pauli-rotation lowering, parameter-shift gradient, `DIAG`/`BLOCK_DIAG`/`FULL` metric, `QNG`/`VarQITE` |
| `alg/src/shadow_adapt.c` | exact mod-4 commutator `sa_commutator`, single shadow-batch screening, inner re-optimization |
| `py/hyq/adaptive.py` | stdlib `ctypes` wrappers (`QNG`, `VarQITE`, `ShadowAdapt`) |

## See
- Source: `include/hyq/adaptive.h`
