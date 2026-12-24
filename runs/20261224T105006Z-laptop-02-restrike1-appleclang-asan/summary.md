# Run Summary — `20261224T105006Z-laptop-02-restrike1-appleclang-asan`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r014-sim-trajectories` · **Commit:** `29ba01e`
- **Exit Code:** `0` · **Walltime:** `68.979s`
- **Command:** `set -o pipefail; export PATH=/usr/bin:$PATH; clang --version | head -1; rm -rf build/san_asan build/san_ubsan build/san_bench build/polemos_r014; rm -f build/test_sim build/test_sim_asan build/hyq_sim.o build/libhyq_sim.a build/bench_traj build/bench_traj_asan; CC=/usr/bin/clang CXX=/usr/bin/clang++ POLEMOS_SAN=address,undefined sh run_r014_probe.sh 2>&1 | tail -5 && CC=/usr/bin/clang CXX=/usr/bin/clang++ make -C sim test 2>&1 | grep -E 'TRAJ|KILL|FAIL|checks' && CC=/usr/bin/clang CXX=/usr/bin/clang++ make -C sim test-asan 2>&1 | grep -E 'TRAJ|KILL|FAIL|ERROR|checks' && CC=/usr/bin/clang CXX=/usr/bin/clang++ make -C sim bench-traj-asan 2>&1 | grep -E '^T[12]|BENCH|ERROR' && CC=/usr/bin/clang CXX=/usr/bin/clang++ make -C sim bench-traj 2>&1 | grep -E '^T[12]|BENCH' && CC=/usr/bin/clang CXX=/usr/bin/clang++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh 2>&1 | tail -1`

## Output Tail (<= 45 lines)

```text
Apple clang version 21.0.0 (clang-2100.4.1.1)
[P1 tj_chan Bell T1] DM <ZZ>=0.50000 | TRAJ QWC=0.50670 (sd=0.0061) | Bern=0.50560 (sd=0.0061) | P(00)=0.62550 (exact 0.62500)
[P2 analytic_shots trace loss] DM <Z0>=0.99999 | TRAJ analytic <Z0>=1.00000 (sd=0.00001)
[P3 tj_kraus 1Q DIRECT_PTM] DM <ZZ>=0.25000 | TRAJ <ZZ>=0.25340 (sd=0.0068)
[P4 Trap #33 subnormal Jacobi 1Q DIRECT_PTM] DM <X0>=0.18993 | TRAJ <X0>=0.19950 (sd=0.0069)
POLEMOS R014 PROBE: PASS (0/4 failed)
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.547
TRAJECTORIES adjacent tail COUNTS items {none, H, SDG H} vs DENSITY_MAT: min chi2 p = 0.316
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES Bell pair with O(1) per-wire jump rates (QWC / analytic / COUNTS, 2 noise configs): parity ok, min chi2 p = 0.670
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4239 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.871
sim checks: 48552, failures: 0
R003 KILL GATE: PASS
TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok
TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = 0.547
TRAJECTORIES adjacent tail COUNTS items {none, H, SDG H} vs DENSITY_MAT: min chi2 p = 0.316
TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise identical
TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise identical
TRAJECTORIES Bell pair with O(1) per-wire jump rates (QWC / analytic / COUNTS, 2 noise configs): parity ok, min chi2 p = 0.670
TRAJECTORIES parity: 18 configs x fold{1,3} (36 runs), 4239 comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = 0.871
sim checks: 48552, failures: 0
R003 KILL GATE: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.192 s (1.50 ms/trajectory), QWC AVERAGES (24 obs) median 0.192 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.403 s for both items)
R014 TRAJECTORIES BENCH: PASS
T1 18Q, 60 gates (CORRELATED_DEPOL, exact twirl, idles, readout), 128 trajectories, default threads: COUNTS median 0.057 s (0.44 ms/trajectory), QWC AVERAGES (24 obs) median 0.057 s
T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise identical (nthreads 1: 0.119 s for both items)
R014 TRAJECTORIES BENCH: PASS
polemos_sim probes: 13 hold, 0 broken
```
