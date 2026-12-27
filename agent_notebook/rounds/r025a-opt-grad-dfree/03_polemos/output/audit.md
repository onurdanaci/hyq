# `r025a-opt-grad-dfree` — `03_polemos` Cold Red-Team Audit (`ee6d6cc`)

**Auditor:** Cold `Gemini Carbon (High)` (`aa677aa5-c9ec-4103-b398-320d9971dcb2`), read-only  
**Dynamic Proof:** Reproducer compiled with `cc -std=c99 -O1 -g -fsanitize=undefined` on MacBook Air and reproduced **`6/6`** dynamic bugs (`B2`, `B3`, `B4a`, `B4b`, `M1`, `M2`) verbatim.

## What Passed Cleanly
- All 6 frozen `HYQ_ABI = 3` headers, `include/qising/` + `ising/` + `py/qising/`, and the 6 dirty `.gitkeep`s have **zero** edits.
- `include/hyq/opt_ext.h:25-26` includes only `"core.h"` and `"opt.h"`; `alg/Makefile:10` modifies `DEP_SRC` only; `_tools/check_boundaries.py:33-49,72-76` enforces all `01_brief` rules. Zero mutable global/static state; `error(NULL)` / `destroy(NULL)` guarded.
- Core math (`Adam`/`AMSGrad`/`AdamW`/`SGD`/`Nesterov`, `COSINE`/`INV_SQRT`, `snr_damping` `0/0 -> 1`, `L-BFGS-B` BLNZ compact `K`/GCP/SMW/Hager-Zhang/Strong Wolfe reuse, `2-SPSA` Spall 2000 prefactor, Gao-Han `n==1` guard) verified exact. Zero gate gaming in `strike-report.md`.

## Findings (`4 BLOCKER / 3 MEDIUM / 4 NB`)

### `BLOCKER` (4)
- **`B1` — `opt/src/dfree_opt.c:480`:** Powell `memcpy(s->U + s->ibig * n, s->U + (n - 1) * n, n * sizeof(double))` has identical `dst == src` whenever `s->ibig == n - 1` (`100%` of direction replacements at `n == 1`, `~1/n` for `n >= 2`). Strict ISO C99 §7.21.2.1 UB. **Fix:** guard `if (s->ibig != n - 1)`.
- **`B2` — `opt/src/grad_opt.c:145-149` (vs `169-170, 184-185`):** `fo_tell` mutates `best_x`/`best_f`/`has_best` *before* checking moment/iterate/SNR overflow. Repro: `tell_rc=-3 best_before_valid=0 poisoned_vb=-999` (violates `"state unchanged"` contract!). **Fix:** commit `best_*` only in the `gtol` early-stop branch (after validation) or after the staging loop succeeds at line 188.
- **`B3` — `opt/src/grad_opt.c:139-154` & `opt/src/dfree_opt.c:206-210`:** L2 clipping (`max_grad_norm` / `max_step_norm`) overflows `nrm2()` to `+INFINITY` on finite `||v||_2 > DBL_MAX` and scales by `clip / +Inf = 0.0`. Repro (`{1.5e308, 1.5e308}`, `clip=1.0`, `gtol=1e-8`): `tell=0 next_ask=0 xb=(1,1) err='done: ||g||_inf <= grad_tol'` (false `HYQ_OK`!). **Fix:** compute `vmax = max|v_j|`, `unrm = sqrt(sum (v_j/vmax)^2)`, scale directly as `(v_j / vmax) * (clip / unrm)` (and scale `grad_var[j]` via `sqrt(grad_var[j])/vmax * (clip/unrm)` squared). In `sp2_tell`, verify `all_finite(s->step, n)` (or cap in normalized form) before rescaling.
- **`B4` — `opt/src/grad_opt.c:411,575,605-614,650-659,685,696,709,735` & `opt/src/dfree_opt.c:619,651,657,664`:** `L-BFGS`/`L-BFGS-B` scale-breaking false iter-0 stop (Trap `#30`) & unchecked non-finite `ask()` trials (Trap `#48`):
  1. Large-`x` ULP underflow (`cnt == 0` forces `a = 1 / ||d||` -> `||a*d|| <= 1 < 0.5 ULP(1e20)`). Repro (`x0=1e20, |g0|=1048.6`): `|xb-x*|=1.04858e+06 'done: line search found no decrease (precision limit) (iters 0, evals 31)'`.
  2. Unscaled `dot()` underflow/overflow & `theta == 0` div-by-zero: Repro (`1e-200` scale, `grad_tol=0`): `xb=0 (expect 1.0) 'done: no descent direction (stationary to working precision) (iters 0, evals 1)'`. At `||g||~1e200`, `dphi0 = -Inf` breaks Armijo/Wolfe. In `lb_push` (`grad_opt.c:650-659`), `yty` underflows to `0.0` -> `s->theta = 0.0` -> `s->d[j] /= 0.0` (`NaN`/`±Inf`) at `:411` (`(th*th) == 0.0` at `:575`).
  3. Neither `lb_trial` nor Nelder-Mead contraction/shrink/restart verifies `all_finite()` before returning `HYQ_NEED_DATA` from `ask()`; in Nelder-Mead, replace `xc + rg * (xr - xc)` with overflow-free `(1.0 - rg) * xc + rg * xr`.

