# `r020a-py-circuit-draw-tap` — Carbon (High) `03_polemos` Audit Report (`1afe51a..924498a`, code `e74f761`)

- **Audited Commit:** `924498a` (code `e74f761`, strike by Claude Opus Hitman)
- **Auditor:** Carbon (High) `03_polemos` (`732c349b`) + Fleet Verification by `Helium Fleet Runner` (`748c075e`)
- **Verdict:** **`FAIL`** (`2 BLOCKER`, `3 MEDIUM`, `3 NON-BLOCKING`)
- **Scope & Hygiene Verified Clean:** `git diff --name-status 1afe51a..e74f761` touches only the 8 allowed files (`Makefile`, `py/CONTEXT.md`, `py/hyq/{__init__.py,algorithms.py,backends.py,draw.py,tap.py}`, `py/tests/test_draw.py`) — **zero** C/C++, frozen `HYQ_ABI = 3` header, `_abi.py` (`30/30`), or `r020b` wiki/prose edits. `_tools/check_boundaries.py` (`pass`), `_tools/links.py` (`864 files, 1711 links, 0 broken` on Air).
- **Adversarial Probe Suite:** **`10/19` probe groups passed; `9/19` reproduced real defects live** against `build/libhyq.dylib`.

---

## 0. Three-Host Fleet Verification Baseline (`924498a`, clean `git archive` at `/tmp/hyq_r020a_audit`)

| Suite | Air (macOS) | `laptop-01` (Ubuntu, GCC 11.4+OMP) | `laptop-02` (macOS, AppleClang 21) |
|---|---|---|---|
| `make test` | **PASS** | **PASS** | **PASS** |
| `make test-py` (`test_py_bindings.py`) | **`149/0`** | **`149/0`** | **`149/0`** |
| `make test-draw` (stdlib `python3`) | **`148/0`** (`mpl` skipped) | **`148/0`** (`mpl` skipped) | **`148/0`** (`mpl` skipped) |
| `test_draw.py` w/ `jaxqml` (`matplotlib 3.9.2`) | **`150/0`** | n/a | n/a |
| `make test-cal` (`test_cal` C + `test_cal.py`) | **`517/0` + `67/0`** | **`517/0` + `67/0`** | **`517/0` + `67/0`** |
| `make test-qaoa` (`test_qaoa` C + `test_qaoa.py`) | **`591/0` + `59/0`** | **`591/0` + `59/0`** | **`591/0` + `59/0`** |
| `check_boundaries.py` | **`pass`** | **`pass`** | **`pass`** |

---

## 1. Findings Requiring Re-Strike #1

### `BLOCKER-01` — `CircuitTap(..., compiler=comp)` Trap #38 lifecycle break: accepts closed `Compiler` at `__init__` and crashes on `tap.native` / `tap.show(native=True)` after idiomatic `with Compiler(...) as comp, ..., CircuitTap(..., compiler=comp) as tap:` exit
- **Citations:** `py/hyq/tap.py:6, 55-82, 92-100, 157-166` (Deviation `D-4`).
- **Root Cause:**
  1. `CircuitTap.__init__` checks only `isinstance(compiler, Compiler)` without calling `compiler._check_usable()` or borrow-retaining `compiler`. Passing an already-closed `Compiler` succeeds silently.
  2. `py/hyq/tap.py:6` promises *"Captures stay readable after `close()`."* Yet `tap.native` compiles lazily on first property access (`D-4`), and neither `_execute()` nor `close()` materializes compiled snapshots while `compiler` is open. Exiting `with Compiler(hw) as comp, ..., CircuitTap(be, compiler=comp) as tap:` closes `comp`, so reading `tap.native` afterwards raises `ValueError: Compiler is closed`.
- **Live Reproducer:**
  ```python
  import hyq
  hw = hyq.Hardware.from_json("hardware_configs/ibmq-ourense-2019-09-29/hardware.json")
  c = hyq.Circuit(2, 1).ry(0, hyq.param(0)).cx(0, 1)
  H = hyq.Observable([("ZZ", 1.0)])
  closed_comp = hyq.Compiler(hw); closed_comp.close()
  with hyq.RefStatevector(1) as be:
      tap0 = hyq.CircuitTap(be, compiler=closed_comp)  # does NOT raise!
      tap0.close()
  with hyq.Compiler(hw) as comp, hyq.RefStatevector(1) as be, hyq.CircuitTap(be, compiler=comp) as tap:
      with hyq.COBYLA([0.2], max_evals=5) as opt:
          alg = hyq.VQE(c, H, opt); hyq.run(alg, tap); alg.close()
  print(tap.native)  # ValueError: Compiler is closed
  ```
