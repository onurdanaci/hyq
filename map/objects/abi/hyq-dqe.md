---
title: "Dissipative Quantum Eigensolver (DQE)"
description: "Unrolled Stinespring bath-ancilla cooling (Mode A filtered Lindblad and Mode B 3-op local weak measurement)"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/dqe.h
---

# Dissipative Quantum Eigensolver (`include/hyq/dqe.h`)

Additive `core.h`/`primitives.h`-based C99 library (`r026a` `done`, `r026b` `done`) providing two non-variational (`nparams == 0`), post-selection-free ground-state cooling algorithms on frozen `HYQ_ABI = 3` using one fresh bath ancilla per dissipative channel (`a_m = n + m`).

## Why this shape
Frozen `hyq_op` (`core.h`) is strictly unitary with no mid-circuit `RESET` or `MEASURE`. Unrolling fresh bath ancillas onto wires `n .. n + M - 1` and measuring `<H_sys x I_anc>` yields the exact Stinespring reduced density matrix across every `HYQ_ABI = 3` backend (CPU, CUDA GPU, noisy superoperators, trajectories, `ZNE`, `ReadoutFix(n_sys)`, and cloud QPUs) with zero ABI modification. `measure_ancilla_jumps` defaults to `0` so `ReadoutFix(n_sys)` never sees observable wire `N - 1 >= n_sys` outside the `n_sys` system qubits it corrects.

