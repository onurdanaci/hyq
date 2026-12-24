# Run Summary — `20261224T100423Z-laptop-01-strike-gcc-omp-asan-final`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r014-sim-trajectories` · **Commit:** `16af193`
- **Exit Code:** `0` · **Walltime:** `274.464s`
- **Command:** `set -o pipefail; gcc --version | head -1; nproc; rm -rf build/san_asan build/san_ubsan build/san_bench; rm -f build/test_sim build/test_sim_asan build/hyq_sim.o build/libhyq_sim.a build/bench_traj build/bench_traj_asan; CC=gcc CXX=g++ make -C sim test 2>&1 | grep -E 'TRAJ|KILL|FAIL|OpenMP|checks' && CC=gcc CXX=g++ make -C sim test-asan 2>&1 | grep -E 'TRAJ|KILL|FAIL|ERROR|leak|checks' && CC=gcc CXX=g++ make -C sim bench-traj 2>&1 | grep -E '^T[12]|BENCH' && CC=gcc CXX=g++ make -C sim bench-traj-asan 2>&1 | grep -E '^T[12]|BENCH|ERROR' && ./build/bench_traj 1 --nq 22 | grep -E '^T[12]' && ./build/bench_traj 1 --nq 24 | grep -E '^T[12]' && CC=gcc CXX=g++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh 2>&1 | tail -1 && make test-py 2>&1 | tail -1 && LD_LIBRARY_PATH=build python3 -I build_py_traj_smoke.py`

## Output Tail (<= 45 lines)

```text
gcc (Ubuntu 11.4.0-1ubuntu1~22.04.5) 11.4.0
16
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.068
TRAJECTORIES adjacent tail COUNTS items {none, H, SDG H} vs DENSITY_MAT: min chi2 p = 0.413
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4227 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.879
sim checks: 48528, failures: 0
R003 KILL GATE: PASS
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.068
TRAJECTORIES adjacent tail COUNTS items {none, H, SDG H} vs DENSITY_MAT: min chi2 p = 0.413
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4227 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.879
sim checks: 48528, failures: 0
R003 KILL GATE: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.224 s (1.75 ms/trajectory), QWC AVERAGES (24 obs) median 0.217 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.378 s for both items)
R014 TRAJECTORIES BENCH: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.897 s (7.01 ms/trajectory), QWC AVERAGES (24 obs) median 0.897 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 3.085 s for both items)
R014 TRAJECTORIES BENCH: PASS
T1 22Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 5.242 s (40.95 ms/trajectory), QWC AVERAGES (29 obs) median 5.262 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 7.842 s for both items)
T1 24Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 10.291 s (80.40 ms/trajectory), QWC AVERAGES (32 obs) median 10.287 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 32.109 s for both items)
polemos_sim probes: 13 hold, 0 broken
py_bindings checks: 149, failures: 0
py HHL via real Compiler on synthetic-heron-14q, TRAJECTORIES 20k shots vs DENSITY_MAT exact: |d p_succ| 0.0020 (0.1505 vs 0.1484; sampled-PTM seed sd 0.001)
PY TRAJECTORIES SMOKE: PASS
```
