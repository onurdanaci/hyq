> **SUPERSEDED** by the `strike2-*` records of r015 (same day). Reason: passed, but on the pre-fix test file with the 1/3-subsampled 2Q prep set, and the 45-line tail cut off the cal gate lines.

# Run Summary — `20261224T131112Z-laptop-02-strike-appleclang-asan`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r015-cal-parser-noisy-gates` · **Commit:** `4f22c0f`
- **Exit Code:** `0` · **Walltime:** `116.046s`
- **Command:** `export PATH=/usr/bin:$PATH; cd ~/hyq_work/qiskit_scaluq_c && CC=/usr/bin/clang && export CC && clang --version | head -1 && make -s all && make -s -C cal test && make -s -C cal test-asan && make -s -C cal test-ubsan && PYTHONPATH=py HYQ_LIB=$PWD/build/libhyq.dylib python3 py/tests/test_cal.py && make -s test && make -s -C sim test && make -s test-py && python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
fused ops fold=5: kind1=6 kind2=4 kind3=0 passes=1 (native ops 31)
readout: hyq_readout_fix_new(sim) vs readout-free sim max err = 1.554e-15
WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = 0.808
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.088e-14
SUPEROP_2N contracts: 14Q -> -1 (noiseless) / -2 (noisy), EXACT_STATE -2, quote()==run()
SUPEROP_2N noiseless: vs NATIVE_SV max |d<P>| = 1.044e-14 over 32 circuits (2..9Q, PAULI_ROT); nthreads {1,2,4} bitwise in 32/32
SUPEROP_2N COUNTS (200k shots, readout on): chi2 p = 0.743 vs DM probs; |S-DM| total variation at same seed = 0/2 shots
SUPEROP_2N 8Q line (k = 2, 3, 10->7; unfused; twirl_samples 2; nthreads 1/2/4): worst |S-DM| = 7.105e-15
SUPEROP_2N fused ops fold=1: 1-rail=6 2-rail=3 2-rail nnz=108 passes=1 (native ops 6)
SUPEROP_2N fused ops fold=3: 1-rail=6 2-rail=3 2-rail nnz=132 passes=1 (native ops 16)
SUPEROP_2N fused ops fold=5: 1-rail=6 2-rail=3 2-rail nnz=132 passes=1 (native ops 26)
SUPEROP_2N parity: 312 noise configs (80 sticky -7) x fold{1,3,5} x 30 obs: worst |S-DM| = 4.219e-15, |S-PTM| = 1.421e-14, readout probs 9.437e-16; fold-invariant 2-rail count in 93 fused configs
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.547
TRAJECTORIES adjacent tail COUNTS items {none, H, SDG H} vs DENSITY_MAT: min chi2 p = 0.316
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES Bell pair with O(1) per-wire jump rates (QWC / analytic / COUNTS, 2 noise configs): parity ok, min chi2 p = 0.670
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4239 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.871
sim checks: 48552, failures: 0
R003 KILL GATE: PASS
gate 1: HYQ_ABI 3, 30/30 struct sizes match (LP64)
gate 2: C hyq_run vs Python run_python_loop (bitwise; cost.seconds excluded)
  VQE      nvalues   3  circuits   82  shots  41000  2q    41  flags  2  converged 1  error 2.227e-02   values[0] 0.75                   IDENTICAL
  VQLS     nvalues   2  circuits   14  shots      0  2q     0  flags  3  converged 1  error 3.805e-07   values[0] 0.571428680155228      IDENTICAL
  SKQD     nvalues   2  circuits    3  shots   1500  2q     6  flags  2  converged 1  error 3.377e-16   values[0] -1.28062484748657      IDENTICAL
  RTQKLS   nvalues  12  circuits   42  shots  42000  2q   140  flags  2  converged 1  error 0.000e+00   values[0] 0.30997757762625966    IDENTICAL
  HHL      nvalues   9  circuits    9  shots  18000  2q   284  flags  2  converged 1  error 0.000e+00   values[0] 0.0023888888888888887  IDENTICAL
  QKernel  nvalues   2  circuits   14  shots   4200  2q     0  flags  2  converged 1  error 0.000e+00   values[0] 1.0930358086966603     IDENTICAL
gate 3: 21 requests; crash at request 10; resume served 9 from the log and 12 live; bitwise equal
gate 4: 3 configs load; 15 malformed tables rejected; ourense CP_STRICT -> HYQ_E_CALIBRATION, CP_CLIP_AER -> HYQ_OK
gate 5: py -> Compiler -> NoisySim(PTM_PAULI, CP_CLIP_AER, ibmq-ourense) -> QKernel SWAP_CLASSIFIER (5Q)
  exact <Z_a Z_l> ['0.3718', '-0.3530', '0.4486', '-0.4555']
  noisy <Z_a Z_l> ['0.3078', '-0.2305', '0.3604', '-0.3103']
  contrast a: noiseless 1.000000000000000 | noisy 0.7428 | ZNE(1,3,5) 0.8922
  accuracy vs cluster truth (4 test rows): exact 1.00 | noisy 1.00 | ZNE 1.00 | classical 1-NN control 1.00
  cost noisy analytic : circuits 4, shots 0, 2q 88, flags EXACT, qpu_equivalent False
  cost ZNE analytic   : circuits 12, shots 0, 2q 792, flags EXACT|MITIGATED, qpu_equivalent False
  equal shots 3600/entry: unmitigated a = 0.7458 +- 0.0163 (circuits 4, shots 14400, 2q 88, flags -, qpu_equivalent True)
                          ZNE 3x1200   a = 0.7621 +- 0.0647 (circuits 12, shots 14400, 2q 792, flags MITIGATED, qpu_equivalent True)
re-strike 1: borrow-counted close, length/range validation, gate arity, budget + error-path parity
py_bindings checks: 149, failures: 0
pass

All library #include boundaries and domain-word firewalls verified clean.
```
