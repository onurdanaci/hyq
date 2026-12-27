# `r025b-alg-psr-qnspsa-rotosolve` — `03_polemos` Cold Red-Team Audit (`29693a2`, `e9b66d3`, `dd55223`)

**Auditor:** Cold `Gemini Carbon (High)` (`282d305f-7a36-4c3f-9d78-070e66403798`), read-only  
**Dynamic Proof:** Reproducer compiled with `cc -std=c99 -O1 -g -fsanitize=undefined` on MacBook Air reproduced **`4/4`** probed bugs verbatim (`B1`, `B2`, `B3.1`, `B3.3`).

## What Passed Cleanly
- **Header & Firewall:** `include/hyq/grad.h:47-50` includes only `"core.h"`, `"opt.h"`, `"opt_ext.h"`, `"primitives.h"`. Zero edits to all 6 Phase-0 frozen headers (`HYQ_ABI = 3`), `opt/`, `qising`, `alg/src/qng_varqite.c`, or the 6 `.gitkeep`s. `_tools/check_boundaries.py` enforces the firewall. Zero duplication of `hyq_qng_new`.
- **Untied Lowering, Wierichs Weights, Fubini-Study & Trap `#49`:** `PRX`/`U3` decompositions, chain rule, exact variance propagation, `HYQ_COUNTS` & `shots > 0 && !var` checks, `DIAG`/`BLOCK_DIAG`/`FULL` `1/4 Cov` convention, continued-fraction commensurability detector, content-hashed circuit IDs, and `ShadowAdapt` (`5..9`) / `VQD` (`5..8`) struct stability all verified exact.
- **Gate 4 `QN-SPSA` Math Verification (Gacon et al. 2021):** From $F(\theta,\theta+\delta) = 1 - \delta^T g_{\mathrm{FS}}\delta + O(\delta^3)$, $\mathbb{E}[-\frac{\delta F}{8\epsilon^2}(\Delta_1\Delta_2^T + \Delta_2\Delta_1^T)] = g_{\mathrm{FS}}$ identically. Moving average ($\bar{g}^{(0)} = I_P$) and $|\mu| + \lambda I$ pre-normalized Jacobi solve match Gacon Eqs. (8)–(9). **Zero sign/prefactor/averaging bug depressing `QN-SPSA`**; grid-tuned `1-SPSA` gets `3×` more gradient updates at equal circuit budget (`15,000` vs `5,000`). Opus's line-1 caveat in `02_strike/output/check.md` is honest and accurate.

## Findings (`3 BLOCKER / 3 MEDIUM / 3 NB`)

### `BLOCKER` (3)
- **`B1` — `alg/src/psr_grad.c:993, 1022-1030, 1045-1061` (`hyq_grad_vqe_new`):**
  1. Gradient-only (`track_value = 0` / `need_value = 0`) runs never set `s->have_E` and skip measuring `<H>(theta_best)` on `HYQ_DONE`, returning **`HYQ_OK, converged = 1, values[0] = NaN, error = NaN`**.
  2. `rep.error = sqrt(s->V_last)` reports variance from the *last* query, not `theta_best`.
  3. `gv_report:1049` swallows `best() < 0` into `HYQ_OK` with `values[0] = NaN` and skips `isfinite(xb) && hyq__ex_angles_finite(A, xb)` (Trap `#31`/`#48`).
  - **Repro:** `B1: rc=0 r2=0 conv=1 E=nan err=nan (expect finite E & err=0)`.
  - **Fix:** Mirror `vqe.c` (`VE_FINAL`) / `qnspsa` (`QS_FINAL`): fail on `best() < 0` or non-finite `xb`/angles, and issue one final `GV_FINAL` `<H>(xb)` request when `xb` wasn't already measured.
- **`B2` — `alg/src/qnspsa_rotosolve.c:134-154` (`hyq_rotosolve_opt_new`):** Generalized Fourier Rotosolve (`R_p >= 2`) scans only `G = 16 * R` points and runs a unimodal derivative-sign loop around *only* the single lowest grid cell (and `else break;` can stop on a strict local maximum!). On a degree-2 double-well trig polynomial (`nparams = 1`, `x0 = -0.02`), it gets trapped in the false local minimum.
  - **Repro:** `B2: xb=-0.076697 fb=-0.24840178 (global min ~ +0.080084, E* ~ -0.24840336, diff=1.58e-06)`.
  - **Fix:** Scan finer (`G = 64*R` or `128*R`), polish *every* local-minimum bracket via Brent/safeguarded Newton, and split around any `d2 <= 0` local maximum inside a bracket.
