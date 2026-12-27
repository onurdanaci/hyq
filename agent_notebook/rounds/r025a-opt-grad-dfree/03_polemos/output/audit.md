# `r025a-opt-grad-dfree` — `03_polemos` `RE-AUDIT #1` (`94f34a1`)

**Auditor:** Cold `Gemini Carbon (High)` (`aa677aa5-c9ec-4103-b398-320d9971dcb2`), read-only  
**Dynamic Proof:** Re-ran `AUDIT #1` reproducer on `94f34a1` (`6/6` prior bugs clean!) plus new `B1` reproducer on Air UBSan (**reproduced**).

## Prior Findings Status (`10/11` Resolved)
- **Cleanly Resolved:** `B1` (Powell self-`memcpy` guard), `B2` (`fo_tell` commits `best()` only after validation), `B3` (overflow-free `clip_l2`, `sp2_tell` step cap, scale-invariant `snr_factor`), `M1` (`FD` `(v/h)/h`), `M2` (`NM` subnormal `x0`), `M3` (`xcalloc2`), `N1`–`N4`.
- **Partially Resolved (1):** `B4.1` — unbounded `L-BFGS` 8-ULP first-step floor works (`|xb-x*|=0` at `x0=1e20`, `xb=1` at `1e-200`), **but `L-BFGS-B` (`s->bounded == 1`) regressed**.

## Remaining Findings (`1 BLOCKER / 0 MEDIUM / 2 NB`)

### `BLOCKER` (1)
- **`RA1-B1` — `opt/src/grad_opt.c:526` (vs `751-756`):** `lb_dir_bounded` hardcodes `th = 1.0` when `s->cnt == 0` in `sig`-scaled units (`max|s->g| in [0.5, 1.0)`), so both Cauchy and subspace steps have magnitude `< 1.0`. For any `|x0| >= 2^54` (and post-reset when `||g_k|| * sig < ulp(x)`), `xcp == x`, `s->d = 0`, and `L-BFGS-B` exits at `iters 0, evals 1` (`"done: no descent direction"`).
  - **Repro (`f(x) = 0.5*x^2`, `lo=-1e30`, `hi=1e30`, `x0=1e20`):** `xb=1e+20 (expect ~0) 'done: no descent direction (stationary to working precision) (iters 0, evals 1)'` (`RC=1`; `6ebb06f` converged in 1 iter!).
  - **Surgical fix (`opt/src/grad_opt.c:526`):**
    ```c
    if (s->cnt > 0) {
        th = s->theta;
    } else {
        double gn = 0.0, xm = 0.0;
        for (i = 0; i < n; ++i) { gn = fmax(gn, fabs(s->g[i])); xm = fmax(xm, fabs(s->x[i])); }
        th = (gn > 0.0 && gn < 8.0 * DBL_EPSILON * xm) ? gn / (8.0 * DBL_EPSILON * xm) : 1.0;
    }
    ```

### `NB` (2)
- **`RA1-N1` — `opt/src/grad_opt.c:708-710, 634`:** Move `const double th = yty / sty;` below line 709 (`!(sty > 0.0)`) to avoid `0.0 / 0.0` `FE_INVALID` when `yv == 0`; write `(dot(s->wb, s->z, kk) / th) / th` at `:634`.
- **`RA1-N2` — `r025a/02_strike/output/{check.md, strike-report.md}` + untracked `runs/20261227T2042*`:** Refresh `check.md` / `strike-report.md` to cite the final commit (`94f34a1` + `RA1-B1` fix), `test_opt_ext 64+/0`, and commit the final 3-host `runs/` records.

Verdict: **FAIL (1/0/2)**
