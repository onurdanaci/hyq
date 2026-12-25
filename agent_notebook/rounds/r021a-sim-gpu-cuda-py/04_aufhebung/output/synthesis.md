# `r021a-sim-gpu-cuda-py` — `04_aufhebung` Synthesis

- **Outcome:** **`done`** — CUDA GPU simulator backend (`include/hyq/gpu.h`, `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `TRAJECTORIES`, clean CPU stub, `py/hyq/gpu.py`) accepted after Claude Opus strike (`1e45488`), report (`128ccc5`), Carbon initial `FAIL` (`188a1ff`), Opus Re-Strike #1 (`b96c14f`), Carbon `RE-AUDIT #1` **`PASS`** (`732c349b`), and 3-host + CUDA + `compute-sanitizer` verification (`748c075e`).
- **Frozen ABI Preserved:** Zero edits to `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa}.h` or `py/hyq/_abi.py`; `HYQ_ABI = 3` unchanged; `include/hyq/gpu.h` is strictly additive.
- **Canonical Idle `G5` Benchmarks (`laptop-01` RTX 3050 Ti `sm_86`, `bench2-idle`, `runs/20261225T000200Z-laptop-01-bench2-idle-laptop01`):**
  - All 9 gates **`PASS`**: `NATIVE_SV` `22Q` `51.76×` (`0.1260 s` vs `6.5226 s` 1T CPU), `26Q` `2.291 s` (`< 2.5 s`); `PTM_PAULI` `12Q` noisy `2.61×`, `13Q` clean `2.84×`; `SUPEROP_2N` `12Q` noisy `2.75×`, `11Q` vs `DENSITY_MAT` `364.9×`, fold ratio `1.016`; `TRAJECTORIES` `18Q` `1024`-shot `2.31×`, `128`-shot `0.0331 s` (`5.88×`).
- **Trap Promoted:** **Trap #50** (cross-twirl-sample `hyq_compile_fn` shape/layout drift & self-validating multi-step device accumulators) appended to `_shared/traps.md`.
- **Next Gate:** Unblocks **`r021b-gpu-examples-tutorials-docs` Wave 2** (GPU examples, `HYQ_USE_GPU` across `_tutorial_utils.py` + all 8 tutorials run on `laptop-01` RTX 3050 Ti and Air CPU, live `bench2-idle` numbers into `wiki/08`, `glossary/` & `README.md` refresh).
