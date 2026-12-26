# Polemos `RE-AUDIT #1` — `r023c-alg-qng-adapt` (`69ed62c` / `7b3ec3e` / `7fffe35`)
**Auditor:** `Gemini Carbon (High)` (`31c23ede`, read-only against repo; probes in `/tmp/polemos_r023c/`)
**Verdict:** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING`)

## Resolution Matrix (`6/6` Resolved & Re-Executed Under Strict UBSan)
- **`BLOCKER-01` (`alg/src/qng_varqite.c:246,383-395,548`):** `qn_build` allocates `>= 1` dummy slot; `qn_feed` binds `qn_no_result` for empty replies (`0` UBSan errors on `U==0, H=2.5*I`, exact `E=2.5`). **RESOLVED**
- **`BLOCKER-02` (`alg/src/shadow_adapt.c:294-303,316-319,325-328,466`):** Rejects `!isfinite(2.0*coeff)` on pool terms; `sa_req_finite` verifies bound angles on every item from `coll->next` and `inner->next` (`0` non-finite bound angles reaching backend across all 4 inner optimizers). **RESOLVED**
- **`BLOCKER-03` (`alg/src/qng_varqite.c:255-274`):** `qn_overlap_value` checks `nkeys > 0`, non-NULL arrays, bitmask `(keys[q] & ~km) == 0`, strict ascent, `counts[q] >= 1`, overflow-safe `tot == mshots` -> `HYQ_E_BACKEND` across all 12 fault scenarios (preserving negative item status `HYQ_E_CALIBRATION`). **RESOLVED**
- **`MEDIUM-01` (`alg/tests/test_adaptive.c:1012-1049`):** `test_restrike1()` scripted indefinite-metric test kills the `clip_psd` mutant (`24/24` mutants killed). **RESOLVED**
- **`NB-01` (`alg/src/qng_varqite.c:646`) & `NB-02` (`include/hyq/adaptive.h:120-128`):** `NAN` before first `feed()`, `realloc` lifetime documented. **RESOLVED**

## Verified Suites (`HYQ_ABI == 3` untouched)
- Air: `test_adaptive` `264/0`, `test_adaptive_ubsan` `264/0`, `py/tests/test_adaptive.py` `88/0`, Polemos probes `527/527`, `check_boundaries.py` `pass`, `links.py` `0 broken`.
- `laptop-01` (CUDA `sm_86` parity `4e-15`, ASan+UBSan+LSan + py-ASan) and `laptop-02` (`7fffe35`: Darwin C `264/0 x3`, Py `88/0`, ASan Py `88/0`): all **PASS**.
