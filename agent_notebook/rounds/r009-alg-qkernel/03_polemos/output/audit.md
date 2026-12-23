# r009 · `03_polemos` Cold Cross-Vendor Audit (`alg/src/qkernel.c` @ `9b84be1`)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-23 · **Target:** Claude Opus Hitman `02_strike` (`9b84be1`)
**Verdict:** **FAIL.** **5 `BLOCKER` + 3 `MEDIUM` + 2 `NON-BLOCKING` defects** — **real UBSan crash** (`qkernel.c:559:65: signed integer overflow: 2147483647 + 2`) on **all 3 hosts**, plus uninitialized heap read `s->K[0]` (`-1.83255e-06` on `laptop-02`, `0.0` on Air), Trap #30 `KRR` RMSE overflow/underflow, `SMO` `C` underflow & `qc <= 0` stall, `qk_ridge` rank/regularization bugs, Trap #32 `fmax(NaN)` swallow, corrupt `r->var[0]` masking, and `hyq_circuit.id` reuse collision.

## 1. Cross-Host Empirical Results (`9b84be1`)

| Host / Toolchain | Striker Suite (`test-qkernel` / `-asan`) | Polemos Probe (`alg/tests/test_polemos_qkernel.c`) |
|---|---|---|
| MacBook Air (clang 15, UBSan) | PASS (`161/0`) | **UBSan ABORT at `qkernel.c:559:65`** (`-O1` no-abort: **`33 hold, 13 broken`**) |
| `laptop-01` (GCC 11.4, ASan + UBSan + LSan) | PASS (`161/0`, 0 leaks) | **UBSan ABORT at `qkernel.c:559:65`** |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`161/0`, 0 leaks) | **UBSan ABORT at `qkernel.c:559:65`** (plus `K[0] = -1.83255e-06` garbage!) |

## 2. Exact Defects (`alg/src/qkernel.c` @ `9b84be1`)

1. **`[BLOCKER-1]` Uninitialized heap read `s->K[0]` when `nsamples == 1` (`qkernel.c:406, 478, 641, 644-645, 688`):**
   - `s->K` is allocated with `malloc` (`qkernel.c:641`); when `N == 1`, `s->nitems == 0` skips `qk_feed`, where `s->K[i*N+i] = 1.0` is written.
   - Observed: Air `GRAM K[0] = 0`, `KRR pred = 0, err = 2`; `laptop-02` `GRAM K[0] = -1.83255e-06`, `KRR pred = -3.66511e-06, err = 2` (expected `K[0] = 1.0`, `KRR pred = 1.0, err = 1.0`).
   - **Fix:** Initialize `s->K[i * N + i] = 1.0` (or `calloc` + set diagonal) in `hyq_qkernel_new`.

2. **`[BLOCKER-2]` Real UBSan crash — signed `int32_t` overflow UB in `qk_adjoint` (`qkernel.c:556-559` vs `:610`):**
   - `hyq_qkernel_new` validates `a < qk_nang(o->gate)` (`:610`), while `qk_adjoint` loops `for (a = 0; a < 3; ++a) if (o.a[a].param >= 0) o.a[a].param += nf;`.
   - Observed: `runtime error: signed integer overflow: 2147483647 + 2 cannot be represented in type 'int32_t'` on Air, `laptop-01`, and `laptop-02`, wrapping to `-2147483647`.
   - **Fix:** Loop strictly `a < qk_nang(o.gate)` in `qk_adjoint`.

3. **`[BLOCKER-3]` Trap #30 — unscaled `KRR` train RMSE & `alpha * vk` in `qk_ridge` (`qkernel.c:313, 434, 440`):**
   - `y = {1e200, -1e200}` fails with `HYQ_E_NUMERIC` (`rc = -3`) from `(f - y)^2` overflow; `y = {1e-200, -1e-200}` underflows RMSE to `0.0` (expected `~5e-201`).
   - In `qk_ridge`, `beta = -1.0 / (alpha * vk)` underflows to `-0.0` (`NaN`) when `0 < mx <= 1e-163`.
   - **Fix:** Scale residual sum-of-squares by `max |f - y|` and normalize Householder column by `mx` before forming `alpha * vk`.

