# Run Summary — `20261223T181540Z-laptop-02-strike-final-asan-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r004-opt-spsa-gn` · **Commit:** `f103022`
- **Exit Code:** `0` · **Walltime:** `2.106s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && export PATH=/opt/homebrew/opt/llvm/bin:$PATH && clang --version | head -1 && make -C opt clean && CC=clang make -C opt test && CC=clang make -C opt test-asan && CC=clang make -C opt test-ubsan`

## Output Tail (<= 45 lines)

```text
gn underdetermined tiny damping m=6   n=12  kappa=1e+01   lam=1.0e-12 worst_rel=2.105e-16 worst_ulp_to_exact=0.00
gn zero Jacobian damped         m=9   n=5   kappa=1e+00   lam=7.0e-01 worst_rel=0.000e+00 worst_ulp_to_exact=0.00
gn ill-conditioned overdet      m=60  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=5.537e-12 worst_ulp_to_exact=0.00
gn ill-conditioned square       m=16  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=5.336e-12 worst_ulp_to_exact=0.50
gn ill-conditioned damped       m=60  n=16  kappa=1e+05   lam=1.0e-08 worst_rel=8.361e-13 worst_ulp_to_exact=0.00
gn ill-conditioned big          m=200 n=64  kappa=1e+05   lam=0.0e+00 worst_rel=8.556e-13 worst_ulp_to_exact=0.00
gn kill-gate worst normal-equation residual 5.537e-12 (gate 1e-11)
spsa 8D bowl sigma=0.05: evals=1000 ||x-x*||=2.260e-02 (gate 5e-2)
spsa seed sweep: 20/20 within 5e-2, worst 2.940e-02
spsa determinism: identical seed bitwise-equal over 500 iterations
test_opt: all checks passed
clang -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c tests/test_opt.c -lm -o build/san_asan/test_opt
./build/san_asan/test_opt
gn overdetermined               m=40  n=12  kappa=1e+01   lam=0.0e+00 worst_rel=4.478e-16 worst_ulp_to_exact=0.00
gn overdetermined damped        m=40  n=12  kappa=1e+01   lam=3.0e-01 worst_rel=1.231e-16 worst_ulp_to_exact=0.00
gn square                       m=12  n=12  kappa=1e+02   lam=0.0e+00 worst_rel=3.535e-15 worst_ulp_to_exact=0.50
gn underdetermined damped       m=6   n=12  kappa=1e+01   lam=1.0e-01 worst_rel=2.233e-16 worst_ulp_to_exact=0.00
gn underdetermined tiny damping m=6   n=12  kappa=1e+01   lam=1.0e-12 worst_rel=3.678e-16 worst_ulp_to_exact=0.00
gn zero Jacobian damped         m=9   n=5   kappa=1e+00   lam=7.0e-01 worst_rel=0.000e+00 worst_ulp_to_exact=0.00
gn ill-conditioned overdet      m=60  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=4.043e-12 worst_ulp_to_exact=0.00
gn ill-conditioned square       m=16  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=9.931e-12 worst_ulp_to_exact=0.50
gn ill-conditioned damped       m=60  n=16  kappa=1e+05   lam=1.0e-08 worst_rel=3.221e-13 worst_ulp_to_exact=0.00
gn ill-conditioned big          m=200 n=64  kappa=1e+05   lam=0.0e+00 worst_rel=1.232e-12 worst_ulp_to_exact=0.00
gn kill-gate worst normal-equation residual 9.931e-12 (gate 1e-11)
spsa 8D bowl sigma=0.05: evals=1000 ||x-x*||=2.260e-02 (gate 5e-2)
spsa seed sweep: 20/20 within 5e-2, worst 2.940e-02
spsa determinism: identical seed bitwise-equal over 500 iterations
test_opt: all checks passed
clang -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c tests/test_opt.c -lm -o build/san_ubsan/test_opt
./build/san_ubsan/test_opt
gn overdetermined               m=40  n=12  kappa=1e+01   lam=0.0e+00 worst_rel=4.478e-16 worst_ulp_to_exact=0.00
gn overdetermined damped        m=40  n=12  kappa=1e+01   lam=3.0e-01 worst_rel=1.231e-16 worst_ulp_to_exact=0.00
gn square                       m=12  n=12  kappa=1e+02   lam=0.0e+00 worst_rel=3.535e-15 worst_ulp_to_exact=0.50
gn underdetermined damped       m=6   n=12  kappa=1e+01   lam=1.0e-01 worst_rel=2.233e-16 worst_ulp_to_exact=0.00
gn underdetermined tiny damping m=6   n=12  kappa=1e+01   lam=1.0e-12 worst_rel=3.678e-16 worst_ulp_to_exact=0.00
gn zero Jacobian damped         m=9   n=5   kappa=1e+00   lam=7.0e-01 worst_rel=0.000e+00 worst_ulp_to_exact=0.00
gn ill-conditioned overdet      m=60  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=4.043e-12 worst_ulp_to_exact=0.00
gn ill-conditioned square       m=16  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=9.931e-12 worst_ulp_to_exact=0.50
gn ill-conditioned damped       m=60  n=16  kappa=1e+05   lam=1.0e-08 worst_rel=3.221e-13 worst_ulp_to_exact=0.00
gn ill-conditioned big          m=200 n=64  kappa=1e+05   lam=0.0e+00 worst_rel=1.232e-12 worst_ulp_to_exact=0.00
gn kill-gate worst normal-equation residual 9.931e-12 (gate 1e-11)
spsa 8D bowl sigma=0.05: evals=1000 ||x-x*||=2.260e-02 (gate 5e-2)
spsa seed sweep: 20/20 within 5e-2, worst 2.940e-02
spsa determinism: identical seed bitwise-equal over 500 iterations
test_opt: all checks passed
```
