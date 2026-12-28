# r027b Brief — Python Cutting Bindings (`py/hyq/cut.py`) & Lazy `ffsim` Adapter (`py/hyq/cut_ffsim.py`)

- **Assigned Strike Agent (`02_strike`):** `claude-opus-hitman` (starts after `r027a` `02_strike` passes)
- **Assigned Polemos Auditor (`03_polemos`):** `carbon` (fresh cold Gemini Carbon High — reciprocal!)
- **Writable Scope:**
  - `py/hyq/cut.py`, `py/hyq/cut_ffsim.py`, `py/hyq/__init__.py`, `py/tests/test_cut.py`
  - `runs/<run_id>/` and `agent_notebook/rounds/r027b-py-cut-ffsim/02_strike/output/{strike-report.md,check.md}`
- **Read-Only / Frozen:** `include/`, `alg/`, `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `py/hyq/_abi.py`, `ising/`, `py/qising/`, `wiki/`.

## Authoritative Inputs (<= 5 files)
1. `agent_notebook/proposals/p027-circuit-cutting-forging-blueprint.md` (v2, §4 & §6)
2. `include/hyq/cut.h` (from `r027a`)
3. `py/hyq/adaptive.py`, `py/hyq/primitives.py`, `py/hyq/__init__.py`
4. `_shared/honesty-rules.md` & `_shared/traps.md` (esp. Traps `#38`, `#47`, `#48`)

## Deliverables & Acceptance Gates
1. **`py/hyq/cut.py` (stdlib-only `ctypes`, zero `numpy`/`scipy`/`qiskit`/`ffsim` import):**
   - `HAVE_CUT_SYMBOLS` probe + `_layout_check()` asserting ALL `7` struct sizes (`72/80/48/80/88/104/72 B`) & `offsetof` exactness.
   - Clean Python wrappers for all `22` `cut.h` exports, `OwnedCircuit` / `CircuitTap` / `hyq.draw` interoperability, `MuxBackend` (`quote()` sum + partial-spend error check), `ReadoutFix(max_exec_qubits)`, `bool`/range/NaN validation (Traps `#38`/`#47`/`#48`), explicit `.close()`/`__enter__`/`__exit__`.
2. **`py/hyq/cut_ffsim.py` (optional lazy adapter, zero hard deps at `import hyq`):**
   - Translates `ffsim.multireference_state_prod` / Qiskit spin-sector product operators into `hyq` forged jobs (noting constant-XOR-offset caveat per `H3`!), plus `blocked_jw_from_fermion_tensors` helper (zero banned domain words!) for the 8Q active-space benchmark (`p027` §3/§5). Hooks cleanly to `USE_QISKIT_C=1` compiler when present, with stdlib mock fallback when `ffsim`/Qiskit is absent.
3. **`py/tests/test_cut.py`:** C==Py bitwise parity across Track (a) & Track (b) (incl. multi-cut `K = 2, 3, 4`, `k_cuts = 1, 2, 3`), stdlib `sys.meta_path` firewall check, `CircuitTap`/`draw`, `ReadoutFix`/`ZNE`, `MockCloudTransport`, `MuxBackend` atomic budget + partial-spend test, `cut_ffsim` mock + conditional real-import test, and zero regressions across all existing `py/tests` suites on `Air`, `laptop-01` (CUDA), and `laptop-02`.

## Outputs
- `agent_notebook/rounds/r027b-py-cut-ffsim/02_strike/output/{strike-report.md,check.md}` (`pass` or `fail: <why>`).
- Commit and push to `origin/main`.
