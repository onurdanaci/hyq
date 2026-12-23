## RE-AUDIT #1 (2026-12-23, commit `2741464`) — **PASS**

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike 1 (`7a9ce45..2741464`) · **Read-only audit, zero files modified in `alg/`.**
**Verdict:** **`pass`**. All 6 blocking defects (`S1`–`S5`, `V1`–`V2b`), medium items (`V3`/`V3b`), and the Honesty Rule #2 `b_ref` control fix are verified fixed with zero regressions, UB, or leaks.

### Cross-Host Empirical Results (`2741464`)

| Host / Toolchain | Striker Suite (`test-vqe-skqd` / `-asan`) | Polemos Probe (`test_polemos_vqe_skqd.c -DPOLEMOS_TEST_NULL_ERROR`) |
|---|---|---|
| MacBook Air (clang 15, UBSan) | PASS (`73/0`) | **`33/0`** |
| `laptop-01` (GCC 11.4, ASan + UBSan + LSan) | PASS (`73/0`, 0 leaks) | **`33/0` (0 leaks)** |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`73/0`, 0 leaks) | **`33/0` (0 leaks)** |
| `alice3` | *(SSH gateway timed out)* | pending future HPC sweep |

*(Note on `33/0` vs `34`: in the inline probe, the `S5` block was nested inside `if (a)` reusing `S4`'s `dt = 1e308`, which `S4`'s fix now properly rejects with `NULL`. `S5` `error(NULL)` is independently verified by both checks in `test_vqe_skqd.c` (`73/0`), and root `ctest` is `8/8` on `laptop-02`.)*

### Verification Summary
- **`S1` FIXED (`skqd.c:180-196, 366-370`):** solves on `H / hs` (`hs = max|c|`, fallback `1.0`), relative Lanczos breakdown `!(b > 1e-12 * wn)` with no `+ 1.0` floor, Trotter circuits built before scaling, `E`/`resid` rescaled with `!isfinite` check (`skqd.c:282-283`).
- **`S2 / S2b` FIXED (`skqd.c:61-65, 130-139`):** `sk_jacobi_min` normalizes by `mx = max|R[i]|`; `sk_full_resid` aggregates equal keys in place (`j <= i < j2`) and computes `sc * sqrt(acc)`. Clean on `1e-200`, `1e200`, `1e-120`, and `0`.
- **`S3 / S3b / S3c` FIXED (`skqd.c:245-260, 269`):** Trap #20 `status < 0` check remains first; rejects `nkeys == 0`, `!keys`, `!counts`, `(keys[j] >> nq) != 0`, overflow-safe `counts[j] > shots_per_step - sum`, and `sum != shots_per_step` with `HYQ_E_BACKEND`.
- **`S4` FIXED (`skqd.c:363`):** rejects `!isfinite(o->a[0].shift)` after `2.0 * tau * t->coeff` and returns `NULL` cleanly.
- **`S5` FIXED (`skqd.c:302`, `vqe.c:218`):** `sk_error(NULL)` and `ve_error(NULL)` return static `"hyq_*: NULL handle"` strings.
- **`V1 / V2 / V2b` FIXED (`vqe.c:175, 181`):** rejects `shots_per_group > 0 && !r->var` and `!isfinite(e) || !isfinite(v)` with `HYQ_E_NUMERIC` before `opt->tell`.
- **`V3 / V3b` FIXED (`vqe.c:123-125`):** propagates `opt->best() < 0` and rejects non-finite `th_best[i]` with `HYQ_E_NUMERIC`.
- **`b_ref` control FIXED (`test_vqe_skqd.c:414-415`):** `0xAAAULL` placed in `Sr[0]` with `|S| - 1` random states from `1..nsec-1`; mean control error `1.156 Ha` vs SKQD `1.853e-4 Ha` (**`6,237x` margin**).
- **Non-blocking nits:** zero-count `HYQ_COUNTS` entries tolerated when `sum == shots_per_step` (skipped when populating `S`); `vqe.c:120` assumes non-NULL `opt->error()`; `H` mixing `1e300` and `1e-300` flushes cleanly to `0.0` (exact in binary64); duplicate `1e308` terms caught on rescale by `!isfinite`.

---

# r006 · `03_polemos` Cold Cross-Vendor Audit (`alg/src/{vqe,skqd}.c` @ `5bdd5fb`)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-23 · **Target:** Claude Opus Hitman `02_strike` (`5bdd5fb`)
**Verdict:** **FAIL.** 6 blocking defects (+ `V3`/`V3b` medium items + Honesty Rule #2 test-control note) — **`33 checks, 13 failures, 0 leaks`** identically on Air (clang 15, UBSan), `laptop-01` (GCC 11.4, ASan + UBSan + LSan), and `laptop-02` (Clang, ASan + UBSan).

## 1. Cross-Host Empirical Results

| Host / Toolchain | Striker Suite (`test-vqe-skqd` / `-asan`) | Polemos Probe (`alg/tests/test_polemos_vqe_skqd.c`) |
|---|---|---|
| MacBook Air (clang 15, UBSan) | PASS (`68` checks, 0 fail) | **`33 checks, 13 failures`** |
| `laptop-01` (GCC 11.4, ASan + UBSan + LSan) | PASS (`68` checks, 0 fail) | **`33 checks, 13 failures, 0 leaks`** |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`68` checks, 0 fail) | **`33 checks, 13 failures, 0 leaks`** |
| `alice3` | *(SSH gateway timed out)* | pending future HPC sweep |

