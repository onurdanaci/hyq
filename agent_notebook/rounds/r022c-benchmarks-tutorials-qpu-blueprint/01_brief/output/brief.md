# `r022c-benchmarks-tutorials-qpu-blueprint` — `01_brief`

- **Wave 1 (parallel with Opus `r022a`/`r022b` — zero overlap with `include/`, `alg/`, `py/`, `Makefile`):**
  1. `wiki/10-cloud-qpu-orchestration-blueprint.md` (embedding `assets/cloud_qpu_architecture.png`): grounded in `8a1ec7f1`'s exact `path:line` contact-point map (`PythonQpuBackend`, `hyq_backend` vtable, `hyq_compiler_export_qasm3`, `Record`/`Replay`/`promote_log`, `ZNE`, `ReadoutFix`, `CalBundle`, `fetch_ibm_cal.py`), covering all 5 gap areas (QASM3 dialect/translation, sync vs async job-ID journal, `mitigation_owner` anti-double-mitigation contract, C++/CUDA warm-start -> Python Cloud QPU handoff, QPU-second/dollar `quote()` budgets) + concrete Phase 13 adapter blueprint.
  2. Tutorial `4.10` (`wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb`): **fair, apples-to-apples CPU vs GPU benchmark** — warm medians of 5 after 1 warmup + cold 1st-call comparison, explicit 1T `NATIVE_SV` CPU vs 16T OpenMP (`PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, `TRAJECTORIES`) disclosure, empirical crossover curves (`SV`, `PTM`, `SO`, `TRAJ`), `SUPEROP_2N` fold-5/fold-1 invariance, `HYQ_E_MEMORY` VRAM reserve check, and end-to-end algorithm timings (`VQE`, `QAOA`, `HHL`, `QKernel`). Runs live on **`laptop-01` RTX 3050 Ti vs 16T CPU** (committed with live GPU figures & PNGs!) and degrades gracefully on CPU-only Air (`exit 0`, plotting CPU data + canonical `bench2-idle` reference).
  3. Update `wiki/CONTEXT.md` and `wiki/jupyter_tutorials/CONTEXT.md`.
- **Wave 2 (after `r022a` + `r022b` close):**
  1. `wiki/09-shadows-hadamard-ansatz-library.md` — undergrad pedagogical chapter covering Local Clifford Classical Shadows (`{1:X,2:Y,3:Z}`, MoM, U-statistic purity/Rényi-2, 1-RDM PQK bridge), Hadamard / `2n` Destructive-SWAP / `2n+1` SWAP tests, and the Ansatz & Kernel library.
  2. `glossary/` refresh (`CONTEXT.md`, `algorithms.md`, `python-api.md`, `examples-acceptance.md`).
  3. Tutorial `4.9` (`wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb`) — standalone tutorial demonstrating Classical Shadows, Hadamard/SWAP primitives, `HEA`/`NP-Fabric`/`UCCSD`, and `2n` SWAP / Shadow-PQK kernels, verified on Air CPU & `laptop-01` GPU.

## Kill Gates
- Wave 1: Carbon cold audit `PASS`, Tutorial `4.10` executed live on `laptop-01` (`0` errors, `0` `NaN`s, embedded PNGs) AND verified graceful on Air CPU (`exit 0`), `links.py` `0 broken`.
- Wave 2: Carbon cold audit `PASS`, Tutorial `4.9` executed on Air CPU + `laptop-01` GPU (`0` errors, `0` `NaN`s, embedded PNGs), `links.py` `0 broken`, `check_boundaries.py` `pass`.
