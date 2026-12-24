# RE-AUDIT #1 — PASS (`py/` @ `7325751`)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-24 · **Target:** Claude Opus Hitman re-strike 1 (`7325751`)
**Verdict:** **PASS.** **0 `BLOCKER`, 0 `MEDIUM`, 1 `NON-BLOCKING` note** (`[NEW-NB-1]`: per-item `status < 0` cost attribution in `run_python_loop` adds the failed batch's `rep->cost` before checking item statuses, whereas C `hyq_run` aborts before adding it; `rc` matches identically and the difference is disclosed in `strike-report.md:221`). **Dispute `R1.3` UPHELD** (`alg/src/vqe.c:90-98` emits `nobs = 1` per item in exact mode; `py/tests/test_polemos_py.py:308-315` updated to a genuine `nobs = 3` `HyqItem(kind=HYQ_AVERAGES, nobs=3)`).

| Host / Python | `make test-py` | `py/tests/test_polemos_py.py` |
|---|---|---|
| Air (macOS arm64, Python 3.12) | **`149/0`** | **`91 hold, 0 broken`** (exit 0) |
| `laptop-01` (Linux x86_64 GCC 11.4 + OpenMP, Python 3.10) | **`149/0`** | **`91 hold, 0 broken`** (exit 0) |
| `laptop-02` (macOS arm64 AppleClang 21, Python 3.9) | **`149/0`** | **`91 hold, 0 broken`** (exit 0) |

All original findings closed:
- `BLOCKER-1`–`BLOCKER-4`: `Handle` borrow refcounting + deferred C `destroy()` + direct C post-close refusal; exact length validation in `ReadoutFix`, `_publish`, `HyqOpt.tell`, `VQLS`, `QKernel`; ABI-arity gate dispatch (`ARITY`) + unused `op.a[0..2].param = -1`; `run_python_loop` + `_budget` parity on all error paths and cost accounting.
- `MEDIUM-1`–`MEDIUM-5`: `LIB_ABI != HYQ_ABI` checked before `destroy()`; `Hardware` physical bounds & JSON `null` optionals; unsigned `ctypes` range checks & `Csr` validation; `promote_log(part, log)` multi-crash safety; `strike-report.md` classical 1-NN control, full `cost` + `flags` + `qpu_equivalent` table, equal-shot-budget (`14,400` shots) ZNE $15.66\times$ variance penalty comparison, Gate 2 `-1.418034` context, and cross-host `cost` parity table.
- `NB-1`–`NB-2` closed (`_err_buf` reset on `HYQ_OK`; `parse_constant` rejecting JSON `NaN`/`Infinity`). `NB-3` accepted (harmless `-0.0` hash miss).

---

# `03_polemos` Cold Red-Team Audit — `r010-py-bindings-qpu` (`9eae0cc`)

**Verdict: `fail` (`4 BLOCKER`, `5 MEDIUM`, `3 NON-BLOCKING`).**
**Auditor:** Carbon (cold, read-only) + Neon (3-host empirical verification).
**Target:** commit `9eae0cc` archived cleanly to `/tmp/hyq_r010_audit` on Air, `laptop-01`, and `laptop-02`.
**Probe:** [`py/tests/test_polemos_py.py`](../../../../../py/tests/test_polemos_py.py) (stdlib only, Python >= 3.9).

## Empirical 3-Host Verification

| Host | Toolchain / Python | `make test-py` | `test_polemos_py.py` |
|---|---|---|---|
| Air (local macOS arm64) | Apple Clang 15, Python 3.12 | `102/0` | **`54 hold, 37 broken`** (exit 1) |
| `laptop-01` (Linux x86_64) | GCC 11.4 + OpenMP, Python 3.10 | `102/0` | **`53 hold, 38 broken`** (exit 1) |
| `laptop-02` (macOS arm64) | Apple Clang 21, Python 3.9 | `102/0` | **`53 hold, 38 broken`** (exit 1) |

*(Note: `close() while borrowed prevents C Use-After-Free: Compiler borrowed by NoisySim` passed on Air only by allocator luck — the freed `hyq_compiler` struct happened to remain uncorrupted/error-raised during that single call — while failing on both `laptop-01` and `laptop-02`. Every other probe failed identically across all 3 hosts.)*

---

## 1. Verified Invariants (What Holds)

- **`_abi.py` LP64 struct layouts & prototypes:** All 30 `ctypes.Structure` definitions match `include/hyq/{core,device,opt,compile,sim,alg}.h` byte-for-byte in both `sizeof` and every individual field `(offset, size)` — including `hyq_op` (`104 B`, `a[3]` at offset `16..88`, `x` at `88`, `z` at `96`), `hyq_sim_options` (`64 B`, 4 B pre-`double` alignment pad at `44..48` + 4 B tail pad at `60..64`), `hyq_csr` (`row_ptr = POINTER(c_size_t)`, `col_ind = POINTER(c_int32)`), `hyq_hardware.pairs = POINTER(c_int32)`, `hyq_native.op_flags = POINTER(c_uint32)`, `hyq_zne_new` arg 2 `POINTER(c_int32)`, `REPORT_FN` arg 2 `POINTER(HyqReport)`, `ERR_FN` restype `c_void_p`, and `HYQ_ABI == 3 == LIB_ABI`. Every bound C function has explicit `argtypes`/`restype`.
- **Zero third-party dependencies & Python `>= 3.9` compatibility:** Every file starts with `from __future__ import annotations`, uses `typing.Union`/`Tuple`/`Optional`/`List` at runtime (`py/hyq/algorithms.py:20`), contains zero numerical loops in Python, and imports zero third-party packages (`numpy`, `scipy`, `matplotlib`, `qiskit`).
- **`hardware.py` core checks:** Exact 21-key whitelist, unknown/missing key rejection, `isinstance(v, bool)` rejection across all 5 numeric scalars and all 13 numeric arrays, `NaN`/`+-Inf` rejection, `native_gates <-> native_mask` parity (`HYQ_PAULI_ROT = 17` and bits `>= 18` forbidden), UTF-8 byte caps (`<= 63`, `<= 31`) + embedded `\x00` rejection, post-construction caller mutation isolation, and zero credential serialization.
- **Zero-trampoline `NoisySim` & GC drop-inner-before-outer survival:** `NoisySim` passes `ctypes.cast(lib.hyq_compiler_run, c_void_p)` directly (`py/hyq/_abi.py:314,338`; `py/hyq/backends.py:134-137`) and pins `_hw`, `_compiler`, `_inner`, `_fallback`, and `VQE.opt` so dropping caller references + `gc.collect()` destroys outer before inner cleanly.
- **`PythonQpuBackend` `_err_buf` & retries:** `ERR_FN = CFUNCTYPE(c_void_p, c_void_p)` returns `ctypes.addressof(self._err_buf)` (`create_string_buffer(512)`), surviving `gc.collect()` without UAF and keeping multi-byte UTF-8 truncations NUL-terminated (`py/hyq/backends.py:261-267`). Exceptions in `_run` and `_quote` are caught and return `HYQ_E_BACKEND (-4)`. Transient retries do not double-count `Cost` or leave partial `_reply` pointers.
- **Domain boundaries:** Zero occurrences of banned domain nouns (`epanet`, `wntr`, `pump`, `molecule`, `orbital`) anywhere in `py/`.

---

## 2. Structured Audit Findings

### `[BLOCKER-1]` C Heap Use-After-Free (and Post-Close QPU Execution) When `.close()` Is Called on a Borrowed Handle
- **Citations:** `py/hyq/backends.py:55-60`, `py/hyq/backends.py:112-115`, `py/hyq/backends.py:130-169`, `py/hyq/backends.py:272-305`, `py/hyq/backends.py:337-340`; `py/hyq/algorithms.py:194-197`, `py/hyq/algorithms.py:263-267`.
- **Mechanism:** `ZNE`, `ReadoutFix`, `Record`, and `Replay` borrow `inner`/`fallback` (`hyq_backend *`); `NoisySim` borrows `compiler` (`hyq_compiler *`); `VQE` borrows `opt` (`hyq_opt *`). Pinning the Python object prevents GC collection, but calling `.close()` explicitly on the borrowed handle (or exiting `with Compiler(hw) as comp:` after creating `NoisySim(hw, comp)`) immediately invokes C `destroy()` and frees the C struct while the outer C wrapper still holds its raw pointer. Any subsequent `run(alg, outer)` / `outer.run_raw(...)` dereferences freed C heap memory (**Use-After-Free**).
- On `PythonQpuBackend`, `qpu.close()` (`py/hyq/backends.py:337-340`) sets `qpu._ptr = None` (`qpu.closed == True`), yet `_quote` (`:272`) and `_run` (`:282`) never check `self._ptr is None`, so `ZNE(qpu)` silently continues executing billable QPU requests on a closed `PythonQpuBackend`.
- **Fix:** Add borrow refcounting (`_retain()` / `_release()`) on `Backend`, `Compiler`, and `HyqOpt` (or reject `close()` while borrowed): defer C `destroy()` until all borrowers have closed so out-of-order `inner.close(); outer.close()` never UAFs, AND mark the handle logically closed so `run` / `run_raw` / `PythonQpuBackend._run` / `_quote` reject execution whenever the handle or any borrowed dependency is closed.

### `[BLOCKER-2]` Six Unvalidated Python-to-C Array Lengths Causing C Heap-Buffer-Overflows (Out-of-Bounds Reads)
- **Citations:** `py/hyq/_abi.py:344-346`, `py/hyq/backends.py:147-150`, `py/hyq/backends.py:313-330`, `py/hyq/algorithms.py:178-184`, `py/hyq/algorithms.py:271-273`, `py/hyq/algorithms.py:293-305`.
- **Mechanism:** `_abi.doubles(values)` and `_publish`'s `pin(values, ctype)` allocate `(ctype * max(1, len(values)))` and pass raw pointers to C functions that take no separate array length:
  1. **`ReadoutFix` (`py/hyq/backends.py:147-150`):** `len(ro_u) < nqubits` / `len(ro_d) < nqubits` -> C over-read (32 B for 1 vs 5).
  2. **`PythonQpuBackend._publish` `HYQ_AVERAGES` (`py/hyq/backends.py:320-323`):** `len(mean) < nobs` / `len(var) < nobs` -> C over-read (16 B for 1 vs 3).
  3. **`PythonQpuBackend._publish` `HYQ_EXACT_STATE` (`py/hyq/backends.py:329-330`):** `len(state) < 2 * 2^nqubits` -> C over-read (48 B for 2 vs 8). Also if `r.keys is None and r.counts is not None` (`:324-328`), `r.counts` is silently dropped instead of raising `ValueError`.
  4. **`HyqOpt.tell` (`py/hyq/algorithms.py:178-184`):** `len(values) != last_npoints` (or `variances`) -> C over-read.
  5. **`VQLS` (`py/hyq/algorithms.py:271-273`):** `len(b) != A.nrows` -> C over-read.
  6. **`QKernel` (`py/hyq/algorithms.py:293-305`):** `len(y) != n_train` / `len(sample_weights) != n_train` -> C over-read.
- **Fix:** Validate exact lengths in Python (`ValueError`) before marshaling into `ctypes` buffers.

### `[BLOCKER-3]` `Circuit.__getattr__` Misparses Integer Angles as Qubit Indices & `Circuit.add` Leaves Unused `op.a[]` Bound to `param = 0`
- **Citations:** `py/hyq/algorithms.py:20`, `py/hyq/algorithms.py:42-64` (cf. `include/hyq/core.h:50-55`, Trap #35).
- **Mechanism:**
  1. `Circuit.__getattr__` (`:59-62`) classifies every `int` (non-`bool`) in `*qs_and_angles` as a qubit index. `Circuit(2, 1).ry(0, 1).ry(1, param(0))` sets `q = [0, 1]`, `angs = []`, silently executing `RY(0) = I` (`<Z_0> = 1.0`) instead of `RY(1)` (`cos(1) = 0.5403023059`)! `c.u3(0, 0.5, 1, 0.2)` silently drops `0.5`; `c.pauli_rot(0.5, x=3, z=0)` and `c.h()` crash with `IndexError`.
  2. `Circuit.add` (`:49-52`) zero-initializes unused `op.a[i]` slots to `param = 0` instead of `param = -1` (constant `0.0`, `core.h:51` & Trap #35), breaking `nparams == 0` circuits in `hyq_skqd_new`.
- **Fix:** Initialize all 3 `op.a[0..2]` slots to `HyqAngle(-1, 0, 0.0, 0.0)` in `Circuit.add`, and dispatch `Circuit.__getattr__` by each gate's exact ABI `(n_qubits, n_angles)` arity (`H..SX`: `(1,0)`, `RX..RZ`: `(1,1)`, `PRX`: `(1,2)`, `U3`: `(1,3)`, `CX..SWAP`: `(2,0)`, `RZZ`: `(2,1)`, `PAULI_ROT`: `(0,1)`).

### `[BLOCKER-4]` Five C `hyq_run` vs Python `run_python_loop` Parity Failures & Silent Unlimited-Budget Fallback
- **Citations:** `py/hyq/algorithms.py:309-315`, `py/hyq/algorithms.py:331-376`; `strike-report.md:146-151` (Disclosure #1).
- **Mechanism:**
  1. `budget.max_seconds < 0.0` or `NaN`: C `hyq_run` returns `HYQ_E_ARG (-1)`; `run_python_loop` treats it as unlimited (`0`).
  2. Invalid `quote.seconds` (`< 0.0`, `NaN`, `+Inf`): C `hyq_run` returns `HYQ_E_BACKEND (-4)`; `run_python_loop` returns `0` on `-5.0`/`NaN` and `HYQ_E_BUDGET (-5)` on `+Inf`.
  3. Post-run budget enforcement (`max_seconds` / under-quoted `circuits` or `shots`): C `hyq_run` checks accumulated `total` after `backend->run` (`HYQ_E_BUDGET = -5`); `run_python_loop` omits post-run checking and returns `0`.
  4. Vtable `abi != HYQ_ABI`: C `hyq_run` checks up front (`HYQ_E_ARG = -1`); `run_python_loop` skips it.
  5. Accumulated `uint64` cost overflow (`:371-372`): C `hyq_run` returns `HYQ_E_BACKEND (-4)`; `run_python_loop` raises `HYQ_E_NUMERIC (-3)`.
- **Silent unlimited budget in `_budget` (`:309-315`):** Unknown dict keys (e.g., `{"max_circuit": 5}`) are silently ignored (`max_circuits = 0`, unlimited), and `{"max_circuits": -1}` wraps via `c_uint64(-1)` to `UINT64_MAX` (unlimited).

### `[MEDIUM-1]` `_abi.py` Invokes Vtable `destroy()` Before Verifying `LIB_ABI == HYQ_ABI`
- **Citation:** `py/hyq/_abi.py:331-335` (cf. Trap #22). Check `LIB_ABI != HYQ_ABI` before calling `_probe.contents.destroy(...)`.

### `[MEDIUM-2]` `Hardware` Accepts Negative Physical Calibration Arrays & Rejects JSON `null` Optional Pointers
- **Citations:** `py/hyq/hardware.py:32-38`, `:100-114` (cf. `include/hyq/device.h:19-34`). Reject negative `freq_ghz`, `T1`, `T2`, `T2star`, `eps1`, `t1`, `ro_u`, `ro_d`, `eps2`, `t2` (and `T1 == 0`, `eps > 1`, `ro > 1`, empty `native_gates`/`native_mask == 0`, duplicate `pairs`), keep `temperature_k <= 0.0` valid, and accept JSON `null` (`None`) for optional `freq_ghz`, `T2star`, `gst_ptm1`, `gst_ptm2`.

### `[MEDIUM-3]` Silent Modulo-$2^{64}$ Wraparound on Negative `ctypes` Unsigned Fields & Non-Monotonic `Csr.row_ptr`
- **Citations:** `py/hyq/backends.py:89, 328, 331`; `py/hyq/algorithms.py:121-130, 278`. Reject negative `keys`/`counts`/`Cost` fields, negative `c_size_t`/`c_uint64` options in `_fill`, negative `Csr.nrows`/`ncols`, `row_ptr[0] != 0`, and non-monotonic `row_ptr`.

### `[MEDIUM-4]` `Record(Replay(log, live), part)` Multi-Crash Truncation Hazard & Non-Existent `log` Cold-Start Failure
- **Citations:** `py/hyq/backends.py:153-169`, `py/tests/test_py_bindings.py:201-213`, `strike-report.md:162-163` (Disclosure #5). Document and guard safe promotion (`part.is_file() and part.stat().st_size > log2.stat().st_size` after `rec3.close()`) so a second crash does not wipe newly recorded entries.

### `[MEDIUM-5]` Honesty Rules #2 & #4 Audit of `strike-report.md` and `test_py_bindings.py` (Gate 2 & Gate 5)
- **Citations:** `strike-report.md:77-90, 129-165`; `py/tests/test_py_bindings.py:57-73, 309-344` (`_shared/honesty-rules.md` Rules #1, #2, #4; Traps #6, #14, #17).
  1. Add equal-split classical control for Gate 5 (`SWAP_CLASSIFIER` on `(XS, YS)`) and metric semantics + equal-budget controls for Gate 2 (`VQE` `+0.75` vs exact `-1.418034`, `QKernel` labels/accuracy, `HHL` post-selection survival fraction, `SKQD` subspace coverage).
  2. Report full `hyq_cost` and `flags` (`EXACT | MITIGATED`, `qpu_equivalent=False`) for Gate 5 noisy (`circuits=4, 2q=88`) vs ZNE(1,3,5) (`circuits=12` [3x], `2q=792` [9x]), AND include an equal-shot-budget ZNE comparison (showing 3-fold Richardson ZNE's $15.66\times$ variance penalty vs unmitigated at e.g. 3,600 total shots), noting `CP_CLIP_AER` (Trap #6) and untwirled ZNE (Trap #14).
  3. Explicitly log cross-host `cost` tables alongside `values` (noting libm/FMA sensitivity near tight `tol`).

### `[NON-BLOCKING-1]` `PythonQpuBackend` Retains Stale `_err_buf` Text Across Subsequent Successful Runs
- Reset `self._set_error_text("no error")` on `HYQ_OK` in `_run` and `_quote`.

### `[NON-BLOCKING-2]` Asymmetric `NaN`/`Infinity` Policy in `Report.to_json()` vs `Report.from_json()`
- Pass `parse_constant` raising `ValueError` in `Report.from_json()`.

### `[NON-BLOCKING-3]` `Circuit.ptr` Content Hash Does Not Canonicalize `-0.0` to `+0.0`
- Harmless cache miss; no collision.

---

## 3. Re-Strike Gate

1. Fix **`[BLOCKER-1]`–`[BLOCKER-4]`**, **`[MEDIUM-1]`–`[MEDIUM-4]`**, and **`[NON-BLOCKING-1]`–`[NON-BLOCKING-2]`** in `py/hyq/` (no `include/hyq/*.h` changes needed; `HYQ_ABI = 3` remains frozen).
2. Update `02_strike/output/strike-report.md` (and `py/tests/test_py_bindings.py` if adding controls) to satisfy **`[MEDIUM-5]`** (Honesty Rules #2 & #4: controls, full `cost` + `flags` table, equal-shot-budget ZNE comparison, and cross-host `cost` logging).
3. Pass **`make test-py`** AND **`py/tests/test_polemos_py.py` reporting `0 broken`** identically on Air, `laptop-01`, and `laptop-02`, then submit for `RE-AUDIT #1`.
