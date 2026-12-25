# Run Summary — `20261225T001516Z-local-rs1-g1-air`

- **Target:** `local` (`localhost`)
- **Round:** `r021a-sim-gpu-cuda-py` · **Commit:** `b96c14f`
- **Exit Code:** `0` · **Walltime:** `13.1s`
- **Command:** `sh /private/tmp/claude-501/s/305095304063/scratchpad/r021a_gates.sh g1`

## Output Tail (<= 45 lines)

```text
Apple clang version 15.0.0 (clang-1500.3.9.4)
Python 3.12.0
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
All library #include boundaries and domain-word firewalls verified clean.
  cost ZNE analytic   : circuits 12, shots 0, 2q 792, flags EXACT|MITIGATED, qpu_equivalent False
                          ZNE 3x1200   a = 0.7621 +- 0.0647 (circuits 12, shots 14400, 2q 792, flags MITIGATED, qpu_equivalent True)
py_bindings checks: 149, failures: 0
926 files, 1846 links and inputs checked, 0 broken
All library #include boundaries and domain-word firewalls verified clean.
G0 CPU-only build: hyq_gpu_available() == 0, query/ctor contracts hold; GPU gates G2-G4 skipped
test_gpu: 10 checks, 0 failures (0.0 s)
R021A G6 PY: PASS (12 checks, 0 failures)
exit=0
```
