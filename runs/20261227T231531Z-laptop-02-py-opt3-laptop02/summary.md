# Run Summary — `20261227T231531Z-laptop-02-py-opt3-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r025c-py-optimizers-benchmarks` · **Commit:** `fd54587`
- **Exit Code:** `0` · **Walltime:** `48.964s`
- **Command:** `PATH=/opt/homebrew/bin:$PATH sh ~/hyq_work/r025c_fleet.sh`

## Output Tail (<= 45 lines)

```text
[py] [test_excited rc=0] test_excited.py: 155 checks, 0 failures (5.63 s)
[py] [test_primitives rc=0] test_primitives.py: 141 checks, 0 failures (0.12 s)
[py] [test_ansatz rc=0] test_ansatz.py: 105 checks, 0 failures (0.06 s)
[py] [test_qaoa rc=0] test_qaoa.py: 59 checks, 0 failures
[py] [test_shadows rc=0] test_shadows.py: 151 checks, 0 failures (3.31 s)
[py] [test_draw rc=0] test_draw.py: 184 checks, 0 failures
[py] [test_cal rc=0] test_cal.py: 67 checks, 0 failures
[py] [test_polemos_py rc=0] 
[py] [test_providers rc=0] test_providers: 629 checks, 0 failures, 1.36 s (python 3.9.6)
[py] [test_gpu rc=0] R021A G6 PY: PASS (12 checks, 0 failures)
[py] [test_optimizers rc=0] test_optimizers.py: 153 checks, 0 failures (4.33 s)
[bounds] All library #include boundaries and domain-word firewalls verified clean.
[links] 1725 files, 3281 links and inputs checked, 1 broken
[shootout] TFIM n = 10, RY-CZ P = 50, budget <= 4000 circuits per arm, shots 0 (1 circuit(s) per energy), exact E0 = n/a (no numpy), GPU: none (CPU-only build or no device)
[shootout] E(x0) untrained start         8.084050e+00   (reference: the shared start x0, not a contender)
[shootout] optimizer                                E  units circuits       shots     2Q gates     cpu s   flags (qpu_equivalent)
[shootout] random control (untrained)   -4.989649e+00   3999     3999           0        79980     0.640   EXACT|NOISELESS (no)
[shootout] COBYLA                       -1.051367e+01   3999     3999           0        79980     0.832   EXACT|NOISELESS (no)
[shootout] SPSA (1st order)             -1.050577e+01   3999     3999           0        79980     0.633   EXACT|NOISELESS (no)
[shootout] SPSA2 (2nd order)            -1.046857e+01   3999     3997           0        79940     1.139   EXACT|NOISELESS (no)
[shootout] Powell                       -1.050299e+01   3999     4000           0        80000     0.633   EXACT|NOISELESS (no)
[shootout] Nelder-Mead                  -1.051067e+01   3999     4000           0        80000     0.638   EXACT|NOISELESS (no)
[shootout] Rotosolve                    -1.052095e+01   3999     4000           0        80000     0.633   EXACT|NOISELESS (no)
[shootout] PSR + L-BFGS                 -1.052319e+01     39     3939           0        78780     0.623   EXACT|NOISELESS (no)
[shootout] PSR + Adam                   -1.011551e+01     39     3939           0        78780     0.623   EXACT|NOISELESS (no)
[shootout] FD + L-BFGS                  -1.052319e+01     39     3939           0        78780     0.623   EXACT|NOISELESS (no)
[shootout] GradVQE Adam (natural)       -1.006411e+01     37     3959           0        77182     0.619   EXACT|NOISELESS (no)
[shootout] QN-SPSA                      -1.043658e+01    666     3997           0       133220     4.016   EXACT|NOISELESS (no)
[shootout] wrote /tmp/r25c_shootout.json
[shootout-256] TFIM n = 6, RY-CZ P = 30, budget <= 600 circuits per arm, shots 256 (2 circuit(s) per energy), exact E0 = n/a (no numpy), GPU: none (CPU-only build or no device)
[shootout-256] E(x0) untrained start         2.710156e+00   (reference: the shared start x0, not a contender)
[shootout-256] optimizer                                E  units circuits       shots     2Q gates     cpu s   flags (qpu_equivalent)
[shootout-256] random control (untrained)   -2.964844e+00    299      598      153088         7176     0.013   NOISELESS (yes)
[shootout-256] COBYLA                       -3.095312e+00    299      600      153600         7200     0.014   NOISELESS (yes)
[shootout-256] SPSA (1st order)             -5.582813e+00    299      598      153088         7176     0.011   NOISELESS (yes)
[shootout-256] SPSA2 (2nd order)            -2.584375e+00    299      594      152064         7128     0.019   NOISELESS (yes)
[shootout-256] Powell                       -5.856250e+00    299      600      153600         7200     0.010   NOISELESS (yes)
[shootout-256] Nelder-Mead                  -3.760156e+00    299      600      153600         7200     0.011   NOISELESS (yes)
[shootout-256] Rotosolve                    -5.755469e+00    299      596      152576         7152     0.011   NOISELESS (yes)
[shootout-256] PSR + L-BFGS                 -4.664844e+00      4      488      124928         5856     0.009   NOISELESS (yes)
[shootout-256] PSR + Adam                   -1.952344e+00      4      488      124928         5856     0.009   NOISELESS (yes)
[shootout-256] FD + L-BFGS                   2.868750e+00      4      490      125440         5880     0.008   NOISELESS (yes)
[shootout-256] GradVQE Adam (natural)       -1.925781e+00      4      512      131072         6008     0.010   NOISELESS (yes)
[shootout-256] QN-SPSA                      -3.282031e+00     74      594      152064        10680     0.023   NOISELESS (yes)
[shootout-256] wrote /tmp/r25c_shootout_shots.json
```
