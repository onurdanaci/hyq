# Run Summary — `20261227T210215Z-laptop-01-py-opt2-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r025c-py-optimizers-benchmarks` · **Commit:** `48f7173`
- **Exit Code:** `0` · **Walltime:** `175.251s`
- **Command:** `sh ~/hyq_work/r025c_fleet.sh`

## Output Tail (<= 45 lines)

```text
[build] ok (build/libhyq.so, cudart linked: 1)
[py] [test_py_bindings rc=0] py_bindings checks: 149, failures: 0
[py] [test_adaptive rc=0] test_adaptive.py: 90 checks, 0 failures (8.40 s)
[py] [test_excited rc=0] test_excited.py: 156 checks, 0 failures (10.95 s)
[py] [test_primitives rc=0] test_primitives.py: 146 checks, 0 failures (0.43 s)
[py] [test_ansatz rc=0] test_ansatz.py: 109 checks, 0 failures (0.45 s)
[py] [test_qaoa rc=0] test_qaoa.py: 59 checks, 0 failures
[py] [test_shadows rc=0] test_shadows.py: 157 checks, 0 failures (13.47 s)
[py] [test_draw rc=0] test_draw.py: 184 checks, 0 failures
[py] [test_cal rc=0] test_cal.py: 67 checks, 0 failures
[py] [test_polemos_py rc=0] 
[py] [test_providers rc=0] test_providers: 629 checks, 0 failures, 2.56 s (python 3.10.12)
[py] [test_gpu rc=0] R021A G6 PY: PASS (83 checks, 0 failures)
[py] [test_optimizers rc=0] test_optimizers.py: 147 checks, 0 failures (52.98 s)
[bounds] All library #include boundaries and domain-word firewalls verified clean.
[links] 2573 files, 3238 links and inputs checked, 1 broken
[gpu] utilization before the shootout: 0%
[shootout] TFIM n = 10, RY-CZ P = 50, budget ~4000 circuits, shots 0, exact E0 = -10.5458443704, GPU: NVIDIA GeForce RTX 3050 Ti Laptop GPU
[shootout] optimizer                        E - E0 circuits       shots     cpu s       gpu s   |dE| g/c
[shootout] COBYLA                     3.129887e-02     4000           0     2.413       1.908   1.88e-03
[shootout] SPSA (1st order)           4.007089e-02     4001           0     1.953       1.475   0.00e+00
[shootout] SPSA2 (2nd order)          8.747302e-02     4001           0     3.366       2.994   9.18e-01
[shootout] Powell                     4.285546e-02     4001           0     1.949       1.476   2.54e-09
[shootout] Nelder-Mead                3.517424e-02     4001           0     1.969       1.484   1.78e-15
[shootout] Rotosolve                  2.489254e-02     4000           0     1.968       1.458   7.11e-15
[shootout] PSR + L-BFGS               2.265061e-02     3939           0     1.925       1.433   9.24e-14
[shootout] PSR + Adam                 4.303375e-01     3939           0     1.923       1.440   7.11e-15
[shootout] FD + L-BFGS                2.265060e-02     3939           0     1.926       1.449   1.50e-08
[shootout] GradVQE Adam (natural)     2.610690e+00     2140           0     1.031       0.801   8.88e-16
[shootout] QN-SPSA                    5.562611e-01     3997           0    11.478       9.055   5.07e-01
[shootout] wrote /tmp/r25c_shootout.json
```
