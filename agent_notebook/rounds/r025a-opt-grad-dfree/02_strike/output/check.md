pass: r025a RE-STRIKE for Carbon AUDIT #1, at 94f34a1. All 4 BLOCKER / 3 MEDIUM / 4 NB findings are fixed, each with a regression in `test_opt_ext` `regress()`. `HYQ_ABI = 3` and all layouts are unchanged.

- **Tests (`test_opt_ext` 64/0):** the 44 original gates plus 20 regressions.
  - Run against the pre-fix library, 15 of the 20 fail. B1 (`memcpy` with dst == src) is ASan-only and runs clean on the laptops' ASan builds.
  - Original gates: L-BFGS 10D 6.926e-15, box Rosenbrock 29 iterations and ellipsoid 202 / 226 are bitwise unchanged. Armijo and Nelder-Mead differ at the 1e-13 rounding level.
- **Regressions:**
  - B1: Powell n = 1.
  - B2: `best()` not poisoned by a rejected tell.
  - B3: SGD / Adam clip of a gradient with ‖g‖₂ > DBL_MAX; 2-SPSA cap = 1.
  - B4: x0 = 1e20; f × 1e±200 for L-BFGS and L-BFGS-B, exact; no non-finite asks from L-BFGS or Nelder-Mead.
  - M1: h = 1e-170 FD variance.
  - M2: subnormal x0.
  - N1: sticky FD ask error, and FORWARD mode at -DBL_MAX.
  - N2: FD struct_size check; `track_value` overshoot `best()`.
- **Fleet:** pass on all three hosts.
  - Air: UBSan.
  - laptop-01: gcc ASan+UBSan+LSan.
  - laptop-02: clang ASan+UBSan.
  - Also: root `make test`, `make -C alg test` (`test_grad` 257/0), ctest 3/3, bounds, links.
- **Runs:**
  - 20261227T204216Z-laptop-01-opt-ext-laptop01
  - 20261227T204218Z-laptop-02-opt-ext-laptop02
  - 20261227T204220Z-local-opt-ext-air

Each run's `[regress]` lines show the probe results. The per-finding table, the effect on the original gates and what was not tested (M3 on a 32-bit `size_t`) are in strike-report.md, under "RE-STRIKE for Carbon AUDIT #1". Ready for RE-AUDIT #1.
