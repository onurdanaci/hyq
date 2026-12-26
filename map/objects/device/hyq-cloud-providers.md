---
title: "Cloud QPU Providers & JobManifest"
description: "SDK-neutral IR translation, durable job manifest, cost quoting, warm-start pipeline, and lazy cloud adapters"
type: object
cluster: device
universe: live
status: verified
entity: py/hyq/providers/
---

# Cloud QPU Providers (`py/hyq/providers/`)

Stdlib-only Python orchestration layer (`r023a`) bridging frozen `HYQ_ABI = 3` algorithms to remote cloud QPUs (IBM Quantum, Amazon Braket, IonQ, IQM) plus a deterministic local `MockCloudTransport` emulator. Optional provider SDKs load lazily inside transport constructors.

## Why this shape
Centralizing translation (`translate_item` -> `TranslatedCircuit`), canonical SHA-256 item fingerprinting (`compute_item_fingerprint`), crash-safe persistence (`JobManifest`), pre-flight cost quoting (`CostEstimator`), and single-owner mitigation (`mitigation_owner`) keeps `core/`, `compile/`, `sim/`, `alg/`, and `cal/` SDK-free while preventing double-billing on crash recovery and double-mitigation across `hyq` and provider runtimes (Trap #12, #35, #48, #49, #50).

## Shape
- `CloudQpuAdapter` (`PythonQpuBackend` subclass): enforces `MITIGATION_OWNERS = ("hyq", "provider")`, `PROVIDER_MITIGATION_KEYS`, QWC clique planning (`qwc_cliques`), retry/backoff, and manifest deduplication.
- `JobManifest`: SQLite (`WAL`, `synchronous=FULL`) or atomic fsync+replace JSON state machine (`submitted` -> `completed` / `failed`). Canonical fingerprints hash content, bound theta (`-0.0 -> +0.0`), options digest (`options_sha256`), and occurrence index.
- `translate.py`: exact lowering (`PAULI_ROT`, `PRX`, `U3`), `TranslatedCircuit` IR, `check_readout_layout`, `emit_qasm3`, `lower_native`, `lower_to_cx`, `fold_two_qubit`, `slice_physical_readout`.
- `RateCard` / `CostEstimator` / `CostQuote`: pre-flight billing and serial QPU duration quotes (`ibm_payg`, `braket_*`, `ionq_aria`, `iqm_garnet`, `free`).
- `WarmStartPipeline` & `MockCloudTransport`: local optimize -> pinned-layout QPU verify with physical readout slicing; deterministic queue emulator with `SimulatedCrash` injection.
- Lazy adapters: `IbmRuntimeAdapter`, `BraketAdapter`, `IonQAdapter`, `IqmAdapter`, plus `get_provider`.
- Calibration companion: `_tools/fetch_ibm_cal.py` (`select_connected_subgraph`, honest `T2star`, `normalize_target`, Heron `freq_ghz=0` guard).

Citations: `py/hyq/providers/__init__.py:16`, `py/hyq/providers/__init__.py:23`, `py/hyq/providers/base.py:34`, `py/hyq/providers/base.py:36`, `py/hyq/providers/base.py:77`, `py/hyq/providers/base.py:132`, `py/hyq/providers/base.py:406`, `py/hyq/providers/base.py:752`, `py/hyq/providers/base.py:889`, `py/hyq/providers/manifest.py:118`, `py/hyq/providers/manifest.py:124`, `py/hyq/providers/manifest.py:176`, `py/hyq/providers/translate.py:45`, `py/hyq/providers/translate.py:187`, `py/hyq/providers/translate.py:199`, `py/hyq/providers/translate.py:274`, `py/hyq/providers/translate.py:349`, `py/hyq/providers/translate.py:480`, `py/hyq/providers/ibm_runtime.py:151`, `py/hyq/providers/braket.py:110`, `py/hyq/providers/ionq.py:109`, `py/hyq/providers/iqm.py:87`, `_tools/fetch_ibm_cal.py:239`, `_tools/fetch_ibm_cal.py:322`, `_tools/fetch_ibm_cal.py:366`, `_tools/fetch_ibm_cal.py:414`

## Connected to
- **joins:** [hyq-hardware](hyq-hardware.md), [hyq-cal-bundle](hyq-cal-bundle.md) (`slice_physical_readout`), [hyq-core-vtables](../abi/hyq-core-vtables.md) (`PythonQpuBackend`)
- **looks-like-but-is-not:** `Record` / `Replay` (`py/hyq/backends.py`) — C-level binary stream replay vs durable per-job fingerprint manifest across paid cloud queues

## If you change this
- **Hits:** `py/hyq/providers/*.py`, `_tools/fetch_ibm_cal.py` (when changing `fetch_meta.json` `physical_qubit_map`).
- **Does not hit:** `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`.

## Surfaces
| Surface | Role |
|---|---|
| `py/hyq/providers/base.py` | `CloudQpuAdapter`, `RateCard`, `CostEstimator`, `MockCloudTransport`, `WarmStartPipeline` |
| `py/hyq/providers/manifest.py` | `JobManifest` (SQLite/JSON), `compute_item_fingerprint`, `options_sha256` |
| `py/hyq/providers/translate.py` | `translate_item`, `emit_qasm3`, `lower_native`, `check_readout_layout`, `slice_physical_readout` |
| `py/hyq/providers/{ibm_runtime,braket,ionq,iqm}.py` | lazy provider adapters and dialect-specific program/count translators |

## See
- Source: `py/hyq/providers/__init__.py`
- Wiki: [wiki/10](../../../wiki/10-cloud-qpu-orchestration-blueprint.md), [wiki/11](../../../wiki/11-excited-states-varqite-and-shadow-adapt.md)
