pass

- **Gauss-Newton kill gate:** worst normal-equation residual 9.93e-12, gate ≤ 1e-11. Tested over overdetermined, square, underdetermined (λ>0), zero-J (exact 0) and κ=1e5 ill-conditioned systems, using augmented Householder QR plus Dot2-refined corrected semi-normal equations.
- **Margin warning:** the κ=1e5 square case is ≤ 0.50 ulp from the exact solution. The gate therefore sits at the double-precision floor u·κ ≈ 1.1e-11; see `strike-report.md`.
- **Rejections:** m<n with λ=0, rank deficiency, λ<0, NaN/Inf and overflow all return HYQ_E_NUMERIC; NULL arguments and zero dimensions return HYQ_E_ARG.
- **SPSA convergence:** 8D noisy bowl (σ=0.05) reaches ‖x−x*‖ = 2.26e-2 in 1000 evals, gate 5e-2. A 20-seed sweep converges 20/20, worst 2.94e-2.
- **SPSA determinism and protocol:** identical seeds give bitwise-identical trajectories. Odd max_evals stops cleanly (7 → 3 iterations). Every state-machine violation returns HYQ_E_ARG or HYQ_E_NUMERIC without corrupting state.
- **Stubs:** CMA-ES and COBYLA options_init set the brief defaults; their `*_new` return NULL.
- **Builds and sanitizers:** `make -C opt test` passes on the Air, laptop-01 and laptop-02. test-asan passes on laptop-01 (gcc 11.4, ASan+UBSan+LSan) and laptop-02 (clang 23). `check_boundaries.py` passes; root ctest passes 7/7.
- **Open:** alice3 not run (ALICE gateway unreachable).
