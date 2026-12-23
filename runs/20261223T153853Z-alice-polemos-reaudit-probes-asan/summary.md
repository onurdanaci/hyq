# Run Summary — `20261223T153853Z-alice-polemos-reaudit-probes-asan`

- **Target:** `alice` (`alice3`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `e273b79`
- **Exit Code:** `1` · **Walltime:** `4.77s`
- **Command:** `source /etc/profile >/dev/null 2>&1; module load ALICE/default >/dev/null 2>&1; module load GCC/14.3.0 >/dev/null 2>&1; gcc --version | head -1; CC=gcc POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh`

## Output Tail (<= 45 lines)

```text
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
