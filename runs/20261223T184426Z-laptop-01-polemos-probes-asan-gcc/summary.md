# Run Summary — `20261223T184426Z-laptop-01-polemos-probes-asan-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r002-compile-qiskit-spike` · **Commit:** `100f602`
- **Exit Code:** `1` · **Walltime:** `22.898s`
- **Command:** `CC=gcc POLEMOS_SAN=address,undefined sh compile/tests/run_polemos_compile.sh`

## Output Tail (<= 45 lines)

```text
BUG    P01_hw_cal_validation                hyq_compiler_new accepted invalid T1=-1
BUG    P02_qasm3_inf_nan                    theta={inf,0} returned HYQ_OK (emits inf in QASM3)
BUG    P03_spectator_trailing_idle          trailing spectator idle dropped: idle2=3.700 us (dd=1), idle3=0.000 us (want >= 2.5 us)
HOLDS  P04_dd_short_and_native              DD fit-check and native QASM3 pulses OK
HOLDS  P05_zyz_near_pi                      zyz near pi accurate across all eps
BUG    P06_vrz0_fold_and_s_sdg              virtual_rz=0 SX fold scaling broken: fold=1 has 2 ops, fold=3 has 8 ops (want 6)
BUG    P07_prx_and_swap_rev                 CZ+PRX+RZ basis rejected with rc=-2 (expected HYQ_OK)
BUG    P08_twirl_merge_and_flags            opt_level=0 failed to absorb twirl Paulis: tw=0 nops=5, tw=1 nops=9
HOLDS  P09_p1_cache_thrash                  6-tail ZNE batch layout and 2Q fold counts invariant
HOLDS  P10_affine_terms_and_large_theta     10 affine terms & theta=1e5 err=1.11e-16
BUG    P11_path300_and_disconnected         CX(0, 265) on 300q line failed with rc=-1 (path[256] truncation)
CRASH  P12_fold_max_and_uninit_hash         rc=137 signal 9
polemos_compile probes: 4 hold, 8 broken

--- STDERR ---
Killed
```
