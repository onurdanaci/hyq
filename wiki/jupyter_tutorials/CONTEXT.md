# Jupyter Tutorials — `r018` + `r019` + `r022c` + `r023d` + `r024e` + `r025d` Hands-On Series (`4.1`–`4.15`)

This folder holds the **`r018` + `r019` + `r022c` + `r023d` + `r024e` + `r025d` hands-on tutorial series (`4.1`–`4.15`)**, designed for undergraduates and researchers running `hyq` algorithms (`4.1`–`4.12`, `4.15`) and the standalone sibling `qising` Ising/QUBO/HUBO/D-Wave track (`4.13`–`4.14`, `QISING_ABI = 1`, zero `hyq` coupling) end-to-end.

> **Status:** **15 of 15 tutorials (`4.1`–`4.15`) + `_tutorial_utils.py`** (`4.1`–`4.10` Carbon `PASS` / live RTX 3050 Ti + Air CPU; `4.11`–`4.15` verified live on RTX 3050 Ti + Air CPU, with `4.13`–`4.14` covering the standalone sibling `qising` track). Read the companion concept chapters in the parent [wiki](../CONTEXT.md) first.

## Inputs

- [Wiki Reading Roadmap](../CONTEXT.md)
- [01 — Architecture & ABI](../01-architecture-and-abi.md)
- [03 — Noise Physics & Complete Positivity](../03-noise-physics-and-cp.md)
- [05 — Error Mitigation: ZNE, DD, Twirling & Readout](../05-error-mitigation-zne-dd-twirl-ro.md)
- [06 — Optimizers & Hybrid Algorithms](../06-optimizers-and-algorithms.md)
- [07 — Honesty & Reproducibility](../07-honesty-and-reproducibility.md)
- [Scientific Honesty & Benchmark Control Rules](../../_shared/honesty-rules.md)
- [Known Traps Ledger](../../_shared/traps.md)

## Tutorial Series (`r018` + `r019` + `r022c` + `r023d` + `r024e` + `r025d`)

