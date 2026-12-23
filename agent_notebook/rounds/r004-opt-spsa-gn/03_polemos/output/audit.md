# r004 · `03_polemos` Cross-Vendor Audit (`opt/`)

## RE-AUDIT #3 (2026-12-23, commit `a150770`) — **PASS**

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike 3 (`opt/src/hyq_opt.c` @ `a150770`)
**Verdict:** **PASS.** **`13 hold, 0 broken`** identically on Air (clang 15, UBSan + Guard Malloc), `laptop-01` (GCC 11.4, ASan + UBSan), and `laptop-02` (Clang, ASan + UBSan).

### 1. Cross-Host Empirical Results (`opt/tests/test_polemos_opt.c`, 13 probes)

| Host / Toolchain | Striker Suite | Polemos Probes | Worst NE Residual |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | PASS | **`13 hold, 0 broken`** | `9.931e-12` (`<= 1e-11`) |
| `laptop-01` (Ubuntu 22.04, GCC 11.4, ASan + UBSan) | PASS | **`13 hold, 0 broken`** | `9.468e-12` (`<= 1e-11`) |
| `laptop-02` (Clang, ASan + UBSan) | PASS | **`13 hold, 0 broken`** | `9.931e-12` (`<= 1e-11`) |
| `alice3` | *(SSH gateway timed out)* | pending future HPC sweep | — |

### 2. Wave-3 Blockers Verified Fixed
- **W3-1 / `P13a,b` (`hyq_opt.c:300-304, 351`):** uniform matrix-wide `ej` scaling when `damping == 0.0` preserves all pivot ratios and restores Brief §3's `|R[k,k]| <= 1e-14 * max |R[i,i]|` rank check; per-column `ec[k]` remains active strictly for `damping > 0.0`.
- **W3-2 / `P13c` (`hyq_opt.c:261-265, 274-279`):** midpoint residual exponent `er = floor((eh + el)/2)` clamped to `>= eh - 500` keeps 330+ decade residuals normal (`{-1.0, -1e-60}` to `< 1e-14`) while preserving bitwise scale-equivariance.
- Zero edits to `include/hyq/*.h`; zero warnings, leaks, or UB (`13` heap pointers cleanly freed at `out:`, `step_out` written solely after `isfinite` check).

---

## RE-AUDIT #2 (2026-12-23, commit `b96dd8d` — archived)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike 2 (`opt/src/hyq_opt.c` @ `b96dd8d`)
**Verdict:** **FAIL.** **`12 hold, 1 broken`** identically on Air (clang 15, UBSan + Guard Malloc), `laptop-01` (GCC 11.4, ASan + UBSan), and `laptop-02` (Clang, ASan + UBSan).

### 1. Cross-Host Empirical Results (`opt/tests/test_polemos_opt.c`, 13 probes)

| Host / Toolchain | Striker Suite | Polemos Probes | Broken Probe |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | PASS (`9.931e-12` worst NE) | **`12 hold, 1 broken`** | `P13` |
| `laptop-01` (Ubuntu 22.04, GCC 11.4, ASan + UBSan) | PASS (`9.468e-12` worst NE) | **`12 hold, 1 broken`** | `P13` |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`9.931e-12` worst NE) | **`12 hold, 1 broken`** | `P13` |
| `alice3` | *(SSH gateway timed out)* | pending | — |

### 2. Wave-2 Fixes Verified
- **W2-1 / `P11`, W2-2 / `P12`, W2-3 (`xn` overflow):** All three cleanly fixed (`step_out` written solely via `memcpy` after `isfinite` check, per-column augmented scaling + FMA-split damping + semi-normal candidate, scaled `norm2(x, n)` + `isfinite(floor_g)`). SPSA remains 100% clean.

### 3. Two Narrow Remaining Blockers (~7 lines total in `opt/src/hyq_opt.c` @ `b96dd8d`)

1. **[W3-1 / P13a,b] Per-column equilibration when `damping == 0.0` bypasses Brief §3's undamped rank check (`lines 282-290, 333`):**
   - Measured (all 3 hosts): `BUG P13_gn_undamped_rank_and_wide_r  undamped diag(1, 1e-16) returned rc=0 s=(-1,-1e+16) (want HYQ_E_NUMERIC, untouched)`. Also lets rank-deficient 3x2 `J = {{1,1.1e-15},{1,2.3e-15},{1,1.1e-15}}, r={1,0.3,-1.3}` return `HYQ_OK` with `ne_rel = 0.1201`.
   - Fix (3 lines): compute `(void)frexp(jmax, &ej);` and when `damping == 0.0` set `ec[k] = ej, dk[k] = 0.0, dl[k] = 0.0` for all `k`; use per-column `ec[k]` strictly when `damping > 0.0`.
