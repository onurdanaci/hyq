# Python API (`py/hyq/`)

Stdlib-only `ctypes` bindings for the frozen C99 ABI (`HYQ_ABI = 3`).
Sources: [_abi.py](../py/hyq/_abi.py), [algorithms.py](../py/hyq/algorithms.py), [backends.py](../py/hyq/backends.py), [cal.py](../py/hyq/cal.py), [draw.py](../py/hyq/draw.py), [gpu.py](../py/hyq/gpu.py), [hardware.py](../py/hyq/hardware.py), [report.py](../py/hyq/report.py), [tap.py](../py/hyq/tap.py).

For `CalBundle` and `CalHardware` (`cal.py`, `r015`), see [cal.md](cal.md). For `QAOA` and `qaoa_eval_cost` (`qaoa.h`, `r016`), see [algorithms.md](algorithms.md).

## Hello `hyq` (Quickstart)

```python
from hyq import Circuit, NoiselessSim, Observable, SPSA, VQE, param, run
ansatz = Circuit(1, 1); ansatz.ry(0, param(0))
H = Observable([("Z", 1.0)])
with NoiselessSim(seed=1) as sim, SPSA([0.8], max_evals=80, seed=1) as opt, VQE(ansatz, H, opt) as alg:
    rep = run(alg, sim)
    print(f"E = {rep.values[0]:.4f}, theta = {rep.values[1]:.4f}, flags = {rep.flag_names}")
```

Runnable examples: [py_quickstart.py](../examples/py_quickstart.py) · [py_fault_tolerant_vqe.py](../examples/py_fault_tolerant_vqe.py) · [py_ourense_qkernel.py](../examples/py_ourense_qkernel.py) · [py_gpu_quickstart.py](../examples/py_gpu_quickstart.py) · [py_gpu_all_algorithms.py](../examples/py_gpu_all_algorithms.py).

## 1. `_abi.py` — Library Loader & ABI Safety

- Loads `libhyq` from `$HYQ_LIB` or `<repo>/build/libhyq.{dylib,so}` (including `build/*/`).
- Requires an LP64 platform (8-byte pointers and `size_t`).
- Asserts exact `sizeof` for all 30 ABI structs at import time (`ImportError` on mismatch).
- Probes `hyq_ref_statevector_new(1)` at import to verify runtime `LIB_ABI == HYQ_ABI` (`3`).
- Re-exports all C enum/flag integer constants (`HYQ_OK`, `HYQ_E_*`, `HYQ_H`..`HYQ_PAULI_ROT`, `HYQ_SIM_*`, `HYQ_NOISE_*`, `HYQ_2Q_*`, `HYQ_CP_*`, `HYQ_OVERROT_*`, `HYQ_ZNE_*`, `HYQ_COMPILER_*`, `HYQ_DD_*`, `HYQ_KERNEL_*`), `GATES`, `STATUS_NAMES`, `COMPILER_RUN_ADDR`, and helpers `c_string`, `doubles`, `check_int`, `check_float`, `fill_options`.

## 2. `hardware.py` — Calibration Loader

| Symbol | Signature / Purpose |
|---|---|
| `Hardware` | Validated `hyq_hardware` wrapper with pinned backing arrays (`ptr`, `struct`, `name`, `nqubits`, `npairs`, `native_mask`). Rejects unknown keys outside the 21-key whitelist, bools in numeric slots, non-finite values, out-of-range physical parameters, duplicate directed couplers, or forbidden `native_mask` bits (`>= 17`). |
| `Hardware.from_json(path)` | Reads `hardware.json` (accepts file or directory path). |
| `load(path)` | Module-level alias for `Hardware.from_json(path)` (submodule helper in `hyq.hardware`, not in top-level `hyq.__all__`, where `Hardware.from_json` is re-exported). |

Constants: `KEYS`, `REQUIRED`, `QUBIT_ARRAYS`, `PAIR_ARRAYS`, `OPTIONAL_ARRAYS`, `RANGES`, `NATIVE_GATE_BITS`, `ALLOWED_MASK`.

## 3. `backends.py` — Ownership, Simulators, Wrappers & QPU Adapter

All C-backed objects inherit from `Handle`, which implements borrow counting, deferred C `destroy`, logical `close()`, context-manager protocol (`__enter__`/`__exit__`), and `__del__`.

