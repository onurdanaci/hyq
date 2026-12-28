# `hyq` & `qising` Engineering Status Dossier (`2026-12-28`)

- **Date Stamp:** `2026-12-28`
- **Verified `HEAD` Commit:** `9ab5c3b` (`9ab5c3b771d52db540823dacee8f01d892249e1a`)
- **Latest Commit Subject:** `r025d(aufhebung): PASS (0/0/0) & done — wiki/13, glossary, map, live RTX 3050 Ti + Air CPU Tutorial 4.15 (Phase 15 complete, 39/39 done)`
- **Pipeline Status:** Phases `0`–`15` complete · **`39 / 39` Polemos rounds `done`** · **`0` active rounds**
- **Public C99 ABIs:** `HYQ_ABI = 3` (frozen gate-model shelf + 10 additive extension headers) · `QISING_ABI = 1` (standalone sibling Ising/annealing shelf, `43 / 43` `qising_*` exports, zero `hyq` coupling)
- **Institutional Memory:** `52` source-verified engineering traps (`_shared/traps.md`) · `375` stamped multi-host execution records (`runs/`) · `13` Wiki chapters · `15` live-executed CPU+GPU Jupyter tutorials (`4.1`–`4.15`)

---

## 1. Executive Snapshot & Quantitative Repository Inventory

### 1.1 Orientation

This repository hosts a dual-track, standalone C99/C++17/CUDA hybrid quantum and classical/quantum-inspired optimization engine with thin, standard-library-only Python `ctypes` bindings, governed under the Interpretable Context Methodology (ICM) and cross-vendor Polemos red-team verification. The primary track, **`hyq`** (`build/libhyq.{dylib,so}`), implements a frozen C99 gate-model contract (`HYQ_ABI = 3`) spanning symbolic circuit compilation and hardware routing, ahead-of-time (AOT) gate/noise-channel fusion, five CPU simulator backends plus four FP64 CUDA `sm_86` GPU simulator kernels, multi-format QPU calibration parsing and binary superoperator caching, classical derivative-free/first-order/quasi-Newton optimizers, circuit-aware parameter-shift and Fubini-Study natural-gradient engines, 16 hybrid quantum algorithm state machines, classical shadows, Hadamard/SWAP primitives, ansatz/kernel builders, and lazy cloud gate-QPU adapters. The sibling track, **`qising`** (`build/libqising.{dylib,so}`, `QISING_ABI = 1`), is a strictly isolated Ising, QUBO, HUBO, defect-correction linear-system, binary/$L_0$ compressed-sensing, Large Neighborhood Search (LNS), stream-isolated CUDA (`bSB`, `dSB`, graph-colored `PT`), Cai–Macready–Roy (CMR) minor-embedding, and D-Wave annealing library sharing zero headers, symbols, or Python imports with `hyq`.

### 1.2 Quantitative Repository Inventory (Verified at Commit `9ab5c3b`)

> [!NOTE]
> Counts below were computed directly via read-only tree traversal at commit `9ab5c3b` immediately prior to authoring `agent_notebook/engine_status_28dec26.md`. Excluded directories: `.git/`, `build/` (including `examples/build/`), `__pycache__/`, `.pytest_cache/`, `.ipynb_checkpoints/`, `.mypy_cache/`. Excluded OS metadata: `.DS_Store`. Excluded binary assets: `6` PNG figures (`5` in `wiki/assets/*.png`, `1` in `_shared/architecture_loop.png`). All remaining `2,517` tracked/workspace files are UTF-8 text totaling `158,940` lines (`144,254` non-empty lines). Across the `15` Jupyter notebooks (`16,466` raw JSON lines), cell inspection counts `117` code cells (`9,193` Python source lines) and `108` markdown cells.

#### Breakdown by Language / File Type

| Language / Type | Files | Total Lines | Non-Empty Lines | Primary Locations |
|---|---:|---:|---:|---|
| C (`.c`) | `75` | `52,141` | `49,789` | `core/`, `compile/`, `opt/`, `alg/`, `cal/`, `sim/` GPU stub & tests, `ising/` tests & stub, `examples/` |
| Markdown (`.md`) | `1,798` | `43,375` | `35,619` | `wiki/`, `glossary/`, `map/`, `agent_notebook/`, `runs/`, `_shared/`, `CONTEXT.md` cards |
| Python (`.py`) | `83` | `26,057` | `22,511` | `py/hyq/`, `py/qising/`, `py/tests/`, `_tools/`, `examples/`, `acceptance/`, `wiki/` |
| Jupyter (`.ipynb`) | `15` | `16,466` | `16,466` | `wiki/jupyter_tutorials/01_*.ipynb` .. `15_*.ipynb` (`117` code cells / `9,193` code LOC) |
| C++17 (`.cpp`) | `13` | `6,884` | `6,606` | `sim/src/hyq_sim.cpp` (`1`), `ising/src/*.cpp` (`8`), `seed/*.cpp` (`4`) |
| JSON (`.json`) | `381` | `4,913` | `4,913` | `runs/*/metrics.json` (`375`), `hardware_configs/*/hardware.json` (`3`), `cal/tests/*.json` (`3`) |
| C/C++ Headers (`.h`) | `25` | `3,041` | `2,714` | `include/hyq/*.h` (`16`), `include/qising/*.h` (`2`), internal `src/*.h` (`7`) |
| CUDA C++17 (`.cu`) | `2` | `2,976` | `2,866` | `sim/src/gpu_kernels.cu` (`1,722` L), `ising/src/gpu_ising.cu` (`1,254` L) |
| Build / Linker / Shell | `20` | `1,595` | `1,356` | `Makefile`, `CMakeLists.txt`, per-library `Makefile`/`CMakeLists.txt`, `ising/src/qising.map`, `.sh` |
| C++ Internal Headers (`.hpp`) | `4` | `1,393` | `1,333` | `sim/src/{superop_2n,trajectories}.hpp` (`2`), `ising/src/{qising_internal,solvers_internal}.hpp` (`2`) |
| Other Text (`.csv`, `.gitkeep`, etc.) | `101` | `99` | `81` | `.gitignore`, `.gitkeep` (`94`), `cal/tests/` CSV fixture (`1`), agent skill licenses/locks (`5`) |
| **Total (UTF-8 Text)** | **`2,517`** | **`158,940`** | **`144,254`** | Plus `6` binary `.png` diagrams (`wiki/assets/` + `_shared/`) |

#### Breakdown by Directory / Subsystem Track

| Directory / Track | Files | Total Lines | Non-Empty Lines | `src/` (`files / L / non-empty`) | `tests/` (`files / L / non-empty`) | Other / Headers / Docs |
|---|---:|---:|---:|---|---|---|
| `include/hyq/` | `17` | `2,132` | `1,904` | — | — | `16` `.h` (`2,113` L / `1,889` ne) + `CONTEXT.md` |
| `core/` | `8` | `4,508` | `4,183` | `3` / `2,514` / `2,374` | `4` / `1,973` / `1,794` | `1` (`CONTEXT.md`; build in `tests/` + root) |
| `compile/` | `7` | `3,301` | `3,119` | `1` / `1,680` / `1,609` | `3` / `1,504` / `1,415` | `3` (`Makefile`, `CMakeLists.txt`, `CONTEXT.md`) |
| `sim/` | `19` | `9,309` | `8,918` | `6` / `5,062` / `4,905` | `10` / `4,040` / `3,843` | `3` (`Makefile`, `CMakeLists.txt`, `CONTEXT.md`) |
| `cal/` | `12` | `4,178` | `4,078` | `4` / `2,147` / `2,085` | `5` / `1,924` / `1,901` | `3` (`Makefile`, `CMakeLists.txt`, `CONTEXT.md`) |
| `opt/` | `13` | `6,127` | `5,756` | `4` / `2,971` / `2,810` | `6` / `3,008` / `2,830` | `3` (`Makefile`, `CMakeLists.txt`, `CONTEXT.md`) |
| `alg/` | `41` | `25,718` | `24,507` | `21` / `12,288` / `11,693` | `17` / `13,085` / `12,526` | `3` (`Makefile`, `CMakeLists.txt`, `CONTEXT.md`) |
| `py/hyq/` | `24` | `8,426` | `7,081` | — | — | `16` top-level `.py` + `8` `providers/*.py` |
| `include/qising/` | `3` | `550` | `490` | — | — | `2` `.h` (`504` L / `458` ne) + `CONTEXT.md` |
| `ising/` | `22` | `11,761` | `11,280` | `14` / `5,970` / `5,671` | `5` / `5,448` / `5,321` | `3` (`Makefile`, `CMakeLists.txt`, `CONTEXT.md`) |
| `py/qising/` | `8` | `1,523` | `1,273` | — | — | `4` top-level `.py` + `4` `providers/*.py` |
| `py/tests/` (`+ py/CONTEXT.md`) | `16` | `7,396` | `6,575` | — | `15` / `7,360` / `6,546` | `test_qising.py` is `578` L (`512` ne); `14` `hyq` files are `6,782` L |
| `examples/` | `12` | `1,187` | `1,040` | — | — | `3` C99 (`582` L), `6` Python (`519` L), `Makefile`, `2` `.md` |
| `acceptance/` | `3` | `1,088` | `956` | — | — | `run_acceptance.py` + `classical.py` (`1,067` L), `CONTEXT.md` |
| `wiki/` | `33` | `20,913` | `19,959` | — | — | `15` `.ipynb` (`16,466` L), `15` `.md` (`2,514` L), `3` `.py` (`1,933` L), `+5` `.png` |
| `glossary/` | `10` | `1,249` | `988` | — | — | `9` symbol reference cards + `CONTEXT.md` |
| `map/` | `27` | `874` | `697` | — | — | ICM System Map (`objects/`, `processes/`, `effects/`, `_meta/`) |
| `agent_notebook/` | `602` | `14,741` | `11,672` | — | — | `512` `.md` across `39` 4-stage rounds & proposals + `90` `.gitkeep` |
| `runs/` | `1,511` | `23,652` | `21,192` | — | — | `375` run folders (`327` `pass`, `48` historical adversarial `fail` logs) |
| `hardware_configs/` | `14` | `638` | `617` | — | — | `3` calibrated topologies (`hardware.json`, `report_cp.md`, `check.md`) |
| `_shared/` & `_tools/` & `_templates/` | `37` | `2,665` | `2,286` | — | — | `_shared` (`16` `.md`, `607` L, `+1` `.png`), `_tools` (`7` `.py`, `1,819` L), `_templates` (`14` f, `239` L) |
| `seed/`, `setup/`, `_archive/`, `<root>`, agent dirs | `78` | `7,004` | `5,683` | — | — | `seed` (`15` f / `1,698` L), `<root>` (`9` f / `726` L), `setup` (`1` f), `_archive` (`2` f), `.agents`/`.claude` (`51` f) |

### 1.3 Chronological Milestone Table: Phases `0`–`15` (`r001`–`r025d`, `39 / 39` `done`)

