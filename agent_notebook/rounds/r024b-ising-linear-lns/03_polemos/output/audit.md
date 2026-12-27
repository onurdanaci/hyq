# r024b-ising-linear-lns — `03_polemos` Adversarial Audit #1

- **Auditor:** Carbon (High) (`7167c462`, cold cross-vendor `research` review) + dynamic verification by Orchestrator (Neon)
- **Target commits:** code `def0616`, strike report & 3-host run records `1c0e2c9`
- **Prerequisite:** `02_strike/output/check.md` starts with `pass:`
- **Verdict:** **`fail`** — **6 BLOCKER (`F1`–`F6`)**, **2 MEDIUM (`F7`–`F8`)**, **2 NON-BLOCKING (`F9`–`F10`)**
- **Reproducer:** `polemos_r024b.c` (52 adversarial & referee checks; saved at `/Users/odanaci/.gemini/antigravity/brain/22fb4b84-a5a3-42a8-a1ca-fe0a3137d83c/scratch/polemos_r024b.c`)

## Dynamic Test Matrix (`def0616` via `git archive`)

| Host / Config | `polemos_r024b` Result | Sanitizers / Determinism |
|---|---|---|
| Air (Apple Clang `15.0.0`, arm64, `-fsanitize=undefined`) | **33 PASSED, 19 FAILED** (`RC=1`) | 0 UBSan errors; digest `0x451d3648131aee39` |
| `laptop-01` (GCC `11.4.0`, OpenMP, `-fsanitize=address,undefined`, `OMP_NUM_THREADS=1` & `4`) | **33 PASSED, 19 FAILED** (`RC=1`) | 0 ASan / UBSan / LSan errors; `OMP_NUM_THREADS=1` == `4` digest `0x7c64286724469943` |
| Hygiene checks | `header-check` clean (`-std=c99`, `-std=c++17`); `exports-check`: `40` exported symbols, all `qising_*`; `check_boundaries.py`: `pass`; `links.py`: `1458 files, 2856 links, 0 broken`; `git diff d7451c1..1c0e2c9 -- include/hyq core compile sim opt alg cal py/hyq`: empty | Clean |

Every BLOCKER (`F1`–`F6`) and MEDIUM (`F7`–`F8`) predicted by Carbon's static analysis reproduced identically on both hosts.

## Summary of Findings

