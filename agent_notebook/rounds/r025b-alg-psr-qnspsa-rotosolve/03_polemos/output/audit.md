# `r025b-alg-psr-qnspsa-rotosolve` — `03_polemos` `RE-AUDIT #1` (`c8c4c42`)

**Auditor:** Cold `Gemini Carbon (High)` (`282d305f-7a36-4c3f-9d78-070e66403798`), read-only  
**Dynamic Proof:** Re-ran `B1`, `B2`, `B3.1`, `B3.3` on `c8c4c42` on Air UBSan — **`4/4` completely clean** (`B1`: `E=-0.809862, err=0`; `B2`: global min `xb=0.082975, fb=-0.24840337`; `B3.1`: `rc=0, gv=0`; `B3.3`: `rc=0`). Confirmed `RA1-B1` directly at `alg/src/vqd.c:497` and `alg/src/shadow_adapt.c:241`.

## Prior Findings Status (`6/7` + `N1`–`N3` Resolved)
- **Cleanly Resolved:** `B1` (`GV_FINAL` + `xE` matching + `best() < 0` & finite checks), `B2` (`64 R` + safeguarded Newton on every `-` to `+` bracket), `B3` (zero-numerator guards, un-squared variance association, overflow-free `qs_feed` step cap), `M2` (sticky `ever_noisy`/`failed_rc` + finite `xn`), `M3` (saturating `hyq__gr_calloc2`/`malloc2` + conditional `g`/`M` alloc), `N1`–`N3`.
- **Partially Resolved:** `M1` — `psr_grad.c` now never destroys `inner`/`grad_opt` on `NULL` return, **but callers `vqd.c` and `shadow_adapt.c` were not updated**.

## Remaining Findings (`1 BLOCKER / 0 MEDIUM / 2 NB`)

### `BLOCKER` (1)
- **`RA1-B1` — `alg/src/vqd.c:497-504` & `alg/src/shadow_adapt.c:241-242` (guaranteed heap leak on `NULL` return):**
  - `vqd.c:497` calls `s->opts[k] = g ? hyq_psr_opt_new(A, g, &po) : NULL;` and jumps to `goto fail` without destroying `g` when `hyq_psr_opt_new` returns `NULL` (e.g. `HYQ_VQD_OPT_LBFGS_PSR` or `ADAM_PSR` on any irrational-weighted QAOA / Trap `#52` `STRICT` rejection).
  - `shadow_adapt.c:241-242` calls `s->inner = hyq_grad_vqe_new(..., g, &gv);` and returns `sa_fail(...)` without destroying `g` on `NULL`.
  - *(Verified `py/hyq/optimizers.py:508, 581` has zero leak because Python keeps `owns_* = 0`.)*
  - **Fix:**
    - `vqd.c:497`: `if (!s->opts[k] && g) g->destroy(g->self);`
    - `shadow_adapt.c:242`: `if (!s->inner) { g->destroy(g->self); return sa_fail(...); }`
    - Guard inline `hyq_lbfgs_new`/`hyq_adam_new` args in `test_grad.c:488,872,877,959` and add an irrational-QAOA `hyq_vqd_new` `LBFGS_PSR`/`ADAM_PSR` rejection check to `regress_audit1()` so `laptop-01` LSan gates it directly.

### `NB` (2)
- **`RA1-N1` — `alg/src/qnspsa_rotosolve.c:141-164`:** Use `ga <= 0.0 && gb >= 0.0 && (ga < 0.0 || gb > 0.0)` for boundary ties, and optionally bisect `f''(m) = 0` when `ga, gb` share sign and `d2a < 0 < d2b` to catch sub-cell quartic double-wells.
- **`RA1-N2` — `r025b/02_strike/output/{check.md, strike-report.md}`:** Refresh `check.md` (and `strike-report.md:58` `"With owns_inner = 1 it also destroys the inner optimizer."`) with the final commit SHA, updated `test_grad` count, and fresh 3-host run IDs once `RA1-B1` is fixed.

Verdict: **FAIL (1/0/2)**
