# hyq

`hyq` is a standalone C/C++ hybrid quantum algorithm engine built around a frozen C99 ABI (`HYQ_ABI = 3`) with hybrid ground- and excited-state algorithms (`VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `QKernel`, `QAOA`, `QSE`, `NO-QKD`, `VQD`, `SSVQE`, `QNG`, `VarQITE`, `ShadowAdapt`, `QNSPSA`, `GradVQE`, `DQELindblad`, `DQELocal`), additive gradient/quasi-Newton/circuit-aware optimizers (`opt_ext.h`, `grad.h`, `r025a`–`r025c`), additive non-variational Dissipative Quantum Eigensolver cooling (`dqe.h`, `r026a`–`r026c`), additive horizontal circuit cutting & entanglement forging (`cut.h`, `r027a`–`r027d`), 5 simulator backends (`SV`, `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, `TRAJECTORIES`), a pure-C99 calibration and noisy-gate superoperator cache (`cal/`), additive classical-shadow, Hadamard/SWAP-test primitive, and ansatz/kernel libraries (`r022a`+`r022b`), and a stdlib-only cloud QPU provider layer (`py/hyq/providers/`, `r023a`). It ships with thin stdlib-only Python `ctypes` bindings (`py/hyq`) and verified Jupyter tutorials (`4.1`–`4.17`, including the sibling `qising` Ising/D-Wave track in `4.13`–`4.14` and circuit cutting & entanglement forging in `4.17`).

> **New here?** Pull up a chair — start with the cross-platform [INSTALL.md](INSTALL.md) guide, then explore the cozy [Master Table of Contents (`manual/TOC.md`)](manual/TOC.md) linking every live manual lesson (`00`–`08`), glossary card, wiki chapter, and Jupyter tutorial (`4.1`–`4.17`). Run `make doctor` to check your machine, or `make docs-serve` to browse the offline interactive portal!

## Architecture & Module Firewalls

```mermaid
flowchart LR
    CORE["core (core.h)"]
    DEV["device.h (device contract)"]
    OPT["opt (opt.h + opt_ext.h: SPSA, 2-SPSA, GN, CMA-ES, COBYLA, Adam, SGD, L-BFGS-B, Powell, NM)"]
    COMPILE["compile (compile.h: routing, twirl, DD)"]
    SIM["sim (sim.h: SV, PTM_PAULI, SUPEROP_2N, DM, TRAJ)"]
    CAL["cal (cal.h: 4-format parser, DIRECT_PTM cache)"]
    ALG["alg (alg.h + qaoa.h + excited.h + adaptive.h + grad.h + dqe.h + cut.h)"]
    PY["py/hyq (stdlib ctypes bindings)"]

    OPT --> CORE
    COMPILE --> CORE
    COMPILE --> DEV
    SIM --> CORE
    SIM --> DEV
    CAL --> CORE
    CAL --> DEV
    CAL --> SIM
    ALG --> CORE
    ALG --> OPT
    PY --> CORE
    PY --> OPT
    PY --> COMPILE
    PY --> SIM
    PY --> CAL
    PY --> ALG
```

`alg/` only depends on `core.h` and `opt.h` (never on `compile/`, `sim/`, `cal/`, or `py/`), so the same algorithm state machine runs unchanged on noiseless simulators, noisy PTM/superoperator/trajectory backends, and remote QPUs.

## Build & Test Quickstart

```sh
make all && make test
make test-py
make test-cal
make test-qaoa
```

## Hello `hyq` (Python)

```python
import hyq
c = hyq.Circuit(2, 2).ry(0, hyq.param(0)).cx(0, 1).ry(1, hyq.param(1))
H = hyq.Observable([("IZ", -0.5), ("ZI", -0.5), ("ZZ", 0.3)])
r = hyq.run(hyq.VQE(c, H, hyq.SPSA([0.1, 0.1], max_evals=60, seed=1)), hyq.NoiselessSim())
print(f"E = {r.values[0]:.6f}, flags = {r.flag_names}, cost = {r.cost}")
```

## GPU Acceleration (Optional CUDA FP64, `r021a`)

`hyq` ships an additive CUDA FP64 backend ([include/hyq/gpu.h](include/hyq/gpu.h), [py/hyq/gpu.py](py/hyq/gpu.py)) that leaves the frozen `HYQ_ABI = 3` headers untouched:

