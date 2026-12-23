# r008 · `04_aufhebung` Synthesis — `hyq_hhl` Accepted

**Date:** 2026-12-23 · **Owner:** Orchestrator (Neon) + Carbon (High) · **Commits:** `acd196e` -> `a6fcbb5` (Claude Opus Hitman `02_strike`) · `03_polemos` **`pass`**

## Thesis / Antithesis / Synthesis
- **Thesis (`02_strike`):** Implemented `hyq_hhl` (`alg/src/hhl.c`) strictly against frozen `include/hyq/{core,opt,alg}.h` (`HYQ_ABI = 3`) with uniform-step palindromic QPE (`+i * 2^j * t0 * A`, `RZ(+2^j * t0 * c0)` relative phase), signed two's-complement Gray-code `UCR_Y` (zero Toffolis), exact `QPE^dag`, and post-selected Pauli tomography (`1` `HYQ_AVERAGES` / `3^n_sys` `HYQ_COUNTS`, Trap #31 validated). Achieved fidelity `>= 0.997` on 4Q–7Q SPD & indefinite systems (exact & `4000`-shot `HYQ_COUNTS`), `p_succ` within `1%` of `C^2 ||A^-1 b||^2`, and strictly monotone depolarizing decay.
- **Antithesis (`03_polemos`, Carbon):** Cold audit (`b64e21a`, `162/5`) caught 1 `BLOCKER` + 3 `MEDIUM` defects: unnormalized `hh_heig` causing subnormal non-unitarity (`rho_1` **`fid = 0.000000`**, `error = 0.20` vs `0.494511`; `rho_2` `error = 0.00` vs `0.40`) and near-`DBL_MAX` Givens stall (`fid = 0.997556`), premature `2^m * t0` / `lam` overflow at `s = 5e-308` / `7e307`, unguarded `MT == 0` empty loop, and frozen-`Delta lambda` off-grid sweep / missing `n_sys = 3, 4` & `m = 1` tests.
- **Synthesis (`RE-AUDIT #1`, `a6fcbb5`):** All defects + non-blocking nits fixed with zero regressions, UB, or leaks: `test-hhl` **`202/0`** and `alg/tests/test_polemos_hhl.c` **`171 hold, 0 broken`** identically on Air (clang 15 UBSan), `laptop-01` (GCC 11.4 ASan+UBSan+LSan), and `laptop-02` (Clang ASan+UBSan).

## Lessons Promoted to `_shared/traps.md`
- **Trap #33:** Subnormal complex Jacobi non-unitarity (`er^2 + ei^2 = 2 != 1`) & premature overflow in dimensionless angle ratios (`frexp`/`ldexp`).

## Deferred / Open (Non-Blocking)
- `alice3` SSH gateway timed out during Phase 3; include when reachable.
- `alg/tests/test_polemos_hhl.c` retained in `alg/tests/` as permanent regression guard (`171/0`).
