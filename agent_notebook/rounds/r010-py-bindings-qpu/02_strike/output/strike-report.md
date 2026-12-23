# r010 · `02_strike` report: `py/hyq` bindings and the Python QPU adapter (Claude Opus Hitman)

**Files:**
- `py/hyq/__init__.py`, `py/hyq/_abi.py`, `py/hyq/hardware.py`, `py/hyq/backends.py`, `py/hyq/algorithms.py`, `py/hyq/report.py`
- `py/tests/test_py_bindings.py`

Nothing outside `py/` was touched. The code is stdlib-only and runs on Python ≥ 3.9 (tested on 3.9.6, 3.10.12 and 3.12.0). `check_boundaries` is clean and there are no banned words.

**Verdict: `pass`.** `make all && make test-py` gives **102 checks / 0 failures** on Air, laptop-01 (Linux GCC + OpenMP) and laptop-02 (macOS Clang).

## 1. Design

- **`_abi.py`**
  - **Loader:** `$HYQ_LIB`, else `<repo>/build/libhyq.{dylib,so}`, else `build/*/`. If none is found it raises `RuntimeError` listing the paths it tried.
  - **Structs:** ctypes mirrors of all 30 structs. Every `sizeof` is checked at import, along with LP64, and a mismatch raises `ImportError`.
  - **Runtime ABI check:** libhyq exports no version symbol, so the `abi` field of a live C vtable (`hyq_ref_statevector_new`) must equal 3.
  - **Mixed-width pointers** are typed exactly:
    - `csr.row_ptr` is `size_t*` and `col_ind` is `int32_t*`;
    - `hardware.pairs` is `int32_t*`;
    - `native.op_flags` is `uint32_t*`;
    - ZNE `folds` is `int32_t*`;
    - `REPORT_FN` takes `hyq_report*`.
  - **Callbacks:**
    - `ERR_FN = CFUNCTYPE(c_void_p, c_void_p)` returns an address, never a temporary `bytes`.
    - `compile_cb` is typed `c_void_p` and receives `cast(lib.hyq_compiler_run, c_void_p)`, so no Python trampoline sits on the compile path.
- **`hardware.py`**
  - **Keys:** an exact 21-key whitelist; unknown or missing keys raise `ValueError`.
  - **Numbers:** `bool` is rejected on every scalar and array element, and non-finite values are rejected.
  - **Native gates:** `native_gates` must match `native_mask` (enum H = 0 .. RZZ = 16). PAULI_ROT and bits ≥ 18 are forbidden.
  - **Array lengths:** `nq`, `2·npairs`, `npairs`, `16·nq` and `256·npairs`. Pair indices must be in range and distinct.
  - **Strings:** UTF-8 byte limits of 63 (name) and 31 (timestamp), with no NUL.
  - **Lifetime:** every ctypes array is pinned on the `Hardware` object.
- **`backends.py`**
  - **Handles:** `RefStatevector`, `NoiselessSim`, `Compiler`, `NoisySim`, `ZNE`, `ReadoutFix`, `Record` and `Replay`. Each offers `close()`, context-manager use and an idempotent `__del__`.
  - **Borrowing:** C wrappers borrow their inner backend, compiler and hardware, so the Python wrapper pins them (`_inner`, `_fallback`, `_compiler`, `_hw`).
  - **`PythonQpuBackend(executor, quote=None, max_retries=0)`:**
    - `_run` and `_quote` are wrapped completely in `try/except Exception`. They write `Type: text` into a persistent 512-byte `create_string_buffer` and return `HYQ_E_BACKEND`.
    - The four `CFUNCTYPE` closures, `_reply`, `_results` and the per-item payload arrays stay pinned until the next `run()` or `close()`.
    - `TransientBackendError` is retried up to `max_retries` times.
    - `repr()` never shows executor internals.
  - **`forward_to(backend)`** and **`copy_reply`** deep-copy a C reply. Copied sizes:
    - mean/var: `nobs`;
    - keys/counts: `nkeys`;
    - state: `2·2^n`.
- **`algorithms.py`**
  - **Builders:**
    - `Circuit` takes gate methods plus `param(i, scale, shift)`. It freezes on first `.ptr`, and its `id` is a 63-bit non-zero blake2b content hash.
    - `Observable` takes Qiskit-order labels or `(x, z, c)` triples.
    - `Csr` can be built from a dense matrix.
  - **Optimizers:** `SPSA`, `CMAES` and `COBYLA` handles with Python `ask`/`tell`/`best`.
  - **Algorithms:** `VQE` (pins its borrowed optimizer), `VQLS`, `SKQD`, `RTQKLS`, `HHL` and `QKernel`. Every input array is pinned.
  - **`run()`** calls C `hyq_run`.
  - **`run_python_loop()`** steps the same vtables from Python:
    1. `next`;
    2. `quote`, or the header default (`nitems`, Σ shots);
    3. the budget check, with 0 meaning unlimited, before `run`;
    4. `run`, then the reply-id/nitems check, the `cost.seconds` finite and ≥ 0 check, and uint64 cost accumulation;
    5. `feed`.
  - **Errors** are raised as `HyqError(rc, message, cost)`.
