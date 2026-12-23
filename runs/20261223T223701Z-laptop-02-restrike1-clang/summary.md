# Run Summary — `20261223T223701Z-laptop-02-restrike1-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r008-alg-hhl` · **Commit:** `b64e21a`
- **Exit Code:** `0` · **Walltime:** `637.212s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && export CC=clang && make -C alg test-hhl CC=$CC 2>&1 | grep -E 'error|warning|FAIL|checks|GATE|3Q|4Q|m=1|t0=pi' ; make -C alg test-hhl-asan CC=$CC 2>&1 | grep -E 'error|ERROR|runtime|leak|FAIL|checks|GATE' ; mkdir -p build && $CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude alg/tests/test_polemos_hhl.c alg/src/vqls.c alg/src/vqe.c alg/src/skqd.c alg/src/rtqkls.c alg/src/hhl.c alg/src/qkernel.c opt/src/hyq_opt.c core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/pol_hhl_asan && build/pol_hhl_asan 2>&1 | grep -E 'BROKEN|polemos hhl|ERROR|runtime error|leak'`

## Output Tail (<= 45 lines)

```text
clang -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_hhl.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_hhl
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_hhl.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_hhl_asan
==98011==ERROR: AddressSanitizer: stack-buffer-overflow on address 0x00016d8a66e8 at pc 0x0001025595d8 bp 0x00016d8a6090 sp 0x00016d8a6088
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
polemos hhl: 171 hold, 0 broken
```
