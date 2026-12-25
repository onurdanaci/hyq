# 10 — Cloud QPU Orchestration Blueprint (Phase 13 Architecture)

`hyq` was designed from day one so the **exact same algorithm state machine** that runs on a local CPU or CUDA GPU can also run against a real cloud quantum processor (QPU). This chapter is the engineering blueprint connecting today's frozen `HYQ_ABI = 3` C/C++/CUDA core to future cloud providers—**IBM Quantum Runtime, AWS Braket, IonQ, IQM, Quantinuum, and Azure Quantum**—without modifying a single line of the frozen C99 ABI.

> **Reality check (what exists vs. what is planned):** Neither `py/hyq/qpu.py` nor `py/hyq/providers/` exists yet. Today, the **sole** `qiskit_ibm_runtime` import anywhere in the repository is `_tools/fetch_ibm_cal.py:194` (calibration snapshot fetching). Everything in Sections 3–4 is a concrete Phase 13 design blueprint grounded in the exact `path:line` facts verified on the current codebase.

## Inputs

- [core.h](../include/hyq/core.h), [compile.h](../include/hyq/compile.h), [cal.h](../include/hyq/cal.h), [gpu.h](../include/hyq/gpu.h)
- [backends.py](../py/hyq/backends.py), [algorithms.py](../py/hyq/algorithms.py), [report.py](../py/hyq/report.py), [draw.py](../py/hyq/draw.py), [tap.py](../py/hyq/tap.py), [cal.py](../py/hyq/cal.py), [gpu.py](../py/hyq/gpu.py)
- [fetch_ibm_cal.py](../_tools/fetch_ibm_cal.py), [py_fault_tolerant_vqe.py](../examples/py_fault_tolerant_vqe.py)
- [ABI Rules](../_shared/abi-rules.md), [Honesty Rules](../_shared/honesty-rules.md), [Known Traps](../_shared/traps.md)

---

## 1. Architecture Vision: Three Clean Layers

![hyq Hybrid C++/GPU and Cloud QPU Architecture](assets/cloud_qpu_architecture.png)

The diagram above captures the core separation of concerns:

1. **Python setup layer (*called once per job*):** Loads the problem definition, calibration bundle (`CalBundle`), budget, and execution plan—never sits inside a tight inner numerical loop for local simulation.
2. **C/C++ (+ CUDA GPU) core:** Owns everything that benefits from deterministic speed and zero Python overhead—symbolic compilation (**Compile**), physical scheduling and caching (**Physical circuit**), noise/mitigation attachment (**Attach noise**: fold, twirl, DD), and the inner loop (**Bind angles → Simulate → Estimate → Optimize**) plus strict budget enforcement.
3. **Cloud QPU provider boundary (Python only):** The **only** layer that speaks HTTPS, SDK objects, OAuth tokens, or cloud job queues. It implements the existing `hyq_backend` contract via `PythonQpuBackend`, receiving the *same compiled circuit* and driven by the *same C optimizer*.

This keeps the core pure C99/C++17 with **zero** cloud SDK dependencies while allowing any provider to plug in as an optional extra.

---

## 2. What Already Works Today

Most of the plumbing required for cloud QPU orchestration is already implemented and tested in `HYQ_ABI = 3`:

