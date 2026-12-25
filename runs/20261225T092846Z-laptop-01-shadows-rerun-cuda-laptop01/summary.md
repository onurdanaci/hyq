# Run Summary — `20261225T092846Z-laptop-01-shadows-rerun-cuda-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r022a-shadows-primitives` · **Commit:** `5dad2e9`
- **Exit Code:** `0` · **Walltime:** `37.405s`
- **Command:** `set -o pipefail; export PATH=/usr/local/cuda/bin:$PATH; [ $(uname) = Linux ] && export CC=gcc CXX=g++; make -s all && make -s test-shadows test-primitives 2>&1 | grep -E 'checks|noisy ourense|16Q GHZ|GPU:|FAIL|Traceback|Error'`

## Output Tail (<= 45 lines)

```text
test_shadows: 30249 checks, 0 failures
  noisy ourense: SUPEROP_2N ZZ 0.9304 (exact 0.9234) XX 0.8381 (exact 0.9181) mitigated ZZ 1.0012 | fold 3 ZZ 0.9495 (exact 0.9161) | TRAJ ZZ 0.8550
  16Q GHZ, 600 x 8 on NoiselessSim: 10.585 s | Z0Z15 0.8250 | purity(q7) 0.5011 | 4-RDM err 0.776 -> 0.703 projected
  GPU: GpuNoiselessSim (3 methods) + GpuNoisySim (3 methods) shadow counts compared to CPU
test_shadows.py: 136 checks, 0 failures (14.26 s)
test_primitives: 232 checks, 0 failures
  noisy ourense SUPEROP_2N destructive SWAP: exact 0.731868 | parity(exact dist) |d| 0.0e+00 | COUNTS 20k 0.73190 (0.01 sigma) | AVERAGES 20k 0.01 sigma
  GPU: exact worst |d| 3.24e-16; shot results bitwise identical
test_primitives.py: 132 checks, 0 failures (0.44 s)
```
