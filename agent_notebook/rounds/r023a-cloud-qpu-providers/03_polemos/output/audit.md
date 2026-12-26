# Polemos `RE-AUDIT #2` — `r023a-cloud-qpu-providers` (`c725e30` / `c0bc6f5`)
**Auditor:** `Gemini Carbon (High)` (`3d0c4a68`, read-only against repo)
**Verdict:** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING`)

## Complete Resolution Summary (`Audit #1` + `RE-AUDIT #1` -> `c725e30`)
- **`BLOCKER-1..5` & `MEDIUM-1..3` (`c0bc799`):** All `8/8` verified resolved in `RE-AUDIT #1`.
- **`BLOCKER-NEW-1` (`_tools/fetch_ibm_cal.py:404,414,420`):** `freq_ghz` emitted only when `all(_pos(Q[q]["freq"]) for q in sub)`; zero gate durations fall back to `0.08`/`0.036` us defaults. Live Qiskit **`FakeTorino`** (`target` and `properties` schemas) passes `verify_cal_cp.py` (`0` issues), `CalBundle.from_file` (`cp_clipped_count=0`), `Compiler`, and `NoisySim(..., cp_policy=HYQ_CP_STRICT)`. **RESOLVED**
- **`NB-NEW-1` (`py/hyq/providers/base.py:484`):** `layout = None if layout is None else tuple(layout)` materializes generators once before `options_sha256` and `_Planner`. **RESOLVED**

## Verified Suites & Hygiene (`HYQ_ABI == 3` untouched)
- Air `py3.12` (Qiskit `1.2.4` / `qiskit-ibm-runtime 0.33.2`): `627/0` (`2.14 s`).
- Air `py3.9.6` (stdlib-only): `629/0` (`1.63 s`).
- `laptop-01` & `laptop-02` (`c0bc6f5`): `629/0` plain + `629/0` ASan+UBSan on both hosts (`34/34` mutants killed).
- `check_boundaries.py`: `pass`; `links.py`: `1355 files, 2590 links, 0 broken`; banned words: `0` hits.
