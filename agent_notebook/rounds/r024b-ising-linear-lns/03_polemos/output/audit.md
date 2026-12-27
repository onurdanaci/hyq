# r024b-ising-linear-lns — `03_polemos` Adversarial Audit Log

## RE-AUDIT #1 (Active Verdict: **`FAIL`**)

- **Auditor:** Carbon (High) (`7167c462`, cold cross-vendor `research` review) + dynamic verification by Orchestrator (Neon)
- **Target commits:** code `35e7599`, strike report & 3-host run records `4169748`
- **Verdict:** **`fail`** — **3 BLOCKER (`R1`–`R3`)**, **2 MEDIUM (`R4`–`R5`)**; original `F1`, `F3`, `F5`, `F8`, `F9`, `F10` cleanly resolved (`polemos_r024b.c` `33/19 -> 52/0`)
- **Reproducers:**
  - `polemos_r024b.c` (`/Users/odanaci/.gemini/antigravity/brain/22fb4b84-a5a3-42a8-a1ca-fe0a3137d83c/scratch/polemos_r024b.c`)
  - `polemos_r024b_reaudit1.c` (`/Users/odanaci/.gemini/antigravity/brain/22fb4b84-a5a3-42a8-a1ca-fe0a3137d83c/scratch/polemos_r024b_reaudit1.c`)

### Dynamic Test Matrix (`35e7599` via `git archive`)

