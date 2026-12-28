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
- Constants: `HYQ_DQE_MAX_QUBITS = 62` (`include/hyq/dqe.h:16`), `HYQ_DQE_MAX_QUAD_ORDER = 512` (`include/hyq/dqe.h:17`).
- Enums: `HYQ_DQE_FILTER_ERF = 1` (`include/hyq/dqe.h:22`), `HYQ_DQE_FILTER_GAUSSIAN = 2` (`include/hyq/dqe.h:23`), `HYQ_DQE_SPLIT_FIRST = 1` (`include/hyq/dqe.h:28`), `HYQ_DQE_SPLIT_STRANG = 2` (`include/hyq/dqe.h:29`), `HYQ_DQE_EVAL_PROGRESSIVE = 1` (`include/hyq/dqe.h:34`), `HYQ_DQE_EVAL_BATCH_ALL = 2` (`include/hyq/dqe.h:35`), `HYQ_DQE_EVAL_FINAL_ONLY = 3` (`include/hyq/dqe.h:36`), `HYQ_DQE_KICK_CYCLE_SUPPORT = 1` (`include/hyq/dqe.h:41`), `HYQ_DQE_KICK_FIRST_QUBIT = 2` (`include/hyq/dqe.h:42`).
- Structs: `hyq_dqe_lindblad_options` (`128 B` LP64, zero implicit padding; `include/hyq/dqe.h:46`..`include/hyq/dqe.h:70`), `hyq_dqe_local_options` (`88 B` LP64, zero implicit padding; `include/hyq/dqe.h:73`..`include/hyq/dqe.h:90`), `hyq_dqe_round_value` (`include/hyq/dqe.h:92`..`include/hyq/dqe.h:99`).
- Exports (`9` `hyq_dqe_*` symbols):
  - `hyq_dqe_lindblad_options_init` (`include/hyq/dqe.h:101`, `alg/src/dqe.c:589`), `hyq_dqe_local_options_init` (`include/hyq/dqe.h:102`, `alg/src/dqe.c:601`).
  - `hyq_dqe_lindblad_circuit_new` (`include/hyq/dqe.h:113`, `alg/src/dqe.c:645`), `hyq_dqe_local_circuit_new` (`include/hyq/dqe.h:118`, `alg/src/dqe.c:668`).
  - `hyq_dqe_eval_round` (`include/hyq/dqe.h:124`, `alg/src/dqe.c:544`).
  - `hyq_dqe_lindblad_new` (`include/hyq/dqe.h:132`, `alg/src/dqe.c:859`), `hyq_dqe_local_new` (`include/hyq/dqe.h:136`, `alg/src/dqe.c:882`).
  - `hyq_dqe_history` (`include/hyq/dqe.h:143`, `alg/src/dqe.c:913`), `hyq_dqe_circuit` (`include/hyq/dqe.h:149`, `alg/src/dqe.c:925`).
- Implementation helpers (`alg/src/dqe.c`):
  - Pre-flight schedule gate cap `DQ_MAX_OPS = 2^26` (`alg/src/dqe.c:25`) checked against `per_round * L->R` (`alg/src/dqe.c:348`), returning `HYQ_E_MEMORY`.
  - Pauli emission & merging: `dq_rot` (`alg/src/dqe.c:67`), `dq_merge` (`alg/src/dqe.c:114`), `dq_trotter` (`alg/src/dqe.c:210`).
  - `dq_bind_init` (`alg/src/dqe.c:163`) canonicalizes `-0.0 -> +0.0` (`alg/src/dqe.c:182`, `NIT-02`).
  - Mode A (`dq_lind_setup` `alg/src/dqe.c:241`, `dq_vnode` `alg/src/dqe.c:369`, `dq_lind_round` `alg/src/dqe.c:386`): `dq_wval` (`alg/src/dqe.c:228`) computes quadrature weights strictly from dimensionless products (`|u| < 1e-8` guard, `alg/src/dqe.c:233`, `MEDIUM-02`), preserving scale invariance across `alpha = 1e-300 .. 1e300` with `coherent_drift == 0` and explicit `gap_est`/`spec_bound`/`filter_sigma`/`quad_s_max`/`tau` scaled with `H` (auto defaults hold only for `||H_nid||_1 >= 0.4` due to the absolute `0.1` `gap_est` floor); skips `drift_steps > INT32_MAX` when `coherent_drift == 0` (`alg/src/dqe.c:339`, `alg/src/dqe.c:348`).
  - Mode B: `dq_loc_setup` (`alg/src/dqe.c:422`), `dq_loc_step` (`alg/src/dqe.c:450`).
  - Checkpoint planning & parsing: `dq_ck_plan` (`alg/src/dqe.c:480`), `dq_ck_parse` (`alg/src/dqe.c:499`).
  - Validation guards (`r026a` Re-Audit #1 `PASS 0/0/0`): `dq_reply_ok` checks finite `cost.seconds >= 0.0` (`alg/src/dqe.c:515`, `MEDIUM-01`); `dq_cooled_ok` validates `cooled_circuit` (`alg/src/dqe.c:523`); `hyq_dqe_eval_round` checks `backend->abi == HYQ_ABI` and `cooled_circuit` (`alg/src/dqe.c:562`).
  - `hyq_alg` vtable: `dq_next` (`alg/src/dqe.c:755`), `dq_feed` (`alg/src/dqe.c:771`) recomputes `converged` from the plateau run on non-`PROGRESSIVE` schedules (`alg/src/dqe.c:799`, `NIT-01`), `dq_report` (`alg/src/dqe.c:809`).
- Python wrapper (`py/hyq/dqe.py`, stdlib `ctypes`): `HyqDqeLindbladOptions` (`py/hyq/dqe.py:45`), `HyqDqeLocalOptions` (`py/hyq/dqe.py:55`), `HyqDqeRoundValue` (`py/hyq/dqe.py:63`), `HAVE_DQE_SYMBOLS` (`py/hyq/dqe.py:86`), import-time `128 B` / `88 B` `_layout_check()` (`py/hyq/dqe.py:93`), `_enum` (`py/hyq/dqe.py:119`), `_fill` (`py/hyq/dqe.py:131`), `_DQE` (`py/hyq/dqe.py:223`), `DQELindblad` (`py/hyq/dqe.py:243`), `DQELocal` (`py/hyq/dqe.py:263`), `dqe_lindblad_circuit` (`py/hyq/dqe.py:288`), `dqe_local_circuit` (`py/hyq/dqe.py:304`), `dqe_eval_round` (`py/hyq/dqe.py:327`).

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
