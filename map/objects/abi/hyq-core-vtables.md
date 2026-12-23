---
title: "hyq_alg & hyq_backend ABI Tables"
description: "Inversion-of-control C99 role vtables and request/reply batch structs"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/core.h
---

# hyq_alg & hyq_backend (`include/hyq/core.h`)

Pure C99 function-pointer vtables decoupling quantum algorithms (`alg`) from execution engines (`core` wrappers, `sim`, and `py` QPU adapters).

## Why this shape
Algorithms never hold callbacks or simulator pointers; emitting `hyq_request` batches lets C simulators, composable wrappers (`record`, `replay`, `zne`, `readout_fix`), and Python cloud QPUs run the exact same compiled algorithm binary.

## Shape
- `hyq_op`: `a[3]` affine symbolic angles supporting 3-angle fused `HYQ_U3`, `HYQ_ECR`, `HYQ_RZZ`, and `HYQ_PAULI_ROT`.
- `hyq_item`: pairs `(circuit, theta)` with optional parameter-free `tail`, `fold`, `shots`, and `obs`.
- `hyq_backend`: includes optional trailing `quote(self, req, out)` slot for pre-execution budget enforcement across composable wrappers (`record`, `replay`, `zne`, `readout_fix`) and `ref_sim`; `NULL` falls back to `nitems` circuits and overflow-checked shot sum.
- `hyq_result`: `HYQ_FLAG_ZNE_FALLBACK` marks runtime fallback to linear ZNE weights; when `status < 0`, payload pointers may be `NULL`.
- Embedded-first-member rule (`hyq_backend base;` at offset 0 with `base.self = self`) guarantees single-free destruction.

Citations: `include/hyq/core.h:26`, `include/hyq/core.h:146`, `core/src/wrappers.c:18`

## Connected to
- **owns:** `hyq_request` (owned by `hyq_alg` until next `feed`), `hyq_reply` (owned by `hyq_backend` until next `run`)
- **joins:** [hyq-run-loop](../../processes/hyq-run-loop.md)
- **looks-like-but-is-not:** `hyq_native` (physical post-compilation circuit in `device.h`, invisible to `alg`)

## If you change this
- **Hits:** Every library (`core/`, `compile/`, `sim/`, `opt/`, `alg/`, `py/`) and `core/tests/test_ctypes_parity.py` struct layouts.
- **Does not hit:** `_tools/fetch_ibm_cal.py` JSON schema unless gate enum bit indices (`GATE_BITS`) shift.

## Surfaces
| Surface | Role |
|---|---|
| `alg/`, `core/`, `sim/`, `py/` | reads & implements vtables |
| Agents after Phase 0 | read-only (requires `agent_notebook/proposals/`) |

## See
- Source: `include/hyq/core.h`