- **Minimal Fix (`py/hyq/tap.py`):** Validate `compiler._check_usable()` in `CircuitTap.__init__` and borrow-retain `(inner, compiler)` in `self._deps` (Trap #38). At the end of `_execute`, eagerly compile each surviving captured slot `self._caps[slot]` into `self._nat[slot]` when `self._compiler is not None` (zero extra compiles for `"unique"`/`"first"`, skips intra-batch reservoir evictions for `"random"`). `tap.native` then returns `list(self._nat)` forever after both `tap.close()` and `comp.close()`.

### `BLOCKER-02` — `Backend.eval_averages` and `Backend.eval_counts` accept `NaN`/`+-Inf` `theta` and overflowing bound gate angles (`scale * theta + shift = +-Inf`, Trap #48), silently collapsing 100% of shots to `|11...1>` with `HYQ_OK`
- **Citations:** `py/hyq/backends.py:108-118, 150-202, 273`.
- **Root Cause:**
  1. `_theta_values` calls `_abi.check_float` without `math.isfinite(v)`. Frozen `RefStatevector` (`core/src/ref_sim.c`) poisons the statevector to `NaN` and collapses 100% of shots to `|11...1>` without error; `Compiler.compile_snapshot(c, theta=[nan])` also silently stores `(nan,)`.
  2. `_eval_one` does not check bound logical gate angles `a.scale * th[a.param] + a.shift` (Trap #48): on `Circuit(1, 1).h(0).rx(0, param(0, 2.0, 0.0))` with `theta = [9e307]`, **both** `RefStatevector` and `NoiselessSim` silently return `{1: 100}` (`100% |1>`).
- **Live Reproducer:**
  ```python
  import hyq
  c2 = hyq.Circuit(2, 1).ry(0, hyq.param(0)).cx(0, 1)
  H2 = hyq.Observable([("ZZ", 1.0)])
  with hyq.RefStatevector(1) as be:
      print(be.eval_counts(c2, theta=[float("nan")], shots=50))           # ({3: 50}, 2, ...)
      print(be.eval_averages(c2, [H2], theta=[float("nan")], shots=100))  # ([1.0], [0.0], 2, ...)
  c_rx2 = hyq.Circuit(1, 1).h(0).rx(0, hyq.param(0, 2.0, 0.0))
  for mk in (lambda: hyq.RefStatevector(7), lambda: hyq.NoiselessSim(seed=7)):
      with mk() as be:
          print(be.eval_counts(c_rx2, theta=[9e307], shots=100))          # ({1: 100}, 2, ...) on BOTH!
  ```
- **Minimal Fix (`py/hyq/backends.py`):**
  1. In `_theta_values`, reject non-finite entries with `if not math.isfinite(v): raise HyqError(_abi.HYQ_E_ARG, "theta[%d] must be finite" % i)`.
  2. In `_eval_one`, when `th is not None`, check every parametrized angle of `bp.contents`: if `0 <= a.param < len(th) and not math.isfinite(a.scale * th[a.param] + a.shift)`, raise `HyqError(_abi.HYQ_E_NUMERIC, "bound gate angle overflows binary64")`.

### `MEDIUM-01` — `CircuitTap` clobbers inner C backend status codes (`HYQ_E_CALIBRATION = -7`, `HYQ_E_UNSUPPORTED = -2`, etc.) to `HYQ_E_BACKEND (-4)`
- **Citations:** `py/hyq/tap.py:67, 85-100`, `py/hyq/backends.py:424-426, 450-452`.
- **Root Cause:** `PythonQpuBackend._quote` and `_run` catch every `Exception` (including `HyqError(rc, msg)`) and unconditionally return `_abi.HYQ_E_BACKEND (-4)`.
- **Minimal Fix (`py/hyq/backends.py:424, 450`):** Catch `except HyqError as exc:` before `except Exception as exc:`, call `self._set_error_text(exc.message)`, and `return exc.rc if -2**31 <= exc.rc < 0 else _abi.HYQ_E_BACKEND`.

### `MEDIUM-02` — `NativeSnapshot.from_native_ptr` tests `q1 < 0` instead of `g in TWO_QUBIT_GATES` and omits `nat.idx`/`nat.coef` NULL guard
- **Citations:** `py/hyq/draw.py:348-358`.
- **Root Cause:** A valid 1Q `HYQ_H(q0=2, q1=0)` is decoded as a fake 2Q gate on `(2, 0)` (`two_qubit_count = 1`), and `nat.idx[k]`/`nat.coef[k]` are read when `hi > lo` without checking `lo >= 0`, `hi >= lo`, or `nat.idx and nat.coef`.
- **Minimal Fix (`py/hyq/draw.py:348-356`):** Use `(q0, q1) if g in TWO_QUBIT_GATES else (q0,)` and guard `if lo < 0 or hi < lo or (hi > lo and not (nat.idx and nat.coef)): raise ValueError(...)`.

### `MEDIUM-03` — `hyq.draw` function shadows the `hyq.draw` submodule
- **Citations:** `py/hyq/__init__.py:17`, `py/hyq/algorithms.py:129`, Deviation `D-8`.
- **Root Cause:** `import hyq.draw as hd; hd.CircuitSnapshot` and `hyq.draw.draw` fail with `AttributeError: 'function' object has no attribute 'CircuitSnapshot'`.
- **Minimal Fix (`py/hyq/draw.py` + `py/hyq/__init__.py`):** Subclass `types.ModuleType` at the bottom of `py/hyq/draw.py` (`def __call__(self, snap, output="auto", **kw): return draw(snap, output, **kw)` + `sys.modules[__name__].__class__ = _DrawModule`), import `from . import draw` and re-export `AffineAngle` in `py/hyq/__init__.py` so both `hyq.draw(snap)` and `import hyq.draw as hd; hd.CircuitSnapshot` work seamlessly.

---

## 2. Non-Blocking Notes (`NON-BLOCKING-01..03`)
1. `NON-BLOCKING-01` (`py/hyq/tap.py:190-202`): `peek_circuits` advances `alg->next()` before validating `alg`, `compiler` (incl. `_check_usable()`), and `isinstance(include_qasm3, bool)`. Validate all arguments first.
2. `NON-BLOCKING-02` (`py/hyq/backends.py:266-277`): `Compiler.compile_snapshot` validates `theta` after `self._compile(...)` and skips `isinstance(include_qasm3, bool)`. Validate before `_compile(...)`.
3. `NON-BLOCKING-03` (`py/hyq/draw.py:259, 275-289`): `CircuitSnapshot.from_circuit(..., tail=...)` should reject `tail.nparams != 0`.

---

## 3. Probe Summary (`10/19 PASS`) & §3 Deviation Disposition
- **Passing (`10/19`):** `draw.empty_1q`, `draw.20q_pauli_rot_prx_u3`, `draw.native_multi_term_prx_u3`, `draw.native_30_recompiles_immunity`, `draw.svg_xss_gate_and_label`, `tap.algorithm_r_uniformity`, `tap.trap47_bool_validation`, `tap.double_close_idempotent`, `backends.eval_trap20_failed_item`, `backends.eval_trap47_bool_and_neg`.
- **Deviations:** `D-1, D-2, D-3, D-5, D-6, D-7, D-9, D-11` **APPROVED**; `D-10` (`blueprint.md:19` Air-only image link) **VERIFIED REAL & OUT OF SCOPE** (pre-existing `r001` commit `72de3de`); `D-4` **REJECTED (`BLOCKER-01`)**; `D-8` **REJECTED (`MEDIUM-03`)**.

---

## 4. Re-Strike #1 Pass Gate
Fix `BLOCKER-01`, `BLOCKER-02`, `MEDIUM-01`, `MEDIUM-02`, and `MEDIUM-03` (plus `NON-BLOCKING-01..03` optionally) strictly inside `py/hyq/{draw.py, tap.py, backends.py, __init__.py}` and add regression tests in `py/tests/test_draw.py`. Zero C/C++ or frozen `HYQ_ABI = 3` edits. Re-verify across Air, `laptop-01`, and `laptop-02`.


---

## RE-AUDIT #1 (`3227c08` / code `423cfcd`) — **`PASS`**

- **Audited Commit:** `3227c08` (`8a30e78..3227c08`, code `423cfcd`, Re-Strike #1 by Claude Opus Hitman)
- **Auditor:** Carbon (High) `03_polemos` (`732c349b`) + Fleet Verification by `Helium Fleet Runner` (`748c075e`)
- **Verdict:** **`PASS`** — all 8 findings (`BLOCKER-01/02`, `MEDIUM-01..03`, `NON-BLOCKING-01..03`) resolved, `0` new defects, **`31/31` adversarial probes pass**.
- **Frozen Surface & Hygiene:** `git diff 1afe51a..3227c08 -- include/ core/ compile/ sim/ opt/ alg/ cal/ py/hyq/_abi.py` is **`0` lines**. `check_boundaries.py` (`pass`), `links.py` (`875 files, 1723 links, 0 broken` on Air).

### Three-Host Fleet Verification Matrix (`3227c08`, clean `git archive` at `/tmp/hyq_r020a_restrike1`)

| Suite | Air (macOS) | `laptop-01` (Ubuntu, GCC 11.4+OMP) | `laptop-02` (macOS, AppleClang 21) |
|---|---|---|---|
| `make test` | **PASS** | **PASS** | **PASS** |
| `make test-py` (`test_py_bindings.py`) | **`149/0`** | **`149/0`** | **`149/0`** |
| `make test-draw` (stdlib `python3`) | **`184/0`** (`mpl` skipped) | **`184/0`** (`mpl` skipped) | **`184/0`** (`mpl` skipped) |
| `test_draw.py` w/ `jaxqml` (`matplotlib 3.9.2`) | **`186/0`** | n/a | n/a |
| `make test-cal` (`test_cal` C + `test_cal.py`) | **`517/0` + `67/0`** | **`517/0` + `67/0`** | **`517/0` + `67/0`** |
| `make test-qaoa` (`test_qaoa` C + `test_qaoa.py`) | **`591/0` + `59/0`** | **`591/0` + `59/0`** | **`591/0` + `59/0`** |
| `check_boundaries.py` | **`pass`** | **`pass`** | **`pass`** |

### Disposition Summary
- **`BLOCKER-01` (`RESOLVED`):** `CircuitTap` borrow-counts `(inner, compiler)` (Trap `#38`), rejects closed `Compiler` at `__init__`, and compiles surviving captured slots eagerly so `.native` survives `with` exit and `close()` (records non-fatal compile errors in `.compile_errors`).
- **`BLOCKER-02` (`RESOLVED`):** `_theta_values` rejects non-finite entries (`HYQ_E_ARG`); `_check_angles` rejects overflowing `scale * theta + shift` / constant `shift` (`HYQ_E_NUMERIC`, Trap `#48`) before any backend/compiler C call across `eval_averages`, `eval_counts`, `compile_snapshot`, and `to_qasm3`.
- **`MEDIUM-01` (`RESOLVED`):** `PythonQpuBackend._quote`/`._run` preserve negative int32 `HyqError.rc` via `_status_of(exc)` (clamping `>= 0` or out-of-int32 to `HYQ_E_BACKEND`).
- **`MEDIUM-02` (`RESOLVED`):** `NativeSnapshot.from_native_ptr` dispatches on `g in TWO_QUBIT_GATES` and validates `lo`/`hi`/`idx`/`coef` CSR bounds & NULL guards.
- **`MEDIUM-03` (`RESOLVED`):** `_DrawModule(types.ModuleType)` makes `hyq.draw` directly callable while preserving `import hyq.draw as hd; hd.CircuitSnapshot`, `hyq.draw.draw`, and `AffineAngle` re-export.
- **`NON-BLOCKING-01..03` (`RESOLVED`):** `peek_circuits` and `compile_snapshot` pre-validate all args before mutating C state; `tail.nparams != 0` rejected everywhere.
