# `r023a-cloud-qpu-providers` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute **`r023a` FIRST**, commit & push as soon as `r023a/02_strike/output/check.md` starts with `pass:`, then proceed directly to `r023b` while Carbon audits `r023a`, then `r023c` while Carbon audits `r023b`.
- **Design Authority:** Carbon-High (`864ff0b4`). **Zero edits** to frozen `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa,gpu,shadows,primitives,ansatz}.h` or `py/hyq/_abi.py`. `HYQ_ABI` stays `3`.
- **Owned Deliverables:**
  - `py/hyq/providers/__init__.py`
  - `py/hyq/providers/manifest.py`
  - `py/hyq/providers/translate.py`
  - `py/hyq/providers/base.py`
  - `py/hyq/providers/ibm_runtime.py`
  - `py/hyq/providers/braket.py`
  - `py/hyq/providers/ionq.py`
  - `py/hyq/providers/iqm.py`
  - `_tools/fetch_ibm_cal.py`
  - `py/tests/test_providers.py`
  - Optional: minimal lazy export in `py/hyq/__init__.py` (keep `py/hyq` 100% stdlib-only!)
- **Inputs (<= 6):** `wiki/10-cloud-qpu-orchestration-blueprint.md`, `py/hyq/backends.py`, `py/hyq/draw.py`, `_tools/fetch_ibm_cal.py`, `_shared/honesty-rules.md`, `_shared/traps.md`.
- **Do NOT load:** `alg/src/`, `sim/src/`, `_shared/blueprint.md`, or prior unrelated rounds.
- **Domain-Word Firewall (`_tools/check_boundaries.py`):** ZERO occurrences of `epanet|wntr|pump|molecule|orbital` anywhere in `.h/.c/.cpp/.py`. Never stage the 6 pre-existing dirty `.gitkeep`s (`r007`–`r011`, `r016/02_strike`), never touch `snellius`.

## 1. Package Layout & Exports (`py/hyq/providers/__init__.py`)
Stdlib-only core with lazy optional SDK imports (`ImportError` with clear install hint `hyq[ibm]`, `hyq[braket]`, `hyq[ionq]`, `hyq[iqm]`):
- Export: `CloudQpuAdapter`, `JobManifest`, `ManifestEntry`, `TranslatedCircuit`, `IROp`, `translate_item`, `lower_pauli_rot`, `emit_qasm3`, `RateCard`, `CostQuote`, `CostEstimator`, `WarmStartPipeline`, `WarmStartResult`, `MockCloudTransport`, `get_provider(name, **kw)`, and lazy loaders for `IbmRuntimeAdapter`, `BraketAdapter`, `IonQAdapter`, `IqmAdapter`.

## 2. `manifest.py` — Canonical SHA-256 Fingerprint & Crash-Mid-Batch Resume
- `compute_item_fingerprint(...) -> str`: SHA-256 hex digest over domain prefix `b"hyq-cloud-item-v1\x00"` + canonical big-endian binary stream (never `repr(float)`; canonicalize `-0.0 -> +0.0` via `0.0 if v == 0.0 else v` before `struct.pack(">d", v)`, Traps `#35/#49`):
  1. `(provider_name, backend_name, mitigation_owner, options_sha256)`.
  2. Full content of `body` and `tail` (`nqubits, nparams, [(gate, q0, q1, [(param, d64(scale), d64(shift))...], x, z)...]`) — or `NativeSnapshot` `(nphysical, nlogical, layout, ops, idle_before, op_flags)` — never trusting `circuit.id` alone across processes.
  3. Bound `theta[0..nparams-1]` as IEEE-754 `>d` bytes, `kind` (`int32`), `fold` (`int32`), `twirl_instance` (`uint64`), `shots` (`uint64`).
  4. For `HYQ_AVERAGES`: `nobs` and each observable's `(nterms, [(x, z, d64(coeff))...])`.
- `JobManifest(path, fmt="sqlite")`:
  - **SQLite mode (default):** `PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL;`, table `jobs(fingerprint TEXT PRIMARY KEY, provider TEXT, backend TEXT, job_id TEXT NOT NULL, status TEXT CHECK(status IN ('submitted','completed','failed')), shots INT, two_qubit_gates INT, estimated_usd REAL, queue_seconds REAL, billed_qpu_seconds REAL, flags INT, payload_json TEXT, error_text TEXT, created_utc TEXT, updated_utc TEXT)`.
  - **JSON mode (`fmt="json"`):** atomic write-to-`<path>.tmp.<pid>` + `f.flush()` + `os.fsync(f.fileno())` + `os.replace` on every per-item transition.
  - **Crash-resume state machine (per item / per twirl sub-item):**
    1. `status == "completed"` -> return stored `ItemResult` + billing metadata immediately (`0` network calls).
    2. `status == "submitted"` -> call `transport.poll(job_id)` directly (**never resubmit** an in-flight paid job!), then commit `"completed"`.
    3. Absent (or `"failed"` when `retry_failed=True`) -> `job_id = transport.submit(...)` -> **atomically commit `("submitted", job_id)` before polling** -> poll -> atomically commit `("completed", payload)`.

