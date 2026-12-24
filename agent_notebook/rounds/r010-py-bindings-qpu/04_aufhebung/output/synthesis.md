# r010 · `04_aufhebung` Synthesis — Thin Python Control Layer & QPU Adapter

- **Status:** `done` (2026-12-24)
- **Target:** [`py/hyq/`](../../../../../py/hyq/__init__.py) (stdlib-only Python `>= 3.9` `ctypes` package against unified `libhyq.{dylib,so}`; `include/hyq/*.h` untouched at `HYQ_ABI = 3`)
- **Final commit verified:** `7325751` (re-strike 1 by Claude Opus Hitman; `RE-AUDIT #1` `PASS` by Carbon + Neon)

## Summary of Cycle

1. **`01_brief`:** Carbon-vetted spec for 30 LP64 `ctypes.Structure` bindings, zero-trampoline `NoisySim`, `PythonQpuBackend` fault-tolerant adapter, `hardware.json` validator, and 6-algorithm C-vs-Python bitwise parity.
2. **`02_strike` (`9eae0cc`):** Built `py/hyq/{__init__,_abi,hardware,backends,algorithms,report}.py` and `py/tests/test_py_bindings.py` (`102/0` on 3 hosts).
3. **`03_polemos` cold audit (`aeccb4c`):** Failed with `4 BLOCKER + 5 MEDIUM + 3 NON-BLOCKING` (`54/37` Air, `53/38` `laptop-01` & `laptop-02`).
4. **Re-strike 1 (`7325751`) & `RE-AUDIT #1`:** Fixed all `BLOCKER-1..4`, `MEDIUM-1..5`, and `NB-1..2`. Dispute `R1.3` upheld (`alg/src/vqe.c:90-98` emits `nobs = 1` in exact mode); updated [`py/tests/test_polemos_py.py`](../../../../../py/tests/test_polemos_py.py) to test a genuine `nobs = 3` `HYQ_AVERAGES` item. Verified **`make test-py` `149/0`** and **`test_polemos_py.py` `91 hold, 0 broken` (exit 0)** identically across Air (Python 3.12), `laptop-01` (Python 3.10 GCC+OpenMP), and `laptop-02` (Python 3.9 Clang).

## Traps Promoted to `_shared/traps.md`

- **Trap #38:** `ctypes` borrowed-handle Use-After-Free, pointer-only array over-reads, and unsigned modulo-$2^{64}$ wrap.
- **Trap #39:** Type-based qubit/angle splitting in fluent gate builders & 3-fold Richardson ZNE $15.66\times$ equal-shot variance penalty.

## Residual Non-Blocking Note

- **`[NEW-NB-1]`:** On per-item `status < 0` replies, `run_python_loop` (`py/hyq/algorithms.py:461-471`) adds `rep->cost` before inspecting item statuses, whereas C `hyq_run` aborts before adding it (`rc` matches identically; disclosed in `strike-report.md:221`).
