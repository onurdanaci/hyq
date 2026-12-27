# `r025c-py-optimizers-benchmarks` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute **AFTER `r025b` `02_strike/output/check.md` starts with `pass:`**; commit & push once `r025c/02_strike/output/check.md` starts with `pass:`.
- **Firewall:** Stdlib-only `py/hyq` (`numpy`/`scipy` optional only inside benchmarks/examples, never required at `import hyq`). ZERO edits to frozen `HYQ_ABI = 3` headers, `opt/`, `alg/`, `include/qising/`, `ising/`, `py/qising/`, or the 6 dirty `.gitkeep`s. ZERO banned words (`epanet|wntr|pump|molecule|orbital`). Never touch `snellius`.
- **Owned Deliverables:**
  - `py/hyq/optimizers.py` (wrappers for `opt_ext.h` & `grad.h`: `GradOpt`, `Adam`, `AMSGrad`, `SGD`, `LBFGS`, `FDGradOpt`, `SPSA2`, `Powell`, `NelderMead`, `PSROpt`, `RotosolveOpt`, `QNSPSA`, `GradVQE`, `inspect_param_spectrum`, `eval_psr_gradient`, `eval_fubini_study`)
  - `py/hyq/__init__.py` (re-export additive symbols)
  - `py/hyq/adaptive.py` & `py/hyq/excited.py` (expose inner-opt enum constants `5..9` and `5..8`)
  - `py/tests/test_optimizers.py`
  - `examples/vqa_optimizer_shootout.py`
- **Inputs (<= 5):** `include/hyq/opt_ext.h`, `include/hyq/grad.h`, `py/hyq/adaptive.py`, `py/hyq/excited.py`, `_shared/traps.md` (`#38/#47/#52`).

## Kill Gates
1. **ABI & Trap `#38`/`#47` Parity:** Import-time `_layout_check()` on all new `ctypes` options structs; borrow-counted `.close()` UAF tests on `FDGradOpt`, `PSROpt`, `GradVQE`, and `QNSPSA`; strict rejection of `bool`-as-int, negative `uint64`, `NaN`/`Inf`, and mismatched array lengths.
2. **C vs Python Loop Determinism:** Bitwise-identical reports between `hyq.run(...)` and `hyq.run_python_loop(...)` across `Adam`, `LBFGS`, `SPSA2`, `Powell`, `NelderMead`, `PSROpt`, `RotosolveOpt`, `QNSPSA`, and `GradVQE`.
3. **Cross-Algorithm + CUDA Matrix:** `[VQE, QAOA, VQD, SSVQE, ShadowAdapt, GradVQE, QNSPSA]` verified on **Air CPU** (`RefStatevector`, `NoiselessSim`, `NoisySim`), **`laptop-01` RTX 3050 Ti GPU** (`GpuNoiselessSim`, `GpuNoisySim`), and **`laptop-02`** CPU.
4. **Regressions:** `py/tests/test_optimizers.py` and existing `py/tests/` suites pass; `check_boundaries.py` `pass`; `links.py` `0 broken`.
