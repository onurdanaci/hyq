# Run Summary — `20261223T195355Z-laptop-01-restrike2-asan-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r003-sim-pauli-engine` · **Commit:** `b96dd8d`
- **Exit Code:** `2` · **Walltime:** `24.684s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && make -C core >/dev/null && make -C sim clean >/dev/null; CC=gcc CXX=g++ make -C sim test && CC=gcc CXX=g++ make -C sim test-asan && CXX=g++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh`

## Output Tail (<= 45 lines)

```text
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/sim'
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c tests/test_sim.c -o ../build/test_sim.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O3 -fopenmp -I../include -c src/hyq_sim.cpp -o ../build/hyq_sim.o
ar rcs ../build/libhyq_sim.a ../build/hyq_sim.o
g++ -fopenmp ../build/test_sim.o ../build/libhyq_sim.a ../build/libhyq_core.a -lm -o ../build/test_sim
../build/test_sim
CP_STRICT: HYQ_E_CALIBRATION: Q1 eps1=1.000e-05 below relaxation floor 7.037e-03 (CP_STRICT); Q4 eps1=2.000e-05 below relaxation floor 5.674e-03 (CP_STRICT)
noiseless: NATIVE_SV vs ref_sim max |dpsi| = 5.551e-16; SV/PTM/DM <P> vs ref = 5.773e-15
fused ops fold=1: kind1=6 kind2=4 kind3=0 passes=1 (native ops 7)
fused ops fold=3: kind1=6 kind2=4 kind3=0 passes=1 (native ops 19)
fused ops fold=5: kind1=6 kind2=4 kind3=0 passes=1 (native ops 31)
readout: hyq_readout_fix_new(sim) vs readout-free sim max err = 1.776e-15
WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = 0.544
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.243e-14
sim checks: 8977, failures: 0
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
readout: hyq_readout_fix_new(sim) vs readout-free sim max err = 1.776e-15
WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = 0.544
parity sweep: 108 noise configs x fold{1,3,5} x 30 observables, worst |PTM-DM| = 1.243e-14
sim checks: 8977, failures: 0
R003 KILL GATE: PASS
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/sim'

--- STDERR ---
make: *** No targets specified and no makefile found.  Stop.
sim/tests/run_polemos_sim.sh: 11: clang: not found
```
