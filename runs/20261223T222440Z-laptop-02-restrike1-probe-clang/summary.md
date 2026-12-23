# Run Summary — `20261223T222440Z-laptop-02-restrike1-probe-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r007-alg-rtqkls` · **Commit:** `cb1841b`
- **Exit Code:** `0` · **Walltime:** `3.352s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && export CC=clang && mkdir -p build && $CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude alg/tests/test_polemos_rtqkls.c alg/src/vqls.c alg/src/vqe.c alg/src/skqd.c alg/src/rtqkls.c alg/src/hhl.c alg/src/qkernel.c opt/src/hyq_opt.c core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/pol_rtqkls_asan && build/pol_rtqkls_asan 2>&1 | grep -E 'BROKEN|polemos rtqkls|ERROR|runtime error|leak'`

## Output Tail (<= 45 lines)

```text
BROKEN alg/tests/test_polemos_rtqkls.c:354: steps=1 Hadamard-test S/H/M vs exact <psi_j|O|psi_k> max err 8.549e-01
BROKEN alg/tests/test_polemos_rtqkls.c:354: steps=2 Hadamard-test S/H/M vs exact <psi_j|O|psi_k> max err 8.284e-01
BROKEN alg/tests/test_polemos_rtqkls.c:354: steps=3 Hadamard-test S/H/M vs exact <psi_j|O|psi_k> max err 8.326e-01
BROKEN alg/tests/test_polemos_rtqkls.c:354: steps=4 Hadamard-test S/H/M vs exact <psi_j|O|psi_k> max err 8.292e-01
BROKEN alg/tests/test_polemos_rtqkls.c:389: non-Z commuting stabilizer A: Toeplitz 1.651e-11 vs full 9.302e-12 (rep 0.000e+00)
BROKEN alg/tests/test_polemos_rtqkls.c:633: QWC shot solve: true_res 5.391e-02, rep.error 0.000e+00, flags 0x2
BROKEN alg/tests/test_polemos_rtqkls.c:649: Honesty Rule #2 equal-K random control 2.101e-01 >= 5x * 5.391e-02 (3.9x)
BROKEN alg/tests/test_polemos_rtqkls.c:851: rank-1 overlap S (K=4 collinear eigenstates): true_res 1.519e-16, rep.error 2.788e-08
polemos rtqkls: 82 hold, 8 broken
```