- **macOS / CPU-only Linux (`HYQ_CUDA=0`):** builds cleanly against a stub (`hyq.gpu_available() == False`) with zero CUDA dependencies.
- **Linux CUDA (`nvcc` auto-probed, e.g. `laptop-01` `RTX 3050 Ti sm_86`, 4 GiB VRAM):** runs `NATIVE_SV` (`<= 26Q`), `PTM_PAULI` / `SUPEROP_2N` (`<= 13Q`), and `TRAJECTORIES` (`<= 24Q`) on GPU with a `128 MiB` VRAM safety reserve (`HYQ_E_MEMORY`).

```python
import hyq
sim = hyq.GpuNoiselessSim(hyq._abi.HYQ_SIM_NATIVE_SV) if hyq.gpu_available() else hyq.NoiselessSim()
print(hyq.gpu_info())  # reports device/VRAM on CUDA hosts, available=False on CPU-only builds
```

**Live `RTX 3050 Ti` headline numbers** (idle hot medians, [bench2-idle](runs/20261225T000200Z-laptop-01-bench2-idle-laptop01/summary.md)): `NATIVE_SV 22Q` **`51.76×`** vs. 1T CPU (`26Q` in **`2.291 s`**), `PTM_PAULI 12Q` noisy **`2.61×`** vs. 16T CPU (`13Q` clean **`2.84×`**), `SUPEROP_2N 12Q` noisy **`2.75×`** vs. 16T CPU (`11Q` **`364.9×`** vs. `DENSITY_MAT`, `fold 5 / fold 1 = 1.016`), `TRAJECTORIES 18Q` 1024-shot **`2.31×`** vs. 16T CPU (128-shot in **`0.0331 s` = `5.88×`**).

## Shadows, Hadamard/SWAP Primitives & Ansatz/Kernel Library (`r022a`+`r022b`)

Additive C99 headers (`HYQ_ABI = 3` untouched) and stdlib-only Python wrappers:

- **Classical Shadows** ([include/hyq/shadows.h](include/hyq/shadows.h), [py/hyq/shadows.py](py/hyq/shadows.py)): local-Clifford random Pauli shadows (`{1:X, 2:Y, 3:Z}`), universal `ShadowCollector` / `shadow_collect`, median-of-means Pauli/observable estimators with optional local readout inverse, `1-RDM`/`k-RDM`, U-statistic purity/Rényi-2/overlap, and dense reconstruction.
- **Hadamard & SWAP Primitives** ([include/hyq/primitives.h](include/hyq/primitives.h), [py/hyq/primitives.py](py/hyq/primitives.py)): content-hashed `OwnedCircuit`, exact controlled lowering & adjoint, Hadamard tests, matrix-element Pauli tests, ancilla/destructive/multi-copy SWAP tests, Helstrom classifier, and one-request `eval_*` helpers.
- **Ansatz, Feature-Map & Extended Kernel Library** ([include/hyq/ansatz.h](include/hyq/ansatz.h), [py/hyq/ansatz.py](py/hyq/ansatz.py)): `hea`, Trap `#1` single-bond `ry_cz`, `np_fabric`, `uccsd`, `FeatureMap` (`angle`/`reupload`/`zz`/`iqp`/`pauli`), `QKernelExt`, `prep_bitstring`/`prep_amplitudes`, `trotter_circuit`, `qaoa_ansatz`, and `VQLSAnsatz`.

## Phase 13: Cloud QPU Providers, Excited States & Adaptive Solvers (`r023a`–`r023c`)

- **Cloud QPU Providers** (`py/hyq/providers/`): stdlib-only `CloudQpuAdapter` (single `mitigation_owner`), crash-safe `JobManifest` (SQLite/JSON with canonical SHA-256 fingerprints), SDK-neutral `translate_item`/`emit_qasm3`, `RateCard`/`CostEstimator`, `WarmStartPipeline`, deterministic `MockCloudTransport`, and lazy `IbmRuntimeAdapter`/`BraketAdapter`/`IonQAdapter`/`IqmAdapter`, plus upgraded `_tools/fetch_ibm_cal.py` (`select_connected_subgraph`, honest `T2star`, Qiskit v2 `Target`, Heron `freq_ghz=0` guard).
- **Excited States & GEVP** ([include/hyq/excited.h](include/hyq/excited.h), [py/hyq/excited.py](py/hyq/excited.py)): `gevp_solve`, `QSE`, `NOQKD` (`CTRL_BOTH` shared-body tails), 3-mode `VQD` (unpenalized energies), and weighted `SSVQE`.
- **Natural Gradient & Adaptive** ([include/hyq/adaptive.h](include/hyq/adaptive.h), [py/hyq/adaptive.py](py/hyq/adaptive.py)): `QNG` ($\alpha = \eta$), McLachlan `VarQITE` ($\alpha = \Delta\tau/2$) with `DIAG`/`BLOCK_DIAG`/`FULL` Fubini-Study metric, and `ShadowAdapt` (exact mod-4 commutator + single shadow batch per macro-step).

