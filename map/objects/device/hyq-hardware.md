---
title: "hyq_hardware & hyq_native"
description: "Daily QPU calibration table and affine-symbolic compiled circuit"
type: object
cluster: device
universe: live
status: verified
entity: include/hyq/device.h
---

# hyq_hardware & hyq_native (`include/hyq/device.h`)

Hardware topology/calibration table (`T1`, `T2`, `T2star`, `eps1`, `eps2`, readout errors, optional GST PTMs) and post-routing scheduled circuit with symbolic affine angle CSR tables.

## Why this shape
Keeping compiled angles affine (`off[j] + sum coef[k] * theta[idx[k]]`) lets `compile` run Qiskit C / TKET once per `circuit->id` while variational loops rebind `theta` in nanoseconds, and feeds `sim`'s AOT $16 \times 16$ superoperator/PTM builder without re-transpiling.

## Shape
- `hyq_hardware`: times in microseconds (`us`), directed `pairs[2 * npairs]`, `native_mask` bitset over `core.h` gate enum (bits `>= 17`, including `HYQ_PAULI_ROT`, forbidden), optional `gst_ptm1` / `gst_ptm2`.
- `hyq_native`: `op_flags` (`TWIRL_2Q`, `DD_PULSE`, `FOLDED`) and `idle_before[2 * nops]`; `HYQ_PAULI_ROT` must be lowered by `compile`.
- `hyq_compile_fn(..., fold, twirl_instance, out)` & `hyq_compile_options::seed`: `twirl_instance == 0` uses identity Pauli dressing for exact 15-rate PTM; `twirl_instance >= 1` draws keyed random twirl realizations; Pass 1 routing keys only on `(seed, body->id, tail_id)`. `*out` remains valid until next compile or destroy on the same compiler instance.

Citations: `include/hyq/device.h:13`, `include/hyq/device.h:42`

## Connected to
- **owns:** physical-to-logical `layout[nlogical]`
- **owned-by:** `hyq_compiler` (`compile.h`) and `hardware_configs/*/hardware.json`
- **looks-like-but-is-not:** `hyq_circuit` (logical unrouted input circuit)

## If you change this
- **Hits:** `compile/`, `sim/`, `py/`, `_tools/fetch_ibm_cal.py`, `_tools/verify_cal_cp.py`.
- **Does not hit:** `core/`, `opt/`, or `alg/` (isolated by `_tools/check_boundaries.py`).

## Surfaces
| Surface | Role |
|---|---|
| `_tools/fetch_ibm_cal.py` | writes `hardware.json` |
| `compile/` & `sim/` | reads `hyq_hardware`, produces/consumes `hyq_native` |

## See
- Source: `include/hyq/device.h`
