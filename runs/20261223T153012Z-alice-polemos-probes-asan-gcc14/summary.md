# Run Summary — `20261223T153012Z-alice-polemos-probes-asan-gcc14`

- **Target:** `alice` (`alice3`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `untracked`
- **Exit Code:** `1` · **Walltime:** `4.86s`
- **Command:** `source /etc/profile >/dev/null 2>&1; module load ALICE/default >/dev/null 2>&1; module load GCC/14.3.0 >/dev/null 2>&1; gcc --version | head -1; CC=gcc POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh`

## Output Tail (<= 45 lines)

```text
BUG    ref_obs_out_of_range           <Z_5> on a 2-qubit circuit returned HYQ_OK with value 1.000 (masked to identity)
BUG    ref_paulirot_out_of_range      PAULI_ROT(X_5) on 2-qubit circuit returned HYQ_OK (acted as global phase)
CRASH  ref_counts_shots_overflow      rc=1 store to address 0x502000000018 with insufficient space for an object of type 'uint64_t'
HOLDS  ecr_vs_qiskit                  HYQ_ECR(0,1) == Qiskit ECR exactly (max |diff| 0.0e+00)
HOLDS  u3_prx_conventions             U3 == RZ.RY.RZ (exact) == Qiskit U3 * e^{-i(phi+lam)/2}; PRX == RZ.RX.RZ (max |diff| 1.7e-16)
HOLDS  pauli_rot_signs                PAULI_ROT(Y0)==RY, PAULI_ROT(Z0Z1)==RZZ (max |diff| 0.0e+00)
CRASH  zne_fold_overflow              rc=1 signed integer overflow: 1431655765 * 3 cannot be represented in type 'int'
BUG    zne_exp_fold_order             EXPONENTIAL with folds {5,3,1} silently fell back to linear fit: 0.974459 (ascending gives 1.000000000000000), HYQ_OK, no flag
BUG    zne_asym_nfolds4               EXP_ASYMPTOTIC with 4 folds accepted, silently used linear fit: 0.746664 vs exact 0.9 (3-point gives 0.900000000000)
HOLDS  zne_variance                   Richardson variance propagation exact (5.218750e-04)
BUG    readout_out_of_range           readout_fix(nqubits=2): <Z_2> on |100> returned 1.000 with HYQ_OK (true -1)
CRASH  readout_failed_subitem         rc=1 load of null pointer of type 'const double'
BUG    readout_nan_cal                readout_fix_new accepted ro_u=NaN; run returned NaN mean with HYQ_OK
BUG    ref_synthetic_flag             <X0> with shots=100 is a binomial draw on analytic <X0> but flags=0x2 lack HYQ_FLAG_SYNTHETIC_SHOTS
HOLDS  empty_batch_all_wrappers       0-item batch OK through record(readout_fix(zne(ref))) and replay
HOLDS  multi_run_realloc_stress       300 alternating-size runs through readout_fix(zne(ref)) clean
HOLDS  capacity_16q                   16q COUNTS sum==shots; 17q -> HYQ_E_UNSUPPORTED
polemos probes: 8 hold, 16 broken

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
