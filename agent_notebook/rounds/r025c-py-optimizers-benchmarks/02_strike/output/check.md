pass: r025c RE-STRIKE for Carbon AUDIT #1 (`d9e48c4`, FAIL 1 / 2 / 3), at `fd54587`. All 13 Python suites pass on Air, laptop-02 and laptop-01 (CUDA). `test_optimizers` is 153/0, and 169/0 with the GPU checks. Stdlib-only `py/hyq`; `HYQ_ABI = 3`, `opt/`, `alg/`, the frozen headers, `qising` and the dirty `.gitkeep`s untouched; banned words: 0.

- **B1:** the shootout has a random-control arm (one untrained CMA-ES generation) and an E(x0) row, and prints units, 2Q gates and flags with `qpu_equivalent` (also in the JSON).
- **M1:** equal circuit budgets per arm, from the measured circuits per energy; circuits ≤ budget is asserted.
- **M2:** `gate_positive` (22 checks) covers `eval_psr_gradient`, `eval_fubini_study` (3 metrics × 3 overlaps), AMSGrad, SGD momentum / Nesterov, box-feasible L-BFGS-B, and `_borrowers == 0` after failed constructors.
- **Coupling:** Python regressions for r025b B1 (`GradVQE` with `track_value=False`) and B2 (Rotosolve on the Givens fabric), on a library with both r025b re-strikes.
- **N1–N3:** docstrings; str / bytes / bytearray / memoryview refused; CLI validation, sanity asserts, README / CONTEXT registration.
- **Results:** exact 10-qubit shootout, every trained arm ≤ 0.48 above E0 vs 5.56 for the random control (best: PSR + L-BFGS, 2.27e−2). Sampled 6-qubit, 256 shots, 600 circuits: only Powell, Rotosolve, SPSA and PSR + L-BFGS clearly beat the random control; FD + L-BFGS ends above E(x0). Disclosed in strike-report.md.
- **Runs:**
  - `20261227T231529Z-laptop-01-py-opt3-laptop01`
  - `20261227T231531Z-laptop-02-py-opt3-laptop02`
  - `20261227T231533Z-local-py-opt3-air`

Ready for RE-AUDIT #1.