- **`B3` — `alg/src/qnspsa_rotosolve.c:407, 412-416` & `alg/src/psr_grad.c:668, 875, 878`:**
  1. Unscaled L2 `max_step_norm` overflow / underflow zero-flush in `qs_feed:412-416` (Trap `#30`, repeat of `r025a` `B3`).
  2. `(+Inf) * 0.0 = NaN` variance poison at `shots == 0` on valid `scale = 1e160` (`psr_grad.c:668, 875`). **Repro:** `B3.1 (scale=1e160, shots=0): rc=-3 (expect 0)`.
  3. `0.0 / 0.0 = NaN` underflow on valid `fd_step = 1e-170` (`psr_grad.c:878`) and `metric_c = 1e-170` (`qnspsa_rotosolve.c:407`). **Repro:** `B3.3 (metric_c=1e-170): rc=-3 err='hyq_qnspsa: metric solve failed'`.
  - **Fix:** Overflow-free `vmax`/`unrm` step cap in `qs_feed`, zero-numerator guards & un-squared product association `(s * gvu) * s`, `(vs / (2*h)) / (2*h)`, and `(dF == 0) ? 0.0 : ((-0.125*dF)/e)/e`.

### `MEDIUM` (3)
- **`M1` — `alg/src/psr_grad.c:763, 914-917, 957, 1086-1088, 1117` & `include/hyq/grad.h:127, 213`:** Missing `abi == HYQ_ABI` checks on `backend`, `inner`, `grad_opt` (Trap `#22`) and `!isfinite(rep->cost.seconds) || rep->cost.seconds < 0.0` check at `:791`; contradictory `owns_inner`/`owns_grad_opt` `NULL`-return destruction vs `opt_ext.h:153-155` (destroys invalid-ABI vtable or leaks on bad `struct_size`). **Fix:** Add ABI/cost checks and match `opt_ext.h` (*`NULL` return never destroys caller's handle*).
- **`M2` — `alg/src/qnspsa_rotosolve.c:58-61, 95, 99, 160-167`:** Non-sticky `noisy` flag in `hyq_rotosolve_opt_new` allows a zero-sample-variance shot batch to re-enable stale `E_0` reuse & premature `ftol` stop (Trap `#52`d); `s->x[p] -= (-Inf)` creates `NaN`; `rs_ask` after fatal `HYQ_E_NUMERIC` returns `HYQ_DONE (0)` instead of sticky error. **Fix:** Track sticky `ever_noisy` and `failed_rc`, and validate `xn = s->x[p] + delta / s->b[p]` before storing.
- **`M3` — `alg/src/psr_grad.c:354, 388, 534, 560-585, 942, 1100-1101` & `alg/src/qnspsa_rotosolve.c:218, 503`:** Unguarded `size_t` multiplications (`~32 U^3` in `HYQ_GRAD_METRIC_FULL`, `P*P`, `U*U`, `maxpts*P`, `maxN*P`) before allocation; `hyq_grad_vqe_new` unconditionally allocates `2*P*P` matrices even when `metric_kind == NONE`. **Fix:** `xcalloc2` overflow guards + conditional allocation.

### `NB` (3)
- **`N1`:** Add `test_grad.c` tests for `DESTRUCTIVE_SWAP`/`SWAP_TEST` in `hyq_eval_fubini_study` and `hyq_qnspsa_new`, sampled `BLOCK_DIAG`, plus regressions for `B1`–`B3` and `M1`–`M2`.
- **`N2`:** Minor hygiene (`nparams == 0 && !out` in `inspect_param_spectrum`, `ADJOINT` `COUNTS` unbiased `/(tot-1)`, `po_tell` `own_err` + conditional `gvar`, remove unused `qs_t::ghat`, `if (!self)` guards).
- **`N3`:** Document `NULL` return when all params have `n_occurrences == 0` and noiseless reconstructed `best()` in `grad.h:132,158-160`; add `test_grad*` to `alg/Makefile:114` `clean:`.

Verdict: **FAIL (3/3/3)**