## 3. `translate.py` — SDK-Neutral IR, Exact Lowering, QASM3 & Layout Guard
- `IROp(gate: int, name: str, qubits: Tuple[int,...], angles: Tuple[float,...], idle_before_us: Tuple[float,float]=(0.0,0.0), flags: int=0)`
- `TranslatedCircuit(nphysical: int, nlogical: int, ops: Tuple[IROp,...], layout: Tuple[int,...], two_qubit_gates: int, fold: int, twirl_instance: int)`
- `translate_item(...)`: validates qubit range `< nqubits`, `(x | z) < (1 << nqubits)` (Trap `#19`), arity table (Trap `#39`), parameter-free `tail`, and `math.isfinite(scale * theta[p] + shift)` on every op (`HyqError(HYQ_E_NUMERIC)`, Trap `#48`).
- `lower_pauli_rot(alpha, x, z, keep_rzz=True)`:
  - `x == 0 and z == 0`: emit `0` ops.
  - Weight-1 on qubit `q`: `X -> RX(q, alpha)`, `Y -> RY(q, alpha)`, `Z -> RZ(q, alpha)`; weight-2 `Z_{q0} Z_{q1} -> RZZ(q0, q1, alpha)` when `keep_rzz=True`.
  - General active support `q0 < ... < q_{m-1}`: pre-basis (`X -> H`; `Y -> SDG, H`; `Z -> none`), parity ladder `CX(q0,q1)..CX(q_{m-2},q_{m-1})`, `RZ(q_{m-1}, alpha)`, reverse ladder `CX(q_{m-2},q_{m-1})..CX(q0,q1)`, post-basis (`X -> H`; `Y -> H, S`; `Z -> none`). Match `ref_sim.c:218-265` to `< 1e-14`.
- Exact `PRX` / `U3` time-order decomposition:
  - `HYQ_PRX(a0, a1)` -> `RZ(-a1); RX(a0); RZ(+a1)`.
  - `HYQ_U3(a0, a1, a2)` -> `RZ(a2); RY(a0); RZ(a1)`.
- `emit_qasm3(ir, *, include_measurements=True, delay_mode="dt", dt_us=0.000222, stdgates=True) -> str`:
  - No duplicate definitions for `stdgates.inc` gates; `delay[<int>dt]` (`round(us / dt_us)` when `> 0`), `delay[<int>ns]`, or omit (`delay_mode="none"`); omit terminal `measure` when `include_measurements=False` (`EstimatorV2`); map measured bit `c[l]` to physical wire `q[layout[l]]` so bitstrings stay in logical qubit order.
- `check_readout_layout` + `slice_physical_readout(cal_bundle, layout) -> (ro_u_logical, ro_d_logical)`: enforce `len(layout) == nlogical` and injective physical indices `< nphysical` (Gap A + Trap `#42`).

## 4. `base.py` — `CloudQpuAdapter`, `CostEstimator`, `WarmStartPipeline`, `MockCloudTransport`
- `CloudQpuAdapter(PythonQpuBackend)`:
  - Required `mitigation_owner: str` in `{"hyq", "provider"}` (strict `str`, else `ValueError`; Trap `#47` strict `bool` guards on integer/flag options).
  - Under `"hyq"`: force provider `optimization_level = 0` (Trap `#12`), disable provider ZNE/twirling/DD/TREX, reject conflicting provider kwargs with `HyqError(HYQ_E_ARG)`.
  - Under `"provider"`: reject `item.fold > 1`, reject compiled `NativeSnapshot` with `folded_count > 0`, `twirled_count > 0`, or `dd_count > 0`, set `_forbid_hyq_mitigation = True`, and set `HYQ_FLAG_MITIGATED` when provider resilience is active.
  - Hard `shots` & `kind` guard: `HYQ_EXACT_STATE -> HyqError(HYQ_E_UNSUPPORTED)`; `shots == 0 -> HyqError(HYQ_E_ARG, "Cloud QPU requires shots > 0")` (Honesty Rule `#1`).
  - `twirl_samples >= 1` expansion: split `item.shots` deterministically (`q, r = divmod(shots, S_t)`, first `r` get `q+1`, skip 0-shot realizations, `twirl_instance = 1..S_t`), compile each via pinned `Compiler` asserting `snap.layout == layout_0` (Trap `#50`), aggregate counts / means+vars, and bill across all realizations.
  - `HYQ_AVERAGES`: delegate to provider `Estimator` (`supports_estimator=True`, `include_measurements=False`) OR decompose into QWC cliques + basis tails via `COUNTS` bitstrings with unbiased sample mean & variance of the mean (`s^2 / shots`, `0.0` at `shots == 1`, Trap `#20/#31`).
  - Exponential backoff + full jitter: `sleep_s = rng.uniform(0.0, min(max_backoff_s, base_backoff_s * (2.0 ** attempt)))` via injected `sleep_fn` and seeded `random.Random(seed)`.