### `MEDIUM` (3)
- **`M1` — `opt/src/grad_opt.c:1051,1054,1056`:** `fd_tell` denominator `h * h` underflows to `0.0`, producing `0.0 / 0.0 = NaN` (`HYQ_E_NUMERIC`) on valid small step `1e-170` with zero variances. Repro: `fd_tell_rc=-3 err='tell: finite-difference gradient overflows (state unchanged)'`. **Fix:** `(vsum == 0.0) ? 0.0 : (vsum / h) / h` (and `(vsum / s->hp[j]) / s->hp[j]` in forward mode).
- **`M2` — `opt/src/dfree_opt.c:813-816`:** `hyq_nelder_mead_new` returns `NULL` on valid finite subnormal `x0[j]` under default `opts == NULL`. Repro (`{1.0, 4.9406564584124654e-324}`): `nm=0x0 (expect non-NULL)`. **Fix:** fall back to `0.00025` whenever `o.initial_step == 0.0 && x0[j] + s->edge[j] == x0[j]` for `|x0[j]| < 1.0`.
- **`M3` — `opt/src/dfree_opt.c:531,537,800,804,806`:** `n * n` and `(n + 1) * n` computed *before* `xcalloc`, bypassing overflow check on 32-bit `size_t` at `n = 65536`. **Fix:** check `n > SIZE_MAX / (n + 1)` up front or pass `(n, n * sizeof(double))` / `(n + 1, n * sizeof(double))` to `xcalloc`.

### `NB` (4)
- **`N1` — `opt/src/grad_opt.c:973-997`:** If `fd_ask` fails with `HYQ_E_NUMERIC` after `inner->ask()` returned `HYQ_NEED_DATA`, `inner` stays in `ST_ASKED` while `fd_t` stays `ST_READY`; lines 993–996 also needlessly require `xm = x[j] - h` finite / `hm[j] > 0` in `HYQ_FD_FORWARD`.
- **`N2` — `opt/tests/test_opt_ext.c:617,621-623,279-307`:** `hygiene()` omits `!hyq_fd_grad_opt_new(3, g, &fo)` in `CHECK(...)`; `gate2` only runs multi-step trajectories with `track_value = 0` (add a `track_value = 1` overshooting `best()` check).
- **`N3` — `opt/src/dfree_opt.c:84,478`:** `jacobi_eig:84` `if (!isfinite(t))` is dead code; `pw_run:478` scales stored direction by `±zeps` even when Brent flat tie-break did not move `x`.
- **`N4` — `include/hyq/opt_ext.h:155-156` & `_tools/check_boundaries.py:11-12`:** Document that `hyq_fd_grad_opt_new` never destroys `inner` on `NULL` return; refresh `_tools/check_boundaries.py` top docstring for `opt_ext.h`/`grad.h`.

## Re-Audit Gate
Re-run `test_opt_ext` (plus regressions for `B1`–`B4`, `M1`–`M3`) on Air (UBSan), `laptop-01` (ASan/UBSan/LSan), and `laptop-02` (ASan/UBSan), confirm `repro` prints clean results on all 6 probes, and update `02_strike/output/check.md` so Carbon can run `RE-AUDIT #1`.

Verdict: **FAIL (4/3/4)**
