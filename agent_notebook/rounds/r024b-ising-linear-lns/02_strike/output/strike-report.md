# r024b strike report — qising linear solver, binary/L0 least squares, LNS

Author: Claude Opus (Hitman). Code commit: `def0616`, which builds on the r024a fixes at `ddbb73a`. Auditor: Carbon (`03_polemos`); this stage does not audit itself.

## What was delivered

| Path | Content |
|---|---|
| `include/qising/solvers.h` | C99 ABI that includes `"qising/core.h"` only. Enums: `QISING_MATRIX_{GENERAL, SPD}`, `QISING_PRECOND_{NONE, JACOBI, IC0}`, `QISING_ENC_{BALANCED_BINARY, EQUAL_WEIGHT}`. `qising_linsolve_options_t` (208 B) and `qising_linsolve_stats_t` (72 B), both with `struct_size` + `reserved` and LP64 static asserts. Opaque `qising_linsolver_t` with `create`/`destroy`, `analyze_csr` (phase 1: symbolic structure, pattern-BQM `topology_hash`, embedding hook) and `solve_csr` (phase 2; `const` inputs are never mutated). Also `get_topology`, `qising_linsolve_encode_bqm` / `reencode_rhs` / `decode`, `qising_solve_binary_least_squares_csr` and `qising_solve_bqm_lns`. |
| `ising/src/linsolver.cpp` | Outer trust-region loop. J is assembled **once per solve**, and each outer step changes only h and E₀ via `qising_bqm_update_linear_and_offset`. Brief encodings: BALANCED_BINARY c = −2^-B, w₀ = −½, w_a = 2^-(a+1), 2 ≤ B ≤ 53; EQUAL_WEIGHT c = 0, w = 1/B, B ≥ 1. SPD uses ½xᵀAx − bᵀx (no AᵀA); GENERAL uses ½‖Ax − b‖². Power-of-two scaling of A and b, then Jacobi equilibration S = diag(M)^-½. |
| `ising/src/krylov_ref.cpp` | `REF_KRYLOV_FP64` (`QISING_FLAG_EXACT_REF`): PCG for SPD and preconditioned CGLS for GENERAL, sharing the CSR workspace and the Jacobi / IC(0) preconditioner. On an IC(0) breakdown it retries with the Manteuffel shift A + α·diag(A), α = 1e-3·2^j for j = 0..6 (`QISING_FLAG_IC0_SHIFTED`), then falls back to Jacobi. pᵀAp ≤ 0 with p ≠ 0 returns `QISING_E_NUMERIC`. Residual replacement is used. |
| `ising/src/discrete_ls.cpp` | Exact QUBO for ½‖Ax − b‖² + λ‖x‖₀ (λ < 0 → `E_ARG`). QPBO presolve is forced on in `OPTIMIZE`. |
| `ising/src/lns.cpp` | Greedy incumbent, then best-first neighbourhoods of ≤ `subproblem_size` spins seeded from frustrated / high-gain spins. The complement is folded exactly into h̃, Ẽ₀ (`qpbo_reduce`). A splice is accepted only if it is non-worsening, and a final 1-flip polish runs in `OPTIMIZE`. |
| `ising/src/solvers_internal.hpp` | CSR pattern/values, M = sym(A) or AᵀA pattern and numerics, SpMV, scaled ‖·‖₂. |
| `ising/tests/test_ising_solvers.c` | 220 checks (below). |
| `ising/Makefile`, `ising/CMakeLists.txt` | 4 new sources and the `test_ising_solvers` target. `make -C ising test` / `test-ubsan` / `test-asan` run both test binaries. Root Makefile / CMake already delegate to `ising/` and needed no edit. |

Firewall: zero edits to `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/` and `py/hyq/`. `solvers.h` includes `"qising/core.h"` only. No banned words. `HYQ_ABI` remains 3. `check_boundaries.py` → `pass`. Exports: 40 symbols, all `qising_*`.

## Math (as implemented)

- **Step.** f(x + ΔSu) − f(x) = Δ²(½uᵀ(SMS)u − uᵀSρ/Δ), with M = sym(A), ρ = r (SPD) or M = AᵀA, ρ = Aᵀr (GENERAL).
- **Spins.** With u_p = c + Σ_a w_a s_{pB+a}:
  - J_{pa,qb} = ½M_pq·w_a·w_b per stored off-diagonal entry (mirror entries add);
  - intra-variable couplers are M_pp·w_a·w_b;
  - h_{pa} = w_a(c·Σ_q M_pq − ρ_p/Δ);
  - E₀ = ½c²ΣM + ½(Σw²)ΣM_pp − cΣρ/Δ.
