# Run Summary — `20261224T085228Z-laptop-02-strike-clang-bench`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r013-sim-superop-2n` · **Commit:** `75ef584`
- **Exit Code:** `0` · **Walltime:** `109.228s`
- **Command:** `set -o pipefail; export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/coreutils/libexec/gnubin:/opt/homebrew/bin:$PATH; clang --version | head -1; rm -f build/bench_superop build/bench_superop.o; make -C sim bench-superop 2>&1 | grep -E '^P[123]|GATE'`

## Output Tail (<= 45 lines)

```text
Homebrew clang version 23.1.7
P1 10Q circuit: 120 logical gates, 120 native ops; SUPEROP_2N plan: 1-rail=77 2-rail=36 2-rail nnz=1776 passes=5
P1 10Q {COUNTS 10000, AVERAGES 0}: DENSITY_MAT t_med = 2.5592 s; SUPEROP_2N t_med = 0.1495 s (default threads) / 0.1494 s (nthreads 1)
P1 speedup: 17.12x (default threads), 17.13x (nthreads 1)  [gate >= 4x]
P3 10Q HYQ_COUNTS (1002 keys) + HYQ_AVERAGES bitwise across nthreads {1, 2, 4, default} and repeats: yes
P2 12Q fused   default threads: fold 1 t_med 0.658 s (native 72, 1-rail 47, 2-rail 22, passes 3); fold 3 t_med 0.661 s (native 200, 1-rail 47, 2-rail 22, passes 3); fold 5 t_med 0.661 s (native 328, 1-rail 47, 2-rail 22, passes 3)
P2 12Q unfused default threads: fold 1 t_med 0.961 s (native 72, 1-rail 120, 2-rail 22, passes 3); fold 3 t_med 1.842 s (native 200, 1-rail 204, 2-rail 66, passes 3); fold 5 t_med 2.725 s (native 328, 1-rail 288, 2-rail 110, passes 3)
P2 t5/t1 (default threads): fused 1.004 [gate <= 1.60], unfused 2.836 [reported; contrast gated at nthreads 1]
P2 12Q fused   nthreads 1: fold 1 t_med 0.658 s (native 72, 1-rail 47, 2-rail 22, passes 3); fold 3 t_med 0.663 s (native 200, 1-rail 47, 2-rail 22, passes 3); fold 5 t_med 0.663 s (native 328, 1-rail 47, 2-rail 22, passes 3)
P2 12Q unfused nthreads 1: fold 1 t_med 0.961 s (native 72, 1-rail 120, 2-rail 22, passes 3); fold 3 t_med 1.849 s (native 200, 1-rail 204, 2-rail 66, passes 3); fold 5 t_med 2.736 s (native 328, 1-rail 288, 2-rail 110, passes 3)
P2 t5/t1 (nthreads 1): fused 1.007 [gate <= 1.60], unfused 2.847 [gate >= 2.5]
R013 PERF GATES: PASS
```
