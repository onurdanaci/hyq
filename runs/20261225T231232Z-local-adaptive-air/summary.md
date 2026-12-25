# Run Summary — `20261225T231232Z-local-adaptive-air`

- **Target:** `local` (`localhost`)
- **Round:** `r023c-alg-qng-adapt` · **Commit:** `406959c`
- **Exit Code:** `0` · **Walltime:** `184.963s`
- **Command:** `HYQ_DIR=/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c CMAKE=/private/tmp/claude-501/s/305095304063/scratchpad/cmkvenv/bin sh /private/tmp/claude-501/s/305095304063/scratchpad/r023c_gates.sh /usr/bin/python3 /Users/odanaci/.pyenv/versions/3.12.0/bin/python3 /opt/homebrew/bin/python3.13 && echo 'guard malloc:' && DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 build/test_adaptive_ubsan | tail -1`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
PASS: 233 checks, 0 failures
PASS: 233 checks, 0 failures
  identity: worst theta_1 |diff| 1.55e-15
  VarQITE: max |E - E_exact| 2.472e-03 (dtau 0.01), 1.234e-03 (0.005)
  QNG vs GD: iterations {'gd': 90, 'qng': 8}, circuit ratio 9.14
  ADAPT: exact <= 4 ops; shadow seeds 1-3 pass; readout-inverse run flags 7
  GPU: CPU-only build or no device -> GPU parity skipped
test_adaptive.py: 88 checks, 0 failures (8.71 s)
  identity: worst theta_1 |diff| 1.55e-15
  VarQITE: max |E - E_exact| 2.472e-03 (dtau 0.01), 1.234e-03 (0.005)
  QNG vs GD: iterations {'gd': 90, 'qng': 8}, circuit ratio 9.14
  ADAPT: exact <= 4 ops; shadow seeds 1-3 pass; readout-inverse run flags 7
  GPU: CPU-only build or no device -> GPU parity skipped
test_adaptive.py: 88 checks, 0 failures (8.75 s)
  identity: worst theta_1 |diff| 1.55e-15
  VarQITE: max |E - E_exact| 2.472e-03 (dtau 0.01), 1.234e-03 (0.005)
  QNG vs GD: iterations {'gd': 90, 'qng': 8}, circuit ratio 9.14
  ADAPT: exact <= 4 ops; shadow seeds 1-3 pass; readout-inverse run flags 7
  GPU: CPU-only build or no device -> GPU parity skipped
test_adaptive.py: 88 checks, 0 failures (8.65 s)
test_excited.py: 153 checks, 0 failures (7.25 s)
test_shadows.py: 151 checks, 0 failures (6.03 s)
test_primitives.py: 141 checks, 0 failures (0.24 s)
      Start 19: alg_excited_kill_gate
19/21 Test #19: alg_excited_kill_gate ............   Passed    1.56 sec
      Start 20: alg_adaptive_kill_gate
20/21 Test #20: alg_adaptive_kill_gate ...........   Passed    4.04 sec
100% tests passed out of 21
All library #include boundaries and domain-word firewalls verified clean.
1269 files, 2509 links and inputs checked, 0 broken
r023c gates rc=0
guard malloc:
PASS: 233 checks, 0 failures

--- STDERR ---
GuardMalloc[test_adaptive_ubsan-74730]: Allocations will be placed on 16 byte boundaries.
GuardMalloc[test_adaptive_ubsan-74730]:  - Some buffer overruns may not be noticed.
GuardMalloc[test_adaptive_ubsan-74730]:  - Applications using vector instructions (e.g., SSE) should work.
GuardMalloc[test_adaptive_ubsan-74730]: version 064578.81.1
```