| Class / Function | Signature / Role |
|---|---|
| `Handle` | Base lifecycle manager (`closed`, `close()`). Closing a borrowed dependency marks it closed immediately while deferring C free until the last borrower exits. |
| `Backend(Handle)` | Owns one `hyq_backend *` (`ptr`, `error()`, `run_raw(request_ptr)`). `eval_averages(circ, observables, *, theta=None, tail=None, fold=1, shots=0, req_id=1)` -> `(means, variances, flags, cost)`; `eval_counts(circ, *, theta=None, tail=None, fold=1, shots=1024, req_id=1)` -> `({bitstring: count}, flags, cost)`. Both accept `Circuit`, raw pointer, or `CircuitSnapshot`; reject non-finite `theta` (`HYQ_E_ARG`) and non-finite bound angles (`HYQ_E_NUMERIC`, Trap `#48`). Single-item requests run at position `0`, so seeded shot noise replays bit-identically only if the captured item was also at position `0` (exact `shots=0` always agrees). |
| `RefStatevector(seed=1)` | Pure-C99 reference statevector (`hyq_ref_statevector_new`). |
| `NoiselessSim(method=HYQ_SIM_NATIVE_SV, nthreads=0, seed=1)` | `hyq_sim_noiseless_new`. |
| `Compiler(hw, **options)` | Owns one `hyq_compiler *` (`handle`, `error()`); pins `hw`. Adds `compile_snapshot(circ, *, tail=None, fold=1, twirl_instance=0, theta=None, include_qasm3=False) -> NativeSnapshot`, `layout(circ, *, tail=None) -> list[int]`, `to_qasm3(circ, *, tail=None, fold=1, twirl_instance=0, theta=None) -> str`, and `draw(circ, *, tail=None, fold=1, twirl_instance=0, theta=None, output="auto", **kw)`. |
| `NoisySim(hw, compiler=None, seed=1, **sim_options)` | `hyq_sim_noisy_new`, passing C `COMPILER_RUN_ADDR` directly (no Python trampoline). |
| `ZNE(inner, folds=(1, 3, 5), kind=HYQ_ZNE_RICHARDSON)` | `hyq_zne_new` wrapper borrowing `inner`. |
| `ReadoutFix(inner, ro_u, ro_d, nqubits)` | `hyq_readout_fix_new` wrapper borrowing `inner`. Length-checks `ro_u` and `ro_d`. |
| `Record(inner, log_path)` | `hyq_record_new` wrapper (truncates existing file on open). |
| `Replay(log_path, fallback=None)` | `hyq_replay_new` wrapper; `fallback` may be `None`. |
| `promote_log(part, log) -> bool` | Atomically replaces `log` with `part` via `os.replace` only if `part` is strictly larger. |
| `PythonQpuBackend(executor, quote=None, max_retries=0, transient=(TransientBackendError,), name="PythonQpuBackend")` | Python-implemented `hyq_backend`. Catches all exceptions into a persistent 512-byte error buffer (returning `HYQ_E_BACKEND`), validates reply payloads against the request, retries `transient` exceptions up to `max_retries`. |
| `TransientBackendError` | Retryable exception recognized by `PythonQpuBackend`. |
| `ItemResult` | Dataclass: `status`, `flags`, `mean`, `var`, `keys`, `counts`, `state`. |
| `Request` | Read-only view of `hyq_request` passed to `executor` (`id`, `nitems`, `item(i)`, `total_shots()`). |
| `copy_reply(request, reply_ptr)` | Deep-copies a C `hyq_reply` into `(list[ItemResult], Cost)`. |
| `forward_to(backend)` | Returns an executor callable forwarding requests to a C `Backend`. |

## 4. `algorithms.py` — Problem Builders, Optimizers, Algorithms & Drive Loops

