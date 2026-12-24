# Run Summary — `20261224T094652Z-local-strike-air-ubsan-gmalloc`

- **Target:** `local` (`localhost`)
- **Round:** `r014-sim-trajectories` · **Commit:** `16af193`
- **Exit Code:** `0` · **Walltime:** `158.459s`
- **Command:** `set -o pipefail; clang --version | head -1; make -C sim test 2>&1 | grep -E 'TRAJ|KILL|FAIL' && make -C sim test-ubsan >/dev/null 2>&1 && DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 ./build/test_sim_ubsan 2>&1 | grep -E 'TRAJ|KILL|FAIL|runtime error' && make -C sim bench-traj-ubsan 2>&1 | grep -E '^T[12]|BENCH|runtime error' && DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 ./build/bench_traj_ubsan 2>&1 | grep -E '^T[12]|BENCH|runtime error' && make -C sim bench-traj 2>&1 | grep -E '^T[12]|BENCH' && sh sim/tests/run_polemos_sim.sh 2>&1 | tail -1 && make test-py 2>&1 | tail -1`

## Output Tail (<= 45 lines)

```text
Apple clang version 15.0.0 (clang-1500.3.9.4)
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.574
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4191 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.753
R003 KILL GATE: PASS
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.574
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4191 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.753
R003 KILL GATE: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.315 s (2.46 ms/trajectory), QWC AVERAGES (24 obs) median 0.321 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.664 s for both items)
R014 TRAJECTORIES BENCH: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.320 s (2.50 ms/trajectory), QWC AVERAGES (24 obs) median 0.316 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.662 s for both items)
R014 TRAJECTORIES BENCH: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.109 s (0.85 ms/trajectory), QWC AVERAGES (24 obs) median 0.111 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.271 s for both items)
R014 TRAJECTORIES BENCH: PASS
polemos_sim probes: 13 hold, 0 broken
py_bindings checks: 149, failures: 0
```
