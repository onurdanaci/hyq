# Run Summary — `20261227T225603Z-laptop-01-grad3-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r025b-alg-psr-qnspsa-rotosolve` · **Commit:** `274e4fb`
- **Exit Code:** `0` · **Walltime:** `1066.272s`
- **Command:** `sh ~/hyq_work/r025b_l1.sh`

## Output Tail (<= 45 lines)

```text
[grad] test_grad: 281 passed, 0 failed
[regress] passed: B1 GradVQE track_value 0: rc 0, conv 1, E = -0.80986222466 = <Z>(xb = 2.51471), error 0
[regress] passed: B1 best() == the measured point: 1 circuit(s), E = 0.764842187284 (reused)
[regress] passed: B1 gradient-only spy: 2 shift circuits + 1 final <H>(xb) = 3, E = 0.764842187284
[regress] passed: B1 best() < 0 fails the run: rc -1 (hyq_grad_vqe: gradient optimizer best failed)
[regress] passed: B1 non-finite best() x fails with HYQ_E_NUMERIC (Trap #48): rc -3 (hyq_grad_vqe: gradient optimizer best returned non-finite parameters (Trap #48))
[regress] passed: B2 Rotosolve R = 2 double well from -0.02: xb = 0.082975, fb = -0.24840337 (global well; the old trap was -0.076697 / -0.24840178)
[regress] passed: B3.1 eval_psr_gradient scale 1e160, shots 0: rc 0, g 0, var 0
[regress] passed: B3 PSROpt base scale 1e160, zero variances: tell 0, g 0, var 0
[regress] passed: B3 FALLBACK_FD h = 1e-170, zero variances: tell 0, var 0
[regress] passed: B3.3 QN-SPSA metric_c 1e-170: rc 0 (hyq_qnspsa: no error)
[regress] passed: B3 QN-SPSA a = 1e200, max_step_norm 0.5: rc 0, ||theta - theta0|| = 1.11803 <= 3 x 0.5 (hyq_qnspsa: no error)
[regress] passed: M1 grad_opt / inner with abi != HYQ_ABI: NULL, never destroyed (owns = 1; destroyed 0)
[regress] passed: M1 invalid options with owns = 1: NULL, the caller's optimizer survives (destroyed 0)
[regress] passed: M1 eval_psr_gradient on a backend with abi != HYQ_ABI: -1
[regress] passed: M1 eval_psr_gradient with reply cost.seconds = NaN: -4 (HYQ_E_BACKEND, as hyq_run)
[regress] passed: M2 Rotosolve: after one noisy batch, a zero-variance batch does not re-enable E0 reuse (batch 3 == 3)
[regress] passed: M2 Rotosolve base scale 1e-310 (shift overflows): ask -3, then -3 again (sticky, not HYQ_DONE)
[regress] passed: N1 eval_fubini_study DIAG, overlap DESTRUCTIVE_SWAP == ADJOINT: max|d| = 5.55e-17 (6 items)
[regress] passed: N1 eval_fubini_study DIAG, overlap SWAP_TEST == ADJOINT: max|d| = 0.00e+00 (6 items)
[regress] passed: N1 eval_fubini_study FULL, overlap DESTRUCTIVE_SWAP == ADJOINT: max|d| = 1.11e-16 (66 items)
[regress] passed: N1 eval_fubini_study FULL, overlap SWAP_TEST == ADJOINT: max|d| = 1.67e-16 (66 items)
[regress] passed: N1 QN-SPSA 40 steps, overlap ADJOINT / DESTRUCTIVE_SWAP / SWAP_TEST: E = -1.520457166770 / -1.520457192006 / -1.520457153354 (1e-6: overlap rounding x 1/(8 eps^2) = 1250 per step)
[regress] passed: N1 sampled BLOCK_DIAG (20000 shots, 8 seeds) vs exact: worst |mean - exact| = 2.47 standard errors
[grad-asan] test_grad: 281 passed, 0 failed
[root] pass
[alg] test_grad: 281 passed, 0 failed
[cmake] 100% tests passed out of 3
[bounds] pass
```
