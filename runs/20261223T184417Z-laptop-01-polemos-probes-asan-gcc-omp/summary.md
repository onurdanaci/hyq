# Run Summary — `20261223T184417Z-laptop-01-polemos-probes-asan-gcc-omp`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r003-sim-pauli-engine` · **Commit:** `100f602`
- **Exit Code:** `1` · **Walltime:** `8.252s`
- **Command:** `CC=gcc CXX=g++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh`

## Output Tail (<= 45 lines)

```text
BUG    P01_kraus_t2_eq_2t1                  T2=2*T1 Kraus blow-up: PTM=<Z>=-0.999999999998, DM=<Z>=-1.0999999999978, diff=1.000e-01
BUG    P02_overrot_neg_zero_denom           (b) denom<0 CP_CLIP_AER returned -7 (expected HYQ_OK)
CRASH  P03_twirl_samples_honesty_cost       rc=1 ==11882==ERROR: AddressSanitizer: heap-use-after-free on address 0x5160000002b8 at pc 0x5a4fdf00f9f6 bp 0x7fff5e898bd0 sp 0x7fff5e898bc0
BUG    P04_huge_shots_quote_vs_run          quote() returned HYQ_OK on shots=2^61+1, then run() returned -4 (exception: cannot create std::vector larger than max_size())
CRASH  P05_malformed_csr_and_layout         rc=1 reference binding to null pointer of type 'const value_type'
BUG    P06_nonfinite_angle_and_temp         (a) HYQ_RX shift=NAN returned HYQ_OK (mean=nan)
HOLDS  P07_first_principles_anchor          closed-form DEPOL-THERMAL diff 2.779e-03 & non-CP Q0 check OK
HOLDS  P08_fusion_and_rzz_rebind            reversed CX + idle + RZZ CSR rebind diff 5.55e-16 (1 compile/backend)
HOLDS  P09_spectators_and_cache_blocks      9Q spectator + k={1,2,3,5,10} diff 2.22e-16
BUG    P10_var_cancel_and_sv_share          diagonal variance cancelled on 1e8*I + Z0: got 3.418803e-03 (want ~2.441406e-04)
polemos_sim probes: 3 hold, 7 broken
```
