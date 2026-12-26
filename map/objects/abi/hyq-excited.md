---
title: "Excited-State Algorithms & GEVP"
description: "Regularized Hermitian GEVP, operator QSE, multi-state NO-QKD, 3-mode VQD, and weighted SSVQE"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/excited.h
---

# Excited-State Algorithms & GEVP (`include/hyq/excited.h`)

Additive `core.h`/`opt.h`/`primitives.h`-based C99 library (`r023b`) implementing a regularized Hermitian generalized eigensolver (`hyq_gevp_solve_hermitian`), operator quantum subspace expansion (`QSE`), multi-state non-orthogonal quantum Krylov diagonalization (`NO-QKD`), variational quantum deflation (`VQD`), and subspace-search VQE (`SSVQE`).

## Why this shape
Sharing `ex_internal.h` QWC/tail helpers and `hyq_owned_circuit` builders prevents heap-address leaks into circuit IDs (Trap #35 / #49). `NO-QKD` reuses a single `(n+1)`-qubit `HYQ_OVERLAP_CTRL_BOTH` Hadamard body across ancilla `X`/`Y` bases and QWC cliques, `hyq_gevp_solve_hermitian` scales `S` and `H` independently with relative PSD checking and scaled residuals (Traps #30 / #32), and `VQD` re-measures unpenalized `<H>` at each optimal `theta_k*`.

## Shape
- Overlap modes: `HYQ_EXCITED_OVERLAP_{ADJOINT,DESTRUCTIVE_SWAP,SWAP_TEST}` (`1`, `2`, `3`).
- Option structs (`struct_size` + `*_options_init`): `hyq_qse_options`, `hyq_noqkd_options`, `hyq_vqd_options`, `hyq_ssvqe_options` (`fold` defaults to `1`, Trap #9; `shots_per_group == 0` sets `HYQ_FLAG_EXACT`).
- GEVP solver: `hyq_gevp_solve_hermitian` — Hermitizes and scales `S`/`H`, rejects `sigma < -tau` (`tau = max(sv_tol, 1e-12) * sigmax`), computes residual in units of `qs = max(hmax, smax |E|)` and first-order shot error `sigma` as a scaled 2-norm.
- Constructors & diagnostics: `hyq_qse_new`, `hyq_noqkd_new`, `hyq_vqd_new`, `hyq_ssvqe_new`, `hyq_qse_diagnostics`, `hyq_vqd_max_overlap`.
- Python wrapper: `HyqQseOptions`, `HyqNoqkdOptions`, `HyqVqdOptions`, `HyqSsvqeOptions`, `gevp_solve`, `subspace_split`, `QSE`, `NOQKD`, `VQD`, `SSVQE` (`py/hyq/excited.py`).

Citations: `include/hyq/excited.h:38`, `include/hyq/excited.h:39`, `include/hyq/excited.h:40`, `include/hyq/excited.h:43`, `include/hyq/excited.h:54`, `include/hyq/excited.h:65`, `include/hyq/excited.h:80`, `include/hyq/excited.h:90`, `include/hyq/excited.h:103`, `include/hyq/excited.h:110`, `include/hyq/excited.h:115`, `include/hyq/excited.h:120`, `include/hyq/excited.h:123`, `include/hyq/excited.h:127`, `include/hyq/excited.h:130`, `alg/src/qse.c:324`, `alg/src/qse.c:400`, `alg/src/qse.c:433`, `alg/src/qse.c:540`, `alg/src/qse.c:851`, `alg/src/qse.c:956`, `alg/src/qse.c:1008`, `alg/src/qse.c:1086`, `alg/src/vqd.c:277`, `alg/src/vqd.c:426`, `alg/src/vqd.c:497`, `alg/src/vqd.c:514`, `py/hyq/excited.py:177`, `py/hyq/excited.py:199`, `py/hyq/excited.py:217`, `py/hyq/excited.py:237`, `py/hyq/excited.py:261`, `py/hyq/excited.py:321`

## Connected to
- **joins:** [hyq-primitives](hyq-primitives.md) (`hyq_owned_circuit`, `HYQ_OVERLAP_CTRL_BOTH`), [hyq-core-vtables](hyq-core-vtables.md)
- **looks-like-but-is-not:** `hyq_skqd_new` in `include/hyq/alg.h` (sampled Krylov bitstring discovery vs non-orthogonal Hadamard-test `NO-QKD`)

## If you change this
- **Hits:** `alg/src/qse.c`, `alg/src/vqd.c`, `alg/src/ex_internal.h`, `py/hyq/excited.py`, `alg/CMakeLists.txt`, root `CMakeLists.txt`, root `Makefile`, `alg/Makefile`.
- **Does not hit:** `core/`, `compile/`, `sim/`, `cal/`.

## Surfaces
| Surface | Role |
|---|---|
| `alg/src/qse.c` | `hyq_gevp_solve_hermitian`, `QSE`, `NO-QKD` (`CTRL_BOTH` shared-body tails), `hyq_qse_diagnostics` |
| `alg/src/vqd.c` | `VQD` (3 overlap modes, unpenalized re-measurement), `SSVQE`, `hyq_vqd_max_overlap` |
| `py/hyq/excited.py` | stdlib `ctypes` wrappers (`gevp_solve`, `subspace_split`, `QSE`, `NOQKD`, `VQD`, `SSVQE`) |

## See
- Source: `include/hyq/excited.h`
