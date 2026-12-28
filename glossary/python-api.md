# Python API (`py/hyq/`)

Stdlib-only `ctypes` bindings for the frozen C99 ABI (`HYQ_ABI = 3`).
Sources: [_abi.py](../py/hyq/_abi.py), [adaptive.py](../py/hyq/adaptive.py), [algorithms.py](../py/hyq/algorithms.py), [ansatz.py](../py/hyq/ansatz.py), [backends.py](../py/hyq/backends.py), [cal.py](../py/hyq/cal.py), [cut.py](../py/hyq/cut.py), [cut_ffsim.py](../py/hyq/cut_ffsim.py), [dqe.py](../py/hyq/dqe.py), [draw.py](../py/hyq/draw.py), [excited.py](../py/hyq/excited.py), [gpu.py](../py/hyq/gpu.py), [hardware.py](../py/hyq/hardware.py), [optimizers.py](../py/hyq/optimizers.py), [primitives.py](../py/hyq/primitives.py), [providers/__init__.py](../py/hyq/providers/__init__.py), [report.py](../py/hyq/report.py), [shadows.py](../py/hyq/shadows.py), [tap.py](../py/hyq/tap.py).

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

## 8. `shadows.py` — Classical Shadows (`r022a`)

Stdlib-only wrapper around [shadows.h](../include/hyq/shadows.h). Import-time layout check asserts `sizeof(HyqShadowEstimate) == 48`, `sizeof(HyqShadowRenyi2) == 80`, `sizeof(HyqShadowInfo) == 40`, and `HyqShadowRenyi2.purity.offset == 32`. Exposes `HAVE_SHADOW_SYMBOLS` and constants `HYQ_SHADOW_X`, `HYQ_SHADOW_Y`, `HYQ_SHADOW_Z`, `HYQ_SHADOW_BASES_AUTO`, `HYQ_SHADOW_BASES_SHARED`, `HYQ_SHADOW_BASES_INDEPENDENT`.

| Symbol | Signature / Role |
|---|---|
| `ShadowEstimate` | Frozen dataclass: `mean`, `var_mean`, `ci_low`, `ci_high`, `hits`, `flags`; property `std_error`. |
| `Renyi2Result` | Frozen dataclass: `s2_bits`, `purity_raw`, `purity_used`, `was_clamped`, `purity` (`ShadowEstimate`). |
| `sample_bases` | `sample_bases(nqubits, n_snapshots, seed=1) -> list[list[int]]` — keyed, exactly uniform `1`/`2`/`3` rows. |
| `ShadowData` | `Handle` owning `hyq_shadow_data *` (`nqubits`, `n_snapshots`, `reps`, `nnz`, `flags`, `.bases`, `.row(snap_idx)`). Constructors: `from_bitstrings(nqubits, bases, shots, flags=0)`, `from_counts(nqubits, bases, rows, flags=0)`. Estimators: `estimate_pauli(pauli, *, mom_k=1, alpha=0.05, ro_u=None, ro_d=None)`, `estimate_observable(obs, *, mom_k=1, alpha=0.05, ro_u=None, ro_d=None)`, `one_rdm(*, mom_k=1, ro_u=None, ro_d=None)`, `krdm(qubits, *, project_cptp=False, mom_k=1, ro_u=None, ro_d=None)`, `snapshot_factors(snap_idx, rep_idx=0)`, `purity(qubits, *, mom_k=1)`, `renyi2(qubits, *, mom_k=1, clamp_physical=True)`, `overlap(other, qubits, *, mom_k=1, shared_bases="auto")`, `reconstruct_dense(qubits, *, project_cptp=False)`. |
| `ShadowCollector` | `Algorithm` subclass: `ShadowCollector(circuit, *, theta=None, bases=None, n_snapshots=1000, reps=1, fold=1, seed=1, max_items_per_request=1024)`; method `take() -> ShadowData`. |
| `shadow_collect` | `shadow_collect(circuit, backend, *, theta=None, bases=None, budget=None, **options) -> ShadowData`. |

## 9. `primitives.py` — Hadamard-Test & SWAP-Test Primitives (`r022a`)

