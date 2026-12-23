# Run Summary — `20261223T222125Z-laptop-01-restrike1-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r007-alg-rtqkls` · **Commit:** `cb1841b`
- **Exit Code:** `1` · **Walltime:** `177.403s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && export CC=gcc && make -C alg test-rtqkls CC=gcc 2>&1 | grep -E 'error|warning|FAIL|checks|GATE|scale|cutoff 0' ; make -C alg test-rtqkls-asan CC=gcc 2>&1 | grep -E 'error|ERROR|runtime|FAIL|checks|GATE' ; mkdir -p build && $CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude alg/tests/test_polemos_rtqkls.c alg/src/*.c opt/src/hyq_opt.c core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/pol_rtqkls_asan && build/pol_rtqkls_asan 2>&1 | grep -E "BROKEN|polemos rtqkls|ERROR|runtime error"`

## Output Tail (<= 45 lines)

```text
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_rtqkls.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_rtqkls
rtqkls scale 1e+00 : true resid 9.414122502937e-03 (reported 9.414122503228e-03)
rtqkls scale 1e-200: true resid 9.414122502938e-03 (reported 9.414122503163e-03)
rtqkls scale 1e+200: true resid 9.414122502938e-03 (reported 9.414122503299e-03)
rtqkls cutoff 0, A = diag(1, 3e-7), K = 2: true resid 2.432e-03 (reported 0.000e+00)
rtqkls checks: 95, failures: 0
R007 KILL GATE: PASS
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_rtqkls.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_rtqkls_asan
rtqkls checks: 95, failures: 0
R007 KILL GATE: PASS

--- STDERR ---
/usr/bin/ld: /tmp/cce4WAzo.o: in function `hyq_hhl_options_init':
/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/hhl.c:371: multiple definition of `hyq_hhl_options_init'; /tmp/ccujr7nH.o:/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/alg_stubs.c:17: first defined here
/usr/bin/ld: /tmp/cce4WAzo.o: in function `hyq_hhl_new':
/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/hhl.c:383: multiple definition of `hyq_hhl_new'; /tmp/ccujr7nH.o:/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/alg_stubs.c:50: first defined here
/usr/bin/ld: /tmp/ccZUf9hs.o: in function `hyq_qkernel_options_init':
/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/qkernel.c:540: multiple definition of `hyq_qkernel_options_init'; /tmp/ccujr7nH.o:/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/alg_stubs.c:28: first defined here
/usr/bin/ld: /tmp/ccZUf9hs.o: in function `hyq_qkernel_new':
/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/qkernel.c:579: multiple definition of `hyq_qkernel_new'; /tmp/ccujr7nH.o:/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/alg_stubs.c:57: first defined here
/usr/bin/ld: /tmp/ccZwIFC5.o: in function `hyq_rtqkls_options_init':
/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/rtqkls.c:349: multiple definition of `hyq_rtqkls_options_init'; /tmp/ccujr7nH.o:/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/alg_stubs.c:5: first defined here
/usr/bin/ld: /tmp/ccZwIFC5.o: in function `hyq_rtqkls_new':
/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/rtqkls.c:376: multiple definition of `hyq_rtqkls_new'; /tmp/ccujr7nH.o:/home/odanaci/hyq_work/qiskit_scaluq_c/alg/src/alg_stubs.c:44: first defined here
collect2: error: ld returned 1 exit status
```
