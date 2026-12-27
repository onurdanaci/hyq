# `r025a-opt-grad-dfree` — `04_aufhebung` Synthesis (`PASS 0/0/0` — `36/39` `done`)

**Final Verdict:** `PASS (0/0/0)` — **Layer A (`include/hyq/opt_ext.h`) closed**, preserving frozen `HYQ_ABI = 3` untouched.

## Delivered Surface
- **`include/hyq/opt_ext.h`** (includes only `"core.h"` and `"opt.h"`), `opt/src/grad_opt.c`, `opt/src/dfree_opt.c`, `opt/tests/test_opt_ext.c` (`68/0` across 3 hosts + `ctest 3/3`).
- **`hyq_grad_opt`** ask/tell vtable (`need_value`/`need_grad` flags), **`Adam`/`AMSGrad`/`AdamW`**, **classical & Nesterov `SGD`** (LR schedules, overflow-free `clip_l2`, scale-invariant Rosalin/iCANS `snr_damping`), **`L-BFGS` / `L-BFGS-B`** (power-of-two internal scaling, 8-ULP Cauchy floor, Strong Wolfe / Hager-Zhang / Armijo reuse, cautious pairs, exact projected-gradient norm), **`hyq_fd_grad_opt_new`** (variance-propagating central/forward FD bridge), **`2-SPSA`** (Spall 2000, Jacobi PSD floor, overflow-free step cap), **`Powell` + Brent**, and **Gao-Han `Nelder-Mead`** (incl. `n==1`, subnormal `x0`, convex shrink/contraction).
- Build & boundary wiring: `opt/Makefile`, `opt/CMakeLists.txt`, `alg/Makefile:10` (`DEP_SRC`), root `Makefile`/`CMakeLists.txt`, `_tools/check_boundaries.py`.

## Audit Evolution (`ee6d6cc` → `94f34a1` → `00ddf3f`)
- **`AUDIT #1` (`FAIL 4/3/4`):** caught Powell self-`memcpy` UB (`B1`), `fo_tell` `best()` poison (`B2`), L2 clip zero-flush (`B3`), `L-BFGS`/`B` scale/ULP/non-finite `ask()` (`B4`), FD `h*h` underflow (`M1`), NM subnormal `x0` (`M2`), `xcalloc2` (`M3`), plus `N1`–`N4`.
- **`RE-AUDIT #1` (`FAIL 1/0/2`):** `10/11` closed; caught `RA1-B1` (`L-BFGS-B` `cnt==0` `th=1.0` regression in `sig`-scaled units) + `RA1-N1`/`N2`.
- **`RE-AUDIT #2` (`PASS 0/0/0`):** `th = fmin(s->sig, 1.0)` + 8-ULP floor closed `RA1-B1` and restored 10D box-Rosenbrock to `29` iters (`Air`/`laptop-02`; `30` `laptop-01`). All `7/7` dynamic reproducer probes clean.

## Key Lessons
- Power-of-two internal gradient scaling in `L-BFGS-B` must scale the initial Hessian parameter `th` consistently (`min(sig, 1.0)` + 8-ULP Cauchy floor), not hardcode `1.0`.
- Commit `best()` only after staged validation succeeds; compute L2 clipping and FD variances in overflow/underflow-safe normalized form.