| ID | File / Status | Qubits | Primary Concepts Covered |
|---|---|---|---|
| Shared | [`_tutorial_utils.py`](_tutorial_utils.py) (**`PASS`**) | — | Pure `numpy`/`scipy`/`matplotlib` STO-3G $\text{H}_2\text{O}$ CAS(4e, 4o) integrals, 4Q QNP GateFabric (`QNP_PX`/`QNP_OR`), per-item `make_routed_readout_fix()`, 8-arm & 4-arm ablation runners |
| `4.1` | [`01_vqe_h2o_8q_np_fabric.ipynb`](01_vqe_h2o_8q_np_fabric.ipynb) (**`PASS`**) | 8Q | 4Q QNP GateFabric (`90.7%` corr, `3.024 mHa`), `CalBundle` cache (`1.21 ms`) + `DIRECT_PTM` (`0.000e+00`), `SYNTHETIC_SHOTS` (`±19.4 mHa`) vs `C=70` QWC (`±187.6 mHa`), Trap #41 `2.280x` vs `sqrt(5)` |
| `4.2` | [`02_qaoa_8q_maxcut_sat.ipynb`](02_qaoa_8q_maxcut_sat.ipynb) (**`PASS`**) | 8Q | $M_8$ Max-Cut (`0.9299` / `0.9926`, `-9.6` opt) + 10-clause Exact-Cover (`z*=75`, `160→27` merged terms, `XY_RING` leakage `5.10e-33`), `RZZ→CZ` lowering (`84→108`), `PTM_PAULI`/`SUPEROP_2N`/`TRAJECTORIES`, Trap #41 `2.255–2.259x`, Traps #48/#49 live |
| `4.3` | [`03_hhl_8q_linear_system.ipynb`](03_hhl_8q_linear_system.ipynb) (**`PASS`**) | 8Q (+15Q) | Signed-QPE Nyquist bound ($t_0 \le \pi / \|A\|_1$, Trap #40), diagonal $Z$-basis `qpu_equivalent=True` 8-arm ablation, 15Q `HYQ_SIM_TRAJECTORIES` showcase |
| `4.4` | [`04_vqls_8q_linear_system.ipynb`](04_vqls_8q_linear_system.ipynb) (**`PASS`**) | 8Q | $256\times 256$ non-symmetric PDE ($\kappa = 10.99$), answer-blind VQLS fit, 29-layout routed `ReadoutFix`, `purify_state=1 vs 0`, 151-draw random control |
| `4.5` | [`05_rtqkls_8q_linear_system.ipynb`](05_rtqkls_8q_linear_system.ipynb) (**`PASS`**) | 8Q/9Q (+4Q) | TFIM resolvent ($\kappa = 95.84$), palindromic Strang `U_trot`, Trap #32 plug-in vs true error, 5-seed Trap #9 bias-vs-variance crossover |
| `4.6` | [`06_qkd_skqd_vqe_h2o_8q.ipynb`](06_qkd_skqd_vqe_h2o_8q.ipynb) (**`PASS`**) | 8Q | $\text{H}_2\text{O}$ CAS(4e, 4o) `HF` vs `VQE` vs `SKQD` vs `QKD`, $C=70$ QWC `qpu_equivalent=True`, Trap #17 saturation, Trap #41 $\sqrt{5}$ check |
| `4.7` | [`07_qml_pqk_kriging_voronoi_bo.ipynb`](07_qml_pqk_kriging_voronoi_bo.ipynb) (**`PASS`**) | 6Q | 2D trig Kriging + mirror-clipped Voronoi-IVR (`N=9→20`, `sum(areas)=1.0`), 6Q 3-layer data-reuploading PQK (`0.4143→0.0854` = `4.85x`, `2.56x` vs Random Infill, `SUPEROP_2N DD+Twirl+RO 0.1113`, `TRAJECTORIES DD+Twirl+RO 0.1027`), eq-shot vs `2x`-shot ZNE |
| `4.8` | [`08_qml_pqk_mnist_pca_svm.ipynb`](08_qml_pqk_mnist_pca_svm.ipynb) (**`PASS`**) | 6Q | 10-digit `load_digits` (`250/100`), zero-leakage `X/16→PCA(6)→StandardScaler` (`61.69%`), shared 6Q PQK (`0.0` noisy parity), `SVC` (`93%` ideal, `DD+Twirl+RO 94%`), `C SMO == sklearn` `100%` (`95%`), eq-shot Trap #41 vs `0.0007` exact bias |
| `4.9` | [`09_shadows_hadamard_ansatz_library.ipynb`](09_shadows_hadamard_ansatz_library.ipynb) (**live RTX 3050 Ti + Air CPU**) | 2Q–4Q | `r022a`+`r022b` showcase: 4Q GHZ local Clifford shadows (MoM `<Z0Z3>`/`<XXXX>`, U-stat 1Q purity `0.5002`, `S2=0.9996`, CPTP dense `0.3121→0.1784`, RO-mitigated `SUPEROP_2N` bypassing Trap #42), Hadamard / Overlap (`ctrl_both`, `udag_u`, `Im!=0`) / Matrix-Element / `2n+1` SWAP / `2n` Destructive SWAP (`<=8.88e-16`), `QNP`/`UCCSD` (`(Na,Nb,S^2)` `<=1.33e-15`, VQE `|err|=9.76e-13 Ha`), `QKernelExt` (`adjoint==destructive_swap` `4.44e-16`, noisy `K_ii=1.0`, `PQK_SHADOW` RMS `0.0223` @ `S=1024`) |
| `4.10` | [`10_cpu_vs_gpu_fair_benchmark.ipynb`](10_cpu_vs_gpu_fair_benchmark.ipynb) (**live RTX 3050 Ti + Air CPU**) | 4Q–24Q | Brutally fair CPU vs. GPU benchmark: `1T` `NATIVE_SV` disclosure + `~1T→16T` band, cold vs. warm (median of 5), `max \|G-C\| = 3.97e-15`, live RTX 3050 Ti vs. 16T CPU (`SV 22Q 126.9×`, `PTM 12Q 3.99×`, `SO 11Q 3.07×`, `TRAJ 18Q 2.38×`, `VQE 5.8×`), empirical crossovers (`SV ~8Q`, `TRAJ ~15–16Q`), `fold=5/fold=1` (`1.035×`), VRAM / `HYQ_E_MEMORY` envelope |
| `4.11` | [`11_cloud_qpu_warmstart_and_resume.ipynb`](11_cloud_qpu_warmstart_and_resume.ipynb) (**live RTX 3050 Ti + Air CPU**) | 3Q–4Q | `r023a` cloud QPU workflow (`hyq.providers` stdlib-only check, `1.05 s`): `WarmStartPipeline` 4Q TFIM `VQE` (`SUPEROP_2N`, `281` local evals -> `2` `AVERAGES` verify submits, `gap +0.22322 ± 0.02114`, `MITIGATED`, `qpu_equivalent=True`) + `shadow_collect` (`240×16`, `gap +0.03949 ± 0.24226`); 10-item crash-at-call-17 resume for SQLite WAL & atomic JSON `JobManifest` (`submit_count == 10/10`, `0` duplicates, `max \|Δ\| = 0.00e+00`); `mitigation_owner` & `shots=0` (`HYQ_E_ARG`), layout `(3,1,4,0)` `slice_physical_readout` + `ReadoutFix` (`raw 0.2888 → naive 0.2595 → sliced 0.0115`), `emit_qasm3(delay_mode="dt", include_measurements=False)`, pre-flight `HYQ_E_BUDGET` (`submits=0`, `\$0` spent) |
| `4.12` | [`12_excited_states_varqite_shadow_adapt.ipynb`](12_excited_states_varqite_shadow_adapt.ipynb) (**live RTX 3050 Ti + Air CPU**) | 2Q–4Q | `r023b`+`r023c` showcase (`2.79 s`): excited states (`QSE` exact `cond_s=4.09` & `8k/grp` `qpu_equivalent=True`, `NO-QKD` `rank=4`, `VQD` `adjoint`/`destructive_swap`/`swap_test` `max_overlap <= 5.67e-06`, `SSVQE`); `VarQITE` (`dtau=0.01`, `max \|dE\|=6.87e-04`, `max infidelity=2.28e-06`) & `QNG` (`block_diag`, `E-E0=6.03e-08 @ 651` circ vs. GD `5.49e-01`, SPSA `5.98e-01`); `ShadowAdapt` (`err=5.14e-03`, `7` `HYQ_COUNTS` reqs of `3000` items vs. exact `1.43e-03` & random-pool `6.52e-02`) |
| `4.13` | [`13_ising_qubo_hubo_boltzmann_dwave.ipynb`](13_ising_qubo_hubo_boltzmann_dwave.ipynb) (**live RTX 3050 Ti + Air CPU**) | 6–160 spins | `r024e` standalone `qising` (`QISING_ABI = 1`, `'hyq' not in sys.modules`, `2.38 s`): QUBO↔Ising exact parity (`max \|ΔE\| = 0.000e+00`), cubic HUBO ($N=6$, `-9.4000`, Rosenberg `n_aux=3`, `3.553e-15`), QPBO presolve (`16/16` FM vs `0/15` AFM), Boltzmann `SAMPLE_DIST` (`CPU_SA` TVD `0.0204`, `KL=0.0030`), 6Q TFIM `CPU_SQA_PIMC` ($P=48$, TVD `0.0223`/`0.0212`/`0.0265` vs SA control `0.0184`/`0.0608`/`0.2301`), live RTX 3050 Ti (`CUDA_PT` TVD `0.0260`; $N=160$ Max-Cut `681.88` on `CPU_SA`/`CUDA_BSB`/`CUDA_DSB`/`CUDA_PT` vs random `479.58`, `FLAG_FP32_DYNAMICS`), defective `Zephyr(3,4)` $K_8$ embedding cache (`1` call / `2` hits, `13` phys qubits, `cbf=0.0000`, `EXT_PHYSICAL_QPU -26.1462 == exact_GS`) |
| `4.14` | [`14_ising_linear_systems_l0_lns.ipynb`](14_ising_linear_systems_l0_lns.ipynb) (**live RTX 3050 Ti + Air CPU**) | 25–120 spins | `r024e` standalone `qising` (`QISING_ABI = 1`, `'hyq' not in sys.modules`, `6.08 s`): `BALANCED_BINARY` vs `EQUAL_WEIGHT` & `topology_hash` invariance (`100` spins, `790` couplers); $5\times 5$ 2D Poisson SPD (`CPU_SA` `B=4/6` `9.049e-07`/`4.876e-11`, `flags=0` vs `REF_KRYLOV_FP64` `NONE`/`JACOBI`/`IC0`, `FLAG_IC0_SHIFTED` demo, Trap `#2` random-spin margin `5.67e+05x`/`1.05e+10x`); $24\times 8$ General LS (`9.090e-11`); live RTX 3050 Ti `CUDA_BSB`/`CUDA_DSB` explicit vs `factored_cuda_sb` parity (`BSB 6.192e-10` in `0.1651s→0.0850s`, `DSB 5.505e-05` in `0.0959s→0.0803s`, `flags=0x10`) + `use_line_search` (`0x80`) ablation; Binary/$L_0$ CS (`14x18`, $k=4$, exact `1.689e-16`) + banded QPBO (`12/12` fixed); `LNS` $N=120$ spin glass (`-205.2802` vs global SA `-215.7168`, random `-50.6798`) & $N=40$ 1D chain exact DP (`max \|diff\|=0.00e+00`) |
| `4.15` | [`15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb`](15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb) (**live RTX 3050 Ti + Air CPU**) | 2Q–8Q | `r025a`–`r025d` `hyq.optimizers` showcase (`'qising' not in sys.modules`, `16.70 s` RTX 3050 Ti / `9.49 s` Air CPU): exact PSR vs central FD (`h=1e-7`, `<=5.11e-09` across `RY-CZ`/`U3`/`PRX`/`Givens`) + live Trap `#52` naive `±π/2` failures (`QAOA RX(2β)` `100.00%`, `Givens` sup. `scale=±0.5` `41.42%`, `QNP[1]` `100.00%`, incommensurate `HYQ_PSR_STRICT` rejection); `eval_fubini_study` `DIAG`/`BLOCK_DIAG`/`FULL` (`adjoint` vs `destructive_swap` `4.16e-16`, vs `swap_test` `7.22e-16`); `grad_var` calibration (`shots=4096`, 40 seeds, median `emp/rep=1.04x`); equal-budget (`<=6000` circ) 8Q TFIM exact shootout (`EXACT\|NOISELESS`, `qpu_equivalent=False`: 11 contenders `3.25e-02`–`5.22e-02` vs random `3.64`, `QNG block_diag` traj `4.40e-02`); 6Q 256-shot QWC shootout (`qpu_equivalent=True`: exact audit vs noisy `E_hat`, `RotosolveOpt` `-0.209` plug-in bias vs `0.111` true, `FD+L-BFGS` collapse `9.69`, `COBYLA` early stall `1042` circ); 4Q `VQD` (`K=3`, `lbfgs_psr` `max_ov=5.13e-07` vs `cobyla` `1.15e-03`); live RTX 3050 Ti CUDA parity (`PSR 8Q max \|dG\|=5.33e-15`, `GradVQE 8Q \|dE\|=4.44e-15`, `NoisyPTM 4Q max \|dG\|=4.44e-16`) |

## Unified 8-Arm ZNE / DD / Twirl Ablation Matrix

| Arm | Pauli Twirl (`pauli_twirl_2q`) | DD (`dd_kind`, $T_2$ vs. $T_2^*$) | ZNE (`hyq_zne_new`) | What it isolates |
|---|---|---|---|---|
| 1 | Off | Off | Off | Raw unprotected baseline (`T2star`) |
| 2 | On | Off | Off | Pure Pauli twirling (15-rate diagonalization) |
| 3 | Off | On | Off | Pure DD coherence gain (`T2` vs. `T2star`) |
| 4 | Off | Off | On | Untwirled ZNE (checks coherent drift risk, Trap #14) |
| 5 | On | On | Off | Twirling + DD without extrapolation variance |
| 6 | On | Off | On | Twirled ZNE without DD |
| 7 | Off | On | On | DD + untwirled ZNE |
| 8 | On | On | On | Full mitigation stack (check equal-shot variance penalty, Traps #39 & #41) |

## Verification Rules for Every Notebook

- Execute end-to-end with zero cell errors and embedded plots; annotate `hyq_report.flags` and `hyq_cost` prominently.
- Use per-item `make_routed_readout_fix()` for multi-circuit batches on `HYQ_AVERAGES`; omit ZNE and `ReadoutFix` on discrete `HYQ_COUNTS` (Trap #42).
- Keep ZNE off by default for Krylov baselines (`SKQD`, `RT-QKLS`) per [Trap #9](../../_shared/traps.md).
