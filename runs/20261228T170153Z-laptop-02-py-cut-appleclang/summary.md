# Run Summary — `20261228T170153Z-laptop-02-py-cut-appleclang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r027b-py-cut-ffsim` · **Commit:** `619c345`
- **Exit Code:** `1` · **Walltime:** `28.604s`
- **Command:** `set -o pipefail; LOGDIR=/tmp sh $HOME/hyq_work/r027b_run.sh $HOME/hyq_work/qiskit_scaluq_c 0`

## Output Tail (<= 45 lines)

```text
host M26FDJ73JND24 Darwin arm64 Python 3.9.6 head 619c345+r027b-v2
[build] build passed
[bounds] pass
[py_bindings] py_bindings checks: 149, failures: 0
[cal] test_cal.py: 67 checks, 0 failures
[qaoa] test_qaoa.py: 59 checks, 0 failures
[shadows]   GPU: CPU-only build or no device -> GPU parity skipped
[shadows] test_shadows.py: 151 checks, 0 failures (3.26 s)
[primitives]   GPU: CPU-only build or no device -> GPU parity skipped
[primitives] test_primitives.py: 141 checks, 0 failures (0.12 s)
[ansatz]   GPU: CPU-only build or no device -> GPU parity skipped
[ansatz] test_ansatz.py: 105 checks, 0 failures (0.06 s)
[excited]   GPU: CPU-only build or no device -> GPU parity skipped
[excited] test_excited.py: 155 checks, 0 failures (5.64 s)
[adaptive]   GPU: CPU-only build or no device -> GPU parity skipped
[adaptive] test_adaptive.py: 88 checks, 0 failures (6.62 s)
[optimizers]   gate_matrix: CPU-only build or no CUDA device -> GPU columns skipped
[optimizers] test_optimizers.py: 153 checks, 0 failures (4.35 s)
[draw]   matplotlib not installed: mpl tier skipped
[draw] test_draw.py: 184 checks, 0 failures
[providers] gate_3 done in 0.84 s (448 checks so far, 0 failures)
[providers] gate_4 done in 0.01 s (459 checks so far, 0 failures)
[providers] gate_5 done in 0.13 s (487 checks so far, 0 failures)
[providers] gate_6 done in 1.28 s (524 checks so far, 0 failures)
[providers] gate_7 done in 0.15 s (629 checks so far, 0 failures)
[providers] test_providers: 629 checks, 0 failures, 2.47 s (python 3.9.6)
[polemos_py] FAILED rc=1
BROKEN: zero banned domain nouns in py/ (['py/hyq/cut_ffsim.py', 'py/tests/test_cut.py'])
polemos py: 90 hold, 1 broken
```
