# Run Summary — `20261224T141742Z-local-restrike1-air-ubsan-gmalloc`

- **Target:** `local` (`localhost`)
- **Round:** `r015-cal-parser-noisy-gates` · **Commit:** `5c47a62`
- **Exit Code:** `0` · **Walltime:** `307.015s`
- **Command:** `sh /private/tmp/claude-501/s/305095304063/scratchpad/r015_gates.sh dylib gmalloc`

## Output Tail (<= 45 lines)

```text
Apple clang version 15.0.0 (clang-1500.3.9.4)
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step).
All library #include boundaries and domain-word firewalls verified clean.
sim checks: 48552, failures: 0
R003 KILL GATE: PASS
re-strike 1: borrow-counted close, length/range validation, gate arity, budget + error-path parity
py_bindings checks: 149, failures: 0
All library #include boundaries and domain-word firewalls verified clean.
  hostile: 1600 random flips (1193 rejected), 5 CSV prefixes cut inside the ignored last cell accepted
  parity: 36 configurations x 3 engines; worst table 5.33e-15, superop 4.44e-16, DIRECT_PTM plug-in 8.55e-15
  F-1 probe: CX(1,0) with pairs (0,1) eps2=0.02 and (1,0) eps2=0.03 listed: |sim - directed cal table| = 1.337e-02 (sim pair_index resolves (1,0) to the reversed (0,1) edge first)
  heron133: build 19.5 ms, gates.hyqcal 14.42 MiB, best load 19.06 ms (budget 50 ms)
  re-strike #1: fold G^f parity 1Q 8.49e-15 / 2Q 3.33e-15; folds {1,1001,2000001,2002003} build 2.3 ms, {1,2147483647} 1.7 ms
test_cal: 517 checks, 0 failures (9.9 s)
  hostile: 1600 random flips (1193 rejected), 5 CSV prefixes cut inside the ignored last cell accepted
  parity: 36 configurations x 3 engines; worst table 5.33e-15, superop 4.44e-16, DIRECT_PTM plug-in 8.55e-15
  F-1 probe: CX(1,0) with pairs (0,1) eps2=0.02 and (1,0) eps2=0.03 listed: |sim - directed cal table| = 1.337e-02 (sim pair_index resolves (1,0) to the reversed (0,1) edge first)
  heron133: build 74.1 ms, gates.hyqcal 14.42 MiB, best load 20.08 ms (budget 50 ms)
  re-strike #1: fold G^f parity 1Q 8.49e-15 / 2Q 3.33e-15; folds {1,1001,2000001,2002003} build 14.2 ms, {1,2147483647} 11.4 ms
test_cal: 517 checks, 0 failures (28.3 s)
GuardMalloc[test_cal-33077]: version 064578.81.1
  hostile: 1600 random flips (1193 rejected), 5 CSV prefixes cut inside the ignored last cell accepted
  parity: 36 configurations x 3 engines; worst table 5.33e-15, superop 4.44e-16, DIRECT_PTM plug-in 8.55e-15
  F-1 probe: CX(1,0) with pairs (0,1) eps2=0.02 and (1,0) eps2=0.03 listed: |sim - directed cal table| = 1.337e-02 (sim pair_index resolves (1,0) to the reversed (0,1) edge first)
  heron133: build 76.0 ms, gates.hyqcal 14.42 MiB, best load 21.38 ms (budget 50 ms)
  re-strike #1: fold G^f parity 1Q 8.49e-15 / 2Q 3.33e-15; folds {1,1001,2000001,2002003} build 16.4 ms, {1,2147483647} 12.9 ms
test_cal: 517 checks, 0 failures (250.5 s)
  plug-in: ourense CLIP_AER swap-classifier QKernel raw vs DIRECT_PTM max |diff| = 0.000e+00
test_cal.py: 67 checks, 0 failures
exit=0
```
