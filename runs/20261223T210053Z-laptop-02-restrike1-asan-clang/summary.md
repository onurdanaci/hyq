# Run Summary — `20261223T210053Z-laptop-02-restrike1-asan-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r006-alg-vqe-skqd` · **Commit:** `7a9ce45`
- **Exit Code:** `0` · **Walltime:** `12.311s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:$PATH; CCX=clang; cd ~/hyq_work/qiskit_scaluq_c && CC=$CCX make -C alg test-vqe-skqd 2>&1 | grep -E "^skqd 12Q|checks|KILL|error" && CC=$CCX make -C alg test-vqe-skqd-asan 2>&1 | grep -E "checks|KILL|ERROR|runtime error|error:" && cd alg && $CCX -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -DPOLEMOS_TEST_NULL_ERROR -I../include tests/test_polemos_vqe_skqd.c src/vqls.c src/vqe.c src/skqd.c src/alg_stubs.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/tpvs_asan && ../build/tpvs_asan 2>&1 | tail -3`

## Output Tail (<= 45 lines)

```text
clang -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_vqe_skqd.c src/vqls.c src/vqe.c src/skqd.c src/alg_stubs.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_vqe_skqd
skqd 12Q t-V chain (sector 924, V=10): E0 -2.63420079 | SKQD -2.63401549 |S| 438 err 1.853e-04 Ha resid 7.18e-02 | equal-|S| random control (with b_ref) mean err 1.156e+00 (6237x)
vqe+skqd checks: 73, failures: 0
R006 KILL GATE: PASS
vqe+skqd checks: 73, failures: 0
R006 KILL GATE: PASS
polemos vqe+skqd checks: 33, failures: 0
```
