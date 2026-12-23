# Run Summary — `20261223T180652Z-laptop-02-strike-test-asan-clang21`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r003-sim-pauli-engine` · **Commit:** `3e448db`
- **Exit Code:** `0` · **Walltime:** `13.808s`
- **Command:** `make all >/dev/null 2>&1; make -C sim clean >/dev/null; make -C sim test && make -C sim test-asan && make -C sim bench`

## Output Tail (<= 45 lines)

```text
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c tests/test_sim.c -o ../build/test_sim.o
c++ -std=c++17 -pedantic -Wall -Wextra -Werror -O3  -I../include -c src/hyq_sim.cpp -o ../build/hyq_sim.o
ar rcs ../build/libhyq_sim.a ../build/hyq_sim.o
c++  ../build/test_sim.o ../build/libhyq_sim.a ../build/libhyq_core.a -lm -o ../build/test_sim
../build/test_sim
CP_STRICT: HYQ_E_CALIBRATION: Q1 eps1=1.000e-05 below relaxation floor 7.037e-03 (CP_STRICT); Q4 eps1=2.000e-05 below relaxation floor 5.674e-03 (CP_STRICT)
noiseless: NATIVE_SV vs ref_sim max |dpsi| = 5.551e-16; SV/PTM/DM <P> vs ref = 5.995e-15
fused ops fold=1: kind1=6 kind2=4 kind3=0 passes=1 (native ops 7)
fused ops fold=3: kind1=6 kind2=4 kind3=0 passes=1 (native ops 19)
fused ops fold=5: kind1=6 kind2=4 kind3=0 passes=1 (native ops 31)
readout: hyq_readout_fix_new(sim) vs readout-free sim max err = 1.332e-15
WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = 0.808
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.754e-14
sim checks: 8959, failures: 0
R003 KILL GATE: PASS
c++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined  -I../include -c src/hyq_sim.cpp -o ../build/san_asan/hyq_sim.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c tests/test_sim.c -o ../build/san_asan/test_sim.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c ../core/src/hyq_run.c -o ../build/san_asan/hyq_run.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c ../core/src/ref_sim.c -o ../build/san_asan/ref_sim.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c ../core/src/wrappers.c -o ../build/san_asan/wrappers.o
c++ -fsanitize=address,undefined  ../build/san_asan/*.o -lm -o ../build/test_sim_asan
../build/test_sim_asan
CP_STRICT: HYQ_E_CALIBRATION: Q1 eps1=1.000e-05 below relaxation floor 7.037e-03 (CP_STRICT); Q4 eps1=2.000e-05 below relaxation floor 5.674e-03 (CP_STRICT)
noiseless: NATIVE_SV vs ref_sim max |dpsi| = 5.551e-16; SV/PTM/DM <P> vs ref = 5.995e-15
fused ops fold=1: kind1=6 kind2=4 kind3=0 passes=1 (native ops 7)
fused ops fold=3: kind1=6 kind2=4 kind3=0 passes=1 (native ops 19)
fused ops fold=5: kind1=6 kind2=4 kind3=0 passes=1 (native ops 31)
readout: hyq_readout_fix_new(sim) vs readout-free sim max err = 1.332e-15
WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = 0.808
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.754e-14
sim checks: 8959, failures: 0
R003 KILL GATE: PASS
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c tests/bench_sim.c -o ../build/bench_sim.o
c++  ../build/bench_sim.o ../build/libhyq_sim.a ../build/libhyq_core.a -lm -o ../build/bench_sim
../build/bench_sim
PTM_PAULI n=12 layers=8 fold=1: status=0 native2q=44 fused kind1=90 kind2=44 kind3=0 passes=8  0.531 s  <Z0Z1>=0.188355
PTM_PAULI n=12 layers=8 fold=3: status=0 native2q=132 fused kind1=90 kind2=44 kind3=0 passes=8  0.528 s  <Z0Z1>=0.161686
PTM_PAULI n=12 layers=8 fold=5: status=0 native2q=220 fused kind1=90 kind2=44 kind3=0 passes=8  0.529 s  <Z0Z1>=0.138792
```