Stdlib-only wrapper around [primitives.h](../include/hyq/primitives.h). Import-time layout check asserts `sizeof(HyqPrimValue) == 72` and `HyqPrimValue.cost.offset == 40`. Exposes `HAVE_PRIM_SYMBOLS` and constants `HYQ_PRIM_BODY_ONLY`, `HYQ_PRIM_REAL`, `HYQ_PRIM_IMAG`, `HYQ_OVERLAP_CTRL_BOTH`, `HYQ_OVERLAP_CTRL_UDAG_U`.

| Symbol | Signature / Role |
|---|---|
| `OwnedCircuit` | `Handle` owning `hyq_owned_circuit *` (`.ptr`, `.nqubits`, `.nparams`, `.nops`, `.id`, `.ops`, `.to_circuit()`, `.draw(output="auto", theta=None, **kw)`). |
| `PrimValue` | Frozen dataclass: `value` (`complex`), `var_re`, `var_im`, `flags`, `cost` (`Cost`); property `std_error`. |
| `controlled` / `adjoint` | `controlled(U) -> OwnedCircuit`, `adjoint(U) -> OwnedCircuit`. |
| `hadamard_pauli` | `hadamard_pauli(prep, pauli, imag_part="real") -> OwnedCircuit`. |
| `hadamard_pauli_rot` | `hadamard_pauli_rot(prep, pauli, angle, imag_part="real") -> OwnedCircuit`. |
| `hadamard_unitary` | `hadamard_unitary(prep, U, imag_part="real") -> OwnedCircuit`. |
| `overlap_hadamard` | `overlap_hadamard(U_a, U_b, mode="ctrl_both", imag_part="real") -> OwnedCircuit`. |
| `matrix_element_pauli` | `matrix_element_pauli(U_a, U_b, pauli, imag_part="real") -> OwnedCircuit`. |
| `swap_test` / `destructive_swap` | `swap_test(U_a, U_b) -> OwnedCircuit`, `destructive_swap(U_a, U_b) -> OwnedCircuit`. |
| `destructive_swap_parity` | `destructive_swap_parity(n, counts) -> (mean, var_mean)`. |
| `multicopy_swap` | `multicopy_swap(U_a, U_b, n_copies=2) -> OwnedCircuit`. |
| `helstrom_classifier` | `helstrom_classifier(U_plus, U_minus, U_test, n_copies=1, weight_plus=0.5) -> OwnedCircuit`. |
| `eval_hadamard_unitary` | `eval_hadamard_unitary(prep, U, backend, *, theta=None, shots=0, fold=1, request_id=0) -> PrimValue`. |
| `eval_overlap` | `eval_overlap(U_a, U_b, backend, *, mode="ctrl_both", theta=None, shots=0, fold=1, request_id=0) -> PrimValue`. |
| `eval_matrix_element` | `eval_matrix_element(U_a, U_b, O, backend, *, theta=None, shots=0, fold=1, request_id=0) -> PrimValue`. |
| `eval_swap_test` | `eval_swap_test(U_a, U_b, backend, *, theta=None, shots=0, fold=1, request_id=0) -> PrimValue`. |
| `eval_destructive_swap` | `eval_destructive_swap(U_a, U_b, backend, *, theta=None, shots=0, fold=1, use_averages=True, request_id=0) -> PrimValue`. |
| `eval_multicopy_swap` | `eval_multicopy_swap(U_a, U_b, backend, *, n_copies=2, theta=None, shots=0, fold=1, request_id=0) -> PrimValue`. |
| `eval_helstrom` | `eval_helstrom(U_plus, U_minus, U_test, backend, *, n_copies=1, weight_plus=0.5, theta=None, shots=0, fold=1, request_id=0) -> PrimValue`. |

## 10. `ansatz.py` — Ansatz, Feature-Map & Extended Kernel Library (`r022b`)

Stdlib-only wrapper around [ansatz.h](../include/hyq/ansatz.h). Exposes `HAVE_ANSATZ_SYMBOLS` and import-time `struct_size` checks for all 5 option/spec structs.

