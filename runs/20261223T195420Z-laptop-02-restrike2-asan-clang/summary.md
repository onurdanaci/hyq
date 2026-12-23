# Run Summary — `20261223T195420Z-laptop-02-restrike2-asan-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r003-sim-pauli-engine` · **Commit:** `b96dd8d`
- **Exit Code:** `1` · **Walltime:** `11.544s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && export PATH=/opt/homebrew/opt/llvm/bin:$PATH && make -C core >/dev/null && make -C sim clean >/dev/null; CC=clang CXX=clang++ make -C sim test && CC=clang CXX=clang++ make -C sim test-asan && CXX=clang++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh`

## Output Tail (<= 45 lines)

```text
../build/test_sim
CP_STRICT: HYQ_E_CALIBRATION: Q1 eps1=1.000e-05 below relaxation floor 7.037e-03 (CP_STRICT); Q4 eps1=2.000e-05 below relaxation floor 5.674e-03 (CP_STRICT)
noiseless: NATIVE_SV vs ref_sim max |dpsi| = 5.551e-16; SV/PTM/DM <P> vs ref = 5.995e-15
fused ops fold=1: kind1=6 kind2=4 kind3=0 passes=1 (native ops 7)
fused ops fold=3: kind1=6 kind2=4 kind3=0 passes=1 (native ops 19)
fused ops fold=5: kind1=6 kind2=4 kind3=0 passes=1 (native ops 31)
readout: hyq_readout_fix_new(sim) vs readout-free sim max err = 1.554e-15
WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = 0.808
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.088e-14
sim checks: 8977, failures: 0
R003 KILL GATE: PASS
clang++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -fopenmp -I../include -c src/hyq_sim.cpp -o ../build/san_asan/hyq_sim.o
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c tests/test_sim.c -o ../build/san_asan/test_sim.o
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c ../core/src/hyq_run.c -o ../build/san_asan/hyq_run.o
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c ../core/src/ref_sim.c -o ../build/san_asan/ref_sim.o
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c ../core/src/wrappers.c -o ../build/san_asan/wrappers.o
clang++ -fsanitize=address,undefined -fopenmp ../build/san_asan/*.o -lm -o ../build/test_sim_asan
../build/test_sim_asan
CP_STRICT: HYQ_E_CALIBRATION: Q1 eps1=1.000e-05 below relaxation floor 7.037e-03 (CP_STRICT); Q4 eps1=2.000e-05 below relaxation floor 5.674e-03 (CP_STRICT)
noiseless: NATIVE_SV vs ref_sim max |dpsi| = 5.551e-16; SV/PTM/DM <P> vs ref = 5.995e-15
fused ops fold=1: kind1=6 kind2=4 kind3=0 passes=1 (native ops 7)
fused ops fold=3: kind1=6 kind2=4 kind3=0 passes=1 (native ops 19)
fused ops fold=5: kind1=6 kind2=4 kind3=0 passes=1 (native ops 31)
readout: hyq_readout_fix_new(sim) vs readout-free sim max err = 1.554e-15
WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = 0.808
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.088e-14
sim checks: 8977, failures: 0
R003 KILL GATE: PASS
HOLDS  P01_kraus_t2_eq_2t1                  T2=2*T1 Kraus stable (PTM=-0.999999999998 DM=-0.999999999998)
HOLDS  P02_overrot_neg_zero_denom           overrot denom<=0 and non-monotone rescale OK
HOLDS  P03_twirl_samples_honesty_cost       twirl_samples cost and req.id refresh OK
HOLDS  P04_huge_shots_quote_vs_run          huge shots handled consistently (quote -1, run -1)
HOLDS  P05_malformed_csr_and_layout         malformed CSR and duplicate layout rejected
HOLDS  P06_nonfinite_angle_and_temp         non-finite angle and temperature_k rejected
HOLDS  P07_first_principles_anchor          closed-form DEPOL-THERMAL diff 2.779e-03 & non-CP Q0 check OK
HOLDS  P08_fusion_and_rzz_rebind            reversed CX + idle + RZZ CSR rebind diff 3.33e-16 (1 compile/backend)
HOLDS  P09_spectators_and_cache_blocks      9Q spectator + k={1,2,3,5,10} diff 3.33e-16
HOLDS  P10_var_cancel_and_sv_share          diagonal variance accurate (2.439e-04 vs 2.441e-04)
HOLDS  P11_kraus_dephasing_overflow_nan     long dephasing idle (370us, 400us) finite and PTM==DM <= 1e-12
HOLDS  P12_native_ang_base_int32_overflow   ang_base=INT32_MAX cleanly rejected without overflow
BUG    P13_2q_long_gate_divzero_nan         (c) asymmetric LOCAL_DEPOL reachable case failed
polemos_sim probes: 12 hold, 1 broken

--- STDERR ---
make: *** No targets specified and no makefile found.  Stop.
```