| Host / Config | `polemos_r024b.c` (Audit #1) | `polemos_r024b_reaudit1.c` (Re-Audit #1) | Sanitizers / Determinism |
|---|---|---|---|
| Air (Apple Clang `15.0.0`, `+UBSan`) | **52 PASSED, 0 FAILED** (`RC=0`, digest `0x451d3648131aee39`) | **1 PASSED, 12 FAILED** (`RC=1`) | 0 UBSan errors |
| `laptop-01` (GCC `11.4.0`, OpenMP, `ASan+UBSan+LSan`) | **52 PASSED, 0 FAILED** (`RC=0`, `OMP 1==4` digest `0x7c64286724469943`) | **1 PASSED, 12 FAILED** (`RC=1`) | 0 ASan/UBSan/LSan errors |

### New / Surviving Defects (`R1`–`R5`)

| ID | Severity | Location (`path:line`) | Summary | Verified Probe(s) |
|---|---|---|---|---|
| **R1** | **BLOCKER** | `ising/src/linsolver.cpp:452-485` | Safeguarded warm-start reset (`rn0 < bn0` & `b==0 -> x=0`) introduces non-SPD acceptance regressions (`A=[1,2;2,1]` returns `rc=0` at saddle point `(1,1)`), wipes exact `x0 in ker(A)` to `0`, wipes 99%-converged SPD warm starts, and underflows `y0[j]=ldexp(x0[j], cs[j])` before shifting by `ea-eb` | `R1.ind_b0_i/k` (`rc=0`), `R1.ind_bnz_k` (`rc=0 x=(1,1)`), `R1.ker_x0` (`x=0`), `R1.spd_warm` (`|x1-x*|=0.9980`), `R1.y0_uflow` (`x=(1e-150,0)`) |
| **R2** | **BLOCKER** | `ising/src/linsolver.cpp:553-559`, `ising/src/krylov_ref.cpp:303-310`, `ising/tests/test_ising_solvers.c:1138-1165` | Paige-Saunders stop `gn <= rel_tol * afro * rnorm` uses `rel_tol` instead of an FP64 roundoff floor, exiting at `outer_iters=0, x=0, status=0, rel_residual=1.0` on invertible matrices (incl. 100%-default options on 35x35 bidiagonal, and 12x12 `kappa~2048` at `rel_tol=1e-3`); makes `test_ising_solvers.c` `F4b` tautological | `R2.bidiag35`, `R2.b12_is`, `R2.b12_kr` (`iters=0, true_rel_res=1.00`) |
| **R3** | **BLOCKER** | `ising/src/krylov_ref.cpp:328-342` | Scaled PCG/CGLS divides `z` by `sm` (instead of `nrm_inf(z)`) and `q` by `pm` (instead of `nrm_inf(q)`), overflowing `rz/curv` to `+Inf` (`E_NUMERIC`) on `diag(1, 1e-200), b=(1, 1e-40)` (regression vs `def0616`) | `R3.pcg_ovf` (`rc=-3`, `"Krylov residual is not finite"`) |
| **R4** | **MEDIUM** | `ising/src/discrete_ls.cpp:41-49, 62-64` | Power-of-two scale `k2` ignores `l0_penalty`, so `lam = ldexp(l0_penalty, -2*k2)` overflows to `+Inf` on `A=1e-155*I, b=1e-155*1, lambda=1.0` (regression vs `def0616`) | `R4.bls_lam` (`rc=-3`, `"QUBO linear term overflowed"`) |
| **R5** | **MEDIUM** | `ising/src/lns.cpp:147-160` | `qpbo_reduce` leaves `sub->offset = offset + E_comp` intact during `qising_sample_bqm`; at `offset=1e18` with `num_reads=16`, all energies tie and `bj=0` is always chosen, discarding reads `1..15` | `R5.off_inv` (`match=0`) |

### Required Fix Directions

- **R1 (`linsolver.cpp:452-485`):** Never discard a finite usable caller `x_0` merely because `||b - A x_0||_2 >= ||b||_2` or `b == 0`.
  - When `bmax == 0.0`: return `x = 0, outer_iters = 0` only if `!use_initial_guess` or `nrm_inf(x_inout) == 0.0`. Otherwise pick `eb` from the max exponent of non-zero `a[k] * ldexp(x_inout[j], ea + cs[j])`, scale `x[j] = ldexp(x_inout[j], ea + cs[j] - eb)`, compute `r = -A x`; if `r0norm == 0.0`, return `QISING_E_NUMERIC` if `spd` else `QISING_OK` keeping `x_inout`; else set `tol_abs = ldexp(o.atol, -eb) + o.rel_tol * r0norm` and run from `x`.
  - When `bmax > 0.0` and `use_initial_guess`: compute `x[j] = ldexp(x_inout[j], ea + cs[j] - eb)` in **one** `ldexp` call and keep `x` whenever `x` and `spmv(P, a, x, ax)` are finite; only when `x` or `ax` overflows, evaluate curvature `xE^T M xE` in `x_0`'s exponent frame first (`spd && curv <= 0 -> QISING_E_NUMERIC`) before falling back to `x = 0`.
- **R2 (`linsolver.cpp:553-559`, `krylov_ref.cpp:303-310`):** Set `ls_tol = o.rel_tol * max(nrm2(atb, nc), nrm2(atr0, nc))`, and replace `o.rel_tol * afro * rnorm` with the true FP64 backward-error roundoff floor `64.0 * DBL_EPSILON * afro * rnorm` (`~1.4e-14`). Update `F4b` in `test_ising_solvers.c` so it actually runs `> 0` iterations and recovers the LS minimizer instead of exiting at `iters == 0, x = 0`.
- **R3 (`krylov_ref.cpp:328-342, 380`):** Scale each vector in `sdot(u, v, len, su, sv)` by **its own** `nrm_inf` (`zm = nrm_inf(z, nc)`, `qm = nrm_inf(q, nr)`), factoring the scalar ratios out of `rz_hat / curv_hat` and `rzn_hat / rz_hat`; guard `!is_finite(res.rnorm)` and `1.0 / d` on subnormal diagonals in `Precond::build`.
- **R4 (`discrete_ls.cpp:41-49, 62-64`):** Fold `l0_penalty > 0` into `k2`: `int el = 0; frexp(l0_penalty, &el); int kl = (el >= 0) ? (el + 1) / 2 : el / 2; k2 = max(km, kl);`.
- **R5 (`lns.cpp:147-160`):** Call `st = qising_bqm_update_linear_and_offset(sub.get(), nullptr, 0.0); if (st != QISING_OK) return st;` immediately after `qpbo_reduce` (`lns.cpp:150`).

### Re-Strike Gate
Both `polemos_r024b.c` (**52/52 PASS**) AND `polemos_r024b_reaudit1.c` (**13/13 PASS**) must pass with `0` failures and `0` sanitizer/leak errors on both Air (`+UBSan`) and `laptop-01` (`ASan + UBSan + LSan`, identical `OMP_NUM_THREADS=1/4` digests), plus `test_ising_core`, `test_ising_solvers`, `exports-check`, `header-check`, and `check_boundaries.py`.

---

## Audit #1 History (`def0616` / `1c0e2c9` — superseded)

- Original `polemos_r024b.c`: **`33 PASSED, 19 FAILED`** on both Air (`+UBSan`) and `laptop-01` (`ASan+UBSan+LSan`, `OMP 1==4` digest `0x7c64286724469943`).
- `6` BLOCKER (`F1`–`F6`), `2` MEDIUM (`F7`–`F8`), `2` NON-BLOCKING (`F9`–`F10`).
- Resolved in `35e7599` (verified `52/52 PASS` on both hosts): `F1`, `F3`, `F5`, `F8`, `F9`, `F10`. Partial/regressed (`R1`–`R5` above): `F2`, `F4`, `F6`, `F7`.
