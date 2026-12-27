pass: r025b RE-STRIKE #2 for Carbon RE-AUDIT #1 (`c8c4c42`, FAIL 1 / 0 / 2), at `274e4fb`. `test_grad` 281/0 on all 3 hosts. `HYQ_ABI = 3`, the 6 Phase-0 headers, `opt/`, `qising` and the dirty `.gitkeep`s are untouched. **Caveat on Gate 4, unchanged:** QN-SPSA beats default-gain 1-SPSA, but not grid-tuned 1-SPSA.

- **RA1-B1:** `vqd.c` and `shadow_adapt.c` destroy their inner gradient optimizer when `hyq_psr_opt_new` / `hyq_grad_vqe_new` returns NULL (the M1 caller-destroys rule). LSan on laptop-01: the old `vqd.c` leaks 2 allocations (12848 bytes) on the new regression; fixed, 0 leaks. The ShadowAdapt path is fixed in code but not reachable from a test.
- **RA1-N1:** Rotosolve counts f′ ties at cell ends as brackets and splits cells where f″ changes sign.
- **RA1-N2:** docs state the caller-destroys rule.
- **AUDIT #1 fixes (B1–B3, M1–M3, N1–N3) from `c8c4c42`:** unchanged; all 17 audit regressions still pass.
- **Fleet:** pass on all 3 hosts. laptop-01: gcc ASan+UBSan+LSan; laptop-02: clang ASan+UBSan; Air: UBSan. Also `test_adaptive` 264/0, `test_excited` 144/0, root and alg tests, ctest 3/3, bounds, all 13 Python suites.
- **Runs:**
  - `20261227T225603Z-laptop-01-grad3-laptop01`
  - `20261227T225605Z-laptop-02-grad3-laptop02`
  - `20261227T225607Z-local-grad3-air`

Carbon's RE-AUDIT #2 (`2087d00`) passed this commit 0 / 0 / 0.
