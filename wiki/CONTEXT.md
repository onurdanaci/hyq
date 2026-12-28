# `hyq` Undergraduate Wiki & Concept Guide

Welcome to the `hyq` wiki—an undergraduate-level companion to the frozen C99 ABI headers and shared mathematical specs. Every chapter starts with physical or algorithmic intuition, builds up through small worked examples, and cites the exact `hyq` header symbols and [known traps](../_shared/traps.md) that protect the codebase.

> **Status note:** This wiki documents the frozen `HYQ_ABI = 3` surface (`core`, `device`, `compile`, `sim`, `opt`, `alg`) plus the additive libraries now live: calibration parsing `cal` (`r015`, [cal.h](../include/hyq/cal.h) + [cal.py](../py/hyq/cal.py)), `QAOA` (`r016`, [qaoa.h](../include/hyq/qaoa.h)), CUDA GPU backends `gpu` (`r021a`, [gpu.h](../include/hyq/gpu.h) + [gpu.py](../py/hyq/gpu.py)), classical shadows `shadows` (`r022a`, [shadows.h](../include/hyq/shadows.h) + [shadows.py](../py/hyq/shadows.py)), Hadamard/SWAP primitives `primitives` (`r022a`, [primitives.h](../include/hyq/primitives.h) + [primitives.py](../py/hyq/primitives.py)), ansatz/feature-map/kernel builders `ansatz` (`r022b`, [ansatz.h](../include/hyq/ansatz.h) + [ansatz.py](../py/hyq/ansatz.py)), cloud QPU providers (`r023a`, `py/hyq/providers/`), excited-state algorithms `excited` (`r023b`, [excited.h](../include/hyq/excited.h) + [excited.py](../py/hyq/excited.py)), adaptive natural-gradient solvers `adaptive` (`r023c`, [adaptive.h](../include/hyq/adaptive.h) + [adaptive.py](../py/hyq/adaptive.py)), **Phase 15 (`r025a`–`r025d` closed):** gradient & quantum-aware optimizers ([opt_ext.h](../include/hyq/opt_ext.h), [grad.h](../include/hyq/grad.h), [optimizers.py](../py/hyq/optimizers.py)), **Phase 16 (`r026a`–`r026c` closed):** Dissipative Quantum Eigensolver ([dqe.h](../include/hyq/dqe.h), [dqe.py](../py/hyq/dqe.py)), and **Phase 17 (`r027a`–`r027c` `done`, `r027d` Wave 2 in progress):** horizontal circuit cutting & entanglement forging ([cut.h](../include/hyq/cut.h), [cut.py](../py/hyq/cut.py), [cut_ffsim.py](../py/hyq/cut_ffsim.py)). **Phase 14 (`r024a`–`r024e` closed):** Chapter `12` covers the standalone sibling Ising / QUBO / HUBO / D-Wave library `qising` (`QISING_ABI = 1`, zero `hyq` coupling).

## Inputs

- [ABI and C99 Interface Rules](../_shared/abi-rules.md)
- [Pre-Simulation Gate & Noise-Channel Fusion Algebra](../_shared/noise-math.md)
- [Scientific Honesty & Benchmark Control Rules](../_shared/honesty-rules.md)
- [Known Traps Ledger](../_shared/traps.md)
- Frozen public headers: [core.h](../include/hyq/core.h), [device.h](../include/hyq/device.h), [compile.h](../include/hyq/compile.h), [sim.h](../include/hyq/sim.h), [opt.h](../include/hyq/opt.h), [alg.h](../include/hyq/alg.h); additive headers: [cal.h](../include/hyq/cal.h), [qaoa.h](../include/hyq/qaoa.h), [gpu.h](../include/hyq/gpu.h), [shadows.h](../include/hyq/shadows.h), [primitives.h](../include/hyq/primitives.h), [ansatz.h](../include/hyq/ansatz.h), [excited.h](../include/hyq/excited.h), [adaptive.h](../include/hyq/adaptive.h), [opt_ext.h](../include/hyq/opt_ext.h), [grad.h](../include/hyq/grad.h), [dqe.h](../include/hyq/dqe.h), [cut.h](../include/hyq/cut.h); sibling `qising` headers: [include/qising/core.h](../include/qising/core.h), [include/qising/solvers.h](../include/qising/solvers.h)

