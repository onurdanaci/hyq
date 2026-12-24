# Run Summary — `20261224T083955Z-laptop-01-strike-gcc-omp-asan`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r013-sim-superop-2n` · **Commit:** `75ef584`
- **Exit Code:** `2` · **Walltime:** `159.659s`
- **Command:** `set -o pipefail; gcc --version | head -1; rm -f build/test_sim build/test_sim_asan build/hyq_sim.o build/libhyq_sim.a build/bench_superop build/san_asan/*.o; CC=gcc CXX=g++ make -C sim test 2>&1 | grep -E 'SUPEROP|parity sweep|KILL|FAIL|OpenMP' && CC=gcc CXX=g++ make -C sim test-asan 2>&1 | grep -E 'SUPEROP_2N parity|SUPEROP_2N noiseless|COUNTS \(200k|KILL|FAIL|ERROR|leak' && CC=gcc CXX=g++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh 2>&1 | tail -1 && CC=gcc CXX=g++ make -C sim bench-superop 2>&1 | grep -E '^P[123]|GATES|OpenMP' && make test-py 2>&1 | tail -1 && LD_LIBRARY_PATH=build python3 -I build_py_superop_smoke.py`

## Output Tail (<= 45 lines)

```text
gcc (Ubuntu 11.4.0-1ubuntu1~22.04.5) 11.4.0
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.243e-14
SUPEROP_2N contracts: 14Q -> -1 (noiseless) / -2 (noisy), EXACT_STATE -2, quote()==run()
SUPEROP_2N noiseless: vs NATIVE_SV max |d<P>| = 1.021e-14 over 32 circuits (2..9Q, PAULI_ROT); nthreads {1,2,4} bitwise in 32/32
SUPEROP_2N COUNTS (200k shots, readout on): chi2 p = 0.505 vs DM probs; |S-DM| total variation at same seed = 0/2 shots
SUPEROP_2N 8Q line (k = 2, 3, 10->7; unfused; twirl_samples 2; nthreads 1/2/4): worst |S-DM| = 7.327e-15
SUPEROP_2N fused ops fold=1: 1-rail=6 2-rail=3 2-rail nnz=108 passes=1 (native ops 6)
SUPEROP_2N fused ops fold=3: 1-rail=6 2-rail=3 2-rail nnz=132 passes=1 (native ops 16)
SUPEROP_2N fused ops fold=5: 1-rail=6 2-rail=3 2-rail nnz=132 passes=1 (native ops 26)
SUPEROP_2N parity: 312 noise configs (80 sticky -7) x fold{1,3,5} x 30 obs: worst |S-DM| = 3.997e-15, |S-PTM| = 1.577e-14, readout probs 1.443e-15; fold-invariant 2-rail count in 93 fused configs
R003 KILL GATE: PASS
SUPEROP_2N noiseless: vs NATIVE_SV max |d<P>| = 1.021e-14 over 32 circuits (2..9Q, PAULI_ROT); nthreads {1,2,4} bitwise in 32/32
SUPEROP_2N COUNTS (200k shots, readout on): chi2 p = 0.505 vs DM probs; |S-DM| total variation at same seed = 0/2 shots
SUPEROP_2N parity: 312 noise configs (80 sticky -7) x fold{1,3,5} x 30 obs: worst |S-DM| = 3.997e-15, |S-PTM| = 1.577e-14, readout probs 1.443e-15; fold-invariant 2-rail count in 93 fused configs
R003 KILL GATE: PASS
polemos_sim probes: 13 hold, 0 broken
P1 10Q circuit: 120 logical gates, 120 native ops; SUPEROP_2N plan: 1-rail=77 2-rail=36 2-rail nnz=1776 passes=5
P1 10Q {COUNTS 10000, AVERAGES 0}: DENSITY_MAT t_med = 10.0031 s; SUPEROP_2N t_med = 0.1246 s (default threads) / 0.4345 s (nthreads 1)
P1 speedup: 80.28x (default threads), 23.02x (nthreads 1)  [gate >= 4x]
P3 10Q HYQ_COUNTS (1002 keys) + HYQ_AVERAGES bitwise across nthreads {1, 2, 4, default} and repeats: yes
P2 12Q fused  : fold 1 t_med 0.673 s (native 72, 1-rail 47, 2-rail 22, passes 3); fold 3 t_med 0.676 s (native 200, 1-rail 47, 2-rail 22, passes 3); fold 5 t_med 0.677 s (native 328, 1-rail 47, 2-rail 22, passes 3)
P2 12Q unfused: fold 1 t_med 0.885 s (native 72, 1-rail 120, 2-rail 22, passes 3); fold 3 t_med 1.508 s (native 200, 1-rail 204, 2-rail 66, passes 3); fold 5 t_med 2.142 s (native 328, 1-rail 288, 2-rail 110, passes 3)
P2 t5/t1: fused 1.007 [gate <= 1.60], unfused 2.421 [gate >= 2.5]
R013 PERF GATES: FAIL (1)
```
