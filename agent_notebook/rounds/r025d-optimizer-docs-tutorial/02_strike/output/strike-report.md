# `r025d-optimizer-docs-tutorial` — `02_strike` Report (Wave 1 + Wave 2)

**Authors:** Helium Writers (`1ec1bb60`, `c2c02d08`, `b774772d`), integrated and GPU-verified by Orchestrator (Neon)  
**Scope:** Phase 15 docs, glossary, ICM map, CONTEXT updates, and live Tutorial `4.15` (`HYQ_ABI = 3` untouched; zero edits to `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/`, `ising/`, or the 6 dirty `.gitkeep`s).

## Deliverables
- **`wiki/13-gradients-and-quantum-aware-optimizers.md`** (`346` lines) — finalized with exact verified `opt_ext.h`/`grad.h`/`py/hyq/optimizers.py` APIs, Trap `#52`, live-executed Air CPU snippet (`100%` of `Handle` objects closed via `with ...:`), honest `r025b` Gate 4 disclosure (`QN-SPSA` vs default vs grid-tuned `1-SPSA`), and `r025c` `fd54587` equal-budget 10Q exact & 6Q 256-shot shootout tables.
- **`wiki/06-optimizers-and-algorithms.md`**, **`wiki/CONTEXT.md`**, **`README.md`**, **`CONTEXT.md`** — updated for Phase 15 & `4.1`–`4.15` with direct `.ipynb` links.
- **`glossary/{optimizers,algorithms,python-api,CONTEXT}.md`** — added `opt_ext.h`, `grad.h`, and `py/hyq/optimizers.py`.
- **`map/objects/abi/hyq-optimizers-grad.md`** (`45` lines, **`66/66` exact `path:line` citations**) + regenerated `map/objects/abi/_index.md` (`8` notes), plus `map/{objects,effects}/CONTEXT.md` and `{opt,alg,include/hyq,py}/CONTEXT.md`.
- **`wiki/jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb`** (Tutorial `4.15`) + **`wiki/jupyter_tutorials/CONTEXT.md`** (`15 of 15 tutorials`).

## Live Verification (`r025d` Wave 2)
- **RTX 3050 Ti (`laptop-01`, `USE_CUDA=1`, `sm_86`, Python `3.10.14`, `/tmp/hyq_r025/build/libhyq.so`):** `16.70 s`, `errs=0`, `stderrs=0`, `pngs=3`, `nan_inf_tokens=0`, `'qising' in sys.modules: False`, **`240/240` `Handle`s explicitly closed (`unclosed=0`)**.
  - Exact PSR vs FD (`h=1e-7`): `RY-CZ 5.105e-09`, `U3 1.110e-09`, `PRX 1.261e-09`, `Givens 3.269e-09`.
  - Trap `#52` naive `±π/2`: `QAOA RX(2β) 100.00%`, `Givens` sup. `scale=±0.5` `41.42%`, `QNP[1] 100.00%`, incommensurate `HYQ_PSR_STRICT` rejected.
  - Fubini-Study (`4Q, P=12`): `adjoint` vs `destructive_swap` `4.163e-16`, vs `swap_test` `7.216e-16`, `DIAG`/`BLOCK_DIAG` diag `0.000e+00`.
  - Variance calibration (`3Q, shots=4096, 40 seeds`): median `emp/rep = 1.04x`.
  - 8Q exact shootout (`<= 6000` circ, `EXACT|NOISELESS`, `qpu_equivalent=False`): random `3.6407`, all 11 contenders `3.2489e-02`–`5.2157e-02`, `QNG block_diag` `4.3952e-02`.
  - 6Q 256-shot QWC (`<= 6000` circ, `NOISELESS`, `qpu_equivalent=True`): random `+1.6933 (+1.7711)`, `1-SPSA +0.1206 (+0.0838)`, `GradVQE Adam +0.1855 (+0.0916)`, `PSR+Adam +0.2378 (+0.0950)`, `RotosolveOpt -0.2091 (+0.1113)`, `PSR+L-BFGS +0.1659 (+0.1507)`, `QN-SPSA +0.3534 (+0.2042)`, `FD+L-BFGS +9.6753 (+9.6931)`, `COBYLA +0.8722 (+0.9471, 1042 circ)`.
  - 4Q `VQD` (`K=3`): `lbfgs_psr max_ov=5.13e-07`, `cobyla max_ov=1.15e-03`.
  - **Live CUDA parity:** `PSR 8Q` `cpu=0.0051s gpu=0.0179s max|dG|=5.33e-15`; `GradVQE 8Q` `cpu=0.0795s gpu=0.2585s |dE|=4.44e-15`; `NoisyPTM` (`synthetic-heron-14q`, `4Q`) `max|dG|=4.44e-16`.
- **Air CPU scratch re-check (`build/libhyq.dylib`):** `errs=0`, `pngs=3` (after fixing `NoisySim`/`GpuNoisySim` `Compiler(hw)` + `HYQ_CP_CLIP_AER` in Cell 4).
- **Visual QA (`3/3` PNGs via `read_file`):** Fixed clipped `RTX 305` title and overlapping parity textbox in Figure `3(C)` (`ylim * 1.42`); re-executed on RTX 3050 Ti & re-inspected clean.
