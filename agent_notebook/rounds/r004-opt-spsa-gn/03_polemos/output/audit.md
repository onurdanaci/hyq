# r004 · `03_polemos` Cold Cross-Vendor Audit (`opt/` @ `100f602`)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-23 · **Target:** Claude Opus Hitman `02_strike` (`opt/src/hyq_opt.c`)
**Verdict:** **FAIL.** `2 hold, 8 broken` on both MacBook Air (clang 15, UBSan + Guard Malloc) and `laptop-01` (GCC 11.4, ASan + UBSan).

## 1. Commands & Measured Results

| Host / Toolchain | Command | Result | Record |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | `sh opt/tests/run_polemos_opt.sh` | **2 hold, 8 broken** | local |
| `laptop-01` (Ubuntu 22.04, GCC 11.4, ASan + UBSan) | `CC=gcc POLEMOS_SAN=address,undefined sh opt/tests/run_polemos_opt.sh` | **2 hold, 8 broken** | [run summary](../../../../../runs/20261223T184416Z-laptop-01-polemos-probes-asan-gcc/summary.md) |
| `laptop-02` / `alice3` | *(unreachable during audit)* | pending re-strike gate | — |

### Empirical Probe Table (`opt/tests/test_polemos_opt.c`)
| Probe | Air / `laptop-01` | Measured Output |
|---|---|---|
| `P01_gn_reflector_overflow` | **BUG** | `HYQ_OK with bogus step (-7.500e-155, 1.464e-154) vs exact (-1.000e-154, 1.000e-153), rel=(2.50e-01, 8.54e-01), |Js+r|=8.536e-01` |
| `P02_gn_extreme_scale` | **BUG** | `underflow J~1e-165: rc=-3` (Air & `laptop-01`) |
| `P03_gn_tiny_damping` | **BUG** | `underdetermined 1x2 lam=1e-30 rejected with rc=-3` |
| `P04_gn_csne_divergence` | **BUG** | Air: `CSNE diverged: rc=HYQ_OK with ne_rel=1.708e-03 (>> 1e-11)`; `laptop-01`: `ne_rel=1.151e-03` |
| `P05_gn_jte_overflow` | **BUG** | `J~1e200 inconsistent system failed with rc=-3 (valid QR overwritten by J^T e overflow)` |
| `P06_spsa_midpoint_and_2ck_overflow` | **BUG** | `tell({1e308,1e308}) -> best() returned HYQ_OK with value_out=inf` |
| `P07_spsa_ask_overflow_underflow` | **BUG** | `ask() returned HYQ_NEED_DATA with non-finite points (inf, 0)` |
| `P08_gn_byte_overflow_before_deref` | **CRASH** | Air: UBSan `stack-overflow hyq_opt.c:214`; `laptop-01`: ASan `stack-buffer-overflow` |
| `P09_gn_boundaries` | HOLDS | `boundary geometries and untouched step_out OK` |
| `P10_spsa_protocol_and_stats` | HOLDS | `protocol, partial NULLs, error(), Rademacher stats OK` |

## 2. Exact Blockers (`opt/src/hyq_opt.c`)

1. **[P01/P02] Unnormalized Householder reflector `vtv` overflows to `+Inf` / underflows to `0` (`lines 236-252`):** `A[i*n+k]` is scaled only when computing `nrm`, then `vtv` is formed unscaled. At `J~1e154` (`kappa=20.1`), `2*dot/(+Inf) = 0` silently skips reflections and returns `HYQ_OK` with **85.4% error**. Fix: normalize column `k` in-place by `scale` before forming `v` and `vtv` (guaranteed in `[1, rows+3]`), then store `A[k*n+k] = scale * alpha_u`.
2. **[P03] Undamped rank check wrongly applied when `damping > 0` (`line 257`):** `fabs(R[k,k]) <= 1e-14 * rmax` rejects strictly SPD damped underdetermined/rank-deficient systems whenever `sqrt(lam) <= 1e-14 * ||J||`. Apply that check ONLY when `damping == 0.0`; for `damping > 0.0`, check `!(fabs(R[k,k]) > 0.0) || !isfinite(R[k,k])`.
3. **[P04/P05] Unguarded 3-sweep CSNE refinement diverges exponentially / overflows `J^T e` (`lines 264-278`):** on Kahan-style `61x60`, CSNE turns a `~1e-14` QR solution into **`1.7e-3` (`HYQ_OK`)**; at `J~1e200`, `J^T e` overflow discards a valid QR step. Fix: accept each refinement sweep ONLY if `x_cand` and `g_cand` are finite and `||g_cand||_2 < ||g||_2`.
4. **[P06] SPSA midpoint `+Inf` with `HYQ_OK` & `2*ck` overflow (`lines 72, 79`):** use `0.5 * values[0] + 0.5 * values[1]` (never overflows for finite inputs) and `(0.5 * values[0] - 0.5 * values[1]) / ck`.
5. **[P07] `spsa_ask` emits `+-Inf` points or `ck == 0.0` identical rows (`lines 49-56`):** validate `ck > 0.0 && isfinite(ck)` and `isfinite` on all `2*n` points before transitioning to `S_ASKED` (else return `HYQ_E_NUMERIC`).
6. **[P08] Byte-size overflow check after dereferencing `J`/`r` (`lines 209-218`):** move `rows * n * sizeof(double)` overflow check above line 210 before reading `J` or `r` (eliminates ASan `stack-buffer-overflow`).

## 3. Neon + Carbon Decision on `r004b` Gauss-Newton Gate Wording
Opus's margin warning is **100% confirmed mathematically** (in fact, on isotropic `60x16, kappa=1e5` trials even exact-oracle rounded doubles hit `2.24e-11 > 1e-11`, and worst-case `r = u_min` hits `3.67e-7`, whereas Higham backward error stays `~2.25e-17`). For `r004b`, we adopt:
- Higham backward residual `||(J^T J + lam I) s + J^T r||_2 <= 64 * DBL_EPSILON * ((||J||_F^2 + lam)||s||_2 + ||J||_F ||r||_2 + 1e-30)` (with scaled norms) on all geometries;
- `<= max(1e-11, 32 * DBL_EPSILON * kappa(J)) * (||J^T r||_2 + 1e-15)` on isotropic random trials.
*(Existing `r004` kill-gate stays untouched for this re-strike; fix #1–#6 above.)*

## 4. Re-Run Gate
Fix blockers #1–#6 in `opt/src/hyq_opt.c` (do not touch `include/hyq/*.h`). Re-run `sh opt/tests/run_polemos_opt.sh` -> **`10 hold, 0 broken`** on Air, `laptop-01` (GCC ASan), and `laptop-02` (Clang ASan; plus `alice3` if reachable).
