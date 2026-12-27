pass: r025b: `include/hyq/grad.h` plus `alg/src/psr_grad.c` and `alg/src/qnspsa_rotosolve.c`, at 29693a2 + e9b66d3. `HYQ_ABI = 3`, the 6 Phase-0 headers, `opt/`, `qising` and the dirty `.gitkeep`s are untouched. **Caveat on Gate 4:** QN-SPSA beats equal-circuit 1-SPSA only at the library-default gain (3.6× on TFIM-6, 67× on NP-8). A grid-tuned 1-SPSA beats it 7× on TFIM-6 and ties it on NP-8. Its metric estimator is verified unbiased (2.4σ, K = 16000).

- **Kill gates (`test_grad` 257/0):**
  - Exact one-request PSR on 7 circuits: within FD(1e-7) roundoff, and ≤ 2.7e-13 against a Ridders-extrapolated FD. The brief's `< 1e-10 vs FD(1e-7)` cannot be met in binary64; the deviation is disclosed.
  - FULL Fubini-Study metric vs state FD: 3.7e-10.
  - Trap #52:
    - STRICT and Rotosolve reject irrational QAOA;
    - FALLBACK_FD keeps β exact (2.6e-15);
    - Wierichs rule vs untied PSR: ≤ 6.2e-15;
    - Rotosolve R=1 / R=2 solves: 4e-12 / 1.4e-12;
    - a dead parameter stays bit-stationary;
    - E0 is never reused under noise.
  - Variance ratios: untied PSR [0.841, 1.283]; Wierichs bridge [0.866, 1.064].
  - QN-SPSA: median < default 1-SPSA on both problems; untrained control > 10× on both; best seed < 5e-3 on both. Median < 5e-3 on NP-8 only (TFIM-6 median 3.8e-2).
  - VQD K=3 with PSR L-BFGS: 3.3e-16. ADAPT inner kinds 5..9 reach E₀.
- **Fleet:**
  - Air UBSan passed on 29693a2.
  - On e9b66d3, after the laptop-01 LSan test-side leak fix: laptop-01 gcc ASan+UBSan+LSan and laptop-02 clang ASan+UBSan both pass. Each ran test_grad / adaptive 264 / excited 144, plain and ASan, root `make test`, `make -C alg test`, CMake ctest 3/3, 14 exported symbols, and bounds.
  - The earlier fail records (a harness grep on laptop-02, test-side leaks on laptop-01) are kept and explained in the report.
- **Runs:**
  - 20261227T200840Z-local-grad-air
  - 20261227T202446Z-laptop-01-grad-laptop01
  - 20261227T202448Z-laptop-02-grad-laptop02
  - superseded: 200836Z-laptop-01, 200838Z-laptop-02

strike-report.md has every measured value, the 8 deviations / disclosures (including the `test_adaptive.c` kind-5 → kind-10 negative-check edit) and what was NOT tested.
