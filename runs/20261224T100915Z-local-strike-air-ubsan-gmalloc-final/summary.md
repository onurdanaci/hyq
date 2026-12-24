# Run Summary — `20261224T100915Z-local-strike-air-ubsan-gmalloc-final`

- **Target:** `local` (`localhost`)
- **Round:** `r014-sim-trajectories` · **Commit:** `16af193`
- **Exit Code:** `0` · **Walltime:** `277.811s`
- **Command:** `set -o pipefail; clang --version | head -1; make -C sim test 2>&1 | grep -E 'TRAJ|KILL|FAIL|checks' && make -C sim test-ubsan >/dev/null 2>&1 && DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 ./build/test_sim_ubsan 2>&1 | grep -E 'TRAJ|KILL|FAIL|runtime error|checks' && make -C sim bench-traj-ubsan 2>&1 | grep -E '^T[12]|BENCH|runtime error' && DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 ./build/bench_traj_ubsan 2>&1 | grep -E '^T[12]|BENCH|runtime error' && make -C sim bench-traj 2>&1 | grep -E '^T[12]|BENCH' && sh sim/tests/run_polemos_sim.sh 2>&1 | tail -1 && make test-py 2>&1 | tail -1 && DYLD_LIBRARY_PATH=build python3 -I /private/tmp/claude-501/s/305095304063/scratchpad/py_traj_smoke.py`

## Output Tail (<= 45 lines)

```text
Apple clang version 15.0.0 (clang-1500.3.9.4)
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.574
TRAJECTORIES adjacent tail COUNTS items {none, H, SDG H} vs DENSITY_MAT: min chi2 p = 0.316
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4227 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.871
sim checks: 48528, failures: 0
R003 KILL GATE: PASS
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.574
TRAJECTORIES adjacent tail COUNTS items {none, H, SDG H} vs DENSITY_MAT: min chi2 p = 0.316
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4227 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.871
sim checks: 48528, failures: 0
R003 KILL GATE: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.313 s (2.44 ms/trajectory), QWC AVERAGES (24 obs) median 0.312 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.656 s for both items)
R014 TRAJECTORIES BENCH: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.312 s (2.44 ms/trajectory), QWC AVERAGES (24 obs) median 0.313 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.651 s for both items)
R014 TRAJECTORIES BENCH: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.107 s (0.84 ms/trajectory), QWC AVERAGES (24 obs) median 0.107 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.225 s for both items)
R014 TRAJECTORIES BENCH: PASS
polemos_sim probes: 13 hold, 0 broken
py_bindings checks: 149, failures: 0
py HHL via real Compiler on synthetic-heron-14q, TRAJECTORIES 20k shots vs DENSITY_MAT exact: |d p_succ| 0.0020 (0.1505 vs 0.1484; sampled-PTM seed sd 0.001)
PY TRAJECTORIES SMOKE: PASS
```
