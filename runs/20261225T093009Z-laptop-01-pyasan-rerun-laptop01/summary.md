# Run Summary — `20261225T093009Z-laptop-01-pyasan-rerun-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r022a-shadows-primitives` · **Commit:** `5bc4b1c`
- **Exit Code:** `0` · **Walltime:** `62.152s`
- **Command:** `sh ~/hyq_work/r022a_pyasan.sh`

## Output Tail (<= 45 lines)

```text
asan-instrumented libhyq: /home/odanaci/hyq_work/r022a_asan/build/libhyq.so (Python 3.10.12)
  noisy ourense: SUPEROP_2N ZZ 0.9304 (exact 0.9234) XX 0.8381 (exact 0.9181) mitigated ZZ 1.0012 | fold 3 ZZ 0.9495 (exact 0.9161) | TRAJ ZZ 0.8550
test_shadows.py: 130 checks, 0 failures (31.93 s)
  18Q Helstrom on NoiselessSim: 5.905e-02 vs 5.905e-02 (|d| 7.0e-15), 1.046 s, 213 ops
  noisy ourense SUPEROP_2N destructive SWAP: exact 0.731868 | parity(exact dist) |d| 0.0e+00 | COUNTS 20k 0.73190 (0.01 sigma) | AVERAGES 20k 0.01 sigma
test_primitives.py: 127 checks, 0 failures (1.11 s)
py_bindings checks: 149, failures: 0
exit=0
```
