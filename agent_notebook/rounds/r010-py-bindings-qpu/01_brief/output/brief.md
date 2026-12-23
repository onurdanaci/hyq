# r010 Brief — `py/hyq` Thin Python Bindings & Fault-Tolerant QPU Adapter

**Target:** `py/hyq/{__init__,_abi,hardware,backends,algorithms,report}.py`, `py/tests/test_py_bindings.py`.
**Parallel safety:** touch ONLY `py/` (do NOT edit `CMakeLists.txt`, `Makefile`, `include/hyq/*.h`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`). Zero banned domain nouns (`epanet`, `wntr`, `pump`, `molecule`, `orbital`), even in comments/docstrings.
**Runtime:** **100% Python stdlib (`>= 3.9`, `from __future__ import annotations`)** — zero mandatory `numpy`, `scipy`, `matplotlib`, or `qiskit`. Zero numerical loops in Python.

## 1. Unified Library Loader & 30 LP64 `sizeof` Assertions (`py/hyq/_abi.py`)

- Load `os.environ.get("HYQ_LIB")` if set; else search `<repo>/build/libhyq.{dylib,so}` (then `hyq_shared` CMake build paths). Raise clear `RuntimeError` if missing.
- Verify `HYQ_ABI == 3` and assert all 30 LP64 `sizeof` values at import time:
  - `core.h`: `hyq_angle=24`, `hyq_op=104`, `hyq_circuit=32`, `hyq_pauli=24`, `hyq_observable=16`, `hyq_item=56`, `hyq_request=24`, `hyq_cost=32`, `hyq_result=56`, `hyq_reply=56`, `hyq_backend=48`, `hyq_report=48`, `hyq_alg=56`, `hyq_budget=24`.
  - `device.h`: `hyq_hardware=224`, `hyq_native=112`.
  - `opt.h` (inlined here): `hyq_opt=56` (`abi, self, ask, tell, best, error, destroy`), `hyq_spsa_options=64` (`struct_size, max_evals, a, c, alpha, gamma, A, seed`), `hyq_cmaes_options=48` (`struct_size, max_evals, pop_size, sigma0, tol, seed`), `hyq_cobyla_options=32` (`struct_size, max_evals, rhobeg, rhoend`). Prototypes: `hyq_{spsa,cmaes,cobyla}_options_init`, `hyq_{spsa,cmaes,cobyla}_new(nparams, x0, opts)`.
  - `compile.h` / `sim.h`: `hyq_compile_options=48`, `hyq_sim_options=64` (9 `c_int32` + 4B pad + `c_double` + `c_int32` + 4B tail pad).
  - `alg.h`: `hyq_csr=40`, `hyq_vqe_options=32`, `hyq_vqls_options=56`, `hyq_symmetry_rule=16`, `hyq_skqd_options=56`, `hyq_rtqkls_options=56`, `hyq_hhl_options=48`, `hyq_qkernel_options=72`.
- **Mixed-width traps:** `hyq_csr.row_ptr` = `POINTER(c_size_t)`, `col_ind` = `POINTER(c_int32)`; `hyq_hardware.pairs` = `POINTER(c_int32)` (`2*npairs`); `hyq_native.op_flags` = `POINTER(c_uint32)`; `hyq_zne_new(..., folds, ...)` = `POINTER(c_int32)`; `REPORT_FN` 2nd arg = `POINTER(HyqReport)`.

## 2. Strict Hardware JSON Loader (`py/hyq/hardware.py`)

- Exact 21-key whitelist for `hardware_configs/*/hardware.json`:
  `{device_name, calibration_timestamp, native_gates, native_mask, nqubits, npairs, virtual_rz, temperature_k, freq_ghz, T1, T2, T2star, eps1, t1, ro_u, ro_d, pairs, eps2, t2, gst_ptm1, gst_ptm2}`.
- Reject **any** unknown key with `ValueError`. If both `native_gates` and `native_mask` appear, verify bitmask parity against `core.h` gate enum (`HYQ_H=0 .. HYQ_RZZ=16`; `HYQ_PAULI_ROT=17` and `>= 18` forbidden in `native_mask`).
- Explicitly reject `isinstance(v, bool)` on every numeric scalar and array element (`bool` subclasses `int` in Python!). Validate array lengths (`nqubits`, `2*npairs`, `npairs`, `16*nqubits`, `256*npairs`) and UTF-8 byte lengths (`device_name <= 63`, `calibration_timestamp <= 31`) for NUL termination.
- Pin all `ctypes` backing arrays on the `Hardware` object so pointers in `hyq_hardware` remain live. Never log or serialize API credentials.

## 3. Backends, Wrappers & Fault-Tolerant Python QPU Adapter (`py/hyq/backends.py`)

- Wrappers with `close()`, context-manager (`__enter__`/`__exit__`), idempotent `__del__`, and borrowed-handle pinning (`self._inner`, `self._fallback`, `self._compiler`, `self._hw`): `RefStatevector`, `NoiselessSim`, `Compiler`, `NoisySim`, `ZNE`, `ReadoutFix`, `Record`, `Replay`.
- **Zero-trampoline `NoisySim`:** type `hyq_sim_noisy_new`'s `compile_cb` arg as `c_void_p` and pass `ctypes.cast(lib.hyq_compiler_run, c_void_p)` directly (never a Python `CFUNCTYPE` trampoline).
- **`PythonQpuBackend` (`hyq_backend` vtable in Python):**
  - Type `ERR_FN = CFUNCTYPE(c_void_p, c_void_p)` returning `ctypes.addressof(self._err_buf)` (`create_string_buffer(512)`), never a temporary `bytes` object (avoids dangling `const char *` UAF!).
  - Wrap `_run` and `_quote` completely in `try ... except Exception as exc:` writing `exc` into `self._err_buf` and returning `HYQ_E_BACKEND` (`-4`) — uncaught exceptions inside `CFUNCTYPE` otherwise silently return `0 == HYQ_OK`!
  - Pin all 4 `CFUNCTYPE` closures (`_cb_run`, `_cb_error`, `_cb_destroy`, `_cb_quote`) plus `_reply`, `_results`, and per-item payload arrays on `self` until next `run()` or `destroy()`.
  - Support optional `max_retries` / transient-error retry hook while surfacing hard timeouts/failures cleanly as `< 0`.
- **Exact `Record`/`Replay` resume contract:** `hyq_record_new` opens `log_path` with `"w"` (truncates existing files!) and flushes each completed `REQ` atomically. Resume crashed runs via `Replay(log_path, fallback=live_qpu)` directly OR `Record(Replay(log_path, fallback=live_qpu), log_path + ".part")` followed by atomic `os.replace` on completion.

## 4. Algorithms & Reporting (`py/hyq/algorithms.py`, `py/hyq/report.py`)

- Thin wrappers for all 6 algorithms (`VQE`, `VQLS`, `SKQD`, `RTQKLS`, `HHL`, `QKernel`) + `HyqOpt` (`SPSA`, `CMAES`, `COBYLA` — pinning borrowed `opt` on `VQE`) + `run(alg, backend, budget=None)` (calling C `hyq_run`) + `run_python_loop(alg, backend, budget=None)` (Python `next -> backend.run -> feed -> report` loop for parity testing).
- `Report` dataclass & JSON serializer (`report.py`) capturing `converged`, `flags`, `error`, `problem_size`, `quantum_size`, `values`, and `cost.{circuits, shots, two_qubit_gates, seconds}` (never credentials).

## 5. Kill-Gate (`py/tests/test_py_bindings.py`, `make test-py`)

1. All 30 LP64 `sizeof` assertions + `HYQ_ABI == 3` pass at import.
2. **Bitwise C `hyq_run` vs Python `run_python_loop` parity** (`struct.pack('<d', x)` on `values[]`, `error`, `flags`, `converged`, and `cost.{circuits, shots, two_qubit_gates}`, excluding walltimer `cost.seconds`) across **ALL 6 algorithms** (`VQE`, `VQLS`, `SKQD`, `RTQKLS`, `HHL`, `QKernel`).
3. **Simulated crash/timeout resume bitwise parity:** wrap a counting `PythonQpuBackend` inside `Record`, raise simulated timeout/crash mid-run (`rc < 0`), resume via `Replay(log_path, fallback=live_qpu)` (and `Record(Replay(...), part)` + `os.replace`), assert completed requests are NOT re-executed on `live_qpu` and final `Report` + `cost` match an uninterrupted run **bitwise**. Also test Python exception inside callback returning `< 0` and persistent `error()` text (no UAF/segfault).
4. **Strict `hardware.json` validation:** load `ibmq-ourense-2019-09-29`, `synthetic-heron-14q`, and `synthetic-eagle-14q`; verify unknown key, `bool` field, `native_mask` mismatch, and overlong `device_name` raise `ValueError`; confirm `ibmq-ourense` with `CP_STRICT` returns `HYQ_E_CALIBRATION` and `CP_CLIP_AER` returns `HYQ_OK`.
5. **Full-stack Blank et al. 5Q `SWAP_CLASSIFIER` end-to-end:** `py/ -> Compiler -> NoisySim(PTM_PAULI, CP_CLIP_AER, ibmq-ourense) -> QKernel` (`a = 1.0` noiseless exact vs noisy contrast decay `0.5 < a < 0.95`).
6. `make test-py` passes on Air, `laptop-01` (Linux x86_64 GCC + OpenMP), and `laptop-02` (macOS Clang); `python3 _tools/check_boundaries.py` clean.
