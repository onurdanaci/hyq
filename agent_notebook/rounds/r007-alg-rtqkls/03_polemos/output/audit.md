## RE-AUDIT #1 (2026-12-23, commit `4a49bbf`) — **PASS**

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike 1 (`cb1841b..4a49bbf`) · **Read-only audit, zero files modified in `alg/`.**
**Verdict:** **`pass`**. All 4 defects (`BLOCKER #1` Trap #30 `A/as` normalization, `BLOCKER #2` pre-`fmax` `isfinite(rsq)` guard, `MEDIUM #3` separate `S` vs `W^H M W` cutoff, `MEDIUM #4` layout-independent Trotter angle validation) plus the `MA == 0` guard and `test_rtqkls.c:4` header comment are verified fixed with zero regressions, UB, or leaks.

### Cross-Host Empirical Results (`4a49bbf`)

| Host / Toolchain | Striker Suite (`test-rtqkls` / `-asan`) | Polemos Probe (`alg/tests/test_polemos_rtqkls.c`) |
|---|---|---|
| MacBook Air (clang 15, UBSan) | PASS (`95/0`) | All 7 defect lines HOLD (`82/8`*, 0 UBSan) |
| `laptop-01` (GCC 11.4, ASan + UBSan + LSan) | PASS (`95/0`, 0 leaks) | All 7 defect lines HOLD (`81/9`*, 0 ASan/UBSan/leaks) |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`95/0`, 0 leaks) | All 7 defect lines HOLD (`82/8`*, 0 ASan/UBSan/leaks) |

