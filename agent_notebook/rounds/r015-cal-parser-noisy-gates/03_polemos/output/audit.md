# `r015-cal-parser-noisy-gates` — `03_polemos` **RE-AUDIT #1** Report (`4a75aef`)

- **Audited Re-Strike Commit:** `4a75aef` (`5c47a62..4a75aef`, Re-Strike #1 by Claude Opus Hitman)
- **Full Round Span:** `4f22c0f..4a75aef` (`cal/` + `include/hyq/cal.h` + `py/` + root build files)
- **Auditor:** Carbon (High) `03_polemos` (`c413c589`) + Fleet Verification by `Helium Fleet Runner` (`748c075e`)
- **Verdict:** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, all 6 prior findings closed with regression tests & zero regressions)

---

## 0. Three-Host Fleet Verification Matrix (`4a75aef`)

Clean `git archive 4a75aef` at `/tmp/hyq_r015_restrike1`:

| Host | Toolchain / Sanitizers | `make test` | `test_cal` | `test-py` | `test_cal.py` | 133Q Heron Load (`< 50 ms`) | `folds {1, 2147483647}` |
|---|---|---|---|---|---|---|---|
| **Air** (local) | Apple Clang 15, UBSan | `pass` | `517/0` (UBSan `25.3 s`) | `149/0` | `67/0` | **`17.72 ms`** (UBSan `19.38 ms`) | **`1.7 ms`** (UBSan `11.2 ms`) |
| **`laptop-01`** | GCC 11.4 + OpenMP, ASan+UBSan+LSan | — | `517/0` (ASan `78.4 s`) | `149/0` | `67/0` | **`16.04 ms`** (ASan `21.68 ms`) | **`3.9 ms`** (ASan `24.0 ms`) |
| **`laptop-02`** | AppleClang 21, ASan+UBSan | — | `517/0` (ASan `59.4 s`) | `149/0` | `67/0` | **`14.13 ms`** (ASan `16.19 ms`) | **`1.4 ms`** (ASan `6.1 ms`) |

- Parity across 36 configs × 3 engines: worst table **`<= 5.33e-15`**, superop **`4.44e-16`**, `DIRECT_PTM` plug-in **`<= 8.55e-15`**, large-fold `G^f` **`<= 8.88e-15`**; Python `ourense CLIP_AER` `SWAP_CLASSIFIER` `max |diff| = 0.000e+00`.
- Zero edits to frozen `HYQ_ABI = 3` headers (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) or existing `core/`/`compile/`/`sim/`/`opt/`/`alg/`/`py/hyq/_abi.py`.

---

## 1. Item-by-Item Closure Verification (`5c47a62..4a75aef`)

| Finding | Status | Verification (`path:line`) |
|---|---|---|
| **`BLOCKER-01`** (`jint()` `float-cast-overflow` UB) | **CLOSED** | `cal/src/cal_parse.c:280-293`: guards `\|x\| <= 2^53` before `(int64_t)x`, checks `[lo, hi]` in `int64_t`; regression-tested for `+-2^63`, `2^63-1`, `2^64`, `2^53+1`, `1e400` under UBSan (`cal/tests/test_cal.c:1070-1084, 1154-1168`). |
| **`BLOCKER-02`** (unsequenced `ferror(f) \| fclose(f)` UAF) | **CLOSED** | `cal/src/cal_cache.c:111-115`: `ferr = ferror(f); cerr = fclose(f) != 0; if (ferr \|\| cerr) ...` sequenced strictly across statements. |
| **`BLOCKER-03`** (`eps1`/`eps2 == 1.0` under `DIRECT_PTM`) | **CLOSED** | `cal/src/cal_math.c:471, 629, 635`: `in01h(x)` enforces `[0, 1)` across all `noise_order` modes, matching `cal_cache.c` and `hyq_compile.c:1420`. |
| **`MEDIUM-01`** (`O(f)` `fold_product()` & `1000001` cap) | **CLOSED** | `cal/src/cal_math.c:271, 387-400`, `cal_cache.c:167`, `py/hyq/cal.py:77`: overflow-free binary exponentiation `k = (uint32_t)(f - 1) / 2u` up to `INT32_MAX` (`1.4–3.9 ms` optimized). |
| **`MEDIUM-02`** (IBM Heron `rzz`/`rx`/0Q/3Q & CSV `: `/Hz/kHz/ms/s) | **CLOSED** | `cal/src/cal_parse.c:588-645, 703-736, 768-808, 863-868`: `gate_bit < 0` before arity, deferred `pend[]` for error-less `rzz`, `Target` `hwb_find` before `!jnum(error)`, CSV space/tab trim after `':'`, `(khz)`/`(hz)` and `dur_scale()`. |
| **`MEDIUM-03`** (`py/hyq/cal.py` `int(twirled)` & `nfolds=`) | **CLOSED** | `py/hyq/cal.py:69-71, 221, 224, 233, 236`: rejects `nfolds`/`folds` kwargs with `TypeError`, passes raw `twirled` into `_abi.check_int` (`py/tests/test_cal.py:108-125`). |
| **`NON-BLOCKING-01`** (`load_cache` `has_eps1/2`) | **RESOLVED** | `cal/src/cal_cache.c:176` enforces `DIRECT_PTM \|\| (he1 == 1 && he2 == 1)`. |

---

## 2. Prior Cold Audit History (`060e6e5` — `FAIL`, resolved in `4a75aef`)

Initial audit on `060e6e5` identified `BLOCKER-01..03` and `MEDIUM-01..03`; all 6 findings are closed in `4a75aef`. Pre-existing `sim/` Finding `F-1` (`pair_index` reversed-edge precedence on asymmetric bidirectional pairs) remains documented as non-blocking outside `r015`'s `sim/` freeze.
