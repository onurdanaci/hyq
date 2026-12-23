# Run Summary — `20261223T203043Z-laptop-01-strike-final-asan-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r005-alg-vqls` · **Commit:** `21da162`
- **Exit Code:** `0` · **Walltime:** `36.57s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && CC=gcc make -C alg test-vqls 2>&1 | grep -E 'vqls (40x|random|refinement|purif|2000)|vqls checks|KILL' && CC=gcc make -C alg test-vqls-asan 2>&1 | grep -E 'vqls checks|KILL|ERROR|runtime error'; exit ${PIPESTATUS[0]}`

## Output Tail (<= 45 lines)

```text
vqls 2000-shot tomography state error (40 random states): purified median 1.642e-02, diagonal+sign median 2.742e-02, gain median 1.68x
vqls 40x 8x8 kappa in [2,10]: raw median 4.599e-08 mean 1.398e-07 | refined(8) median 4.599e-08 mean 1.398e-07 | converged 40/40
vqls random control (max_iters=0): raw median 9.487e-01 (ratio 20627576.8x) | refined median 5.823e-01 (ratio 1.27e+07x)
vqls refinement exercised: max_iters=2 raw median 6.258e-01 -> refined(8) median 7.594e-03 | tol=1e-12 refined(8) median 1.061e-14
vqls purification gain at 2000 shots/setting (20 trained solves): residual median 1.91x, solution-direction error median 2.29x (purified residual median 9.434e-03)
vqls checks: 4774, failures: 0
R005 KILL GATE: PASS
vqls checks: 4774, failures: 0
R005 KILL GATE: PASS
```
