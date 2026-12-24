# Run Summary — `20261224T084341Z-laptop-01-strike-gcc-omp-bench`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r013-sim-superop-2n` · **Commit:** `75ef584`
- **Exit Code:** `0` · **Walltime:** `503.124s`
- **Command:** `set -o pipefail; gcc --version | head -1; nproc; rm -f build/bench_superop build/bench_superop.o; CC=gcc CXX=g++ make -C sim bench-superop 2>&1 | grep -E '^P[123]|GATE|OpenMP' && CC=gcc CXX=g++ ./build/bench_superop 5 --13q 2>&1 | grep -E '13Q|GATES'`

## Output Tail (<= 45 lines)

```text
gcc (Ubuntu 11.4.0-1ubuntu1~22.04.5) 11.4.0
16
P1 10Q circuit: 120 logical gates, 120 native ops; SUPEROP_2N plan: 1-rail=77 2-rail=36 2-rail nnz=1776 passes=5
P1 10Q {COUNTS 10000, AVERAGES 0}: DENSITY_MAT t_med = 10.1136 s; SUPEROP_2N t_med = 0.1318 s (default threads) / 0.4385 s (nthreads 1)
P1 speedup: 76.76x (default threads), 23.06x (nthreads 1)  [gate >= 4x]
P3 10Q HYQ_COUNTS (1002 keys) + HYQ_AVERAGES bitwise across nthreads {1, 2, 4, default} and repeats: yes
P2 12Q fused   default threads: fold 1 t_med 0.672 s (native 72, 1-rail 47, 2-rail 22, passes 3); fold 3 t_med 0.674 s (native 200, 1-rail 47, 2-rail 22, passes 3); fold 5 t_med 0.672 s (native 328, 1-rail 47, 2-rail 22, passes 3)
P2 12Q unfused default threads: fold 1 t_med 0.881 s (native 72, 1-rail 120, 2-rail 22, passes 3); fold 3 t_med 1.516 s (native 200, 1-rail 204, 2-rail 66, passes 3); fold 5 t_med 2.145 s (native 328, 1-rail 288, 2-rail 110, passes 3)
P2 t5/t1 (default threads): fused 1.001 [gate <= 1.60], unfused 2.434 [reported; contrast gated at nthreads 1]
P2 12Q fused   nthreads 1: fold 1 t_med 1.967 s (native 72, 1-rail 47, 2-rail 22, passes 3); fold 3 t_med 1.987 s (native 200, 1-rail 47, 2-rail 22, passes 3); fold 5 t_med 1.991 s (native 328, 1-rail 47, 2-rail 22, passes 3)
P2 12Q unfused nthreads 1: fold 1 t_med 2.951 s (native 72, 1-rail 120, 2-rail 22, passes 3); fold 3 t_med 5.944 s (native 200, 1-rail 204, 2-rail 66, passes 3); fold 5 t_med 8.947 s (native 328, 1-rail 288, 2-rail 110, passes 3)
P2 t5/t1 (nthreads 1): fused 1.012 [gate <= 1.60], unfused 3.032 [gate >= 2.5]
R013 PERF GATES: PASS
13Q smoke (cache_block_qubits 10, fold 3, 4096 shots): 2.02 s, 1691 distinct outcomes
R013 PERF GATES: PASS
```
