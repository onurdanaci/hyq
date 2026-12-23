# Run Summary — `20261223T222736Z-laptop-02-strike-qkernel-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r009-alg-qkernel` · **Commit:** `4a49bbf`
- **Exit Code:** `0` · **Walltime:** `5.756s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && clang --version | head -1 && make -C alg test-qkernel CC=clang 2>&1 | grep -E "error|warning|FAIL|checks|GATE|qkernel " ; make -C alg test-qkernel-asan CC=clang 2>&1 | grep -E "error|ERROR|runtime|leak|FAIL|checks|GATE"`

## Output Tail (<= 45 lines)

```text
Homebrew clang version 23.1.7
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
qkernel FIDELITY n_q=11 COUNTS: K01 0.9910 vs exact 0.9895 (sd 0.0016)
qkernel PROJECTED GRAM fmB gamma=0.7: max |K - exact| = 0.000e+00  items 18
qkernel FIDELITY^2 SVM  circle r^2=0.5            : test acc 0.9933 (train err 0.0000) | classical RBF 1.0000, linear 0.5933
qkernel PROJECTED  SVM  circle r^2=0.5            : test acc 0.9867 (train err 0.0000) | classical RBF 0.9800, linear 0.6267
qkernel FIDELITY^2 SVM  XOR sign(x0 x1)           : test acc 0.9933 (train err 0.0000) | classical RBF 0.9867, linear 0.4867
qkernel PROJECTED  SVM  XOR sign(x0 x1)           : test acc 0.9933 (train err 0.0000) | classical RBF 1.0000, linear 0.6733
qkernel FIDELITY^2 KRR  sin(1.5x0)cos(x1)+.3x0x1  : test RMSE 0.0050 (train RMSE 0.0036) | classical RBF 0.0017, linear 0.1246
qkernel PROJECTED  KRR  sin(1.5x0)cos(x1)+.3x0x1  : test RMSE 0.0050 (train RMSE 0.0024) | classical RBF 0.0016, linear 0.1458
qkernel checks: 161, failures: 0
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
qkernel checks: 161, failures: 0
R009 KILL GATE: PASS
```
