# Run Summary — `20261223T204529Z-laptop-02-restrike1-asan-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r005-alg-vqls` · **Commit:** `abf4c22`
- **Exit Code:** `0` · **Walltime:** `21.026s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:$PATH; CCX=clang; cd ~/hyq_work/qiskit_scaluq_c && CC=$CCX make -C alg test-vqls 2>&1 | grep -E "vqls checks|KILL" && CC=$CCX make -C alg test-vqls-asan 2>&1 | grep -E "vqls checks|KILL|ERROR|runtime error" && cd alg && $CCX -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_polemos_vqls.c src/vqls.c src/vqe.c src/skqd.c src/alg_stubs.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/tp_vqls_asan && ../build/tp_vqls_asan 2>&1 | tail -2`

## Output Tail (<= 45 lines)

```text
vqls checks: 4778, failures: 0
R005 KILL GATE: PASS
vqls checks: 4778, failures: 0
R005 KILL GATE: PASS
polemos vqls checks: 37, failures: 0
```
