# Jupyter Tutorials — `r018` + `r019` + `r022c` Hands-On Series (`4.1`–`4.10`)

This folder holds the **`r018` + `r019` + `r022c` hands-on tutorial series (`4.1`–`4.10`)**, designed for undergraduates and researchers running `hyq` algorithms end-to-end across noiseless, noisy, and mitigated simulator backends.

> **Status:** **All 10 of 10 tutorials (`4.1`–`4.10`) + `_tutorial_utils.py` are executed, verified, and Carbon `PASS`.** Read the companion concept chapters in the parent [wiki](../CONTEXT.md) first.

## Inputs

- [Wiki Reading Roadmap](../CONTEXT.md)
- [01 — Architecture & ABI](../01-architecture-and-abi.md)
- [03 — Noise Physics & Complete Positivity](../03-noise-physics-and-cp.md)
- [05 — Error Mitigation: ZNE, DD, Twirling & Readout](../05-error-mitigation-zne-dd-twirl-ro.md)
- [06 — Optimizers & Hybrid Algorithms](../06-optimizers-and-algorithms.md)
- [07 — Honesty & Reproducibility](../07-honesty-and-reproducibility.md)
- [Scientific Honesty & Benchmark Control Rules](../../_shared/honesty-rules.md)
- [Known Traps Ledger](../../_shared/traps.md)

## Tutorial Series (`r018` + `r019` + `r022c`)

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
