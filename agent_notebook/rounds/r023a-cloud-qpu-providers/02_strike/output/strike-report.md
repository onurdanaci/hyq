# r023a 02_strike — Cloud QPU Providers: strike report (claude-opus-hitman)

The code was committed in `f3c3e8e`. Two later commits change only the test harness: `dcac46b` and `88367bb`, which forward the sanitizer preload variables to the import-check subprocess. All final fleet records are on **`88367bb`**.

`HYQ_ABI` is still 3. No frozen header and no `py/hyq/_abi.py` was touched. No C code changed. The package is stdlib-only.

## 1. Deliverables

| Path | Contents |
|---|---|
| [translate.py](../../../../../py/hyq/providers/translate.py) | The IR and its translation: `IROp` / `TranslatedCircuit`, `translate_item` (logical circuit or `NativeSnapshot`), `lower_pauli_rot`, and exact PRX / U3. `emit_qasm3` never redefines a stdgates gate. Delays are given as `dt` / `ns` / `none`, and measurement is `c[l] <- q[layout[l]]`. Native lowering covers `lower_to_cx`, `fold_two_qubit`, and frame-tracked `lower_native` for the `prx_cz`, `gpi_ms` and `rx_rz_cz` targets. Also here: `check_readout_layout`, `slice_physical_readout` and `logical_key`. |
| [manifest.py](../../../../../py/hyq/providers/manifest.py) | `compute_item_fingerprint`: SHA-256 with a domain prefix over a canonical big-endian stream, with −0.0 mapped to +0.0. It covers the body / tail content or snapshot, theta, kind, fold, twirl instance, shots, observables and an occurrence index. `JobManifest` stores either SQLite (WAL, synchronous=FULL) or JSON (tmp file, fsync, `os.replace`). Also `ManifestEntry` and `options_sha256`. |
| [base.py](../../../../../py/hyq/providers/base.py) | `CloudQpuAdapter(PythonQpuBackend)`, which enforces the mitigation-owner contract, plans jobs, runs the manifest state machine, estimates AVERAGES via QWC cliques or the Estimator, applies backoff with full jitter, and runs the pre-flight budget. Also: `RateCard` / `CostQuote` / `CostEstimator`, `MockCloudTransport` / `SimulatedCrash`, `WarmStartPipeline` / `WarmStartResult`, `build_request` and `qwc_cliques`. |
| [ibm_runtime.py](../../../../../py/hyq/providers/ibm_runtime.py) · [braket.py](../../../../../py/hyq/providers/braket.py) · [ionq.py](../../../../../py/hyq/providers/ionq.py) · [iqm.py](../../../../../py/hyq/providers/iqm.py) | `IbmRuntimeAdapter` (SamplerV2 / EstimatorV2, optimisation level 0, `initial_layout`), `BraketAdapter` (sv1 / ankaa / aria / garnet, verbatim), `IonQAdapter` (gpi / gpi2 / ms in turns, LSB histograms) and `IqmAdapter` (prx / cz in turns). Each has pure, tested program builders and result mappers. The SDKs are imported lazily, with a `hyq[...]` ImportError hint. |
| [\_\_init\_\_.py](../../../../../py/hyq/providers/__init__.py) | Exports everything in the brief. The four SDK adapters load lazily through PEP 562 `__getattr__`. `get_provider(name, **kw)` also accepts `"mock"`. |
| [fetch_ibm_cal.py](../../../../../_tools/fetch_ibm_cal.py) | Adds `select_connected_subgraph` (greedy lowest-eps2 growth, connectivity asserted), `calibrated_tables` (excludes faulty or uncalibrated qubits and couplers), honest T2star, and `extract_from_qiskit_target` / `target_to_dict` (the live path is `backend.target`, falling back to `properties()`). It also adds `detect_schema`, plus `--out-dir`, `--slug` and the threshold flags. `main(argv)` is importable. |
| [test_providers.py](../../../../../py/tests/test_providers.py) | Kill gates 1–6. The oracle is the C engine's EXACT_STATE plus an independent pure-Python statevector and interpreters for QASM3, Braket, IonQ, IQM and qiskit ops. |