| Symbol | Signature / Role |
|---|---|
| `hea` / `hea_nparams` | `hea(nqubits, layers=1, rot="ry_rz", entangler="cx", topology="linear", pairs=None, final_rot_layer=True) -> OwnedCircuit` (`hea_nparams` has the same signature, returns `int`). |
| `ry_cz` | `ry_cz(nqubits, nbonds=0, init_bitstring=0) -> OwnedCircuit` (Trap `#1` single-bond RY-CZ). |
| `np_fabric` / `np_fabric_nparams` | `np_fabric(nqubits, kind="givens", layers=1, init_bitstring=0) -> OwnedCircuit`; `np_fabric_nparams(nqubits, kind="givens", layers=1) -> int`. |
| `uccsd` / `uccsd_nparams` | `uccsd(n_modes, n_alpha, n_beta, spin_order="interleaved", variant="spin_conserving", trotter_steps=1, trotter_order=1, hf_override=0) -> OwnedCircuit`; `uccsd_nparams(n_modes, n_alpha, n_beta, spin_order="interleaved", variant="spin_conserving") -> int`. |
| `FeatureMap` | `FeatureMap(kind, nqubits, nfeatures=None, reps=1, rot_gate="ry", entanglement=None, trainable=False, weights=None, paulis=None)` — `.circuit` (`OwnedCircuit`), `.nparams`, `.npairs`, `.expand(X)`. |
| `QKernelExt` | `Algorithm` subclass: `QKernelExt(feature_map, X, y=None, mode="adjoint", task=None, sample_weights=None, **options)`. Modes: `adjoint`, `destructive_swap`, `swap_test`, `pqk_exact`, `pqk_shadow`, `helstrom`. |
| `prep_bitstring` | `prep_bitstring(nqubits, mask) -> OwnedCircuit`. |
| `prep_amplitudes` | `prep_amplitudes(vec) -> OwnedCircuit` (len `2^n`, `n = 1..16`). |
| `trotter_circuit` | `trotter_circuit(nqubits, H, dt, steps, order=2) -> OwnedCircuit`. |
| `qaoa_ansatz` | `qaoa_ansatz(nqubits, cost_H, depth_p=1, mixer="x", pairs=None, warm_c_star=None, init_bitstring=0) -> OwnedCircuit`. |
| `VQLSAnsatz` | `Algorithm` subclass: `VQLSAnsatz(A, b, ansatz, **options)` (caller real-valued ansatz). |

## 11. `excited.py`, `adaptive.py` & `providers/` (`r023a`–`r023c`)

Stdlib-only wrappers re-exported from `py/hyq/__init__.py` (`excited`, `adaptive`) and the `py/hyq/providers/` subpackage (provider SDKs load lazily inside transport constructors).

| Symbol | Module | Signature / Role |
|---|---|---|
| `gevp_solve` / `subspace_split` | `excited.py` | `gevp_solve(H, S, sv_tol=1e-8) -> (eigvals, eigvecs, cond_s)`; `subspace_split(report) -> (energies, sigmas)`. |
| `QSE` / `NOQKD` | `excited.py` | Subspace `Algorithm` subclasses (`.diagnostics() -> (kept_rank, cond_s)`). |
| `VQD` / `SSVQE` | `excited.py` | Variational excited-state `Algorithm` subclasses (`VQD.max_overlap() -> float`). |
| `QNG` / `VarQITE` | `adaptive.py` | Natural-gradient / McLachlan imaginary-time `Algorithm` subclasses (`metric="diag"|"block_diag"|"full"`, `.trajectory() -> list[float]`). |
| `ShadowAdapt` | `adaptive.py` | Shadow-screened ADAPT-VQE `Algorithm` subclass (`inner="cobyla"|"spsa"|"cmaes"|"qng"|"lbfgs_psr"|"adam_psr"|"rotosolve"|"spsa2"|"qnspsa"`, `.history()`, `.circuit() -> OwnedCircuit`). |
| `CloudQpuAdapter` | `providers/base.py` | `PythonQpuBackend` enforcing single `mitigation_owner` (`"hyq"` forces `optimization_level=0`, refuses `PROVIDER_MITIGATION_KEYS`; `"provider"` forbids `fold > 1`, folded/twirled/DD snapshots, `twirl_samples > 1`), QWC clique planning, manifest dedup, and retries. |
| `JobManifest` | `providers/manifest.py` | Durable SQLite (`WAL`, `synchronous=FULL`) or atomic JSON job store keyed by `compute_item_fingerprint` (`options_sha256`, content bytes, `-0.0 -> +0.0`, occurrence index). |
| `RateCard` / `CostEstimator` | `providers/base.py` | Pre-flight `CostQuote` estimator (`RateCard.preset(...)` illustrative 2025 snapshots). |
| `WarmStartPipeline` | `providers/base.py` | Local optimize -> pinned-layout cloud verify with `slice_physical_readout` when `cal_bundle` is supplied under `mitigation_owner="hyq"`. |
| `MockCloudTransport` | `providers/base.py` | Deterministic local queue emulator with `SimulatedCrash` injection, poll ticks, optional physical readout error, and fingerprint-seeded counts. |
| `translate_item` / `emit_qasm3` | `providers/translate.py` | Exact IR lowering (`TranslatedCircuit`, `IROp`), `check_readout_layout`, `lower_native`, `lower_to_cx`, `fold_two_qubit`, OpenQASM 3 rendering. |
| `IbmRuntimeAdapter`, `BraketAdapter`, `IonQAdapter`, `IqmAdapter` | `providers/__init__.py` | Lazy-loaded cloud adapters (`get_provider(name, **kw)` also accepts `"mock"`). |

