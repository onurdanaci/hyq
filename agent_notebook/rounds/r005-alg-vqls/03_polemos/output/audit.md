# r005 · `03_polemos` Cross-Vendor Audit (`alg/src/vqls.c`)

## RE-AUDIT #1 (2026-12-23, commit `5cc1627`) — **PASS**

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike 1 (`alg/src/vqls.c` @ `5cc1627`)
**Verdict:** **PASS.** **`37 checks, 0 failures, 0 leaks`** and striker **`4,778 checks, 0 failures`** identically on Air (clang 15, UBSan), `laptop-01` (GCC 11.4, ASan + UBSan + LSan), and `laptop-02` (Clang, ASan + UBSan).

### 1. Cross-Host Empirical Results

| Host / Toolchain | Striker Suite (`test-vqls` / `-asan`) | Polemos Probe (`test_polemos_vqls.c`) |
|---|---|---|
| MacBook Air (clang 15, UBSan) | PASS (`4,778` checks, 0 fail; `40/40` `8x8` raw med `4.599e-08`) | **`37 checks, 0 failures`** |
| `laptop-01` (GCC 11.4, ASan + UBSan + LSan) | PASS (`4,778` checks, 0 fail; `40/40` `8x8` raw med `4.599e-08`) | **`37 checks, 0 failures, 0 leaks`** |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`4,778` checks, 0 fail; `40/40` `8x8` raw med `4.599e-08`) | **`37 checks, 0 failures, 0 leaks`** |
| `alice3` | *(SSH gateway timed out)* | pending future HPC sweep |

### 2. Wave-1 Blockers Verified Fixed
- **`BUG1` (`alg/src/vqls.c:471`):** `!isfinite(cj)` rejects overflowing column norms unconditionally (even when `b == 0`) with clean `vq_destroy(s)` and `NULL` return.
- **`BUG2` (`alg/src/vqls.c:214-228, 239, 251, 301, 375`):** `vq_finish_pass` computes `wy = A_hat v_best` in the equilibrated system, forms `xn[j] = x[j] + (a * v_best[j]) / c[j]` into scratch, commits via `memcpy` only when all `N` entries are finite, and fails stickily with `HYQ_E_NUMERIC` on any non-finite `a`, `xn[j]`, `rnorm_outer`, or `rn`.
- Non-blocking items (`vq_error(NULL)` at `vqls.c:386`, `step[k]` NaN clip guard at `vqls.c:202`) remain tracked as minor hardening. Zero new regressions, UB, or leaks.

---

## Wave-1 Cold Audit (2026-12-23, `alg/src/vqls.c` @ `5c6ed66` — archived)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-23 · **Target:** Claude Opus Hitman `02_strike` (`alg/src/vqls.c` @ `5c6ed66`)
**Verdict:** **FAIL.** 2 narrow numerical-safety blockers (`BUG1`, `BUG2`) — **`37 checks, 4 failures, 0 leaks`** identically on Air (clang 15, UBSan), `laptop-01` (GCC 11.4, ASan + UBSan + LSan), and `laptop-02` (Clang, ASan + UBSan).

## 1. Cross-Host Empirical Results

| Host / Toolchain | Striker Suite (`make -C alg test-vqls` / `-asan`) | Polemos Probe (`alg/tests/test_polemos_vqls.c`) |
|---|---|---|
| MacBook Air (clang 15, UBSan) | PASS (`4,774` checks, 0 fail; `40/40` `8x8`, raw med `4.599e-08`) | **`37 checks, 4 failures`** (`BUG1`, `BUG2a/b/c`) |
| `laptop-01` (GCC 11.4, ASan + UBSan + LSan) | PASS (`4,774` checks, 0 fail; `40/40` `8x8`, raw med `4.599e-08`) | **`37 checks, 4 failures, 0 leaks`** (`BUG1`, `BUG2a/b/c`) |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`4,774` checks, 0 fail; `40/40` `8x8`, raw med `4.599e-08`) | **`37 checks, 4 failures, 0 leaks`** (`BUG1`, `BUG2a/b/c`) |
| `alice3` | *(SSH gateway timed out)* | pending future HPC sweep |

