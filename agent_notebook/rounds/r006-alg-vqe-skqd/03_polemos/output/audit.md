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
