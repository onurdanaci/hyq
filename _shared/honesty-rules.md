# Scientific Honesty & Benchmark Control Rules

These rules are product invariants audited in every `03_polemos` round.

1. **Label Every Classical Shortcut via `hyq_result.flags`:**
   - Any evaluation using `shots == 0` direct `<H>` inner products (`<psi|H|psi>` or `Tr(rho H) = sum_k c_k r_{P_k}`) or `HYQ_EXACT_STATE` MUST set `HYQ_FLAG_EXACT`.
   - Any evaluation adding Gaussian/multinomial perturbations to exact moments without drawing bitstrings per measurement clique MUST set `HYQ_FLAG_SYNTHETIC_SHOTS`.
   - `hyq_report.flags` is the bitwise OR of all replies consumed during the run. A report with `HYQ_FLAG_EXACT` or `HYQ_FLAG_SYNTHETIC_SHOTS` set is never reported as QPU-equivalent sampling.
2. **Ship Equal-Budget Controls With Every Algorithm:**
   - **VQE & VQLS:** Untrained random parameter vector at the exact same shot/circuit budget.
   - **SKQD:** Equal number of random bitstrings obeying the identical symmetry `(mask, popcount)` rules, plus the reference determinant.
   - **RT-QKLS:** Random subspace projection of equal dimension $K$, plus exact classical Krylov reference.
   - **HHL:** Exact classical solution $A^{-1}b / \|A^{-1}b\|$ fidelity comparison + post-selection survival probability.
   - **PQC Quantum Kernels:** Classical RBF / linear kernel SVM & KRR on the exact same train/test split.
3. **Report Classical vs. Quantum Workload (`problem_size` vs `quantum_size`):**
   - Any optional classical pre-reduction (e.g., block deflation, active-space freezing, zero-row stripping) is off by default and must appear as `quantum_size < problem_size`.
4. **Full Cost Accounting (`hyq_cost`):**
   - Every circuit, shot, and two-qubit gate spent on parameter-shift gradients, ZNE folds (`1 + 3 + 5 = 9x` gate depth), twirl realizations, and readout calibration counts toward `hyq_budget` and `hyq_cost`.
5. **Zero Answer-Tuning:**
   - Initial angles, damping schedules, SVD cutoffs, and padding scales must never read or depend on the known ground-state energy or linear-system solution.
