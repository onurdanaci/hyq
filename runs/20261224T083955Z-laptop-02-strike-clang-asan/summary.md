# Run Summary — `20261224T083955Z-laptop-02-strike-clang-asan`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r013-sim-superop-2n` · **Commit:** `75ef584`
- **Exit Code:** `0` · **Walltime:** `96.72s`
- **Command:** `set -o pipefail; export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/coreutils/libexec/gnubin:/opt/homebrew/bin:$PATH; clang --version | head -1; rm -f build/test_sim build/test_sim_asan build/hyq_sim.o build/libhyq_sim.a build/bench_superop build/san_asan/hyq_sim.o build/san_asan/test_sim.o; make -C sim test 2>&1 | grep -E 'SUPEROP|parity sweep|KILL|FAIL|OpenMP' && make -C sim test-asan 2>&1 | grep -E 'SUPEROP_2N parity|SUPEROP_2N noiseless|COUNTS \(200k|KILL|FAIL|ERROR' && POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh 2>&1 | tail -1 && make -C sim bench-superop 2>&1 | grep -E '^P[123]|GATES|OpenMP' && make test-py 2>&1 | tail -1 && DYLD_LIBRARY_PATH=build python3 -I build_py_superop_smoke.py`

## Output Tail (<= 45 lines)

```text
Homebrew clang version 23.1.7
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
SUPEROP_2N noiseless: vs NATIVE_SV max |d<P>| = 1.044e-14 over 32 circuits (2..9Q, PAULI_ROT); nthreads {1,2,4} bitwise in 32/32
SUPEROP_2N COUNTS (200k shots, readout on): chi2 p = 0.743 vs DM probs; |S-DM| total variation at same seed = 0/2 shots
SUPEROP_2N parity: 312 noise configs (80 sticky -7) x fold{1,3,5} x 30 obs: worst |S-DM| = 4.219e-15, |S-PTM| = 1.421e-14, readout probs 9.437e-16; fold-invariant 2-rail count in 93 fused configs
R003 KILL GATE: PASS
polemos_sim probes: 13 hold, 0 broken
P1 10Q circuit: 120 logical gates, 120 native ops; SUPEROP_2N plan: 1-rail=77 2-rail=36 2-rail nnz=1776 passes=5
P1 10Q {COUNTS 10000, AVERAGES 0}: DENSITY_MAT t_med = 2.5712 s; SUPEROP_2N t_med = 0.1497 s (default threads) / 0.1494 s (nthreads 1)
P1 speedup: 17.18x (default threads), 17.21x (nthreads 1)  [gate >= 4x]
P3 10Q HYQ_COUNTS (1002 keys) + HYQ_AVERAGES bitwise across nthreads {1, 2, 4, default} and repeats: yes
P2 12Q fused  : fold 1 t_med 0.664 s (native 72, 1-rail 47, 2-rail 22, passes 3); fold 3 t_med 0.665 s (native 200, 1-rail 47, 2-rail 22, passes 3); fold 5 t_med 0.667 s (native 328, 1-rail 47, 2-rail 22, passes 3)
P2 12Q unfused: fold 1 t_med 0.964 s (native 72, 1-rail 120, 2-rail 22, passes 3); fold 3 t_med 1.849 s (native 200, 1-rail 204, 2-rail 66, passes 3); fold 5 t_med 2.732 s (native 328, 1-rail 288, 2-rail 110, passes 3)
P2 t5/t1: fused 1.004 [gate <= 1.60], unfused 2.834 [gate >= 2.5]
R013 PERF GATES: PASS
py_bindings checks: 149, failures: 0
py HHL via real Compiler on synthetic-heron-14q: |SUPEROP-DM| 2.73e-14 |SUPEROP-PTM| 2.13e-14; noiseless |SUPEROP-NATIVE_SV| 8.79e-14; survival 0.148443
PY SUPEROP SMOKE: PASS
```