| ID | Severity | Location (`path:line`) | Summary | Verified Probe(s) |
|---|---|---|---|---|
| **F1** | **BLOCKER** | `ising/src/krylov_ref.cpp:212, 236-240` | `REF_KRYLOV_FP64` + `QISING_PRECOND_NONE` copies `n=0` elements in `Precond::apply` and fails 100% of solves at iter 1 with `QISING_E_NUMERIC` | `P03.pcg0`, `P03.cgls0` (`FAIL`, `rc=-3`) |
| **F2** | **BLOCKER** | `ising/src/krylov_ref.cpp:138-153, 280-283`, `ising/src/linsolver.cpp:470-475, 545` | `nrm_inf`/`nrm2` swallow `NaN` to `0.0` (Trap `#32`/`#37`) + unguarded `ldexp(x_inout, ea - eb)` warm-start scaling produces silent false convergence (`QISING_OK`, `status=0`, `outer_iters=0`) with `10^308` error on both Ising and Krylov paths | `P04.gen_i`, `P04.gen_k` (`rc=0, status=0, iters=0, true_rel_res=inf, x[0]=4.00e+207`); `P04.spd_i`, `P04.spd_k` (`rc=-3`) |
| **F3** | **BLOCKER** | `ising/src/linsolver.cpp:593-595` | Underdetermined rectangular least squares (`m < n`) in `QISING_MATRIX_GENERAL` aborts with `QISING_E_NUMERIC` on nullspace step `d in ker(A) \ {0}` (`curv == 0.0`) | `P05.m2n4b6`, `P05.m2n4_2` (`rc=-3`, `"non-positive curvature d^T A d <= 0"`) |
| **F4** | **BLOCKER** | `ising/src/linsolver.cpp:491, 537`, `ising/src/krylov_ref.cpp:274, 298-299, 320` | Zero stopping tolerances when `b = 0, x0 != 0` or `A^T b = 0, x0 != 0` + unscaled `dot(s, z)` underflow in `krylov_solve` causes false `status=1` or spurious `QISING_E_NUMERIC` | `P06.b0_is` (`status=1, rel_res=1.16e-36..1.49e-38`), `P06.b0_kr` (`rc=-3, rel_res=0.0`), `P06.atb0_k` (`status=1`), `P06.rtol0` (`rc=-3`) |
| **F5** | **BLOCKER** | `ising/src/linsolver.cpp:467-472` | `b = 0, x0 = 0` early fast-return bypasses matrix validation, returning `QISING_OK` on `A = -I`, nonsymmetric `A` in `SPD` mode, and zero-column `A` under Jacobi | `P07.negi`, `P07.asym`, `P07.zcol` (all `rc=0`) |
| **F6** | **BLOCKER** | `ising/src/lns.cpp:19-41, 126-150` | LNS splice acceptance evaluates full energy `offset + E_comp + E_sub` instead of offset-free `Delta E_sub` (accepting worsening splices when `|offset+E_comp| >= 2^53 * |Delta E_sub|`), and uncompensated incremental `descend()` misses 1-flip moves on multi-scale `J` | `P09.offreg` (`E_sub: -7.00 -> -3.00`, `accept=1.00`), `P09.ms1flp` (`min_dE=-1.500`) |
| **F7** | **MEDIUM** | `ising/src/discrete_ls.cpp:41-66` | `qising_solve_binary_least_squares_csr` lacks Trap `#30` power-of-two equilibration; `A, b ~ 1e-200` underflows to the zero QUBO and returns wrong bitstrings with `QISING_OK` | `P10.f7_scl` (`rc=0, x=(1,0,0,1), ||r||=1.000e-200`) |
| **F8** | **MEDIUM** | `ising/src/linsolver.cpp:472, 477, 490` | Single-exponent scaling `ea = exp2_of(max|A|)` before `A^T A` underflows wide-dynamic-range columns (`diag(1, 1e-200)`) to `0.0`, failing `CGLS` Jacobi with `QISING_E_NUMERIC` (Trap `#26`) | `P10.f8_col` (`rc=-3`, `"A has a zero column"`) |
| **F9** | **NON-BLOCKING** | `ising/src/linsolver.cpp:188-205, 308-319` | `qising_linsolve_decode` with `n == 0` and `EQUAL_WEIGHT, B = INT32_MAX` allocates a ~17.2 GiB buffer for a zero-element no-op | Static |
| **F10** | **NON-BLOCKING** | `02_strike/output/strike-report.md:11, 107`, `ising/src/linsolver.cpp:498-505` | Strike report misstates `GENERAL` `rel_residual` formula (code matches `solvers.h:69` `||b-Ax||/||b||`) and claims `stats_t` has `reserved`; `unscale()` partially writes `x_inout` before overflow failure | Static |

## Detailed Root Causes & Required Fixes

- **F1 (`krylov_ref.cpp:212, 236-240`):** `Precond::build` returns early for `QISING_PRECOND_NONE` without setting size, so `Precond::apply` computes `n = 0`, leaves `z` zeroed, and triggers `rz == 0.0 -> QISING_E_NUMERIC`. Store `size_t n_ = (size_t)P.nc;` and copy `0..n_`.
- **F2 (`krylov_ref.cpp:138-153, 280-283`, `linsolver.cpp:470-475, 545`):** `std::max(0.0, NaN)` yields `0.0`, causing `nrm2` to return `0.0` on all-`NaN` vectors. When `b = 1e-100` and `use_initial_guess = 1, x0 = 4e207`, `eb = -332` scales `x` to `~1.4e308`, `spmv` overflows to `±Inf`, `A^T r` becomes all-`NaN`, and both solvers falsely return `QISING_OK, status=0, outer_iters=0` with `x=4e207`. Fix: propagate `NaN` in `nrm_inf` and check `is_finite(...)` in `converged()`/`done()`; compute `r0 = b - A x0` / solve for defect $\Delta x = x - x_0$ without overflowing `ldexp(x_inout, ea - eb)` (or rescale dynamically).
- **F3 (`linsolver.cpp:593-595`):** For `GENERAL` (`m < n`), non-zero nullspace steps give `curv = ||A d||_2^2 == 0.0`. Fail with `QISING_E_NUMERIC` only if `!is_finite(curv)` or `spd`; in `GENERAL` mode treat finite `curv == 0.0` as zero-change (`continue;`), and handle `curv == 0.0 && g == 0` in `cauchy()`.
- **F4 (`linsolver.cpp:491, 537`, `krylov_ref.cpp:274, 298-299, 320`):** Use `(bnorm > 0.0 ? bnorm : r0norm)` in `tol_abs`; use Paige-Saunders scaling `rel_tol * max(||A^T bh||_2, ||A^T r0||_2, ||a||_F * ||r||_2)` for `ls_tol`; scale `s` by `nrm_inf(s)` before `dot(s, z)` in `krylov_solve` (treating `nrm_inf(s) == 0.0` as convergence).
- **F5 (`linsolver.cpp:467-472`):** Move the `!(bmax > 0.0) && !(x0max > 0.0)` fast return to *after* `csr_numeric_m`, `SPD` symmetry verification, and `pc.build` (using `eb = 0` when both are zero).
- **F6 (`lns.cpp:19-41, 126-150`):** Reset `sub` offset to `0.0` before `qising_sample_bqm`, accept iff zero-offset `e_sub(cand_S) <= e_sub(s_S)` (exact analytic cancellation of `offset` and complement-complement couplers), and use `KSum` in `fields()` plus a final `KSum` verification pass at the end of `descend()`.
- **F7 (`discrete_ls.cpp:41-66`):** Equilibrate `(A, b, sqrt(lambda))` by a common power of two when building the QUBO for presolve/sampling, then evaluate `samples_out->energies` in caller units.
- **F8 (`linsolver.cpp:472, 477, 490`):** When `precond != QISING_PRECOND_NONE`, equilibrate columns (scale-safe `nrm2` in `GENERAL`, symmetric `1/sqrt(diag)` via `frexp`/`ldexp` in `SPD`) *before* squaring into `M`.
- **F9 & F10:** Guard `if (n == 0) return QISING_OK;` and skip `weights()` allocation in `EQUAL_WEIGHT` `decode()`; fix `strike-report.md` wording and check finiteness before writing `x_inout` in `unscale()`.