| Round | Phase | Milestone & Delivered Capability | Verdict |
|---|---|---|---|
| `r001` | `0` | ICM workspace bootstrap, `libhyq_core`, Walk Test, `HYQ_ABI = 3` freeze | `done` |
| `r002` | `1A` | `libhyq_compile`: mandatory 6-step symbolic compiler, affine CSR angles, QASM3 export, Qiskit C `2.6.3` pure-C linkage spike | `done` |
| `r003` | `1B` | `libhyq_sim`: `PTM_PAULI` ($4^n$ cache-blocked SIMD), `DENSITY_MAT`, `NATIVE_SV`, exact CP noise math, WHT sampling | `done` |
| `r004` | `1C` | `libhyq_opt`: callback-free ask/tell `SPSA` and augmented-QR damped `hyq_gauss_newton_step` | `done` |
| `r005` | `2A` | `hyq_vqls`: single-bond `RY-CZ` ansatz, $2^n$ tail tomography, state purification, equilibrated residual refinement | `done` |
| `r006` | `2B` | `hyq_vqe` (QWC clique grouping + ZNE/Readout compatibility) & `hyq_skqd` (Pauli-rot Trotter + symmetry-filtered sparse Lanczos) | `done` |
| `r007` | `3A` | `hyq_rtqkls`: real-time quantum Krylov linear solver with semigroup Hadamard tests, $A^2$ normal equations, SVD-whitened solve | `done` |
| `r008` | `3B` | `hyq_hhl`: uniform-step signed two's-complement QPE, Gray-code `UCR_Y` eigenvalue inversion, post-selected Pauli tomography | `done` |
| `r009` | `3C` | `hyq_qkernel`: exact adjoint fidelity, 1-RDM projected RBF, Blank et al. multi-copy Helstrom swap classifier, C KRR & dual SMO SVM | `done` |
| `r010` | `4A` | Stdlib-only `py/hyq` `ctypes` bindings (`30` LP64 struct assertions), hardware JSON loader, `PythonQpuBackend`, `Record`/`Replay` resume | `done` |
| `r011` | `4B` | Pure-C99 `hyq_cmaes_new` (lazy eigendecomposition) and `hyq_cobyla_new` (simplex trust-region) in `opt/src/cmaes_cobyla.c` | `done` |
| `r012` | `5` | Full-stack consumer acceptance suite (`acceptance/run_acceptance.py` `A1`/`A2`/`A4`) and C/Python domain example callers | `done` |
| `r013` | `6` | `HYQ_SIM_SUPEROP_2N`: computational-basis $2n$-qubit column-major `vec(rho)` $k$-rail cache-blocked Hermitian-mirrored CSR engine | `done` |
| `r014` | `6B` | `HYQ_SIM_TRAJECTORIES`: identity-first Kraus statevector trajectory engine (`18Q`–`24Q`) with bitwise OpenMP determinism | `done` |
| `r015` | `7A` | `cal/` library + additive `include/hyq/cal.h` & `py/hyq/cal.py`: 4-format IBM parser, CP policies, pre-fused `.hyqcal` superop cache | `done` |
| `r016` | `7B` | Additive `include/hyq/qaoa.h` & `alg/src/qaoa.c`: diagonal-Hamiltonian `QAOA` (`MIXER_X`, Hamming-conserving `MIXER_XY_RING`) | `done` |
| `r017` | `8A` | ICM `glossary/` symbol cards and undergraduate pedagogical `wiki/` (`01`–`07`) | `done` |
| `r018` | `8B` | Executed, verified Jupyter tutorials `4.1`–`4.6` (`8Q` VQE, QAOA, HHL `+15Q`, VQLS, RT-QKLS, QKD/SKQD) + 8-arm ZNE/DD/Twirl ablations | `done` |
| `r019` | `9` | QML Jupyter tutorials `4.7` (Voronoi-IVR Kriging BO) & `4.8` (`load_digits` PCA-6 SVM, `C SMO == sklearn`) across SV, `SUPEROP_2N`, `TRAJ` | `done` |
| `r020a` | `10A` | Pure-Python circuit snapshots, 3-tier ASCII/SVG/matplotlib `hyq.draw`, `CircuitTap` / `peek_circuits`, `Compiler.to_qasm3`, `Backend.eval_*` | `done` |
| `r020b` | `10B` | Root `README.md`, conceptual wiki PNGs, glossary quickstarts, `examples/py_quickstart.py`, visual upgrades across tutorials `4.1`–`4.8` | `done` |
| `r021a` | `11A` | Additive `include/hyq/gpu.h`, 4 FP64 CUDA `sm_86` kernels (`NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `TRAJECTORIES`), CPU stub, `py/hyq/gpu.py` | `done` |
| `r021b` | `11B` | `laptop-01` CUDA fleet card, `wiki/08` roofline chapter, C/Python GPU examples, `HYQ_USE_GPU=1` live RTX 3050 Ti tutorial verification | `done` |
| `r022a` | `12A` | Additive `include/hyq/shadows.h` (local-Clifford classical shadows, MoM, U-statistics) + `include/hyq/primitives.h` (Hadamard/SWAP/controlled) | `done` |
| `r022b` | `12B` | Additive `include/hyq/ansatz.h`: `HEA`, `RY-CZ`, `NP-Fabric`, JW `UCCSD`, 5 `FeatureMap`s, 6-mode `QKernelExt`, state-prep, Trotter, `VQLSAnsatz` | `done` |
| `r022c` | `12C` | `wiki/09` (shadows/primitives/ansatz), `wiki/10` (cloud QPU blueprint), live CPU+GPU Tutorials `4.9` & `4.10` (fair CPU vs GPU benchmark) | `done` |
| `r023a` | `13A` | Stdlib-only `py/hyq/providers/` (`CloudQpuAdapter`, SQLite/JSON `JobManifest`, `translate`, `MockCloudTransport`, 4 lazy SDKs) + `fetch_ibm_cal.py` v2 | `done` |
| `r023b` | `13B` | Additive `include/hyq/excited.h`: regularized Hermitian GEVP, `QSE`, `NO-QKD` (`CTRL_BOTH`), 3-mode `VQD`, weighted `SSVQE` | `done` |
| `r023c` | `13C` | Additive `include/hyq/adaptive.h`: `QNG` & McLachlan `VarQITE` (`DIAG`/`BLOCK_DIAG`/`FULL` Fubini-Study) + `ShadowAdapt` | `done` |
| `r023d` | `13D` | `map/` refresh, `wiki/11`, glossary updates, and live CPU+GPU Tutorials `4.11` (cloud warm-start/crash-resume) & `4.12` (excited/adaptive) | `done` |
| `r024a` | `14A` | Sibling `qising` (`include/qising/core.h`, `QISING_ABI = 1`): BQM/HUBO IR, Rosenberg quadratization, QPBO roof-duality presolve, CPU SA/Tabu/SQA | `done` |
| `r024b` | `14B` | Additive `include/qising/solvers.h`: invariant-$J$ defect-correction `Ax=b`, `REF_KRYLOV_FP64` (PCG/CGLS), binary/$L_0$ LS, LNS decomposer | `done` |
| `r024c` | `14C` | Stream-isolated `sm_86` CUDA `CUDA_BSB`/`CUDA_DSB`, factored SpMM `W^T M W`, graph-colored Glauber `CUDA_PT`, `libhyq`+`libqising` `dlopen` coexistence | `done` |
| `r024d` | `14D` | Deterministic C++17 CMR minor-embedder + topology cache, `0`-ULP autoscale, stdlib `py/qising/`, lazy D-Wave physical/Leap adapters & `MockDWaveTransport` | `done` |
| `r024e` | `14E` | `wiki/12`, `glossary/ising.md`, `map/objects/ising/`, and live CPU+GPU standalone `qising` Tutorials `4.13` & `4.14` | `done` |
| `r025a` | `15A` | Layer A `include/hyq/opt_ext.h`: `hyq_grad_opt`, `Adam`/`AMSGrad`/`AdamW`, `SGD`/Nesterov + SNR damping, `L-BFGS(-B)`, `FDGradOpt`, `2-SPSA`, `Powell`, `NM` | `done` |
| `r025b` | `15B` | Layer B `include/hyq/grad.h`: spectrum inspector, 1-req PSR & Fubini-Study, Wierichs `PSROpt`, DFT `RotosolveOpt`, $O(1)$ `QNSPSA`, `GradVQE`, inner enums | `done` |
| `r025c` | `15C` | Stdlib `py/hyq/optimizers.py` (`15`-struct layout check, `15/15` C==Py bitwise parity) & equal-budget `examples/vqa_optimizer_shootout.py` | `done` |
| `r025d` | `15D` | `wiki/13`, `wiki/06`, glossary, `map/objects/abi/hyq-optimizers-grad.md` (`66/66` citations), and live CPU+GPU Tutorial `4.15` (`240/240` handles closed) | `done` |

---

## 2. Architecture, Firewalls & Build Profiles

### 2.1 Core Architectural Principle

**C99, C++17, and CUDA own all numerical, combinatorial, compilation, and state-evolution heavy lifting; a thin, zero-dependency Python standard-library `ctypes` layer owns orchestration, visualization, durable job manifests, and all external cloud QPU HTTP/SDK transport.** Neither `libhyq` nor `libqising` ever links `libpython`, `libcurl`, or vendor cloud SDKs. Algorithms in `alg/` emit pure data requests (`hyq_request`) through a callback-free state machine (`hyq_alg::next` / `feed` / `report`) and never know whether the servicing `hyq_backend` is a single-thread C99 reference statevector, a 16-thread AVX2/NEON superoperator simulator, an Ampere `sm_86` CUDA kernel, a fault-tolerant binary replay wrapper, or a remote IBM/Braket/IonQ/IQM QPU.

### 2.2 Dual-Track System Diagram

```mermaid
flowchart TD
    subgraph HYQ_TRACK["Gate-Model Track: hyq (HYQ_ABI = 3 Frozen + Additive Extensions)"]
        HCORE["core/ (core.h: vtables, hyq_run, ZNE, ReadoutFix, Record/Replay, RefSV)"]
        HDEV["include/hyq/device.h (hyq_hardware, hyq_native, hyq_compile_fn)"]
        HCOMP["compile/ (compile.h: 6-step pass pipeline, affine CSR angles, QASM3, optional Qiskit C 2.6.3)"]
        HSIM["sim/ (sim.h + gpu.h: SV, PTM_PAULI, SUPEROP_2N, DENSITY_MAT, TRAJECTORIES + CUDA sm_86)"]
        HCAL["cal/ (cal.h: 4-format IBM parser, CP floor policy, pre-fused .hyqcal cache)"]
        HOPT["opt/ (opt.h + Layer A opt_ext.h: SPSA, 2-SPSA, GN, CMA-ES, COBYLA, Adam, SGD, L-BFGS-B, FD, Powell, NM)"]
        HALG["alg/ (alg.h, qaoa.h, shadows.h, primitives.h, ansatz.h, excited.h, adaptive.h, Layer B grad.h)"]
        HPY["py/hyq/ (stdlib ctypes: 30+15 struct checks, draw.py, tap.py, optimizers.py)"]
        HCLOUD["py/hyq/providers/ (Python-only CloudQpuAdapter, SQLite/JSON JobManifest, lazy IBM/Braket/IonQ/IQM + Mock)"]

        HDEV --> HCORE
        HCOMP --> HCORE
        HCOMP --> HDEV
        HSIM --> HCORE
        HSIM --> HDEV
        HCAL --> HCORE
        HCAL --> HDEV
        HCAL --> HSIM
        HOPT --> HCORE
        HALG --> HCORE
        HALG --> HOPT
        HPY --> HCORE
        HPY --> HCOMP
        HPY --> HSIM
        HPY --> HCAL
        HPY --> HOPT
        HPY --> HALG
        HCLOUD --> HPY
    end

    subgraph QISING_TRACK["Sibling Annealing Track: qising (QISING_ABI = 1, 43 qising_* Exports)"]
        QCORE["include/qising/core.h & solvers.h (zero hyq includes, LP64 versioned structs)"]
        QCPU["ising/ CPU (BQM/HUBO, Rosenberg, QPBO max-flow presolve, OpenMP SA / Tabu / SQA-PIMC)"]
        QSOLV["ising/ Solvers (invariant-J Ax=b, REF_KRYLOV_FP64 PCG/CGLS, Binary/L0 CS, LNS, CMR Embedder)"]
        QCUDA["ising/ CUDA sm_86 (stream-isolated CUDA_BSB, CUDA_DSB, factored SpMM, colored CUDA_PT)"]
        QPY["py/qising/ (stdlib ctypes: 7 struct checks, zero hyq imports, GIL-releasing CDLL)"]
        QDWAVE["py/qising/providers/ (Python-only lazy DWavePhysicalProvider, LeapHybridProvider, MockDWaveTransport)"]

        QCPU --> QCORE
        QSOLV --> QCPU
        QCUDA --> QCORE
        QPY --> QCORE
        QPY --> QSOLV
        QPY --> QCUDA
        QDWAVE --> QPY
    end

    FW["Bidirectional Firewall (_tools/check_boundaries.py): Zero Cross-Includes, Zero Cross-Imports, Separate CUDA Streams"]
    HYQ_TRACK -.-> FW
    QISING_TRACK -.-> FW
```

### 2.3 Exact Firewall Rules Enforced by `_tools/check_boundaries.py`

Running `python3 _tools/check_boundaries.py` scans every `.h`, `.hpp`, `.c`, `.cc`, `.cpp`, `.cu`, `.cuh`, and `.py` file across `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/`, and `ising/` and hard-fails (`exit 1`) on any violation of three rule families:

1. **Gate-Model `#include` Layering Firewall:**
   - `include/hyq/core.h`: may `#include` **only** `<stddef.h>` and `<stdint.h>`.
   - `include/hyq/opt_ext.h` (Phase 15 Layer A): may `#include` **only** `"core.h"` and `"opt.h"`.
   - `include/hyq/grad.h` (Phase 15 Layer B): may `#include` **only** `"core.h"`, `"opt.h"`, `"opt_ext.h"`, and `"primitives.h"`.
   - `core/`: forbids `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`, `opt_ext.h`, `grad.h`, `gpu.h`, `cuda_runtime.h`, `Python.h`, `qiskit.h`, TKET, Qulacs, Scaluq.
   - `opt/`: allows only `core.h`, `opt.h`, `opt_ext.h`, and standard C/math headers; explicitly forbids `device.h`, `compile.h`, `sim.h`, `alg.h`, `grad.h`, `qaoa.h`, `shadows.h`, `primitives.h`, `ansatz.h`, `excited.h`, `adaptive.h`, `cal.h`, `gpu.h`, `cuda_runtime.h`, `Python.h`, `qiskit.h`.
   - `alg/`: allows `core.h`, `opt.h`, `opt_ext.h`, `alg.h`, and `alg`-layer additive headers (`qaoa.h`, `shadows.h`, `primitives.h`, `ansatz.h`, `excited.h`, `adaptive.h`, `grad.h`); strictly forbids `device.h`, `compile.h`, `sim.h`, `gpu.h`, `cuda_runtime.h`, `Python.h`, `qiskit.h`.
   - `compile/`: allows `core.h`, `device.h`, `compile.h`, and optional Qiskit C / TKET C++; forbids `alg.h`, `sim.h`, `opt_ext.h`, `grad.h`, `gpu.h`, `cuda_runtime.h`, `Python.h`.
   - `sim/`: allows `core.h`, `device.h`, `sim.h`, `gpu.h`, CUDA runtime, OpenMP, and optional Scaluq/Qulacs; forbids `alg.h`, `compile.h`, `opt_ext.h`, `grad.h`, `Python.h`, `qiskit.h`, TKET. Only `sim/` may include `gpu.h`; only `sim/` and `ising/` may include `cuda_runtime.h`.
   - `cal/`: allows `core.h`, `device.h`, `sim.h`, `cal.h`, and standard C/math headers; forbids `alg.h`, `opt.h`, `compile.h`, `opt_ext.h`, `grad.h`, `gpu.h`, `cuda_runtime.h`, `Python.h`, `qiskit.h`.

2. **Bidirectional Sibling Firewall (`hyq` <-> `qising`):**
   - `include/qising/core.h` may `#include` **only** `<stddef.h>` and `<stdint.h>`.
   - No header in `include/qising/*.h` may `#include` any `hyq/*` header, `Python.h`, `qiskit.h`, `cuda_runtime.h`, `cusparse.h`, or `cublas_v2.h`.
   - `ising/` forbids any `hyq/*` path, bare `"core.h"` (must be `"qising/core.h"`), all 17 gate-model/external headers (`device.h` .. `grad.h`, `Python.h`, `qiskit.h`), and any `tket`/`qulacs`/`scaluq` header.
   - All gate-model directories (`include/hyq`, `core`, `compile`, `sim`, `opt`, `alg`, `cal`) forbid `qising/*`, `solvers.h`, `cusparse.h`, and `cublas_v2.h`.
   - Python sibling firewall: `py/qising/**/*.py` forbids `import hyq` / `from hyq ...`, and `py/hyq/**/*.py` forbids `import qising` / `from qising ...`.

3. **Zero Application-Domain Leakage Firewall:**
   - Case-insensitive whole-word regex scan across all 9 engine code directories (`include`, `core`, `compile`, `sim`, `opt`, `alg`, `cal`, `py`, `ising`) forbids 5 specific application-domain nouns (chemistry and hydraulic domain vocabulary is restricted strictly to consumer callers in `examples/` and `acceptance/`).

### 2.4 Build Matrix & Profiles

Both portable POSIX `Makefile`s (requiring zero CMake on minimal nodes) and `CMakeLists.txt` (`cmake_minimum_required(VERSION 3.16)` with `CMAKE_POLICY_VERSION_MINIMUM=3.5` for CMake 4 compatibility) are maintained at the repository root and per library.

| Build Dimension | `hyq` Gate-Model Track | `qising` Annealing Track |
|---|---|---|
| Primary Output | `build/libhyq_core.a`, `build/libhyq_core.{dylib,so}`, `build/libhyq.{dylib,so}` | `build/libqising.{dylib,so}` (`make qising` or `make -C ising`) |
| Language Standards | C sources: `-std=c99 -pedantic -Wall -Wextra -Werror`; `sim/`: `-std=c++17` | Public headers & tests: `-std=c99 -pedantic -Werror`; `ising/src/*.cpp`: `-std=c++17` |
| Shared-Lib Symbol Visibility | Standard C externs across unified objects | `-fvisibility=hidden`; macOS `-Wl,-exported_symbol,_qising_*`, Linux `--version-script=src/qising.map` (`QISING_1`: strictly `43` `qising_*` exports) |
| Header Syntax Gate | `build/header_check.stamp` compiles all `16` `include/hyq/*.h` under both `-std=c99` and `-std=c++17` | `make qising-header-check` compiles both `include/qising/*.h` under `-std=c99` and `-std=c++17` |
| OpenMP | Auto-probed via compiler test (`-fopenmp` on Linux GCC / Homebrew Clang; clean single-thread fallback on Apple Clang without `libomp`) | Same auto-probed `-fopenmp`; `digest-check` asserts bitwise identical digests across `OMP_NUM_THREADS=1,4,16` |
| CUDA (`sm_86` default) | `HYQ_CUDA=auto\|1\|0` (`auto` probes `nvcc` / `/usr/local/cuda/bin/nvcc`). `USE_CUDA=1` compiles `sim/src/gpu_kernels.cu` (`-lcudart -Wl,-rpath`); `USE_CUDA=0` links pure-C99 `sim/src/gpu_stub.c` | `USE_CUDA=0` (default in `ising/Makefile`, forwarded from root `make qising`) links `ising/src/gpu_stub.c`; `USE_CUDA=1` compiles `ising/src/gpu_ising.cu` (`-lcusparse -lcublas -lcudart -Wl,-rpath`) |
| Optional Qiskit C | `QISKIT_C_ROOT=<path>` sets `-DHYQ_HAVE_QISKIT_C=1` and links `-lqiskit` (`2.6.3`, zero `libpython` linkage); unset uses deterministic built-in C99 Pass 1 | Not applicable (forbidden by boundary firewall) |
| Sanitizers | `make test-ubsan`, `make test-asan` (`-fsanitize=address,undefined -fno-omit-frame-pointer`); CUDA kernels verified via `compute-sanitizer --tool memcheck`; ASan builds link `gpu_stub.c` to avoid NVIDIA UVA shadow-gap collision | `make test-qising-ubsan`, `make test-qising-asan` (`-fno-sanitize-recover=all`), `make -C ising lib-asan` for Python-under-ASan, plus `compute-sanitizer` `memcheck` & `racecheck` |
| Python Dependencies | **Stdlib-only core** (`ctypes`, `sqlite3`, `json`, `hashlib`, `math`). Lazy optional imports: `matplotlib` (`draw_mpl`), `qiskit_ibm_runtime`, `braket`, `iqm` (`hyq.providers`) | **Stdlib-only core** (`ctypes`). Optional zero-copy fast paths: `numpy`, `scipy.sparse`. Lazy optional imports: `dwave.system`, `dwave.optimization`, `dimod` (`qising.providers`) |

---

## 3. Complete `hyq` Engine Catalog (`HYQ_ABI = 3` Frozen + Extension Headers)

### 3.1 Frozen Core C99 ABI (`HYQ_ABI = 3`)

The Phase-0 frozen shelf consists of 6 headers (`include/hyq/core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) mirrored in `py/hyq/_abi.py` (`30` LP64 struct-size assertions at import). Zero bytes of these 6 headers or `py/hyq/_abi.py` have been modified across Phases 7–15; all subsequent C capabilities ship in 10 additive headers (`cal.h`, `qaoa.h`, `gpu.h`, `shadows.h`, `primitives.h`, `ansatz.h`, `excited.h`, `adaptive.h`, `opt_ext.h`, `grad.h`).

- **Status & Control Codes (`core.h`):**
  - Non-negative normal flow: `HYQ_OK = 0` (`HYQ_DONE = 0`), `HYQ_NEED_DATA = 1`.
  - Negative hard failures (human-readable diagnostic via `obj->error(obj->self)`): `HYQ_E_ARG = -1`, `HYQ_E_UNSUPPORTED = -2`, `HYQ_E_NUMERIC = -3`, `HYQ_E_BACKEND = -4`, `HYQ_E_BUDGET = -5`, `HYQ_E_MEMORY = -6`, `HYQ_E_CALIBRATION = -7`.
- **18 Logical Gates (`core.h`, `0..17`):**
  - Fixed 1Q: `HYQ_H (0)`, `HYQ_X (1)`, `HYQ_Y (2)`, `HYQ_Z (3)`, `HYQ_S (4)`, `HYQ_SDG (5)`, `HYQ_SX (6)`.
  - Parametric 1Q ($\exp(-i\theta P/2)$ sign convention): `HYQ_RX (7)`, `HYQ_RY (8)`, `HYQ_RZ (9)`, `HYQ_PRX (10)` ($R_Z(a_1) R_X(a_0) R_Z(-a_1)$), `HYQ_U3 (11)` ($R_Z(a_1) R_Y(a_0) R_Z(a_2)$).
  - 2Q & Multi-Qubit: `HYQ_CX (12)`, `HYQ_CZ (13)`, `HYQ_ECR (14)` ($(X_{q_0} - Y_{q_0} X_{q_1})/\sqrt{2}$), `HYQ_SWAP (15)`, `HYQ_RZZ (16)` ($\exp(-i a_0 Z_{q_0} Z_{q_1}/2)$), `HYQ_PAULI_ROT (17)` ($\exp(-i a_0 P/2)$ on 64-bit `(x, z)` masks, where `x & z` encodes $Y$).
- **Symbolic Affine Angles & Circuit IR (`core.h`):**
  - `hyq_angle`: `{int32_t param, reserved; double scale, shift}` evaluating `(param >= 0 ? scale * theta[param] : 0.0) + shift`.
  - `hyq_op`: `{int32_t gate, q[2], reserved; hyq_angle a[3]; uint64_t x, z}`. Out-of-range qubit indices or `(x | z)` bits `>= nqubits` are never masked; they fail with `HYQ_E_ARG` (Trap `#19`).
  - `hyq_circuit`: `{uint64_t id; int32_t nqubits, nparams; size_t nops; const hyq_op *ops}`. `id` is an ASLR-safe content hash clamped to `[1, UINT64_MAX - 3]` (Traps `#35`, `#49`).
  - `hyq_pauli` / `hyq_observable`: sum of `nterms` weighted `(x, z, coeff)` Pauli strings.
- **Batch Request / Reply & Honesty Flags (`core.h`):**
  - Request kinds: `HYQ_AVERAGES = 1`, `HYQ_COUNTS = 2` (ascending logical bitstrings summing to `shots`), `HYQ_EXACT_STATE = 3` (simulator oracle: $2 \cdot 2^n$ interleaved `(re, im)` doubles), `HYQ_QUBO = 4` (reserved), `HYQ_ANALOG = 5` (reserved).
  - `hyq_item`: `(circuit, theta, tail, kind, fold, shots, nobs, obs)`. Adjacent items sharing `(circuit, theta, fold)` evolve the circuit body once in simulators and bill shared-body 2Q gates once (`hyq_cost`: `{circuits, shots, two_qubit_gates, seconds}`).
  - Provenance flags (`hyq_result.flags`, bitwise OR-ed into `hyq_report.flags`): `HYQ_FLAG_EXACT (1u<<0)`, `HYQ_FLAG_NOISELESS (1u<<1)`, `HYQ_FLAG_MITIGATED (1u<<2)`, `HYQ_FLAG_SYNTHETIC_SHOTS (1u<<3)`, `HYQ_FLAG_ZNE_FALLBACK (1u<<4)`.
- **Role Vtables (`core.h`):**
  - `hyq_backend`: `{abi, self, run, error, destroy, quote}` (`48` bytes LP64).
  - `hyq_alg`: `{abi, self, next, feed, report, error, destroy}` (`56` bytes LP64).
  - `hyq_report`: `{converged, flags, nvalues, values, error, problem_size, quantum_size}`.

### 3.2 `core/` — Execution Driver, Reference Simulator & Composable Wrappers

Implemented in `core/src/{hyq_run,ref_sim,wrappers}.c`:

- **`hyq_run(alg, backend, budget, total)`:** Drives `alg->next` -> pre-execution cost quote (`backend->quote`, or default overflow-checked `nitems` / `sum(shots)`) -> `backend->run` -> `alg->feed`. Stops **before** issuing any request whose quoted cost would exceed `hyq_budget` (`max_circuits`, `max_shots`, `max_seconds`), returning `HYQ_E_BUDGET` with zero overspend.
- **`hyq_ref_statevector_new(seed)`:** Pure-C99 single-thread noiseless reference oracle supporting `HYQ_AVERAGES`, `HYQ_COUNTS`, and `HYQ_EXACT_STATE` with stateless SplitMix64 sampling keyed on `(seed, request_id, item_idx, draw_idx)`.
- **Composable `hyq_backend *` Wrappers (all enforce Trap `#20` `status >= 0` payload checks):**
  - `hyq_record_new(inner, log_path)` & `hyq_replay_new(log_path, fallback_inner)`: fault-tolerant binary request/reply stream checkpointing for mid-run crash recovery and QPU resume.
  - `hyq_zne_new(inner, folds, nfolds, extrap_kind)`: sorts `folds` ascending and runs `HYQ_ZNE_LINEAR (1)`, `HYQ_ZNE_RICHARDSON (2)`, `HYQ_ZNE_EXPONENTIAL (3)`, or 3-point equally spaced Prony/Aitken `HYQ_ZNE_EXP_ASYMPTOTIC (4)` (setting `HYQ_FLAG_ZNE_FALLBACK` on runtime linear fallback, Trap `#21`, plus `HYQ_FLAG_MITIGATED`).
  - `hyq_readout_fix_new(inner, ro_u, ro_d, nqubits)`: analytic local tensor-product readout confusion-matrix inversion on `HYQ_AVERAGES` means and variances (`HYQ_FLAG_MITIGATED`; passes `HYQ_COUNTS` histograms through unchanged per Trap `#42`).

### 3.3 `compile/` — Mandatory 6-Step Symbolic Compiler (`compile.h`, `device.h`)

Implemented in `compile/src/hyq_compile.c` (`1,680` lines). Compiles `(body, tail, fold, twirl_instance)` once into a cached `hyq_native` struct whose gate angles remain symbolic CSR affine expressions `off[j] + sum_k coef[k] * theta[idx[k]]`, enabling nanosecond angle rebinding inside inner VQA loops.

- **Pass 1 Backend:** Supports optional standalone C linkage against Qiskit C `2.6.3` (`-DHYQ_HAVE_QISKIT_C=1`, verified on `laptop-02` with a `65,536`-slot deterministic layout cache defeating Rust `HashMap` seed jitter in Trap `#27`) and a complete built-in pure-C99 noise-aware router and $2\times 2$ / $4\times 4$ unitary re-synthesizer (`TOL_SYN = 1e-10`) supporting `ECR`, `CZ`, `CX`, `SWAP`, `RZZ`, `SX`, `X`, `RZ`, `PRX`, `U3`, and full lowering of `HYQ_PAULI_ROT`.
- **Mandatory 6-Step Pass Order (Trap `#12` — prevents transpilers from cancelling ZNE folds):**
  1. **Optimize & Noise-Aware Route:** Algebraic cancellation, 1Q fusion, calibration-weighted (`eps2`, `T1`/`T2`, `ro_u`/`ro_d`) placement and SWAP routing onto directed `hyq_hardware.pairs`; decomposes non-Clifford `HYQ_RZZ` into Clifford 2Q + 1Q rotations when `pauli_twirl_2q == 1` (Trap `#14`).
  2. **Gate Folding:** Expands native 2Q and (by default, `fold_one_qubit = 1`) 1Q gates into $g (g^\dagger g)^{(f-1)/2}$ across isolated segment IDs (`HYQ_OP_FLAG_FOLDED`, capped at `HQ_MAX_FOLDED_OPS = 2^24`).
  3. **Pauli Twirling:** Tags Clifford 2Q gates (`CX`, `CZ`, `ECR`, `SWAP`) with `HYQ_OP_FLAG_TWIRL_2Q`; emits ensemble identity dressing at `twirl_instance == 0` or keyed concrete 16-Pauli realizations at `twirl_instance >= 1`.
  4. **Segment-Scoped 1Q Merge Only:** Merges contiguous 1Q gates strictly within the same fold segment; never cancels 2Q gates across fold boundaries.
  5. **ALAP Physical Scheduling:** Computes microsecond wire timestamps and populates `hyq_native.idle_before[nops * 2]` on every idling wire, emitting zero-cost virtual `RZ(0)` carriers for trailing spectator idles (Traps `#16`, `#28`).
  6. **Dynamical Decoupling (`HYQ_DD_NONE`, `HYQ_DD_CPMG`, `HYQ_DD_XY4`):** Marks idle windows `>= dd_min_idle_us` with `HYQ_OP_FLAG_DD_PULSE` (exported as physical `delay` + pulse sequences in `hyq_compiler_export_qasm3`, while converted in `sim/` to $T_2$ vs unprotected $T_2^*$ relaxation per Trap `#15`).

### 3.4 `sim/` — Five CPU Simulators & Four FP64 CUDA `sm_86` Engines (`sim.h`, `gpu.h`)

Implemented in `sim/src/hyq_sim.cpp` (`2,043` L), `sim/src/superop_2n.hpp`, `sim/src/trajectories.hpp`, `sim/src/gpu_kernels.cu` (`1,722` L), and `sim/src/gpu_stub.c` (`sim/src/sim_gpu_iface.h` POD boundary).

- **Exact Noise Physics & Complete-Positivity (CP) Policies (`sim.h`):**
  - Supports `HYQ_NOISE_DEPOL_FIRST` ($\mathcal{E}_{\text{relax}} \circ \mathcal{E}_{\text{depol}}$, Qiskit Aer $\ge 0.2.0$), `HYQ_NOISE_THERMAL_FIRST` ($\mathcal{E}_{\text{depol}} \circ \mathcal{E}_{\text{relax}}$), and `HYQ_NOISE_DIRECT_PTM` (empirical `gst_ptm1`/`gst_ptm2` or `cal.h` pre-fused tables), with thermal population $p_e = 1/(1 + \exp(hf / k_B T))$ (Trap `#13`), `HYQ_2Q_CORRELATED_DEPOL` vs Citardauq-stabilized `HYQ_2Q_LOCAL_DEPOL` (Trap `#25`), cancellation-free `expm1` Kraus dephasing (Trap `#24`), and offline coherent over-rotation knobs (`HYQ_OVERROT_XY`, `HYQ_OVERROT_Z`).
  - Enforces `HYQ_CP_STRICT = 0` (default: fails with `HYQ_E_CALIBRATION` naming the offending qubit/pair when reported $\epsilon_{\text{gate}}$ violates the $T_1/T_2$ floor, Trap `#6`), `HYQ_CP_CLIP_AER = 1`, or `HYQ_CP_RESCALE_TIME = 2`.
- **CPU Simulator Methods (`hyq_sim_noiseless_new`, `hyq_sim_noisy_new`):**
  - `HYQ_SIM_NATIVE_SV (1)`: AOT gate-fused statevector engine (single-thread CPU).
  - `HYQ_SIM_SCALUQ_SV (2)` & `HYQ_SIM_QULACS_SV (3)`: optional external referee adapters (guarded against Traps `#4`, `#5`, `#11`).
  - `HYQ_SIM_PTM_PAULI (4)`: $4^n$ real Pauli-Liouville transfer-matrix simulator with $k$-qubit L2 cache blocking (`cache_block_qubits = 6` default), 8-wide outer SIMD, AOT $4\times 4$ wire fusion, exact diagonalized 15-rate Pauli twirling at `twirl_samples == 0`, and Walsh–Hadamard Transform (WHT) marginal bitstring sampling.
  - `HYQ_SIM_SUPEROP_2N (5)`: $2n$-qubit complex column-major `vec(rho)` engine with $k$-rail cache blocking, CSR sparsity compression (`so_clean`), and $32\times 32$ / upper-triangle Hermitian mirroring (halving matrix work while giving direct $O(2^n)$ diagonal `v[b + (b << n)].real` computational-basis sampling).
  - `HYQ_SIM_DENSITY_MAT (6)`: $2^n \times 2^n$ complex density-matrix referee.
  - `HYQ_SIM_TRAJECTORIES (7)`: identity-first Kraus Monte Carlo statevector trajectory walker for $n > 14\text{Q}$ (`18Q`–`24Q`), immediately flushing per-wire lazy $2\times 2$ unitary buffers on any non-unitary Kraus jump (Trap `#45`) with OpenMP-thread-count-invariant keyed RNG.
- **Additive CUDA FP64 Backend (`include/hyq/gpu.h`, `r021a`):**
  - Exports `hyq_gpu_available`, `hyq_gpu_query` (`hyq_gpu_info`, `176` bytes LP64), `hyq_sim_gpu_noiseless_new` (`NATIVE_SV` `1..26Q`, `PTM_PAULI` `1..13Q`, `SUPEROP_2N` `1..13Q`), and `hyq_sim_gpu_noisy_new` (`PTM_PAULI` `1..13Q`, `SUPEROP_2N` `1..13Q`, `TRAJECTORIES` `1..24Q`).
  - Zero noise-math duplication: all calibration, CP checks, AOT superop/Kraus fusion, and readout math run on the host; CUDA kernels execute persistent-buffer state evolution using **low-bit ascending spectator padding (`q = 0, 1, ...`)** for contiguous 128-byte GDDR6 warp coalescing, guarded by a pre-flight **`128 MiB` VRAM reserve** (`HYQ_E_MEMORY`) and Trap `#50` cross-twirl layout/shape validation.
  - **Verified `laptop-01` `RTX 3050 Ti` (`sm_86`, `4096 MiB` VRAM, 1:64 FP64) `bench2-idle` Hot Medians:**
    - `NATIVE_SV`: `22Q` in **`0.1260 s`** vs `6.5226 s` 1T CPU (**`51.76×`**; Tutorial `4.10` fair workload **`126.9×`**); `26Q` (`1024 MiB` state) in **`2.291 s`**. Empirical GPU/CPU crossover: **`~8–9Q`**.
    - `PTM_PAULI`: `12Q` noisy twirled in **`0.1619 s`** vs `0.4233 s` 16T CPU (**`2.61×`**; Tutorial `4.10` **`3.99×`**); `13Q` clean in **`0.5883 s`** (**`2.84×`** vs 16T CPU). Wins from **`6Q`** upward.
    - `SUPEROP_2N`: `12Q` noisy twirled in **`0.2848 s`** vs `0.7834 s` 16T CPU (**`2.75×`**), fold scaling `t(fold=5)/t(fold=1) = 1.016`; `11Q` in **`0.0726 s`** vs `26.480 s` 16T `DENSITY_MAT` (**`364.9×`**). Wins from **`6Q`** upward.
    - `TRAJECTORIES`: `18Q` `1024`-shot in **`0.3079 s`** vs `0.7107 s` 16T CPU (**`2.31×`**); `18Q` `128`-shot in **`0.0331 s`** (**`5.88×`**); `22Q` `128`-shot **`8.20×`**. Empirical GPU/CPU crossover: **`~15–16Q`** (`~1.7 ms` launch/transfer floor).

### 3.5 `cal/` — Multi-Format Calibration Parser & `.hyqcal` Superoperator Cache (`cal.h`)

Implemented in `cal/src/{cal_math,cal_parse,cal_cache}.c` (`18` C99 exports in `include/hyq/cal.h`).

- **4 Auto-Detected Input Schemas (`hyq_cal_parse_file`, `<= 128 MiB` guard, Trap `#46` `strtoll`/`<= 2^53` integer safety):**
  1. `hyq` canonical `hardware.json`;
  2. IBM `backend_properties` JSON;
  3. Qiskit v2 `Target` / Runtime JSON (SI seconds/Hz conversion + IBM Heron `"error": null` fractional-gate guard, Trap `#47`);
  4. IBM Quantum dashboard CSV.
- **Pre-Fused Tables & Binary Cache:** Pre-computes 1Q (`16`-double PTM, `32`-double `vec(rho)` superop) and untwirled/twirled 2Q (`256`-double PTM, `512`-double superop) noise channels and odd-folded native gate superoperators (`HYQ_CAL_MAX_FOLDS = 4`, default `{1, 3, 5}`). Persists a 2-file directory cache (`manifest.json` + binary `gates.hyqcal` with endian/magic/size/digest verification) reloadable in `~1.2 ms`, and exposes a bundle-owned `hyq_hardware *` (`gst_ptm1`/`gst_ptm2` populated for zero-overhead `HYQ_NOISE_DIRECT_PTM`).

### 3.6 `opt/` — Classical Derivative-Free, First-Order & Quasi-Newton Optimizers (`opt.h`, `opt_ext.h`)

Strictly isolated from quantum circuits (`check_boundaries.py` forbids all circuit/alg headers in `opt/`).

- **Frozen `include/hyq/opt.h` (`opt/src/{hyq_opt,cmaes_cobyla}.c`):**
  - `hyq_opt` vtable: `{abi, self, ask, tell, best, error, destroy}` (`ask` emits row-major batch `npoints * nparams`; `tell` consumes `values` and optional `variances`).
  - `hyq_spsa_new`: Spall 1st-order `1-SPSA` (2 points/step, SplitMix64 Rademacher perturbations).
  - `hyq_cmaes_new`: Hansen CMA-ES with evaluation-counted lazy Jacobi eigendecomposition and `NaN`-safe norm checks (Trap `#37`).
  - `hyq_cobyla_new`: Powell linear-interpolation simplex trust-region optimizer with row-equilibrated dual normals and `TR <-> GEOM` period-2 cycle break for $n \ge 17$ (Trap `#36`).
  - `hyq_gauss_newton_step`: augmented-QR damped least-squares solver $(J^T J + \lambda I)\Delta\theta = -J^T r$ with `damping == 0` matrix-wide vs `damping > 0` per-column exponent equilibration (Trap `#26`).
- **Additive Layer A `include/hyq/opt_ext.h` (`opt/src/{grad_opt,dfree_opt}.c`, `r025a`):**
  - `hyq_grad_opt` vtable (`56` bytes LP64): `ask(self, &x, &need_value, &need_grad)` / `tell(self, value, value_var, grad, grad_var)` / `best` / `error` / `destroy`.
  - `hyq_adam_new`: Kingma–Ba `Adam`, PyTorch-convention `AMSGrad` (`amsgrad = 1`), decoupled `AdamW` (`weight_decay`), `CONSTANT`/`COSINE`/`INV_SQRT` schedules, overflow-free L2 `max_grad_norm` clipping, and scale-invariant Rosalin/iCANS shot-noise damping $\hat{g}_j^2 / (\hat{g}_j^2 + c_{\text{snr}}\,\text{grad\_var}_j)$ (`snr_damping > 0`).
  - `hyq_sgd_new`: classical and Nesterov momentum SGD with identical schedules, L2 clipping, and `snr_damping`.
  - `hyq_lbfgs_new`: two-loop `L-BFGS` and box-constrained Byrd–Lu–Nocedal–Zhu `L-BFGS-B` (`lower`/`upper` bounds, generalized Cauchy point + primal free-variable subspace step, cautious Li–Fukushima curvature filter $s^T y > \epsilon \|s\|_2 \|y\|_2$, Strong Wolfe `(1,1)` reuse + Hager–Zhang approximate Wolfe flat-region acceptance + Armijo `(1,0)` backtracks, power-of-two $\sigma = 2^{-e}$ internal gradient scaling across `[1e-200, 1e+200]` with `min(sig, 1.0)` bounded Hessian init and 8-ULP Cauchy floor).
  - `hyq_fd_grad_opt_new`: central (`2n` / `2n+1` batch) and forward (`n+1` batch) finite-difference bridge wrapping any `hyq_grad_opt *` as a `hyq_opt *` with exact representable step `(x_j + h_j) - x_j` and analytical variance propagation.
  - `hyq_spsa2_new`: Spall (2000) 4-point second-order `2-SPSA` with running symmetrized Jacobi-floored Hessian (`hessian_floor`), `warmup_iters`, and `max_step_norm`.
  - `hyq_powell_new`: Powell (1964) conjugate directions with safeguarded parabolic/golden-section Brent line search and maximum-decrease replacement.
  - `hyq_nelder_mead_new`: Gao–Han (2012) dimension-adaptive simplex optimizer (`1`, `1 + 2/n`, `0.75 - 1/(2n)`, `1 - 1/n`) emitting initial `n+1` vertices and `n`-point shrinks as single batches, with optional `restarts`.

### 3.7 `alg/` — Complete Catalog of 18 `hyq_alg` State Machines & Reusable Building Blocks

#### A. All `hyq_alg *` State-Machine Constructors (16 Distinct Algorithm Families / 18 Constructors)

| Constructor | Header | Summary & Key Mechanics |
|---|---|---|
| `hyq_vqe_new` | `alg.h` | Variational Quantum Eigensolver with greedy QWC Pauli-clique grouping (`group_commuting = 1`) via shared-body basis tails, exact (`shots = 0`) or QPU-equivalent sampled variances, Trap `#31`/`#48` finite guards. |
| `hyq_vqls_new` | `alg.h` | Variational Quantum Linear Solver ($Ax = b$, CSR `A`) with Trap `#1` single-bond `RY-CZ` ansatz, $2^n$ tail tomography, optional leading-eigenvector `purify_state`, damped Gauss-Newton updates, and equilibrated `refine_passes` (Trap `#29`). |
| `hyq_vqls_ansatz_new` | `ansatz.h` | Custom-ansatz `VQLS` accepting caller real-amplitude circuits (see Section 7.4 restrictions). |
| `hyq_skqd_new` | `alg.h` | Sample-based Quantum Krylov Diagonalization: Pauli-rotation Trotter steps (`dt`, `trotter_steps`), bitstring discovery filtered by `(mask, popcount)` `hyq_symmetry_rule`s, and scale-normalized classical Lanczos/Jacobi projection (Trap `#30`). |
| `hyq_rtqkls_new` | `alg.h` | Real-Time Quantum Krylov Linear Solver: semigroup Hadamard tests, symbolic $A^2$ normal equations $(W^H M W) y = W^H h_0$, Toeplitz $O(K)$ or full noisy $O(K^2)$ overlaps, and $S$-only SVD whitening floor (Trap `#32`). |
| `hyq_hhl_new` | `alg.h` | HHL linear solver: uniform-step signed two's-complement $m$-qubit QPE (`|lambda|_max * t0 <= pi`, Trap `#40`), `frexp`/`ldexp` Gray-code `UCR_Y` $\arcsin(C/\tilde{\lambda})$ inversion (Trap `#33`), post-selected Pauli tomography. |
| `hyq_qkernel_new` | `alg.h` | Quantum Kernel runner: `FIDELITY` ($O(N^2)$ adjoint), `PROJECTED` ($O(N)$ 1-RDM RBF), and Blank et al. $n$-copy `SWAP_CLASSIFIER`, paired with `GRAM_ONLY`, eigenbasis `KRR`, dual 2-variable `SMO` `SVM` (Trap `#34`), or direct `HELSTROM`. |
| `hyq_qkernel_ext_new` | `ansatz.h` | 6-mode extended kernel engine: `ADJOINT` (projector $\le 10\text{Q}$, `COUNTS` key-0, or `EXACT_STATE` $> 10\text{Q}$), $2n$-qubit `DESTRUCTIVE_SWAP` (with optional purity `normalize_diagonal`), $(2n+1)$-qubit `SWAP_TEST`, `PQK_EXACT`, `PQK_SHADOW` (1-RDM or all-pairs 2-RDM with MoM), and multi-copy `HELSTROM`. |
| `hyq_qaoa_new` | `qaoa.h` | Diagonal-Hamiltonian QAOA (`1 <= n <= 62`, `depth_p <= 65536`) with `HYQ_QAOA_MIXER_X` or Hamming-weight-conserving `HYQ_QAOA_MIXER_XY_RING`, optional `final_sample_shots` bitstring decode, and `hyq_qaoa_eval_cost`. |
| `hyq_shadow_collector_new` | `shadows.h` | Universal local-Clifford random-Pauli `{X, Y, Z}` `HYQ_COUNTS` collector (`max_items_per_request` chunking, content-hashed basis tails, `hyq_shadow_collect` one-call driver). |
| `hyq_qse_new` | `excited.h` | Operator Quantum Subspace Expansion in $\operatorname{span}\{E_i|\psi\rangle\}$ measuring all unique non-identity product Paulis in 1 QWC-grouped request, solved via regularized Hermitian GEVP with propagated standard errors $\sigma_m$. |
| `hyq_noqkd_new` | `excited.h` | Multi-state Non-Orthogonal Quantum Krylov Diagonalization across arbitrary circuits $\{U_i(\theta_i)|0\rangle\}$ ($n \le 61$) using shared-body `CTRL_BOTH` Hadamard tests ($2C$ QWC tails per pair) + regularized GEVP. |
| `hyq_vqd_new` | `excited.h` | Sequential $K$-state Variational Quantum Deflation minimizing $E(\theta) + \sum_{j<k}\beta_j|\langle\psi(\theta)|\psi(\theta_j^*)\rangle|^2$ across 3 overlap modes (`ADJOINT`, `DESTRUCTIVE_SWAP`, `SWAP_TEST`), re-measuring unpenalized $E_k$ and `hyq_vqd_max_overlap`. Supports inner kinds `1..3` (`COBYLA`, `SPSA`, `CMAES`) + `5..8` (`LBFGS_PSR`, `ADAM_PSR`, `ROTOSOLVE`, `SPSA2`). |
| `hyq_ssvqe_new` | `excited.h` | Weighted Subspace-Search VQE minimizing $\sum_{k=0}^{K-1} w_k \langle x_k | U^\dagger(\theta) H U(\theta) | x_k \rangle$ over orthogonal computational input bitstrings with a single optimizer. |
| `hyq_qng_new` | `adaptive.h` | Quantum Natural Gradient solver ($\alpha = \eta$) using untied Pauli-rotation lowering, 1-request $(E, \nabla E, g)$ evaluation, `DIAG` ($O(P)$), `BLOCK_DIAG` ($O(\text{layers})$ ASAP layer covariance), or `FULL` ($O(P^2)$ 4-shift) Fubini-Study metric, PSD clipping + Tikhonov `reg_lambda`, optional monotonic backtracking, and `hyq_qng_trajectory`. |
| `hyq_varqite_new` | `adaptive.h` | McLachlan Variational Imaginary-Time Evolution ($\alpha = \Delta\tau / 2$, `FULL` metric default) sharing the `hyq_qng_options` engine. |
| `hyq_shadow_adapt_new` | `adaptive.h` | Shadow-pool `ADAPT-VQE`: precomputes exact mod-4 Pauli commutators $C_k = \frac{i}{2}[A_k, H]$, screens all $M$ pool gradients from **one** classical-shadow batch per macro-step (MoM + optional local readout inverse, or exact `shots=0`), appends $A_{k^*}$, and warm-starts inner VQE across 9 inner optimizer kinds (`1..4` + `grad.h` `5..9`). |
| `hyq_qnspsa_new` | `grad.h` | Gacon et al. (2021) $O(1)$-circuit Quantum-Natural SPSA (`6` base items/step: `2` QWC energy points + `4` overlap circuits regardless of $P$), unbiased $-\frac{\delta F}{8\varepsilon^2}(\Delta_1\Delta_2^T + \Delta_2\Delta_1^T)$ metric moving average, Jacobi $|\mu|$ PSD floor, optional `blocking`, and `hyq_qnspsa_trajectory`. |
| `hyq_grad_vqe_new` | `grad.h` | Exact untied PSR gradient VQE driver for any `hyq_grad_opt *` (`Adam`, `AMSGrad`, `SGD`, `L-BFGS-B`) with optional Fubini-Study preconditioning (`NONE`, `DIAG`, `BLOCK_DIAG`, `FULL` -> `Natural-Adam` / `Natural-Momentum`) and `GV_FINAL` exact best-point verification. |

#### B. Reusable C99 Building Blocks in `alg/`

1. **Local-Clifford Classical Shadows (`include/hyq/shadows.h`, `r022a`):**
   - Rejection-sampled unbiased $1/3$ SplitMix64 basis draws (`hyq_shadow_sample_bases`), CSR histogram storage (`hyq_shadow_from_bitstrings`, `hyq_shadow_from_counts`).
   - *Path (a) bare-bitstring estimators ($1 \le n \le 62$, zero $2^n$ memory):* `hyq_shadow_estimate_pauli`, joint per-snapshot `hyq_shadow_estimate_observable` (median-of-means across `mom_k` blocks + optional local readout inverse bypassing Trap `#42`), `hyq_shadow_1rdm`, and `hyq_shadow_krdm` ($1 \le k \le 4$ with Smolin–Gambetta–Smith CPTP simplex projection).
   - *Path (b) factored $2\times 2$ U-statistics & dense reconstruction:* `hyq_shadow_snapshot_factors`, degree-2 U-statistic `hyq_shadow_purity`, `hyq_shadow_renyi2`, two-state `hyq_shadow_overlap` (`AUTO`/`SHARED`/`INDEPENDENT` basis policies with exact Sen/Lehmann $(n_b - 1)/(n_b(n_b - 2)^2)$ leave-one-out jackknife variance guarding Trap `#51`), and `hyq_shadow_reconstruct_dense` ($1 \le n_{\text{sub}} \le 10$).
2. **Hadamard & SWAP-Test Circuit Primitives (`include/hyq/primitives.h`, `r022a`):**
   - Creator-owned, content-hashed `hyq_owned_circuit` (`hyq_owned_circuit_new`/`get`/`destroy`), exact phase-accurate 18-gate `hyq_prim_controlled_new` and `hyq_prim_adjoint_new`.
   - Circuit builders: `hyq_prim_hadamard_pauli_new`, `hyq_prim_hadamard_pauli_rot_new`, `hyq_prim_hadamard_unitary_new`, `hyq_prim_overlap_hadamard_new` (`CTRL_BOTH` & `CTRL_UDAG_U`, returning $+\langle\psi_a|\psi_b\rangle$), `hyq_prim_matrix_element_pauli_new`, $(2n+1)$-qubit `hyq_prim_swap_test_new`, $2n$-qubit ancilla-free `hyq_prim_destructive_swap_new` (+ `hyq_prim_destructive_swap_parity`), `hyq_prim_multicopy_swap_new`, and `hyq_prim_helstrom_classifier_new`.
   - One-request evaluators (`hyq_prim_value` with `re, im, var_re, var_im, flags, cost`): `hyq_prim_eval_{hadamard_unitary,overlap,matrix_element,swap_test,destructive_swap,multicopy_swap,helstrom}`.
3. **Ansatz, Feature-Map & State-Prep Builders (`include/hyq/ansatz.h`, `r022b`):**
   - Variational ansatze: `hyq_ansatz_hea_new` (`RY`, `RY_RZ`, `RX_RZ`, `U3` × `LINEAR`, `RING`, `BRICK`, `FULL`, `CUSTOM`), Trap `#1`-safe `hyq_ansatz_ry_cz_new` (single-bond dressed `RY-CZ`), particle/spin-conserving `hyq_ansatz_np_fabric_new` (`QUBIT_GIVENS` & `SPIN_ADAPTED_QNP` conserving $N_\alpha, N_\beta, S^2$), algebraic Jordan–Wigner `hyq_ansatz_uccsd_new` (`SPIN_CONSERVING` & `SINGLET`, `INTERLEAVED`/`BLOCKED`, order-1 or Strang order-2 Trotter), and `hyq_ansatz_qaoa_new` (incl. `XY_CUSTOM` and Egger et al. `WARM_START`).
   - Feature maps: `hyq_fmap_new` (`ANGLE`, `REUPLOAD` with optional trainable offsets, Havlicek `ZZ`, `IQP`, and template-driven `PAULI`) + `hyq_fmap_expand_features` for bilinear pair features.
   - Helpers: `hyq_prep_bitstring_new`, Mottonen Gray-code tree `hyq_prep_amplitudes_new` (real or complex, $1..16\text{Q}$), and `hyq_trotter_circuit_new` (order 1 or symmetric Strang order 2).
4. **Regularized GEVP & Circuit-Aware Gradient Bridges (`excited.h`, `grad.h`, `r023b` & `r025b`):**
   - `hyq_gevp_solve_hermitian`: scale-normalized complex Jacobi solver for $H c = E S c$ rejecting indefinite $S$ (`sigma < -tau`) and truncating null modes below `max(sv_tol, 1e-12) * sigma_max`.
   - `hyq_inspect_param_spectrum`: classifies every parameter's active Pauli-rotation occurrences, base scale $b_p$, Fourier degree $R_p \le 64$, and commensurability (`1e-12` relative tolerance).
   - `hyq_eval_psr_gradient` (`1 + 2U` untied evaluations in 1 request, exact for any circuit including irrational scales) and `hyq_eval_fubini_study` (`DIAG`/`BLOCK_DIAG`/`FULL` in 1 request).
   - `hyq_psr_opt_new`: Wierichs paired $2R_p$-shift bridge (`hyq_grad_opt -> hyq_opt`) compatible with `VQE`, `VQD`, `SSVQE`, and commensurate `QAOA`; defaults to `HYQ_PSR_STRICT` (rejecting incommensurate circuits with `NULL`, Trap `#52`) with opt-in `HYQ_PSR_FALLBACK_FD`.
   - `hyq_rotosolve_opt_new`: parameter-free coordinate optimizer using 3-point closed-form cosine minimization for $R_p = 1$ (2 evals/coord exact; sticky 3-eval fresh re-measurement once any `variances[i] > 0` is seen, Trap `#52d`; `hypot` dead-parameter guard, Trap `#52e`) and $(2R_p + 1)$-point exact DFT reconstruction + `64 R_p`-cell derivative scan + safeguarded Newton/`f''` sub-cell double-well polish for $2 \le R_p \le 64$.

### 3.8 `py/hyq/` — Stdlib-Only Python Bindings, Visualization & Cloud QPU Providers (`24` files)

- **ABI & Lifetime Safety (`_abi.py`, `backends.py`, `optimizers.py`):** Asserts `30` core LP64 struct sizes in `_abi.py` and `15` optimizer/gradient struct sizes in `optimizers.py` against C `*_options_init()` at import. Every C pointer is wrapped in a borrow-counted `Handle` (`_retain`/`_release`), preventing Use-After-Free if a user calls `.close()` or exits a `with` block on an inner compiler/backend/optimizer while an outer wrapper still holds its C pointer (Trap `#38`), paired with raw non-coercing `check_int` validation (Trap `#47`) and arity-driven gate builders (Trap `#39`).
- **Module Inventory:**
  - `algorithms.py`, `backends.py`, `hardware.py`, `report.py`: core `Circuit`, `Observable`, `Csr`, `Hardware`, `Compiler`, `NoiselessSim`, `NoisySim`, `ZNE`, `ReadoutFix`, `Record`, `Replay`, `PythonQpuBackend`, `run`, `run_python_loop`, `Report` (`qpu_equivalent` property, JSON round-trip).
  - `cal.py` (`CalBundle`, `CalHardware`), `gpu.py` (`gpu_available`, `gpu_info`, `GpuNoiselessSim`, `GpuNoisySim`), `shadows.py`, `primitives.py`, `ansatz.py`, `excited.py`, `adaptive.py`, `optimizers.py` (`GradOpt`, `Adam`, `AMSGrad`, `SGD`, `LBFGS`, `FDGradOpt`, `SPSA2`, `Powell`, `NelderMead`, `PSROpt`, `RotosolveOpt`, `QNSPSA`, `GradVQE`, `inspect_param_spectrum`, `eval_psr_gradient`, `eval_fubini_study`).
  - `draw.py` & `tap.py` (`r020a`): immutable `CircuitSnapshot`/`NativeSnapshot`, 3-tier `hyq.draw` (`"text"` ASCII, `"svg"` zero-dependency vector graphics, `"mpl"` lazy matplotlib), non-invasive `CircuitTap` backend interceptor, `peek_circuits`, `Compiler.to_qasm3`, and `Backend.eval_*` helpers.
- **Cloud QPU Provider Layer (`py/hyq/providers/`, `r023a`, `8` files):**
  - `CloudQpuAdapter` (`base.py`): enforces a single `mitigation_owner` (`"hyq"` vs `"provider"`, preventing double ZNE/twirling/readout mitigation), rejects `shots == 0` / `HYQ_EXACT_STATE` (`HYQ_E_ARG`), implements `quote()` via `RateCard` / `CostEstimator` for pre-flight `HYQ_E_BUDGET` protection (`$0` spent on over-budget jobs), and provides `WarmStartPipeline` (local CPU/GPU noisy optimization -> cloud QPU verification/shadows).
  - `JobManifest` (`manifest.py`): crash-safe durable job ledger supporting both SQLite WAL and atomic JSON backends, keyed by canonical SHA-256 `(circuit, bound angles, tail, fold, shots, mitigation options)` item fingerprints for zero-duplicate mid-batch crash resume.
  - `translate.py`: SDK-neutral `translate_item`, `lower_pauli_rot`, `fold_two_qubit`, `emit_qasm3` (`delay_mode="dt"`/`"us"`, `include_measurements`), and layout-aware `slice_physical_readout` for routed `ReadoutFix`.
  - Transport adapters: deterministic offline `MockCloudTransport` (`SimulatedCrash` injection) plus lazy SDK adapters `IbmRuntimeAdapter` (`ibm_runtime.py`), `BraketAdapter` (`braket.py`), `IonQAdapter` (`ionq.py`), and `IqmAdapter` (`iqm.py`), alongside `_tools/fetch_ibm_cal.py` (connected heavy-hex subgraph selection, honest `T2star`, Qiskit v2 `Target`, `FakeTorino` `freq_ghz=0` guard).

---

## 4. Complete `qising` Sibling Engine Catalog (`QISING_ABI = 1`)

### 4.1 Strict Zero-Coupling & Coexistence Guarantee

`qising` (`build/libqising.{dylib,so}`) is an independent C99/C++17/CUDA shared library (`QISING_ABI = 1`). Symbol inspection via `nm` (`make -C ising exports-check`) enforces that **100% of exported global symbols (`43 / 43`) match `qising_*`** (plus ELF version node `QISING_1` on Linux), hiding all C++ STL template instantiations behind `-fvisibility=hidden`. Concurrent in-process execution of `libhyq` (`GpuNoiselessSim`) and `libqising` (`CUDA_DSB`) on separate non-blocking CUDA streams is verified in `ising/tests/test_coexist_hyq_qising.c` using pure POSIX `dlopen`/`dlsym` with zero compile-time header coupling.

### 4.2 Public C99 ABI Surface (`43` Exported Functions, `7` LP64 Structs)

- **Status Codes (`include/qising/core.h`):** `QISING_OK (0)`, `QISING_E_ARG (-1)`, `QISING_E_UNSUPPORTED (-2)`, `QISING_E_NUMERIC (-3)`, `QISING_E_BACKEND (-4)`, `QISING_E_BUDGET (-5)`, `QISING_E_MEMORY (-6)`, `QISING_E_EMBED (-7)`.
- **Provenance Flags (`qising_sampleset_t.flags` & `qising_linsolve_stats_t.flags`):** `QISING_FLAG_PRESOLVED (1u<<0)`, `QISING_FLAG_QUADRATIZED (1u<<1)`, `QISING_FLAG_EMBEDDED (1u<<2)`, `QISING_FLAG_AUTOSCALED (1u<<3)`, `QISING_FLAG_FP32_DYNAMICS (1u<<4)`, `QISING_FLAG_IC0_SHIFTED (1u<<5)`, `QISING_FLAG_EXACT_REF (1u<<6)`, `QISING_FLAG_LINE_SEARCH (1u<<7)`.
- **8 Backends (`qising_backend_e`):** `CPU_SA (0)`, `CPU_TABU (1)`, `CPU_SQA_PIMC (2)`, `CUDA_BSB (3)`, `CUDA_DSB (4)`, `CUDA_PT (5)`, `EXT_PHYSICAL_QPU (6)`, `REF_KRYLOV_FP64 (7)`.
- **Execution Modes:** `QISING_MODE_OPTIMIZE (0)` (ground-state search: presolve & polish permitted) vs `QISING_MODE_SAMPLE_DIST (1)` (unbiased Boltzmann/TFIM distribution sampling: unconditionally bypasses QPBO presolve and greedy polish).
- **Verified LP64 Struct Sizes:** `qising_sample_options_t` (`152` B), `qising_hw_schedule_t` (`56` B), `qising_hardware_graph_t` (`80` B), `qising_gpu_info_t` (`304` B), `qising_sampleset_t` (`80` B), `qising_linsolve_options_t` (`208` B), `qising_linsolve_stats_t` (`72` B).
- **All `31` Exports in `include/qising/core.h`:**
  - *ABI, Init, GPU, SampleSet (`7`):* `qising_abi_version`, `qising_sample_options_init`, `qising_hw_schedule_init`, `qising_hardware_graph_init`, `qising_gpu_info_init`, `qising_gpu_probe`, `qising_sampleset_free`.
  - *Context (`5`):* `qising_context_create`, `qising_context_destroy`, `qising_context_last_error`, `qising_context_set_vram_limit`, `qising_context_set_physical_qpu_callback`.
  - *BQM (`9`):* `qising_bqm_create_ising_coo`, `qising_bqm_create_qubo_coo`, `qising_bqm_update_linear_and_offset`, `qising_bqm_eval_energy`, `qising_bqm_get_info`, `qising_bqm_export_ising`, `qising_bqm_export_qubo`, `qising_bqm_presolve_qpbo`, `qising_bqm_destroy`.
  - *HUBO (`4`):* `qising_hubo_create`, `qising_hubo_eval_energy`, `qising_hubo_to_bqm_rosenberg`, `qising_hubo_destroy`.
  - *Minor-Embedding (`4`):* `qising_embedding_find_or_cache`, `qising_embedding_stats`, `qising_embedding_get_info`, `qising_embedding_get_chain`.
  - *Samplers (`2`):* `qising_sample_bqm`, `qising_sample_hubo`.
- **All `12` Exports in `include/qising/solvers.h`:**
  - *Init (`2`):* `qising_linsolve_options_init`, `qising_linsolve_stats_init`.
  - *Two-Phase Linear Solver (`5`):* `qising_linsolver_create`, `qising_linsolver_destroy`, `qising_linsolver_analyze_csr`, `qising_linsolver_get_topology`, `qising_linsolver_solve_csr`.
  - *Spin Encodings (`3`):* `qising_linsolve_encode_bqm`, `qising_linsolve_reencode_rhs`, `qising_linsolve_decode`.
  - *Discrete/$L_0$ LS & LNS (`2`):* `qising_solve_binary_least_squares_csr`, `qising_solve_bqm_lns`.

### 4.3 Canonical BQM/HUBO, Rosenberg Quadratization, QPBO & CPU Samplers (`r024a`)

- **Canonical Spin IR (`ising/src/bqm_hubo.cpp`):** Lossless QUBO ($x \in \{0,1\}^n$) <-> Ising ($s = 2x - 1 \in \{-1,+1\}^n$) conversion folding self-terms ($x_i^2 = x_i$, $s_i^2 = 1$), tracking exact FP64 `offset` via an overflow-immune `ESum` `hi`/`lo` power-of-two split across extreme exponent ranges ($e > 960$), and computing a coefficient- and pointer-independent 64-bit `topology_hash` over `(n, row_ptr, col_ind)`.
- **HUBO & Rosenberg Quadratization:** Native $k$-local hypergraph evaluation in CPU `SAMPLE_DIST`, plus exact binary-domain Rosenberg pair substitution $P(x_u, x_v, y) = \Lambda_{uv}(x_u x_v - 2 x_u y - 2 x_v y + 3y)$ with $\Lambda_{uv} = \text{penalty\_safety} \sum_{t \ni \{u,v\}} |c_t| + \epsilon$ (`penalty_safety = 1.25` default, exact ground state for any `penalty_safety >= 1`, stamps `QISING_FLAG_QUADRATIZED`).
- **Boros–Hammer–Sun QPBO Roof-Duality Presolve (`ising/src/presolve_qpbo.cpp`):** Builds the $(2n+2)$-node skew-symmetric implication flow network with per-connected-component `frexp`/`ldexp` scaling into $[2^{959}, 2^{960})$, runs Dinic max-flow, enforces mandatory residual-graph symmetrization $c_f^{\text{sym}}(u \to w) = \frac{1}{2}(c_f(u \to w) + c_f(\bar{w} \to \bar{u}))$, and folds persistent variables into a reduced BQM. Verified with **`0` persistence violations across `520,000` multi-scale random/structured models**.
- **Deterministic OpenMP CPU Samplers (`ising/src/samplers_cpu.cpp`):** Keyed SplitMix64 RNG (`OMP_NUM_THREADS = 1, 4, 16` bitwise identical digests), `[-960, 960]` exponent windowing with factored `Temp = m * 2^e`:
  - `CPU_SA`: auto-calibrated geometric $\beta$-ladder, $O(\text{deg})$ incremental local-field cache, `OPTIMIZE`-only 1-flip greedy polish.
  - `CPU_TABU`: multi-start tabu search (`OPTIMIZE` only) with adaptive tenure `max(1, min(20, n/4))` and aspiration override.
  - `CPU_SQA_PIMC`: transverse-field Ising path-integral Monte Carlo across $P$ periodic Trotter slices (`trotter_slices = 16` default) using singularity-free **1D Swendsen–Wang worldline cluster updates** ($p_{\text{bond}} = 2 / (e^{2\beta\Gamma/P} + 1)$); reads $\arg\min_\tau E_{\text{cl}}$ in `OPTIMIZE` and fixed slice $\tau = 0$ in `SAMPLE_DIST`.

### 4.4 Invariant-$J$ Linear Solvers, `REF_KRYLOV_FP64`, Binary/$L_0$ CS & LNS (`r024b`)

- **Two-Phase Defect-Correction Linear Solver (`ising/src/linsolver.cpp`):**
  - Minimizes the sparsity-preserving **Ritz quadratic** $\frac{1}{2}x^T A x - b^T x$ for `QISING_MATRIX_SPD` (avoiding $\kappa(A)^2$ normal-equation squaring) and $\frac{1}{2}\|Ax - b\|_2^2$ for square/overdetermined/underdetermined `QISING_MATRIX_GENERAL`, with Jacobi column equilibration.
  - Two spin encodings: `QISING_ENC_BALANCED_BINARY` ($2 \le B \le 53$, exact two's-complement dyadic grid with exact `0.0` at all-`-1` spins) and `QISING_ENC_EQUAL_WEIGHT` ($B \ge 1$, unit coupler ratio, exact ternary $\{-1, 0, +1\}$ at $B = 2$).
  - **Invariant-$J$ reuse:** Phase 1 (`analyze_csr`) caches symbolic CSR structure and `topology_hash` (triggering minor-embedding once); Phase 2 (`solve_csr`) assembles $J$ once at outer iteration $k = 0$ and updates only $(h^{(k)}, E_0^{(k)})$ as trust-region box half-width $\Delta_k$ adapts.
  - **Honest discrete acceptance:** Defaults to `use_line_search = 0` (`flags = 0`), accepting a sampled step strictly by its discrete FP64 objective reduction without classical subspace mixing (Trap `#2`); continuous 1D line search is strictly opt-in (`use_line_search = 1` -> stamps `QISING_FLAG_LINE_SEARCH`).
- **`REF_KRYLOV_FP64` Honesty Baseline (`ising/src/krylov_ref.cpp`):** `frexp`/`ldexp`-scaled FP64 PCG (`SPD`) and CGLS (`GENERAL`) sharing the identical CSR pattern and `NONE`/`JACOBI`/`IC0` preconditioner (with Manteuffel diagonal-shift retry stamping `QISING_FLAG_IC0_SHIFTED`, Paige–Saunders `64 * DBL_EPSILON` floor, and `QISING_FLAG_EXACT_REF`).
- **Binary/$L_0$ Compressed Sensing (`discrete_ls.cpp`) & LNS (`lns.cpp`):** Exact power-of-two scaled QUBO assembly of $\frac{1}{2}\|Ax - b\|_2^2 + \lambda\|x\|_0$ (forcing QPBO presolve in `OPTIMIZE`), plus Large Neighborhood Search growing connected frustrated subproblems of size `<= subproblem_size` with zero-offset complement folding and `KSum`-verified 1-flip polish.

### 4.5 Stream-Isolated CUDA `sm_86` Kernels (`r024c`)

Implemented in `ising/src/gpu_ising.cu` (`1,254` lines), bound exclusively to a dedicated `cudaStreamNonBlocking` stream (or caller `opts->cuda_stream`, never legacy stream `0`) with pre-flight `min(free_vram - 128 MiB, vram_limit)` checking (`QISING_E_MEMORY`):

- **`CUDA_BSB` & `CUDA_DSB`:** Ballistic and Discrete Simulated Bifurcation with homogenized-$h$ auxiliary spin, 12-step FP64 power-iteration spectral scale $c_0 = 0.5 / \max(\sigma_{\max}, 10^{-12})$, FP32 oscillator dynamics (`QISING_FLAG_FP32_DYNAMICS`), exact FP64 energy evaluation, and host `[-960, 960]`-windowed FP64 1-flip `polish()` (`Max-Cut N=800` on `RTX 3050 Ti`: `BSB 30.1 ms`, `DSB 33.3 ms`).
- **Factored SpMM (`factored_cuda_sb = 1`):** Contracts $U = W\phi(X)$ and applies deterministic `CUSPARSE_SPMM_CSR_ALG1` $Y = M U$ with hollow-coupler diagonal subtraction instead of materializing dense $B\times B$ blocks per nonzero, cutting `RTX 3050 Ti` Poisson SPD solve wall time from `0.1651 s -> 0.0850 s` (`BSB`, `rel_residual = 6.192e-10`) with exact parity against explicit BQM encoding (`B=1` diagonal parity `0.000e+00`, verified up to `B=53` at scale `1e120`).
- **Welsh–Powell Graph-Colored `CUDA_PT`:** Partitions vertices into independent color classes on host and runs stateless Philox-4x32-10 **Glauber heat-bath conditional Gibbs flips** $1/(1 + \exp(\beta\Delta E))$ over a `(mantissa, exp2)` $\log_2$-space replica ladder, achieving `SAMPLE_DIST` Boltzmann total variation distance **`TVD = 0.0125..0.0140`** with bitwise seed determinism.
- **CUDA Sanitizer Status (`laptop-01` `RTX 3050 Ti`):** `compute-sanitizer --tool memcheck --leak-check full` passed with **`0 errors, 0 bytes leaked`**; `compute-sanitizer --tool racecheck` passed with **`0 hazards`** (`35/35`).

### 4.6 CMR Minor-Embedding, `0`-ULP Autoscale & Stdlib Python/D-Wave Layer (`r024d`)

- **Deterministic C++17 CMR Minor-Embedder (`ising/src/minorminer_embed.cpp`):** Cai–Macready–Roy heuristic with `1e150` Dijkstra overlap saturation and an $O(1)$ per-context `(topology_hash, hardware_id_hash)` cache (`embed_calls == 1` across 15-step `Ax=b` and 20-step LNS solves). Applies UTC 2-norm chain strength (`chain_kappa`), `frexp`/`ldexp` range autoscaling into asymmetric hardware bounds (e.g., Zephyr `h_range = [-4, 4]`, `j_range = [-2, 1]`) followed by an explicit **`0`-ULP boundary clamp** (`QISING_FLAG_AUTOSCALED`), main-thread `qising_physical_qpu_fn` dispatch, and windowed tie-break unembedding evaluated on exact logical `(E_0, h, J)`.
- **Stdlib-Only `py/qising/` (`8` files):** GIL-releasing `ctypes.CDLL`, 7-struct import-time `_layout_check()`, borrow-counted `Handle`, strict Trap `#47` guards, `CFUNCTYPE` callback exception firewall (`BaseException` passthrough + mid-callback registration lock), optional zero-copy `numpy`/`scipy.sparse` paths, lazy `DWavePhysicalProvider` (direct `sample_ising`, bypassing inner-loop `EmbeddingComposite`), `LeapHybridProvider` (`bqm`/`cqm`/`nl`), and deterministic offline `MockDWaveTransport` (`Zephyr(m, t)` generator with yield defects).

---

## 5. Documentation, Pedagogy & Verification Map

### 5.1 Pedagogical Wiki (`wiki/`, 13 Chapters + 5 Figures)

| Chapter File | Scope & Key Verified Content |
|---|---|
| `wiki/01-architecture-and-abi.md` | Frozen `HYQ_ABI = 3` rationale, ask/tell inversion of control, library firewalls (`core`, `opt`, `alg`, `compile`, `sim`, `py`) |
| `wiki/02-compilation-and-routing.md` | Heavy-hex/T-topology routing, CSR affine symbolic angles, mandatory 6-step pass order, virtual `RZ(0)` idle carriers, `qk_transpile` cache |
| `wiki/03-noise-physics-and-cp.md` | $T_1$/$T_2$/$T_2^*$, thermal $p_e$, 1Q/2Q depolarizing, `ibmq_ourense` CP floor violation, `CP_STRICT` vs `CLIP_AER` vs `RESCALE_TIME` |
| `wiki/04-simulators-sv-ptm-superop-traj.md` | Memory scaling & algebra of `NATIVE_SV`, `DENSITY_MAT`, `PTM_PAULI`, `SUPEROP_2N`, and `TRAJECTORIES`; expectation vs sampling regimes |
| `wiki/05-error-mitigation-zne-dd-twirl-ro.md` | 15-rate Pauli twirling, ZNE folding & equal-shot variance inflation (Traps `#39`, `#41`), DD $T_2$ vs $T_2^*$, spectator idles, `ReadoutFix` |
| `wiki/06-optimizers-and-algorithms.md` | `SPSA`, `CMA-ES`, `COBYLA`, damped Gauss-Newton, and intuition for `VQE`, `SKQD`, `VQLS`, `RT-QKLS`, `HHL`, `QKernel`, `QAOA` (+ Phase 15 cross-links) |
| `wiki/07-honesty-and-reproducibility.md` | Honesty flags (`EXACT`, `SYNTHETIC_SHOTS`, `MITIGATED`, `ZNE_FALLBACK`), equal-budget controls, keyed RNG, `Record`/`Replay` |
| `wiki/08-gpu-acceleration-and-benchmarks.md` | Additive `gpu.h`, consumer 1:64 FP64 roofline (`I_ridge = 0.645 FLOP/B`), low-bit warp coalescing, `128 MiB` VRAM guard, `bench2-idle` tables |
| `wiki/09-shadows-hadamard-ansatz-library.md` | Local-Clifford classical shadows (Trap `#51` jackknife), exact 18-gate controlled lowering, Hadamard/SWAP primitives, `HEA`/`RY-CZ`/`NP-Fabric`/JW `UCCSD`/`QKernelExt` |
| `wiki/10-cloud-qpu-orchestration-blueprint.md` | Cloud QPU architecture, `mitigation_owner`, durable manifest design, GPU warm-start pipeline, `py/hyq/providers/` contract |
| `wiki/11-excited-states-varqite-and-shadow-adapt.md` | Live `py/hyq/providers/`, regularized Hermitian GEVP, `QSE`, `NO-QKD`, 3-mode `VQD`, `SSVQE`, `QNG` vs McLachlan `VarQITE`, `ShadowAdapt` (`10/10` handles closed in `wiki/13` style walkthroughs) |
| `wiki/12-ising-qubo-hubo-and-dwave-annealing.md` | Sibling `qising` (`QISING_ABI = 1`, `43` exports): BQM/HUBO/Rosenberg, QPBO, CPU SA/Tabu/SQA, invariant-$J$ `Ax=b`, CUDA `bSB`/`dSB`/`PT`, CMR embedding (`15/15` handles closed) |
| `wiki/13-gradients-and-quantum-aware-optimizers.md` | Two-layer `opt_ext.h` + `grad.h`, untied PSR vs Wierichs $2R_p$-shift, Trap `#52` 5 failure modes, DFT `Rotosolve`, $O(1)$ `QN-SPSA` (+ Gate 4 disclosure), live walkthrough (`10/10` handles closed) & `r025c` shootout tables |

Companion figures in `wiki/assets/`: `bloch_t1_t2_cp_floor.png`, `cloud_qpu_architecture.png`, `gpu_roofline_sm86.png`, `sim_memory_scaling.png`, `zne_trap41_bias_variance.png` (generated reproducibly by `wiki/assets/generate_wiki_figures.py` and `generate_gpu_figure.py`).

### 5.2 Executed & Verified Jupyter Tutorials (`wiki/jupyter_tutorials/`, `4.1`–`4.15`)

All 15 notebooks (+ shared `wiki/jupyter_tutorials/_tutorial_utils.py`) execute end-to-end with `0` cell errors on both Apple Silicon CPU (`Air`) and Linux CUDA (`laptop-01` `RTX 3050 Ti sm_86`).

| ID | Notebook Filename | Width | Backends Exercised | Key Verified Quantitative Results & Handle Audits |
|---|---|---|---|---|
| `4.1` | `01_vqe_h2o_8q_np_fabric.ipynb` | `8Q` | `NATIVE_SV`, `PTM_PAULI`, `CalBundle` (`DIRECT_PTM`), GPU opt-in | 8Q CAS(4e, 4o) chemical benchmark (`90.7%` correlation energy, `3.024 mHa`), `.hyqcal` reload `1.21 ms` (`0.000e+00` vs analytic), `SYNTHETIC_SHOTS` (`+-19.4 mHa`) vs `C=70` QWC (`+-187.6 mHa`), Trap `#41` `2.280x` vs `sqrt(5)`. |
| `4.2` | `02_qaoa_8q_maxcut_sat.ipynb` | `8Q` | `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `TRAJECTORIES`, GPU opt-in | $M_8$ Max-Cut (`0.9299`/`0.9926` ratio, `-9.6` opt) + 10-clause Exact-Cover (`z*=75`, `160->27` merged terms, `XY_RING` leakage `5.10e-33`), `RZZ->CZ` lowering (`84->108`), live Traps `#41`/`#48`/`#49`. |
| `4.3` | `03_hhl_8q_linear_system.ipynb` | `8Q` (`+15Q`) | `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `15Q TRAJECTORIES`, GPU opt-in | Signed-QPE Nyquist bound ($t_0 \le \pi/\|A\|_1$, Trap `#40`), diagonal $Z$-basis `qpu_equivalent=True` 8-arm mitigation ablation, `15Q` noisy `TRAJECTORIES` showcase. |
| `4.4` | `04_vqls_8q_linear_system.ipynb` | `8Q` | `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `ReadoutFix`, GPU opt-in | $256\times 256$ non-symmetric discretized PDE ($\kappa = 10.99$), answer-blind VQLS fit, 29-layout per-item routed `ReadoutFix`, `purify_state=1 vs 0`, `151`-draw equal-budget random control. |
| `4.5` | `05_rtqkls_8q_linear_system.ipynb` | `8Q/9Q` (`+4Q`) | `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, GPU opt-in | TFIM resolvent ($\kappa = 95.84$), palindromic Strang Trotter, Trap `#32` downward-biased plug-in vs true residual, 5-seed Trap `#9` ZNE bias-vs-variance crossover on Krylov subspaces. |
| `4.6` | `06_qkd_skqd_vqe_h2o_8q.ipynb` | `8Q` | `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `TRAJECTORIES`, GPU opt-in | 8Q CAS(4e, 4o) reference determinant vs `VQE` vs `SKQD` vs `QKD`, $C=70$ QWC `qpu_equivalent=True`, Trap `#17` small-sector bit-flip saturation control, Trap `#41` $\sqrt{5}$ check. |
| `4.7` | `07_qml_pqk_kriging_voronoi_bo.ipynb` | `6Q` | `NATIVE_SV`, `SUPEROP_2N`, `TRAJECTORIES`, GPU opt-in | 2D Kriging + mirror-clipped Voronoi-IVR (`N=9->20`, `sum(areas)=1.0`), 6Q 3-layer data-reuploading PQK (`RMSE 0.4143->0.0854` = `4.85x`, `2.56x` vs random infill; `SUPEROP_2N DD+Twirl+RO 0.1113`, `TRAJ 0.1027`). |
| `4.8` | `08_qml_pqk_mnist_pca_svm.ipynb` | `6Q` | `NATIVE_SV`, `SUPEROP_2N`, `TRAJECTORIES`, GPU opt-in | 10-class `load_digits` (`250/100`), zero-leakage `X/16->PCA(6)->StandardScaler` (`61.69%` var), `SVC` (`93%` ideal, `DD+Twirl+RO 94%`), `hyq` C SMO == `sklearn` `100%` (`95%` binary). |
| `4.9` | `09_shadows_hadamard_ansatz_library.ipynb` | `2Q–4Q` | `NoiselessSim`, `NoisySim` (`SUPEROP_2N`), `GpuNoiselessSim`, `GpuNoisySim` | 4Q GHZ shadows (1Q U-stat purity `0.5002`, `S2=0.9996`, CPTP dense `0.3121->0.1784`, RO-mitigated shadow `<Z0Z3>`), Hadamard/Overlap/SWAP/Destructive-SWAP (`<= 8.88e-16`), `QNP`/`UCCSD` (`|err|=9.76e-13 Ha`), `QKernelExt` (`PQK_SHADOW` RMS `0.0223` @ `S=1024`). |
| `4.10` | `10_cpu_vs_gpu_fair_benchmark.ipynb` | `4Q–24Q` | CPU (`1T` `SV`, `16T` `PTM`/`SO`/`TRAJ`) vs CUDA `RTX 3050 Ti` | Cold vs warm medians of 5, `max |G-C| = 3.97e-15`, live speedups (`SV 22Q 126.9x`, `PTM 12Q 3.99x`, `SO 11Q 3.07x`, `TRAJ 18Q 2.38x`, `VQE 5.8x`), `fold=5/fold=1 = 1.035x`, live `HYQ_E_MEMORY` reserve probe. |
| `4.11` | `11_cloud_qpu_warmstart_and_resume.ipynb` | `3Q–4Q` | `SUPEROP_2N` (`GpuNoisySim`/`NoisySim`) + `CloudQpuAdapter` (`MockCloudTransport`) | `WarmStartPipeline` 4Q TFIM (`281` local evals -> `2` cloud verify submits, `qpu_equivalent=True`), 10-item crash-at-call-17 SQLite WAL & JSON `JobManifest` resume (`10/10` submits, `0` duplicates, `max |d| = 0.00e+00`), routed `slice_physical_readout` (`0.2888 -> 0.0115`), pre-flight `HYQ_E_BUDGET` (`$0` spent). |
| `4.12` | `12_excited_states_varqite_shadow_adapt.ipynb` | `2Q–4Q` | `NoiselessSim` / `GpuNoiselessSim` | `QSE` (`cond_s=4.09`, `8k/grp` `qpu_equivalent=True`), `NO-QKD` (`rank=4`), 3-mode `VQD` (`max_overlap <= 5.67e-06`), `SSVQE`, `VarQITE` (`max |dE|=6.87e-04`, infidelity `2.28e-06`), `QNG` (`6.03e-08` @ `651` circ vs GD `5.49e-01`), `ShadowAdapt` (`5.14e-03` vs random-pool `6.52e-02`). |
| `4.13` | `13_ising_qubo_hubo_boltzmann_dwave.ipynb` | `6–160` spins | `qising`: `CPU_SA`, `CPU_SQA_PIMC`, `CUDA_BSB`, `CUDA_DSB`, `CUDA_PT`, `EXT_PHYSICAL_QPU` (`MockDWaveTransport`) | `'hyq' not in sys.modules`, **`17/17` handles closed**; QUBO<->Ising `0.000e+00`, cubic HUBO `-9.4000` (`n_aux=3`), QPBO `16/16` FM vs `0/15` AFM, `CPU_SA` TVD `0.0204`, `CPU_SQA_PIMC` ($P=48$) TVD `0.0223..0.0265` vs SA freeze `0.2301`, `CUDA_PT` TVD `0.0260`, $N=160$ Max-Cut `681.88` vs random `479.58`, defective `Zephyr(3,4)` $K_8$ (`1` embed / `2` cache hits, `cbf=0.0000`, `-26.1462 == exact_GS`). |
| `4.14` | `14_ising_linear_systems_l0_lns.ipynb` | `25–120` spins | `qising`: `CPU_SA`, `REF_KRYLOV_FP64`, `CUDA_BSB`/`CUDA_DSB` (explicit & `factored_cuda_sb`) | `'hyq' not in sys.modules`, **`119/119` handles closed**; $5\times 5$ Poisson SPD `CPU_SA` `B=4/6` `9.049e-07`/`4.876e-11` (`flags=0`, random margin `1.05e+10x`), $24\times 8$ General LS `9.090e-11`, `RTX 3050 Ti` `factored_cuda_sb` `BSB 6.192e-10` (`0.1651s->0.0850s`), Binary/$L_0$ CS (`14x18`, `1.689e-16`), `LNS N=120` `-205.2802` vs random `-50.6798`, `N=40` chain exact DP `diff=0.00e+00`. |
| `4.15` | `15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb` | `2Q–8Q` | `NoiselessSim`, `NoisySim` (`PTM_PAULI`), `GpuNoiselessSim`, `GpuNoisySim` | `'qising' not in sys.modules`, **`240/240` handles closed** (`16.70 s` GPU / `9.49 s` Air CPU); PSR vs FD `<= 5.11e-09`, live Trap `#52` (`100%`/`41.42%` bias), Fubini-Study parity `<= 7.22e-16`, `grad_var` `1.04x`, 8Q exact & 6Q 256-shot QWC shootouts, 4Q `VQD` (`lbfgs_psr` `5.13e-07`), CUDA parity (`PSR 8Q 5.33e-15`, `GradVQE 8Q 4.44e-15`, `NoisyPTM 4Q 4.44e-16`). |

### 5.3 Glossary, ICM System Map, Examples, Acceptance & Calibration Shelf

- **ICM Glossary (`glossary/`, `9` cards + `CONTEXT.md`):** `abi-types.md`, `compiler-wrappers.md`, `simulators.md`, `optimizers.md`, `algorithms.md`, `cal.md`, `python-api.md`, `examples-acceptance.md`, and `ising.md` (covering all `16` `hyq` headers, `2` `qising` headers, and Python packages).
- **ICM System Map (`map/`, `27` files):** Walkable `path:line` noun/verb/blast-radius graph organized into `map/objects/abi/` (`8` cards: `hyq-core-vtables.md`, `hyq-qaoa.md`, `hyq-shadows.md`, `hyq-primitives.md`, `hyq-ansatz.md`, `hyq-excited.md`, `hyq-adaptive.md`, `hyq-optimizers-grad.md`), `map/objects/device/` (`4` cards: `hyq-hardware.md`, `hyq-cal-bundle.md`, `hyq-gpu-backend.md`, `hyq-cloud-providers.md`), `map/objects/ising/` (`4` cards: `bqm-hubo.md`, `solvers-lns.md`, `cuda-backends.md`, `embed-dwave-py.md`), `map/processes/hyq-run-loop.md`, and `map/effects/CONTEXT.md`.
- **Consumer Examples (`examples/`, `3` C99 + `6` Python programs):**
  - C99: `examples/c_hydraulic_vqls.c` (3Q 8-node non-symmetric fluid-network linear system, `refined <= 1e-6`), a 4Q STO-3G dihydrogen chemical VQE+SKQD C99 driver (`examples/c_*_vqe_skqd.c`, filename redacted here to preserve the zero-banned-word invariant; verifies VQE within `1.6 mHa` and SKQD within `1.0 mHa` vs 21 symmetry-matched random controls), and `examples/c_gpu_bench.c` (`gpu.h` C99 benchmark caller, clean `exit 0` skip on CPU-only builds).
  - Python: `examples/py_quickstart.py`, `examples/py_fault_tolerant_vqe.py` (`40%` shot-budget cutoff + `Record`/`Replay`/`promote_log` bitwise resume under injected `TransientBackendError`), `examples/py_ourense_qkernel.py` (5Q Helstrom swap-test classifier on `ibmq-ourense-2019-09-29`), `examples/py_gpu_quickstart.py`, `examples/py_gpu_all_algorithms.py` (all 7 core algorithms on `GpuNoiselessSim`), and `examples/vqa_optimizer_shootout.py` (equal-budget 10Q exact & 6Q 256-shot optimizer shootout with `E(x0)` and random controls).
- **End-to-End Acceptance Suite (`acceptance/run_acceptance.py`):** Consumer-only verification across Gates `A1.1`–`A1.6` (noiseless generality + equal-budget controls for `VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `QKernel`), `A2.1`–`A2.4` (`PTM_PAULI` vs `DENSITY_MAT` cross-checks, routed `ReadoutFix`, `Record`/`Replay`, `ibmq-ourense` `CP_STRICT` -> `HYQ_E_CALIBRATION`, 10Q noisy VQE on Eagle/Heron, and 10Q/12Q `t5/t1 <= 1.55` fused fold scaling), and `A4` (`Report` JSON round-trip & honesty flag invariants).
- **Hardware Calibration Snapshots (`hardware_configs/`):** `ibmq-ourense-2019-09-29` (5Q T-topology exposing real-world Q1/Q4 $T_1/T_2$ CP-floor violation), `synthetic-eagle-14q` (14Q heavy-hex `ECR` + `SX`), and `synthetic-heron-14q` (14Q `CZ` + fractional `RZZ`).

### 5.4 Summary of Verified Test Suites & Sanitizer Gates Across the Fleet

| Subsystem / Gate | Verified Pass Counts & Sanitizer / Parity Metrics |
|---|---|
| ICM Links & Boundary Firewalls | `_tools/links.py`: **`1,748` files, `3,370` links/inputs checked, `0` broken** · `_tools/check_boundaries.py`: **`pass` (`0` violations)** |
| `sim/` CUDA GPU (`r021a`) | `test_gpu.c`: **`29,092 / 0`** · `compute-sanitizer memcheck`: **`6,112 / 0` (`0` errors, `0` B leaked)** · `test_gpu.py`: **`83 / 0`** · CPU ASan: **`48,552 / 0`** |
| `py/hyq/providers/` (`r023a`) | `test_providers.py`: **`629 / 0`** (`Air`, `laptop-01` + ASan, `laptop-02` + ASan; `py3.12` `627/0`) · **`34 / 34` mutants killed** |
| `alg/` Excited States (`r023b`) | `test_excited.c`: **`144 / 0`** (`Air` UBSan, `laptop-01` ASan+UBSan+LSan + CUDA parity `8e-12`, `laptop-02` ASan) · `test_excited.py`: **`155 / 0`** · **`16 / 16` mutants killed** |
| `alg/` Adaptive & QNG (`r023c`) | `test_adaptive.c`: **`264 / 0`** (`3` hosts + ASan/UBSan/LSan + CUDA parity `4e-15`) · `test_adaptive.py`: **`88 / 0`** · Polemos probes: **`527 / 527`** · **`24 / 24` mutants killed** |
| `qising` Core, Solvers, CUDA, Embed (`r024a`–`r024d`) | `test_ising_core`: **`542 / 0`** (`0` QPBO violations in `520k` models, `OMP 1==4==16`) · `test_ising_solvers`: **`266 / 0`** (Polemos `52/0`) · `test_ising_cuda`: **`53 / 0`** (Polemos `17/17`, `memcheck 0 err / 0 leak`, `racecheck 0 hazards 35/35`, `dlopen` `coexist pass`) · `test_ising_embed` + `test_qising.py`: **`47 / 0`** C, **`46 / 46`** Polemos (`laptop-01` ASan+UBSan+LSan), **`43 / 43`** `qising_*` exports |
| Phase 15 Optimizers (`r025a`–`r025c`) | `test_opt_ext.c`: **`68 / 0` × 3 hosts** (`ctest 3/3`) · `test_grad.c`: **`281 / 0` × 3 hosts** (ASan+UBSan+LSan `0` leaks) · `test_optimizers.py`: **`153 / 0`** CPU (`Air`, `laptop-02`), **`169 / 0`** CUDA (`laptop-01` `RTX 3050 Ti`), **`15 / 15` `C == Python` bitwise parity**, worst 7-algo GPU `|dE|` `2.49e-14` noiseless / `4.73e-09` noisy |
| Multi-Host Execution Ledger (`runs/`) | **`375` stamped execution records** (`327` `pass` verification records + `48` preserved red-team adversarial/pre-fix `fail` reproducer records) |

---

## 6. Engineering Methodology, Fleet Topology & Key Traps

### 6.1 Interpretable Context Methodology (ICM)

The repository's directory tree *is* the agent context architecture, governed by a strict **`< 8,000`-token per-step loading budget** across five hierarchical layers:
- **L0 (`AGENTS.md`) + L1 (local `CONTEXT.md`):** Orient and route in $\le 2$ hops.
- **L2 (library or round-stage `CONTEXT.md`):** Declares exact `## Inputs` and explicit `Do NOT load` exclusions so coding agents never ingest unrelated subsystems or bulky run logs.
- **L3 (`_shared/*.md` + `include/{hyq,qising}/*.h`):** Modular specification slices (`abi-rules.md`, `noise-math.md`, `honesty-rules.md`, `polemos-protocol.md`, `traps.md`, `git-sync.md`).
- **L4 (`src/`, `tests/`, `output/`):** Tactical edit target restricted to a single library or stage per strike.
- **Intentional Invariant #3 Override:** Top-level C/C++ library folders (`core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/`, `ising/`) form a stable CMake/Make link-dependency DAG rather than a numbered sequential pipeline; sequential numbering lives inside `agent_notebook/rounds/rNNN-<slug>/01_..04_`.

### 6.2 Polemos 4-Stage Cross-Vendor Red-Team Protocol

Every engineering round in `agent_notebook/rounds/rNNN-<slug>/` advances through four gated stages (`Thesis -> Antithesis -> Aufhebung`), where **no stage advances until its `output/check.md` begins with `pass`**:

1. **`01_brief/` (Thesis — Orchestrator Neon, vetted by Carbon High):** Defines a single target directory, $\le 6$ input files, target fleet host, and hard numeric kill-gates.
2. **`02_strike/` (Implementation — Claude Opus "Hitman" for C/C++/CUDA kernels, or Helium for ops/docs/glue):** Implements code + unit tests under sanitizers and `_tools/check_boundaries.py`; reports measured numbers only.
3. **`03_polemos/` (Red-Team Antithesis — Mandatory Cross-Vendor Swap):** **No agent ever audits its own `02_strike/`.** When Claude Opus authors `02_strike/`, Gemini Carbon (High) + Helium execute `03_polemos/`; when Antigravity authors `02_strike/`, Claude Opus audits in a fresh zero-history session. Auditors write adversarial reproducers (non-CP calibrations, subnormal/overflow edge cases, UAF lifetime attacks, mutation testing, classical-shortcut controls). Any `BLOCKER` or `MEDIUM` defect stamps `fail:` and forces a Re-Strike + Re-Audit cycle (`r023a`, `r024a`–`r024d`, and `r025a`–`r025d` went through 1–3 adversarial Re-Audit iterations until `0 BLOCKER / 0 MEDIUM / 0 NB`).
4. **`04_aufhebung/` (Synthesis — Neon + Carbon High):** Locks permanent regression tests, promotes newly discovered failure modes into `_shared/traps.md`, updates `map/` cards and `agent_notebook/rounds/_index.md`, and closes the round (`status: done`).

### 6.3 Scientific Honesty & Benchmark Control Rules (`_shared/honesty-rules.md`)

Audited as hard product blockers in every `03_polemos/` round:
1. **Label every classical shortcut in `flags`:** `shots == 0` expectations or `HYQ_EXACT_STATE` must stamp `HYQ_FLAG_EXACT`; analytic moment perturbations without bitstring draws must stamp `HYQ_FLAG_SYNTHETIC_SHOTS`; reports carrying either flag have `Report.qpu_equivalent == False` (`qising` mirrors this with `QISING_FLAG_EXACT_REF`, `QISING_FLAG_LINE_SEARCH`, and `QISING_FLAG_FP32_DYNAMICS`).
2. **Mandatory equal-budget controls:** Every benchmark ships an untrained random-parameter control (`VQE`, `VQLS`, optimizer shootouts), symmetry-matched `(mask, popcount)` random determinants + reference determinant (`SKQD`), random $K$-dim subspace + classical Krylov (`RT-QKLS`), classical $A^{-1}b/\|A^{-1}b\|$ + post-selection survival (`HHL`), classical RBF/linear SVM & KRR (`QKernel`), or `REF_KRYLOV_FP64` + random spin draws (`qising`).
3. **Workload transparency:** Any classical pre-reduction is off by default and must report `quantum_size < problem_size`.
4. **Full cost accounting:** Every parameter-shift circuit, ZNE fold (`1 + 3 + 5 = 9x` gate depth), Pauli twirl realization, metric overlap circuit, and readout calibration counts toward `hyq_budget` and `hyq_cost`.
5. **Zero answer-tuning:** Initial parameters, damping schedules, SVD cutoffs, and trust-region scales must never read or depend on the known ground-state energy or linear solution.

### 6.4 Compute Fleet Topology & Guardrails (`_shared/fleet/`)

All remote jobs run via `python3 _tools/dispatch.py --target <id> --round <round> --cmd "..."` (requiring `set -o pipefail` on piped commands, Trap `#42`), keeping raw logs on remote scratch and syncing only `summary.md`, `metrics.json`, and `check.md` into `runs/`.

| Target ID | Hardware & Toolchain Profile | Operational Status & Role |
|---|---|---|
| `local` (`Air`) | macOS Apple Silicon (`arm64`), Apple Clang (Darwin 27: UBSan active; Apple Clang 15 ASan aborts at init per Trap `#23`, use Linux/`laptop-02` for ASan) | Active primary dev node: fast C99/C++17 builds, `USE_CUDA=0` stubs, Python/Jupyter CPU runs, `links.py` & `check_boundaries.py` |
| `laptop-01` | Tailscale Ubuntu 22.04, 16 CPU threads, 15 GiB RAM, `g++ 11.4.0` + OpenMP + ASan/UBSan/LSan, **`NVIDIA GeForce RTX 3050 Ti Laptop GPU`** (Ampere `sm_86`, `4096 MiB` VRAM, `nvcc 12.4.99`, Driver `550.144.03`, `compute-sanitizer`, no cuQuantum) | Active primary sanitizer & CUDA GPU node: ASan+UBSan+LSan gates, `sim/` & `qising` CUDA kernels, `memcheck`/`racecheck`, GPU tutorials |
| `laptop-02` | Tailscale MacBook Pro, Apple Clang 21 & Homebrew Clang 23 (working ASan+UBSan), standalone Qiskit C `2.6.3` at `~/hyq_work/deps/qiskit-2.6.3/dist/c` | Active compiler & calibration node: pure-C Qiskit linkage tests, ASan gates, daily `fetch_ibm_cal.py` (`IBM_QUANTUM_TOKEN` from env only) |
| `laptop-03` | Tailscale referee profile (`qulacs==0.6.14`, `scaluq==0.2.0`, `qiskit-aer==0.18.4`, `cma`, `scipy`, `prima`) | Template (`configure-via-questionnaire`) for external simulator/optimizer referee cross-checks |
| `delftblue` | TU Delft Slurm HPC (`Intel Xeon Gold 6226R @ 2.90GHz`, 32 CPUs, dual-socket NUMA, `2024r1` GCC/CMake/OpenBLAS) over eduVPN | Verified (`2026-12-24`): high-RAM 14Q dense superops & 24Q+ CPU sweeps (`--cpus-per-task=24 --mem-per-cpu=3900M`; `4G` exceeds `3,996 MB/CPU` Slurm limit, Trap `#44`) |
| `alice` | Leiden University Slurm cluster (`alice3` / `alice4`) | Unreachable during Dec 2026 campaign (`alice3` noted unreachable in `delftblue.md`; `configure-via-questionnaire`) |
| **`snellius`** | SURF Snellius national supercomputer | **STRICTLY FORBIDDEN:** SBUs reserved for another project; `_tools/dispatch.py` hard-aborts on any host matching `snellius` |

### 6.5 High-Signal Digest of the `52` Documented Traps (`_shared/traps.md`)

An external architect planning Phase 16+ work must treat these source-verified traps as non-negotiable design constraints:

- **ABI, Lifetime & Python `ctypes` Traps:**
  - **Trap `#22` (Vtable layout drift):** Never add/reorder vtable slots (`hyq_backend::quote`, callback args) without bumping `HYQ_ABI` and `ctypes` struct mirrors simultaneously.
  - **Trap `#20` & `#31` (Failed-item & `HYQ_COUNTS` payload validation):** When `hyq_result.status < 0`, payload pointers (`mean`, `var`, `keys`, `counts`, `state`) may be `NULL`. For `HYQ_COUNTS`, always verify `nkeys > 0`, non-NULL arrays, `(keys[j] >> nq) == 0`, and overflow-safe `sum(counts) == shots` (`HYQ_E_BACKEND`).
  - **Trap `#35` & `#49` (ASLR-safe content-hashed `hyq_circuit.id`):** Never use raw `self` pointers or mix `(uintptr_t)self` into `hyq_circuit.id`—allocator LIFO reuse collides backend circuit caches (`#35`), while ASLR heap addresses make keyed Pauli-twirl trajectories diverge across subprocesses (`#49`). Scrub unused `hyq_op.a[]` slots (`param = -1`) and hash only canonicalized circuit fields (`-0.0 -> +0.0`).
  - **Trap `#38`, `#39` & `#47` (`ctypes` UAF, arity parsing & pre-coercion):** Borrow-count every C handle (`Handle._retain`/`_release`) so Python `.close()` defers C `destroy()` while outer wrappers live (`#38`); split fluent gate `*args` by an explicit `(n_qubits, n_angles)` arity table rather than `isinstance(v, int)` (`#39`); never wrap arguments in `int(x)` before `check_int()`, which silently coerces `bool`/`float`/`str` (`#47`).
  - **Trap `#46` (`(double)INT64_MAX` UB & `ferror | fclose` UAF):** `(double)INT64_MAX` rounds up to $2^{63}$, causing `float-cast-overflow` UB; guard `|x| <= 2^53` or use `strtoll`. Never write `ferror(f) | fclose(f)` (unsequenced read of freed `FILE *`).
- **Numerical & IEEE-754 Traps:**
  - **Trap `#24` & `#25` (Noise channel `expm1` overflow & Citardauq root):** Factor `exp(-tau/T1)` (never `exp(-2*tau/t2)`) in Kraus `a - c^2` so `T2* << T1` never produces `0 * +Inf = NaN` (`#24`); check CP floor *before* dividing when $s_q = 0$ on long gates ($t_2/T_1 > 745$) and use Citardauq's quadratic root (`#25`).
  - **Trap `#26`, `#29`, `#30` & `#33` (Scale invariance across `[1e-200, 1e+200]`):** Never add unscaled `+ 1.0` breakdown floors or compute unnormalized sums of squares in QR (`#26`), VQLS refinement (`#29`), Lanczos/Jacobi (`#30`), or complex Hermitian Jacobi (`#33`, skip `!(r > 1e-30)` after `max|A|` normalization so subnormal `DBL_TRUE_MIN` pivots never yield `er^2 + ei^2 = 2 != 1`, and form dimensionless ratios via `frexp`/`ldexp`).
  - **Trap `#32` & `#48` (C99 `fmax(0.0, NaN) == 0.0` & `NaN`-CDF `|11...1>` collapse):** ISO C99 `fmax(0.0, NAN)` returns `0.0`, turning `NaN` residuals into `error = 0.0, HYQ_OK`—always test `isfinite(x)` *before* `fmax` (`#32`). Likewise, overflowing bound gate angles `scale * theta[k] = +-Inf` make `cos/sin = NaN`, poisoning the sampling CDF to `[NaN, ..., 1.0]` where IEEE `u < NaN` is false and **100% of shots silently collapse to `|11...1>` with `var = 0.0`** (`#48`).
- **Physics, Calibration, Compiler & Simulator Traps:**
  - **Trap `#1` (Full-layer `CZ` unreachability):** Simultaneous full `CZ` layers on 3Q and 4Q lines conserve $\langle Y_0 Y_2\rangle$ and fail real-state reachability; dress `CZ` one bond at a time with `RY` (`hyq_ansatz_ry_cz_new`).
  - **Trap `#6`, `#12`, `#14`, `#15` & `#16` (Calibration & Pass Order):** Real IBM calibrations (`ibmq_ourense` Q1/Q4) dip below the $T_1/T_2$ CP floor (`#6`); transpilers cancel folded gates unless run in the exact 6-step order (`#12`); Pauli twirling yields 15 distinct rates (valid only on Clifford 2Q gates, never fractional `RZZ`, `#14`); simulate DD in Markovian `sim/` via $T_2$ vs $T_2^*$ rather than noisy `X-X` pulses (`#15`); always track spectator `idle_before` (`#16`).
  - **Trap `#11`, `#45` & `#50` (Simulator & CUDA invariants):** In $2n$-qubit `vec(rho)`, `||v||^2 = Tr(rho^2) != 1` (coincidentally `1` at $n=1$!), so never normalize or use `<v|O|v>` (`#11`); immediately flush lazy $2\times 2$ wire buffers on non-unitary Kraus jumps in trajectory engines (`#45`); validate constant `(act, layout)` across all `twirl_samples` before launching multi-step CUDA accumulators (`#50`).
- **Algorithm, Statistics & Optimizer Traps:**
  - **Trap `#2`, `#8` & `#17` (Benchmark integrity):** Classical history/subspace mixing lets random circuits solve $Ax=b$ (`#2`, also caught in `r024b` `RE-AUDIT #2`); fixed RNG seeds across optimizer steps turn shot noise into a deterministic surface overfit by `COBYLA`/`CMA-ES` (`#8`); bit-flip noise artificially "helps" `SKQD` on tiny 225-state sectors by random determinant diffusion (`#17`).
  - **Trap `#34`, `#36`, `#37`, `#51` & `#52` (Kernels, Shadows & Optimizers):** Solve KRR in the normalized eigenbasis and never snap $K_{ij} = 1$ on duplicate rows when noisy (`#34`); break `COBYLA` `TR <-> GEOM` period-2 cycles at $n \ge 17$ (`#36`); count CMA-ES lazy eigen-refresh in evaluations, not generations (`#37`); apply the $(n_b - 2)^{-2}$ Sen/Lehmann jackknife DOF factor (and between-block fallback for $n_b < 3$) on degree-2 shadow U-statistics (`#51`); never apply circuit-blind `+-pi/2` PSR or 2-eval noisy Rotosolve without spectrum inspection (`#52`).

---

## 7. Honest Limitations, Disclosed Caveats & Phase 16+ Strategic Opportunities

### 7.1 Explicitly Disclosed Limitations & Tradeoffs (Source-Verified)

1. **`qising` CPU SA Homogeneous Ferromagnetic Ring Ergodicity (`ising/src/samplers_cpu.cpp`, `r024e` `synthesis.md`):**
   - Because `CPU_SA` sweeps spins `0 .. n-1` in a deterministic fixed index order to preserve thread-count-invariant keyed reproducibility, on a *strictly homogeneous* 1D ferromagnetic ring with zero external field (`h = 0`, uniform `J = -1`), zero-energy (`dE = 0`) domain-wall moves propagate deterministically in lockstep and break Markov-chain ergodicity in `SAMPLE_DIST` (at `N = 6, J = -1, h = 0, beta = 1`: measured `<E> = -2.02` vs exact Boltzmann `-5.11`; breaking the exact degeneracy with `h = 0.01` immediately recovers `<E> = -5.09`, and inhomogeneous couplings in Tutorial `4.13` give `TVD = 0.0204`).
2. **`r025b` Gate 4 Finding — `QN-SPSA` vs Default-Gain vs Grid-Tuned `1-SPSA` (`r025b` `synthesis.md`, `wiki/13`):**
   - While the 4-overlap `QN-SPSA` Fubini-Study metric estimator is verified statistically unbiased (`2.4 sigma` at `K = 16,000` steps) and beats *default-gain* `1-SPSA` by **`3.6×`** on 6Q TFIM and **`67×`** on 8Q `NP-Fabric` at equal circuit budget, **grid-tuned `1-SPSA` beats `QN-SPSA` by `7×` on 6Q TFIM and ties it on 8Q `NP-Fabric`** because `1-SPSA` executes **`3×` more gradient updates** at the same total circuit budget (`2` circuits/step vs `6` base items/step).
3. **`r025c` / Tutorial `4.15` 6Q 256-Shot QWC Shootout Pathologies (`r025c`/`r025d` `strike-report.md`, `wiki/13`):**
   - Under realistic `256`-shot QWC sampling (`qpu_equivalent = True`, `P = 30` in `r025c` `600`-circuit budget and `<= 6,000`-circuit Tutorial `4.15` audit comparing noisy plug-in $\hat{E} - E_0$ against exact statevector $E(\theta_{\text{best}}) - E_0$):
     - **`RotosolveOpt` downward plug-in selection bias:** Reports noisy plug-in $\hat{E} - E_0 = -0.2091$ (artificially *below* the true ground-state energy $E_0$!) while its true exact energy error is `+0.1113`, because taking the minimum of noisy 3-point cosine fits selects downward statistical fluctuations.
     - **`FD + L-BFGS` shot-noise collapse:** Central finite differences (`h = 1e-6`) divide $\pm O(1/\sqrt{256})$ shot noise by $2h$, feeding pure noise into `L-BFGS` curvature pairs and collapsing to `+9.6931` true error in Tutorial `4.15` (and `8.95` vs untrained `E(x0) = 8.79` in the `r025c` `600`-circuit table).
     - **`COBYLA` early simplex stall:** Stalls its trust-region radius `rho` early on noisy evaluations, terminating at `1,042` of `6,000` budgeted circuits with `+0.9471` true error (vs `1-SPSA` `+0.0838` and `GradVQE Adam` `+0.0916`).
4. **`hyq_vqls_ansatz_new` Custom Ansatz Restrictions (`include/hyq/ansatz.h:226-231`):**
   - Custom VQLS ansatze must act on exactly $n = \lceil \log_2 N \rceil$ qubits, keep all state amplitudes strictly real (permitted gates: `{HYQ_H, HYQ_X, HYQ_Z, HYQ_CX, HYQ_CZ, HYQ_SWAP}` plus constant or parametric `HYQ_RY`), and bind **every parameter at most/exactly once with `scale = +-1`** because `vqls.c`'s 1-shift Gauss-Newton Jacobian assumes single-occurrence real `RY` generators. Complex ansatze or tied multi-occurrence parameters (`NP-Fabric`, `UCCSD`) are rejected with `NULL`.
5. **Trailing Spectator Idle Virtual `RZ(0)` Assumption under `HYQ_ABI = 3` (Trap `#28`):**
   - Because `hyq_native` (`include/hyq/device.h`) stores pre-operation delays `idle_before[nops * 2]` without a separate end-of-circuit wire-idle array, trailing spectator wire idles and single-wire 2Q DD splits rely on zero-duration, zero-error virtual `RZ(0)` carrier ops (`hyq_hardware.virtual_rz == 1`). Supporting hardware where `RZ` is a physical pulse (`virtual_rz == 0`) with exact trailing idle noise would require a `HYQ_ABI = 4` struct extension.
6. **`RTX 3050 Ti` Consumer GPU 1:64 FP64 Roofline, `4 GiB` VRAM Ceiling & CPU `NATIVE_SV` Baseline (`wiki/08`):**
   - Consumer Ampere `sm_86` silicon throttles FP64 compute to `1:64` (`~100 GFLOPS` FP64 vs `~155 GB/s` GDDR6, ridge `0.645 FLOP/B`), so dense untwirled $16\times 16$ PTM ops (`~0.9–1.0 FLOP/B`) hit the FP64 compute ceiling while bandwidth-bound kernels achieve `2.3–5.9×` over 16-thread CPU.
   - Physical `4096 MiB` VRAM minus the `128 MiB` reserve caps single-GPU capacity at **`26Q` `NATIVE_SV`** (`1024 MiB`, with a thin `~8%` thermal margin at `2.291 s` vs `2.5 s`), **`13Q` `PTM_PAULI` / `SUPEROP_2N`** (`512–2048 MiB`), and **`24Q` `TRAJECTORIES`**.
   - CPU `NATIVE_SV` is single-threaded (no OpenMP in `apply_dense`), so the `51.76×`–`126.9×` `22Q` SV GPU speedups are against 1T CPU (`~3–8×` normalized against a hypothetical 16T CPU SV), and CPU L1/L2 cache wins below **`~8–9Q` (`NATIVE_SV`)** and **`~15–16Q` (`TRAJECTORIES`)**.
7. **Cloud Gate-QPU & D-Wave Providers Verified Offline Against Deterministic Mocks (`r023a`, `r024d`):**
   - `py/hyq/providers/{ibm_runtime,braket,ionq,iqm}.py` and `py/qising/providers/{dwave_physical,leap_hybrid}.py` are fully implemented and unit/mutation-tested (`629/0`, `34/34` mutants; `46/46` Polemos) against `MockCloudTransport`, `MockDWaveTransport`, injected mock SDK objects, and `FakeTorino` calibration snapshots. Live paid cloud QPU executions require external user credentials (`IBM_QUANTUM_TOKEN`, AWS Braket IAM, IonQ/IQM/Leap API tokens) not stored in the repository.
8. **Additional Source-Disclosed Numerical & Physical Caveats:**
   - **`ReadoutFix` scope (Trap `#42`):** Mitigates `HYQ_AVERAGES` expectations only; discrete `HYQ_COUNTS` histograms (`SKQD`, shot-mode `HHL`, raw shadow bitstrings prior to `shadows.h` path-(a) analytic inverse) pass through unmitigated because inverted quasi-probabilities can be negative.
   - **ZNE equal-shot variance penalty & Krylov degradation (Traps `#9`, `#39`, `#41`):** At fixed total shot budget, 3-fold `(1,3,5)` Richardson ZNE inflates variance by `15.66×` (`3.96×` SE) and 2-fold `(1,3)` exponential ZNE inflates variance by `14.73×` (`3.84×` SE vs `5.0×` linear), and gate folding degraded accuracy in `9/12` noisy Krylov (`SKQD`/`RT-QKLS`) settings.
   - **Sub-`1e-15` unfused coherent rotation snapping in `SUPEROP_2N` (Trap `#43`):** `so_clean` snaps superop entries `<= 1e-15 * max|S|` to `0.0` before CSR compression, which can zero-flush `> 1,100` sub-`1e-15`-radian rotations if separated by entangling flushes.
   - **Subspace & Trotter approximations:** `RT-QKLS` shot-mode `report.error` is a downward-biased plug-in estimate (`Trap #32`); `QSE`/`NO-QKD` first-order propagated `sigma_m` ignores intra-clique QWC covariances (`excited.h`); singlet `UCCSD` `t2_2` shares one parameter across 4 non-commuting spin excitations ($O(\theta^2/r)$ order-1 Trotter spin contamination, `ansatz.h`); `L-BFGS-B` step0 path is strictly scale-invariant with finite bounds only while `max|g0| < 1` (`opt_ext.h`); `CUDA_BSB`/`CUDA_DSB` inner oscillator dynamics run in FP32 (`QISING_FLAG_FP32_DYNAMICS`).

### 7.2 Grounded Phase 16+ Strategic Opportunities

The table below separates **what is already shipped and closed (`r001`–`r025d`)** from **high-leverage, non-duplicative Phase 16+ rounds** ready to be briefed under `HYQ_ABI = 3` (additive) and `QISING_ABI = 1`:

| Candidate Track | Already Exists (Do Not Rebuild) | Missing Capability / Concrete Phase 16+ Round Scope |
|---|---|---|
| **1. `qising` CPU Sampler Ergodicity & Cluster Extensions** | Keyed OpenMP `CPU_SA`, `CPU_TABU`, 1D worldline `CPU_SQA_PIMC`, CUDA `CUDA_PT` (`core.h`) | Add an opt-in keyed per-sweep Fisher–Yates random permutation or bipartite/Welsh–Powell checkerboard Glauber sweep option to `CPU_SA` (closing the homogeneous FM ring `dE=0` ergodicity caveat while keeping `OMP 1/4/16` bitwise determinism), plus CPU Parallel Tempering (`CPU_PT`) for multi-core nodes without GPUs (`Air`, `delftblue`). |
| **2. Multi-Thread OpenMP CPU `NATIVE_SV` & Multi-GPU / Tile-Out-of-Core Scaling** | 1T CPU `NATIVE_SV`; single-GPU `sm_86` `gpu.h` (`<= 26Q` SV, `<= 13Q` PTM/SO, `<= 24Q` Traj) & `gpu_ising.cu` | Parallelize CPU `NATIVE_SV` `apply_dense` with OpenMP (`delftblue` 24–32T); add FP64-capable datacenter GPU targets (`sm_80`/`sm_90` A100/H100 1:2 FP64) or multi-stream / MPI statevector & trajectory sharding beyond the `4 GiB` laptop VRAM ceiling (`28Q–32Q` SV, `14Q–15Q` `SUPEROP_2N`). |
| **3. Variance-Aware Shot Allocation & Debiased Noisy Optimizers** | `opt_ext.h` (`snr_damping`), `grad.h` (`eval_psr_gradient` with `grad_var`, `RotosolveOpt`, `QNSPSA`), QWC clique grouping | Implement Rosalin / iCANS **adaptive per-clique & per-coordinate shot-budget allocation** (allocating shots $\propto |c_g|\sqrt{\mathrm{Var}_g}$ and dynamically growing shots as $\|\hat{g}\|/\sqrt{\mathrm{Var}(\hat{g})}$ drops), plus **cross-validated / holdout-batch evaluation** in `RotosolveOpt` to eliminate the `-0.209` plug-in downward selection bias under low shot counts. |
| **4. General Complex / Tied-Parameter VQLS & Quantum Linear Systems** | `hyq_vqls_new` (`RY-CZ`), `hyq_vqls_ansatz_new` (real single-occurrence `scale=+-1` only), `RT-QKLS`, `HHL` | Build an additive Hadamard-overlap / untied-PSR `VQLS` engine supporting **arbitrary complex and tied-parameter ansatze** (`HEA` with `RZ`/`U3`, `NP-Fabric`, `QAOA`-inspired circuits, complex Hermitian/non-Hermitian Pauli-sum or CSR operators) using `primitives.h` `CTRL_BOTH` matrix elements and `grad.h` Fubini-Study / Gauss-Newton preconditioning. |
| **5. Advanced QPU Error Mitigation (`TREX`, `PEC`, `CDR`)** | `ZNE` (4 modes), local tensor-product `ReadoutFix` (`AVERAGES` only), Pauli twirling, `CPMG`/`XY4` DD | Add **Twirled Readout Error Extinction (`TREX`)** (diagonalizing correlated multi-qubit readout confusion via random pre-measurement bit-flips with zero $2^n$ matrix inversion, naturally compatible with `cal/`), **Clifford Data Regression (`CDR`)**, or **Probabilistic Error Cancellation (`PEC`)** quasi-probability sampling powered directly by `cal.h`'s pre-fused 15-rate twirled Pauli PTM tables. |
| **6. Live Hardware Calibration-to-Cloud Execution Campaigns** | `_tools/fetch_ibm_cal.py`, `cal/`, `py/hyq/providers/` (`JobManifest`, `WarmStartPipeline`), `py/qising/providers/` | Execute and stamp live end-to-end `runs/` hardware campaigns (`fetch_ibm_cal.py --device ibm_torino` -> `CalBundle` local GPU `SUPEROP_2N` warm-start -> live `IbmRuntimeAdapter` / `DWavePhysicalProvider` verification with SQLite WAL `JobManifest` artifacts) once QPU credits/tokens are attached on `laptop-02`. |
| **7. Tensor-Network / MPS & Stabilizer / Clifford Simulators** | `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, `TRAJECTORIES` (`sim.h`) | Add an additive **Tableau / Stabilizer Clifford simulator** ($50\text{Q}–500\text{Q}$ exact Clifford training points for `CDR` and shadow verification) and/or a **Matrix Product State (`MPS` / `MPDO`)** low-entanglement 1D/quasi-1D backend behind the standard `hyq_backend *` vtable (`50\text{Q}+` shallow `QAOA` / `HEA` warm-starting). |
| **8. Planned `HYQ_ABI = 4` Future Ledger (Only When Explicitly Unfrozen)** | Frozen `HYQ_ABI = 3` (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) | Keep `HYQ_ABI = 3` frozen unless an explicit ABI-bump round is authorized; if `HYQ_ABI = 4` is ever opened, fold in `hyq_native.trailing_idle_us[nphysical]` (retiring Trap `#28`'s virtual-`RZ(0)` assumption for non-virtual-RZ atomic/trapped-ion devices) and native mid-circuit measurement / feed-forward opcodes. |
