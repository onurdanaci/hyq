pass: r025c strike, at `d9e48c4`. All 4 kill gates pass on Air, laptop-01 (RTX 3050 Ti, CUDA) and laptop-02. Stdlib-only `py/hyq`, `HYQ_ABI = 3` untouched, and zero edits to `opt/`, `alg/`, the frozen headers, `qising` or the dirty `.gitkeep`s.

1. **ABI / Trap #38 / #47:** `_layout_check()` at import compares 15 structs. Strict parsing refuses bool-as-int, negative or oversized uint64, NaN / Inf, length mismatches and Trap #52 parameters. `owns_*` fields are not settable from Python. Borrow / UAF tests cover `FDGradOpt`, `PSROpt`, `GradVQE` and `QNSPSA`: a closed dependency makes the run raise `ValueError` (no use-after-free).
2. **C vs Python loop:** `hyq.run` and `hyq.run_python_loop` are bitwise identical in 15 cases across Adam, LBFGS, SPSA2, Powell, NelderMead, PSROpt, RotosolveOpt, QNSPSA and GradVQE (sampled variants included).
3. **Matrix:** VQE, QAOA, VQD, SSVQE, ShadowAdapt, GradVQE and QNSPSA on RefStatevector, NoiselessSim and NoisySim (Air, laptop-02), plus GpuNoiselessSim and GpuNoisySim (laptop-01).
   - Noiseless: ≤ 2.1e-10 vs exact (QNSPSA 8.6e-5, tolerance 1e-3).
   - Noisy: finite and ≥ E0.
   - GPU vs CPU: worst 2.5e-14 noiseless, 4.7e-9 noisy.
   - `test_optimizers`: 147/0 on laptop-01, 131/0 on Air and laptop-02.
4. **Regressions:** all 13 Python suites pass on all 3 hosts. `check_boundaries` is clean. `links` is 0 broken on Air; each laptop reports 1, `blueprint.md`'s Air-only absolute path, which is not mine.

- **Shootout** (10-qubit TFIM, P = 50, about 4000 circuits): PSR + L-BFGS is best (2.27e-2), then Rotosolve and COBYLA.
- **Disclosed in strike-report.md:**
  - The first fleet attempt failed on two of my bugs (GPU parity `KeyError`; COBYLA's parameter cap hit by the default bond count), fixed in `d9e48c4`. Its records were deleted and are quoted in the report.
  - GPU / CPU and gcc / clang trajectory divergence in SPSA2, QN-SPSA and COBYLA.
  - Under-budgeted GradVQE Adam in the shootout.
  - Simulators only; the noisy columns are checked against the variational bound only.

**Runs:**
- `20261227T210215Z-laptop-01-py-opt2-laptop01`
- `20261227T210217Z-laptop-02-py-opt2-laptop02`
- `20261227T210219Z-local-py-opt2-air`
