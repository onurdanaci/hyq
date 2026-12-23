# r005 · `04_aufhebung` Synthesis — `hyq_vqls` Accepted

**Date:** 2026-12-23 · **Owner:** Orchestrator (Neon) + Carbon (High) · **Commits:** `5c6ed66` -> `5cc1627` (Claude Opus Hitman `02_strike`) · `03_polemos` **`pass`**

## Thesis / Antithesis / Synthesis
- **Thesis (`02_strike`):** Implemented `hyq_vqls` (`alg/src/vqls.c`) strictly against frozen `include/hyq/{core,opt,alg}.h` (`HYQ_ABI = 3`) with alternating single-bond `RY-CZ` (Trap #1), `2^n` `HYQ_AVERAGES` tail tomography + FWHT, cyclic Jacobi purification, 1-shift sign-aligned VarPro Gauss-Newton, and memoryless quantum residual refinement (Trap #2). `40/40` non-symmetric `8x8` matrices (`kappa in [2, 10]`) converged to raw median `4.599e-08` (mean `1.398e-07`, `2.06e7x` vs `max_iters=0` random control); `2,000`-shot purification cut solution-direction error `2.29x` (`1.91x` residual, `1.68x` direct tomography).
- **Antithesis (`03_polemos`, Carbon):** Cold audit (`abf4c22`, `37/4`) caught missing `!isfinite(cj)` column-norm check (`BUG1`, silently zeroing column 0 -> `error = 0.7071`) and missing finiteness guards in `vq_finish_pass` (`BUG2`, returning `HYQ_OK` with `NaN`/`Inf` on subnormal and normal-double systems).
- **Synthesis (`RE-AUDIT #1`, `5cc1627`):** All 37 adversarial probe checks and 4,778 striker checks pass with 0 failures and 0 leaks identically on Air, `laptop-01` (GCC 11.4 ASan+UBSan+LSan), and `laptop-02` (Clang ASan+UBSan).

## Lessons Promoted to `_shared/traps.md`
- **Trap #29:** Column-norm overflow (`!isfinite(cj)`) silently zeroes `A_hat[:, j]` if only `!(cj > 0)` is checked; in VQLS refinement, always compute `wy = A_hat v_best` in the equilibrated system and check finiteness of `x[j] + (a * v_best[j]) / c[j]` into scratch before committing.

## Deferred / Open (Non-Blocking)
- Minor hardening: `vq_error(NULL)` guard (`vqls.c:386`) and `step[k]` NaN guard (`vqls.c:202`).
- `alice3` SSH gateway timed out during Phase 2; include when reachable.
- `alg/tests/test_polemos_vqls.c` retained in `alg/tests/` as permanent regression guard (`37/0`).
