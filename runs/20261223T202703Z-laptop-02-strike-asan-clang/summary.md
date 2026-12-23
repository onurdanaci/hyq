# Run Summary — `20261223T202703Z-laptop-02-strike-asan-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r005-alg-vqls` · **Commit:** `21da162`
- **Exit Code:** `0` · **Walltime:** `19.229s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && export PATH=/opt/homebrew/opt/llvm/bin:$PATH && CC=clang make -C alg test-vqls && CC=clang make -C alg test-vqls-asan`

## Output Tail (<= 45 lines)

```text
  vqls matrix 18 raw 7.103e-09 refined 7.103e-09 control 9.758e-01 / 6.182e-01
  vqls matrix 19 raw 6.554e-08 refined 6.554e-08 control 8.806e-01 / 5.432e-01
  vqls matrix 20 raw 5.163e-08 refined 5.163e-08 control 7.599e-01 / 6.725e-01
  vqls matrix 21 raw 3.850e-09 refined 3.850e-09 control 1.000e+00 / 5.763e-01
  vqls matrix 22 raw 7.192e-09 refined 7.192e-09 control 9.680e-01 / 5.505e-01
  vqls matrix 23 raw 2.924e-07 refined 2.924e-07 control 8.776e-01 / 4.923e-01
  vqls matrix 24 raw 5.571e-07 refined 5.571e-07 control 9.985e-01 / 5.871e-01
  vqls matrix 25 raw 1.861e-07 refined 1.861e-07 control 9.796e-01 / 6.754e-01
  vqls matrix 26 raw 7.909e-09 refined 7.909e-09 control 8.213e-01 / 6.377e-01
  vqls matrix 27 raw 5.950e-07 refined 5.950e-07 control 6.831e-01 / 5.391e-01
  vqls matrix 28 raw 1.411e-08 refined 1.411e-08 control 9.995e-01 / 8.273e-01
  vqls matrix 29 raw 2.581e-07 refined 2.581e-07 control 9.089e-01 / 3.203e-01
  vqls matrix 30 raw 6.023e-09 refined 6.023e-09 control 8.875e-01 / 7.351e-01
  vqls matrix 31 raw 6.277e-08 refined 6.277e-08 control 9.994e-01 / 7.396e-01
  vqls matrix 32 raw 5.882e-09 refined 5.882e-09 control 9.154e-01 / 5.434e-01
  vqls matrix 33 raw 3.368e-09 refined 3.368e-09 control 9.486e-01 / 7.917e-01
  vqls matrix 34 raw 1.154e-07 refined 1.154e-07 control 7.403e-01 / 4.966e-01
  vqls matrix 35 raw 2.938e-08 refined 2.938e-08 control 8.158e-01 / 5.307e-01
  vqls matrix 36 raw 7.037e-07 refined 7.037e-07 control 9.870e-01 / 7.073e-01
  vqls matrix 37 raw 5.575e-09 refined 5.575e-09 control 9.796e-01 / 5.109e-01
  vqls matrix 38 raw 5.781e-09 refined 5.781e-09 control 7.399e-01 / 4.939e-01
  vqls matrix 39 raw 2.654e-10 refined 2.654e-10 control 9.385e-01 / 4.254e-01
  vqls shots=2000 matrix 0: residual purify 2.422e-02 plain 2.683e-02 | dir err purify 1.456e-02 plain 2.029e-02
  vqls shots=2000 matrix 1: residual purify 1.463e-02 plain 2.477e-02 | dir err purify 8.149e-03 plain 1.430e-02
  vqls shots=2000 matrix 2: residual purify 6.128e-03 plain 1.056e-02 | dir err purify 7.158e-03 plain 2.175e-02
  vqls shots=2000 matrix 3: residual purify 1.509e-02 plain 3.101e-02 | dir err purify 1.015e-02 plain 2.017e-02
  vqls shots=2000 matrix 4: residual purify 1.698e-02 plain 2.345e-02 | dir err purify 8.864e-03 plain 1.239e-02
  vqls shots=2000 matrix 5: residual purify 6.601e-03 plain 1.708e-02 | dir err purify 6.747e-03 plain 1.863e-02
  vqls shots=2000 matrix 6: residual purify 9.182e-03 plain 1.796e-02 | dir err purify 1.104e-02 plain 2.173e-02
  vqls shots=2000 matrix 7: residual purify 7.421e-03 plain 1.235e-02 | dir err purify 7.262e-03 plain 2.426e-02
  vqls shots=2000 matrix 8: residual purify 9.685e-03 plain 2.867e-02 | dir err purify 8.538e-03 plain 2.206e-02
  vqls shots=2000 matrix 9: residual purify 5.509e-03 plain 1.468e-02 | dir err purify 5.773e-03 plain 1.580e-02
  vqls shots=2000 matrix 10: residual purify 5.932e-03 plain 1.540e-02 | dir err purify 6.260e-03 plain 1.634e-02
  vqls shots=2000 matrix 11: residual purify 1.246e-02 plain 1.764e-02 | dir err purify 1.111e-02 plain 2.178e-02
  vqls shots=2000 matrix 12: residual purify 1.082e-02 plain 2.306e-02 | dir err purify 5.743e-03 plain 2.461e-02
  vqls shots=2000 matrix 13: residual purify 7.661e-03 plain 1.384e-02 | dir err purify 1.270e-02 plain 1.885e-02
  vqls shots=2000 matrix 14: residual purify 8.976e-03 plain 1.673e-02 | dir err purify 8.360e-03 plain 1.468e-02
  vqls shots=2000 matrix 15: residual purify 1.517e-02 plain 3.834e-02 | dir err purify 1.010e-02 plain 2.817e-02
  vqls shots=2000 matrix 16: residual purify 8.819e-03 plain 1.650e-02 | dir err purify 1.000e-02 plain 1.332e-02
  vqls shots=2000 matrix 17: residual purify 1.258e-02 plain 3.708e-02 | dir err purify 5.661e-03 plain 1.677e-02
  vqls shots=2000 matrix 18: residual purify 2.940e-02 plain 4.060e-02 | dir err purify 2.012e-02 plain 1.696e-02
  vqls shots=2000 matrix 19: residual purify 7.527e-03 plain 2.715e-02 | dir err purify 5.745e-03 plain 2.283e-02
vqls purification gain at 2000 shots/setting (20 trained solves): residual median 1.91x, solution-direction error median 2.29x (purified residual median 9.434e-03)
vqls checks: 4612, failures: 0
R005 KILL GATE: PASS
```