*(All 7 real defect probes — `435`, `759`, `776`, `793`, `810`, `835`, `925` — HOLD on every host. Remaining lines: `354` intercepts raw `mu` assuming unnormalized `A`/`A^2` before Defect #1 normalized by `as = 1.35`, while `feed()` + `report.error` on line `357` matches `true_res < 1e-10`; `389/486/851` reflect `sqrt(eps)` floor; `633/649` reflect the probe's `80k`-shot variance.)*

### Verification Summary
- **`#1` FIXED (`rtqkls.c:35, 231-235, 305, 410-446`):** normalizes `A / as` (`as = max|c|`, fallback `1.0`, safe even for subnormal `DBL_TRUE_MIN`), builds `A^2` from `An`, emits `O(1)` observables (`mm * lam <= 2.6e30 << DBL_MAX`), keeps raw `A`/`c0` for circuit angles, rescales `c = c_tilde / as` with `!isfinite` check. Scale `1e-200` and `1e+200` both match to 10+ digits (`9.414122502940e-03`).
- **`#2` FIXED (`rtqkls.c:225-229`):** checks `isfinite(rsq)` *before* `sqrt(fmax(0.0, rsq))`.
- **`#3` FIXED (`rtqkls.c:173, 180, 207`):** `1e-12` floor applies strictly to `S`; `W^H M W` checks `lam[b] > svd_reg_cutoff * lmax && lam[b] > 0.0` (`kappa = 3.3e6` `true_res = 5.099e-03` Air/L2, `2.432e-03` L1).
- **`#4` FIXED (`rtqkls.c:428-430, 468, 474, 480-483`):** unconditionally validates `isfinite(dt * c0)`, `isfinite(2 * tau * c_t)`, and `isfinite(tau * c_t)` regardless of `assume_toeplitz` or `K`; `MA == 0` guard added.

---

# r007 · `03_polemos` Cold Cross-Vendor Audit (`alg/src/rtqkls.c` @ `ecd640e`)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-23 · **Target:** Claude Opus Hitman `02_strike` (`ecd640e`)
**Verdict:** **FAIL.** **2 `BLOCKER` + 2 `MEDIUM` defects** (Trap #30 unscaled `A^2`/`mm*lam`, C99 `fmax(0.0, NaN) == 0.0` residual swallow, `1e-12` floor applied to `W^H M W` breaking `svd_reg_cutoff = 0.0`, and unchecked `2*tau*c_t` overflow in Toeplitz mode). Zero memory leaks, zero ASan/UBSan hits.

## 1. Cross-Host Empirical Results (`ecd640e`)

| Host / Toolchain | Striker Suite (`test-rtqkls` / `-asan`) | Polemos Probe (`alg/tests/test_polemos_rtqkls.c`) |
|---|---|---|
| MacBook Air (clang 15, UBSan) | PASS (`87/0`) | `79 hold, 11 broken` (0 UBSan) |
| `laptop-01` (GCC 11.4, ASan + UBSan + LSan) | PASS (`87/0`, 0 leaks) | `78 hold, 12 broken` (0 ASan/UBSan/leaks) |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`87/0`, 0 leaks) | `79 hold, 11 broken` (0 ASan/UBSan/leaks) |

*(Note: `test_polemos_rtqkls.c` lines `389`, `486`, `851` flag the expected `O(sqrt(eps)) ~ 1.5e-8..2.8e-8` floor of the quadratic residual `sqrt(max(0, c^H M c - 2 Re(c^H h0) + 1))` when `true_res ~ 1e-16`, and lines `633/649` reflect the probe's `80,000`-shot variance on `dt=0.9, K=3` (`true_res = 5.391e-2`, `3.9x` vs random control, `rep.error = 0.0`). Those 5 assertions are probe calibration notes, NOT blockers; the 6 failing assertions corresponding to defects #1–#4 below (`435`, `759`, `776`, `793`, `810`, `835`, `925` — 7 lines total across 4 root causes) MUST be fixed.)*

## 2. Exact Defects (`alg/src/rtqkls.c` @ `ecd640e`)

1. **`[BLOCKER]` Trap #30 — Unscaled `A^2` expansion & `mm * lam[b]` overflow/underflow (`rtqkls.c:210, 218-224, 406-410, 495, 502, 549, 553`):**
   - `||A|| = 1e-200` (`probe :759`): `A[i].c * A[j].c` underflows to `0.0`, `M` becomes `0`, `rq_solve` returns `HYQ_E_NUMERIC` even though all angles and `x* ~ 1e200` are normal binary64.
   - `||A|| = 1e200`, `1e308`, `1e300 + 1e-300` (`probe :776, :793, :810`): `A2` overflows to `+Inf`, returning `NULL` even when every Trotter angle and exact `x*` coefficient is a normal binary64 double.
   - `mm * lam[b]` (`rtqkls.c:210`): overflows to `+Inf` when `||A|| ~ 5e152`, silently zeroing modes (`pr /= +Inf`) with `HYQ_OK`.
   - **Fix:** Normalize merged `A` by `as = max_i |A[i].c|` (`fallback 1.0`) to form normalized `A_tilde = A / as` and `A_tilde^2` for observables/`H`/`M` (keeping raw `A[t].c`, `c0` only for circuit rotation angles). Solve `M_tilde c_tilde = h0_tilde` at `O(1)` scale, compute `s->resid` from normalized variables, then rescale `c_k = c_tilde_k / as` rejecting `!isfinite(c_k)` with `HYQ_E_NUMERIC`.

2. **`[BLOCKER]` C99 `fmax(0.0, NaN) == 0.0` silently swallows `NaN`/`-Inf` residual overflow (`rtqkls.c:225-226`, `probe :835`):**
   - Reproducer: `n=1, A=Z_0, |b>=|0>, K=1`, feed finite `mean = {1.0, 0.0, 1e160, 0.0, 0.0, 0.0}`. Then `acc1 = +Inf, acc2 = +Inf`, `acc1 - 2*acc2 + 1 = NaN`, `fmax(0.0, NaN) == 0.0`, returning **`HYQ_OK` (`converged = 1, report.error = 0.0`)**!
   - **Fix:** Compute `const double rsq = acc1 - 2.0 * acc2 + 1.0; if (!isfinite(rsq)) rc = HYQ_E_NUMERIC; else s->resid = sqrt(fmax(0.0, rsq));`.

3. **`[MEDIUM]` `1e-12` `S`-whitening floor applied to `W^H M W` breaks `svd_reg_cutoff = 0.0` (`rtqkls.c:173, 207`, `probe :925`):**
   - Reproducer: `n=1, A=diag(1, 3e-7), |b>=|+>, K=2, dt=1.5, trotter_steps=1, svd_reg_cutoff=0.0, shots=0`. `kappa(S) = 6.45` (both `S` modes survive), yet `lam_1 ~ 9e-14 < 1e-12 * lmax` is dropped, giving **`true_res = 0.7071`** instead of `~1e-3`.
   - **Fix:** Use `max(svd_reg_cutoff, 1e-12)` strictly for `S` whitening (`brief.md` §3), and threshold `W^H M W` strictly at `svd_reg_cutoff * lmax`.

4. **`[MEDIUM]` Uncontrolled Trotter angle overflow (`2.0 * tau * c_t`) not validated when `assume_toeplitz == 1` (`rtqkls.c:457-475`, `probe :435`):**
   - `n=1, A=Z_0, K=2, trotter_steps=1, dt=1.5e308`: `full` rejects (`NULL`), `Toeplitz` accepts non-NULL because `j0 == 0` skips emitting uncontrolled `2*tau*c_t`.
   - **Fix:** Explicitly validate `isfinite(2.0 * tau * A[t].c)` (and `dt * c0`) for all terms regardless of `assume_toeplitz` or `K`.

## 3. Non-Blocking Notes & Verified Holds
- `rtqkls.c:447, 457-471`: guard `MA == 0` (pure-identity `A = c_0 I`) to avoid `O(K^3 * steps)` no-op loop spin.
- `test_rtqkls.c:4`: header comment already updated in `615694f`.
- **Clean holds (79 checks):** palindromic 2nd-order Trotter slices match across `steps = 1..4`, `c_0 != 0` `RZ` relative phase, `+X`/`+Y` Hadamard signs, `A^2` Pauli sign table & cancellation, QWC shot tails (zero `HYQ_FLAG_SYNTHETIC_SHOTS`, `X_anc x I` in clique 0), Trap #20 `status < 0`, `!mean`/`±Inf`, `flags` bitwise OR, rank-1 `S`, indefinite `Z_0` on `|+>`, `ker(A)` -> `HYQ_E_NUMERIC`, deep copy, `error(NULL)`, `destroy(NULL)`, Honesty Rule #2 equal-`K` random control and Disclosures 1–7, zero banned words, zero forbidden includes.

## 4. Re-Run Gate
Fix defects #1–#4 in `alg/src/rtqkls.c` (do not touch `include/hyq/*.h` or other algorithms). Re-run `alg/tests/test_rtqkls.c` (`87/0`) AND `alg/tests/test_polemos_rtqkls.c` -> all 7 defect probes (`435`, `759`, `776`, `793`, `810`, `835`, `925`) MUST hold with zero ASan/UBSan/leaks across Air, `laptop-01`, and `laptop-02`.
