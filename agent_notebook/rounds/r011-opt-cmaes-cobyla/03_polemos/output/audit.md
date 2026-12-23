# r011 · `03_polemos` Cold Cross-Vendor Audit (`opt/src/cmaes_cobyla.c` @ `2111bf3`)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-23 · **Target:** Claude Opus Hitman `02_strike` (`eff96dc..2111bf3`, `cmaes_cobyla.c` unchanged)
**Verdict:** **FAIL.** **4 `BLOCKER` + 2 `MEDIUM` + 3 `NON-BLOCKING` findings** — **0 leaks, 0 ASan/UBSan hits**, **`92 hold, 7 broken` identically across Air, `laptop-01`, and `laptop-02`**.

## 1. Cross-Host Empirical Results (`eff96dc` / `2111bf3`)

| Host / Toolchain | Striker Suite (`test_opt` + `test_cmaes_cobyla`) | Polemos Probe (`opt/tests/test_polemos_cmaes_cobyla.c`) |
|---|---|---|
| MacBook Air (clang 15, UBSan) | PASS (`test_opt` OK, `88/0`) | **`92 hold, 7 broken`** (0 UBSan) |
| `laptop-01` (GCC 11.4, ASan + UBSan + LSan) | PASS (`test_opt` OK, `88/0`, 0 leaks) | **`92 hold, 7 broken`** (0 ASan/UBSan/leaks) |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`test_opt` OK, `88/0`, 0 leaks) | **`92 hold, 7 broken`** (0 ASan/UBSan/leaks) |

*(Note: `F3` did not trigger in the probe's 8-seed `sigma0 = 1e-250` sweep, though the code-level unvalidated `memcpy(s->C, s->Cn, ...)` when `++eig_age < eig_gap` is real and confirmed by static inspection at `cmaes_cobyla.c:161-183`.)*

## 2. Exact Defects (`opt/src/cmaes_cobyla.c`)

1. **`[F1] BLOCKER` — COBYLA deterministic period-2 infinite loop (`CB_TR <-> CB_GEOM`) for `17 <= n <= 100` (`cmaes_cobyla.c:354-360, 416-427`, `probe :647`):**
   - Observed: 25D sphere `f(x) = sum (x_i + 0.05)^2`, `rhobeg = 1.0, rhoend = 1e-5, max_evals = 2000` burns all `2,000` evals returning `best_val = 0.0625 == f(x0)` (`0` progress!).
   - **Fix:** Do not reset `s->delta = s->rho` on geometry-repair steps when `s->delta < s->rho` (only when shrinking `s->rho`), and/or do not replace a vertex on a rejected TR step (`f >= F_0`) when `best < 0.25`.

2. **`[F2] BLOCKER` — COBYLA infinite `CB_REBUILD` loop on `xb[k] + rho == xb[k]` & subnormal `rhobeg` (`cmaes_cobyla.c:283-285, 341-346, 391-392, 411`, `probe :675, :692`):**
   - `F2a`: `x0 = {1e12, 1e12}` with default `rhobeg = 0.5, rhoend = 1e-6` burns all `1,000` evals polling `(1e12, 1e12)`.
   - `F2b`: subnormal `rhobeg = rhoend = 1e-310` overflows `M = S^-1` (`1/mx = +Inf`), locking into infinite `CB_REBUILD` (`200` evals).
   - **Fix:** Pre-scale `S` by `s->rho` (so `M_hat = (S / rho)^-1` is dimensionless `O(1)`), terminate cleanly (`HYQ_DONE`) when `xb[k] + rho == xb[k]`, and disallow back-to-back `CB_REBUILD` at the same `rho`.

3. **`[F3] BLOCKER` — CMA-ES commits unvalidated `+Inf`/`NaN` `s->Cn` into `s->C` when `++s->eig_age < s->eig_gap` (`cmaes_cobyla.c:161-183`):**
   - Check `isfinite(s->Cn[i])` for all `i < n*n` and `isfinite(s->psn[j])` unconditionally *before* `if (++s->eig_age >= s->eig_gap)` and before `memcpy(s->C, s->Cn, ...)`.

4. **`[F4] BLOCKER` — CMA-ES lazy eigendecomposition schedule off by factor `lambda` (`cmaes_cobyla.c:172, 245`, `probe :344`):**
   - `s->eig_gap = lam / ((c1 + cmu) * dn * 10.0)` is in *evaluations*, yet `line 172` increments `s->eig_age` by `+1` *generation* instead of `+s->batch` evaluations.
   - Observed: on `n = 4, pop_size = 400, max_evals = 4000`, `(B, D)` stayed `(I, 1)` for 3,600 evals (**gen-9 `Var(x0)/Var(x3) = 0.916`**, expected `< 0.05`).
   - **Fix:** Increment `s->eig_age += s->batch` (or divide `eig_gap` by `lam`).

5. **`[F5] MEDIUM` — COBYLA `s->gn = cc_norm(s->gs, n)` overflows to `+Inf` on normal `rhobeg = 2.5e-308 > DBL_MIN` (`cmaes_cobyla.c:317-318, 355-356, 413-416`, `probe :728`):**
   - Observed: `gs = 4e307` (finite) -> `gn = +Inf` -> `gs/gn = 0` -> zero step (`evals = 27, best_val = 0.0`).
   - **Fix:** Scale `s->gs` before normalizing, check `isfinite(s->gn)`, and change `if (r <= 0.1)` to `if (!(r > 0.1))`.

6. **`[F6] MEDIUM` — `cma_ask` / `cob_ask` return `HYQ_E_ARG` without setting `err[]` (`cmaes_cobyla.c:119, 197, 382, 439`, `probe :192, :577`):**
   - Observed: `error()` says `'hyq_cmaes: no error'` / `'hyq_cobyla: no error'`. Route through `cma_soft` / `cob_soft`.

## 3. Non-Blocking Notes & Verified Holds
- **`[F7]`** `cc_norm` (`:48-49`): `{NAN, 0.0}` overwrites `mx = NAN` with `0.0`; return early on `isnan(x[i])`.
- **`[F8]`** `cc_jacobi` (`:62-66`): compares squared `off` against `1e-30` (exits at `|A_pq| <= 1e-15 * cmax`); compare against `1e-60` or `max |A_ij| <= 1e-30`.
- **`[F9]`** `cc_gauss` (`:41`): `((double)(h >> 11) + 0.5) * 2^-53` rounds `2^53 - 1` to `1.0`; use `((double)(h >> 12) + 0.5) * 2^-52` to keep `u1 in (0, 1)`.
- **`test_cmaes_cobyla.c:248-249`**: update stale `"brief gate 1e-4 NOT met"` / `"proposed gate"` printf labels after `A1`.
- **Clean holds (92 checks):** constructor validation, `n = 1` & `n = 1024`, `x0` deep copy, `(value, index)` `-0.0` vs `+0.0` tie-break, `max_evals = 2` partial batch, `+-DBL_MAX` & `2^+-900` scale invariance, `error(NULL)`, `destroy(NULL)`, Honesty Rule #2 controls, zero banned words, zero forbidden includes.

## 4. Re-Run Gate
Fix `F1`–`F6` (and optionally `F7`–`F9`) in `opt/src/cmaes_cobyla.c`. Re-run `make -C opt test` / `test-asan` (`test_opt` OK, `test_cmaes_cobyla` `88/0`) AND `opt/tests/test_polemos_cmaes_cobyla.c` -> **`99 hold, 0 broken`** (0 ASan/UBSan/leaks) across Air, `laptop-01`, and `laptop-02`.
