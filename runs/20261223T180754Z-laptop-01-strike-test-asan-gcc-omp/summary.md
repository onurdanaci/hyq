# Run Summary — `20261223T180754Z-laptop-01-strike-test-asan-gcc-omp`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r003-sim-pauli-engine` · **Commit:** `3e448db`
- **Exit Code:** `0` · **Walltime:** `52.813s`
- **Command:** `make all >/dev/null 2>&1; make -C sim clean >/dev/null; CC=gcc CXX=g++ make -C sim test && CC=gcc CXX=g++ make -C sim test-asan && CC=gcc CXX=g++ make -C sim bench >/dev/null && for t in 1 2 4 8 16; do echo threads=$t; ./build/bench_sim 12 8 $t; done && ./build/bench_sim 13 8 0`

## Output Tail (<= 45 lines)

```text
sim checks: 8959, failures: 0
R003 KILL GATE: PASS
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/sim'
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/sim'
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -fopenmp -I../include -c src/hyq_sim.cpp -o ../build/san_asan/hyq_sim.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c tests/test_sim.c -o ../build/san_asan/test_sim.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c ../core/src/hyq_run.c -o ../build/san_asan/hyq_run.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c ../core/src/ref_sim.c -o ../build/san_asan/ref_sim.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -fsanitize=address,undefined -I../include -c ../core/src/wrappers.c -o ../build/san_asan/wrappers.o
g++ -fsanitize=address,undefined -fopenmp ../build/san_asan/*.o -lm -o ../build/test_sim_asan
../build/test_sim_asan
CP_STRICT: HYQ_E_CALIBRATION: Q1 eps1=1.000e-05 below relaxation floor 7.037e-03 (CP_STRICT); Q4 eps1=2.000e-05 below relaxation floor 5.674e-03 (CP_STRICT)
noiseless: NATIVE_SV vs ref_sim max |dpsi| = 5.551e-16; SV/PTM/DM <P> vs ref = 5.773e-15
fused ops fold=1: kind1=6 kind2=4 kind3=0 passes=1 (native ops 7)
fused ops fold=3: kind1=6 kind2=4 kind3=0 passes=1 (native ops 19)
fused ops fold=5: kind1=6 kind2=4 kind3=0 passes=1 (native ops 31)
readout: hyq_readout_fix_new(sim) vs readout-free sim max err = 1.221e-15
WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = 0.544
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.432e-14
sim checks: 8959, failures: 0
R003 KILL GATE: PASS
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/sim'
threads=1
PTM_PAULI n=12 layers=8 fold=1: status=0 native2q=44 fused kind1=90 kind2=44 kind3=0 passes=8  1.299 s  <Z0Z1>=0.188355
PTM_PAULI n=12 layers=8 fold=3: status=0 native2q=132 fused kind1=90 kind2=44 kind3=0 passes=8  1.301 s  <Z0Z1>=0.161686
PTM_PAULI n=12 layers=8 fold=5: status=0 native2q=220 fused kind1=90 kind2=44 kind3=0 passes=8  1.306 s  <Z0Z1>=0.138792
threads=2
PTM_PAULI n=12 layers=8 fold=1: status=0 native2q=44 fused kind1=90 kind2=44 kind3=0 passes=8  0.736 s  <Z0Z1>=0.188355
PTM_PAULI n=12 layers=8 fold=3: status=0 native2q=132 fused kind1=90 kind2=44 kind3=0 passes=8  0.730 s  <Z0Z1>=0.161686
PTM_PAULI n=12 layers=8 fold=5: status=0 native2q=220 fused kind1=90 kind2=44 kind3=0 passes=8  0.740 s  <Z0Z1>=0.138792
threads=4
PTM_PAULI n=12 layers=8 fold=1: status=0 native2q=44 fused kind1=90 kind2=44 kind3=0 passes=8  0.506 s  <Z0Z1>=0.188355
PTM_PAULI n=12 layers=8 fold=3: status=0 native2q=132 fused kind1=90 kind2=44 kind3=0 passes=8  0.507 s  <Z0Z1>=0.161686
PTM_PAULI n=12 layers=8 fold=5: status=0 native2q=220 fused kind1=90 kind2=44 kind3=0 passes=8  0.507 s  <Z0Z1>=0.138792
threads=8
PTM_PAULI n=12 layers=8 fold=1: status=0 native2q=44 fused kind1=90 kind2=44 kind3=0 passes=8  0.433 s  <Z0Z1>=0.188355
PTM_PAULI n=12 layers=8 fold=3: status=0 native2q=132 fused kind1=90 kind2=44 kind3=0 passes=8  0.436 s  <Z0Z1>=0.161686
PTM_PAULI n=12 layers=8 fold=5: status=0 native2q=220 fused kind1=90 kind2=44 kind3=0 passes=8  0.420 s  <Z0Z1>=0.138792
threads=16
PTM_PAULI n=12 layers=8 fold=1: status=0 native2q=44 fused kind1=90 kind2=44 kind3=0 passes=8  0.450 s  <Z0Z1>=0.188355
PTM_PAULI n=12 layers=8 fold=3: status=0 native2q=132 fused kind1=90 kind2=44 kind3=0 passes=8  0.452 s  <Z0Z1>=0.161686
PTM_PAULI n=12 layers=8 fold=5: status=0 native2q=220 fused kind1=90 kind2=44 kind3=0 passes=8  0.451 s  <Z0Z1>=0.138792
PTM_PAULI n=13 layers=8 fold=1: status=0 native2q=48 fused kind1=97 kind2=48 kind3=0 passes=11  2.117 s  <Z0Z1>=0.188355
PTM_PAULI n=13 layers=8 fold=3: status=0 native2q=144 fused kind1=97 kind2=48 kind3=0 passes=11  2.114 s  <Z0Z1>=0.161686
PTM_PAULI n=13 layers=8 fold=5: status=0 native2q=240 fused kind1=97 kind2=48 kind3=0 passes=11  2.130 s  <Z0Z1>=0.138792
```