## Phase 14: Sibling `qising` Ising / QUBO / HUBO / D-Wave Track (`QISING_ABI = 1`, `HYQ_ABI = 3` untouched)

Standalone C99/C++17 + optional CUDA library ([ising/CONTEXT.md](ising/CONTEXT.md), `build/libqising.{dylib,so}`, **`43/43` exported symbols strictly `qising_*`**, zero compile-time or runtime coupling to `hyq`, enforced by `_tools/check_boundaries.py`):

- **Core & CPU Samplers (`r024a`, [include/qising/core.h](include/qising/core.h)):** canonical Ising/QUBO/HUBO models with `ESum` `hi`/`lo` split, Rosenberg quadratization, Boros–Hammer–Sun QPBO roof-duality presolve (`0` violations in `520k` multi-scale models), deterministic `CPU_SA`, `CPU_TABU`, and `CPU_SQA_PIMC` (1D Swendsen–Wang worldlines; strict `SAMPLE_DIST` bypass).
- **Linear Systems, Binary/$L_0$ LS & LNS (`r024b`, [include/qising/solvers.h](include/qising/solvers.h)):** invariant-$J$ defect-correction `Ax=b` (`BALANCED_BINARY` `2 <= B <= 53`, `EQUAL_WEIGHT` `B >= 1` exact ternary at `B = 2`, default discrete trust-region `use_line_search = 0` / `flags = 0`, opt-in `QISING_FLAG_LINE_SEARCH`), `REF_KRYLOV_FP64` honesty control, exact QUBO binary/$L_0$ least squares, and LNS decomposer.
- **Stream-Isolated CUDA (`r024c`, [ising/src/gpu_ising.cu](ising/src/gpu_ising.cu)):** `CUDA_BSB`/`CUDA_DSB` (homogenized aux spin, 12-step FP64 operator-norm `c0`, factored SpMM `W^T M W`), Welsh–Powell graph-colored `CUDA_PT` (Glauber heat-bath conditional Gibbs flips, `[-960, 960]` window, `TVD = 0.0125..0.0140`), `128 MiB` VRAM reserve, `USE_CUDA=0` stub, and `libhyq.so` `dlopen` coexistence.
- **CMR Minor-Embedding & Python/D-Wave (`r024d`, [py/qising/__init__.py](py/qising/__init__.py)):** per-context `(topology, hardware)` cache (`embed_calls == 1`), `frexp`/`ldexp` autoscale with `0`-ULP clamp (`QISING_FLAG_AUTOSCALED`), stdlib-only `ctypes` bindings (`Handle`, Trap `#47` guards, zero `import hyq`), lazy `DWavePhysicalProvider`/`LeapHybridProvider`, and offline `MockDWaveTransport`.

## Phase 15: Gradient, Derivative-Free & Quantum-Aware Optimizers (`r025a`–`r025c`, `HYQ_ABI = 3` untouched)

Two strictly layered additive headers + stdlib-only Python bindings ([py/hyq/optimizers.py](py/hyq/optimizers.py), [wiki/13](wiki/13-gradients-and-quantum-aware-optimizers.md)):

- **Layer A ([include/hyq/opt_ext.h](include/hyq/opt_ext.h), `r025a`):** `hyq_grad_opt` ask/tell vtable (`need_value`/`need_grad`), `Adam`/`AMSGrad`/`AdamW`, classical & Nesterov `SGD` (schedules, overflow-free clipping, SNR variance damping), `L-BFGS`/`L-BFGS-B` (power-of-two internal scaling, Trap `#30`/`#48`), `FDGradOpt` bridge, `2-SPSA`, `Powell` + Brent, and Gao-Han `Nelder-Mead`.
- **Layer B ([include/hyq/grad.h](include/hyq/grad.h), `r025b`):** `hyq_inspect_param_spectrum`, one-request `hyq_eval_psr_gradient` (`1 + 2U` untied Pauli lowering) & `hyq_eval_fubini_study`, Wierichs `hyq_psr_opt_new` (`HYQ_PSR_STRICT` Trap `#52` guard), 3-point & generalized DFT `hyq_rotosolve_opt_new`, `O(1)`-circuit `hyq_qnspsa_new` (honest Gate 4 disclosure: beats default-gain `1-SPSA`, while grid-tuned `1-SPSA` beats/ties it), and `hyq_grad_vqe_new` (`Natural-Adam` / `L-BFGS`). Extends `ShadowAdapt` (`5..9`) and `VQD` (`5..8`) inner optimizers without layout changes.
- **Python & Benchmarks (`r025c`):** 15-struct `_layout_check()`, Trap `#38`/`#47` guards (`test_optimizers.py`: `153/0` CPU, `169/0` CUDA `laptop-01`, `15/15` C vs Python bitwise parity), and [examples/vqa_optimizer_shootout.py](examples/vqa_optimizer_shootout.py) (exact 10Q & sampled 6Q equal-budget tables with untrained `E(x0)` & random controls).

