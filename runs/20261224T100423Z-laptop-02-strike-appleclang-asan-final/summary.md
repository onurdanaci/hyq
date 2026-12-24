# Run Summary — `20261224T100423Z-laptop-02-strike-appleclang-asan-final`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r014-sim-trajectories` · **Commit:** `16af193`
- **Exit Code:** `0` · **Walltime:** `64.452s`
- **Command:** `set -o pipefail; export PATH=/usr/bin:$PATH; clang --version | head -1; rm -rf build/san_asan build/san_ubsan build/san_bench; rm -f build/test_sim build/test_sim_asan build/test_sim_ubsan build/hyq_sim.o build/libhyq_sim.a build/bench_traj build/bench_traj_asan; CC=/usr/bin/clang CXX=/usr/bin/clang++ make -C sim test 2>&1 | grep -E 'TRAJ|KILL|FAIL|checks' && CC=/usr/bin/clang CXX=/usr/bin/clang++ make -C sim test-asan 2>&1 | grep -E 'TRAJ|KILL|FAIL|ERROR|checks' && CC=/usr/bin/clang CXX=/usr/bin/clang++ make -C sim bench-traj-asan 2>&1 | grep -E '^T[12]|BENCH|ERROR' && CC=/usr/bin/clang CXX=/usr/bin/clang++ make -C sim bench-traj 2>&1 | grep -E '^T[12]|BENCH' && CC=/usr/bin/clang CXX=/usr/bin/clang++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh 2>&1 | tail -1`

## Output Tail (<= 45 lines)

```text
Apple clang version 21.0.0 (clang-2100.4.1.1)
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
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.193 s (1.51 ms/trajectory), QWC AVERAGES (24 obs) median 0.193 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.402 s for both items)
R014 TRAJECTORIES BENCH: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.056 s (0.44 ms/trajectory), QWC AVERAGES (24 obs) median 0.056 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.118 s for both items)
R014 TRAJECTORIES BENCH: PASS
polemos_sim probes: 13 hold, 0 broken
```