2. **[W3-2 / P13c] Scaling `r` by `rmx` alone flushes smaller `r[i]` to `0.0` on 330-decade `r` with `damping > 0` (`lines 264, 293`):**
   - On `J = diag(1e-300, 1e30), r = {1e300, 1e-30}, damping = 1.0`, `rs[1]` underflows to `0.0` and returns `HYQ_OK` with `{-1.0, -0.0}` (`ne_rel = 0.7071`).
   - Fix (4 lines, preserves bitwise scale-equivariance): track smallest nonzero `|r[i]|` (`rmin`); set `er = floor((er_hi + er_lo)/2)` clamped to `>= er_hi - 500`.

### 4. Re-Run Gate
Fix W3-1 and W3-2 in `opt/src/hyq_opt.c` (do not touch `include/hyq/*.h`). Re-run `sh opt/tests/run_polemos_opt.sh` -> **`13 hold, 0 broken`** on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

---

## RE-AUDIT #1 (2026-12-23, commits `54e7c34..a3393a8` — archived)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike (`opt/src/hyq_opt.c` @ `8eecb5e`, `a3393a8`)
**Verdict:** **FAIL.** **`10 hold, 2 broken`** identically on Air (clang 15, UBSan + Guard Malloc), `laptop-01` (GCC 11.4, ASan + UBSan), and `laptop-02` (Clang, ASan + UBSan).

### 1. Cross-Host Empirical Results (`opt/tests/test_polemos_opt.c`, 12 probes)

| Host / Toolchain | Striker Suite | Polemos Probes | Broken Probes |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | PASS (`9.931e-12` worst NE) | **`10 hold, 2 broken`** | `P11`, `P12` |
| `laptop-01` (Ubuntu 22.04, GCC 11.4, ASan + UBSan) | PASS (`9.468e-12` worst NE) | **`10 hold, 2 broken`** | `P11`, `P12` |
| `laptop-02` (Clang, ASan + UBSan) | *(same binary logic)* | **`10 hold, 2 broken`** | `P11`, `P12` |
| `alice3` | *(SSH gateway timed out)* | pending | — |

### 2. Wave-1 Verification Summary
- **All 10 Wave-1 probes (`P01`–`P10`) now HOLD on all 3 hosts.** SPSA (`hyq_opt.c:12-155`) is **100% clean** (midpoint/gradient overflow-safe, `ask()` validates `ck` & finiteness before state transition).

### 3. New Blocking Defects Introduced by `8eecb5e` (`opt/src/hyq_opt.c`)

1. **[W2-1 / P11] `if (isinf(lam))` fast-path writes `+-INFINITY` into `step_out` with `HYQ_OK` & mutates `step_out` on partial overflow (`lines 258-265`):**
   - Measured (all 3 hosts): `BUG P11_gn_isinf_lam_overflow  isinf(lam) returned HYQ_OK with non-finite step (-0, -inf)`.
   - Fix: compute candidate entries into an `n`-double scratch buffer; return `HYQ_E_NUMERIC` without touching `step_out` if any entry is `!isfinite(val)`; only then `memcpy` into `step_out`.
2. **[W2-2 / P12] Global shift `ej` + `if (lam == 0.0) lam = nextafter(0.0, 1.0)` clamp silently inflates `damping` up to `10^277x` (`lines 252-256, 267, 279`):**
   - Measured (all 3 hosts): `BUG P12_gn_multiscale_damped_equilibration  diag(1e170,1) lam=1: rc=0 s=(-0.000e+00, -1.387778780781446e-17) want (0, -0.5)` (`ne_rel = 1.0`, `10^11x` over kill-gate). Also affects coupled `[[1e300,1e300],[0,1]], lam=1` and `diag(1e10,1e-155), lam=1e-310`.
   - Fix: drop the `nextafter(0.0, 1.0)` clamp; form the augmented diagonal directly from `sd = ldexp(sqrt(damping), -ej)`. When `damping > 0.0 && el - 2 * ej < -1021` (scale-invariant, preserving bitwise scale-equivariance in `test_opt.c:179`), clamp `ej` down to `max(floor_div2(el + 1021), ej_raw - 500)` so `max|Js| <= 2^500` and `sd >= 2^-1061 > 0` across all of IEEE-754.

### 4. Minor Advisory
- **[W2-3] Unscaled `xn += x[k] * x[k]` overflow in CSNE floor (`lines 341, 346`):** when scaled `||x||_2 > 1.34e154`, `xn` overflows to `+Inf`, making the backward-error floor `+Inf` so `gnc <= floor` accepts any finite `gnc`. Use a scaled 2-norm or require `isfinite(xn)` on the floor clause.

### 5. Re-Run Gate
Fix blockers #1–#2 (and ideally W2-3) in `opt/src/hyq_opt.c` (do not touch `include/hyq/*.h`). Re-run `sh opt/tests/run_polemos_opt.sh` -> **`12 hold, 0 broken`** on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

---

## Wave-1 Audit (2026-12-23, `opt/` @ `100f602` — archived)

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