## 12. `optimizers.py` — Gradient, Derivative-Free & Circuit-Aware Optimizers (`r025a`–`r025c`)

Stdlib-only wrapper around [opt_ext.h](../include/hyq/opt_ext.h) and [grad.h](../include/hyq/grad.h), re-exported from `py/hyq/__init__.py` (`hyq.optimizers`). Import-time `_layout_check()` verifies 15 structs (12 options structs via `*_options_init()` `struct_size` + `HyqGradOpt` 56 B, `HyqParamSpectrum` 32 B, `HyqGradEvalInfo` 64 B). Strict Trap `#38`/`#47` parsing locks `owns_inner`/`owns_grad_opt` in `_HIDDEN` and rejects `str`/`bytes`/`bytearray`/`memoryview` parameter vectors.

| Symbol | Signature / Role |
|---|---|
| `HAVE_OPTIMIZER_SYMBOLS` | `bool` — `False` if the loaded `libhyq` predates `r025a`/`r025b`. |
| `GradOpt` | `Handle` owning `hyq_grad_opt *` (`.ask() -> (rc, x, need_value, need_grad)`, `.tell(value, value_var, grad, grad_var)`, `.best()`, `.error()`). Borrowed by `FDGradOpt`, `PSROpt`, `GradVQE`. |
| `Adam` / `AMSGrad` / `SGD` / `LBFGS` | `GradOpt` subclasses (`lr_schedule`: `"constant"|"cosine"|"inv_sqrt"`; `LBFGS` adds `lower`, `upper`, `line_search="strong_wolfe"|"armijo"`). |
| `SPSA2` / `Powell` / `NelderMead` | `HyqOpt` subclasses wrapping `hyq_{spsa2,powell,nelder_mead}_new`. |
| `FDGradOpt` / `PSROpt` | `HyqOpt` bridges borrowing a `GradOpt` (`mode="central"|"forward"`; `policy="strict"|"fallback_fd"`). |
| `RotosolveOpt` | `HyqOpt` for 3-point cosine (`R = 1`) / generalized DFT (`R >= 2`) coordinate minimization (rejects incommensurate parameters, Trap `#52`). |
| `QNSPSA` / `GradVQE` | `Algorithm` subclasses exposing `.trajectory()` (`QNSPSA` records `(E+ + E-)/2` per step; `GradVQE` records value-bearing requests). |
| `inspect_param_spectrum` | `inspect_param_spectrum(circuit) -> list[ParamSpectrum]`. |
| `eval_psr_gradient` | `eval_psr_gradient(ansatz, H, theta, backend, ...) -> PsrGradient` (one request, `1 + 2U` items). |
| `eval_fubini_study` | `eval_fubini_study(ansatz, theta, backend, *, metric="block_diag", overlap="adjoint", ...) -> FubiniStudy`. |