## Verified Clean Areas (`33` Passing Probes)

- **P01 (9/9):** `QISING_ABI == 1`, LP64 sizes (`208 B` / `72 B`), `B=1`/`B=54` -> `E_ARG`, negative/Inf `atol` -> `E_ARG`, empty CSR analyze/solve/binary-LS, `REF_KRYLOV_FP64` rejected by `binary_least_squares`.
- **P02 (12/12):** Exact encoding identity `max|E - f~| <= 1.78e-15` across `BAL` (`B=2,4,6,53`, sym/asym) & `EQW` (`B=1,2,4,17`), exact 53-bit dyadic endpoints, topology hash invariance, and `P02.ortho` (`ncoup=28/28`, `x=(1,1)`).
- **P05 (`m2n4b2`, `m2n4_k`):** `B=2` underdetermined Ising (`true_rel=0.00`) and `REF_KRYLOV` CGLS (`1.74e-16`) pass.
- **P06 (`atb0_i`):** Ising hits exact `0` on `A^T b = 0` in 20–21 iters.
- **P08 (7/7):** 6x6 Poisson pure SA (`greedy_polish=0`, `iters=23`, `rel=7.34e-10`, monotone), Trap `#2` zero-polish random control (`7.34e-10` vs `1.82e-02`), `REF_KRYLOV` Jacobi (`19` its) vs IC(0) (`11` its), weakly indefinite & singular PSD rejection (`rc=-3`), 24x8 overdetermined LS vs independent C99 CGLS (`4.69e-10`).
- **P09 (`gate4b`):** LNS `N=200, sub=40` `-236.6468 < -216.4164 < -60.4906`.
- **P10 (`gate4a`):** CS `M=15, N=18, k=4` exact recovery (`E=0.320000`, brute force `0.320000`).

## Re-Run Gate Commands

```bash
# Air (+UBSan) from git archive <commit> in /tmp/polemos_r024b
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -Iinclude -Iising/src -c ising/src/gpu_stub.c -o build/qising_polemos_ubsan/gpu_stub.o
cc -std=c99 -pedantic -Wall -Wextra -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -Iinclude -c polemos_r024b.c -o build/qising_polemos_ubsan/polemos_r024b.o
c++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -Iinclude -Iising/src ising/src/{bqm_hubo,presolve_qpbo,samplers_cpu,krylov_ref,linsolver,discrete_ls,lns}.cpp build/qising_polemos_ubsan/{gpu_stub,polemos_r024b}.o -lm -o build/polemos_r024b_ubsan
UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./build/polemos_r024b_ubsan

# laptop-01 (ASan + UBSan + LSan, OMP_NUM_THREADS=1 & 4)
make -C ising OPT="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
gcc -std=c99 -O1 -g -Wall -Wextra -fopenmp -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Iinclude polemos_r024b.c build/libqising.so -Wl,-rpath,/tmp/polemos_r024b/build -lm -o build/polemos_r024b_asan
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 OMP_NUM_THREADS=1 ./build/polemos_r024b_asan
```

Re-strike gate: **52/52 PASS, 0 FAIL** on both Air (`+UBSan`) and `laptop-01` (`ASan + UBSan + LSan`, identical `OMP_NUM_THREADS=1/4` digests), plus `test_ising_core`, `test_ising_solvers`, `exports-check`, `header-check`, and `check_boundaries.py`.
