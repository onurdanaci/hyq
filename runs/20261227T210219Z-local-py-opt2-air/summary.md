# Run Summary — `20261227T210219Z-local-py-opt2-air`

- **Target:** `local` (`localhost`)
- **Round:** `r025c-py-optimizers-benchmarks` · **Commit:** `d9e48c4`
- **Exit Code:** `0` · **Walltime:** `58.642s`
- **Command:** `sh /private/tmp/claude-501/s/305095304063/scratchpad/r025c_fleet.sh /Users/odanaci/Dropbox/SURF/qiskit_scaluq_c /private/tmp/claude-501/s/305095304063/scratchpad/pyall.sh`

## Output Tail (<= 45 lines)

```text
[build] ok (build/libhyq.dylib, cudart linked: 0)
[py] [test_py_bindings rc=0] py_bindings checks: 149, failures: 0
[py] [test_adaptive rc=0] test_adaptive.py: 88 checks, 0 failures (8.55 s)
[py] [test_excited rc=0] test_excited.py: 155 checks, 0 failures (7.01 s)
[py] [test_primitives rc=0] test_primitives.py: 141 checks, 0 failures (0.22 s)
[py] [test_ansatz rc=0] test_ansatz.py: 105 checks, 0 failures (0.10 s)
[py] [test_qaoa rc=0] test_qaoa.py: 59 checks, 0 failures
[py] [test_shadows rc=0] test_shadows.py: 151 checks, 0 failures (6.01 s)
[py] [test_draw rc=0] test_draw.py: 186 checks, 0 failures
[py] [test_cal rc=0] test_cal.py: 67 checks, 0 failures
[py] [test_polemos_py rc=0] 
[py] [test_providers rc=0] test_providers: 627 checks, 0 failures, 2.05 s (python 3.12.0)
[py] [test_gpu rc=0] R021A G6 PY: PASS (12 checks, 0 failures)
[py] [test_optimizers rc=0] test_optimizers.py: 131 checks, 0 failures (10.21 s)
[bounds] All library #include boundaries and domain-word firewalls verified clean.
[links] 1675 files, 3241 links and inputs checked, 3 broken
[shootout] TFIM n = 10, RY-CZ P = 50, budget ~4000 circuits, shots 0, exact E0 = -10.5458443704, GPU: none (CPU-only build or no device)
[shootout] optimizer                        E - E0 circuits       shots     cpu s
[shootout] COBYLA                     2.866581e-02     4001           0     1.487
[shootout] SPSA (1st order)           4.007089e-02     4001           0     1.218
[shootout] SPSA2 (2nd order)          7.540448e-02     4001           0     1.822
[shootout] Powell                     4.285544e-02     4001           0     1.178
[shootout] Nelder-Mead                3.517424e-02     4001           0     1.201
[shootout] Rotosolve                  2.489254e-02     4000           0     1.211
[shootout] PSR + L-BFGS               2.265061e-02     3939           0     1.209
[shootout] PSR + Adam                 4.303375e-01     3939           0     1.204
[shootout] FD + L-BFGS                2.265060e-02     3939           0     1.174
[shootout] GradVQE Adam (natural)     2.610690e+00     2140           0     0.630
[shootout] QN-SPSA                    4.364808e-01     3997           0     6.071
[shootout] wrote /tmp/r25c_shootout.json
```
