# Run Summary — `20261228T170153Z-laptop-01-py-cut-gcc-gpu-ffsim`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027b-py-cut-ffsim` · **Commit:** `619c345`
- **Exit Code:** `1` · **Walltime:** `92.115s`
- **Command:** `set -o pipefail; LOGDIR=/tmp FFPY=$HOME/hyq_work/ffvenv/bin/python sh $HOME/hyq_work/r027b_run.sh $HOME/hyq_work/qiskit_scaluq_c 1`

## Output Tail (<= 45 lines)

```text
host odanaci-Creator-M16-A11UD Linux x86_64 Python 3.10.12 head 619c345+r027b-v2
[build] build passed
[bounds] pass
[py_bindings] py_bindings checks: 149, failures: 0
[cal] test_cal.py: 67 checks, 0 failures
[qaoa] test_qaoa.py: 59 checks, 0 failures
[shadows] test_shadows.py: 157 checks, 0 failures (13.16 s)
[primitives] test_primitives.py: 146 checks, 0 failures (0.43 s)
[ansatz] test_ansatz.py: 109 checks, 0 failures (0.44 s)
[excited] test_excited.py: 156 checks, 0 failures (10.79 s)
[adaptive] test_adaptive.py: 90 checks, 0 failures (7.42 s)
[optimizers] test_optimizers.py: 169 checks, 0 failures (52.35 s)
[draw]   matplotlib not installed: mpl tier skipped
[draw] test_draw.py: 184 checks, 0 failures
[providers] gate_3 done in 1.42 s (448 checks so far, 0 failures)
[providers] gate_4 done in 0.05 s (459 checks so far, 0 failures)
[providers] gate_5 done in 0.06 s (487 checks so far, 0 failures)
[providers] gate_6 done in 0.13 s (524 checks so far, 0 failures)
[providers] gate_7 done in 0.17 s (629 checks so far, 0 failures)
[providers] test_providers: 629 checks, 0 failures, 2.57 s (python 3.10.12)
[polemos_py] FAILED rc=1
BROKEN: zero banned domain nouns in py/ (['py/hyq/cut_ffsim.py', 'py/tests/test_cut.py'])
polemos py: 90 hold, 1 broken
```