### Striker Verification Summary
- `40/40` invertible non-symmetric `8x8` (`kappa in [2, 10]`) converged: raw median `4.599e-08` (mean `1.398e-07`), beats `max_iters=0` random control by `2.06e7x` raw / `1.27e7x` refined.
- Refinement exercised separately: `max_iters=2` `6.258e-01 -> 7.594e-03`; `tol=1e-12` `1.041e-14..1.061e-14`.
- Purification at 2,000 shots/setting: `2.29x` solution-direction error gain, `1.91x` residual gain, `1.68x` direct tomography (matches first-order `sqrt((D-1)/2) = 1.87x` on flat `D=8` state).

## 2. Exact Blocking Defects (`alg/src/vqls.c` @ `5c6ed66`)

1. **`BUG1` (`alg/src/vqls.c:461`) — Missing `!isfinite(cj)` check on column equilibration norm (silent column erasure):**
   - On finite CSR `N=2`, `A = [[1.5e308, 0.0], [1.5e308, 1.0]]`, `b = [1.0, 1.0]`, `cj = vq_nrm(col0, 2) = +Inf` passes `if (!(cj > 0.0))`, setting `s->Ap[:, 0] = 0.0` and `y[0] = v_best[0] / +Inf = 0.0`.
   - Measured (all 3 hosts): `BUG1 observed: rc=0 x=[0.000e+00, 1.000e+00] err=7.071e-01`.
   - **Fix:** Reject `!isfinite(cj)` unconditionally at line 461 (even when `b == 0`).

2. **`BUG2` (`alg/src/vqls.c:214-218, 231`) — `vq_finish_pass` returns `HYQ_OK` with `NaN`/`Inf`:**
   - **Repro A (subnormal `A = diag(1e-310, 1.0), b = [1e-310, 1.0], max_iters = 0`):** `BUG2a observed (seed=1): rc=0 x=[nan, 0.000e+00] err=nan` (`0.0 * (+-Inf) = NaN` passes `!(rnorm_outer > 0.0)` to `PH_DONE`).
   - **Repro B/C (strictly normal `A = diag(3e-308, 1.0), b = [100.0, 1.0]`):** `BUG2b/c observed (seed=1): rc=0 x=[inf, -1.472e+01] err=nan`.
   - **Fix:** Make `vq_finish_pass` fail stickily with `HYQ_E_NUMERIC` if any `y[j]`, `wy[j]`, `ww`, `a`, or `s->x[j] + a * y[j]` is `!isfinite(...)`; guard `a != 0.0` before accumulating `a * y[j]`; reject `!isfinite(s->rnorm_outer)` at line 231 instead of transitioning to `PH_DONE`.

## 3. Clean Areas & Non-Blocking Notes
- **Passed cold audit:** CSR validation (except `BUG1`), ansatz & Trap #1 (`n=1` forced `B=0`, `3Q->4`, `4Q->9`, `5Q->18`, `6Q->35`), `2^n` `HYQ_AVERAGES` tomography + FWHT bijection, cyclic Jacobi purification, 1-shift sign-aligned Jacobian, VarPro Gauss-Newton & LM backtracking, memoryless `refine_passes`, `hyq_alg` ABI safety (`status < 0` checked before deref, zero leaks, stacked `readout_fix(zne(ref))` passes), zero banned domain nouns, Honesty Rules #1–#5.
- **Non-blocking hardening:** `vq_error(NULL)` dereferences `NULL` at `vqls.c:377`; step-clip ternary at `vqls.c:202` passes `NaN` through (add `!isfinite(s->step[k])`).
- **CMake fix applied:** Added `enable_testing()` to Neon-owned `alg/CMakeLists.txt` so `alg_vqls_kill_gate` and `alg_vqe_skqd_kill_gate` register with root `ctest`.

## 4. Re-Run Gate
Fix `BUG1` and `BUG2` in `alg/src/vqls.c` (do not touch `include/hyq/*.h` or `r006` files). Re-run `alg/tests/test_polemos_vqls.c` -> **`37 checks, 0 failures`** and `make -C alg test-vqls` / `test-vqls-asan` pass on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).