## 2. Kill gates (all on `88367bb`)

| Gate | What is proven | Result |
|---|---|---|
| 1 | Crash, then resume. A 10-item `QKernelExt` ADJOINT COUNTS request runs with `fail_on_calls=(22,)`, the first poll of item 6. The manifest is then 5 completed + 1 submitted. A fresh adapter and reopened manifest poll item 6's job_id, so `submit_count == 10` for both SQLite and JSON. The kernel is **bit-identical** to an uncrashed reference. A third run makes 0 network calls. The JSON format leaves no tmp file behind. | pass |
| 2 | shots = 0 → `E_ARG` ("Cloud QPU requires shots > 0"). EXACT_STATE → `E_UNSUPPORTED`. Neither makes a network call. `hyq` with any provider mitigation option or `optimization_level != 0` → `E_ARG`, and level 0 is forced. `provider` with fold = 3, `ZNE(adapter)`, `twirl_samples > 1`, or an XY4 DD snapshot → `E_ARG`. Provider resilience sets MITIGATED and never EXACT. A strict `str` owner is required, otherwise `ValueError`; a strict bool is required for flags (Trap #47). Twirls with `pauli_twirl_2q=1` split 334 / 333 / 333 with instances 1..3, the layout is pinned (Trap #50), and the noiseless distribution is preserved to < 1e-12. | pass |
| 3 | 40 random 4Q circuits containing PAULI_ROT (weights 1..4), PRX, U3, ECR, RZZ, SWAP and so on. Plus 20 circuits with `lower=False`, which keeps PRX / U3 for the native lowerings. Worst errors are in §3. On layout (3,1,4,0), 5 wires, with asymmetric physical readout: ReadoutFix with `slice_physical_readout` has error **1.35e-3**, against **0.691** for naive `ro[:4]`, a factor of 513 (> 10× required). Translate guards: bound-angle overflow → `E_NUMERIC`; PAULI_ROT bits outside n, parametrised tail, missing / NaN theta, bad qubit, and bad layouts → `E_ARG`. WarmStartPipeline agrees with the local result within 0.03, reports `qpu_equivalent`, and keeps local and QPU costs separate. | pass |
| 4 | `max_usd`, `max_credits` and `max_two_qubit_gates` → `E_BUDGET` with `submit_count == calls == 0`. The quote is 1 task + 1000 shots + 2 CX = $1.30. An AVERAGES quote with 2 QWC cliques gives 1000 shots. The adapter quote reports the real 2Q gates and seconds. A manifest hit costs $0 new spend, so it passes `max_usd = 0`. | pass |
| 5 | Synthetic 27Q heavy-hex chip, given both as a hyq Target dump and as BackendProperties JSON: q0 readout 0.45, q1 sx null, q2 T1 null, q3 couplers at 0.5. All rzz and rx errors are null, plus an rzz-only null coupler and a calibrated rzz next to a cz. Result: a connected 14Q subgraph that avoids q0..q3, with exclusions recorded and no duplicate pairs. The null rzz pair is never used, and cz is preferred. T2star is absent and `t2star_measured: false`. `verify_cal_cp.py` passes, `Hardware()` loads the file, both schemas select the same subgraph, and the seed is the lowest-error coupler. | pass |
| 6 | A child `python -I` import of `hyq.providers`, all four adapters and the fetcher loads no qiskit / braket / iqm / numpy / requests / boto3. Without an SDK, `IbmRuntimeAdapter` / `BraketAdapter` raise the ImportError hint. IonQ / IQM / qiskit / Braket result-key mapping is checked. Backoff sleeps equal the seeded `uniform(0, min(max, base·2^k))` exactly. Exhausted retries → `E_BACKEND`. A provider failure is committed as "failed" and not re-paid unless `retry_failed`. Fingerprints are canonical, content-based, and change with every field. A repeated item yields 2 jobs. QASM3 rules: one definition per gate, integer `dt` / `ns` delays, Estimator form. Variance is exactly `(1−m²)/(N−1)` (0 at N = 1), and two cliques add. | pass |

`check_boundaries.py` passes (domain words: 0 hits). `links.py` reports 0 broken. The existing suites are clean on every host: py_bindings 149, cal 67, qaoa 59, shadows 151, primitives 141, ansatz 105, draw 186. `make test` on Air passes.

### Fleet records

| Record | Host / Python | Result |
|---|---|---|
| [20261225T211726Z-local-providers-air](../../../../../runs/20261225T211726Z-local-providers-air/CONTEXT.md) | Air, 3.9.6 / 3.12.0 / 3.13.4 | pass, 524 / 522 / 524 |
| [20261225T211726Z-laptop-01-providers-laptop01](../../../../../runs/20261225T211726Z-laptop-01-providers-laptop01/CONTEXT.md) | laptop-01 Ubuntu, 3.10.12 | pass, 524 |
| [20261225T211726Z-laptop-02-providers-laptop02](../../../../../runs/20261225T211726Z-laptop-02-providers-laptop02/CONTEXT.md) | laptop-02 macOS, 3.12 | pass, 524 |
| [20261225T211846Z-laptop-01-providers-pyasan-laptop01](../../../../../runs/20261225T211846Z-laptop-01-providers-pyasan-laptop01/CONTEXT.md) | laptop-01, ASan+UBSan libhyq (gcc), 3.10 | pass, 524 + py_bindings 149 |
| [20261225T211846Z-laptop-02-providers-pyasan-laptop02](../../../../../runs/20261225T211846Z-laptop-02-providers-pyasan-laptop02/CONTEXT.md) | laptop-02, ASan+UBSan libhyq (clang), 3.12.16 | pass, 524 + py_bindings 149 |

Air runs 522 checks with pyenv 3.12, because qiskit-ibm-runtime is installed there and the two "SDK absent" checks are skipped.

Earlier records are kept as history:
- Seven passing records from `f3c3e8e` and `dcac46b`: the three `20261225T211229Z-*`, the three `20261225T211452Z-*`, and `20261225T211611Z-laptop-01-*`.
- One **fail**, `20261225T211611Z-laptop-02-providers-pyasan-laptop02`. Darwin's ASan removes `DYLD_INSERT_LIBRARIES` from its own environment, so the gate-6 child import could not load the instrumented libhyq. The fix in `88367bb` forwards `HYQ_TEST_DYLD_INSERT`. It changes only the test.

### Mutation check

12 hand mutants were run against a scratch copy, and **all 12 are killed**:
- resubmitting an in-flight job
- skipping the budget guard
- naive readout slice
- frame sign in gpi
- U3 piece order
- Y post-basis
- dropping the −0.0 canonicalisation
- variance not divided by N
- dropping the provider fold guard
- keeping null-error rzz
- copying T2 into T2star
- an uneven twirl split

Three mutants initially survived (U3 order, variance, rzz null) and the tests were extended for them before the commit.

## 3. Measured tolerances (worst case, every host identical)

| Path | Worst |
|---|---|
| IR state vs C EXACT_STATE, **including global phase** | 2.1e-15 |
| QASM3 phase-free infidelity / distribution | 3.9e-15 / 2.6e-15 |
| layout (3,1,4,0), 5 wires | 2.6e-15 |
| qiskit ops | 2.6e-15 |
| Braket presets: sv1 / ankaa / garnet / aria | 2.6e-15 / 3.6e-15 / 1.3e-14 / 1.9e-14 |
| IonQ JSON | 1.9e-14 |
| IQM JSON | 1.3e-14 |
| native `lower=False` (prx_cz / gpi_ms / rx_rz_cz) | 4.5e-15 / 1.7e-14 / 2.9e-15 |

All are below the brief's 1e-12. The brief asks `lower_pauli_rot` to match ref_sim to < 1e-14; the IR state's 2.1e-15 includes it.

## 4. Timings

- `test_providers.py`: 0.95–2.6 s per interpreter. The largest parts are gate 3 at ~0.9 s, which includes 500k mock shots, and gate 6 at ~0.7 s, which includes the subprocess import check.
- Each gate script runs in 42–79 s; it builds libhyq and runs 7 suites.
- `fetch_ibm_cal` on the offline 27Q chip: ~0.03 s, plus the `verify_cal_cp` subprocess.

## 5. Deviations from the brief (for Carbon)

- **D1 `fetch_meta.json` sidecar.** `Hardware` rejects unknown keys (checked: `physical_qubit_map` gives "unknown key"). So `physical_qubit_map`, `t2star_measured`, `excluded_qubits`, `excluded_edges`, `device_nqubits`, `selection` and `source_schema` go into `fetch_meta.json` next to `hardware.json`. When T2star is not measured it is **omitted**, not set to null.
- **D2 Occurrence index in the fingerprint.** It is an extra field, `>Q`, after the observables. The k-th identical item of one request is a separate paid job, so a repeated circuit is sampled again rather than served twice from one sample. Across requests an identical item *is* served from the manifest, which is the brief's "never pay twice" rule. To force fresh samples, change `provider_options`; they feed the options digest.
- **D3 The options digest also covers** layout, nphysical, compiled-or-not, keep_rzz and expectation mode, because each changes what runs physically. Credentials never enter it.
- **D4 The budget applies to new spend.** Jobs already completed or submitted in the manifest cost $0. `quote()` and `_quote_fn` still report the full request, conservatively.
- **D5 `Cost`.** `two_qubit_gates` counts 2Q executions per circuit, fold included but not multiplied by shots, as in `hyq_cost` for independent QPU jobs. `circuits`, `shots` and `seconds` (= billed QPU seconds) count only work obtained from the provider in that call. Manifest hits cost 0. `adapter.last_spend` / `total_spend` hold the dollar quotes.
- **D6 The layout is pinned across every job of an item**, both twirl instances and QWC measurement bases, which is stricter than "twirl samples". Drift → `E_BACKEND`, so one readout calibration applies to the whole item.
- **D7 Folding without a Compiler.** Only 2Q gates are folded locally (`fold_two_qubit`, `G (G⁻¹G)^k`). With a Compiler, the Compiler folds natively (Pass 2).
- **D8 `optimization_level` other than 0 under `hyq`** gives `E_ARG` instead of being silently overwritten. A bool is rejected.
- **D9 `ReadoutFix(provider-owned adapter)` cannot be detected** from inside the adapter, because ReadoutFix sends ordinary fold-1 items. This is documented as a limitation. ZNE *is* caught, through fold > 1.
- **D10 Mock sampling.** The mock samples from the simulator's exact Z-string moments on the measured wires (Walsh transform, at most 12 wires). Physical readout error is optional. The RNG is seeded from the fingerprint, which is what makes the gate-1 bit-identity hold. NOISELESS is passed through, EXACT never is, and `qpu_equivalent` stays True.
- **D11 `RateCard.preset` values are ILLUSTRATIVE** 2025 public list prices. They are not verified against live pricing.
- **D12 Not edited:** `py/hyq/__init__.py` (the export was optional), so users write `import hyq.providers`. The `Makefile` is not owned, so the run command is given in the test docstring.
- **D13 Ankaa's native gate set** (rx/rz/cz versus iswap) is uncertain. Before a verbatim submission, `BraketTransport.submit` compares the used gates with `device.properties.paradigm.nativeGateSet` and refuses with `E_UNSUPPORTED` on a mismatch.
- **D14 Target JSON.** Qiskit has no Target JSON format, so hyq defines `"schema": "hyq-qiskit-target-v1"` (`target_to_dict` writes it from a live Target). Target readout is symmetric: `ro_u = ro_d =` the measure error.
- **D15 Heron rzz.** A pair's calibration comes from cz / ecr / cx; rzz is used only when it is the sole calibrated entangler. `RZZ` stays in `native_gates` when the device offers it, as in the existing `synthetic-heron-14q` preset.
- **D16 The `ourense-5q` preset is unchanged.** Its published table already has T2star = T2. It is outside the `:180` extraction path the brief names, and the existing `hardware_configs/` records were not regenerated.

## 6. NOT tested

- **No real cloud submission.** No credentials were used, and nothing was sent to IBM, AWS, IonQ or IQM. The SDK and REST transports are written to their public APIs but never executed:
  - `IbmRuntimeTransport`, including the EstimatorV2 path, `apply_layout` and the `usage()` billing read;
  - `BraketTransport`;
  - `IonQRestTransport`, including the MS phase convention against hardware;
  - `IqmClientTransport`.

  Only their pure builders and result mappers are tested.
- Live `fetch_ibm_cal --device …` was not run, so neither `target_to_dict` on a real `Target` nor `properties()` on a real backend was exercised.
- The mock used only `NoiselessSim` as its simulator backend. NoisySim inside the mock, and `WarmStartPipeline(local_alg=…)` with the `theta_from` path, are untested.
- Concurrent writers to one manifest file were not tested; one process per manifest is assumed. SQLite crash safety relies on WAL + FULL. The JSON format rewrites the whole table per transition, which is O(n) per write.
- No CUDA or GPU path is involved: there is no C change and this is a pure-Python round. Air has no ASan (Trap #23); both laptops ran Python on an ASan/UBSan libhyq.

## 8. Re-Strike #1 (answers Carbon FAIL `4d64c26`; code `c0bc799`)

### Findings and fixes

All regressions are in `py/tests/test_providers.py` `gate_7`, one section per finding. An exception inside a section counts as one FAIL, so a crash in one section never hides the rest.

| Finding | Fix (owned files only) | Regression |
|---|---|---|
| BLOCKER-1: 32-byte `calibration_timestamp`; `datetime` objects crash the raw JSON dump | `_utc_timestamp_31(val)` emits a 20-byte UTC `YYYY-MM-DDTHH:MM:SSZ` from None (now), a datetime (naive = UTC) or an ISO string (Z accepted). It is used in `normalize_props`, `normalize_target` and `build_hardware`. `raw_props.json` is dumped with `default=str` | ISO with offset and microseconds; aware datetime; datetime-bearing props → loads as `Hardware`; a 32-byte isoformat normalized; `main` with a stubbed live fetch writes `raw_props.json` |
| BLOCKER-2: T2 > 2·T1 qubits kept; k ignores split components | `calibrated_tables` excludes negative errors (each entry independently, so a negative SX falls back to a calibrated X), T1/T2 not finite > 0, T2 > 2·T1, invalid T2star (finite, > 0, ≤ 2·T1), ro_u / ro_d outside [0, 1) or ro_u + ro_d ≥ 1. `build_hardware` validates max_qubits (int ≥ 1, bool refused), sets k = min(max_qubits, largest healthy component), and raises "no calibrated, non-faulty qubits exist" | q7 with T2 = 5.31·T1 (the FakeSherbrooke case), negative SX+X, ro_u + ro_d ≥ 1 and T2star > 2·T1 are excluded; a 5Q device with components {0,1} and {2,3,4} gives k = 3; max_qubits 0 / −1 / True / 2.0 refused; an all-faulty device gives the message |
| BLOCKER-3: `build_request` over-read, uint64 wrap, bool/float coercion (Traps #38 / #47) | `_abi.check_int` for req_id (0..2^64−1), kind (1..5), fold (1..2^31−1) and shots (0..2^64−1). The circuit is required, the tail must be parameter-free, and theta goes through `backends._theta_values` (exact length, finite) | 16 malformed items and 4 bad req_ids → ValueError; NaN theta → HYQ_E_ARG |
| BLOCKER-4: twirled Estimator variance collapses to 0; mock RNG fixed (Trap #8) | `_aggregate` adds the unbiased weighted one-way ANOVA term sw2·τ̂², with τ̂² = max(0, (S − Σw(1−w)v)/(1 − sw2)). `MockCloudTransport` keys both its sampler and `eval_averages(req_id=…)` on sha256(fingerprint:seed) | 20 twirls × 1 shot on Bell ⟨Z0⟩: the means differ and var tracks (1 − m²)/(N − 1); the exact two-instance ANOVA value 0.04 (the biased form gives 0.045); τ̂² is clamped at 0 when instances agree; bit-identical across adapters; a different transport seed gives a different draw |
| BLOCKER-5: IonQ resume fails across processes; IBM `poll` drops the token | `IonQRestTransport.bind_job(job_id, layout, shots)` is called by `_run_job` for every resumed "submitted" job (any transport with `bind_job`). `IbmRuntimeTransport` caches one `QiskitRuntimeService` (built with the env token when set; never logged) and the job handles from `submit` | A REST double whose first poll dies: a second transport and reopened manifest resume the job without resubmitting; `bind_job` shots ≥ 1; one cached service built with the token, token absent from repr |
| MEDIUM-1: manifest encoding and atomicity | `_d64` refuses bool and non-finite values and maps −0.0 to +0.0. kind, fold, twirl_instance, shots and occurrence are strict ints. `options_sha256` hashes a canonical copy (finite floats, −0.0 → 0.0, str keys, tuples as lists) and refuses other types (no `default=str`, Trap #49). `mark_submitted` validates shots / gates / usd. JSON rows are replaced through `_commit_row`, which restores memory if the flush fails. A manifest without a `jobs` table → ValueError | NaN / Inf / bool / negative fingerprint inputs refused; −0.0 == +0.0 in theta and options; a non-JSON option refused; refused rows never enter memory; a failed flush leaves memory == disk; three corrupt files → ValueError |
| MEDIUM-2: false HYQ_FLAG_MITIGATED for dropped switches | Each adapter declares `HONORED_MITIGATION_KEYS`: base = all; Braket and IQM = none; IonQ = {error_mitigation, debias}; IBM = {dynamical_decoupling, twirling} plus the resilience keys when the Estimator is used. Under the provider owner, an active switch the adapter would drop → HYQ_E_UNSUPPORTED. IonQ now always sends `error_mitigation`: `{"debias": false}` under hyq, and the provider's dict / debias flag under the provider owner | Braket, IQM and IonQ refuse resilience_level; the IonQ hyq body has debias off; provider debias and the error_mitigation dict are forwarded (MITIGATED is then true) |
| MEDIUM-3: `lower_native` tol 1e-12; generator layout consumed twice | Default tol 1e-15. `slice_physical_readout` materializes `raw = tuple(layout)` once | 2000 × ry(9e-13) kept by all three native targets (P(1) within 1e-3 relative); a generator layout slices correctly |
| NB-1, NB-2, NB-3 | Not changed: NB-1 is outside r023a scope (`backends.py`); NB-2 (identity-only observable leaves `last_layouts == [()]`) is cosmetic; NB-3 is a test refactor | — |

HYQ_ABI stays 3. No header, `_abi.py` or non-r023a file changed. The domain-word firewall is clean.

### Evidence

- **Old code fails the new tests:** HEAD before the fix gives 64 failures, at least one in every section.
- **Mutation score:** 30/30 killed (12 Strike-1 mutants, re-pinned where lines changed, plus 18 aimed at the Re-Strike guards). The "biased τ²" and "no rollback" mutants survived a first pass; the exact ANOVA check and the records-level rollback check now kill them.
- **Boundaries:** check_boundaries clean.
- **Links:** 0 broken on Air. laptop-01 reports 1, which is `blueprint.md`'s absolute path to an image that exists only on the Mac (environment-only, not an r023a file).

| Host | Result | Record |
|---|---|---|
| laptop-01 (Ubuntu, py 3.10): gates + neighbouring suites | test_providers 618/0; cal 67, qaoa 59, shadows 157, primitives 146, ansatz 109, draw 184, bindings 149, 0 failures | `runs/20261226T095717Z-laptop-01-providers-rs1-laptop01` |
| laptop-01: Python against an ASan+UBSan libhyq | 618/0 + bindings 149/0, no sanitizer report | `runs/20261226T095842Z-laptop-01-providers-rs1-pyasan-laptop01` |
| Air: py 3.9.6 / 3.12 / 3.13 + neighbouring suites, boundaries, links | 618/0, 616/0, 618/0 (the count differs by SDK-presence branch); all suites 0 failures; links 0 broken | `runs/20261226T095921Z-local-providers-rs1-air` |
| laptop-02 (macOS arm64, py 3.12.16): gates + neighbouring suites; Python against an ASan+UBSan libhyq | 618/0; cal 67, qaoa 59, shadows 151, primitives 141, ansatz 105, draw 184, bindings 149, 0 failures; ASan 618/0 + bindings 149/0, no sanitizer report; links: only `blueprint.md`'s Mac-only path | `runs/20261226T125152Z-laptop-02-providers-rs1-laptop02`, `runs/20261226T125259Z-laptop-02-providers-rs1-pyasan-laptop02` (on 7b3ec3e) |

## 9. Re-Strike #2 (answers Carbon RE-AUDIT #1 `4eabafd`; code `c725e30`)

RE-AUDIT #1 confirmed all 8 Audit #1 findings fixed and found one new BLOCKER on real Qiskit `FakeTorino`.

| Finding | Fix | Regression (`gate_7` `blocker_new_1`) |
|---|---|---|
| BLOCKER-NEW-1: IBM Heron redacts `frequency = 0`; `build_hardware` wrote `freq_ghz: [0.0, …]`, which `CalBundle.from_file` and `Compiler` refuse | `freq_ghz` is written only when every selected qubit's frequency passes `_pos` (finite, > 0); otherwise the key is omitted. The same rule now covers gate durations: a 0 (or invalid) 1Q / 2Q length falls back to the defaults 0.036 / 0.08 instead of being written | Every frequency redacted to 0 and every SX / X / CZ duration 0, through both the Target and the BackendProperties schema: `freq_ghz` omitted, durations > 0, then `CalBundle.from_file`, `Compiler` and `NoisySim(cp_policy=HYQ_CP_STRICT)` run a Bell circuit. One redacted qubit inside the subgraph drops `freq_ghz` rather than writing a 0 |
| NB-NEW-1: a generator `layout` given to `CloudQpuAdapter` was consumed by the options digest, leaving the planner an empty layout | `layout = tuple(layout)` once, before both uses | Generator layout: same digest as the tuple, and the run uses layout (1, 0) |

### Evidence

- **Old code (HEAD `7fffe35`):** the new section fails 3 checks (redacted frequency kept, zero durations kept, `CalBundle` refuses the file).
- **Mutation score:** 4/4 new mutants killed, one per guard: frequency, 1Q duration, 2Q duration, generator layout.
- **Domain-word firewall and boundaries:** clean.

| Host | Result | Record |
|---|---|---|
| laptop-01 (py 3.10): gates + neighbouring suites; Python against an ASan+UBSan libhyq | 629/0 and 629/0, no sanitizer report | `runs/20261226T132314Z-laptop-01-providers-rs2-laptop01`, `runs/20261226T132434Z-laptop-01-providers-rs2-pyasan-laptop01` |
| Air: py 3.9.6 / 3.12 / 3.13 + neighbouring suites, boundaries, links | 629/0, 627/0, 629/0; all suites 0 failures | `runs/20261226T132510Z-local-providers-rs2-air` |
| laptop-02 (macOS arm64, py 3.12.16): gates + neighbouring suites; Python against an ASan+UBSan libhyq | 629/0; cal 67, qaoa 59, shadows 151, primitives 141, ansatz 105, draw 184, 0 failures; ASan 629/0, no sanitizer report; links: only `blueprint.md`'s Mac-only path | `runs/20261226T133915Z-laptop-02-providers-rs2-laptop02`, `runs/20261226T134016Z-laptop-02-providers-rs2-pyasan-laptop02` |
