# Jupyter Tutorials — `r018` Landing Card (Upcoming)

This folder will hold the upcoming **`r018` hands-on 6-notebook tutorial series** (`4.1`–`4.6`), designed for undergraduates and researchers running `hyq` algorithms end-to-end across noiseless, noisy, and mitigated simulator backends.

> **Status:** Planned (`r018`). No tutorial notebooks exist yet in this directory. Read the companion concept chapters in the parent [wiki](../CONTEXT.md) first while `cal` (`r015`) and `qaoa` (`r016`) complete.

## Inputs

- [Wiki Reading Roadmap](../CONTEXT.md)
- [01 — Architecture & ABI](../01-architecture-and-abi.md)
- [03 — Noise Physics & Complete Positivity](../03-noise-physics-and-cp.md)
- [05 — Error Mitigation: ZNE, DD, Twirling & Readout](../05-error-mitigation-zne-dd-twirl-ro.md)
- [06 — Optimizers & Hybrid Algorithms](../06-optimizers-and-algorithms.md)
- [07 — Honesty & Reproducibility](../07-honesty-and-reproducibility.md)
- [Scientific Honesty & Benchmark Control Rules](../../_shared/honesty-rules.md)
- [Known Traps Ledger](../../_shared/traps.md)

## Planned 6-Notebook Series (`r018`)

| ID | Topic | Qubits | Primary Concepts Covered |
|---|---|---|---|
| `4.1` | Frozen-oxygen $\text{H}_2\text{O}$ NP-Fabric `VQE` | 8Q | QWC Pauli grouping, optimizer comparison (`SPSA` / `CMA-ES` / `COBYLA`), equal-budget random control |
| `4.2` | `QAOA` Max-Cut / Exact-Cover *(depends on `r016`)* | 8Q | Combinatorial cost Hamiltonians, `RZZ` decomposition before twirling |
| `4.3` | `HHL` Linear Solver | 8Q | Signed two's-complement QPE Nyquist bound ($t_0 \le \pi / \|A\|_1$, Trap #40), survival probability & exact classical fidelity |
| `4.4` | `VQLS` Linear Solver | 8Q | CSR sparse systems, bond-wise `RY`+`CZ` ansatz reachability (Trap #1), damped Gauss-Newton refinement |
| `4.5` | `RT-QKLS` Real-Time Krylov Linear Solver | 8Q | Toeplitz vs. full overlaps, `S`-whitened normal equations (Trap #32), random subspace control |
| `4.6` | $\text{H}_2\text{O}$ `QKD` / `SKQD` / `VQE` Comparison | 8Q | Symmetry-filtered bitstrings, equal-budget random bitstring control (Trap #17), `HYQ_COUNTS` readout caveats (Trap #42) |

## Planned 8-Arm ZNE / DD / Twirl Ablation Matrix

Each applicable tutorial will evaluate the same fixed shot budget across the 8 combinations of Pauli twirling, Dynamical Decoupling (DD), and Zero-Noise Extrapolation (ZNE):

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

## Verification Rules for Every Upcoming Notebook

- Never run benchmarks solely at `shots = 0` (`HYQ_FLAG_EXACT`) when claiming QPU-like performance.
- Display `hyq_report.flags` and `hyq_cost` prominently alongside every plot.
- Keep ZNE off by default for Krylov baselines (`SKQD`, `RT-QKLS`) per [Trap #9](../../_shared/traps.md).

## Do NOT load

Do not load raw source trees or unfinished `r015`/`r016` files when preparing this landing card.
