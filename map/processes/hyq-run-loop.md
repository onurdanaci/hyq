---
title: "hyq_run & Composable Wrapper Loop"
description: "Pre-request budget check, lossless %a replay checkpointing, ZNE, and readout inversion"
type: process
status: verified
consumes: [../objects/abi/hyq-core-vtables.md]
produces: [../objects/abi/hyq-core-vtables.md]
---

# hyq_run & wrapper pipeline (`core/src/hyq_run.c`)

Drives any `hyq_alg` against any `hyq_backend` (or nested chain of `record`, `replay`, `zne`, `readout_fix` wrappers) until `HYQ_DONE` or pre-request `HYQ_E_BUDGET`.

## Input → Movement → Output
1. Queries `alg->next` for a `hyq_request` batch, calls `backend->quote` (if non-NULL; wrappers compose quotes including `replay` REQ-header peek and `readout_fix` sub-request expansion), and checks overflow-safe `hyq_budget` *before* dispatching `backend->run`.
2. Passes request down composable wrappers (`zne` sorts folds ascending, validates `EXP_ASYMPTOTIC` 3-point equal spacing, uses cancellation-free Prony + analytical Jacobian, and sets `HYQ_FLAG_ZNE_FALLBACK` on fallback; `readout_fix` expands asymmetric sub-Paulis and rejects out-of-range bits / NaN calibrations; `record`/`replay` persists IEEE-754 `%a` hex-floats with shape validation and failed-item NULL safety).
3. Validates `reply->request_id == req->id`, finite non-negative `cost.seconds`, overflow-safe `hyq_cost` accumulation, and feeds `alg->feed`.

## Why this shape
Checking budget prior to `backend->run` prevents an expensive QPU batch from launching over budget, and `%a` hex-float logging guarantees bitwise-exact deterministic resume without custom algorithm serializers.

## Steps
1. Pre-request budget guard: `core/src/hyq_run.c:52`
2. Reply ID and item-status validation: `core/src/hyq_run.c:77`
3. Hex-float `%a` record & partial-log replay fallback: `core/src/wrappers.c:30`, `core/src/wrappers.c:139`
4. Richardson/linear ZNE & asymmetric readout tensor inversion: `core/src/wrappers.c:303`, `core/src/wrappers.c:455`

## If you change this
- **Hits:** `core/tests/test_core.c`, `core/tests/test_ctypes_parity.py`, and existing `HYQ_LOG_V2` replay files.
- **Does not hit:** Internal optimizer math in `opt/` or PTM lowering in `sim/`.

## Surfaces
| Surface | Role |
|---|---|
| C callers & Python `ctypes` | invokes `hyq_run` or steps vtable directly |

## See
- Objects: [hyq-core-vtables](../objects/abi/hyq-core-vtables.md)
- Source: `core/src/hyq_run.c`