## Guided Reading Roadmap

```mermaid
flowchart LR
    C1["01 Architecture & ABI"] --> C2["02 Compilation & Routing"]
    C2 --> C3["03 Noise Physics & CP"]
    C3 --> C4["04 Simulators (SV/PTM/SO/Traj)"]
    C4 --> C5["05 Error Mitigation"]
    C1 --> C6["06 Optimizers & Algorithms"]
    C5 --> C6
    C6 --> C7["07 Honesty & Reproducibility"]
    C4 --> C8["08 GPU Acceleration & Benchmarks"]
    C7 --> C8
    C6 --> C9["09 Shadows, Primitives & Ansatz Library"]
    C8 --> C9
    C9 --> C10["10 Cloud QPU Orchestration Blueprint"]
    C10 --> C11["11 Excited States, VarQITE & ShadowAdapt"]
    C12["12 Ising, QUBO, HUBO & D-Wave (qising)"] --> JT["Jupyter Tutorials (4.1–4.17)"]
    C13["13 Gradients & Quantum-Aware Optimizers"] --> JT
    C14["14 Dissipative Quantum Eigensolver (DQE)"] --> JT
    C15["15 Circuit Cutting & Entanglement Forging"] --> JT
    C6 --> C13
    C11 --> C13
    C6 --> C14
    C11 --> C14
    C6 --> C15
    C14 --> C15
    C8 --> JT
    C9 --> JT
    C11 --> JT
```

Chapters `01`–`15` map to the hands-on notebook series (`4.1`–`4.17`; Tutorial [4.16](jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb) and [4.17](jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb) in [jupyter_tutorials/](jupyter_tutorials/CONTEXT.md)). For quick definitions and runnable domain scripts, see the [ICM Glossary](../glossary/CONTEXT.md) and [Examples](../examples/CONTEXT.md).