- `RateCard` & `CostEstimator` + pre-flight `quote()` guard:
  - `RateCard(per_task_usd, per_shot_usd, per_minute_usd, gate_1q_us, gate_2q_us, readout_us, reset_us, credit_per_usd=1.0)`.
  - `CostEstimator.quote(req, compiler=..., twirl_samples=...) -> CostQuote(circuits, shots, two_qubit_gates, est_qpu_seconds, est_usd, est_credits)`.
  - Wire `_quote_fn` on `PythonQpuBackend` so `hyq_run` receives real `two_qubit_gates` and `est_qpu_seconds`, AND enforce `max_usd`, `max_credits`, `max_two_qubit_gates` before submitting any item (`HyqError(HYQ_E_BUDGET)` at `$0.00` spent).
- `WarmStartPipeline(local_backend, qpu_adapter, compiler=None, cal_bundle=None)` -> `WarmStartResult` separating `local_cost` vs `qpu_cost` with `qpu_report.qpu_equivalent == True`.
- `MockCloudTransport(sim_backend, fail_on_calls=(), poll_ticks_before_ready=2, queue_s=1.5, qpu_s_per_shot=2e-4)`.
- 4 lazy-SDK provider adapters: `ibm_runtime.py` (`IbmRuntimeAdapter`: `SamplerV2`/`EstimatorV2`, `initial_layout`, `opt_level=0` under `"hyq"`, `ResilienceOptionsV2`/`TwirlingOptions` only under `"provider"`), `braket.py` (`BraketAdapter`: `verbatim=True` + presets `sv1`/`ankaa`/`aria`/`garnet`), `ionq.py` (`IonQAdapter`: native `gpi`/`gpi2`/`ms` + LSB endian mapping), `iqm.py` (`IqmAdapter`: native `prx` + `cz`).

## 5. `_tools/fetch_ibm_cal.py` Upgrades
1. `select_connected_subgraph`: replace blind `props["qubits"][:max_qubits]` with greedy best-fidelity connected subgraph growth scoring edges by `eps2` (excluding faulty/uncalibrated qubits/edges), re-indexing `old_q -> 0..k-1`, recording `"physical_qubit_map": [old_q0, ...]`, and asserting connectivity (`len(visited) == k`).
2. Honest `T2star`: extract when present; otherwise omit or set `"T2star": null` with `"t2star_measured": false` (never copy `T2` into `T2star`).
3. Qiskit v2 `Target` JSON & live support (`extract_from_qiskit_target`): support `backend.target` (falling back to `backend.properties()`), auto-detect schema in `--offline-json`, and skip fallback `rzz`/`rx` `"error": null` when `cz`/`ecr`/`cx` and `sx` calibrate the pair/wire (Trap `#47`).

## 6. Kill Gates (`py/tests/test_providers.py`, 3 Hosts: Air, `laptop-01`, `laptop-02`)
1. **Mid-batch crash & zero-double-spend resume:** 10-item request crashes on item 6; fresh `CloudQpuAdapter` against the same SQLite AND JSON `JobManifest` resumes items 1–5 from `"completed"`, polls item 6's `"submitted"` `job_id` without resubmitting, submits items 7–10, matches uninterrupted reference bit-for-bit, `transport.submit_count == 10`.
2. **Double-mitigation & `shots == 0` rejection:** `shots=0` -> `HyqError(HYQ_E_ARG)`; `"hyq"` + provider resilience -> `HyqError(HYQ_E_ARG)` and forces `optimization_level=0`; `"provider"` + `fold=3` or `ZNE(adapter)` -> `HyqError(HYQ_E_ARG)`.
3. **Translation & layout fidelity:** random 4Q circuits with `HYQ_PAULI_ROT` (weights 1..4, `X/Y/Z`), `PRX`, `U3`, `ECR`, `RZZ` lowered via `translate.py` + `emit_qasm3` agree with reference statevector to `< 1e-12`; non-trivial `layout = (3, 1, 4, 0)` with asymmetric readout errors recovers true `<Z_q>` via `slice_physical_readout` + `ReadoutFix`, beating naive `[0..3]` slicing by `> 10×`.
4. **Pre-flight budget kill gate:** `max_usd`, `max_credits`, and `max_two_qubit_gates` raise `HyqError(HYQ_E_BUDGET)` with `transport.submit_count == 0`.
5. **`fetch_ibm_cal.py` kill gate:** offline synthetic 27Q heavy-hex JSON with disconnected/high-error `q0..q3` selects a connected 14Q low-error subgraph, handles Heron `rzz` `"error": null` (Trap `#47`), and passes `_tools/verify_cal_cp.py`.
6. **Regression & hygiene:** stdlib-only import check (block non-stdlib SDKs), Python `3.9`/`3.10`/`3.12` compatibility, existing `py/tests/` clean, `python3 -B _tools/check_boundaries.py` `pass`, `python3 -B _tools/links.py` `0 broken`.