## Shape
- Constants: `HYQ_DQE_MAX_QUBITS = 62`, `HYQ_DQE_MAX_QUAD_ORDER = 512`.
- Enums: `HYQ_DQE_FILTER_{ERF,GAUSSIAN}` (`1, 2`), `HYQ_DQE_SPLIT_{FIRST,STRANG}` (`1, 2`), `HYQ_DQE_EVAL_{PROGRESSIVE,BATCH_ALL,FINAL_ONLY}` (`1, 2, 3`), `HYQ_DQE_KICK_{CYCLE_SUPPORT,FIRST_QUBIT}` (`1, 2`).
- Structs: `hyq_dqe_lindblad_options` (`128 B` LP64, zero implicit padding), `hyq_dqe_local_options` (`88 B` LP64, zero implicit padding), `hyq_dqe_round_value`.
- Key guards (`r026a` Re-Audit #1 `PASS 0/0/0`):
  - `dq_wval` computes quadrature weights strictly from dimensionless products (`|u| < 1e-8` guard, `MEDIUM-02`), preserving scale invariance across `alpha = 1e-300 .. 1e300` when `coherent_drift == 0`, and skips the `drift_steps > INT32_MAX` guard when `coherent_drift == 0`.
  - `hyq_dqe_eval_round` checks `backend->abi == HYQ_ABI` and validates `cooled_circuit` via `dq_cooled_ok`; `dq_reply_ok` checks finite `cost.seconds >= 0.0` on both `eval_round` and `feed` (`MEDIUM-01`).
  - `dq_feed` resets `converged` on non-`PROGRESSIVE` schedules (`NIT-01`); `dq_bind_init` canonicalizes `-0.0 -> +0.0` (`NIT-02`).
  - Pre-flight schedule gate cap `DQ_MAX_OPS = 2^26` returns `HYQ_E_MEMORY`.
- Exports (`9` `hyq_dqe_*` symbols): `options_init`, `circuit_new` (Mode A/B), `eval_round`, `new` (Mode A/B), `history`, `circuit`.
- Python wrapper (`py/hyq/dqe.py`, stdlib `ctypes`): `DQELindblad`, `DQELocal`, `dqe_lindblad_circuit`, `dqe_local_circuit`, `dqe_eval_round`, `HAVE_DQE_SYMBOLS`, import-time `128 B` / `88 B` `_layout_check()`, Trap `#38`/`#47`/`#48` guards.

Citations: `include/hyq/dqe.h:16`, `include/hyq/dqe.h:17`, `include/hyq/dqe.h:22`, `include/hyq/dqe.h:23`, `include/hyq/dqe.h:28`, `include/hyq/dqe.h:29`, `include/hyq/dqe.h:34`, `include/hyq/dqe.h:35`, `include/hyq/dqe.h:36`, `include/hyq/dqe.h:41`, `include/hyq/dqe.h:42`, `include/hyq/dqe.h:46`, `include/hyq/dqe.h:70`, `include/hyq/dqe.h:73`, `include/hyq/dqe.h:90`, `include/hyq/dqe.h:92`, `include/hyq/dqe.h:99`, `include/hyq/dqe.h:101`, `include/hyq/dqe.h:102`, `include/hyq/dqe.h:113`, `include/hyq/dqe.h:118`, `include/hyq/dqe.h:124`, `include/hyq/dqe.h:132`, `include/hyq/dqe.h:136`, `include/hyq/dqe.h:143`, `include/hyq/dqe.h:149`, `alg/src/dqe.c:25`, `alg/src/dqe.c:67`, `alg/src/dqe.c:114`, `alg/src/dqe.c:163`, `alg/src/dqe.c:182`, `alg/src/dqe.c:210`, `alg/src/dqe.c:228`, `alg/src/dqe.c:233`, `alg/src/dqe.c:241`, `alg/src/dqe.c:339`, `alg/src/dqe.c:348`, `alg/src/dqe.c:369`, `alg/src/dqe.c:386`, `alg/src/dqe.c:422`, `alg/src/dqe.c:450`, `alg/src/dqe.c:480`, `alg/src/dqe.c:499`, `alg/src/dqe.c:515`, `alg/src/dqe.c:523`, `alg/src/dqe.c:544`, `alg/src/dqe.c:562`, `alg/src/dqe.c:589`, `alg/src/dqe.c:601`, `alg/src/dqe.c:645`, `alg/src/dqe.c:668`, `alg/src/dqe.c:755`, `alg/src/dqe.c:771`, `alg/src/dqe.c:799`, `alg/src/dqe.c:809`, `alg/src/dqe.c:859`, `alg/src/dqe.c:882`, `alg/src/dqe.c:913`, `alg/src/dqe.c:925`, `py/hyq/dqe.py:45`, `py/hyq/dqe.py:55`, `py/hyq/dqe.py:63`, `py/hyq/dqe.py:86`, `py/hyq/dqe.py:93`, `py/hyq/dqe.py:119`, `py/hyq/dqe.py:131`, `py/hyq/dqe.py:223`, `py/hyq/dqe.py:243`, `py/hyq/dqe.py:263`, `py/hyq/dqe.py:288`, `py/hyq/dqe.py:304`, `py/hyq/dqe.py:327`

## Connected to
- **joins:** [hyq-primitives](hyq-primitives.md) (`hyq_owned_circuit`, `hyq__ex_hplan`), [hyq-core-vtables](hyq-core-vtables.md) (`hyq_alg`, `hyq_backend`)
- **looks-like-but-is-not:** `hyq_varqite_new` in `include/hyq/adaptive.h` (variational McLachlan imaginary-time projection vs non-variational unrolled Stinespring cooling)

## If you change this
- **Hits:** `alg/src/dqe.c`, `alg/tests/test_dqe.c`, `py/hyq/dqe.py`, `py/hyq/__init__.py`, `py/tests/test_dqe.py`, `alg/CMakeLists.txt`, root `CMakeLists.txt`, root `Makefile`, `alg/Makefile`.
- **Does not hit:** `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `include/qising/`, `ising/`, `py/qising/`.

## Surfaces
| Surface | Role |
|---|---|
| `alg/src/dqe.c` | Mode A (`dq_lind_setup`, `dq_wval`, `dq_lind_round`), Mode B (`dq_loc_setup`, `dq_loc_step`), checkpoints, `hyq_alg` vtable |
| `py/hyq/dqe.py` | stdlib `ctypes` wrappers (`DQELindblad`, `DQELocal`, `dqe_*_circuit`, `dqe_eval_round`) |
| `examples/dqe_cooling_demo.py` | 6-section zero-overlap, frustrated, Mode A vs B, ASCII draw, noisy Ourense, and CPU/GPU parity demo |

## See
- Source: `include/hyq/dqe.h`
- Wiki: [14 — Dissipative Quantum Eigensolver](../../../wiki/14-dissipative-quantum-eigensolver.md)
- Glossary: [dissipative-quantum-eigensolver.md](../../../glossary/dissipative-quantum-eigensolver.md)
