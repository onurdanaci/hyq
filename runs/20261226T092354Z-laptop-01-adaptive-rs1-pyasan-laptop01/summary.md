# Run Summary — `20261226T092354Z-laptop-01-adaptive-rs1-pyasan-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r023c-alg-qng-adapt` · **Commit:** `69ed62c`
- **Exit Code:** `0` · **Walltime:** `47.592s`
- **Command:** `sh ~/hyq_work/r023c_pyasan.sh`

## Output Tail (<= 45 lines)

```text
asan-instrumented libhyq: /home/odanaci/hyq_work/r023c_asan/build/libhyq.so (Python 3.10.12)
  identity: worst theta_1 |diff| 1.44e-15
  VarQITE: max |E - E_exact| 2.472e-03 (dtau 0.01), 1.234e-03 (0.005)
  ADAPT: exact <= 4 ops; shadow seeds 1-3 pass; readout-inverse run flags 7
test_adaptive.py: 88 checks, 0 failures (15.58 s)
exit=0
```
