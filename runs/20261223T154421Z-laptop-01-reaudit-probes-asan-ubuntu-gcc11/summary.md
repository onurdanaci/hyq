# Run Summary — `20261223T154421Z-laptop-01-reaudit-probes-asan-ubuntu-gcc11`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `59545a3`
- **Exit Code:** `1` · **Walltime:** `2.572s`
- **Command:** `CC=gcc POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh`

## Output Tail (<= 45 lines)

```text
HOLDS  run_shots_overflow             overflowing shot sum refused (status -5)
HOLDS  run_zne_budget_overshoot       budget respected through zne (total.circuits=0, status -5)
HOLDS  run_nan_seconds                NaN seconds rejected (calls=1 status=-4)
HOLDS  record_failed_item             record survived failed item (status 0)
HOLDS  replay_hostile_nobs            hostile nobs rejected (status -4)
HOLDS  replay_shape_mismatch          shape mismatch rejected (status -4)
HOLDS  record_replay_special_floats   subnormal / -0.0 / DBL_MAX / -inf / 1+ulp bit-exact through %a log
HOLDS  ref_obs_out_of_range           out-of-range observable rejected (status -1)
HOLDS  ref_paulirot_out_of_range      out-of-range PAULI_ROT rejected (status -1)
HOLDS  ref_counts_shots_overflow      absurd shot count refused (status -1)
HOLDS  ecr_vs_qiskit                  HYQ_ECR(0,1) == Qiskit ECR exactly (max |diff| 0.0e+00)
HOLDS  u3_prx_conventions             U3 == RZ.RY.RZ (exact) == Qiskit U3 * e^{-i(phi+lam)/2}; PRX == RZ.RX.RZ (max |diff| 1.7e-16)
HOLDS  pauli_rot_signs                PAULI_ROT(Y0)==RY, PAULI_ROT(Z0Z1)==RZZ (max |diff| 0.0e+00)
HOLDS  zne_fold_overflow              fold overflow rejected (status -1)
HOLDS  zne_exp_fold_order             EXPONENTIAL order-invariant (1.000000000000000, 1.000000000000000)
HOLDS  zne_asym_nfolds4               EXP_ASYMPTOTIC guarded (3pt 0.900000000000, 4pt status -1)
HOLDS  zne_variance                   Richardson variance propagation exact (5.218750e-04)
HOLDS  readout_out_of_range           out-of-range readout term rejected (status -1)
HOLDS  readout_failed_subitem         failed inner item propagated (status 0)
HOLDS  readout_nan_cal                NaN calibration refused
HOLDS  ref_synthetic_flag             synthetic flag set
HOLDS  empty_batch_all_wrappers       0-item batch OK through record(readout_fix(zne(ref))) and replay
HOLDS  multi_run_realloc_stress       300 alternating-size runs through readout_fix(zne(ref)) clean
HOLDS  capacity_16q                   16q COUNTS sum==shots; 17q -> HYQ_E_UNSUPPORTED
HOLDS  quote_equals_cost              quote == billed circuits & shots across 7 chains (ref, zne, ro, ro.zne, zne.ro, record, replay)
HOLDS  replay_quote_boundary          replay->fallback boundary exact: 1199 stops before step 4 (1 fallback call), 1200 completes
BUG    run_lying_quote                backend quoted 0 but billed 6 > max_circuits=1; hyq_run returned HYQ_OK (quote breach undetected)
HOLDS  zne_unsorted_richardson        unsorted folds Richardson exact (1.000000000000000)
HOLDS  zne_fallback_flag              fallback flagged, linear value exact (0.300000000000000)
HOLDS  prony_variance_numeric         Prony var analytic 1.18875165e-03 == numeric 1.18875165e-03 (rel 6.6e-11)
HOLDS  prony_near_one                 r~1 handled: 0.899999999778 flags 0x14 var 1.458e-04
HOLDS  replay_failed_item             failed item round-trips as failure (call 0, item -3)
HOLDS  ref_counts_keyed               COUNTS ascending, sum==shots, keyed by req id; 2^30+1 shots refused (-1)
polemos probes: 32 hold, 1 broken
```
