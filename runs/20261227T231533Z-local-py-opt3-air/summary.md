# Run Summary — `20261227T231533Z-local-py-opt3-air`

- **Target:** `local` (`localhost`)
- **Round:** `r025c-py-optimizers-benchmarks` · **Commit:** `fd54587`
- **Exit Code:** `0` · **Walltime:** `58.289s`
- **Command:** `sh /private/tmp/claude-501/s/305095304063/scratchpad/r025c_fleet.sh /Users/odanaci/Dropbox/SURF/qiskit_scaluq_c /private/tmp/claude-501/s/305095304063/scratchpad/pyall.sh`

## Output Tail (<= 45 lines)

```text
[py] [test_excited rc=0] test_excited.py: 155 checks, 0 failures (7.01 s)
[py] [test_primitives rc=0] test_primitives.py: 141 checks, 0 failures (0.22 s)
[py] [test_ansatz rc=0] test_ansatz.py: 105 checks, 0 failures (0.10 s)
[py] [test_qaoa rc=0] test_qaoa.py: 59 checks, 0 failures
[py] [test_shadows rc=0] test_shadows.py: 151 checks, 0 failures (5.91 s)
[py] [test_draw rc=0] test_draw.py: 186 checks, 0 failures
[py] [test_cal rc=0] test_cal.py: 67 checks, 0 failures
[py] [test_polemos_py rc=0] 
[py] [test_providers rc=0] test_providers: 627 checks, 0 failures, 2.03 s (python 3.12.0)
[py] [test_gpu rc=0] R021A G6 PY: PASS (12 checks, 0 failures)
[py] [test_optimizers rc=0] test_optimizers.py: 153 checks, 0 failures (10.11 s)
[bounds] All library #include boundaries and domain-word firewalls verified clean.
[links] 1725 files, 3281 links and inputs checked, 0 broken
[shootout] TFIM n = 10, RY-CZ P = 50, budget <= 4000 circuits per arm, shots 0 (1 circuit(s) per energy), exact E0 = -10.5458443704, GPU: none (CPU-only build or no device)
[shootout] E(x0) untrained start         1.862989e+01   (reference: the shared start x0, not a contender)
[shootout] optimizer                           E - E0  units circuits       shots     2Q gates     cpu s   flags (qpu_equivalent)
[shootout] random control (untrained)    5.556195e+00   3999     3999           0        79980     1.227   EXACT|NOISELESS (no)
[shootout] COBYLA                        2.866581e-02   3999     3999           0        79980     1.326   EXACT|NOISELESS (no)
[shootout] SPSA (1st order)              4.007530e-02   3999     3999           0        79980     1.153   EXACT|NOISELESS (no)
[shootout] SPSA2 (2nd order)             7.576497e-02   3999     3997           0        79940     1.761   EXACT|NOISELESS (no)
[shootout] Powell                        4.285544e-02   3999     4000           0        80000     1.151   EXACT|NOISELESS (no)
[shootout] Nelder-Mead                   3.517424e-02   3999     4000           0        80000     1.156   EXACT|NOISELESS (no)
[shootout] Rotosolve                     2.489254e-02   3999     4000           0        80000     1.150   EXACT|NOISELESS (no)
[shootout] PSR + L-BFGS                  2.265061e-02     39     3939           0        78780     1.167   EXACT|NOISELESS (no)
[shootout] PSR + Adam                    4.303375e-01     39     3939           0        78780     1.136   EXACT|NOISELESS (no)
[shootout] FD + L-BFGS                   2.265060e-02     39     3939           0        78780     1.136   EXACT|NOISELESS (no)
[shootout] GradVQE Adam (natural)        4.817311e-01     37     3959           0        77182     1.121   EXACT|NOISELESS (no)
[shootout] QN-SPSA                       4.364808e-01    666     3997           0       133220     5.815   EXACT|NOISELESS (no)
[shootout] wrote /tmp/r25c_shootout.json
[shootout-256] TFIM n = 6, RY-CZ P = 30, budget <= 600 circuits per arm, shots 256 (2 circuit(s) per energy), exact E0 = -6.0776390824, GPU: none (CPU-only build or no device)
[shootout-256] E(x0) untrained start         8.787795e+00   (reference: the shared start x0, not a contender)
[shootout-256] optimizer                           E - E0  units circuits       shots     2Q gates     cpu s   flags (qpu_equivalent)
[shootout-256] random control (untrained)    3.112795e+00    299      598      153088         7176     0.023   NOISELESS (yes)
[shootout-256] COBYLA                        3.017483e+00    299      600      153600         7200     0.034   NOISELESS (yes)
[shootout-256] SPSA (1st order)              4.948266e-01    299      598      153088         7176     0.017   NOISELESS (yes)
[shootout-256] SPSA2 (2nd order)             3.493264e+00    299      594      152064         7128     0.030   NOISELESS (yes)
[shootout-256] Powell                        2.213891e-01    299      600      153600         7200     0.017   NOISELESS (yes)
[shootout-256] Nelder-Mead                   2.317483e+00    299      600      153600         7200     0.018   NOISELESS (yes)
[shootout-256] Rotosolve                     3.221703e-01    299      596      152576         7152     0.018   NOISELESS (yes)
[shootout-256] PSR + L-BFGS                  1.412795e+00      4      488      124928         5856     0.015   NOISELESS (yes)
[shootout-256] PSR + Adam                    4.125295e+00      4      488      124928         5856     0.015   NOISELESS (yes)
[shootout-256] FD + L-BFGS                   8.946389e+00      4      490      125440         5880     0.014   NOISELESS (yes)
[shootout-256] GradVQE Adam (natural)        4.151858e+00      4      512      131072         6008     0.016   NOISELESS (yes)
[shootout-256] QN-SPSA                       2.795608e+00     74      594      152064        10680     0.033   NOISELESS (yes)
[shootout-256] wrote /tmp/r25c_shootout_shots.json
```
