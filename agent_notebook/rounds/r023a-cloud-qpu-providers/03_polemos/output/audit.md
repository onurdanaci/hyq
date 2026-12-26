# Polemos Red-Team Audit Report — `r023a-cloud-qpu-providers` (`f3c3e8e` / `88367bb` / `fcb0851`)
**Auditor:** `Gemini Carbon (High)` (`3d0c4a68`, cold-context, read-only against repo)
**Verdict:** **`FAIL`** (`5 BLOCKER`, `3 MEDIUM`, `3 NON-BLOCKING`)

## Baseline Hygiene & Re-Run Summary
- `git diff c49295b..fcb0851 -- include/ py/hyq/_abi.py`: empty (`HYQ_ABI == 3` frozen).
- `python3 -B _tools/check_boundaries.py`: `pass`; `python3 -B _tools/links.py`: `1285 files, 2526 links, 0 broken`; banned domain-word grep: `0` hits.
- Air re-runs: `py/tests/test_providers.py` -> `522/0` (`py3.12`, `qiskit-ibm-runtime 0.33.2` present) and `524/0` (`py3.9.6`, no cloud SDKs).
- Strong points verified: 120/120 4Q `HYQ_PAULI_ROT` unitary parity `7.824e-16`, `4x4` gate matrix parity `<= 2.22e-16`, IQM/IonQ/Braket non-trivial layout tomography parity `<= 6.55e-15`, real `FakeManilaV2` `SamplerV2`/`EstimatorV2`, SQLite WAL `SIGKILL` durability, atomic JSON `.tmp` recovery, `DriftingCompiler` Trap `#50` rejection, pre-flight budget refusal at `submit_count == 0`.

## `BLOCKER` Findings (Must Fix)

1. **`[BLOCKER-1]` `_tools/fetch_ibm_cal.py:191, 194-206, 349, 451` — 32-byte `calibration_timestamp` overflow & `datetime` JSON crash:**
   - `target_to_dict(target)` omits `"last_update_date"`; `build_hardware` (`:349`) emits 32-byte `isoformat()`, failing `Hardware` (`char[32]`, `<= 31` bytes).
   - `BackendProperties.to_dict()` contains raw `datetime.datetime` objects; `normalize_props` (`:191`) leaks them into `calibration_timestamp` and `json.dumps(raw_props, indent=2)` (`:451`) raises `TypeError`.
   - **Fix:** Add `_utc_timestamp_31(val=None) -> str` emitting 20-byte UTC `"%Y-%m-%dT%H:%M:%SZ"`; apply in `normalize_props`, `normalize_target`, and `build_hardware`; pass `default=str` to `json.dumps` at `:451`.

2. **`[BLOCKER-2]` `_tools/fetch_ibm_cal.py:242-282, 285-333` — `T2 > 2 * T1` qubits not excluded & isolated healthy-qubit crash:**
   - On real Qiskit 127Q `FakeSherbrooke`, `calibrated_tables` selects `q7` (`T1=50.725 us, T2=269.279 us = 5.31 * T1`), causing `verify_cal_cp.py` and `NoisySim` (all 3 CP policies) to fail.
   - Line `:332` sets `k = min(max_qubits, norm["n"] - len(bad_q))` instead of largest connected component `max_comp`, failing when healthy qubits are split across components (and misleading error at `:290` when `len(bad_q) == n`).
   - **Fix:** Exclude `err < 0`, `T2 > 2.0 * T1`, invalid `T2star`, and invalid `ro_u`/`ro_d`/`ro_u+ro_d >= 1.0` in `calibrated_tables`. Validate `max_qubits >= 1` first, compute `max_comp` over non-bad qubits in `good_edges`, raise `"no calibrated, non-faulty qubits exist"` when `max_comp == 0`, set `k = min(max_qubits, max_comp)`.

3. **`[BLOCKER-3]` `py/hyq/providers/base.py:291-297, 673-695` — C buffer over-read, `uint64` wraparound & `bool`/`float` coercion in `build_request` (Traps `#38` & `#47`):**
   - `build_request` skips `len(th) == nparams` check, so `_Planner._theta` reads past `tharr` in C memory.
   - `int(d["shots"])` / `int(d["fold"])` / `id=req_id` wrap `shots=-1` to `UINT64_MAX` and coerce `bool`/`float`.
   - **Fix:** Validate `req_id`, `kind`, `fold`, `shots`, `tail`, and `theta` (`backends._theta_values`) via `_abi.check_int` before building `HyqItem`/`HyqRequest`.

