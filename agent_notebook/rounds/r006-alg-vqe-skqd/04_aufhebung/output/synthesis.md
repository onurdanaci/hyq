# r006 · `04_aufhebung` Synthesis — `hyq_vqe` & `hyq_skqd` Accepted

**Date:** 2026-12-23 · **Owner:** Orchestrator (Neon) + Carbon (High) · **Commits:** `5bdd5fb` -> `2741464` (Claude Opus Hitman `02_strike`) · `03_polemos` **`pass`**

## Thesis / Antithesis / Synthesis
- **Thesis (`02_strike`):** Implemented `hyq_vqe` (`alg/src/vqe.c`, borrowed `hyq_opt`, identity stripping, contiguous QWC tail grouping, exact/per-term modes) and `hyq_skqd` (`alg/src/skqd.c`, Trotter `HYQ_PAULI_ROT` prefixes, symmetry-filtered `S`, complex Hermitian Jacobi/Lanczos, full-space residual) strictly against frozen `include/hyq/{core,opt,alg}.h` (`HYQ_ABI = 3`). `8Q` SKQD error `-9.548e-15..-1.288e-14 Ha`; `12Q t-V` (sector `924`, `|S| = 438`) error `1.853e-04 Ha` (`6,237x` below `b_ref`-included equal-`|S|` random control); chiral `X0Y1 - Y0X1 = -2.0`; VQE QWC `603` vs `2,613` per-term circuits.
- **Antithesis (`03_polemos`, Carbon):** Cold audit (`7a9ce45`, `33/13`) caught 6 blocking defects: Lanczos `+ 1.0` breakdown floor (`S1`), unscaled Jacobi/residual norms (`S2`/`S2b`), missing `HYQ_COUNTS` validation (`S3`/`S3b`/`S3c`), unchecked `2*tau*coeff` angle overflow (`S4`), `error(NULL)` dereference (`S5`), `var == NULL` acceptance and `E/V` `+Inf` sum overflow in VQE (`V1`/`V2`/`V2b`), plus `opt->best` handling (`V3`/`V3b`) and missing `b_ref` inside the `12Q` random control.
- **Synthesis (`RE-AUDIT #1`, `2741464`):** All findings fixed with zero regressions, UB, or leaks: `test-vqe-skqd` **`73/0`** and `alg/tests/test_polemos_vqe_skqd.c` (`-DPOLEMOS_TEST_NULL_ERROR`) **`33/0` (0 leaks)** identically on Air (clang 15 UBSan), `laptop-01` (GCC 11.4 ASan+UBSan+LSan), and `laptop-02` (Clang ASan+UBSan); root `ctest` `8/8`. Phase 2 (`r005`, `r006`) is complete.

## Lessons Promoted to `_shared/traps.md`
- **Trap #30:** Scale-free Lanczos breakdown & scaled Jacobi/residual norms (no `+ 1.0` floor; rescale `H / hs`, normalize Jacobi by `max|R[i]|`, scale full-space residual by `sc`).
- **Trap #31:** Complete `HYQ_COUNTS` validation (`status < 0` first, `nkeys == 0`, `!keys`, `!counts`, `keys[j] >> nq`, overflow-safe `counts[j] > shots - sum`, `sum != shots`) and VQE `var == NULL` / `!isfinite(E || V)` checks before `opt->tell`.

## Deferred / Open (Non-Blocking)
- Zero-count entries inside `HYQ_COUNTS` are tolerated when `sum == shots_per_step` (skipped when populating `S`).
- `vqe.c:120` assumes non-NULL `opt->error()` return string.
- `alice3` SSH gateway timed out during Phase 2; include when reachable.
- `alg/tests/test_polemos_vqe_skqd.c` retained in `alg/tests/` as permanent regression guard (`33/0`).
