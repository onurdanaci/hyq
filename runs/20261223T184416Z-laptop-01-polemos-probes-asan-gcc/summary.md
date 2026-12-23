# Run Summary — `20261223T184416Z-laptop-01-polemos-probes-asan-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r004-opt-spsa-gn` · **Commit:** `100f602`
- **Exit Code:** `1` · **Walltime:** `1.019s`
- **Command:** `CC=gcc POLEMOS_SAN=address,undefined sh opt/tests/run_polemos_opt.sh`

## Output Tail (<= 45 lines)

```text
BUG    P01_gn_reflector_overflow            HYQ_OK with bogus step (-7.500e-155, 1.464e-154) vs exact (-1.000e-154, 1.000e-153), rel=(2.50e-01, 8.54e-01), |Js+r|=8.536e-01
BUG    P02_gn_extreme_scale                 underflow J~1e-165: rc=-3 s=(0.000e+00, 0.000e+00)
BUG    P03_gn_tiny_damping                  underdetermined 1x2 lam=1e-30 rejected with rc=-3
BUG    P04_gn_csne_divergence               CSNE diverged: rc=HYQ_OK with ne_rel=1.151e-03 (>> 1e-11)
BUG    P05_gn_jte_overflow                  J~1e200 inconsistent system failed with rc=-3 (valid QR overwritten by J^T e overflow)
BUG    P06_spsa_midpoint_and_2ck_overflow   tell({1e308,1e308}) -> best() returned HYQ_OK with value_out=inf
BUG    P07_spsa_ask_overflow_underflow      ask() returned HYQ_NEED_DATA with non-finite points (inf, 0)
CRASH  P08_gn_byte_overflow_before_deref    rc=1 ==11750==ERROR: AddressSanitizer: stack-buffer-overflow on address 0x7ffc6f4a4b50 at pc 0x5981dfd3da3a bp 0x7ffc6f4a48d0 sp 0x7ffc6f4a48c0
HOLDS  P09_gn_boundaries                    boundary geometries and untouched step_out OK
HOLDS  P10_spsa_protocol_and_stats          protocol, partial NULLs, error(), Rademacher stats OK
polemos_opt probes: 2 hold, 8 broken
```
