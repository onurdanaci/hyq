# Run Summary — `20261227T231529Z-laptop-01-py-opt3-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r025c-py-optimizers-benchmarks` · **Commit:** `fd54587`
- **Exit Code:** `0` · **Walltime:** `183.327s`
- **Command:** `sh ~/hyq_work/r025c_fleet.sh`

## Output Tail (<= 45 lines)

```text
[py] [test_primitives rc=0] test_primitives.py: 146 checks, 0 failures (0.44 s)
[py] [test_ansatz rc=0] test_ansatz.py: 109 checks, 0 failures (0.45 s)
[py] [test_qaoa rc=0] test_qaoa.py: 59 checks, 0 failures
[py] [test_shadows rc=0] test_shadows.py: 157 checks, 0 failures (13.93 s)
[py] [test_draw rc=0] test_draw.py: 184 checks, 0 failures
[py] [test_cal rc=0] test_cal.py: 67 checks, 0 failures
[py] [test_polemos_py rc=0] 
[py] [test_providers rc=0] test_providers: 629 checks, 0 failures, 2.58 s (python 3.10.12)
[py] [test_gpu rc=0] R021A G6 PY: PASS (83 checks, 0 failures)
[py] [test_optimizers rc=0] test_optimizers.py: 169 checks, 0 failures (53.32 s)
[bounds] All library #include boundaries and domain-word firewalls verified clean.
[links] 1725 files, 3281 links and inputs checked, 1 broken
[gpu] utilization before the shootout: 0%
[shootout] TFIM n = 10, RY-CZ P = 50, budget <= 4000 circuits per arm, shots 0 (1 circuit(s) per energy), exact E0 = -10.5458443704, GPU: NVIDIA GeForce RTX 3050 Ti Laptop GPU
[shootout] E(x0) untrained start         1.862989e+01   (reference: the shared start x0, not a contender)
[shootout] optimizer                           E - E0  units circuits       shots     2Q gates     cpu s       gpu s   |dE| g/c   flags (qpu_equivalent)
[shootout] random control (untrained)    5.556195e+00   3999     3999           0        79980     2.168       1.452   4.44e-15   EXACT|NOISELESS (no)
[shootout] COBYLA                        3.129917e-02   3999     3999           0        79980     2.418       1.902   1.88e-03   EXACT|NOISELESS (no)
[shootout] SPSA (1st order)              4.007530e-02   3999     3999           0        79980     1.967       1.463   7.11e-15   EXACT|NOISELESS (no)
[shootout] SPSA2 (2nd order)             8.754368e-02   3999     3997           0        79940     3.361       2.969   9.18e-01   EXACT|NOISELESS (no)
[shootout] Powell                        4.285546e-02   3999     4000           0        80000     1.955       1.477   2.54e-09   EXACT|NOISELESS (no)
[shootout] Nelder-Mead                   3.517424e-02   3999     4000           0        80000     1.975       1.483   1.78e-15   EXACT|NOISELESS (no)
[shootout] Rotosolve                     2.489254e-02   3999     4000           0        80000     1.951       1.451   7.11e-15   EXACT|NOISELESS (no)
[shootout] PSR + L-BFGS                  2.265061e-02     39     3939           0        78780     1.918       1.453   9.24e-14   EXACT|NOISELESS (no)
[shootout] PSR + Adam                    4.303375e-01     39     3939           0        78780     1.922       1.428   7.11e-15   EXACT|NOISELESS (no)
[shootout] FD + L-BFGS                   2.265060e-02     39     3939           0        78780     1.976       1.414   1.50e-08   EXACT|NOISELESS (no)
[shootout] GradVQE Adam (natural)        4.817311e-01     37     3959           0        77182     1.910       1.555   1.07e-14   EXACT|NOISELESS (no)
[shootout] QN-SPSA                       5.562611e-01    666     3997           0       133220    11.742       9.027   5.07e-01   EXACT|NOISELESS (no)
[shootout] wrote /tmp/r25c_shootout.json
[shootout-256] TFIM n = 6, RY-CZ P = 30, budget <= 600 circuits per arm, shots 256 (2 circuit(s) per energy), exact E0 = -6.0776390824, GPU: NVIDIA GeForce RTX 3050 Ti Laptop GPU
[shootout-256] E(x0) untrained start         8.787795e+00   (reference: the shared start x0, not a contender)
[shootout-256] optimizer                           E - E0  units circuits       shots     2Q gates     cpu s       gpu s   |dE| g/c   flags (qpu_equivalent)
[shootout-256] random control (untrained)    3.112795e+00    299      598      153088         7176     0.033       0.107   0.00e+00   NOISELESS (yes)
[shootout-256] COBYLA                        2.984670e+00    299      600      153600         7200     0.029       0.103   0.00e+00   NOISELESS (yes)
[shootout-256] SPSA (1st order)              4.948266e-01    299      598      153088         7176     0.021       0.104   0.00e+00   NOISELESS (yes)
[shootout-256] SPSA2 (2nd order)             3.493264e+00    299      594      152064         7128     0.045       0.122   0.00e+00   NOISELESS (yes)
[shootout-256] Powell                        3.659203e-01    299      600      153600         7200     0.021       0.094   0.00e+00   NOISELESS (yes)
[shootout-256] Nelder-Mead                   2.372170e+00    299      600      153600         7200     0.022       0.096   0.00e+00   NOISELESS (yes)
[shootout-256] Rotosolve                     3.221703e-01    299      596      152576         7152     0.022       0.103   0.00e+00   NOISELESS (yes)
[shootout-256] PSR + L-BFGS                  1.412795e+00      4      488      124928         5856     0.018       0.081   0.00e+00   NOISELESS (yes)
[shootout-256] PSR + Adam                    4.125295e+00      4      488      124928         5856     0.018       0.079   0.00e+00   NOISELESS (yes)
[shootout-256] FD + L-BFGS                   8.946389e+00      4      490      125440         5880     0.017       0.075   0.00e+00   NOISELESS (yes)
[shootout-256] GradVQE Adam (natural)        4.151858e+00      4      512      131072         6008     0.019       0.084   0.00e+00   NOISELESS (yes)
[shootout-256] QN-SPSA                       2.795608e+00     74      594      152064        10680     0.053       0.113   0.00e+00   NOISELESS (yes)
[shootout-256] wrote /tmp/r25c_shootout_shots.json
```
