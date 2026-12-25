# Run Summary — `20261225T102548Z-local-rs1-ubsan-air`

- **Target:** `local` (`localhost`)
- **Round:** `r022a-shadows-primitives` · **Commit:** `39b026d`
- **Exit Code:** `0` · **Walltime:** `4.721s`
- **Command:** `set -o pipefail; cd /private/tmp/claude-501/s/305095304063/scratchpad/rs1_air && make -s -C alg test-shadows-ubsan test-primitives-ubsan 2>&1 | grep -E 'checks|18 gates|destructive|Helstrom|runtime error|FAIL'`

## Output Tail (<= 45 lines)

```text
test_shadows: 30277 checks, 0 failures
  18 gates: worst |Hadamard - exact| = 5.551e-16, worst adjoint = 5.551e-16
  destructive SWAP COUNTS: 0.17615 vs exact 0.18121 (1.03 sigma)
  18Q Helstrom builder: 643 ops
test_primitives: 234 checks, 0 failures
```
