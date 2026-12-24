# Jupyter Tutorials — `r018` Hands-On Series (`4.1`–`4.6`)

This folder holds the **`r018` 6-notebook tutorial series**, designed for undergraduates and researchers running `hyq` algorithms end-to-end across noiseless, noisy, and mitigated simulator backends.

> **Status:** **5 of 6 notebooks (`4.1`, `4.3`–`4.6`) + `_tutorial_utils.py` are verified & Carbon `PASS`.** Only `4.2` (`QAOA`, pending `r016` closure) remains. Read the companion concept chapters in the parent [wiki](../CONTEXT.md) first.

## Inputs

- [Wiki Reading Roadmap](../CONTEXT.md)
- [01 — Architecture & ABI](../01-architecture-and-abi.md)
- [03 — Noise Physics & Complete Positivity](../03-noise-physics-and-cp.md)
- [05 — Error Mitigation: ZNE, DD, Twirling & Readout](../05-error-mitigation-zne-dd-twirl-ro.md)
- [06 — Optimizers & Hybrid Algorithms](../06-optimizers-and-algorithms.md)
- [07 — Honesty & Reproducibility](../07-honesty-and-reproducibility.md)
- [Scientific Honesty & Benchmark Control Rules](../../_shared/honesty-rules.md)
- [Known Traps Ledger](../../_shared/traps.md)

## Tutorial Series (`r018`)

| ID | File / Status | Qubits | Primary Concepts Covered |
|---|---|---|---|
| Shared | [`_tutorial_utils.py`](_tutorial_utils.py) (**`PASS`**) | — | Pure `numpy`/`scipy`/`matplotlib` STO-3G $\text{H}_2\text{O}$ CAS(4e, 4o) integrals, 4Q QNP GateFabric (`QNP_PX`/`QNP_OR`), per-item `make_routed_readout_fix()`, 8-arm & 4-arm ablation runners |
| `4.1` | [`01_vqe_h2o_8q_np_fabric.ipynb`](01_vqe_h2o_8q_np_fabric.ipynb) (**`PASS`**) | 8Q | 4Q QNP GateFabric (`90.7%` corr, `3.024 mHa`), `CalBundle` cache (`1.21 ms`) + `DIRECT_PTM` (`0.000e+00`), `SYNTHETIC_SHOTS` (`±19.4 mHa`) vs `C=70` QWC (`±187.6 mHa`), Trap #41 `2.280x` vs `sqrt(5)` |
| `4.2` | `QAOA` Max-Cut / Exact-Cover *(Wave 2 — depends on `r016`)* | 8Q | Combinatorial cost Hamiltonians, `RZZ` decomposition before twirling |
| `4.3` | [`03_hhl_8q_linear_system.ipynb`](03_hhl_8q_linear_system.ipynb) (**`PASS`**) | 8Q (+15Q) | Signed-QPE Nyquist bound ($t_0 \le \pi / \|A\|_1$, Trap #40), diagonal $Z$-basis `qpu_equivalent=True` 8-arm ablation, 15Q `HYQ_SIM_TRAJECTORIES` showcase |
| `4.4` | [`04_vqls_8q_linear_system.ipynb`](04_vqls_8q_linear_system.ipynb) (**`PASS`**) | 8Q | $256\times 256$ non-symmetric PDE ($\kappa = 10.99$), answer-blind VQLS fit, 29-layout routed `ReadoutFix`, `purify_state=1 vs 0`, 151-draw random control |
| `4.5` | [`05_rtqkls_8q_linear_system.ipynb`](05_rtqkls_8q_linear_system.ipynb) (**`PASS`**) | 8Q/9Q (+4Q) | TFIM resolvent ($\kappa = 95.84$), palindromic Strang `U_trot`, Trap #32 plug-in vs true error, 5-seed Trap #9 bias-vs-variance crossover |
| `4.6` | [`06_qkd_skqd_vqe_h2o_8q.ipynb`](06_qkd_skqd_vqe_h2o_8q.ipynb) (**`PASS`**) | 8Q | $\text{H}_2\text{O}$ CAS(4e, 4o) `HF` vs `VQE` vs `SKQD` vs `QKD`, $C=70$ QWC `qpu_equivalent=True`, Trap #17 saturation, Trap #41 $\sqrt{5}$ check |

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
