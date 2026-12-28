# py — thin Python control layer, QPU/D-Wave adapters, and reporting

One job: parse configs and `hardware_configs/` JSON tables into C structs, adapt cloud Python-only QPUs to `hyq_backend`, and plot `hyq_report` outputs with zero numerical loops in Python.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/device.h`
- Reference (every run): `../_shared/abi-rules.md`
- Reference (every run): `../_shared/honesty-rules.md`

Do NOT load: C/C++ implementation sources inside `core/src/`, `sim/src/`, `compile/src/`, `opt/src/`, or `alg/src/`.

## Process
1. Bind public C99 headers via `ctypes` (or `nanobind`); reject unknown config keys immediately; never log or serialize API credentials.
2. Implement fault-tolerant QPU `hyq_backend` adapter paired with `hyq_record_new` / `hyq_replay_new`.

## Outputs
- Thin Python package inside `py/`:
  - `hyq/_abi.py` — ctypes structs, enums and prototypes; the 30 ABI struct sizes are checked at import.
  - `hyq/algorithms.py` — `Circuit` (with `.snapshot()`, `.draw()`, `_repr_svg_`), `Observable`, `Csr`, the optimizers, `VQE` … `QKernel`, `QAOA`, and the `run()` / `run_python_loop()` drivers.
  - `hyq/backends.py` — simulators, `ZNE` / `ReadoutFix` / `Record` / `Replay`, and `PythonQpuBackend`. `Compiler` offers `.compile_snapshot()`, `.layout()`, `.to_qasm3()` and `.draw()`; `Backend` offers `.eval_averages()` and `.eval_counts()`.
  - `hyq/cal.py` — `CalBundle` / `CalHardware`, calibration parsing and the cache (r015).
  - `hyq/cut.py` — stdlib `ctypes` bindings for `cut.h` (`r027a`/`r027b`): `CutPlan`, `cut_auto_partition`, `cut_eval_{observable,matrix_element}`, `cut_check_trace_psd`, `CutVQE`, `CutBlockVQE`, `forge_*`, `ForgedVQE`, `MuxBackend`, lane-aware `ParallelMultiQpuBackend` (`_bound_lanes`), `HAVE_CUT_SYMBOLS`; `7`-struct import-time `_layout_check()`.
  - `hyq/cut_ffsim.py` — lazy optional `ffsim` & blocked-JW adapter (`blocked_jw_from_fermion_tensors`, `hop_circuit`, `from_ffsim_hop_operator`, `occupations_to_bitstrings`, `xor_offset`, `compile_forged_subcircuits`; pure stdlib when `ffsim` is absent).
  - `hyq/dqe.py` — stdlib `ctypes` bindings for `dqe.h` (`r026a`/`r026b`): `DQELindblad`, `DQELocal`, `dqe_lindblad_circuit`, `dqe_local_circuit`, `dqe_eval_round`, `HAVE_DQE_SYMBOLS`; `128 B` / `88 B` import-time `_layout_check()`, Trap `#38`/`#47`/`#48` guards.
  - `hyq/draw.py` — immutable `CircuitSnapshot` / `NativeSnapshot` (`OpRecord`, `AngleExpr`) and the `text` / `svg` / lazy `mpl` renderers. Module load imports the standard library only.
  - `hyq/optimizers.py` — stdlib `ctypes` bindings for `opt_ext.h` (`r025a`) and `grad.h` (`r025b`): `GradOpt` (`Adam`/`AMSGrad`/`SGD`/`LBFGS`), `FDGradOpt`, `SPSA2`, `Powell`, `NelderMead`, `PSROpt`, `RotosolveOpt`, `QNSPSA`, `GradVQE`, `inspect_param_spectrum`, `eval_psr_gradient`, `eval_fubini_study`; 15-struct import-time `_layout_check()`, Trap `#38`/`#47` guards (`r025c`).
  - `hyq/tap.py` — `CircuitTap`, a pass-through backend that captures the circuits an algorithm sends, and `peek_circuits()`.

```python
tap = hyq.CircuitTap(hyq.RefStatevector(7), sample="unique", max_circuits=4)
rep = hyq.run(hyq.QAOA(8, H, hyq.COBYLA([0.3] * 4), depth_p=2), tap)
print(tap.circuits[0].draw("text"))          # logical circuit exactly as the algorithm sent it
nat = hyq.Compiler(hw).compile_snapshot(tap.circuits[0], theta=tap.circuits[0].theta)
print(nat.depth, nat.gate_counts(), nat.total_idle_us)
```

## Check
C loop vs Python loop is bitwise equal across all 6 algorithms, and a simulated timeout/crash QPU run resumed via `replay` matches an uninterrupted run bitwise. `make test-draw` passes: snapshots, renderers, the tap and the eval helpers (r020a).
