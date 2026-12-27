pass: r025a: `include/hyq/opt_ext.h` and the `opt/src/grad_opt.c` + `opt/src/dfree_opt.c` optimizers, at 5ba5c93 plus 6ebb06f. `HYQ_ABI = 3` and the frozen headers are untouched.

- **Kill gates (`test_opt_ext` 44/0):**
  - L-BFGS 10D Rosenbrock: 6.9e-15 in 80 iterations (memory 20).
  - L-BFGS-B box Rosenbrock: 1.6e-16 against the analytic active-bound optimum.
  - L-BFGS ellipsoid (κ = 1e4): 3.4e-14.
  - Adam / AMSGrad / AdamW / SGD / Nesterov trajectories: ≤ 1.7e-17.
  - SNR damping: 2.31× (`snr_damping` 4).
  - FD variance propagation: relative error 0; a value-only request is exactly 1 point.
  - 2-SPSA vs grid-tuned 1-SPSA: 5.7×.
  - Powell 8D Rosenbrock: 4.8e-11. Gao-Han Nelder-Mead: 6.4e-13. SplitMix64 runs are bitwise deterministic.
- **Fleet:** all pass at 6ebb06f.
  - Air: UBSan.
  - laptop-01: gcc 11.4 with ASan+UBSan+LSan.
  - laptop-02: Apple clang with ASan+UBSan.
  - Root `make test` (C99 + C++17 header check), `make -C alg test`, CMake ctest 3/3 (both laptops), `check_boundaries.py` pass, links 0 broken.
- **Runs:**
  - 20261227T190500Z-laptop-01-opt-ext-laptop01
  - 20261227T190502Z-laptop-02-opt-ext-laptop02
  - 20261227T190504Z-local-opt-ext-air

The gate configurations, the earlier harness-caused fail / vacuous records, and what was not tested are in strike-report.md.
