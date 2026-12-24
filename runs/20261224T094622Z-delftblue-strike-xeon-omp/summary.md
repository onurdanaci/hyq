# Run Summary — `20261224T094622Z-delftblue-strike-xeon-omp`

- **Target:** `delftblue` (`delftblue`)
- **Round:** `r014-sim-trajectories` · **Commit:** `16af193`
- **Exit Code:** `0` · **Walltime:** `524.055s`
- **Command:** `srun --partition=compute --ntasks=1 --cpus-per-task=24 --mem-per-cpu=3900M --time=00:30:00 ./r014_db.sh`

## Output Tail (<= 45 lines)

```text
node cmp092.ethernet.delftblue cpus 24 gcc (GCC) 11.5.0 20240719 (Red Hat 11.5.0-17)
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.068
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4191 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.988
R003 KILL GATE: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.275 s (2.15 ms/trajectory), QWC AVERAGES (24 obs) median 0.276 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.415 s for both items)
R014 TRAJECTORIES BENCH: PASS
T1 22Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 3.997 s (31.22 ms/trajectory), QWC AVERAGES (29 obs) median 4.004 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 8.995 s for both items)
T1 24Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 9.329 s (72.88 ms/trajectory), QWC AVERAGES (32 obs) median 9.334 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 36.448 s for both items)

--- STDERR ---
srun: job 2220240 queued and waiting for resources
srun: job 2220240 has been allocated resources
```
