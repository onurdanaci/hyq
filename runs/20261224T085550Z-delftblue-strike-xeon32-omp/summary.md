# Run Summary — `20261224T085550Z-delftblue-strike-xeon32-omp`

- **Target:** `delftblue` (`delftblue`)
- **Round:** `r013-sim-superop-2n` · **Commit:** `75ef584`
- **Exit Code:** `0` · **Walltime:** `310.656s`
- **Command:** `set -o pipefail; source /etc/profile >/dev/null 2>&1; srun --partition=compute --ntasks=1 --cpus-per-task=24 --mem-per-cpu=3900M --time=00:40:00 ./r013_db.sh`

## Output Tail (<= 45 lines)

```text
node cmp092.ethernet.delftblue cpus 24 gcc (GCC) 11.5.0 20240719 (Red Hat 11.5.0-17)
SUPEROP_2N noiseless: vs NATIVE_SV max |d<P>| = 1.021e-14 over 32 circuits (2..9Q, PAULI_ROT); nthreads {1,2,4} bitwise in 32/32
SUPEROP_2N COUNTS (200k shots, readout on): chi2 p = 0.505 vs DM probs; |S-DM| total variation at same seed = 0/2 shots
SUPEROP_2N 8Q line (k = 2, 3, 10->7; unfused; twirl_samples 2; nthreads 1/2/4): worst |S-DM| = 7.327e-15
SUPEROP_2N parity: 312 noise configs (80 sticky -7) x fold{1,3,5} x 30 obs: worst |S-DM| = 3.997e-15, |S-PTM| = 1.577e-14, readout probs 1.443e-15; fold-invariant 2-rail count in 93 fused configs
R003 KILL GATE: PASS
P1 10Q circuit: 120 logical gates, 120 native ops; SUPEROP_2N plan: 1-rail=77 2-rail=36 2-rail nnz=1776 passes=5
P1 10Q {COUNTS 10000, AVERAGES 0}: DENSITY_MAT t_med = 13.5398 s; SUPEROP_2N t_med = 0.0739 s (default threads) / 0.5970 s (nthreads 1)
P1 speedup: 183.11x (default threads), 22.68x (nthreads 1)  [gate >= 4x]
P3 10Q HYQ_COUNTS (1002 keys) + HYQ_AVERAGES bitwise across nthreads {1, 2, 4, default} and repeats: yes
P2 12Q fused   default threads: fold 1 t_med 0.331 s (native 72, 1-rail 47, 2-rail 22, passes 3); fold 3 t_med 0.333 s (native 200, 1-rail 47, 2-rail 22, passes 3); fold 5 t_med 0.333 s (native 328, 1-rail 47, 2-rail 22, passes 3)
P2 12Q unfused default threads: fold 1 t_med 0.391 s (native 72, 1-rail 120, 2-rail 22, passes 3); fold 3 t_med 0.573 s (native 200, 1-rail 204, 2-rail 66, passes 3); fold 5 t_med 0.755 s (native 328, 1-rail 288, 2-rail 110, passes 3)
P2 t5/t1 (default threads): fused 1.006 [gate <= 1.60], unfused 1.930 [reported; contrast gated at nthreads 1]
P2 12Q fused   nthreads 1: fold 1 t_med 2.548 s (native 72, 1-rail 47, 2-rail 22, passes 3); fold 3 t_med 2.575 s (native 200, 1-rail 47, 2-rail 22, passes 3); fold 5 t_med 2.577 s (native 328, 1-rail 47, 2-rail 22, passes 3)
P2 12Q unfused nthreads 1: fold 1 t_med 3.942 s (native 72, 1-rail 120, 2-rail 22, passes 3); fold 3 t_med 7.897 s (native 200, 1-rail 204, 2-rail 66, passes 3); fold 5 t_med 11.870 s (native 328, 1-rail 288, 2-rail 110, passes 3)
P2 t5/t1 (nthreads 1): fused 1.011 [gate <= 1.60], unfused 3.011 [gate >= 2.5]
R013 PERF GATES: PASS

--- STDERR ---
srun: job 2220006 queued and waiting for resources
srun: job 2220006 has been allocated resources
```