| Capability | Existing Symbol / File | Verified `path:line` |
|---|---|---|
| Backend vtable contract | `hyq_backend` | [core.h:149-158](../include/hyq/core.h#L149-L158) |
| ABI ctypes struct definitions | `HyqBackend` & callback plumbing | [_abi.py:94-103](../py/hyq/_abi.py#L94-L103), [_abi.py:290-335](../py/hyq/_abi.py#L290-L335) |
| Python-implemented backend adapter | `PythonQpuBackend` | [backends.py:495-634](../py/hyq/backends.py#L495-L634) |
| Transient failure retry loop | `TransientBackendError` + retry | [backends.py:410-411](../py/hyq/backends.py#L410-L411), [backends.py:570-580](../py/hyq/backends.py#L570-L580) |
| Borrow-counting handle safety | `Handle` (Trap `#38`) | [backends.py:27-85](../py/hyq/backends.py#L27-L85) |
| C execution & budget loop | `hyq_run` | [hyq_run.c:7-178](../core/src/hyq_run.c#L7-L178) |
| Pure-Python mirror loop | `run_python_loop` | [algorithms.py:507-572](../py/hyq/algorithms.py#L507-L572) |
| Budget cap struct | `hyq_budget` | [core.h:180-184](../include/hyq/core.h#L180-L184) |
| QPU-equivalence honesty flag | `Report.qpu_equivalent` | [report.py:39-43](../py/hyq/report.py#L39-L43) |
| Fault-tolerant logging & replay | `Record` / `Replay` / `promote_log` | [wrappers.c:86-204](../core/src/wrappers.c#L86-L204), [wrappers.c:336-628](../core/src/wrappers.c#L336-L628), [backends.py:378-406](../py/hyq/backends.py#L378-L406) |
| End-to-end flaky-QPU demo | `py_fault_tolerant_vqe.py` | [py_fault_tolerant_vqe.py:56-105](../examples/py_fault_tolerant_vqe.py#L56-L105) |
| 6-pass compiler & QASM3 export | `Compiler`, `hyq_compiler_export_qasm3` | [hyq_compile.c:1473-1546](../compile/src/hyq_compile.c#L1473-L1546), [hyq_compile.c:1609-1670](../compile/src/hyq_compile.c#L1609-L1670) |
| Mitigation wrappers | `ZNE`, `ReadoutFix` | [wrappers.c:837-1057](../core/src/wrappers.c#L837-L1057), [wrappers.c:1095-1483](../core/src/wrappers.c#L1095-L1483) |
| Circuit interception & snapshots | `CircuitTap`, `CircuitSnapshot.to_c()` (`:334`), `NativeSnapshot` | [tap.py:48-210](../py/hyq/tap.py#L48-L210), [draw.py:274-400](../py/hyq/draw.py#L274-L400) |
| Calibration parsing & cache | `CalBundle` | [cal.h:46-75](../include/hyq/cal.h#L46-L75), [cal.py:130-243](../py/hyq/cal.py#L130-L243) |
| IBM Runtime calibration fetcher | `fetch_ibm_cal.py` | [fetch_ibm_cal.py:118-203](../_tools/fetch_ibm_cal.py#L118-L203) |
| CUDA FP64 warm-start simulators | `GpuNoiselessSim`, `GpuNoisySim` | [gpu.py:107-139](../py/hyq/gpu.py#L107-L139) |

---

## 3. Five Critical Contact-Point Gaps & Proposed Fixes

None of the gaps below require breaking `HYQ_ABI = 3`. All proposed fixes live cleanly inside the Phase 13 Python adapter layer (plus optional additive helpers).

### Gap A — Circuit Translation (`hyq_circuit` → Cloud SDK)

What breaks when passing a `hyq_circuit` or exported QASM3 string directly to a cloud provider:

- **`HYQ_PAULI_ROT` forbidden in `hyq_native`:** The compiler rejects un-decomposed `HYQ_PAULI_ROT` in native circuits (`compile/src/hyq_compile.c:1437`), so any circuit sent to a provider must either pass through `Compiler` first or be lowered in Python before translation.
- **OpenQASM 3 dialect friction:** `hyq_compiler_export_qasm3` (`compile/src/hyq_compile.c:1609-1670`) emits strings that can trip strict vendor parsers:
  - High-precision delays formatted as `delay[%.17gus]` (some backends reject fractional `us` or require integer `dt`).
  - Inline gate definitions for `ecr`, `rzz`, or `prx` that can collide with standard-library names.
  - `u3` vs. `U` spelling differences across OpenQASM 2/3 dialects.
  - Hardcoded terminal `measure` instructions (incompatible with `EstimatorV2`-style APIs that expect unmeasured circuits).
  - Numeric-bound angles (loss of symbolic parameter templates for batched QPU parameter sweeps).
- **`HYQ_AVERAGES` vs. `HYQ_COUNTS`:** Cloud SDKs split these into different primitives (e.g., IBM Runtime `EstimatorV2` for expectation values vs. `SamplerV2` for bitstring counts).
- **`shots == 0` guard:** A real QPU cannot return exact analytic expectation values; adapters must reject `shots == 0` with `HYQ_E_ARG` (never silently run a simulator and claim `qpu_equivalent`).
- **QPU-side twirl expansion:** When `twirl_samples > 1`, the adapter must expand each `twirl_instance` into concrete shots and preserve `cost` accounting.
- **Logical vs. physical `ReadoutFix` layout risk:** `ReadoutFix` assumes calibration vectors match the circuit's qubit indexing (`core/src/wrappers.c:1150-1208`; constructor layout check at `:1469-1473`). If a provider re-routes or compacts qubits after compilation, readout confusion matrices are silently applied to the **wrong physical qubits**.

**Proposed Blueprint Fix:** Build an explicit IR translator (`hyq_circuit` / `NativeSnapshot` → provider SDK circuit object) that never relies on fragile regex-patched QASM3 strings, enforces `shots > 0`, splits `AVERAGES`/`COUNTS` cleanly, and pins `initial_layout` verbatim (with `optimization_level=0`).

### Gap B — Synchronous C Loop vs. Asynchronous Cloud Queues

Cloud QPUs take seconds to hours in a queue; `hyq_run` expects synchronous replies:

- **Blocking `hyq_run`:** `core/src/hyq_run.c:110` blocks inside `backend->run(...)` until the entire request batch finishes.
- **Tight retry without backoff/jitter:** `PythonQpuBackend` retries `TransientBackendError` immediately in a tight loop (`py/hyq/backends.py:570-580`), risking HTTP 429 rate-limit bans.
- **All-or-nothing request logging:** `Record` only writes after the entire batch succeeds (`core/src/wrappers.c:95-174`); if item 49 of 50 fails, all 49 paid QPU jobs vanish from the log.
- **Weak `Replay` matching:** `Replay` validates entries only by shape—not by circuit hash, `theta`, `fold`, or `seed` (`core/src/wrappers.c:363-462`). A reordered script can silently replay the **wrong** QPU measurements!
- **`"w"` truncation hazard:** Opening `Record` truncates an existing log file immediately (`core/src/wrappers.c:192`).

**Proposed Blueprint Fix:** Keep `hyq_run` synchronous on the outside while giving the adapter a local **SQLite or JSON job-ID manifest**:
1. Compute a cryptographic fingerprint `(circuit_id, theta, fold, twirl_instance, obs_hash, shots, backend_name)`.
2. Before submitting to the cloud, check if the manifest already has a `job_id` for that fingerprint (`resume` without paying twice).
3. Persist `job_id` immediately upon submission, poll with **exponential backoff + jitter**, and store raw results per item before returning the batch to `hyq_run`.

### Gap C — Error Mitigation Ownership (`mitigation_owner` Contract)

Running mitigation in **both** `hyq` and the cloud SDK causes silent double-mitigation and mathematical corruption:

| Technique | `mitigation_owner = "hyq"` | `mitigation_owner = "provider"` | Double-Mitigation Hazard if Both Enabled |
|---|---|---|---|
| **ZNE** | `hyq` `ZNE` wrapper folds gates (`G → G G† G`) & extrapolates | Provider `resilience_level=2` folds & extrapolates | Double extrapolation + variance blow-up; **also** provider transpiler `opt_level > 0` **cancels `G G† G` folds!** |
| **Pauli Twirling** | `hyq` `Compiler` inserts twirl gates per `twirl_instance` | Provider twirls 2Q gates (`enable_twirling=True`) | Alters effective shot budget & breaks `hyq` `Replay` determinism |
| **Dynamical Decoupling (DD)** | `hyq` `Compiler` schedules `XY4`/`CPMG` in `RZ(0)` idle carriers | Provider inserts DD sequences | Collides with `hyq` idle timing assumptions |
| **Readout Mitigation** | `hyq` `ReadoutFix` inverts confusion matrix on host | Provider applies TREX / M3 | Over-corrects bitstring probabilities (can push `<Z>` outside `[-1, 1]`) |

**Proposed Blueprint Fix:** Require every adapter constructor to declare an explicit, mutually exclusive **`mitigation_owner` in `{"hyq", "provider"}`**:
- Under `"hyq"`: force provider `optimization_level=0`, disable provider ZNE/twirl/DD/TREX, and reject conflicting kwargs with `HYQ_E_ARG`.
- Under `"provider"`: refuse to wrap with `hyq` `ZNE`/`ReadoutFix` and assert `Compiler` has folding/twirling/DD disabled.
- Always record the active `mitigation_owner` and raw provider job metadata alongside `Report.flags` (`HYQ_FLAG_MITIGATED`).

### Gap D — Hybrid C++/CUDA Warm-Start ↔ Cloud QPU Orchestration

The highest-value scientific workflow uses **both** local GPU simulation and a real QPU—never wasting paid QPU shots on initial optimization!

```mermaid
sequenceDiagram
    participant PY as "Python Orchestrator"
    participant CAL as "CalBundle / fetch_ibm_cal"
    participant GPU as "C++/CUDA GpuNoisySim"
    participant CMP as "Pinned hyq Compiler"
    participant QPU as "Cloud QPU (PythonQpuBackend)"
    participant CPP as "C++ Post-Processing"

    PY->>CAL: "Fetch daily device snapshot"
    CAL-->>PY: "CalBundle (T1, T2, eps, readout)"
    PY->>GPU: "Warm-start VQE/QAOA/VQLS (thousands of fast evals)"
    GPU-->>PY: "Converged theta* + cost audit"
    PY->>CMP: "Compile at theta* with pinned physical layout"
    CMP-->>PY: "NativeSnapshot + layout + QPU schedule"
    PY->>QPU: "Verify theta* & collect Classical Shadows (r022a)"
    QPU-->>PY: "Raw bitstrings + job_id manifest"
    PY->>CPP: "ReadoutFix, shadow estimation, honest Report"
```

**Calibration fetcher gaps to fix in Phase 13:** `_tools/fetch_ibm_cal.py:118-203` currently:
- Truncates large chips via `[:max_qubits]` (`:119`; must preserve real heavy-hex subgraph selection rather than blind prefix slicing).
- Sets `"T2star": T2` (`:180`; blurs DD-protected $T_2$ vs. free-induction $T_2^*$, see [wiki/03](03-noise-physics-and-cp.md)).
- Imports `QiskitRuntimeService` at `:194` and uses legacy `backend.properties()` (`:200`) instead of Qiskit v2 `target` timing/error tables.

### Gap E — Cost & Quote Estimation (`hyq_backend::quote`)

Today's `hyq_cost` struct tracks only `{circuits, shots, two_qubit_gates, seconds}`:

- It has **no** fields for dollars, cloud credits, or `queue_seconds`.
- `hyq_run` does **not** enforce `max_two_qubit_gates`.
- `PythonQpuBackend._quote` defaults `two_qubit_gates=0` and `seconds=0.0` (`py/hyq/backends.py:547-553`, zero-2Q/seconds return at `:552`), so dry-run quoting understates real QPU runtime.
- Cloud billing distinguishes **queue wait time** (often free) from **billed QPU execution seconds** (strictly metered).

**Proposed Blueprint Fix:** Keep `hyq_cost` frozen (`HYQ_ABI = 3`) and attach a Python-side **`CostEstimator` + `quote()` guard** inside the adapter:
- Compute estimated QPU seconds and monetary cost from `(n_circuits, shots, 2Q_depth, provider_rate_card)`.
- Enforce `max_usd` / `max_credits` / `max_two_qubit_gates` **before** calling the cloud SDK, raising `HyqError(HYQ_E_BUDGET)` cleanly so zero dollars are spent on runaway loops.
- Log both `estimated_usd` and actual `billed_qpu_seconds` vs. `queue_seconds` in the adapter manifest.

---

## 4. Proposed Phase 13 Adapter Package Layout

Keep the core `hyq` install **stdlib-only**, with cloud SDKs strictly opt-in via `pip` extras:

```text
py/hyq/providers/          # PROPOSED (does NOT exist yet)
├── __init__.py            # Registry & graceful ImportError messages
├── base.py                # CloudQpuAdapter(PythonQpuBackend), mitigation_owner,
│                          #   fingerprint check, backoff+jitter, CostEstimator
├── manifest.py            # SQLite / JSON job-ID manifest & resume engine
├── translate.py           # NativeSnapshot -> SDK-neutral IR (no regex QASM3)
├── ibm_runtime.py         # optional extra: hyq[ibm]    (SamplerV2 / EstimatorV2)
├── braket.py              # optional extra: hyq[braket] (AWS Braket devices)
├── ionq.py                # optional extra: hyq[ionq]   (native GPI/GPI2/MS)
└── iqm.py                 # optional extra: hyq[iqm]    (PRX/CZ native gates)
```

Every provider adapter inherits the same contract:
1. Subclasses `PythonQpuBackend` (zero changes to `include/hyq/core.h`).
2. Requires explicit `mitigation_owner` (`"hyq"` or `"provider"`).
3. Rejects `shots == 0` with `HYQ_E_ARG`.
4. Persists `job_id` per request fingerprint in `manifest.py` before waiting on cloud queues.
5. Enforces `quote()` monetary/credit/2Q-gate budgets before submitting.

---

## Quick Check

1. Why must a provider's transpiler run with **`optimization_level=0`** when `mitigation_owner="hyq"` and `ZNE` is enabled?
2. What silently goes wrong if `Replay` matches logged requests only by tensor shape instead of a cryptographic `(circuit_id, theta, fold, seed)` fingerprint?
3. Why does `py/hyq/providers/` keep cloud SDKs as optional extras instead of direct dependencies of `hyq`?

*(Answers: 1. Any `opt_level > 0` simplifies away `G G† G` ZNE folds and can re-route qubits, breaking both ZNE scaling and `ReadoutFix` physical-qubit alignment. 2. A reordered script can silently replay measurements from the wrong circuit or parameter vector without raising an error. 3. The C/C++/CUDA core and stdlib-only `py/hyq` bindings stay lightweight, fast, and dependency-free for local simulation and HPC builds.)*
