# Run Summary — `20261226T094124Z-local-excited-rs1-air`

- **Target:** `local` (`localhost`)
- **Round:** `r023b-alg-qse-vqd` · **Commit:** `c53d8c1`
- **Exit Code:** `0` · **Walltime:** `153.961s`
- **Command:** `HYQ_DIR=/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c CMAKE=/private/tmp/claude-501/s/305095304063/scratchpad/cmkvenv/bin sh /private/tmp/claude-501/s/305095304063/scratchpad/r023b_gates.sh /usr/bin/python3 /Users/odanaci/.pyenv/versions/3.12.0/bin/python3 /opt/homebrew/bin/python3.13 && echo 'guard malloc:' && DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 build/test_excited_ubsan | tail -1`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
PASS: 144 checks, 0 failures
PASS: 144 checks, 0 failures
  VQD adjoint          worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (0.49 s)
  VQD destructive_swap worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (2.74 s)
  VQD swap_test        worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (1.25 s)
  SSVQE w=[3,2,1] worst err 4.2e-15 over 3 seeds (0.71 s)
  GPU: CPU-only build or no device -> GPU parity skipped
test_excited.py: 155 checks, 0 failures (7.10 s)
  VQD adjoint          worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (0.49 s)
  VQD destructive_swap worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (2.73 s)
  VQD swap_test        worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (1.25 s)
  SSVQE w=[3,2,1] worst err 4.2e-15 over 3 seeds (0.71 s)
  GPU: CPU-only build or no device -> GPU parity skipped
test_excited.py: 155 checks, 0 failures (7.09 s)
  VQD adjoint          worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (0.49 s)
  VQD destructive_swap worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (2.75 s)
  VQD swap_test        worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (1.27 s)
  SSVQE w=[3,2,1] worst err 4.2e-15 over 3 seeds (0.71 s)
  GPU: CPU-only build or no device -> GPU parity skipped
test_excited.py: 155 checks, 0 failures (7.16 s)
test_primitives.py: 141 checks, 0 failures (0.23 s)
test_ansatz.py: 105 checks, 0 failures (0.10 s)
      Start 19: alg_excited_kill_gate
19/21 Test #19: alg_excited_kill_gate ............   Passed    1.56 sec
100% tests passed out of 21
All library #include boundaries and domain-word firewalls verified clean.
1306 files, 2541 links and inputs checked, 0 broken
r023b gates rc=0
guard malloc:
PASS: 144 checks, 0 failures

--- STDERR ---
GuardMalloc[test_excited_ubsan-41290]: Allocations will be placed on 16 byte boundaries.
GuardMalloc[test_excited_ubsan-41290]:  - Some buffer overruns may not be noticed.
GuardMalloc[test_excited_ubsan-41290]:  - Applications using vector instructions (e.g., SSE) should work.
GuardMalloc[test_excited_ubsan-41290]: version 064578.81.1
```
