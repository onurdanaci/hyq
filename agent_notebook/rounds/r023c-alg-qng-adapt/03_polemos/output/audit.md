# Polemos Cold Red-Team Audit — `r023c-alg-qng-adapt` (`aafb973` / `406959c` / `79bea4c` / `b16633e`)
**Auditor:** `Gemini Carbon (High)` (`31c23ede`, cold-context, read-only against repo)
**Verdict:** **`FAIL`** (`3 BLOCKER`, `1 MEDIUM`, `2 NON-BLOCKING`)

## Baseline Gate & Independent Verification
- Frozen headers & `py/hyq/_abi.py`: `0` bytes changed (`HYQ_ABI == 3`); `include/hyq/adaptive.h` includes only `core.h`, `opt.h`, `shadows.h`, `primitives.h`.
- 4-way build registration verified (`Makefile`, `alg/Makefile`, `CMakeLists.txt`, `alg/CMakeLists.txt`); all 9 public symbols exported in `build/libhyq.dylib`.
- `check_boundaries.py`: `pass`; `links.py`: `1285 files, 2526 links, 0 broken`.
- Air re-runs: `test_adaptive` `233/233`, `test_adaptive_ubsan` `233/233`, `py/tests/test_adaptive.py` `88/88`.
- Strong points verified: metric/gradient vs exact-tangent oracle `<= 1.096e-15`, dual-number AD on tied QAOA/Givens/UCCSD `<= 7.883e-15`, analytical `RY|0>, H=Z` `g_00=1/4` & `dtheta_VarQITE == 0.5*dtheta_QNG`, `g_00(RZ|0>)=0`, exhaustive 63-Pauli 3Q commutator `<= 8.882e-16`, `1` `HYQ_COUNTS` req/step across `pool_size={1,10,50}`, ASLR-invariant `hyq_owned_circuit.id` (`0x252b9e37db292786`), `ro_u/ro_d` bias cut `9.92x`, Python Trap `#38/#47` guards clean.

## `BLOCKER` Findings (Must Fix)

1. **`[BLOCKER-01]` `alg/src/qng_varqite.c:375-379, 390, 425, 537-539` — UBSan `SIGABRT` (`applying zero offset to null pointer`) when `U == 0` and `H = c_0 I`:**
   - When `ni == 0`, `s->items` stays `NULL`; `I += ne` (`NULL + 0`), `I - s->items`, and `R += ne` trigger `-fsanitize=pointer-overflow` `SIGABRT`.
   - **Fix:** Allocate at least 1 dummy `hyq_item` slot in `qn_build` (`cap_i = ni ? ni : 1`), and guard `if (ne) R += ne;` in `qn_feed`.

2. **`[BLOCKER-02]` `alg/src/shadow_adapt.c:284-289, 461` — Trap `#48` violation: unchecked `scale * theta` overflow inside inner `hyq_vqe` causes silent `NaN`-CDF `|11...1>` shot collapse with `HYQ_OK`:**
   - `hyq_shadow_adapt_new` checks `isfinite(coeff)` instead of `isfinite(2.0 * coeff)` on pool terms; `sa_next` forwards `*out` from frozen `hyq_vqe` without checking `hyq__ex_angles_finite`. With `H = -1e-5 * Z_0`, `pool[0] = 1.5e308 * Y_0`, `inner_rhobeg = 2.0`, `hyq_run` returns `HYQ_OK` (`0`) with `inf` bound angle and collapsed `var = 0.0`.
   - **Fix (in `alg/src/shadow_adapt.c` only):** Reject `!isfinite(2.0 * A->terms[t].coeff)` at construction; in `sa_next`, verify `hyq__ex_angles_finite` on every item in `*out` before returning `HYQ_NEED_DATA`, else return `HYQ_E_NUMERIC`.

3. **`[BLOCKER-03]` `alg/src/qng_varqite.c:246-267` — Trap `#19/#31` violation in `qn_overlap_value`:**
   - `mode == 1` (`ADJOINT`, `mshots > 0`): skips `(keys[q] >> nq) != 0` and `counts[q] == 0`, and returns `HYQ_E_NUMERIC` (`-3`) instead of `HYQ_E_BACKEND` (`-4`) on bad counts.
   - `mode == 2` (`DESTRUCTIVE_SWAP`, `mshots > 0`): skips `tot == mshots` and `counts[q] >= 1`, and propagates `HYQ_E_ARG` (`-1`) instead of `HYQ_E_BACKEND` (`-4`).
   - **Fix:** Validate every `HYQ_COUNTS` reply up front with `nbits = (s->mode == 2) ? 2 * s->nq : s->nq`, checking `nkeys > 0`, non-NULL arrays, `(keys[q] & ~km) == 0`, strictly ascending keys, `counts[q] >= 1`, overflow-safe `tot == s->mshots`, returning `HYQ_E_BACKEND` on any failure (and mapping `HYQ_E_ARG` from `hyq_prim_destructive_swap_parity` to `HYQ_E_BACKEND`).

## `MEDIUM` Finding

1. **`[MEDIUM-01]` `alg/src/qng_varqite.c:478` — Surviving `1/24` mutant (`clip_psd` untested):**
   - Implementation verified exact to `2.22e-16` on indefinite metric `[[0.10,0.20],[0.20,0.10]]`. Add the deterministic mock-backend `clip_psd=1` vs `0` test to `alg/tests/test_adaptive.c` (plus regression tests for `BLOCKER-01..03`) to hit `24/24`.

## `NON-BLOCKING` Notes & Deviations `D1`, `D2`
- `NON-BLOCKING-01`: `qn_report` (`qng_varqite.c:635-640`) returns `0.0` before first `feed()` (`!s->have_cur`); return `NAN` to match `hyq_vqe`.
- `NON-BLOCKING-02`: Clarify `include/hyq/adaptive.h:122` comment for `hyq_qng_trajectory` to `(borrowed, valid until next feed or destroy)` due to `realloc`.
- **Deviations `D1` & `D2`: BOTH ACCEPTED** (scientifically honest forward-Euler `O(dtau)` energy / `4.097e-6` infidelity disclosure and fair `9.14x` QNG vs tuned-GD circuit-cost comparison).
