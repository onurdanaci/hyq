# Run Summary — `20261225T151727Z-local-rs1-plain-air`

- **Target:** `local` (`localhost`)
- **Round:** `r022b-ansatz-kernel-library` · **Commit:** `509bccd`
- **Exit Code:** `0` · **Walltime:** `40.265s`
- **Command:** `set -o pipefail; cd /private/tmp/claude-501/s/305095304063/scratchpad/r022b_air && TMPDIR=/private/tmp/claude-501/s/305095304063/scratchpad/r022b_air_tmp sh /private/tmp/claude-501/s/305095304063/scratchpad/r022b_gates.sh plain`

## Output Tail (<= 45 lines)

```text
Apple clang version 15.0.0 (clang-1500.3.9.4)
Python 3.12.0
All library #include boundaries and domain-word firewalls verified clean.
py_bindings checks: 149, failures: 0
1125 files, 2210 links and inputs checked, 0 broken
All library #include boundaries and domain-word firewalls verified clean.
test_ansatz: 1201 checks, 0 failures
  GPU: CPU-only build or no device -> GPU parity skipped
test_ansatz.py: 105 checks, 0 failures (0.10 s)
test_shadows: 30277 checks, 0 failures
  GPU: CPU-only build or no device -> GPU parity skipped
test_shadows.py: 151 checks, 0 failures (5.84 s)
test_primitives: 234 checks, 0 failures
  GPU: CPU-only build or no device -> GPU parity skipped
test_primitives.py: 141 checks, 0 failures (0.22 s)
qkernel checks: 213, failures: 0
R009 KILL GATE: PASS
vqls checks: 4778, failures: 0
R005 KILL GATE: PASS
test_qaoa: 591 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
exit=0
```
