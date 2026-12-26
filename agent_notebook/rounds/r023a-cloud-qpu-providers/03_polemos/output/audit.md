# Polemos `RE-AUDIT #1` — `r023a-cloud-qpu-providers` (`c0bc799` / `7b3ec3e` / `7fffe35`)
**Auditor:** `Gemini Carbon (High)` (`3d0c4a68`, read-only against repo)
**Verdict:** **`FAIL`** (`1 BLOCKER` unmasked on real Qiskit `FakeTorino`, `0 MEDIUM`, `1 NON-BLOCKING`)

## Prior Audit #1 Resolution (`8 / 8` Verified Fixed)
- **`BLOCKER-1` (`_tools/fetch_ibm_cal.py:157-180,215,255,409,513`):** **FIXED** (`FakeTorino`/`FakeBrisbane`/`FakeSherbrooke`/`FakeKyiv` emit 20-byte UTC timestamps, `raw_props.json` uses `default=str`).
- **`BLOCKER-2` (`_tools/fetch_ibm_cal.py:269-316,362-393`):** **FIXED** (`FakeSherbrooke` excludes `q7`/`q67` and passes `Compiler`+`NoisySim`; component-split & all-faulty edge cases verified).
- **`BLOCKER-3` (`py/hyq/providers/base.py:673-702`):** **FIXED** (`build_request` strict ints, exact-length finite `theta`, parameter-free `tail`).
- **`BLOCKER-4` (`py/hyq/providers/base.py:619-639,787,803`):** **FIXED** (120-seed MC: `20/20` `rms_z = 0.953`, unequal `23/7` `rms_z = 1.038`).
- **`BLOCKER-5` (`base.py:561-565`, `ionq.py:92-95`, `ibm_runtime.py:70-89,121-132`):** **FIXED** (cross-process IonQ `POST == 1`, unpatched `IbmRuntimeAdapter(backend=FakeManilaV2())` end-to-end).
- **`MEDIUM-1` (`manifest.py`):** **FIXED**.
- **`MEDIUM-2` (`base.py`, `ionq.py`, `ibm_runtime.py`, `braket.py`, `iqm.py`):** **FIXED**.
- **`MEDIUM-3` (`translate.py:354-355,480`):** **FIXED** (`2000 x ry(9e-13)` error `2.22e-16` `prx_cz`, `4.98e-13` `gpi_ms`, `1.98e-13` `rx_rz_cz`).
- **Suites:** Air `py3.12` `616/0`, Air `py3.9.6` `618/0`, `laptop-02` `7fffe35` `618/0` + ASan `618/0`, `check_boundaries.py` `pass`, `links.py` `0 broken`, `0` frozen-ABI edits.

## Remaining `BLOCKER`

### `[BLOCKER-NEW-1]` `_tools/fetch_ibm_cal.py:414` — IBM Heron redacted `frequency = 0` emits `"freq_ghz": [0.0, ..., 0.0]`, breaking `CalBundle.from_file`, `Compiler`, and `NoisySim` on default `--device ibm_torino` (`FakeTorino`)
- Once `BLOCKER-1` allowed `Hardware(hw)` to load `FakeTorino`, `"freq_ghz": [0.0, ..., 0.0]` fails both `CalBundle.from_file` (`HYQ_E_CALIBRATION: Q0 freq_ghz invalid; ...; Q13 freq_ghz invalid`) and `Compiler(Hardware(hw))` (`HYQ_E_ARG: hyq_compiler_new returned NULL`).
- Deleting `"freq_ghz"` when not strictly positive immediately passes `CalBundle.from_file` (`cp_clipped=0`), `Compiler`, and `NoisySim(..., cp_policy=HYQ_CP_STRICT)`.
- **1-Line Fix:** Change `_tools/fetch_ibm_cal.py:414` from `Q[q]["freq"] is not None` to `_pos(Q[q]["freq"])` (and defensively use `_pos(length)` / `_pos(q1[q][2])` on `:404` and `:420`). Add a `FakeTorino` / redacted `freq=0` regression test in `py/tests/test_providers.py`.

## `NON-BLOCKING`
- **`[NON-BLOCKING-NEW-1]` `py/hyq/providers/base.py:484-489`:** Materialize `layout = None if layout is None else tuple(layout)` once before `:484` so passing a generator `layout` to `CloudQpuAdapter.__init__` does not exhaust it inside `options_sha256`.
