# Run Summary — `20261223T231654Z-laptop-02-restrike2-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r009-alg-qkernel` · **Commit:** `df68b0c`
- **Exit Code:** `0` · **Walltime:** `8.443s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/coreutils/libexec/gnubin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && export CC=clang && timeout 500 make -C alg test-qkernel CC=$CC 2>&1 | grep -E 'error|warning|FAIL|checks|GATE' ; timeout 500 make -C alg test-qkernel-asan CC=$CC 2>&1 | grep -E 'error|ERROR|runtime|leak|FAIL|checks|GATE' ; mkdir -p build && $CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude alg/tests/test_polemos_qkernel.c alg/src/vqls.c alg/src/vqe.c alg/src/skqd.c alg/src/rtqkls.c alg/src/hhl.c alg/src/qkernel.c opt/src/hyq_opt.c core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/pol_qk_asan && build/pol_qk_asan 2>&1 | grep -E 'BROKEN|polemos qkernel|ERROR|runtime error|leak'`

## Output Tail (<= 45 lines)

```text
clang -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_qkernel.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_qkernel
qkernel Helstrom M=2 n_q=1 n_c=1 uniform            qubits  5  outputs  4  shots 0     : max |<ZaZl> - exact| = 6.661e-16 (max |exact| 0.334)  error 0.000e+00
qkernel Helstrom M=2 n_q=1 n_c=2 w={.3,.7} y={-1,+1} qubits  7  outputs  4  shots 0     : max |<ZaZl> - exact| = 1.554e-15 (max |exact| 0.514)  error 0.000e+00
qkernel Helstrom M=2 n_q=1 n_c=1 y={-1,-1}          qubits  5  outputs  3  shots 0     : max |<ZaZl> - exact| = 2.220e-16 (max |exact| 0.731)  error 0.000e+00
qkernel Helstrom M=3 n_q=2 n_c=1 w={.2,.5,.3} (pad) qubits  8  outputs  4  shots 0     : max |<ZaZl> - exact| = 1.943e-16 (max |exact| 0.115)  error 0.000e+00
qkernel Helstrom M=4 n_q=1 n_c=2 uniform            qubits  8  outputs  4  shots 0     : max |<ZaZl> - exact| = 5.551e-16 (max |exact| 0.380)  error 0.000e+00
qkernel Helstrom M=3 n_q=2 n_c=2 predict-on-train   qubits 12  outputs  3  shots 0     : max |<ZaZl> - exact| = 1.082e-15 (max |exact| 0.330)  error 0.000e+00
qkernel Helstrom M=2 n_q=1 n_c=1 shots              qubits  5  outputs  4  shots 20000 : max |<ZaZl> - exact| = 1.360e-02 (max |exact| 0.146)  error 7.068e-03
qkernel FIDELITY GRAM fmB copies=1: max |K - exact| = 2.220e-15  error (=-lambda_min) 0.000e+00  items 28
qkernel FIDELITY GRAM fmB copies=2: max |K - exact| = 4.441e-15  error (=-lambda_min) 0.000e+00  items 28
qkernel FIDELITY GRAM shots=400: max z-score 2.48, raw -lambda_min 1.295e-02 (clip_psd 1 error 1.295e-02)
qkernel checks: 213, failures: 0
R009 KILL GATE: PASS
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_qkernel.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_qkernel_asan
qkernel Helstrom M=2 n_q=1 n_c=1 uniform            qubits  5  outputs  4  shots 0     : max |<ZaZl> - exact| = 6.661e-16 (max |exact| 0.334)  error 0.000e+00
qkernel Helstrom M=2 n_q=1 n_c=2 w={.3,.7} y={-1,+1} qubits  7  outputs  4  shots 0     : max |<ZaZl> - exact| = 1.554e-15 (max |exact| 0.514)  error 0.000e+00
qkernel Helstrom M=2 n_q=1 n_c=1 y={-1,-1}          qubits  5  outputs  3  shots 0     : max |<ZaZl> - exact| = 2.220e-16 (max |exact| 0.731)  error 0.000e+00
qkernel Helstrom M=3 n_q=2 n_c=1 w={.2,.5,.3} (pad) qubits  8  outputs  4  shots 0     : max |<ZaZl> - exact| = 1.943e-16 (max |exact| 0.115)  error 0.000e+00
qkernel Helstrom M=4 n_q=1 n_c=2 uniform            qubits  8  outputs  4  shots 0     : max |<ZaZl> - exact| = 5.551e-16 (max |exact| 0.380)  error 0.000e+00
qkernel Helstrom M=3 n_q=2 n_c=2 predict-on-train   qubits 12  outputs  3  shots 0     : max |<ZaZl> - exact| = 1.082e-15 (max |exact| 0.330)  error 0.000e+00
qkernel Helstrom M=2 n_q=1 n_c=1 shots              qubits  5  outputs  4  shots 20000 : max |<ZaZl> - exact| = 1.360e-02 (max |exact| 0.146)  error 7.068e-03
qkernel FIDELITY GRAM fmB copies=1: max |K - exact| = 2.220e-15  error (=-lambda_min) 0.000e+00  items 28
qkernel FIDELITY GRAM fmB copies=2: max |K - exact| = 4.441e-15  error (=-lambda_min) 0.000e+00  items 28
qkernel FIDELITY GRAM shots=400: max z-score 2.48, raw -lambda_min 1.295e-02 (clip_psd 1 error 1.295e-02)
qkernel checks: 213, failures: 0
R009 KILL GATE: PASS
polemos qkernel: 46 hold, 0 broken
```
