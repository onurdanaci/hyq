# Run Summary — `20261224T084240Z-laptop-02-strike-appleclang-asan`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r013-sim-superop-2n` · **Commit:** `75ef584`
- **Exit Code:** `0` · **Walltime:** `17.028s`
- **Command:** `set -o pipefail; /usr/bin/clang --version | head -1; rm -f build/test_sim_asan build/san_asan/hyq_sim.o build/san_asan/test_sim.o build/san_asan/hyq_run.o build/san_asan/ref_sim.o build/san_asan/wrappers.o build/test_polemos_sim; CC=/usr/bin/clang CXX=/usr/bin/clang++ make -C sim test-asan 2>&1 | grep -E 'SUPEROP_2N|COUNTS \(200k|parity sweep|KILL|FAIL|ERROR' && CC=/usr/bin/clang CXX=/usr/bin/clang++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh 2>&1 | tail -1`

## Output Tail (<= 45 lines)

```text
Apple clang version 21.0.0 (clang-2100.4.1.1)
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.088e-14
SUPEROP_2N contracts: 14Q -> -1 (noiseless) / -2 (noisy), EXACT_STATE -2, quote()==run()
SUPEROP_2N noiseless: vs NATIVE_SV max |d<P>| = 1.044e-14 over 32 circuits (2..9Q, PAULI_ROT); nthreads {1,2,4} bitwise in 32/32
SUPEROP_2N COUNTS (200k shots, readout on): chi2 p = 0.743 vs DM probs; |S-DM| total variation at same seed = 0/2 shots
SUPEROP_2N 8Q line (k = 2, 3, 10->7; unfused; twirl_samples 2; nthreads 1/2/4): worst |S-DM| = 7.105e-15
SUPEROP_2N fused ops fold=1: 1-rail=6 2-rail=3 2-rail nnz=108 passes=1 (native ops 6)
SUPEROP_2N fused ops fold=3: 1-rail=6 2-rail=3 2-rail nnz=132 passes=1 (native ops 16)
SUPEROP_2N fused ops fold=5: 1-rail=6 2-rail=3 2-rail nnz=132 passes=1 (native ops 26)
SUPEROP_2N parity: 312 noise configs (80 sticky -7) x fold{1,3,5} x 30 obs: worst |S-DM| = 4.219e-15, |S-PTM| = 1.421e-14, readout probs 9.437e-16; fold-invariant 2-rail count in 93 fused configs
R003 KILL GATE: PASS
polemos_sim probes: 13 hold, 0 broken
```
