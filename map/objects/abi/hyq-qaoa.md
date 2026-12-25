---
title: "hyq_qaoa_options & QAOA Constructor"
description: "Additive QAOA algorithm builder (X and XY-ring mixers) and diagonal cost evaluator"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/qaoa.h
---

# hyq_qaoa_options & QAOA (`include/hyq/qaoa.h`)

Additive QAOA constructor on the frozen `HYQ_ABI = 3` surface, depending only on `core.h` and `opt.h` (never `device.h`, `compile.h`, `sim.h`, or `cal.h`).

## Why this shape
Keeping QAOA parameterized over a borrowed `hyq_opt` and diagonal `hyq_observable` lets the same `hyq_alg` run unchanged across `ref_sim`, noisy `libhyq_sim` backends, GPU backends, and wrappers while enforcing overflow-safe circuit bounds (`HYQ_QAOA_MAX_DEPTH = 65536`) and optional final `HYQ_COUNTS` bitstring decoding.

## Shape
- Mixers: `HYQ_QAOA_MIXER_X = 1` (`|+>^n` init, `RX(2 beta_l)`), `HYQ_QAOA_MIXER_XY_RING = 2` (X-prepared `init_bitstring`, Hamming-weight-conserving even/odd ring bonds, `nqubits >= 2`).
- `hyq_qaoa_options`: `struct_size`, `depth_p` (`1 <= p <= 65536`, default `2`, `nparams = 2 p`), `mixer_kind`, `init_bitstring`, `shots_per_eval` (`0` => exact `<H_C>`), `final_sample_shots`, `seed` (mixed into circuit ids).
- `hyq_qaoa_new`: returns `hyq_alg *` borrowing `opt`; `report()` packs `3 + 2 p` values (`[best <H_C>, best bitstring as double or -1.0, classical C(z) or 0.0, gamma_0..gamma_{p-1}, beta_0..beta_{p-1}]`); requires diagonal `cost_H` (`x == 0`, `1 <= nqubits <= 62`).
- `hyq_qaoa_eval_cost`: classical `sum_t c_t (-1)^popcount(z & z_t)` returning `NAN` on invalid input.
- Python binding (`py/hyq/algorithms.py`): `HYQ_QAOA_MIXER_{X,XY_RING}`, `HYQ_QAOA_MAX_DEPTH`, `HyqQaoaOptions`, import-time `_qaoa_layout_check()`, `qaoa_eval_cost`, and `QAOA(Algorithm)` with `.unpack()` matching the `3 + 2 p` report layout.

Citations: `include/hyq/qaoa.h:11`, `include/hyq/qaoa.h:14`, `include/hyq/qaoa.h:15`, `include/hyq/qaoa.h:19`, `include/hyq/qaoa.h:30`, `include/hyq/qaoa.h:40`, `include/hyq/qaoa.h:44`, `alg/src/qaoa.c:50`, `alg/src/qaoa.c:94`, `alg/src/qaoa.c:329`, `alg/src/qaoa.c:404`, `py/hyq/algorithms.py:389`, `py/hyq/algorithms.py:394`, `py/hyq/algorithms.py:409`, `py/hyq/algorithms.py:419`, `py/hyq/algorithms.py:432`, `py/hyq/algorithms.py:461`

## Connected to
- **joins:** [hyq-core-vtables](hyq-core-vtables.md), [hyq-run-loop](../../processes/hyq-run-loop.md)
- **looks-like-but-is-not:** `hyq_ansatz_qaoa_new` in [hyq-ansatz](hyq-ansatz.md) (circuit builder for `hyq_vqe_new`, supporting `XY_CUSTOM` and `WARM_START`)

## If you change this
- **Hits:** `alg/src/qaoa.c`, `py/hyq/algorithms.py` (`_qaoa_layout_check()` fails at `import hyq` if struct layout drifts), `py/tests/test_qaoa.py`, `alg/CMakeLists.txt`, root `CMakeLists.txt` (`hyq_shared`), root `Makefile`, `alg/Makefile`, and `alg/tests/test_qaoa.c`.
- **Does not hit:** `core/`, `compile/`, `sim/`, `cal/`.

## Surfaces
| Surface | Role |
|---|---|
| `alg/src/qaoa.c` | builds diagonal cost circuit, drives borrowed `hyq_opt`, decodes best bitstring |
| `py/hyq/algorithms.py` | `HyqQaoaOptions`, `QAOA(Algorithm)`, `qaoa_eval_cost`, and `3 + 2 p` `.unpack()` |
| C / Python callers | invoke `hyq_qaoa_new` / `QAOA` through `hyq_run` |

## See
- Source: `include/hyq/qaoa.h`