## Phase 16: Dissipative Quantum Eigensolver (`r026a`–`r026b` `done`, `HYQ_ABI = 3` untouched)

Additive non-variational (`nparams == 0`), post-selection-free ground-state cooling via unrolled fresh bath ancillas (`a_m = n + m`) in [include/hyq/dqe.h](include/hyq/dqe.h) (`alg/src/dqe.c`, `test_dqe` **`172/0`**, Polemos Re-Audit #1 `477/0` probes `PASS 0/0/0`) and stdlib-only [py/hyq/dqe.py](py/hyq/dqe.py) (`py/tests/test_dqe.py` **`190/0`** CPU / **`194/0`** CUDA `laptop-01`, Polemos `685/685` probes `PASS 0/0/2`):

- **Mode A (`DQELindblad`, Ding–Chen–Lin 2024):** quadrature-filtered single-ancilla Lindbladian (`ERF` / `GAUSSIAN`, `STRANG` $O(\tau^2)$ / `FIRST` $O(\tau)$, dimensionless `dq_wval` scale-invariant across $10^{-300} \dots 10^{300}$ with explicit `gap_est`/`spec_bound`/`filter_sigma`/`quad_s_max`/`tau` scaled with $H$ and `coherent_drift = 0`, or under auto defaults only for $\|H_{\text{nid}}\|_1 \ge 0.4$ due to the `0.1` auto `gap_est` floor); cools frustrated `3Q` XXZ triangle to $F_{\text{gs}} = 0.9692$ (disclosed tuned `gap_est = 0.4, tau = 2`, `{X_q, Y_q}`).
- **Mode B (`DQELocal`, Cubitt 2023):** zero-Trotter-error `3`-op weak-measurement local-projector cooling (`RY`, `PAULI_ROT`, `CX`/`CZ` kick); exact fixed point on frustration-free models, shallow pre-cooler on frustrated models.
- **Safety & Demo:** `measure_ancilla_jumps` defaults to `0` (`1` is refused by `ReadoutFix(n_sys)` because wire `N - 1 >= n_sys` lies outside the `n_sys` corrected qubits); see [examples/dqe_cooling_demo.py](examples/dqe_cooling_demo.py) and [wiki/14](wiki/14-dissipative-quantum-eigensolver.md).

## Phase 17: Circuit Cutting & Entanglement Forging (`r027a`–`r027d` `done`, `HYQ_ABI = 3` untouched)

Additive horizontal partitioning in [include/hyq/cut.h](include/hyq/cut.h) (`22` C99 exports, `7` zero-pad LP64 structs `72/80/48/80/88/104/72 B`, `test_cut` **`887/887`** ASan+UBSan+LSan clean, `r027a` `PASS 0B/0M/1N`), stdlib-only [py/hyq/cut.py](py/hyq/cut.py) + lazy [py/hyq/cut_ffsim.py](py/hyq/cut_ffsim.py) (`test_cut.py` **`357/0`** no-`ffsim` / **`368/0`** with `ffsim 0.0.80`/`0.0.87`, `r027b` `PASS 0B/0M/2N`), and 4 verified 8Q workflows in [examples/cut_forge_workflows.py](examples/cut_forge_workflows.py) (`r027c` `PASS 0B/0M/1N`):

- **Track (a) IBM Entanglement Forging (`2N -> N + N`, `0` ancillas):** `W1` blocked-JW `185`-term VQE (`E_FCI = -74.99542977 Ha`) reaches `-74.99412077 Ha` (`1.3090 mHa < 1.6 mHa` above FCI); `G6` `ReadoutFix(4)` (`20,000` shots) `-74.20981 +- 0.0072 Ha` (`0.17 sigma` Air / `0.13 sigma` `laptop-01`).
- **Track (b) Leiden Multi-Block Gate Cutting (`2 <= K <= 32`, `max_k n_k + 1`):** `W1` `4+4` (`1.3090 mHa`), `W2` VQLS fidelity **`0.977535`** (`5.10x` random control), `W3` exact two-sided `CTRL_BOTH` Krylov removes **`48.19%`** error (`-7.217007 >= -7.448788`), `W4` QAOA ratios **`0.8988`** (`p=1`) / **`0.9429`** (`p=2`) and `4x2Q` `0.8225`.
- **Multi-backend & GPU parity:** `MuxBackend` (`mux_t` deep-copy arena) + lane-aware `ParallelMultiQpuBackend` (`_bound_lanes` for SQLite `JobManifest` safety); `RTX 3050 Ti` `<= 4.3e-14` noiseless / `<= 1.4e-14` Ourense, `TRAJECTORIES` `6/6 <= 1.69 sigma`, `compute-sanitizer --tool memcheck --leak-check full` **`0 errors, 0 bytes leaked`**.

## Learn & Explore

- **Concept Wiki:** [wiki/CONTEXT.md](wiki/CONTEXT.md) (GPU roofline & benchmarks: [wiki/08](wiki/08-gpu-acceleration-and-benchmarks.md); shadows/primitives/ansatz: [wiki/09](wiki/09-shadows-hadamard-ansatz-library.md); cloud QPU blueprint: [wiki/10](wiki/10-cloud-qpu-orchestration-blueprint.md); excited states, VarQITE & ShadowAdapt: [wiki/11](wiki/11-excited-states-varqite-and-shadow-adapt.md); Ising/QUBO/HUBO & D-Wave (`qising`): [wiki/12](wiki/12-ising-qubo-hubo-and-dwave-annealing.md); Gradients & Quantum-Aware Optimizers: [wiki/13](wiki/13-gradients-and-quantum-aware-optimizers.md); Dissipative Quantum Eigensolver: [wiki/14](wiki/14-dissipative-quantum-eigensolver.md); **Circuit Cutting & Entanglement Forging:** [wiki/15](wiki/15-circuit-cutting-and-entanglement-forging.md))
- **Glossary:** [glossary/CONTEXT.md](glossary/CONTEXT.md) (`qising`: [glossary/ising.md](glossary/ising.md); Phase 15 optimizers: [glossary/optimizers.md](glossary/optimizers.md), [glossary/algorithms.md](glossary/algorithms.md), [glossary/python-api.md](glossary/python-api.md); Phase 16 DQE: [glossary/dissipative-quantum-eigensolver.md](glossary/dissipative-quantum-eigensolver.md); Phase 17 cutting/forging: [glossary/circuit-cutting-and-forging.md](glossary/circuit-cutting-and-forging.md))
- **Runnable Examples:** [examples/README.md](examples/README.md) (start with [examples/py_quickstart.py](examples/py_quickstart.py); GPU quickstart in [examples/py_gpu_quickstart.py](examples/py_gpu_quickstart.py); optimizer shootout in [examples/vqa_optimizer_shootout.py](examples/vqa_optimizer_shootout.py); DQE demo in [examples/dqe_cooling_demo.py](examples/dqe_cooling_demo.py); cutting/forging workflows in [examples/cut_forge_workflows.py](examples/cut_forge_workflows.py))
- **Jupyter Tutorials (`4.1`–`4.17`):** [wiki/jupyter_tutorials/CONTEXT.md](wiki/jupyter_tutorials/CONTEXT.md) (`4.9` [09_shadows_hadamard_ansatz_library.ipynb](wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb); `4.10` [10_cpu_vs_gpu_fair_benchmark.ipynb](wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb); `4.11` [11_cloud_qpu_warmstart_and_resume.ipynb](wiki/jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb); `4.12` [12_excited_states_varqite_shadow_adapt.ipynb](wiki/jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb); `qising`: `4.13` [13_ising_qubo_hubo_boltzmann_dwave.ipynb](wiki/jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb) & `4.14` [14_ising_linear_systems_l0_lns.ipynb](wiki/jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb); Phase 15 optimizers: `4.15` [15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb](wiki/jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb); Phase 16 DQE: `4.16` [16_dissipative_quantum_eigensolver_dqe.ipynb](wiki/jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb); Phase 17 cutting/forging: `4.17` [17_circuit_cutting_and_entanglement_forging.ipynb](wiki/jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb))

## License

hyq is released under the [MIT License](LICENSE): free to use, copy, modify, merge, publish, distribute, sublicense and sell, for any purpose, provided the copyright and permission notice is kept. The bundled `icm-architect` skill under `.claude/skills/` and `.agents/skills/` keeps its own MIT notice.
