# Run Summary — `20261228T170156Z-local-py-cut-air-ffsim`

- **Target:** `local` (`localhost`)
- **Round:** `r027b-py-cut-ffsim` · **Commit:** `619c345`
- **Exit Code:** `1` · **Walltime:** `38.226s`
- **Command:** `set -o pipefail; LOGDIR=/private/tmp/claude-501/s/305095304063/scratchpad FFPY=/private/tmp/claude-501/s/305095304063/scratchpad/ffvenv/bin/python sh /private/tmp/claude-501/s/305095304063/scratchpad/r027b_run.sh /Users/odanaci/Dropbox/SURF/qiskit_scaluq_c 0`

## Output Tail (<= 45 lines)

```text
host Onurs-MacBook-Air.local Darwin arm64 Python 3.12.0 head 
[build] build passed
[bounds] pass
[py_bindings] py_bindings checks: 149, failures: 0
[cal] test_cal.py: 67 checks, 0 failures
[qaoa] test_qaoa.py: 59 checks, 0 failures
[shadows]   GPU: CPU-only build or no device -> GPU parity skipped
[shadows] test_shadows.py: 151 checks, 0 failures (5.93 s)
[primitives]   GPU: CPU-only build or no device -> GPU parity skipped
[primitives] test_primitives.py: 141 checks, 0 failures (0.22 s)
[ansatz]   GPU: CPU-only build or no device -> GPU parity skipped
[ansatz] test_ansatz.py: 105 checks, 0 failures (0.10 s)
[excited]   GPU: CPU-only build or no device -> GPU parity skipped
[excited] test_excited.py: 155 checks, 0 failures (7.37 s)
[adaptive]   GPU: CPU-only build or no device -> GPU parity skipped
[adaptive] test_adaptive.py: 88 checks, 0 failures (8.73 s)
[optimizers]   gate_matrix: CPU-only build or no CUDA device -> GPU columns skipped
[optimizers] test_optimizers.py: 153 checks, 0 failures (10.17 s)
[draw] test_draw.py: 186 checks, 0 failures
[providers] gate_3 done in 0.90 s (448 checks so far, 0 failures)
[providers] gate_4 done in 0.01 s (459 checks so far, 0 failures)
[providers] gate_5 done in 0.06 s (487 checks so far, 0 failures)
[providers] gate_6 done in 1.13 s (522 checks so far, 0 failures)
[providers] gate_7 done in 0.10 s (627 checks so far, 0 failures)
[providers] test_providers: 627 checks, 0 failures, 2.25 s (python 3.12.0)
[polemos_py] FAILED rc=1
BROKEN: zero banned domain nouns in py/ (['py/hyq/cut_ffsim.py', 'py/tests/test_cut.py'])
polemos py: 90 hold, 1 broken
```
