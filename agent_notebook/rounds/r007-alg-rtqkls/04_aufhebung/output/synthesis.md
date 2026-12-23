# r007 · `04_aufhebung` Synthesis — `hyq_rtqkls` Accepted

**Date:** 2026-12-23 · **Owner:** Orchestrator (Neon) + Carbon (High) · **Commits:** `ecd640e` -> `4a49bbf` (Claude Opus Hitman `02_strike`) · `03_polemos` **`pass`**

## Thesis / Antithesis / Synthesis
- **Thesis (`02_strike`):** Implemented `hyq_rtqkls` (`alg/src/rtqkls.c`) strictly against frozen `include/hyq/{core,opt,alg}.h` (`HYQ_ABI = 3`) with semigroup Hadamard tests (palindromic 2nd-order Trotter slices, `RZ(-(k-j)*dt*c_0)` relative phase), QWC basis-rotation `tail`s for `shots > 0` (zero `HYQ_FLAG_SYNTHETIC_SHOTS`), `A^2` normal equations in the `S`-whitened Krylov space, and complex Hermitian Jacobi. Achieved `<= 0.03` true residual on 4Q SPD & indefinite systems (exact & shot modes, full & Toeplitz, `5.8x–27.4x` vs equal-`K` random control).
- **Antithesis (`03_polemos`, Carbon):** Cold audit (`cb1841b`) caught 2 `BLOCKER` + 2 `MEDIUM` defects: unscaled `A^2` expansion & `mm*lam` overflow/underflow at `1e-200`, `1e200`, `1e308`, `1e300+1e-300` (Trap #30), C99 `fmax(0.0, NaN) == 0.0` silently swallowing residual overflow into `HYQ_OK`/`error = 0.0`, `1e-12` `S`-whitening floor reused on `W^H M W` breaking `svd_reg_cutoff = 0.0` (`0.7071` error on `kappa = 3.3e6`), and unchecked `2*tau*c_t` overflow in Toeplitz mode.
- **Synthesis (`RE-AUDIT #1`, `4a49bbf`):** All 4 defects + `MA == 0` guard fixed with zero leaks, UB, or regressions: `test-rtqkls` **`95/0`** (`scale 1e-200` and `1e+200` both `9.414122502940e-03`) and all 7 real defect probes hold identically on Air (clang 15 UBSan), `laptop-01` (GCC 11.4 ASan+UBSan+LSan), and `laptop-02` (Clang ASan+UBSan).

## Lessons Promoted to `_shared/traps.md`
- **Trap #32:** C99 `fmax(0.0, NaN) == 0.0` radicand swallow, unscaled symbolic `A^2` expansion (`A/as` normalization required), and `1e-12` `S`-floor leakage onto `W^H M W` (plus plug-in shot-mode residual downward bias).

## Deferred / Open (Non-Blocking)
- `alg/tests/test_polemos_rtqkls.c` line `354` retains its pre-normalization raw-`mu` check (notes in `audit.md`); `389/486/851` reflect `sqrt(eps)` floor; `633/649` reflect `80k`-shot variance.
- `alice3` SSH gateway timed out during Phase 3; include when reachable.
