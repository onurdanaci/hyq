# Run Summary — `20261223T195454Z-laptop-01-restrike2-polemos-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r003-sim-pauli-engine` · **Commit:** `b96dd8d`
- **Exit Code:** `0` · **Walltime:** `16.766s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && CC=gcc CXX=g++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh; CC=gcc CXX=g++ POLEMOS_SAN=address,undefined sh ~/hyq_work/probefix/run_polemos_sim_fixed.sh`

## Output Tail (<= 45 lines)

```text
HOLDS  P01_kraus_t2_eq_2t1                  T2=2*T1 Kraus stable (PTM=-0.999999999998 DM=-0.999999999998)
HOLDS  P02_overrot_neg_zero_denom           overrot denom<=0 and non-monotone rescale OK
HOLDS  P03_twirl_samples_honesty_cost       twirl_samples cost and req.id refresh OK
HOLDS  P04_huge_shots_quote_vs_run          huge shots handled consistently (quote -1, run -1)
HOLDS  P05_malformed_csr_and_layout         malformed CSR and duplicate layout rejected
HOLDS  P06_nonfinite_angle_and_temp         non-finite angle and temperature_k rejected
HOLDS  P07_first_principles_anchor          closed-form DEPOL-THERMAL diff 2.779e-03 & non-CP Q0 check OK
HOLDS  P08_fusion_and_rzz_rebind            reversed CX + idle + RZZ CSR rebind diff 3.33e-16 (1 compile/backend)
HOLDS  P09_spectators_and_cache_blocks      9Q spectator + k={1,2,3,5,10} diff 2.22e-16
HOLDS  P10_var_cancel_and_sv_share          diagonal variance accurate (2.439e-04 vs 2.441e-04)
HOLDS  P11_kraus_dephasing_overflow_nan     long dephasing idle (370us, 400us) finite and PTM==DM <= 1e-12
HOLDS  P12_native_ang_base_int32_overflow   ang_base=INT32_MAX cleanly rejected without overflow
BUG    P13_2q_long_gate_divzero_nan         (c) asymmetric LOCAL_DEPOL reachable case failed
polemos_sim probes: 12 hold, 1 broken
HOLDS  P01_kraus_t2_eq_2t1                  T2=2*T1 Kraus stable (PTM=-0.999999999998 DM=-0.999999999998)
HOLDS  P02_overrot_neg_zero_denom           overrot denom<=0 and non-monotone rescale OK
HOLDS  P03_twirl_samples_honesty_cost       twirl_samples cost and req.id refresh OK
HOLDS  P04_huge_shots_quote_vs_run          huge shots handled consistently (quote -1, run -1)
HOLDS  P05_malformed_csr_and_layout         malformed CSR and duplicate layout rejected
HOLDS  P06_nonfinite_angle_and_temp         non-finite angle and temperature_k rejected
HOLDS  P07_first_principles_anchor          closed-form DEPOL-THERMAL diff 2.779e-03 & non-CP Q0 check OK
HOLDS  P08_fusion_and_rzz_rebind            reversed CX + idle + RZZ CSR rebind diff 3.33e-16 (1 compile/backend)
HOLDS  P09_spectators_and_cache_blocks      9Q spectator + k={1,2,3,5,10} diff 2.22e-16
HOLDS  P10_var_cancel_and_sv_share          diagonal variance accurate (2.439e-04 vs 2.441e-04)
HOLDS  P11_kraus_dephasing_overflow_nan     long dephasing idle (370us, 400us) finite and PTM==DM <= 1e-12
HOLDS  P12_native_ang_base_int32_overflow   ang_base=INT32_MAX cleanly rejected without overflow
HOLDS  P13_2q_long_gate_divzero_nan         2Q long-gate s0=0 / s1=0 div-by-zero and Citardauq root OK
polemos_sim probes: 13 hold, 0 broken
```
