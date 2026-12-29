---
title: "hyq Master Table of Contents — Cozy Onboarding & Learning Map"
description: "Persona-by-OS quick-start matrix, Mermaid learning map, manual lessons 00-08, all 11 glossary cards, 15 wiki chapters, 17 tutorials, and runnable examples"
type: manual-toc
status: active
---

# Welcome to `hyq` — Master Table of Contents

Pull up a chair. Whether you are a curious high-school student seeing your first spinning-coin qubit, an undergraduate pairing code with lectures, a researcher running hybrid workflows, or an LLM agent orienting inside `< 8,000` tokens, this single page maps the whole repository.

> **Scaffold status (`r028b`, `Q6`):** All `9` manual folders (`00`–`08`) currently start as valid `status: stub` placeholders so every link below resolves today. Full cozy narrative lessons and live-executed `matplotlib` notebooks populate `00`–`04` in **`r028c`** and `05`–`08` in **`r028d`**. All `11` glossary cards, `15` wiki chapters, `17` Jupyter tutorials, and `examples/` scripts are already live!

## 1. Quick-Start Matrix (Persona × OS)

First time on this machine? Open [INSTALL.md](../INSTALL.md) for your operating system, then follow your row below.

| Persona | Recommended Trail | macOS (`arm64` / `x86_64`) | Linux (CPU / CUDA) | Windows (`WSL2` / native) | HPC Cluster (no `sudo`) |
|---|---|---|---|---|---|
| **Brand New / High School** (`Level 0`) | `INSTALL` -> `00` -> `01` -> `02` -> `03` | [Ch. 1 macOS](../INSTALL.md#chapter-1--macos-apple-silicon-arm64-m1m2m3m4--intel-x86_64) (`HYQ_CUDA=0`) | [Ch. 2 Linux](../INSTALL.md#chapter-2--linux-ubuntudebian-fedorarhel-arch--cpu--nvidia-cuda) (CPU or CUDA) | [Ch. 3 WSL2](../INSTALL.md#chapter-3--windows-wsl2-recommended-primary-path--honest-native-specs) (inside `~`) | [Ch. 4 HPC](../INSTALL.md#chapter-4--unix-hpc-cluster-with-no-sudo-access) (module load) |
| **Undergrad** (`Level 1–2`) | `00` -> `01`..`06` + `wiki/01`..`07` | External `~/venvs/hyq` + `make all` | `make all` + optional `nvcc` | WSL2 Ubuntu + `~/venvs/hyq` | `--no-index` wheelhouse; never `snellius` |
| **Researcher / Engineer** (`Level 2–3`) | `00` -> `04` -> `05` -> `06` -> `07` + `4.1`–`4.17` | OpenMP via Homebrew LLVM/GCC (opt.) | `HYQ_USE_GPU=1` per script on CUDA | WSL2 + host NVIDIA driver (`Path 3A`) | DelftBlue `--mem-per-cpu=3900M` |
| **Ising / QUBO / D-Wave** (sibling `qising`) | `00` -> `08` + `wiki/12` + `4.13`–`4.14` | `make qising` (`QISING_ABI = 1`) | `make qising` (+ opt. CUDA `bSB`/`PT`) | WSL2 `make qising` (zero `hyq` import) | `make qising` on CPU or CUDA node |
| **LLM Agent** (`< 8,000` tok) | [AGENTS.md](../AGENTS.md) -> `manual/00` -> [python-api.md](../glossary/python-api.md) | `HYQ_LIB=build/libhyq.dylib` | `HYQ_LIB=build/libhyq.so` | WSL2 `build/libhyq.so` or `HYQ_LIB=*.dll` | Check `_shared/fleet/CONTEXT.md` first |

## 2. Learning-Path Flowchart

```mermaid
flowchart TD
    INST["INSTALL.md (macOS / Linux / WSL2 / HPC)"] --> M00["00 Install & Doctor (Level 0)"]
    M00 --> M01["01 Qubits, Gates & First Circuit (Level 0)"]
    M01 --> M02["02 Compiling & Hardware Configs (Level 1)"]
    M02 --> M03["03 Noiseless vs Noisy Simulators (Level 1)"]
    M03 --> M04["04 Error Mitigation & Inspection (Level 2)"]
    M04 --> M05["05 Optimizers & Config Files (Level 2)"]
    M05 --> M06["06 Your First Algorithms (Level 2)"]
    M06 --> M07["07 DQE, Cutting, Shadows & Cloud (Level 3)"]
    M00 --> M08["08 Sibling Ising, QUBO & D-Wave (qising)"]
    M07 --> GLO["Glossary (11 Reference Cards)"]
    M07 --> WIK["Wiki (Chapters 01-15)"]
    M07 --> TUT["Jupyter Tutorials (4.1-4.17)"]
    M08 --> W12["Wiki 12 & Tutorials 4.13-4.14 (Zero hyq)"]
```

## 3. Table A — Manual Lessons (`00`–`08`, `status: stub` until `r028c`/`r028d`)

All `9` lessons will run end-to-end in `< 10 s` on CPU (`HYQ_USE_GPU=0`), will include `matplotlib` figures, and will close every C handle with `ExitStack`.

| # | Lesson (`lesson.md`) | Notebook | Level | Est. Time | Status / Wave | Outgoing Jump Preview |
|---|---|---|---|---|---|---|
| `00` | [Install & Doctor](00_install_and_doctor/lesson.md) | [lesson.ipynb](00_install_and_doctor/lesson.ipynb) | `Level 0` | `8 min` read · `2 s` run | `stub` (`r028c`) | [abi-types](../glossary/abi-types.md) · [wiki/01](../wiki/01-architecture-and-abi.md) · [py_quickstart.py](../examples/py_quickstart.py) |
| `01` | [Qubits, Gates & First Circuit](01_qubits_gates_and_first_circuit/lesson.md) | [lesson.ipynb](01_qubits_gates_and_first_circuit/lesson.ipynb) | `Level 0` | `12 min` read · `2 s` run | `stub` (`r028c`) | [python-api](../glossary/python-api.md) · [wiki/09](../wiki/09-shadows-hadamard-ansatz-library.md) · [4.9](../wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb) |
| `02` | [Compiling & Hardware Configs](02_compiling_and_hardware_configs/lesson.md) | [lesson.ipynb](02_compiling_and_hardware_configs/lesson.ipynb) | `Level 1` | `14 min` read · `3 s` run | `stub` (`r028c`) | [compiler-wrappers](../glossary/compiler-wrappers.md) · [cal](../glossary/cal.md) · [wiki/02](../wiki/02-compilation-and-routing.md) · [hardware_configs](../hardware_configs/CONTEXT.md) |
| `03` | [Noiseless vs Noisy Simulators](03_noiseless_vs_noisy_simulators/lesson.md) | [lesson.ipynb](03_noiseless_vs_noisy_simulators/lesson.ipynb) | `Level 1` | `15 min` read · `3 s` run | `stub` (`r028c`) | [simulators](../glossary/simulators.md) · [wiki/04](../wiki/04-simulators-sv-ptm-superop-traj.md) · [wiki/08](../wiki/08-gpu-acceleration-and-benchmarks.md) · [4.10](../wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb) |
| `04` | [Error Mitigation & Inspection](04_error_mitigation_and_inspection/lesson.md) | [lesson.ipynb](04_error_mitigation_and_inspection/lesson.ipynb) | `Level 2` | `16 min` read · `4 s` run | `stub` (`r028c`) | [compiler-wrappers](../glossary/compiler-wrappers.md) · [wiki/05](../wiki/05-error-mitigation-zne-dd-twirl-ro.md) · [wiki/07](../wiki/07-honesty-and-reproducibility.md) · [py_ourense_qkernel.py](../examples/py_ourense_qkernel.py) |
| `05` | [Optimizers & Config Files](05_optimizers_and_config_files/lesson.md) | [lesson.ipynb](05_optimizers_and_config_files/lesson.ipynb) | `Level 2` | `15 min` read · `4 s` run | `stub` (`r028d`) | [optimizers](../glossary/optimizers.md) · [wiki/13](../wiki/13-gradients-and-quantum-aware-optimizers.md) · [4.15](../wiki/jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb) · [vqa_optimizer_shootout.py](../examples/vqa_optimizer_shootout.py) |
| `06` | [Your First Algorithms](06_your_first_algorithms/lesson.md) | [lesson.ipynb](06_your_first_algorithms/lesson.ipynb) | `Level 2` | `20 min` read · `6 s` run | `stub` (`r028d`) | [algorithms](../glossary/algorithms.md) · [wiki/06](../wiki/06-optimizers-and-algorithms.md) · [wiki/11](../wiki/11-excited-states-varqite-and-shadow-adapt.md) · [4.1](../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb)–[4.12](../wiki/jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb) |
| `07` | [DQE, Cutting, Shadows & Cloud](07_advanced_dqe_cutting_and_cloud/lesson.md) | [lesson.ipynb](07_advanced_dqe_cutting_and_cloud/lesson.ipynb) | `Level 3` | `18 min` read · `5 s` run | `stub` (`r028d`) | [dqe](../glossary/dissipative-quantum-eigensolver.md) · [cut](../glossary/circuit-cutting-and-forging.md) · [wiki/14](../wiki/14-dissipative-quantum-eigensolver.md) · [wiki/15](../wiki/15-circuit-cutting-and-entanglement-forging.md) · [4.16](../wiki/jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb)–[4.17](../wiki/jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb) |
| `08` | [Sibling Ising, QUBO & D-Wave](08_sibling_ising_qubo_dwave/lesson.md) | [lesson.ipynb](08_sibling_ising_qubo_dwave/lesson.ipynb) | `Level 2/3` | `16 min` read · `4 s` run | `stub` (`r028d`) | [ising](../glossary/ising.md) · [wiki/12](../wiki/12-ising-qubo-hubo-and-dwave-annealing.md) · [4.13](../wiki/jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb)–[4.14](../wiki/jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb) |

## 4. Table B — All 11 Glossary Cards & All 15 Wiki Chapters

### Glossary Reference Cards (`../glossary/`, `11/11`)

| Card | Scope | Track |
|---|---|---|
| [abi-types.md](../glossary/abi-types.md) | Status codes, gates, flags, request/reply, vtables, `hyq_hardware`, `hyq_native` | `hyq` (`HYQ_ABI = 3`) |
| [compiler-wrappers.md](../glossary/compiler-wrappers.md) | `hyq_compiler`, 6-step pass order, ZNE, Record, Replay, ReadoutFix, `hyq_run` | `hyq` (`HYQ_ABI = 3`) |
| [simulators.md](../glossary/simulators.md) | All 7 `HYQ_SIM_*` engines, CUDA GPU backend, noise ordering, CP policy | `hyq` (`HYQ_ABI = 3`) |
| [cal.md](../glossary/cal.md) | `cal` parser, 4 auto-detected formats, 2-file cache, `CalBundle` / `CalHardware` | `hyq` (`HYQ_ABI = 3`) |
| [optimizers.md](../glossary/optimizers.md) | `SPSA`, `CMA-ES`, `COBYLA`, Gauss-Newton, plus `opt_ext.h` (`Adam`, `SGD`, `L-BFGS(-B)`, `2-SPSA`, `Powell`, `Nelder-Mead`) | `hyq` (`HYQ_ABI = 3`) |
| [algorithms.md](../glossary/algorithms.md) | `VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `QKernel`, `QAOA`, `excited`, `adaptive`, `grad`, `dqe`, `cut` | `hyq` (`HYQ_ABI = 3`) |
| [dissipative-quantum-eigensolver.md](../glossary/dissipative-quantum-eigensolver.md) | `DQELindblad` / `DQELocal`, `9` C exports, `ReadoutFix(n_sys)` safety | `hyq` (`HYQ_ABI = 3`) |
| [circuit-cutting-and-forging.md](../glossary/circuit-cutting-and-forging.md) | `cut.h` (`22` C exports), `ForgedVQE`, `CutVQE`, `MuxBackend`, `cut_ffsim.py` | `hyq` (`HYQ_ABI = 3`) |
| [python-api.md](../glossary/python-api.md) | Public `py/hyq` classes and `py/hyq/providers/` cloud adapters | `hyq` (`HYQ_ABI = 3`) |
| [examples-acceptance.md](../glossary/examples-acceptance.md) | Consumer examples, tutorial series, and `acceptance/run_acceptance.py` gates | `hyq` (`HYQ_ABI = 3`) |
| [ising.md](../glossary/ising.md) | Standalone `qising` (`43` C exports), `py/qising/`, and `py/qising/providers/` | `qising` (`QISING_ABI = 1`) |

### Undergraduate Wiki Chapters (`../wiki/`, `15/15`)

| Ch. | Chapter Title | Track |
|---|---|---|
| `01` | [01 — Architecture & Frozen C99 ABI (`HYQ_ABI = 3`)](../wiki/01-architecture-and-abi.md) | `hyq` |
| `02` | [02 — Compilation & Routing](../wiki/02-compilation-and-routing.md) | `hyq` |
| `03` | [03 — Noise Physics & Complete Positivity (CP)](../wiki/03-noise-physics-and-cp.md) | `hyq` |
| `04` | [04 — Simulators: SV, PTM, Superoperator & Trajectories](../wiki/04-simulators-sv-ptm-superop-traj.md) | `hyq` |
| `05` | [05 — Error Mitigation: ZNE, DD, Twirling & Readout](../wiki/05-error-mitigation-zne-dd-twirl-ro.md) | `hyq` |
| `06` | [06 — Optimizers & Hybrid Quantum Algorithms](../wiki/06-optimizers-and-algorithms.md) | `hyq` |
| `07` | [07 — Honesty & Reproducibility](../wiki/07-honesty-and-reproducibility.md) | `hyq` |
| `08` | [08 — GPU Acceleration & Honest Roofline Benchmarks](../wiki/08-gpu-acceleration-and-benchmarks.md) | `hyq` |
| `09` | [09 — Classical Shadows, Hadamard/SWAP Primitives & Ansatz Library](../wiki/09-shadows-hadamard-ansatz-library.md) | `hyq` |
| `10` | [10 — Cloud QPU Orchestration Blueprint (Phase 13 Architecture)](../wiki/10-cloud-qpu-orchestration-blueprint.md) | `hyq` |
| `11` | [11 — Excited States, VarQITE & Shadow-Pool ADAPT-VQE (plus Live Cloud Providers)](../wiki/11-excited-states-varqite-and-shadow-adapt.md) | `hyq` |
| `12` | [12 — Ising, QUBO, HUBO & D-Wave Annealing (`qising`)](../wiki/12-ising-qubo-hubo-and-dwave-annealing.md) | `qising` |
| `13` | [13 — Gradients & Quantum-Aware Optimizers](../wiki/13-gradients-and-quantum-aware-optimizers.md) | `hyq` |
| `14` | [14 — Dissipative Quantum Eigensolver (`DQE`)](../wiki/14-dissipative-quantum-eigensolver.md) | `hyq` |
| `15` | [15 — Horizontal Circuit Cutting & Entanglement Forging](../wiki/15-circuit-cutting-and-entanglement-forging.md) | `hyq` |

## 5. Table C — All 17 Verified Jupyter Tutorials (`4.1`–`4.17`) & Runnable Examples

### Research Jupyter Tutorials (`../wiki/jupyter_tutorials/`, `17/17`)

| ID | Notebook | Width | Start After | Focus |
|---|---|---|---|---|
| `4.1` | [01_vqe_h2o_8q_np_fabric.ipynb](../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb) | `8Q` | Manual `06` | QNP GateFabric VQE, `CalBundle` cache, QWC & Trap `#41` |
| `4.2` | [02_qaoa_8q_maxcut_sat.ipynb](../wiki/jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb) | `8Q` | Manual `06` | Max-Cut & Exact-Cover QAOA, `RZZ->CZ`, noisy engine checks |
| `4.3` | [03_hhl_8q_linear_system.ipynb](../wiki/jupyter_tutorials/03_hhl_8q_linear_system.ipynb) | `8Q` (+`15Q`) | Manual `06` | Signed-QPE HHL, 8-arm ablation, `15Q` trajectories showcase |
| `4.4` | [04_vqls_8q_linear_system.ipynb](../wiki/jupyter_tutorials/04_vqls_8q_linear_system.ipynb) | `8Q` | Manual `06` | Non-symmetric PDE VQLS, routed `ReadoutFix`, random control |
| `4.5` | [05_rtqkls_8q_linear_system.ipynb](../wiki/jupyter_tutorials/05_rtqkls_8q_linear_system.ipynb) | `8Q/9Q` (+`4Q`) | Manual `06` | TFIM resolvent `RT-QKLS`, Strang Trotter, Trap `#9` & `#32` |
| `4.6` | [06_qkd_skqd_vqe_h2o_8q.ipynb](../wiki/jupyter_tutorials/06_qkd_skqd_vqe_h2o_8q.ipynb) | `8Q` | Manual `06` | Ground-state shootout: HF vs VQE vs SKQD vs QKD |
| `4.7` | [07_qml_pqk_kriging_voronoi_bo.ipynb](../wiki/jupyter_tutorials/07_qml_pqk_kriging_voronoi_bo.ipynb) | `6Q` | Manual `06` | Data-reuploading PQK Kriging & Voronoi-IVR Bayesian opt. |
| `4.8` | [08_qml_pqk_mnist_pca_svm.ipynb](../wiki/jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb) | `6Q` | Manual `06` | 10-digit PCA(6) PQK SVM with noisy `DD+Twirl+RO` parity |
| `4.9` | [09_shadows_hadamard_ansatz_library.ipynb](../wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb) | `2Q–4Q` | Manual `01`, `07` | Classical shadows, Hadamard/SWAP primitives, ansatz & kernels |
| `4.10` | [10_cpu_vs_gpu_fair_benchmark.ipynb](../wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb) | `4Q–24Q` | Manual `03` | Fair CPU vs CUDA GPU benchmark, crossovers, VRAM guard |
| `4.11` | [11_cloud_qpu_warmstart_and_resume.ipynb](../wiki/jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb) | `3Q–4Q` | Manual `04`, `07` | `WarmStartPipeline`, SQLite/JSON `JobManifest` crash-resume |
| `4.12` | [12_excited_states_varqite_shadow_adapt.ipynb](../wiki/jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb) | `2Q–4Q` | Manual `06` | `QSE`, `NO-QKD`, `VQD`, `SSVQE`, `VarQITE`, `QNG`, `ShadowAdapt` |
| `4.13` | [13_ising_qubo_hubo_boltzmann_dwave.ipynb](../wiki/jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb) | `6–160` spins | Manual `08` | Standalone `qising`: BQM/HUBO, QPBO, SQA-PIMC, CUDA, Zephyr |
| `4.14` | [14_ising_linear_systems_l0_lns.ipynb](../wiki/jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb) | `25–120` spins | Manual `08` | Standalone `qising`: `Ax=b`, `REF_KRYLOV_FP64`, `L_0` CS, LNS |
| `4.15` | [15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb](../wiki/jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb) | `2Q–8Q` | Manual `05` | PSR, Trap `#52`, Fubini-Study, 11-arm shootout, CUDA parity |
| `4.16` | [16_dissipative_quantum_eigensolver_dqe.ipynb](../wiki/jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb) | `2Q–23Q` | Manual `07` | `DQELindblad` & `DQELocal`, Ourense `ReadoutFix(n_sys)`, GPU |
| `4.17` | [17_circuit_cutting_and_entanglement_forging.ipynb](../wiki/jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb) | `3Q–5Q` (`8Q` global) | Manual `07` | Forging, multi-block cutting, `MuxBackend`, Ourense & GPU parity |

### Key Runnable Scripts (`../examples/*.py` & [examples/README.md](../examples/README.md))

| Script | Prepared By | What It Runs |
|---|---|---|
| [py_quickstart.py](../examples/py_quickstart.py) | Manual `00`, `01` | Minimal `2Q` `VQE` on `NoiselessSim` and `NoisySim` (`synthetic-heron-14q`) |
| [py_gpu_quickstart.py](../examples/py_gpu_quickstart.py) | Manual `03` | `gpu_available()`, `GpuNoiselessSim`, `GpuNoisySim`, and CPU parity |
| [py_gpu_all_algorithms.py](../examples/py_gpu_all_algorithms.py) | Manual `03`, `06` | Smoke runner across `7` core algorithms on `GpuNoiselessSim` |
| [py_ourense_qkernel.py](../examples/py_ourense_qkernel.py) | Manual `04` | `5Q` swap-test classifier on `ibmq-ourense-2019-09-29` (`CP_CLIP_AER`, ZNE) |
| [py_fault_tolerant_vqe.py](../examples/py_fault_tolerant_vqe.py) | Manual `04`, `06` | `4Q` `VQE` with flaky `PythonQpuBackend`, retries, and `Record`/`Replay` |
| [vqa_optimizer_shootout.py](../examples/vqa_optimizer_shootout.py) | Manual `05` | Equal-budget `11`-optimizer TFIM VQE shootout (CPU & opt. GPU) |
| [dqe_cooling_demo.py](../examples/dqe_cooling_demo.py) | Manual `07` | `DQELindblad` vs `DQELocal`, Ourense noise, and optional CUDA parity |
| [cut_forge_workflows.py](../examples/cut_forge_workflows.py) | Manual `07` | `4` `8Q` workflows (`W1`–`W4`), Ourense `ReadoutFix`, and GPU parity |
