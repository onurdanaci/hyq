# Run Summary — `20261223T214503Z-laptop-01-strike-asan-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r007-alg-rtqkls` · **Commit:** `2878fed`
- **Exit Code:** `0` · **Walltime:** `6.518s`
- **Command:** `CCX=gcc; cd ~/hyq_work/qiskit_scaluq_c && CC=$CCX make -C alg test-rtqkls 2>&1 | grep -E "FAIL|checks|KILL|error" && CC=$CCX make -C alg test-rtqkls-asan 2>&1 | grep -E "FAIL|checks|KILL|ERROR|runtime error|error:"`

## Output Tail (<= 45 lines)

```text
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_rtqkls.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_rtqkls
src/rtqkls.c:410:30: error: ‘*’ in boolean context, suggest ‘&&’ instead [-Werror=int-in-bool-context]
cc1: all warnings being treated as errors
src/rtqkls.c:410:30: error: ‘*’ in boolean context, suggest ‘&&’ instead [-Werror=int-in-bool-context]
```
