# Run Summary — `20261223T214730Z-laptop-01-strike-asan-gcc2`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r007-alg-rtqkls` · **Commit:** `2878fed`
- **Exit Code:** `0` · **Walltime:** `165.066s`
- **Command:** `CCX=gcc; cd ~/hyq_work/qiskit_scaluq_c && CC=$CCX make -C alg test-rtqkls 2>&1 | grep -E "FAIL|checks|KILL|error" && CC=$CCX make -C alg test-rtqkls-asan 2>&1 | grep -E "FAIL|checks|KILL|ERROR|runtime error|error:"`

## Output Tail (<= 45 lines)

```text
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_rtqkls.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_rtqkls
rtqkls checks: 87, failures: 0
R007 KILL GATE: PASS
rtqkls checks: 87, failures: 0
R007 KILL GATE: PASS
```