4. **`[BLOCKER-4]` Dual SMO `C = 1 / (2 * reg_lambda)` overflow/underflow & `qc <= 0` stall (`qkernel.c:356, 366, 378-389, 424, 522, 590`):**
   - `reg_lambda = 1e308`: `2.0 * 1e308 -> +Inf -> C = 0.0` (`margins = (0, 0), err = 1.0`). Use `0.5 / reg_lambda` and reject/handle `reg_lambda <= 2.78e-309` (`C = +Inf`).
   - `reg_lambda = 1e-20`: coincident opposite-class pair (`qc = 0`) hits `tau = 1e-12` step-cap stall, exiting unconverged with `f(x3) = -0.0602587` (expected `+1.0`) and `converged = 1`! Step directly to the box endpoint when `qc <= 0`, and report real convergence status.

5. **`[BLOCKER-5]` `qk_ridge` loses `reg_lambda <= 1.11e-16` & lacks QR rank check (`qkernel.c:287, 304, 308, 333`):**
   - Duplicate-row `KRR` (`lam = 1e-19`) fails with `rc = -3` instead of `pred = 1.5`.
   - 1Q rank-4 Bloch `M = 5` `KRR` (`lam = 1e-19`) blows up to `pred = -4.42727` (vs limit `-0.984657`).
   - **Fix:** Add relative QR rank/pivot check (Trap #26) or solve via normalized eigendecomposition of `K_tr` (`1 / (lam_i + reg_lambda)`), avoiding `1.0 + lam == 1.0` erasure!

6. **`[MEDIUM-1]` Trap #32 — `NaN`-swallowing via `fmax` in `qk_seig` / `qk_psd` / `qk_finish` (`qkernel.c:241-244, 268-271, 420`).**
   - Check `isfinite` before `fmax` on `mx`, `lmin`, and `s->err = fmax(0.0, -lmin)`.

7. **`[MEDIUM-2]` Trap #31 — `HELSTROM` masks corrupt `r->var[0]` (`qkernel.c:504-508`):**
   - Observed: `r->var[0] = NAN`, `-0.25`, and `inf` all returned `rc = 0` (`HYQ_DONE`) instead of `HYQ_E_NUMERIC` (`< 0`). Reject non-finite or `< 0` `r->var[0]` whenever `r->var != NULL`.

8. **`[MEDIUM-3]` `hyq_circuit.id` reuse collision (`qkernel.c:633-634, 706, 708`):**
   - Observed: distinct circuits across `new -> destroy -> new` on reused LIFO heap pointer `s` emitted identical `hyq_circuit.id`. Mix a hash of circuit ops / `(X, y, w)` and clamp non-zero.

## 3. Non-Blocking Notes & Verified Holds
- `qkernel.c:460-469`: check strictly ascending/unique `keys` in `HYQ_COUNTS`.
- `test_qkernel.c:181`: disclosed `sign(RBF/linear KRR)` baseline; add edge-case tests (`N=1`, `M=1,5`, interior `w_m=0`, 3-param `U3`, unused `a[]`, extreme `reg_lambda`/`y`).
- **Clean holds (33 checks):** all 18 gate adjoints (`SX`, `PRX`, 3-param `U3`, `ECR`, `RZZ`, 3Q `PAULI_ROT`), `PROJECTED` 3-tail layout & `gamma=1e300`, Blank et al. `SWAP_CLASSIFIER` (`M=1,2,3,5`, `n_c=1,2`, interior `w_m=0`, `13Q`, `16Q`/`17Q` cap), exact `n_train`-length `y_optional` ASan safety, Trap #20, `error(NULL)`, `destroy(NULL)`, zero banned words, zero forbidden includes.

## 4. Re-Run Gate
Fix blockers #1–#5 and mediums #1–#3 in `alg/src/qkernel.c` (do not touch `include/hyq/*.h` or other algorithms). Re-run `make -C alg test-qkernel` / `-asan` (`161/0`) AND `alg/tests/test_polemos_qkernel.c` -> **`46 hold, 0 broken`** (0 UBSan/ASan/leaks) across Air, `laptop-01`, and `laptop-02`.