4. **`[BLOCKER-4]` `py/hyq/providers/base.py:620-629, 802` — Twirled `Estimator` zero-variance collapse & Trap `#8` fixed RNG in `MockCloudTransport`:**
   - `_aggregate` omits between-twirl variance $\tau^2$, returning `var=[0.0]` (`error=0.0`) when `j.shots == 1` (e.g., `shots=20, twirl_samples=20`).
   - `MockCloudTransport.submit` (`:802`) calls `eval_averages` with default `req_id=1`, causing all 20 twirl sub-jobs to draw the identical random number (`mean=[-1.0], var=[0.0]` on Bell `<Z0>=0.0`).
   - **Fix:** Pass `req_id = int.from_bytes(sha256(f"{job.fingerprint}:{self.seed}".encode()).digest()[:8], "big")` to `eval_averages` in `MockCloudTransport.submit`; add unbiased between-twirl ANOVA variance term `sw2 * tau2` in `_aggregate`.

5. **`[BLOCKER-5]` `py/hyq/providers/ionq.py:89, 97` & `ibm_runtime.py:73-74, 121` — Cross-process `IonQ` resume failure & dropped `IBM` token on `poll`:**
   - `IonQRestTransport._layouts` lives only in RAM; reopening `JobManifest` in Process 2 fails `poll()` with `HYQ_E_BACKEND` even though `CloudQpuAdapter._run_job` has `j.ir.layout` and `j.shots`.
   - `IbmRuntimeTransport.poll` (`:121`) calls bare `QiskitRuntimeService().job(job_id)`, dropping env tokens and local/fake `PrimitiveJob` handles.
   - **Fix:** Add `bind_job(job_id, layout, shots)` on `IonQRestTransport` and call it in `CloudQpuAdapter._run_job` (`base.py:562`) on resumed `"submitted"` jobs. Cache `self._service` (with env token) and `self._jobs[jid]` in `IbmRuntimeTransport`.

## `MEDIUM` Findings

1. **`[MEDIUM-1]` `py/hyq/providers/manifest.py:33-35, 92-112, 172-173, 199-218`:** Missing `NaN`/`Inf`/`bool` guards in `_d64`/`compute_item_fingerprint`/`mark_submitted`; `-0.0` vs `+0.0` and `default=str` ASLR leak in `options_sha256` (Trap `#49`); JSON `mark_submitted` mutates `self._rows` before `_flush_json()` validates; corrupt JSON missing `"jobs"` raises `KeyError` instead of `ValueError`.
2. **`[MEDIUM-2]` `py/hyq/providers/base.py:454-455, 610`, `ionq.py:30-43, 114-115`, `ibm_runtime.py:36-37`:** False `HYQ_FLAG_MITIGATED` stamp when `provider_options` mitigation keys are ignored (IonQ `debias`, Braket, IQM, SamplerV2-only IBM). Forward IonQ `error_mitigation` or raise `HYQ_E_UNSUPPORTED`.
3. **`[MEDIUM-3]` `py/hyq/providers/translate.py:354, 479, 500`:** `lower_native` default `tol=1e-12` drops small coherent rotations (`2000 x ry(9e-13)` -> `9.00e-10` error, Trap `#43`); tighten default `tol` to `1e-15`. `slice_physical_readout` double-iterates generator `layout`; materialize `raw = tuple(layout)` once.

## `NON-BLOCKING` Notes & Deviations `D1–D16`
- `NON-BLOCKING-1`: `D9` (`ReadoutFix(prov)`) — `py/hyq/backends.py` was outside `r023a` scope; authorize optional 2-line `_forbid_hyq_mitigation` check in `ZNE.__init__`/`ReadoutFix.__init__` only if desired.
- `NON-BLOCKING-2`: Identity-only observable leaves `last_layouts == [()]` (`base.py:326-360`).
- `NON-BLOCKING-3`: `test_providers.py:761-768` can use `patch.dict(sys.modules, ...)` to test SDK-absent `ImportError` hints even when `qiskit-ibm-runtime` is installed.
- **Deviations `D1–D16`:** `13/16` accepted (`D1, D2, D4–D9, D11–D13, D15–D16`); `3/16` flagged above (`D3 -> MEDIUM-1`, `D10 -> BLOCKER-4`, `D14 -> BLOCKER-1`).
