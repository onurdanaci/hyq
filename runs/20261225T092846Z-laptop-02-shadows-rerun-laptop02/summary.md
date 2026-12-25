# Run Summary — `20261225T092846Z-laptop-02-shadows-rerun-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r022a-shadows-primitives` · **Commit:** `5dad2e9`
- **Exit Code:** `0` · **Walltime:** `12.112s`
- **Command:** `set -o pipefail; export PATH=/usr/local/cuda/bin:$PATH; [ $(uname) = Linux ] && export CC=gcc CXX=g++; make -s all && make -s test-shadows test-primitives 2>&1 | grep -E 'checks|noisy ourense|16Q GHZ|GPU:|FAIL|Traceback|Error'`

## Output Tail (<= 45 lines)

```text
test_shadows: 30249 checks, 0 failures
  noisy ourense: SUPEROP_2N ZZ 0.9304 (exact 0.9234) XX 0.8381 (exact 0.9181) mitigated ZZ 1.0012 | fold 3 ZZ 0.9495 (exact 0.9161) | TRAJ ZZ 0.8550
  16Q GHZ, 600 x 8 on NoiselessSim: 2.752 s | Z0Z15 0.8250 | purity(q7) 0.5011 | 4-RDM err 0.776 -> 0.703 projected
  GPU: CPU-only build or no device -> GPU parity skipped
test_shadows.py: 130 checks, 0 failures (3.21 s)
test_primitives: 232 checks, 0 failures
  noisy ourense SUPEROP_2N destructive SWAP: exact 0.731868 | parity(exact dist) |d| 0.0e+00 | COUNTS 20k 0.73190 (0.01 sigma) | AVERAGES 20k 0.01 sigma
  GPU: CPU-only build or no device -> GPU parity skipped
test_primitives.py: 127 checks, 0 failures (0.12 s)
```
