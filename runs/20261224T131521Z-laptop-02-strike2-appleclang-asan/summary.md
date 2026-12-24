# Run Summary — `20261224T131521Z-laptop-02-strike2-appleclang-asan`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r015-cal-parser-noisy-gates` · **Commit:** `4f22c0f`
- **Exit Code:** `0` · **Walltime:** `143.23s`
- **Command:** `export PATH=/usr/bin:$PATH CC=/usr/bin/clang; cd ~/hyq_work/qiskit_scaluq_c && sh ~/hyq_work/r015_gates.sh dylib`

## Output Tail (<= 45 lines)

```text
Apple clang version 21.0.0 (clang-2100.4.1.1)
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step).
All library #include boundaries and domain-word firewalls verified clean.
sim checks: 48552, failures: 0
R003 KILL GATE: PASS
py_bindings checks: 149, failures: 0
All library #include boundaries and domain-word firewalls verified clean.
  hostile: 1600 random flips (1200 rejected), 5 CSV prefixes cut inside the ignored last cell accepted
  parity: 36 configurations x 3 engines; worst table 5.33e-15, superop 4.44e-16, DIRECT_PTM plug-in 8.55e-15
  F-1 probe: CX(1,0) with pairs (0,1) eps2=0.02 and (1,0) eps2=0.03 listed: |sim - directed cal table| = 1.337e-02 (sim pair_index resolves (1,0) to the reversed (0,1) edge first)
  heron133: build 14.0 ms, gates.hyqcal 14.42 MiB, best load 14.14 ms (budget 50 ms)
test_cal: 474 checks, 0 failures (21.9 s)
  hostile: 1600 random flips (1200 rejected), 5 CSV prefixes cut inside the ignored last cell accepted
  parity: 36 configurations x 3 engines; worst table 5.33e-15, superop 4.44e-16, DIRECT_PTM plug-in 8.55e-15
  F-1 probe: CX(1,0) with pairs (0,1) eps2=0.02 and (1,0) eps2=0.03 listed: |sim - directed cal table| = 1.337e-02 (sim pair_index resolves (1,0) to the reversed (0,1) edge first)
  heron133: build 44.4 ms, gates.hyqcal 14.42 MiB, best load 14.98 ms (budget 50 ms)
test_cal: 474 checks, 0 failures (30.5 s)
  hostile: 1600 random flips (1200 rejected), 5 CSV prefixes cut inside the ignored last cell accepted
  parity: 36 configurations x 3 engines; worst table 5.33e-15, superop 4.44e-16, DIRECT_PTM plug-in 8.55e-15
  F-1 probe: CX(1,0) with pairs (0,1) eps2=0.02 and (1,0) eps2=0.03 listed: |sim - directed cal table| = 1.337e-02 (sim pair_index resolves (1,0) to the reversed (0,1) edge first)
  heron133: build 49.9 ms, gates.hyqcal 14.42 MiB, best load 16.11 ms (budget 50 ms)
test_cal: 474 checks, 0 failures (64.1 s)
  plug-in: ourense CLIP_AER swap-classifier QKernel raw vs DIRECT_PTM max |diff| = 0.000e+00
test_cal.py: 54 checks, 0 failures
exit=0
```