- **Zero RHS before any division.** If ‖r⁰‖ ≤ atol + rtol·‖b‖, return converged with `outer_iters = 0` and `rel_residual = 0.0`. With b = 0 and x₀ = 0 this always holds.
- **Acceptance (default `use_line_search = 0`).** Δf = −dᵀρ + ½dᵀMd is computed exactly from d = ΔSu, with no ½(‖rₙ‖² − ‖r‖²) cancellation, and r = b − Ax is recomputed directly. Accept iff Δf < 0, plus for SPD the guard ‖S rₙ‖ ≤ ‖S r‖. On reject, Δ ← Δ/2.
- **Box rules.**
  - Saturated (‖u‖∞ ≥ 0.75): Δ ← 2Δ.
  - Otherwise Δ ← min(Δ, max(4·Cauchy, Δ·2^(2−B))).
  - Δ₀ is the Cauchy step.
- **Line search (opt-in, `use_line_search = 1`).** Exact minimiser along d. It stamps `QISING_FLAG_LINE_SEARCH` (Trap #2 honesty).

## Kill gates (brief §3) — measured on Air; identical on laptop-01 and laptop-02

| # | Gate | Tolerance | Measured |
|---|---|---|---|
| 1 | \\|E_Ising(s) − f̃(u(s))\\| on random s; BALANCED B ∈ {2,4,6} (B = 1 → `E_ARG`), EQUAL B ∈ {1,2,4}; symmetric and nonsymmetric A | < 1e-12 | max 3.55e-15; after `reencode_rhs` ≤ 9.09e-13 |
| 2 | SPD 2D Poisson 5×5 and anisotropic 0.1:1 at B = 6: rel_residual ≤ 1e-8, monotone non-increasing residual, beats the equal-budget random-spin control, table vs `REF_KRYLOV_FP64` | ≤ 1e-8; monotone; beats control | see the benchmark table below; monotone over every prefix run; control 8.21e-3 / 1.31e-3 |
| 3 | Zero RHS → `outer_iters == 0`, `rel_residual == 0.0`; exact initial guess; indefinite / negative-diagonal → `E_NUMERIC` ("dᵀAd" message); nonsymmetric 1D upwind (GENERAL) converges | exact / ≤ 1e-8 | all exact; upwind Ising 31 steps, rel 1.27e-9 (CGLS 20 its, 1.28e-12) |
| 4a | Planted binary/L₀ CS recovery, M = 16, N = 20, k = 4, 4 trials vs Gray-code brute force; QPBO vars fixed | exact support, fixed > 0 | support exact 4/4; QUBO energy = brute-force optimum; QPBO fixed 1/1/0/0. QPBO-friendly instance (A = I + ¼ band, P = 12): 12/12 fixed |
| 4b | LNS on N = 200 sparse Ising, `subproblem_size = 40`: beats random and single-shot truncated | beats both | E_lns −279.68 vs single-shot −234.50 vs random (8000 states) −77.78; splice acceptance 1.00 (gate ≥ 0.9) |
| 5 | ASan/UBSan/LSan on 3 hosts; `check_boundaries.py`; `links.py` | clean | see the fleet table below |

Benchmark table (gate 2; Air timings, wall clock):

| Problem | Method | Iters | rel_residual | Time |
|---|---|---|---|---|
| Poisson 5×5 (n = 25) | Ising SA, B = 6, Jacobi (150 spins, 1815 couplers) | 19 | 6.89e-10 | 0.08 s |
| | random-spin control, same budget | 80 | 8.21e-3 | 1.04 s |
| | `REF_KRYLOV` PCG Jacobi | 13 | 3.49e-16 | < 1 ms |
| | `REF_KRYLOV` PCG IC(0) | 10 | 7.85e-11 | < 1 ms |
| Anisotropic 0.1:1 | Ising SA, B = 6, Jacobi | 20 | 3.88e-10 | 0.08 s |
| | random-spin control, same budget | 120 | 1.31e-3 | 1.56 s |
| | PCG Jacobi / IC(0) | 25 / 8 | 5.45e-16 / 4.33e-10 | < 1 ms |

The control is SA with β = 1e-300, 1 sweep and no polish, over reads × sweeps candidates (Trap #2), so the two arms evaluate the same number of spin states. The control's own residual is also monotone, because the acceptance rule is shared.

Extra gates beyond the brief:

| Gate | Result |
|---|---|
| line search (GENERAL) | 20 steps, rel 6.10e-10 |
| EQUAL_WEIGHT B = 4 (GENERAL) | 66 steps, rel 9.35e-10 |
| overdetermined LS 30×10 | 12 steps; max\\|x − x_CGLS\\|/max\\|x\\| = 2.14e-9 |
| κ = 200 2×2, Cauchy 50× short | box growth works: 26 steps, rel 3.58e-10 |
| diagonal 1e-3..1e3 (n = 16, 40-step cap) | Jacobi: 20 steps, 4.35e-11; no preconditioner: 7.09e-1 (Jacobi is necessary) |
| Kershaw matrix | IC(0) shift path taken, flag stamped |
| scale invariance (A·2^300, b·2^-200), Ising and Krylov | identical `outer_iters` and `rel_residual`; x₂ == x·2^-500 bitwise |
| chain N = 80 LNS vs DP ground state | exact (−73.340310337) |
| LNS sub-solver deliberately weak | never worse than the incumbent |
| LNS with 2-spin neighbourhoods and a random sub-solver | the final polish makes the result 1-flip optimal (6 seeds) |
| binary-model LNS | covered |
| `factored_cuda_sb = 1` | `E_UNSUPPORTED` |
| struct_size / reserved / NaN misuse | covered |

Full `test_ising_solvers` wall time on Air: ~8 s.

## Fleet runs (dispatched at `def0616`)

| Run | Host / toolchain | Steps | Result |
|---|---|---|---|
| [air](../../../../../runs/20261227T111702Z-local-qising-solvers-air/CONTEXT.md) | Air, Apple clang | clean, test, test-ubsan, root `qising-header-check`, `check_boundaries` | pass: core 542/0, solvers 220/0 (+UBSan) |
| [laptop-01](../../../../../runs/20261227T111702Z-laptop-01-qising-solvers-laptop01/CONTEXT.md) | gcc 11.4 + OpenMP | clean, test, test-ubsan, test-asan (ASan + UBSan + LSan), CMake build + both tests + negated `nm -D` check, `check_boundaries` | pass: 220/0 in every build, `extra-symbols=0` |
| [laptop-02](../../../../../runs/20261227T111702Z-laptop-02-qising-solvers-laptop02/CONTEXT.md) | Apple clang 21 | clean, test, test-asan | pass: 542/0 + 220/0; all printed numbers identical to Air |

## Mutation testing (scratch harness, not committed)

**Killed (23):**
- Encoding and energy: `h_sign`, `e0_diag`, `intra_half`, `reencode_noe0`.
- Box rules: `reject_double`, `no_saturate`.
- Acceptance: `accept_any`, `no_resid_guard`, `ising_nocurv`, `ls_df_formula`, `ls_flag`.
- Krylov reference: `pcg_nocurv`, `ic0_noshift`, `cgls_lsstop`.
- Zero RHS and symmetry: `no_zero_rhs`, `sym_check`.
- Binary LS: `dls_nohalf`, `dls_nopresolve` (the last two re-confirmed after the r024a QPBO changes).
- LNS: `lns_nofold` (acceptance ≥ 0.9 gate), `lns_worse`, `lns_nopolish`.
- Scaling: `no_jacobi`, `no_scale`.

**Survivors (documented):**
- `cauchy_x1` (Cauchy factor 4 → 1): an efficiency constant only; every gate still converges.
- `lns_seed_rand` (random neighbourhood seeds instead of frustrated/high-gain): a seeding heuristic; the gates hold either way.
- `ls_curv_tau` (line-search curvature not scaled by τ²): it can only reject valid steps, never accept a bad one.

## Deviations from the brief (intentional)

- **SPD guard.** The SPD residual guard uses the Jacobi-scaled norm ‖S r‖, not ‖r‖. With a varying diagonal the plain ‖r‖ guard stalled at rel 0.18. For the Poisson and anisotropic gates the diagonal is constant, so S = cI and monotonicity holds in ‖r‖ exactly as the gate requires.
- **IC(0) on the Ising path.** `QISING_PRECOND_IC0` maps to Jacobi equilibration on the Ising path, as the brief prescribes ("keep IC(0) for REF_KRYLOV_FP64 ... Jacobi equilibration on QUBO"). IC(0) itself runs in `REF_KRYLOV_FP64`.
- **Krylov iteration cap.** `REF_KRYLOV_FP64` iterations are capped by `max_outer_iters`.
- **Extra helpers.** `create` / `destroy`, `get_topology`, `encode_bqm` / `reencode_rhs` / `decode` were added so that the identity gate and r024c/d can drive the encoding directly.
- **rel_residual.** It is ‖b − Ax‖ / ‖b‖ (SPD) or ‖Aᵀ(b − Ax)‖ / ‖Aᵀb‖ (GENERAL), and is 0.0 when the zero-RHS check fires.

## Honesty: what was NOT tested

- **No CUDA.** `factored_cuda_sb = 1` returns `E_UNSUPPORTED` (r024c). The `EXT_PHYSICAL_QPU` embedding hook in `analyze_csr` is a stub (r024d).
- **Ill-conditioning beyond Jacobi.** With κ ≳ 1e4 and only Jacobi equilibration, the Ising path does not converge in 40 steps: SA cannot resolve the flat low-mode energy differences. The gate uses κ = 200. The Krylov reference has no such limit.
- **LNS vs full SA.** At an equal sweep-spin budget, LNS **loses** to full-model SA on the N = 200 instance (−279.68 vs −285.99). The brief's gate is only vs random and single-shot, which LNS beats.
- **Few QPBO fixings on binary LS.** QPBO fixes few variables on Gaussian CS instances (2/80 aggregate; 10/80 before the r024a dust-safety fix, which now refuses uncertified fixings). The QPBO-friendly instance shows 12/12.
- **No performance gates.** Timings are wall-clock, single runs.
- **CMake on the Macs.** CMake was built and tested on laptop-01 only (the Macs have no CMake).
- **Platforms.** No ALICE/DelftBlue runs. No 32-bit or Windows builds.