### Striker Verification Highlights
- `skqd 8Q`: `err = -9.548e-15.. -1.288e-14 Ha` (`<= 0.1 mHa`), `resid <= 1.31e-14`.
- `skqd 12Q t-V` (sector `924`, `|S| = 438`): `err = 1.853e-04 Ha` (`<= 1.0 mHa`), `10,200x` below equal-`|S|` random control. *(Note: Honesty Rule #2 asks to include `b_ref` in the random control — verified via Python Lanczos to stay `~8,340x` margin.)*
- `skqd chiral X0Y1 - Y0X1`: `-2.000000000000000`, `resid = 3.14e-16`; complex-hopping `10Q` Lanczos `resid <= 5.94e-14`.
- `vqe 4Q`: trained `-5.751208` vs random best `-3.994402`; QWC `603` circuits vs per-term `2,613` circuits.

## 2. Exact Blocking Defects (`alg/src/vqe.c`, `alg/src/skqd.c` @ `5bdd5fb`)

1. **`S1` (`alg/src/skqd.c:186`) — Scale-breaking Lanczos breakdown (`+ 1.0` floor):**
   `if (k + 1 == m || !(b > 1e-12 * (fabs(a) + 1.0))) break;` exits on `k = 0` for any `||H|| <= 1e-12` (`H = -1e-13 * sum Z_q` returns random `<q_0|H|q_0>` with `HYQ_OK, converged = 1`). Fix: scale tolerance relative to `fmax(fabs(a), w0_norm)` with no `+ 1.0`.
2. **`S3 / S3b / S3c` (`alg/src/skqd.c:230-233, 240`) — Missing `HYQ_COUNTS` validation:**
   `sk_feed` silently accepts `counts == NULL`, `nkeys == 0` (under `shots > 0`), `sum(counts) != shots_per_step`, and skips out-of-range keys `b >= (1ULL << nq)` instead of returning `HYQ_E_BACKEND`.
3. **`V1 / V2 / V2b` (`alg/src/vqe.c:160-168`) — `var == NULL` acceptance & `E[p]`/`V[p]` sum overflow:**
   Silently treats `r->var == NULL` as `0.0` under `shots_per_group > 0`, and passes `+Inf` sums (`1e308 + 1e308`) into `opt->tell` returning `HYQ_OK` with `values[0]/error = +Inf`. Fix: reject `!r->var` and `!isfinite(e) || !isfinite(v)` with `HYQ_E_NUMERIC` before `opt->tell`.
4. **`S5` (`alg/src/skqd.c:268`, `alg/src/vqe.c:198`) — `error(NULL)` NULL pointer dereference:**
   Guard `if (!s) return "hyq_skqd: NULL handle";` / `"hyq_vqe: NULL handle"`.
5. **`S2 / S2b` (`alg/src/skqd.c:60-61, 113, 128-132`) — Unscaled square-norms (`(void)sc;`):**
   `sk_jacobi_min` exits on sweep 0 at `||H|| >= 1.34e154` (`off = tot = +Inf`), and `sk_full_resid` discards `sc`, overflowing at `1e160` and underflowing to `0.0` at `1e-200`. Scale both by `sc` / max `|R_ij|`.
6. **`S4` (`alg/src/skqd.c:343`) — Unchecked `2.0 * tau * t->coeff` overflow:**
   Emits `HYQ_PAULI_ROT` with `a[0].shift = +Inf` for `dt = 1e308, coeff = 10.0`. Reject `!isfinite(o->a[0].shift)` in `hyq_skqd_new`.

## 3. Medium / Coverage Notes
- **`V3 / V3b` (`alg/src/vqe.c:120-128`):** `opt->best` returning `< 0` when `has_best == 1` is swallowed, and `NaN`/`Inf` in `th_best` is unchecked before `VE_FINAL`.
- **`alg/tests/test_vqe_skqd.c:407-413`:** Include `b_ref` in the 12Q equal-`|S|` random control (Honesty Rule #2; verified `~8,340x` margin remains).
- **Probe note:** `test_vqe_single_y_and_layouts` updated post-run to set `c.nparams = 1, mopt_init(&m, 1, 2)` and assert `sp.nitems == 4 && sp.ptr_same_01 == 1 && sp.pt[2] == sp.pt[3] && sp.pt[0] != sp.pt[2]`.
- **Clean areas:** `opt` borrow, `Y -> [SDG, H]` tail order, identity stripping, QWC contiguous grouping, Trap #20 `status < 0`, `2*tau*c_t` factor, odd-`Y` complex Hermitian math, empty-`S -> HYQ_E_NUMERIC`, zero banned domain words, zero memory leaks.

## 4. Re-Run Gate
Fix blockers #1–#6 (and `V3`/`V3b` + `b_ref` control) in `alg/src/{vqe,skqd}.c` and `alg/tests/test_vqe_skqd.c` (do not touch `include/hyq/*.h` or `vqls.c`). Re-run `alg/tests/test_polemos_vqe_skqd.c` (incl. `-DPOLEMOS_TEST_NULL_ERROR`) -> **`34 checks, 0 failures`** (and `make -C alg test-vqe-skqd` / `-asan` pass) on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).
