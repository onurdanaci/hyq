# Run Summary — `20261225T101113Z-laptop-02-rs1-plain-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r022a-shadows-primitives` · **Commit:** `7ecbc87`
- **Exit Code:** `0` · **Walltime:** `50.175s`
- **Command:** `sh ~/hyq_work/r022a_gates.sh plain`

## Output Tail (<= 45 lines)

```text
Apple clang version 21.0.0 (clang-2100.4.1.1)
Python 3.9.6
All library #include boundaries and domain-word firewalls verified clean.
py_bindings checks: 149, failures: 0
1041 files, 2119 links and inputs checked, 1 broken
links: the only broken link is blueprint.md's absolute /Users/odanaci/.gemini path (Air-only; outside r022a scope)
All library #include boundaries and domain-word firewalls verified clean.
test_shadows: 30277 checks, 0 failures
  NoiselessSim 3Q, 6000 x 3: collect 0.009 s | 63 Paulis max |z| 2.72 rms 0.91 | 2-RDM err 0.0414 -> 0.0351 projected
  U-statistics: Bell purity 0.5012 / 1.0343, S2 1.0000 bits | overlap 0.9228 indep, 0.9161 shared, exact 0.9111
  noisy ourense: SUPEROP_2N ZZ 0.9304 (exact 0.9234) XX 0.8381 (exact 0.9181) mitigated ZZ 1.0012 | fold 3 ZZ 0.9495 (exact 0.9161) | TRAJ ZZ 0.8550
  16Q GHZ, 600 x 8 on NoiselessSim: 2.714 s | Z0Z15 0.8250 | purity(q7) 0.5011 | 4-RDM err 0.776 -> 0.703 projected
  GPU: CPU-only build or no device -> GPU parity skipped
test_shadows.py: 151 checks, 0 failures (3.20 s)
  18 gates: worst |Hadamard - exact| = 5.551e-16, worst adjoint = 5.551e-16
  destructive SWAP COUNTS: 0.17615 vs exact 0.18121 (1.03 sigma)
  18Q Helstrom builder: 643 ops
test_primitives: 234 checks, 0 failures
  18Q Helstrom on NoiselessSim: 5.905e-02 vs 5.905e-02 (|d| 7.0e-15), 0.112 s, 213 ops
  noisy ourense SUPEROP_2N destructive SWAP: exact 0.731868 | parity(exact dist) |d| 0.0e+00 | COUNTS 20k 0.73190 (0.01 sigma) | AVERAGES 20k 0.01 sigma
  GPU: CPU-only build or no device -> GPU parity skipped
test_primitives.py: 141 checks, 0 failures (0.12 s)
test_qaoa: 591 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
test_cal: 517 checks, 0 failures (20.7 s)
test_cal.py: 67 checks, 0 failures
test_draw.py: 184 checks, 0 failures
exit=0
```
