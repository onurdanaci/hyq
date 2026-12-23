# Run Summary — `20261223T230230Z-laptop-02-restrike1-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r009-alg-qkernel` · **Commit:** `7d900ef`
- **Exit Code:** `0` · **Walltime:** `9.169s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/coreutils/libexec/gnubin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && export CC=clang && timeout 500 make -C alg test-qkernel CC=$CC 2>&1 | grep -E 'error|warning|FAIL|checks|GATE|re-strike|SVM|KRR' ; timeout 500 make -C alg test-qkernel-asan CC=$CC 2>&1 | grep -E 'error|ERROR|runtime|leak|FAIL|checks|GATE' ; mkdir -p build && $CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude alg/tests/test_polemos_qkernel.c alg/src/vqls.c alg/src/vqe.c alg/src/skqd.c alg/src/rtqkls.c alg/src/hhl.c alg/src/qkernel.c opt/src/hyq_opt.c core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/pol_qk_asan && build/pol_qk_asan 2>&1 | grep -E 'BROKEN|polemos qkernel|ERROR|runtime error|leak'`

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
qkernel FIDELITY^2 SVM  circle r^2=0.5            : test acc 0.9933 (train err 0.0000) | classical RBF 1.0000, linear 0.5933
qkernel PROJECTED  SVM  circle r^2=0.5            : test acc 0.9867 (train err 0.0000) | classical RBF 0.9800, linear 0.6267
qkernel FIDELITY^2 SVM  XOR sign(x0 x1)           : test acc 0.9933 (train err 0.0000) | classical RBF 0.9867, linear 0.4867
qkernel PROJECTED  SVM  XOR sign(x0 x1)           : test acc 0.9933 (train err 0.0000) | classical RBF 1.0000, linear 0.6733
qkernel FIDELITY^2 KRR  sin(1.5x0)cos(x1)+.3x0x1  : test RMSE 0.0050 (train RMSE 0.0036) | classical RBF 0.0017, linear 0.1246
qkernel PROJECTED  KRR  sin(1.5x0)cos(x1)+.3x0x1  : test RMSE 0.0050 (train RMSE 0.0024) | classical RBF 0.0016, linear 0.1458
qkernel re-strike KRR eigen solve vs Gaussian elimination on exact K: max |dpred| = 3.564e-14
qkernel re-strike rank-4 KRR (M=7): |pred(1e-9) - pred(1e-19)| = 3.967e-07, |pred(1e-19) - pred(1e-40)| = 0.000e+00
qkernel checks: 209, failures: 0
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
qkernel checks: 209, failures: 0
R009 KILL GATE: PASS
polemos qkernel: 46 hold, 0 broken
```
