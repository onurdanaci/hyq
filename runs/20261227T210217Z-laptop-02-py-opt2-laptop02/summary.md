# Run Summary — `20261227T210217Z-laptop-02-py-opt2-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r025c-py-optimizers-benchmarks` · **Commit:** `d9e48c4`
- **Exit Code:** `0` · **Walltime:** `49.059s`
- **Command:** `PATH=/opt/homebrew/bin:$PATH sh ~/hyq_work/r025c_fleet.sh`

## Output Tail (<= 45 lines)

```text
[build] ok (build/libhyq.dylib, cudart linked: 0)
[py] [test_py_bindings rc=0] py_bindings checks: 149, failures: 0
[py] [test_adaptive rc=0] test_adaptive.py: 88 checks, 0 failures (6.61 s)
[py] [test_excited rc=0] test_excited.py: 155 checks, 0 failures (5.63 s)
[py] [test_primitives rc=0] test_primitives.py: 141 checks, 0 failures (0.12 s)
[py] [test_ansatz rc=0] test_ansatz.py: 105 checks, 0 failures (0.06 s)
[py] [test_qaoa rc=0] test_qaoa.py: 59 checks, 0 failures
[py] [test_shadows rc=0] test_shadows.py: 151 checks, 0 failures (3.24 s)
[py] [test_draw rc=0] test_draw.py: 184 checks, 0 failures
[py] [test_cal rc=0] test_cal.py: 67 checks, 0 failures
[py] [test_polemos_py rc=0] 
[py] [test_providers rc=0] test_providers: 629 checks, 0 failures, 1.36 s (python 3.9.6)
[py] [test_gpu rc=0] R021A G6 PY: PASS (12 checks, 0 failures)
[py] [test_optimizers rc=0] test_optimizers.py: 131 checks, 0 failures (4.30 s)
[bounds] All library #include boundaries and domain-word firewalls verified clean.
[links] 1675 files, 3238 links and inputs checked, 1 broken
[shootout] TFIM n = 10, RY-CZ P = 50, budget ~4000 circuits, shots 0, exact E0 = n/a (no numpy), GPU: none (CPU-only build or no device)
[shootout] optimizer                             E circuits       shots     cpu s
[shootout] COBYLA                    -1.051367e+01     4000           0     0.834
[shootout] SPSA (1st order)          -1.050577e+01     4001           0     0.616
[shootout] SPSA2 (2nd order)         -1.046832e+01     4001           0     1.099
[shootout] Powell                    -1.050299e+01     4001           0     0.623
[shootout] Nelder-Mead               -1.051067e+01     4001           0     0.624
[shootout] Rotosolve                 -1.052095e+01     4000           0     0.620
[shootout] PSR + L-BFGS              -1.052319e+01     3939           0     0.609
[shootout] PSR + Adam                -1.011551e+01     3939           0     0.611
[shootout] FD + L-BFGS               -1.052319e+01     3939           0     0.610
[shootout] GradVQE Adam (natural)    -7.935154e+00     2140           0     0.327
[shootout] QN-SPSA                   -1.043658e+01     3997           0     3.977
[shootout] wrote /tmp/r25c_shootout.json
```
