# Run Summary — `20261223T180723Z-laptop-01-strike-test-asan-gcc-omp`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r003-sim-pauli-engine` · **Commit:** `3e448db`
- **Exit Code:** `2` · **Walltime:** `16.59s`
- **Command:** `make all >/dev/null 2>&1; make -C sim clean >/dev/null; CC=gcc CXX=g++ make -C sim test && CC=gcc CXX=g++ make -C sim test-asan && CC=gcc CXX=g++ make -C sim bench >/dev/null && for t in 1 2 4 8 16; do ./build/bench_sim 12 8 $t; done`

## Output Tail (<= 45 lines)

```text
WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = 0.544
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.432e-14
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

--- STDERR ---
tests/bench_sim.c: In function ‘now’:
tests/bench_sim.c:44:43: error: storage size of ‘ts’ isn’t known
   44 | static double now(void) { struct timespec ts; timespec_get(&ts, TIME_UTC); return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec; }
      |                                           ^~
tests/bench_sim.c:44:47: error: implicit declaration of function ‘timespec_get’ [-Werror=implicit-function-declaration]
   44 | static double now(void) { struct timespec ts; timespec_get(&ts, TIME_UTC); return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec; }
      |                                               ^~~~~~~~~~~~
tests/bench_sim.c:44:65: error: ‘TIME_UTC’ undeclared (first use in this function)
   44 | static double now(void) { struct timespec ts; timespec_get(&ts, TIME_UTC); return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec; }
      |                                                                 ^~~~~~~~
tests/bench_sim.c:44:65: note: each undeclared identifier is reported only once for each function it appears in
tests/bench_sim.c:44:43: error: unused variable ‘ts’ [-Werror=unused-variable]
   44 | static double now(void) { struct timespec ts; timespec_get(&ts, TIME_UTC); return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec; }
      |                                           ^~
tests/bench_sim.c:44:130: error: control reaches end of non-void function [-Werror=return-type]
   44 | static double now(void) { struct timespec ts; timespec_get(&ts, TIME_UTC); return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec; }
      |                                                                                                                                  ^
cc1: all warnings being treated as errors
make: *** [Makefile:65: ../build/bench_sim] Error 1
```
