# Run Summary — `20261223T185038Z-laptop-01-restrike-asan-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r004-opt-spsa-gn` · **Commit:** `54e7c34`
- **Exit Code:** `0` · **Walltime:** `3.086s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && make -C opt clean && CC=gcc make -C opt test && CC=gcc make -C opt test-asan && CC=gcc make -C opt test-ubsan && CC=gcc POLEMOS_SAN=address,undefined sh opt/tests/run_polemos_opt.sh`

## Output Tail (<= 45 lines)

```text
gn underdetermined damped       m=6   n=12  kappa=1e+01   lam=1.0e-01 worst_rel=1.545e-16 worst_ulp_to_exact=0.00
gn underdetermined tiny damping m=6   n=12  kappa=1e+01   lam=1.0e-12 worst_rel=6.036e-16 worst_ulp_to_exact=0.00
gn zero Jacobian damped         m=9   n=5   kappa=1e+00   lam=7.0e-01 worst_rel=0.000e+00 worst_ulp_to_exact=0.00
gn ill-conditioned overdet      m=60  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=3.667e-12 worst_ulp_to_exact=0.00
gn ill-conditioned square       m=16  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=9.468e-12 worst_ulp_to_exact=0.50
gn ill-conditioned damped       m=60  n=16  kappa=1e+05   lam=1.0e-08 worst_rel=8.401e-13 worst_ulp_to_exact=0.00
gn ill-conditioned big          m=200 n=64  kappa=1e+05   lam=0.0e+00 worst_rel=7.822e-13 worst_ulp_to_exact=0.00
gn kill-gate worst normal-equation residual 9.468e-12 (gate 1e-11)
gn equilibration: bitwise scale-equivariant over 2^-540..2^500 (incl. 1e154/1e-165 regimes)
spsa 8D bowl sigma=0.05: evals=1000 ||x-x*||=2.260e-02 (gate 5e-2)
spsa seed sweep: 20/20 within 5e-2, worst 2.940e-02
spsa determinism: identical seed bitwise-equal over 500 iterations
test_opt: all checks passed
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/opt'
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/opt'
gcc -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c tests/test_opt.c -lm -o build/san_ubsan/test_opt
./build/san_ubsan/test_opt
gn overdetermined               m=40  n=12  kappa=1e+01   lam=0.0e+00 worst_rel=7.447e-16 worst_ulp_to_exact=0.00
gn overdetermined damped        m=40  n=12  kappa=1e+01   lam=3.0e-01 worst_rel=1.161e-16 worst_ulp_to_exact=0.00
gn square                       m=12  n=12  kappa=1e+02   lam=0.0e+00 worst_rel=3.045e-15 worst_ulp_to_exact=0.50
gn underdetermined damped       m=6   n=12  kappa=1e+01   lam=1.0e-01 worst_rel=1.545e-16 worst_ulp_to_exact=0.00
gn underdetermined tiny damping m=6   n=12  kappa=1e+01   lam=1.0e-12 worst_rel=6.036e-16 worst_ulp_to_exact=0.00
gn zero Jacobian damped         m=9   n=5   kappa=1e+00   lam=7.0e-01 worst_rel=0.000e+00 worst_ulp_to_exact=0.00
gn ill-conditioned overdet      m=60  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=3.667e-12 worst_ulp_to_exact=0.00
gn ill-conditioned square       m=16  n=16  kappa=1e+05   lam=0.0e+00 worst_rel=9.468e-12 worst_ulp_to_exact=0.50
gn ill-conditioned damped       m=60  n=16  kappa=1e+05   lam=1.0e-08 worst_rel=8.401e-13 worst_ulp_to_exact=0.00
gn ill-conditioned big          m=200 n=64  kappa=1e+05   lam=0.0e+00 worst_rel=7.822e-13 worst_ulp_to_exact=0.00
gn kill-gate worst normal-equation residual 9.468e-12 (gate 1e-11)
gn equilibration: bitwise scale-equivariant over 2^-540..2^500 (incl. 1e154/1e-165 regimes)
spsa 8D bowl sigma=0.05: evals=1000 ||x-x*||=2.260e-02 (gate 5e-2)
spsa seed sweep: 20/20 within 5e-2, worst 2.940e-02
spsa determinism: identical seed bitwise-equal over 500 iterations
test_opt: all checks passed
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/opt'
HOLDS  P01_gn_reflector_overflow            exact step at J~1e154 (rel 0.0e+00, 0.0e+00)
HOLDS  P02_gn_extreme_scale                 underflow/overflow/large-damping all accurate
HOLDS  P03_gn_tiny_damping                  tiny damping accepted and lam=0 rejected
HOLDS  P04_gn_csne_divergence               Kahan 61x60 ne_rel=3.592e-14
HOLDS  P05_gn_jte_overflow                  inconsistent J~1e200 preserved QR step (err 4.4e-16)
HOLDS  P06_spsa_midpoint_and_2ck_overflow   midpoint and 2*ck scaling overflow-safe
HOLDS  P07_spsa_ask_overflow_underflow      ask() rejects Inf points and underflowed ck==0
HOLDS  P08_gn_byte_overflow_before_deref    byte overflow caught before reading J/r
HOLDS  P09_gn_boundaries                    boundary geometries and untouched step_out OK
HOLDS  P10_spsa_protocol_and_stats          protocol, partial NULLs, error(), Rademacher stats OK
polemos_opt probes: 10 hold, 0 broken
```
