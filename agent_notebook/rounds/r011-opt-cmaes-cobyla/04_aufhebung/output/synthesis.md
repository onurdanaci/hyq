# r011 · `04_aufhebung` Synthesis — Pure-C99 CMA-ES & Powell COBYLA

- **Status:** `done` (2026-12-24)
- **Target:** [`opt/src/cmaes_cobyla.c`](../../../../../opt/src/cmaes_cobyla.c) (closing deferred `r004b` stubs; `include/hyq/opt.h` untouched at `HYQ_ABI = 3`)
- **Final commit verified:** `43082a3` (re-strike 1 by Claude Opus Hitman; `RE-AUDIT #1` `PASS` by Carbon + Neon)

## Summary of Cycle

1. **`01_brief`:** Carbon-vetted spec for pure-C99 `hyq_cmaes_new` (Hansen CMA-ES with total-order `(value, index)` ranking, keyed Box-Muller PRNG, lazy eigendecomposition) and `hyq_cobyla_new` (Powell unconstrained two-radius simplex trust region).
2. **`02_strike` (`9c5af69` -> `eff96dc` -> `2111bf3`):** Implemented `cmaes_cobyla.c`; brief amended with owner/Neon approval for `A1` (COBYLA 4D Rosenbrock `<= 1e-4` in `12,000` evals vs SciPy Powell ref `18,360`) and `A2` (`test_opt.c` legacy NULL-stub checks updated to non-NULL + `HYQ_ABI` + `destroy`). Passed `test_cmaes_cobyla` `88/0` on 3 hosts.
3. **`03_polemos` cold audit (`e73a775`):** Failed with `4 BLOCKER + 2 MEDIUM + 3 NON-BLOCKING` (`92 hold, 7 broken` across all 3 hosts).
4. **Re-strike 1 (`43082a3`) & `RE-AUDIT #1`:** Fixed all `F1`–`F9` (`CB_RETRY`, `ngeom <= 2n+2`, `cob_step()`, `s->rebuilt`, $D$-separated $S = D\hat{S}$, unconditional `Cn` validation, `eig_age += lam`, `ask` error text, `cc_norm`/`cc_jacobi`/`cc_gauss`). Verified **`test_opt` OK, `test_cmaes_cobyla` `97/0`, `test_polemos_cmaes_cobyla` `99 hold, 0 broken`** (0 ASan/UBSan/LSan/GuardMalloc hits) on Air, `laptop-01`, and `laptop-02`.

## Traps Promoted to `_shared/traps.md`

- **Trap #36:** Powell simplex trust-region (`COBYLA`) `TR <-> GEOM` period-2 cycle in `n >= 17`, $1/\rho$ dual-normal overflow, and `x + rho == x` rebuild hang.
- **Trap #37:** CMA-ES lazy eigendecomposition units mismatch (`evaluations` vs `generations`), skipped-refresh `C` overflow, and `!(|x| <= mx)` `NaN` overwrite.

## Minor Deferred Doc Nit

- `02_strike/output/strike-report.md:83` still mentions `u1 = (u53 + 0.5) 2^-53` in the older §1 text (superseded by §0 row `F9` and `cmaes_cobyla.c:40`, which correctly use `(u52 + 0.5) 2^-52`).
