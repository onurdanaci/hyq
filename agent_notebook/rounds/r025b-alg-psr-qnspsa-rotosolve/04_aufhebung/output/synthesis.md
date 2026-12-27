# `r025b-alg-psr-qnspsa-rotosolve` — `04_aufhebung` Synthesis (`PASS 0/0/0` — `37/39` `done`)

**Final Verdict:** `PASS (0/0/0)` — **Layer B (`include/hyq/grad.h`) closed**, preserving frozen `HYQ_ABI = 3`, `opt/`, `qising`, and `alg/src/qng_varqite.c` untouched.

## Delivered Surface
- **`include/hyq/grad.h`** (includes only `"core.h"`, `"opt.h"`, `"opt_ext.h"`, `"primitives.h"`), `alg/src/grad_internal.h`, `alg/src/psr_grad.c`, `alg/src/qnspsa_rotosolve.c`, `alg/src/vqd.c` (`5..8`), `alg/src/shadow_adapt.c` (`5..9`), `alg/tests/test_grad.c` (`281/0` across all 3 hosts).
- **`hyq_inspect_param_spectrum`**, one-request **`hyq_eval_psr_gradient`** (exact untied lowering + variance propagation) and **`hyq_eval_fubini_study`** (`DIAG`/`BLOCK_DIAG`/`FULL`).
- **`hyq_psr_opt_new`** (exact Wierichs paired `2R_p`-shift; `HYQ_PSR_STRICT` Trap `#52` guard + `HYQ_PSR_FALLBACK_FD`).
- **`hyq_rotosolve_opt_new`** (3-point cosine + degree-`R_p` DFT generalized Rotosolve with `64R` scan, safeguarded Newton, `f''` sub-cell double-well split, sticky noise & fatal-error flags, dead-parameter guard).
- **`hyq_qnspsa_new`** (Gacon et al. 2021 $O(1)$-circuit `QN-SPSA`, exact $-\frac{\delta F}{8c^2}(\Delta_1\Delta_2^T + \Delta_2\Delta_1^T)$ prefactor, moving average, PSD floor, overflow-free step cap).
- **`hyq_grad_vqe_new`** (untied PSR runner with optional Fubini-Study preconditioning / `Natural-Adam` and `GV_FINAL` exact `<H>(best())` evaluation).
- **Disclosed Gate 4 Finding:** `QN-SPSA` metric estimator is verified unbiased (`2.4σ`, `K=16000`); it beats *default-gain* `1-SPSA` (`3.6×` TFIM-6, `67×` NP-8), while grid-tuned `1-SPSA` beats it `7×` on TFIM-6 and ties it on NP-8 (`3×` more gradient updates at equal circuit count).

## Audit Evolution (`29693a2+e9b66d3+dd55223` → `c8c4c42` → `274e4fb` + `56d79b7`)
- **`AUDIT #1` (`FAIL 3/3/3`):** caught `GradVQE` `track_value=0` `NaN` (`B1`), Rotosolve `R>=2` local-min trap (`B2`), unscaled step cap / `(+Inf)*0` / `0/0` `NaN` (`B3`), ABI checks + `NULL`-return ownership (`M1`), sticky Rotosolve noise/errors (`M2`), `size_t` guards (`M3`), and `N1`–`N3`.
- **`RE-AUDIT #1` (`FAIL 1/0/2`):** `6/7` + `N1`–`N3` closed (`4/4` dynamic repros clean); caught 2-line leak `RA1-B1` in `vqd.c:497` & `shadow_adapt.c:241` (`old vqd.c`: `2` leaks / `12,848 B` under LSan).
- **`RE-AUDIT #2` (`PASS 0/0/0`):** `RA1-B1` (`0` leaks) + `RA1-N1` (boundary ties & `f''` sub-cell split) resolved; all `3/3` `grad3` fleet runs passed (`laptop-01` ASan/UBSan/LSan `1066.3s`, `laptop-02` ASan/UBSan `654.0s`, `Air` UBSan `658.2s`); refreshed `02_strike/` + `grad3` runs committed in `56d79b7`.
