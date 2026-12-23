# r004 `01_brief` — `libhyq_opt` (Ask/Tell SPSA & Damped Gauss-Newton)

- **Owner / Striker:** `claude-opus-hitman` · **Auditor (`03_polemos`):** `carbon` · **ABI:** `HYQ_ABI = 3` (frozen!)
- **Writable paths ONLY:** `opt/` (`src/`, `tests/`, `CMakeLists.txt`, `Makefile`), `02_strike/output/{strike-report.md, check.md}`, and `runs/` via `_tools/dispatch.py`.
- **FORBIDDEN edits:** `include/hyq/*.h`, root `CMakeLists.txt`, root `Makefile`, `core/`, `compile/`, `sim/`, `alg/`, `py/`, and other rounds. (Root `CMakeLists.txt` auto-loads `opt/CMakeLists.txt`.)
- **Dual sync:** Follow `_shared/git-sync.md` (pull before start; commit only owned files as `r004(strike): <summary> [claude-opus]`; push to `origin/main` or `round/r004-strike`).

## 1. Deliverables & Symbol Coverage (`opt/`)
Pure C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`, zero BLAS/external deps, only `include/hyq/core.h`, `include/hyq/opt.h`, and C stdlib/math). Ship `opt/CMakeLists.txt` and `opt/Makefile` (`make -C opt test` and `make -C opt test-asan`).
Export **all 7 symbols** declared in `include/hyq/opt.h`:
- **Full implementations:** `hyq_spsa_options_init`, `hyq_spsa_new`, `hyq_gauss_newton_step`.
- **Clean stubs (deferred to `r004b`):**
  - `hyq_cmaes_options_init`: `struct_size`, `max_evals=1000`, `pop_size=0`, `sigma0=0.3`, `tol=1e-8`, `seed=1`.
  - `hyq_cobyla_options_init`: `struct_size`, `max_evals=1000`, `rhobeg=0.5`, `rhoend=1e-6`.
  - `hyq_cmaes_new` / `hyq_cobyla_new`: return `NULL` cleanly (never fake optimization).

## 2. SPSA Contract (`hyq_spsa_new`, embedded `hyq_opt base` at offset 0, `abi = HYQ_ABI = 3`)
- **Defaults (`hyq_spsa_options_init`):** `struct_size = sizeof(hyq_spsa_options)`, `max_evals = 1000`, `a = 0.2`, `c = 0.1`, `alpha = 0.602`, `gamma = 0.101`, `A = 50.0`, `seed = 1`.
- **Constructor validation (`NULL` on failure):** `!x0`, `!opts`, `opts->struct_size != sizeof(hyq_spsa_options)`, `nparams == 0`, `nparams > SIZE_MAX / (2 * sizeof(double))`, `opts->max_evals < 2`, any `!isfinite(x0[j])`, or invalid gains (`!(a > 0)`, `!(c > 0)`, `!(alpha >= 0)`, `!(gamma >= 0)`, `!(A >= 0)`, or any non-finite).
- **0-indexed Spall schedule (`k = 0, 1, ...`):** `a_k = a / pow(k + 1 + A, alpha)`, `c_k = c / pow(k + 1, gamma)`.
  Draw Rademacher `delta[k, j] in {-1, +1}` statelessly via SplitMix64 on `(opts->seed, (uint64_t)k, (uint64_t)j)` (never Gaussian, never mutable global PRNG).
  Row-major `ask()` batch `[2 * nparams]`: row 0 is `theta_k + c_k * delta_k`, row 1 is `theta_k - c_k * delta_k`.
  Gradient: `g_j = ((y_plus - y_minus) / (2.0 * c_k)) * delta_{k,j}`; update: `theta_{k+1,j} = theta_{k,j} - a_k * g_j`.
- **Strict ask/tell state machine:**
  - While `evals_used + 2 <= max_evals` (odd `max_evals` stops cleanly without overshooting): `ask()` outputs `*npoints = 2`, returns `HYQ_NEED_DATA` (`1`). Once `evals_used + 2 > max_evals`: sets `*npoints = 0, *points_row_major = NULL`, returns `HYQ_DONE` (`0`).
  - Protocol errors -> `HYQ_E_ARG` (`-1`): double `ask`, `tell` before `ask`, double `tell`, `tell` after `HYQ_DONE`, `best` before first `tell`, NULL out pointers.
  - Numeric errors in `tell` -> `HYQ_E_NUMERIC` (`-3`) without corrupting state: `!isfinite(values[0]) || !isfinite(values[1])`, `variances != NULL && (!isfinite(variances[0]) || !isfinite(variances[1]) || variances[0] < 0.0 || variances[1] < 0.0)`, or any non-finite updated `theta_{k+1,j}`.
- **`best()` anti-overfitting rule:** Output the **current SPSA iterate `theta_k`** and latest midpoint estimate `0.5 * (y_{k-1}^+ + y_{k-1}^-)` (NOT raw historical min of noisy evals).

## 3. Damped Gauss-Newton Contract (`hyq_gauss_newton_step`)
Solves `(J^T J + damping * I) step = -J^T residual` for `m` residuals and `n` parameters (`J_row_major` `m*n`).
- **Solver (pure C99 augmented Householder QR, zero BLAS):**
  - If `damping == 0.0`: return `HYQ_E_NUMERIC` when `m < n`; else Householder QR on `J` (`m x n`) with rank check `|R[k,k]| <= 1e-14 * max_i |R[i,i]|` (also handle `max_i |R[i,i]| == 0.0` -> `HYQ_E_NUMERIC`).
  - If `damping > 0.0`: Householder QR on the `(m + n) x n` augmented system `[J; sqrt(damping)*I_n] step ~= [-r; 0]` (never square `kappa(J)` via normal equations; handles `m < n` and `J == 0` cleanly).
- **Error codes:**
  - `HYQ_E_ARG` (`-1`): `!J_row_major || !residual || !step_out || m == 0 || n == 0`.
  - `HYQ_E_NUMERIC` (`-3`): `!isfinite(damping) || damping < 0.0`, any non-finite entry in `J` or `residual`, overflow (including `(m + n) * n * sizeof(double)`), or singular/rank-deficient system. Never write `NaN`/`Inf` with `HYQ_OK`.

## 4. Hard Numeric Kill-Gate
- `hyq_gauss_newton_step`: normal-equation residual `||(J^T J + lambda I) step + J^T r||_2 <= 1e-11 * (||J^T r||_2 + 1e-15)` on overdetermined (`m > n`), square (`m == n`), underdetermined (`m < n, lambda > 0`), zero-Jacobian (`J == 0, lambda > 0`), and ill-conditioned (`kappa(J) = 1e5`) systems; rejects `m < n, lambda == 0`, rank-deficient `lambda == 0`, `lambda < 0`, and `NaN`/`Inf` with `HYQ_E_NUMERIC`.
- SPSA: converges an 8D noisy quadratic bowl (`sigma = 0.05`, keyed noise) to `||x - x*||_2 <= 5e-2` in `<= 1000` evals; bitwise-identical trajectories for identical `seed`; odd `max_evals` stops cleanly; all state-machine violations return `HYQ_E_ARG` / `HYQ_E_NUMERIC`.
- `make -C opt test`, `make -C opt test-asan` (on `laptop-01`/`laptop-02` + `alice3`), and `python3 _tools/check_boundaries.py` exit `0`.