- **`report.py`:** `Report` and `Cost` dataclasses. The JSON form is `allow_nan=False` and round-trips bitwise (repr floats). It holds only numeric results.

## 2. Kill-gate results

### Gate 1: ABI (30/30)

| struct | bytes | struct | bytes | struct | bytes |
|---|---|---|---|---|---|
| `hyq_angle` | 24 | `hyq_backend` | 48 | `hyq_cobyla_options` | 32 |
| `hyq_op` | 104 | `hyq_report` | 48 | `hyq_compile_options` | 48 |
| `hyq_circuit` | 32 | `hyq_alg` | 56 | `hyq_sim_options` | 64 |
| `hyq_pauli` | 24 | `hyq_budget` | 24 | `hyq_csr` | 40 |
| `hyq_observable` | 16 | `hyq_hardware` | 224 | `hyq_vqe_options` | 32 |
| `hyq_item` | 56 | `hyq_native` | 112 | `hyq_vqls_options` | 56 |
| `hyq_request` | 24 | `hyq_opt` | 56 | `hyq_symmetry_rule` | 16 |
| `hyq_cost` | 32 | `hyq_spsa_options` | 64 | `hyq_skqd_options` | 56 |
| `hyq_result` | 56 | `hyq_cmaes_options` | 48 | `hyq_rtqkls_options` | 56 |
| `hyq_reply` | 56 | | | `hyq_hhl_options` | 48 |
| | | | | `hyq_qkernel_options` | 72 |

`HYQ_ABI` is 3 in the header, in the bindings and in the live library vtable.

### Gate 2: C `hyq_run` vs Python `run_python_loop`

Compared bitwise with `struct.pack('<d')` on `values[]` and `error`, plus `flags`, `converged`, sizes and `cost.{circuits, shots, two_qubit_gates}`. Backend: `RefStatevector(7)`.

| Algorithm | nvalues | circuits | shots | flags | values[0] (Air) | C == Python |
|---|---|---|---|---|---|---|
| VQE (SPSA, 500 shots/group) | 3 | 82 | 41,000 | 2 | 0.75 | identical |
| VQLS (2×2 CSR, exact) | 2 | 14 | 0 | 3 | 0.571428680155228 | identical |
| SKQD (K = 3, 500 shots/step) | 2 | 3 | 1,500 | 2 | −1.28062484748657 | identical |
| RTQKLS (1000 shots/circuit) | 12 | 42 | 42,000 | 2 | 0.30997757762625966 | identical |
| HHL (2000 shots) | 9 | 9 | 18,000 | 2 | 0.0023888888888888887 | identical |
| QKernel (SVM, 300 shots/entry) | 2 | 14 | 4,200 | 2 | 1.0930358086966603 | identical |

Further checks in the same gate:
- VQE driven by CMA-ES and by COBYLA is also bitwise identical.
- On the budget path, both loops return `HYQ_E_BUDGET` before the request that would exceed `max_circuits = 9`, with identical cost.

### Gate 3: crash/timeout resume

Scenario: the counting `PythonQpuBackend` runs inside `Record`. The reference VQE run issues 21 requests.

- **Crash:** a simulated `TimeoutError` on request 10 makes `hyq_run` return `HYQ_E_BACKEND`, and the exception text reaches `HyqError.message`. Nine requests had completed.
- **(A) `Replay(log, fallback=live_qpu)`:** 9 requests come from the log and 12 go live.
  - The completed and resumed id sets are disjoint.
  - The live id sequence over crash plus resume equals the reference sequence, so every request ran exactly once.
  - Report and cost are bitwise equal to the uninterrupted run.
- **(B) `Record(Replay(log, live), log.part)` + `os.replace`:**
  - The replay opens while the crashed `Record` is still open, which simulates an unclean stop and relies on per-request flushes.
  - The result is bitwise equal.
  - The merged log then replays alone, with no fallback and no live calls.
- **Callbacks:**
  - An executor exception gives rc < 0 through both loops.
  - `error()` still returns the text after `gc.collect()`, and after `close()` it returns a safe message.
  - A `quote` exception gives rc < 0 with the `ZeroDivisionError` text.
