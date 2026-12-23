# Run Summary — `20261223T153446Z-alice-restrike-polemos-asan-gcc14`

- **Target:** `alice` (`alice3`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `untracked`
- **Exit Code:** `0` · **Walltime:** `4.09s`
- **Command:** `module load ALICE/default GCC/14.3.0 && CC=gcc POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh`

## Output Tail (<= 45 lines)

```text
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
polemos probes: 24 hold, 0 broken

--- STDERR ---
** WARNING: connection is not using a post-quantum key exchange algorithm.
** This session may be vulnerable to "store now, decrypt later" attacks.
** The server may need to be upgraded. See https://openssh.com/pq.html
#############################################################

 Welkom bij de Alice SSH Gateway van de Universiteit Leiden

 Deze gateway dient slechts als SSH toegang tot ALICE 
 systemen. Oneigenlijk gebruik van deze server kan leiden 
 tot het ontzeggen van toegang.

 Welcome to the Leiden University ALICE SSH Gateway

 The only purpose of this gateway is SSH access to ALICE
 system. Improper use can lead to denial of access.

 More information is found at
 https://wiki.alice.universiteitleiden.nl

 helpdesk@alice.leidenuniv.nl

#############################################################
** WARNING: connection is not using a post-quantum key exchange algorithm.
** This session may be vulnerable to "store now, decrypt later" attacks.
** The server may need to be upgraded. See https://openssh.com/pq.html
```
