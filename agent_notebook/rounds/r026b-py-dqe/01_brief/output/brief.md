# r026b Brief — Python DQE Bindings, Demo & CPU/GPU Parity

- **Assigned Strike Agent (`02_strike`):** `claude-opus-hitman` (starts after `r026a` `02_strike` passes)
- **Assigned Polemos Auditor (`03_polemos`):** `carbon` (fresh cold Gemini Carbon High — reciprocal!)
- **Writable Scope:**
  - `py/hyq/dqe.py`, `py/hyq/__init__.py`, `py/tests/test_dqe.py`
  - `examples/dqe_cooling_demo.py`
  - `runs/<run_id>/` and `agent_notebook/rounds/r026b-py-dqe/02_strike/output/{strike-report.md,check.md}`
- **Read-Only / Frozen:** `include/hyq/*`, `alg/`, `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `py/hyq/_abi.py`, `ising/`, `py/qising/`, `wiki/`.

## Authoritative Inputs (<= 6 files)
1. `agent_notebook/rounds/r026a-alg-dqe/01_brief/dqe_blueprint.md` (§5.1–§5.2)
2. `include/hyq/dqe.h` (from `r026a`)
3. `py/hyq/adaptive.py` & `py/hyq/excited.py` (binding, `_layout_check()`, `OwnedCircuit` conventions)
4. `py/hyq/__init__.py`
5. `_shared/honesty-rules.md` & `_shared/traps.md` (esp. Traps `#38`, `#47`, `#48`)

*Do NOT load:* `ising/`, `py/qising/`, `wiki/`, or unrelated `alg/src/*.c`.

## Deliverables & Acceptance Gates
1. **`py/hyq/dqe.py` (stdlib-only `ctypes`, zero `numpy` import):**
   - `HAVE_DQE_SYMBOLS` probe + `_layout_check()` asserting C `sizeof` == `ctypes.sizeof` (`128` B Lindblad, `88` B Local).
   - Export `DQELindblad`, `DQELocal`, `dqe_lindblad_circuit`, `dqe_local_circuit`, `dqe_eval_round` (and re-export in `py/hyq/__init__.py`).
   - `.history() -> List[Tuple[int, float, float, float]]` and `.circuit(checkpoint=-1) -> OwnedCircuit` working seamlessly with `CircuitTap`, `hyq.draw(..., fmt="ascii" | "svg")`, `ZNE`, `ReadoutFix`, `QSE`, and `py/hyq/providers/`.
   - Strict Trap `#38`/`#47` input validation (reject `bool` for integer args, range/enum checks, explicit handle `close()`/`__enter__`/`__exit__`).
2. **`py/tests/test_dqe.py`:**
   - C==Py bitwise parity for Mode A (`ERF`, `GAUSSIAN`, `SPLIT_FIRST`, `SPLIT_STRANG`, `PROGRESSIVE`/`BATCH_ALL`/`FINAL_ONLY`, `measure_ancilla_jumps`) and Mode B (`CYCLE_SUPPORT`, `FIRST_QUBIT`, `weight_proportional`, `cooling_decay`).
   - Error handling (`HYQ_E_ARG`, `HYQ_E_NUMERIC`, `HYQ_E_BUDGET`, `bool` rejection, closed-handle guard).
   - `CircuitTap` + `hyq.draw` ASCII/SVG smoke tests, `ZNE` + `ReadoutFix(n_sys)` tests, and GPU parity (`HYQ_USE_GPU=1` on `laptop-01` RTX 3050 Ti, `<= 1e-11` on `SV`/`PTM`/`SO`).
   - Run all existing `py/tests/` suites for zero regressions on Air, `laptop-01`, and `laptop-02`.
3. **`examples/dqe_cooling_demo.py`:**
   - Runs cleanly on CPU (`HYQ_USE_GPU=0`) and `laptop-01` RTX 3050 Ti (`HYQ_USE_GPU=1`).
   - Showcases zero-overlap 2Q TFIM & 3Q XXZ triangle cooling + equal-budget unfiltered bath control, Mode A vs Mode B on frustration-free vs frustrated chains, ASCII `hyq.draw` of 1-round `DQELocal`, noisy `PTM`/`SUPEROP_2N`/`TRAJECTORIES` resilience curve, and CPU vs GPU parity.
4. **Hygiene:** `check_boundaries.py` `pass`, `links.py` `0 broken`, `0` banned words (`epanet|wntr|pump|molecule|orbital`), frozen `HYQ_ABI = 3` untouched. Never touch `snellius`.

## Outputs
- `agent_notebook/rounds/r026b-py-dqe/02_strike/output/strike-report.md`
- `agent_notebook/rounds/r026b-py-dqe/02_strike/output/check.md` (`pass` or `fail: <why>`)
- Commit and push to `origin/main`.