| Class / Function | Signature / Role |
|---|---|
| `ARITY` | Dict mapping each gate name (`"H"`..`"PAULI_ROT"`) to `(n_qubits, n_angles)`. |
| `param(index, scale=1.0, shift=0.0)` | Returns affine angle tuple `(index, scale, shift)` bound to `theta[index]`. |
| `Circuit(nqubits, nparams=0)` | Mutable gate builder with dynamic lowercase gate methods (e.g. `.h(0)`, `.ry(0, param(0))`, `.cx(0, 1)`, `.pauli_rot(t, x=..., z=...)`). Freezes to a blake2b 63-bit content-hashed `hyq_circuit` on first `.ptr` / `.id` access. Inspection (does not freeze): `snapshot(theta=None, tail=None) -> CircuitSnapshot`, `draw(output="auto", theta=None, tail=None, **kw)`, `_repr_svg_() -> str`. |
| `pauli_label(label) -> (x, z)` | Parses Qiskit-order Pauli string (`label[-1 - q]` acts on qubit `q`). |
| `Observable(terms)` | Real-weighted Pauli sum accepting `(label, coeff)` or `(x, z, coeff)` tuples. |
| `Csr(nrows, ncols, row_ptr, col_ind, values)` | Validated, pinned `hyq_csr`; also provides `Csr.from_dense(rows)`. |
| `HyqOpt(x0, **options)` | Base optimizer handle (`ask()`, `tell(values, variances=None)`, `best()`, `error()`, `ptr`). |
| `SPSA`, `CMAES`, `COBYLA` | Subclasses of `HyqOpt` wrapping `hyq_{spsa,cmaes,cobyla}_new`. |
| `Algorithm(Handle)` | Base algorithm handle (`ptr`, `error()`, `report(cost=None)`). |
| `VQE(ansatz, H, opt, **options)` | Wraps `hyq_vqe_new`; borrow-counts `opt`. |
| `VQLS(A, b, **options)` | Wraps `hyq_vqls_new`; checks `len(b) == A.nrows`. |
| `SKQD(H, ref_prep, symmetries=(), **options)` | Wraps `hyq_skqd_new`; `symmetries` is a sequence of `(mask, popcount)` pairs. |
| `RTQKLS(A, b_prep, **options)` | Wraps `hyq_rtqkls_new`. |
| `HHL(A, b_prep, **options)` | Wraps `hyq_hhl_new`. |
| `QKernel(feature_map, X, y=None, sample_weights=None, **options)` | Wraps `hyq_qkernel_new`; validates row count, `nparams`, `len(y)`, and `len(sample_weights)`. |
| `QAOA(nqubits, cost_H, opt, *, depth_p=2, mixer_kind=HYQ_QAOA_MIXER_X, init_bitstring=0, shots_per_eval=0, final_sample_shots=0, seed=1)` | Wraps `hyq_qaoa_new` ([qaoa.h](../include/hyq/qaoa.h)); checks `opt.n == 2 * depth_p`, borrow-counts `opt` (Trap #38), and exposes `unpack(report) -> dict` (`best_expected_cost`, `best_bitstring`, `best_sampled_cost`, `gamma`, `beta`). Also exports `HYQ_QAOA_MIXER_X`, `HYQ_QAOA_MIXER_XY_RING`, `HYQ_QAOA_MAX_DEPTH`, and `HyqQaoaOptions` (import-time layout check against `struct_size`). |
| `qaoa_eval_cost(nqubits, cost_H, bitstring) -> float` | Wraps `hyq_qaoa_eval_cost`; raises `ValueError` if C returns `NAN`. |
| `run(alg, backend, budget=None) -> Report` | Calls C `hyq_run` (`budget` may be `None`, a dict with `max_circuits`/`max_shots`/`max_seconds`, or `HyqBudget`). Raises `HyqError` on `rc < 0`. |
| `run_python_loop(alg, backend, budget=None) -> Report` | Pure-Python mirror of `hyq_run` reproducing ABI checks, quoting, pre/post budget checks, reply validation, and `uint64` overflow checks. |

## 5. `report.py` — Results & Errors

| Symbol | Details |
|---|---|
| `FLAG_NAMES` | Maps `HYQ_FLAG_*` bits to `"EXACT"`, `"NOISELESS"`, `"MITIGATED"`, `"SYNTHETIC_SHOTS"`, `"ZNE_FALLBACK"`. |
| `Cost` | Dataclass: `circuits`, `shots`, `two_qubit_gates`, `seconds`; `Cost.from_c(c)`. |
| `Report` | Dataclass: `converged`, `flags`, `error`, `problem_size`, `quantum_size`, `values`, `cost`. Properties: `flag_names`, `qpu_equivalent` (`False` if `EXACT` or `SYNTHETIC_SHOTS` set). JSON methods: `to_dict()`, `to_json(indent=2)` (`allow_nan=False`), `from_json(text)` (rejects `NaN`/`Infinity`). |
| `HyqError(rc, message="", cost=None)` | `RuntimeError` subclass carrying `.rc`, `.message`, and `.cost` accumulated before failure. |

## 6. `draw.py` & `tap.py` — Circuit Drawing & Interception (`r020a`)

Stdlib-only core (`matplotlib` is imported lazily only by `draw_mpl`). `hyq.draw` is a callable module (`_DrawModule`): `hyq.draw(snap, output)` equals `hyq.draw.draw(snap, output)`.

| Symbol | Signature / Role |
|---|---|
| `draw` / `draw.draw` | `draw(snap, output="auto", **kw)` — `output`: `"text"`, `"svg"`, `"mpl"`, or `"auto"` (`SvgDrawing` in IPython/Jupyter, else text). |
| `draw_text` | `draw_text(snap, *, fold_width=80, show_params=True, show_idle=False) -> str`. |
| `draw_svg` | `draw_svg(snap, *, show_params=True, show_idle=False, max_cols=None, title=None) -> str`. |
| `draw_mpl` | `draw_mpl(snap, *, ax=None, figsize=None, show_params=True, show_idle=False, ...)` — lazy optional `matplotlib`. |
| `AngleExpr`, `AffineAngle`, `OpRecord` | Immutable angle/operation records (`eval(theta=None)`, `is_constant`, `twirled`, `is_dd`, `is_folded`, `pauli`). |
| `CircuitSnapshot`, `NativeSnapshot` | Deep-copied logical/compiled snapshots (readable after handles close). Constructors: `from_circuit`, `from_hyq_circuit_ptr`, `from_native_ptr`; `to_c()` rebuilds a `CCircuit` keeping its original `id`. Both expose `depth`, `gate_counts`, `two_qubit_count`, `draw`, `draw_text`, `draw_svg`, `draw_mpl`, `_repr_svg_`; `NativeSnapshot` adds `total_idle_us`, `dd_count`, `folded_count`, `twirled_count`. |
| `CircuitTap` | `CircuitTap(inner, *, compiler=None, sample="unique", max_circuits=8, seed=42, include_qasm3=False)` — pass-through `PythonQpuBackend` (`sample`: `"unique"|"first"|"random"`). Borrows `inner` and optional `compiler` (Trap `#38` borrow-counting). Properties/methods: `.circuits`, `.native`, `.results`, `.observables`, `.compile_errors`, `.summary()`, `.show(output="auto", native=False, **kw)`. |
| `peek_circuits` | `peek_circuits(alg, *, compiler=None, max_circuits=4, include_qasm3=False) -> list` — calls `alg->next()` once (advances `alg`, so run a fresh algorithm afterwards). Returns `[CircuitSnapshot]` or `[(CircuitSnapshot, NativeSnapshot)]`. |

```python
from hyq import CircuitTap, run
with CircuitTap(sim, compiler=comp, sample="unique", max_circuits=4) as tap:
    rep = run(alg, tap)
    drawings = tap.show(native=True)  # readable even after sim/comp/tap close
```

## 7. `gpu.py` — CUDA GPU Simulator Backends (`r021a`)

Stdlib-only wrapper around [gpu.h](../include/hyq/gpu.h), re-exported from `py/hyq/__init__.py`. Asserts `sizeof(HyqGpuInfo) == 176`, `total_vram_bytes.offset == 32`, and `name.offset == 48` at import time.

| Symbol | Signature / Role |
|---|---|
| `HAVE_GPU_SYMBOLS` | `bool` — `False` if the loaded `libhyq` predates `r021a`. |
| `HyqGpuInfo` | `ctypes.Structure` mirror of `hyq_gpu_info` (`176` bytes on LP64). |
| `GpuInfo` | Frozen dataclass: `available`, `device_count`, `device_id`, `compute_capability`, `total_vram_bytes`, `free_vram_bytes`, `name`. |
| `gpu_available()` | `-> bool`; `True` iff CUDA was compiled in and at least one device is usable. |
| `gpu_info(device_id=0)` | `-> GpuInfo`; on CPU-only builds device `0` returns `available=False`. |
| `GpuNoiselessSim(method=HYQ_SIM_NATIVE_SV, device_id=0, seed=1)` | Drop-in `Backend` for `NATIVE_SV` (`1..26Q`), `PTM_PAULI` (`1..13Q`), or `SUPEROP_2N` (`1..13Q`). Raises `HyqError(HYQ_E_UNSUPPORTED)` on CPU-only builds. |
| `GpuNoisySim(hw, compiler=None, device_id=0, seed=1, **sim_options)` | Drop-in `Backend` for `PTM_PAULI`/`SUPEROP_2N` (`1..13Q` active) or `TRAJECTORIES` (`1..24Q` active). Uses C `COMPILER_RUN_ADDR` directly and borrow-counts `compiler` (Trap `#38`). Raises `HyqError(HYQ_E_MEMORY)` if VRAM minus `128 MiB` reserve is insufficient. |