- **Transient errors:** with `max_retries = 2` the run is bitwise equal to the reference. Once retries are exhausted it returns `HYQ_E_BACKEND`.
- **Credentials:** a credential held by the executor is absent from the report JSON, the backend `repr` and the log.

### Gate 4: hardware.json

- **The 3 configs load** with masks ourense 6722, heron 74306 and eagle 16962.
- **15 malformed tables raise `ValueError`:**
  - unknown key;
  - `bool` `nqubits`, `bool` `virtual_rz`, `bool` array element;
  - mask/gates mismatch, PAULI_ROT, mask bit 18;
  - 64-byte ASCII name, 64-byte UTF-8 name, 32-byte timestamp;
  - short `T1`, odd `pairs`, missing `T1`, NaN `eps1`.
- **A 62-byte UTF-8 name is accepted.**
- **Calibration policy on ourense:** `CP_STRICT` gives `HYQ_E_CALIBRATION`; `CP_CLIP_AER` gives `HYQ_OK`.

### Gate 5: full stack, Blank et al. 5Q `SWAP_CLASSIFIER`

Stack: `py → Compiler(ourense) → NoisySim(PTM_PAULI, CP_CLIP_AER, ourense) → QKernel(SWAP_CLASSIFIER, HELSTROM)`, with M = 2 training points, 1 feature qubit, n_c = 1 (5 qubits) and 4 test points.

The contrast is the least-squares `a = <z, z_exact> / <z_exact, z_exact>`, against `RefStatevector` exact values.

| Arm | ⟨Z_a Z_l⟩ (4 test points) | Contrast a |
|---|---|---|
| exact (`RefStatevector`) | 0.3718, −0.3530, 0.4486, −0.4555 | 1 (reference) |
| noiseless (`NoiselessSim` NATIVE_SV) | same | **1.000000000000000** |
| noisy (ourense PTM_PAULI) | 0.3078, −0.2305, 0.3604, −0.3103 | **0.7428** (gate 0.5 < a < 0.95) |
| `ZNE(noisy, folds 1, 3, 5, Richardson)` | — | 0.8922 (MITIGATED; contrast partly restored) |

The noisy signs still classify all 4 test points correctly. `ReadoutFix` over the noisy simulator was also constructed and closed in the borrowed order.

## 3. Disclosures

1. **Error-path semantics of the Python loop.** `core/src` is do-not-load for this stage, so `run_python_loop` mirrors the header contract:
   - 0 means unlimited;
   - the budget is checked as quote plus accumulated cost before `run`;
   - the default quote is `nitems` and overflow-checked Σ shots;
   - the reply id and `cost.seconds` are validated.
   
   Parity is proven on the success path for all 6 algorithms and on the `HYQ_E_BUDGET` path. On other error paths, the Python loop reproduces the sign and status of the returned code, not necessarily the exact C error text. Per-item `status < 0` results are passed to `feed`, which is where the algorithms validate them.
2. **Cross-host values.**
   - Air and laptop-02 (both macOS arm64) print identical numbers.
   - laptop-01 (Linux x86_64 GCC) differs in the last ulps of VQLS `values[0]`, the SKQD `error`, and RTQKLS `values[0]` (libm and FMA differences in the C library).
   - The gate is the C-vs-Python bitwise identity on each host, and that holds on all three.
3. **`cost.seconds`** is a wall timer and is excluded from parity, as the brief says. Replayed requests report the logged seconds.
4. **Gate 5 noisy arm.** It uses `shots_per_entry = 0`: the analytic noisy expectation of the PTM simulator, flagged `EXACT`. The contrast is therefore a property of the noise model, free of shot noise, and the result is not presented as a QPU-equivalent sampled estimate.
5. **`hyq_record_new` truncates** its log (`"w"`). The documented resume pattern is `Replay(log, fallback)`, or `Record(Replay(log, fallback), log + ".part")` followed by `os.replace`, as exercised in gate 3 (B).
6. **`Circuit` freezes** on first use by C, because its id is a content hash and backends cache by id. Calling `add()` afterwards raises.

## 4. Runs
- [laptop-01: Linux GCC + OpenMP, Python 3.10.12, `make all && make test-py` 102/0](../../../../../runs/20261223T235033Z-laptop-01-py-gcc/summary.md)
- [laptop-02: macOS Clang, Python 3.9.6, `make all && make test-py` 102/0](../../../../../runs/20261223T235033Z-laptop-02-py-clang/summary.md)
- Air (local, Python 3.12.0): `make all && make test-py` 102/0; `python3 _tools/check_boundaries.py` clean.
