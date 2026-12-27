# Run Summary — `20261227T204216Z-laptop-01-opt-ext-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r025a-opt-grad-dfree` · **Commit:** `94f34a1`
- **Exit Code:** `0` · **Walltime:** `326.369s`
- **Command:** `sh ~/hyq_work/r025a_l1.sh`

## Output Tail (<= 45 lines)

```text
[opt] test_opt: all checks passed
[opt] test_opt_ext: 64 passed, 0 failed
[asan] test_opt: all checks passed
[asan] test_opt_ext: 64 passed, 0 failed
[ubsan] test_opt: all checks passed
[ubsan] test_opt_ext: 64 passed, 0 failed
[regress] passed: B1 Powell n = 1 (ibig == n - 1, no self-memcpy): x = 3 (done: sweep decrease <= ftol)
[regress] passed: B2 Adam moment overflow: tell -3, best() -1 (no best yet; value not poisoned)
[regress] passed: B2 the retried valid tell then records best = 2
[regress] passed: B3 SGD clip 1.0 of {1.5e308, 1.5e308}: step to x = (0.29289321881345254, 0.29289321881345254), no false grad_tol stop
[regress] passed: B3 Adam clip: tell 0, next ask 1 (ok)
[regress] passed: B3 2-SPSA max_step_norm 1 on a 1e10-sized step: ||theta_1 - theta_0||_2 = 0.99999999999999989
[regress] passed: B4 L-BFGS x0 = 1e20, |g0| = 1048.6: |x - x*| = (0, 0) <= 4 ulp (done: projected gradient <= grad_tol (iters 2, evals 4))
[regress] passed: B4 L-BFGS   f scaled 1e-200, grad_tol 0: max|x - x*| = 0.00e+00 (done: projected gradient <= grad_tol (iters 2, evals 3))
[regress] passed: B4 L-BFGS   f scaled 1e+200, grad_tol 0: max|x - x*| = 0.00e+00 (done: projected gradient <= grad_tol (iters 2, evals 3))
[regress] passed: B4 L-BFGS-B f scaled 1e-200, grad_tol 0: max|x - x*| = 0.00e+00 (done: projected gradient <= grad_tol (iters 2, evals 3))
[regress] passed: B4 L-BFGS-B f scaled 1e+200, grad_tol 0: max|x - x*| = 0.00e+00 (done: projected gradient <= grad_tol (iters 3, evals 4))
[regress] passed: B4 L-BFGS f = -x from 1.79e308: all asked points finite (done: trial point not finite (Trap #48) (iters 0, evals 1))
[regress] passed: B4 Nelder-Mead f = -(x0 + x1)/2 from 1e307: all asked vertices finite (done: reflected vertex overflows)
[regress] passed: M1 FD central h = 1e-170, zero variances (h * h = 0): tell 0 (ok)
[regress] passed: M1 FD forward h = 1e-170, zero variances: tell 0
[regress] passed: M2 Nelder-Mead x0 = {1, 4.94e-324}, default options: constructed
[regress] passed: N1 FD step overflow: ask -3 then -3, same error twice (ask: finite-difference step vanishes or overflows at x)
[regress] passed: N1 FD FORWARD at x = -DBL_MAX (x - h overflows, unused): ask 1, 2 points
[regress] passed: N2 SGD lr 1.5 overshoot, track_value 1: best() = (x 1, f 1), the first told point
[root] pass
[alg] test_grad: 257 passed, 0 failed
[cmake] 100% tests passed out of 3
[bounds] pass
```