## 13. `dqe.py` — Dissipative Quantum Eigensolver (`r026b`)

Stdlib-only `ctypes` wrapper around [dqe.h](../include/hyq/dqe.h), re-exported from `py/hyq/__init__.py`. Import-time `_layout_check()` asserts `128 B` (`HyqDqeLindbladOptions`) and `88 B` (`HyqDqeLocalOptions`) against `*_options_init()`. Enforces Trap `#38`/`#47`/`#48` guards (borrowed inputs pinned, `bool`/`float` rejected for integer/enum fields, finite `init_theta` length-checked).

| Symbol | Signature / Role |
|---|---|
| `HAVE_DQE_SYMBOLS` | `bool` — `False` if loaded `libhyq` predates `r026a`. |
| `DQELindblad` | Mode A `Algorithm` (`filter="erf"|"gaussian"`, `split="strang"|"first"`, `eval_schedule="progressive"|"batch_all"|"final_only"`, `.history()`, `.circuit(checkpoint=-1) -> OwnedCircuit`). |
| `DQELocal` | Mode B `Algorithm` (`kick="cycle_support"|"first_qubit"`, `eval_schedule=...`, `.history()`, `.circuit(checkpoint=-1) -> OwnedCircuit`). |
| `dqe_lindblad_circuit` / `dqe_local_circuit` | Standalone parameter-free `OwnedCircuit` builders at `round_upto` / `steps_upto`. |
| `dqe_eval_round` | Single-request evaluator returning `{energy, energy_var, anc_jump_rate, total_qubits, flags, cost}`. |

## 14. `cut.py` & `cut_ffsim.py` — Circuit Cutting & Entanglement Forging (`r027b`)

Stdlib-only `ctypes` wrapper around [cut.h](../include/hyq/cut.h) (`py/hyq/cut.py`, `1,021` lines), re-exported from `py/hyq/__init__.py`, plus lazy optional `ffsim` adapter [py/hyq/cut_ffsim.py](../py/hyq/cut_ffsim.py) (`318` lines, `0` third-party imports at `import hyq`). Import-time `_layout_check()` asserts all `7` LP64 struct sizes (`72/80/48/80/88/104/72 B`) and field offsets.

| Symbol | Module | Signature / Role |
|---|---|---|
| `HAVE_CUT_SYMBOLS` | `cut.py` | `bool` — `False` if loaded `libhyq` predates `r027a`. |
| `CutPlan` / `PlanInfo` / `cut_auto_partition` | `cut.py` | Borrow-counted immutable `K`-block cut plan, metadata dataclass, and exact integer canonical partitioner. |
| `cut_eval_observable` / `cut_eval_matrix_element` / `cut_check_trace_psd` | `cut.py` | Track (b) evaluators (`CutEvalResult`, `PsdReport`). |
| `CutVQE` / `CutBlockVQE` | `cut.py` | `Algorithm` subclasses (`CutBlockVQE` `inner_opt="cobyla"` is a batched compass TR search, not Powell's simplex COBYLA; `polish_true_cost` validated as `bool`/`0`/`1`). |
| `forge_hop_ansatz_nparams` / `forge_hop_ansatz` / `forge_prep_phi_circuit` / `forge_solve_lambdas` / `forge_eval_energy` / `ForgedVQE` | `cut.py` | Track (a) entanglement forging builders, `SM.10` Jacobi solver, evaluator (`ForgeEvalResult`), and `Algorithm` subclass. |
| `MuxBackend` / `ParallelMultiQpuBackend` | `cut.py` | C `hyq_cut_mux_backend_new` wrapper and lane-aware Python `ThreadPoolExecutor` backend (`_bound_lanes` propagates calling-thread-bound status across shared-state lanes for SQLite `JobManifest` safety; `max_workers` counts calling thread). |
| `blocked_jw_from_fermion_tensors` / `hop_circuit` / `from_ffsim_hop_operator` / `occupations_to_bitstrings` / `xor_offset` / `compile_forged_subcircuits` | `cut_ffsim.py` | Lazy optional blocked-JW mapper, `ffsim 0.0.80`/`0.0.87` hop-operator duck-typer, sector bitstring helper, and `ForgedSubcircuit` compiler wrapper. |
