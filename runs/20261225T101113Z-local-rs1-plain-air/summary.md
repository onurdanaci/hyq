# Run Summary — `20261225T101113Z-local-rs1-plain-air`

- **Target:** `local` (`localhost`)
- **Round:** `r022a-shadows-primitives` · **Commit:** `7ecbc87`
- **Exit Code:** `0` · **Walltime:** `36.606s`
- **Command:** `set -o pipefail; cd /private/tmp/claude-501/s/305095304063/scratchpad/rs1_air && TMPDIR=/private/tmp/claude-501/s/305095304063/scratchpad/rs1_air_tmp sh /private/tmp/claude-501/s/305095304063/scratchpad/r022a_gates_local.sh plain`

## Output Tail (<= 45 lines)

```text
Apple clang version 15.0.0 (clang-1500.3.9.4)
Python 3.12.0
All library #include boundaries and domain-word firewalls verified clean.
py_bindings checks: 149, failures: 0
1041 files, 2119 links and inputs checked, 0 broken
All library #include boundaries and domain-word firewalls verified clean.
test_shadows: 30277 checks, 0 failures
  NoiselessSim 3Q, 6000 x 3: collect 0.013 s | 63 Paulis max |z| 2.72 rms 0.91 | 2-RDM err 0.0414 -> 0.0351 projected
  U-statistics: Bell purity 0.5012 / 1.0343, S2 1.0000 bits | overlap 0.9228 indep, 0.9161 shared, exact 0.9111
  noisy ourense: SUPEROP_2N ZZ 0.9304 (exact 0.9234) XX 0.8381 (exact 0.9181) mitigated ZZ 1.0012 | fold 3 ZZ 0.9495 (exact 0.9161) | TRAJ ZZ 0.8550
  16Q GHZ, 600 x 8 on NoiselessSim: 5.021 s | Z0Z15 0.8250 | purity(q7) 0.5011 | 4-RDM err 0.776 -> 0.703 projected
  GPU: CPU-only build or no device -> GPU parity skipped
test_shadows.py: 151 checks, 0 failures (5.83 s)
  18 gates: worst |Hadamard - exact| = 5.551e-16, worst adjoint = 5.551e-16
  destructive SWAP COUNTS: 0.17615 vs exact 0.18121 (1.03 sigma)
  18Q Helstrom builder: 643 ops
test_primitives: 234 checks, 0 failures
  18Q Helstrom on NoiselessSim: 5.905e-02 vs 5.905e-02 (|d| 7.0e-15), 0.207 s, 213 ops
  noisy ourense SUPEROP_2N destructive SWAP: exact 0.731868 | parity(exact dist) |d| 0.0e+00 | COUNTS 20k 0.73190 (0.01 sigma) | AVERAGES 20k 0.01 sigma
  GPU: CPU-only build or no device -> GPU parity skipped
test_primitives.py: 141 checks, 0 failures (0.22 s)
test_qaoa: 591 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
test_cal: 517 checks, 0 failures (8.9 s)
test_cal.py: 67 checks, 0 failures
test_draw.py: 186 checks, 0 failures
exit=0
```
