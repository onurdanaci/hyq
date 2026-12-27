---
title: "qising Linear Solver, Krylov Reference, Discrete LS & LNS"
description: "Two-phase invariant-J Ising Ax=b solver, FP64 PCG/CGLS honesty control, binary/L0 least squares, and Large Neighborhood Search"
type: object
cluster: ising
universe: live
status: verified
entity: include/qising/solvers.h
---

# `qising_linsolver_t`, `REF_KRYLOV_FP64`, Binary LS & LNS

Higher-level numerical and decomposition solvers layered on `include/qising/core.h` (`QISING_ABI = 1`, `r024b`).

## Why this shape
Separating symbolic pattern analysis (`analyze_csr`) from numeric solves (`solve_csr`) lets the solver assemble coupler matrix $J$ and trigger hardware minor-embedding once per sparsity pattern, while outer defect-correction iterations update only $(h^{(k)}, E_0^{(k)})$.

## Shape
- **Encodings & options:** `QISING_ENC_BALANCED_BINARY` ($2 \le B \le 53$, exact `0.0` at all `-1`) and `QISING_ENC_EQUAL_WEIGHT` ($B \ge 1$, exact ternary at `B = 2`) declared in `include/qising/solvers.h:31-38`. `qising_linsolve_options_t` is `208` LP64 bytes (`include/qising/solvers.h:42-65`); default `use_line_search = 0` performs pure discrete trust-region acceptance (`flags = 0`), while `use_line_search = 1` stamps `QISING_FLAG_LINE_SEARCH` (`ising/src/linsolver.cpp:750-753`).
- **Two-phase solver:** `qising_linsolver_analyze_csr` hooks `qising_embedding_find_or_cache` when configured with `EXT_PHYSICAL_QPU` (`ising/src/linsolver.cpp:370-374`). `qising_linsolver_solve_csr` (`ising/src/linsolver.cpp:393`) checks SPD symmetry (`ising/src/linsolver.cpp:461`), uses `64.0 * DBL_EPSILON * afro * rnorm` Paige–Saunders stopping (`ising/src/linsolver.cpp:604`), dispatches optional factored CUDA SB (`ising/src/linsolver.cpp:702`), and falls back to `qising_sample_bqm` (`ising/src/linsolver.cpp:723`).
- **Encoding exports:** `qising_linsolve_encode_bqm` (`ising/src/linsolver.cpp:267`), `qising_linsolve_reencode_rhs` (`ising/src/linsolver.cpp:279`), `qising_linsolve_decode` (`include/qising/solvers.h:147`).
- **FP64 reference control:** `krylov_solve` (`ising/src/krylov_ref.cpp:284`) implements `frexp`/`ldexp`-scaled PCG/CGLS (`ising/src/krylov_ref.cpp:326-336`, `ising/src/krylov_ref.cpp:367`, `ising/src/krylov_ref.cpp:431`) with `Precond::build` (`ising/src/krylov_ref.cpp:218`) supporting `NONE`, `JACOBI`, and Manteuffel-shifted `IC0`, plus the `64.0 * DBL_EPSILON` floor (`ising/src/krylov_ref.cpp:314`) and honest `status = 1` handling for FP64-infeasible systems such as 35×35 bidiagonal (`ising/src/krylov_ref.cpp:347`).
- **Discrete/$L_0$ LS:** `qising_solve_binary_least_squares_csr` (`ising/src/discrete_ls.cpp:12`) applies power-of-two `frexp`/`ldexp` scaling across $(A, b, \sqrt{\lambda})$ (`ising/src/discrete_ls.cpp:45-56`) and rescales energies back by $2^{2k_2}$ (`ising/src/discrete_ls.cpp:96-99`).
- **LNS:** `qising_solve_bqm_lns` (`ising/src/lns.cpp:74`) pairs `fields`/`descend` (`ising/src/lns.cpp:21`, `ising/src/lns.cpp:33`) with subproblem sampling (`ising/src/lns.cpp:182`) preserving topology for cached embedding (`ising/src/lns.cpp:162`).

Citations: `include/qising/solvers.h:31`, `include/qising/solvers.h:42`, `ising/src/linsolver.cpp:267`, `ising/src/linsolver.cpp:279`, `ising/src/linsolver.cpp:374`, `ising/src/linsolver.cpp:393`, `ising/src/linsolver.cpp:604`, `ising/src/linsolver.cpp:702`, `ising/src/linsolver.cpp:750`, `ising/src/krylov_ref.cpp:218`, `ising/src/krylov_ref.cpp:284`, `ising/src/krylov_ref.cpp:326`, `ising/src/discrete_ls.cpp:12`, `ising/src/discrete_ls.cpp:45`, `ising/src/lns.cpp:33`, `ising/src/lns.cpp:74`

## Connected to
- **uses:** [bqm-hubo](bqm-hubo.md), [cuda-backends](cuda-backends.md), [embed-dwave-py](embed-dwave-py.md)
- **wrapped by:** `py/qising/solvers.py` (`LinearSolver`, `solve_linear`, `binary_least_squares`, `lns`)

## If you change this
- **Hits:** `include/qising/solvers.h`, `py/qising/_abi.py`, `py/qising/solvers.py`, `ising/tests/test_ising_solvers.c`.
- **Does not hit:** `include/hyq/`, `alg/` (gate-model linear solvers `VQLS`, `RT-QKLS`, `HHL`).

## Surfaces
| Surface | Role |
|---|---|
| `ising/src/{linsolver,krylov_ref,discrete_ls,lns}.cpp` | implements solver ABI |
| `ising/tests/test_ising_solvers.c` | verifies encodings, Krylov parity, L0 LS, LNS |

## See
- Sources: [include/qising/solvers.h](../../../include/qising/solvers.h), [glossary/ising.md](../../../glossary/ising.md), [wiki/12](../../../wiki/12-ising-qubo-hubo-and-dwave-annealing.md)
