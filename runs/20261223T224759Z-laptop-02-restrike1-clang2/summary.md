# Run Summary — `20261223T224759Z-laptop-02-restrike1-clang2`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r008-alg-hhl` · **Commit:** `b64e21a`
- **Exit Code:** `0` · **Walltime:** `9.234s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/coreutils/libexec/gnubin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && export CC=clang && timeout 300 make -C alg test-hhl CC=$CC 2>&1 | grep -E 'error|warning|FAIL|checks|GATE|3Q|4Q|m=1|t0=pi' ; timeout 300 make -C alg test-hhl-asan CC=$CC 2>&1 | grep -E 'error|ERROR|runtime|leak|FAIL|checks|GATE' ; mkdir -p build && $CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude alg/tests/test_polemos_hhl.c alg/src/vqls.c alg/src/vqe.c alg/src/skqd.c alg/src/rtqkls.c alg/src/hhl.c alg/src/qkernel.c opt/src/hyq_opt.c core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/pol_hhl_asan && build/pol_hhl_asan 2>&1 | grep -E 'BROKEN|polemos hhl|ERROR|runtime error|leak'`

## Output Tail (<= 45 lines)

```text
hhl off-grid {1.3,2.7} t0=pi/4 m=4: fidelity 0.986814  p_succ 0.201207 (theory 0.170469)  error 7.400e-02
hhl off-grid {1.3,2.7} t0=pi/4 m=5: fidelity 0.999979  p_succ 0.175232 (theory 0.170469)  error 1.102e-02
hhl off-grid {1.3,2.7} t0=pi/4 m=6: fidelity 0.999860  p_succ 0.177991 (theory 0.170469)  error 1.228e-02
hhl depolarizing p=0e+00 (0.00 err/trajectory): fidelity 0.999968  p_succ 0.165619  error 8.125e-05  flags 0x3
hhl depolarizing p=1e-05 (0.03 err/trajectory): fidelity 0.999961  p_succ 0.165851  error 1.584e-02  flags 0x1
hhl depolarizing p=3e-05 (0.09 err/trajectory): fidelity 0.999939  p_succ 0.166500  error 3.655e-02  flags 0x1
hhl depolarizing p=1e-04 (0.30 err/trajectory): fidelity 0.998758  p_succ 0.172607  error 1.739e-01  flags 0x1
hhl depolarizing p=3e-04 (0.90 err/trajectory): fidelity 0.991252  p_succ 0.191124  error 4.158e-01  flags 0x1
hhl depolarizing p=1e-03 (3.01 err/trajectory): fidelity 0.640975  p_succ 0.227208  error 6.477e-01  flags 0x1
hhl checks: 202, failures: 0
R008 KILL GATE: PASS
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_hhl.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_hhl_asan
hhl commuting exact            : fidelity 1.000000000000000  p_succ 0.104663868470205 (theory 0.104663868470205)  error 8.882e-16
hhl 1Q SPD {1,2}               n_tot=4 m=2 steps=8   shots=0    : fidelity 0.999996  p_succ 0.272163 (theory 0.272413)  error 1.222e-06  items 1
hhl 1Q SPD {1,2}               n_tot=4 m=2 steps=8   shots=4000 : fidelity 0.999724  p_succ 0.265500 (theory 0.272413)  error 3.113e-03  items 3
hhl 1Q indefinite {-1,2}       n_tot=4 m=2 steps=8   shots=0    : fidelity 0.997044  p_succ 0.271111 (theory 0.272413)  error 1.015e-03  items 1
hhl 1Q indefinite {-1,2}       n_tot=4 m=2 steps=8   shots=4000 : fidelity 0.997028  p_succ 0.264750 (theory 0.272413)  error 0.000e+00  items 3
hhl 2Q SPD {1,2,3,4}           n_tot=6 m=3 steps=8   shots=0    : fidelity 0.999968  p_succ 0.165619 (theory 0.163982)  error 8.125e-05  items 1
hhl 2Q SPD {1,2,3,4}           n_tot=6 m=3 steps=8   shots=4000 : fidelity 0.999625  p_succ 0.163917 (theory 0.163982)  error 0.000e+00  items 9
hhl 2Q indefinite {-2,-1,1,3}  n_tot=6 m=3 steps=8   shots=0    : fidelity 0.999604  p_succ 0.319842 (theory 0.319025)  error 4.805e-04  items 1
hhl 2Q indefinite {-2,-1,1,3}  n_tot=6 m=3 steps=8   shots=4000 : fidelity 0.999632  p_succ 0.318000 (theory 0.319025)  error 7.509e-03  items 9
hhl 2Q SPD {2,3,5,7}           n_tot=7 m=4 steps=16  shots=0    : fidelity 0.999999  p_succ 0.202378 (theory 0.202123)  error 3.598e-06  items 1
hhl 2Q SPD {2,3,5,7}           n_tot=7 m=4 steps=16  shots=4000 : fidelity 0.999305  p_succ 0.202056 (theory 0.202123)  error 0.000e+00  items 9
hhl 2Q indefinite {-5,-2,3,6}  n_tot=7 m=4 steps=16  shots=0    : fidelity 0.999966  p_succ 0.290087 (theory 0.290123)  error 2.281e-04  items 1
hhl 2Q indefinite {-5,-2,3,6}  n_tot=7 m=4 steps=16  shots=4000 : fidelity 0.999774  p_succ 0.288222 (theory 0.290123)  error 9.802e-03  items 9
hhl off-grid {1.3,2.7} m=2     : fidelity 0.655410  p_succ 0.830206 (theory 0.170469)  error 6.327e-02
hhl off-grid {1.3,2.7} m=3     : fidelity 0.999933  p_succ 0.207895 (theory 0.170469)  error 4.075e-02
hhl off-grid {1.3,2.7} m=4     : fidelity 0.999206  p_succ 0.197680 (theory 0.170469)  error 3.160e-02
hhl off-grid {1.3,2.7} m=5     : fidelity 0.998978  p_succ 0.195607 (theory 0.170469)  error 3.002e-02
hhl 3Q SPD {1..7}              n_tot=8 m=4 steps=16  shots=0    : fidelity 1.000000  p_succ 0.038445 (theory 0.038442)  error 1.853e-07  items 1
hhl 3Q SPD {1..7}              n_tot=8 m=4 steps=16  shots=4000 : fidelity 0.994702  p_succ 0.038667 (theory 0.038442)  error 0.000e+00  items 27
hhl 4Q SPD {1..7}              n_tot=9 m=4 steps=16  shots=0    : fidelity 1.000000  p_succ 0.038400 (theory 0.038403)  error 8.162e-08  items 1
hhl off-grid {1.3,2.7} t0=pi/4 m=3: fidelity 0.999933  p_succ 0.207895 (theory 0.170469)  error 4.075e-02
hhl off-grid {1.3,2.7} t0=pi/4 m=4: fidelity 0.986814  p_succ 0.201207 (theory 0.170469)  error 7.400e-02
hhl off-grid {1.3,2.7} t0=pi/4 m=5: fidelity 0.999979  p_succ 0.175232 (theory 0.170469)  error 1.102e-02
hhl off-grid {1.3,2.7} t0=pi/4 m=6: fidelity 0.999860  p_succ 0.177991 (theory 0.170469)  error 1.228e-02
hhl depolarizing p=0e+00 (0.00 err/trajectory): fidelity 0.999968  p_succ 0.165619  error 8.125e-05  flags 0x3
hhl depolarizing p=1e-05 (0.03 err/trajectory): fidelity 0.999961  p_succ 0.165851  error 1.584e-02  flags 0x1
hhl depolarizing p=3e-05 (0.09 err/trajectory): fidelity 0.999939  p_succ 0.166500  error 3.655e-02  flags 0x1
hhl depolarizing p=1e-04 (0.30 err/trajectory): fidelity 0.998758  p_succ 0.172607  error 1.739e-01  flags 0x1
hhl depolarizing p=3e-04 (0.90 err/trajectory): fidelity 0.991252  p_succ 0.191124  error 4.158e-01  flags 0x1
hhl depolarizing p=1e-03 (3.01 err/trajectory): fidelity 0.640975  p_succ 0.227208  error 6.477e-01  flags 0x1
hhl checks: 202, failures: 0
R008 KILL GATE: PASS
polemos hhl: 171 hold, 0 broken
```
