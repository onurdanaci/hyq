# `r015-cal-parser-noisy-gates` — Cold `03_polemos` Audit Report (`060e6e5`)

- **Audited Commit:** `060e6e5` (`4f22c0f..060e6e5`, strike by Claude Opus Hitman)
- **Auditor:** Carbon (High) `03_polemos` (`c413c589`) + Fleet Verification by `Helium Fleet Runner` (`748c075e`)
- **Verdict:** **`FAIL`** (`3 BLOCKER`, `3 MEDIUM`, `2 NON-BLOCKING`)

---

## 0. Three-Host Fleet Verification Baseline (`060e6e5`)

Clean `git archive 060e6e5` at `/tmp/hyq_r015_audit` (**zero** edits to frozen `HYQ_ABI = 3` headers or existing `core/`/`compile/`/`sim/`/`opt/`/`alg/` sources):

| Host | Toolchain / Sanitizers | `make test` / `asan` | `test_sim` | `test_cal` | `test-py` | `test_cal.py` | 133Q Heron Load (`< 50 ms`) |
|---|---|---|---|---|---|---|---|
| **Air** (local) | Apple Clang 15, UBSan | `pass` | `48,552/0` | `474/0` (UBSan `25.8 s`) | `149/0` | `54/0` | **`19.05 ms`** (UBSan `20.87 ms`) |
| **`laptop-01`** | GCC 11.4 + OpenMP, ASan+UBSan+LSan | `pass` | `48,552/0` | `474/0` (ASan `76.9 s`) | `149/0` | `54/0` | **`15.97 ms`** (ASan `21.30 ms`) |
| **`laptop-02`** | AppleClang 21, ASan+UBSan | `pass` | `48,552/0` | `474/0` (ASan `59.9 s`) | `149/0` | `54/0` | **`14.15 ms`** (ASan `16.19 ms`) |