| Chapter | What you will learn | Primary sources |
|---|---|---|
| [01 — Architecture & ABI](01-architecture-and-abi.md) | Why a frozen C99 ABI (`HYQ_ABI = 3`), ask/tell inversion of control, library firewalls (`core`, `opt`, `alg`, `compile`, `sim`, `py`) | [core.h](../include/hyq/core.h), [abi-rules.md](../_shared/abi-rules.md) |
| [02 — Compilation & Routing](02-compilation-and-routing.md) | Logical vs. physical qubits, heavy-hex / T-topology routing, affine symbolic angles, the mandatory 6-step pass order, virtual `RZ(0)` idle carriers, `qk_transpile` determinism | [device.h](../include/hyq/device.h), [compile.h](../include/hyq/compile.h) |
| [03 — Noise Physics & Complete Positivity](03-noise-physics-and-cp.md) | Amplitude damping ($T_1$), dephasing ($T_2$ vs. $T_2^*$), thermal excitation ($p_e$), 1Q/2Q depolarizing, `ibmq_ourense` CP floor, `CP_STRICT` vs. `CLIP_AER` vs. `RESCALE_TIME` | [noise-math.md](../_shared/noise-math.md), [sim.h](../include/hyq/sim.h) |
| [04 — Simulators: SV, PTM, Superop & Trajectories](04-simulators-sv-ptm-superop-traj.md) | Memory scaling & math of `NATIVE_SV`, `DENSITY_MAT`, `PTM_PAULI`, `SUPEROP_2N`, and `TRAJECTORIES`; why PTM shines for Pauli expectations while `vec(rho)` and trajectories shine for sampling | [sim.h](../include/hyq/sim.h), [noise-math.md](../_shared/noise-math.md) |
| [05 — Error Mitigation: ZNE, DD, Twirling & Readout](05-error-mitigation-zne-dd-twirl-ro.md) | Pauli twirling's 15 distinct rates, ZNE folding & equal-shot variance penalty, DD $T_2$ vs. $T_2^*$, spectator idles, readout mitigation on `AVERAGES` vs. `COUNTS`, Krylov degradation | [core.h](../include/hyq/core.h), [compile.h](../include/hyq/compile.h), [traps.md](../_shared/traps.md) |
| [06 — Optimizers & Hybrid Algorithms](06-optimizers-and-algorithms.md) | Derivative-free optimizers (`SPSA`, `CMA-ES`, `COBYLA`), damped Gauss-Newton, and intuition for `VQE`, `SKQD`, `VQLS`, `RT-QKLS`, `HHL`, `QKernel`, and `QAOA` | [opt.h](../include/hyq/opt.h), [alg.h](../include/hyq/alg.h), [qaoa.h](../include/hyq/qaoa.h) |
| [07 — Honesty & Reproducibility](07-honesty-and-reproducibility.md) | Honesty flags (`EXACT`, `SYNTHETIC_SHOTS`, `MITIGATED`, `ZNE_FALLBACK`), equal-budget classical controls, keyed stateless RNG, record/replay logs | [honesty-rules.md](../_shared/honesty-rules.md), [core.h](../include/hyq/core.h) |
| [08 — GPU Acceleration & Benchmarks](08-gpu-acceleration-and-benchmarks.md) | Additive CUDA FP64 backend (`r021a` `done`), 1:64 consumer-GPU roofline (`RTX 3050 Ti sm_86`), live `bench2-idle` numbers, low-bit warp-coalesced padding, 4 GPU engines & `128 MiB` VRAM guard, Python fallback preview | [gpu.h](../include/hyq/gpu.h), [sim.h](../include/hyq/sim.h), [py/hyq/gpu.py](../py/hyq/gpu.py) |
| [09 — Classical Shadows, Hadamard/SWAP Primitives & Ansatz Library](09-shadows-hadamard-ansatz-library.md) | Local-Clifford classical shadows (path a/b, Trap `#51` U-stat jackknife, Trap `#42` local RO inverse), exact 18-gate controlled lowering & copy-based primitives, `HEA`/`RY-CZ`/`NP-Fabric`/JW `UCCSD`, 5 feature maps & 6-mode `QKernelExt` | [shadows.h](../include/hyq/shadows.h), [primitives.h](../include/hyq/primitives.h), [ansatz.h](../include/hyq/ansatz.h) |
| [10 — Cloud QPU Orchestration Blueprint](10-cloud-qpu-orchestration-blueprint.md) | Phase 13 architecture bridging frozen `HYQ_ABI = 3` C/C++/CUDA core to cloud QPUs (IBM, Braket, IonQ, IQM, Quantinuum, Azure): verified `path:line` assets, 5 contact-point gaps, `mitigation_owner`, GPU warm-start sequence, `py/hyq/providers/` layout | [core.h](../include/hyq/core.h), [backends.py](../py/hyq/backends.py), [fetch_ibm_cal.py](../_tools/fetch_ibm_cal.py) |
| [11 — Excited States, VarQITE & ShadowAdapt](11-excited-states-varqite-and-shadow-adapt.md) | Live `py/hyq/providers/` (`r023a`) & `_tools/fetch_ibm_cal.py` upgrades, regularized Hermitian GEVP, `QSE`, `NO-QKD` (`CTRL_BOTH`), 3-mode `VQD`, weighted `SSVQE`, `QNG` vs. McLachlan `VarQITE` (`DIAG`/`BLOCK_DIAG`/`FULL`), and `ShadowAdapt` (exact mod-4 commutator + single shadow batch) | [excited.h](../include/hyq/excited.h), [adaptive.h](../include/hyq/adaptive.h), [providers/__init__.py](../py/hyq/providers/__init__.py) |
| [12 — Ising, QUBO, HUBO & D-Wave Annealing (`qising`)](12-ising-qubo-hubo-and-dwave-annealing.md) | Standalone sibling `qising` (`QISING_ABI = 1`, zero `hyq` coupling, `43/43` `qising_*` exports): BQM/HUBO/Rosenberg, QPBO roof-duality presolve, CPU SA/Tabu/SQA-PIMC, invariant-$J$ `Ax=b` + `REF_KRYLOV_FP64`, binary/$L_0$ LS & LNS, stream-isolated CUDA `bSB`/`dSB`/factored SpMM/`CUDA_PT`, CMR embedding & lazy D-Wave adapters | [include/qising/core.h](../include/qising/core.h), [include/qising/solvers.h](../include/qising/solvers.h), [py/qising/__init__.py](../py/qising/__init__.py) |
| [13 — Gradients & Quantum-Aware Optimizers](13-gradients-and-quantum-aware-optimizers.md) | Phase 15 two-layer additive architecture (`HYQ_ABI = 3` untouched): `hyq_grad_opt` (`Adam`/`AMSGrad`/`AdamW`, `SGD`, `L-BFGS`/`L-BFGS-B`), `FDGradOpt`, `2-SPSA`, `Powell`, `Nelder-Mead`, untied PSR vs. Wierichs $2R_p$-shift, Trap `#52` guards, generalized DFT `Rotosolve`, $O(1)$-circuit `QN-SPSA` (+ honest Gate 4 disclosure), `GradVQE`, live snippet, and equal-budget shootout tables | [opt_ext.h](../include/hyq/opt_ext.h), [grad.h](../include/hyq/grad.h), [optimizers.py](../py/hyq/optimizers.py), [vqa_optimizer_shootout.py](../examples/vqa_optimizer_shootout.py) |
| [14 — Dissipative Quantum Eigensolver](14-dissipative-quantum-eigensolver.md) | Phase 16 unrolled Stinespring bath-ancilla cooling (`HYQ_ABI = 3` untouched): Mode A (`DQELindblad`, Ding–Chen–Lin filtered Lindblad) & Mode B (`DQELocal`, Cubitt 3-op weak measurement), `1Q` anchors, dimensionless `dq_wval`, blueprint errata `E1`–`E9`, `ReadoutFix(n_sys)` safety, live snippet, `G1`–`G5` CPU/GPU tables & noisy Ourense floor | [dqe.h](../include/hyq/dqe.h), [py/hyq/dqe.py](../py/hyq/dqe.py), [dqe_cooling_demo.py](../examples/dqe_cooling_demo.py) |
| [15 — Horizontal Circuit Cutting & Entanglement Forging](15-circuit-cutting-and-entanglement-forging.md) | Phase 17 horizontal partitioning (`r027a`–`r027c` `done`, `r027d` Wave 2 in progress; `HYQ_ABI = 3` untouched): Track (a) IBM forging (`SCHRODINGER`/`HEISENBERG`, `SM.3`, `SM.10` Jacobi), Track (b) Leiden multi-block cutting (`App. A` `0`-Toffoli, `CTRL_BOTH`, `104 B` PSD detector, `Sub`/`Sign`/`Homotopy`), `MuxBackend` / `ParallelMultiQpuBackend`, live `W1`–`W4`, `G6` Ourense `ReadoutFix(4/5)` & `G7` `RTX 3050 Ti` parity | [cut.h](../include/hyq/cut.h), [py/hyq/cut.py](../py/hyq/cut.py), [py/hyq/cut_ffsim.py](../py/hyq/cut_ffsim.py), [cut_forge_workflows.py](../examples/cut_forge_workflows.py) |
| [Jupyter Tutorials Landing Card](jupyter_tutorials/CONTEXT.md) | Hands-on notebook series (`4.1`–`4.17`: core algorithms, QML PQK Kriging & MNIST PCA+SVM, shadows/primitives/ansatz showcase, fair CPU vs. GPU benchmarks, [4.11](jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb) cloud QPU warm-start & resume, [4.12](jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb) excited states, VarQITE & ShadowAdapt, `qising` notebooks [4.13](jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb) & [4.14](jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb), Phase 15 optimizer tutorial [4.15](jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb), Phase 16 DQE tutorial [4.16](jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb), plus Phase 17 cutting/forging tutorial [4.17](jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb)) | [honesty-rules.md](../_shared/honesty-rules.md), [traps.md](../_shared/traps.md) |

## Suggested Paths by Reader

- **New undergraduate student:** Read chapters `01` → `03` → `04` → `05` → `06` in order, pausing on the worked examples.
- **Debugging a noisy simulation:** Jump to [03 — Noise Physics](03-noise-physics-and-cp.md) and [05 — Error Mitigation](05-error-mitigation-zne-dd-twirl-ro.md), then check [traps.md](../_shared/traps.md).
- **Writing a new algorithm or benchmark:** Read [01 — Architecture & ABI](01-architecture-and-abi.md) and [07 — Honesty & Reproducibility](07-honesty-and-reproducibility.md) before touching any solver.

## Do NOT load

Do not load raw source trees (`sim/src/`, `compile/src/`, `alg/src/`), run logs, or calibration JSONs when reading this wiki for conceptual onboarding. Stay under ~8,000 tokens per step.
