# Run Summary — `20261223T222736Z-laptop-01-strike-qkernel-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r009-alg-qkernel` · **Commit:** `4a49bbf`
- **Exit Code:** `0` · **Walltime:** `8.778s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && gcc --version | head -1 && make -C alg test-qkernel CC=gcc 2>&1 | grep -E "error|warning|FAIL|checks|GATE|qkernel " ; make -C alg test-qkernel-asan CC=gcc 2>&1 | grep -E "error|ERROR|runtime|leak|FAIL|checks|GATE"`

## Output Tail (<= 45 lines)

```text
gcc (Ubuntu 11.4.0-1ubuntu1~22.04.3) 11.4.0
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_qkernel.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_qkernel
tests/test_qkernel.c:390:7: error: this ‘if’ clause does not guard... [-Werror=misleading-indentation]
cc1: all warnings being treated as errors
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_qkernel.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_qkernel_asan
tests/test_qkernel.c:390:7: error: this ‘if’ clause does not guard... [-Werror=misleading-indentation]
cc1: all warnings being treated as errors
```