- Parity across 36 configs × 3 engines: worst table `4.22e-15–5.33e-15`, superop `4.44e-16`, `DIRECT_PTM` plug-in `7.11e-15–8.55e-15`; Python `ourense CLIP_AER` `SWAP_CLASSIFIER` raw vs `DIRECT_PTM` `max |diff| = 0.000e+00`.
- `nm -gU build/libhyq.dylib | grep -i cal` exports exclusively the 19 `hyq_cal_*` ABI symbols; `check_boundaries.py`: `pass`; `links.py`: `0 broken`.
- Physics (`cal_math.c` Traps #6, #24, #25, #33 `min_eig_herm` real-symmetric `2n x 2n` embedding) and Python Trap #38 borrow-counting (`CalBundle` + `CalHardware`) both pass cleanly.

---

## 1. Findings Summary

| ID | Severity | Location | Summary |
|---|---|---|---|
| **BLOCKER-01** | `BLOCKER` | `cal/src/cal_parse.c:236-241`, `cal/src/cal_cache.c:191` | `(double)INT64_MAX` rounds up to `2^63` (`0x1p63`), causing ISO C99 §6.3.1.4 `float-cast-overflow` **UBSan crash** in `hyq_cal_load_cache()` on hostile `manifest.json` (`"binary_bytes": 9223372036854775808`), plus 53-bit integer aliasing above `2^53`. |
| **BLOCKER-02** | `BLOCKER` | `cal/src/cal_cache.c:124` | Unsequenced `if (ferror(f) \| (fclose(f) != 0))` in `hyq_cal_save_cache()`: bitwise `\|` has no sequence point, so evaluating `fclose(f)` before `ferror(f)` is a heap **Use-After-Free UB** on `FILE *f` (ISO C99 §6.5.12, §7.19.3p4). |
| **BLOCKER-03** | `BLOCKER` | `cal/src/cal_math.c:618,624`, `cal/src/cal_cache.c:234,240` | Under `HYQ_NOISE_DIRECT_PTM`, `hyq_cal_from_hardware` accepts `eps1 == 1.0` / `eps2 == 1.0`, producing a bundle that **fails `save_cache -> load_cache` round-trip** (`< 1` check in `cal_cache.c`) AND **fails `hyq_compiler_new(hyq_cal_hardware(b))`** (`bad_err` `< 1.0` in `hyq_compile.c:1420`). |
| **MEDIUM-01** | `MEDIUM` | `cal/src/cal_math.c:250,389-393`, `cal/src/cal_cache.c:173`, `py/hyq/cal.py:74` | Undocumented `fold <= 1000001` cap (contradicting `cal.h:35` `odd integers >= 1`) paired with an `O(f)` linear loop in `fold_product()` (`2.4e9` `16x16` multiplies on 133Q Heron at `f = 1000001`) instead of `O(log f)` binary exponentiation. |
| **MEDIUM-02** | `MEDIUM` | `cal/src/cal_parse.c:587-596, 679-692, 730, 749-753, 807-808` | Real-world IBM Heron & Dashboard CSV gaps: `parse_target` / `parse_ibm_props` fail on fractional `rzz` (`"error": null`) / `rx` even when `cz` / `sx` calibrated the entity; `parse_ibm_props` rejects ignored 0Q/`>=3`Q gates; CSV `parse_pair_cell` rejects space after `':'` (`"0_1: 0.004"`); `classify` misses `"Frequency (Hz)"` (`1e-9`) / `(kHz)` (`1e-6`) and `(ms)`/`(s)` gate durations. |
| **MEDIUM-03** | `MEDIUM` | `py/hyq/cal.py:67-75, 216, 219, 228, 231` | `int(twirled)` pre-coercion bypasses `_abi.check_int` (accepting `bool`, truncating `float`, coercing `str`); `_options()` silently accepts and ignores `nfolds=...` kwarg. |
| **NON-BLOCKING-01** | `NON-BLOCKING` | `cal/src/cal_cache.c:223-248` | Deviation `D-1` (16-double checksummed metadata block) is sound; consider also checking `ptm_ok` on `n1`/`n2u` and `(!direct => has_eps1 && has_eps2)` during `load_cache`. |
| **NON-BLOCKING-02** | `NON-BLOCKING` | `sim/src/hyq_sim.cpp:522` | Pre-existing `sim` Finding `F-1` (`pair_index` resolves `(1,0)` to reversed `(0,1)` edge first on asymmetric bidirectional pairs) confirmed and rightly left untouched under the `r015` `sim/` freeze. |

---

## 2. Detailed Fixes Required (Re-Strike #1 Gate)

### `BLOCKER-01` — `jint()` `float-cast-overflow` UB (`cal_parse.c:236-241`, `cal_cache.c:191`)
- `(double)INT64_MAX == 0x1p63 == 2^63`, so `strtod("9223372036854775808")` passes `<= (double)INT64_MAX` and aborts UBSan on `(int64_t)(0x1p63)`.
- **Fix:** Store/parse exact `int64_t` values (`strtoll` + `errno == ERANGE` guard) on `is_int` JSON nodes, OR clamp `double`-backed `jint()` to `[-(1LL << 53), (1LL << 53)]` (with `num < 9223372036854775808.0` guard) and pass `hi = (int64_t)1 << 50` for `"binary_bytes"`. Add a hostile `manifest.json` (`"binary_bytes": 9223372036854775808`) test to `test_cal.c`.

### `BLOCKER-02` — Unsequenced `ferror(f) | (fclose(f) != 0)` (`cal_cache.c:124`)
- **Fix:**
  ```c
  {
      const int ferr = ferror(f);
      if (fclose(f) != 0 || ferr) { remove(tm); remove(tb); cal_err(err, cap, "HYQ_E_ARG: write failed on %s", tm); return HYQ_E_ARG; }
  }
  ```

### `BLOCKER-03` — `eps1 == 1.0` / `eps2 == 1.0` under `HYQ_NOISE_DIRECT_PTM` (`cal_math.c:618,624`)
- **Fix:** Enforce `!(hw->eps1[q] >= 0.0 && hw->eps1[q] < 1.0)` and `!(hw->eps2[e] >= 0.0 && hw->eps2[e] < 1.0)` in `hyq_cal_from_hardware()` with `HYQ_E_CALIBRATION` so `cal_math.c`, `cal_cache.c`, and `hyq_compiler_new` share the exact `[0, 1)` invariant.

### `MEDIUM-01` — `O(log f)` `fold_product()` (`cal_math.c`, `cal_cache.c`, `py/hyq/cal.py`)
- Replace linear loop with binary exponentiation by squaring for `(Gd * G)^((f-1)/2)` followed by left-multiplying `G`, and lift the undocumented `1000001` fold cap to `INT32_MAX`.

### `MEDIUM-02` — Real-World Heron (`rzz`/`rx`) & CSV Gaps (`cal_parse.c`)
- `parse_target` `pass == 2`: check `if (hwb_find(&h, qq[0], qq[1]) >= 0) continue;` *before* requiring numeric `"error"` on `"rzz"`.
- `parse_ibm_props`: check `gate_bit()` *before* `nql < 1 || nql > 2`, and skip missing `"gate_error"` on unused `"rx"` / already-calibrated `"rzz"`.
- CSV: trim leading spaces after `':'` in `parse_pair_cell`; add `"Hz"` (`1e-9`) / `"kHz"` (`1e-6`) to frequency `classify` and `(ms)`/`(s)` to `C_DUR1`/`C_DUR2`.

### `MEDIUM-03` — Python `twirled` & `nfolds` Validation (`py/hyq/cal.py`)
- Pass `twirled` raw (remove `int(twirled)`) so `_abi.check_int` rejects `bool`, `float`, and `str`.
- Reject `"nfolds"` (and `"folds"` if passed unexpectedly) in `_options()` with `TypeError`.

---

## 3. Re-Strike #1 Pass Gate
Fix `BLOCKER-01`–`03` and `MEDIUM-01`–`03` strictly within `r015`'s allowed scope (zero edits to frozen `HYQ_ABI = 3` headers or existing `core/`/`compile/`/`sim/`/`opt/`/`alg/` sources). Add regression tests for:
- hostile `manifest.json` with `"binary_bytes": 9223372036854775808` (must reject cleanly under UBSan),
- `eps1 == 1.0` / `eps2 == 1.0` under `DIRECT_PTM` (must reject cleanly),
- large odd fold (e.g., `f = 1000001` or `2000001`) completing instantly via `O(log f)` squaring,
- Heron `Target` / `backend_properties` with fractional `rzz` (`"error": null`) and 0Q/`>=3`Q ignored gates, plus CSV `"0_1: 0.004"` and `"Frequency (Hz)"`,
- Python `twirled=True / 1.9 / "1"` and `nfolds=1` raising `TypeError`/`ValueError`.

Verify all suites (`make test`, `make -C sim test`, `make -C cal test` + UBSan/ASan+LSan, `make test-py`, `py/tests/test_cal.py`, 133Q load `< 50 ms`) across Air, `laptop-01`, and `laptop-02`.

---

## 4. Candidate Traps for `_shared/traps.md` (`04_aufhebung`)
- **Candidate Trap #46:** `(double)INT64_MAX` rounding up to `2^63` (`float-cast-overflow` UBSan crash) & unsequenced `ferror(f) | (fclose(f) != 0)` heap UAF.
- **Candidate Trap #47:** `ctypes` `int(x)` pre-coercion defeating `bool`/`float`/`str` guards & IBM Heron `Target` `rzz` `"error": null` alongside calibrated `cz`.
