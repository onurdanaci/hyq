# Run Summary — `20261226T094024Z-laptop-01-excited-rs1-pyasan-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r023b-alg-qse-vqd` · **Commit:** `c53d8c1`
- **Exit Code:** `0` · **Walltime:** `53.319s`
- **Command:** `sh ~/hyq_work/r023b_pyasan.sh`

## Output Tail (<= 45 lines)

```text
asan-instrumented libhyq: /home/odanaci/hyq_work/r023b_asan/build/libhyq.so (Python 3.10.12)
  VQD adjoint          worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (1.96 s)
  VQD destructive_swap worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (7.17 s)
  VQD swap_test        worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (4.42 s)
  SSVQE w=[3,2,1] worst err 5.3e-15 over 3 seeds (3.04 s)
test_excited.py: 155 checks, 0 failures (21.44 s)
exit=0
```
