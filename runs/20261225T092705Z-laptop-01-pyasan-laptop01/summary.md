# Run Summary — `20261225T092705Z-laptop-01-pyasan-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r022a-shadows-primitives` · **Commit:** `1668cc2`
- **Exit Code:** `0` · **Walltime:** `61.612s`
- **Command:** `sh ~/hyq_work/r022a_pyasan.sh`

## Output Tail (<= 45 lines)

```text
asan-instrumented libhyq: /home/odanaci/hyq_work/r022a_asan/build/libhyq.so (Python 3.10.12)
  noisy ourense: SUPEROP_2N ZZ 0.9304 (exact 0.9234) XX 0.8381 (exact 0.9181) mitigated ZZ 1.0012 | TRAJ ZZ 0.8550
test_shadows.py: 127 checks, 0 failures (31.26 s)
  18Q Helstrom on NoiselessSim: 5.905e-02 vs 5.905e-02 (|d| 7.0e-15), 0.984 s, 213 ops
  noisy ourense SUPEROP_2N destructive SWAP: exact 0.731868 | parity(exact dist) |d| 0.0e+00 | COUNTS 20k 0.73190 (0.01 sigma) | AVERAGES 20k 0.01 sigma
test_primitives.py: 127 checks, 0 failures (1.02 s)
py_bindings checks: 149, failures: 0
exit=0
```
