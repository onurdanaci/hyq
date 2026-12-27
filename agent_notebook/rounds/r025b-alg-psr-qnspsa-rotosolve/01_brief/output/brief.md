# `r025b-alg-psr-qnspsa-rotosolve` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute **AFTER `r025a` `02_strike/output/check.md` starts with `pass:`**; commit & push once `r025b/02_strike/output/check.md` starts with `pass:`, then proceed to `r025c`.
- **Frozen ABI & Firewall:** **ZERO edits** to all 6 Phase-0 headers (`HYQ_ABI = 3`), `opt/`, `include/qising/`, `ising/`, `py/qising/`, or the 6 dirty `.gitkeep`s. `include/hyq/grad.h` includes ONLY `"core.h"`, `"opt.h"`, `"opt_ext.h"`, and `"primitives.h"`. Do NOT duplicate `hyq_qng_new` (`adaptive.h`). Keep `test-adaptive` bit-identical. ZERO banned words (`epanet|wntr|pump|molecule|orbital`). Never touch `snellius`.
- **Owned Deliverables:**
  - `include/hyq/grad.h`
  - `alg/src/grad_internal.h`, `alg/src/psr_grad.c`, `alg/src/qnspsa_rotosolve.c`
  - `alg/src/qng_varqite.c` (optional internal lowering/Jacobi dedup via `grad_internal.h`, preserving bit-identical `test-adaptive`)
  - `alg/src/vqd.c` & `alg/src/shadow_adapt.c` (backward-compatible inner-opt enum extensions `5..9`, zero struct layout changes!)
  - `alg/tests/test_grad.c`, `alg/Makefile`, `alg/CMakeLists.txt`, root `Makefile`, root `CMakeLists.txt`
- **Inputs (<= 5):** `include/hyq/opt_ext.h`, `include/hyq/adaptive.h`, `alg/src/qng_varqite.c`, `alg/src/vqd.c`, `alg/src/shadow_adapt.c`, `_shared/traps.md` (`#30/#48/#49/#52`).

## 1. Public API (`include/hyq/grad.h`, Layer B — Circuit-Aware)

1. **`hyq_inspect_param_spectrum(const hyq_circuit *c, hyq_param_spectrum *out)`:** After `PRX`/`U3` lowering to Pauli rotations, reports per-parameter `(n_occurrences, fourier_degree, base_scale, max_abs_scale, is_commensurate)`.
2. **One-request evaluators:**
   - `hyq_eval_psr_gradient(...)`: exact untied Pauli-rotation lowering + chain rule in **1 `hyq_request`** (exact `shots=0` or QWC `shots > 0`), returning `(E, Var(E), grad[P], grad_var[P], flags, cost)` with exact independent-batch variance propagation $\mathrm{Var}(\partial_{\theta_p}\hat{E}) = \sum_{u:\,p(u)=p}\frac{s_u^2}{4}(\mathrm{Var}_u^+ + \mathrm{Var}_u^-)$. **100% exact for ALL circuits including irrational-weighted `QAOA`.**
   - `hyq_eval_fubini_study(...)`: standalone `DIAG` / `BLOCK_DIAG` / `FULL` Fubini-Study metric evaluation in **1 `hyq_request`**.
3. **`hyq_psr_opt_new(const hyq_circuit *c, hyq_grad_opt *inner, const hyq_psr_opt_options *opts)` -> `hyq_opt *`:**
   - Uses exact **Wierichs paired `2 R_p`-shift rule**: $\delta_\mu = \frac{(2\mu-1)\pi}{2R_p}$, $w_\mu = \frac{(-1)^{\mu-1}}{4 R_p \sin^2(\delta_\mu/2)}$ ($\mu = 1,\dots,R_p$) with propagated variances $s_{p,0}^2 \sum_\mu w_\mu^2 (\mathrm{Var}_+^{(\mu)} + \mathrm{Var}_-^{(\mu)})$.
   - Default `HYQ_PSR_STRICT`: rejects incommensurate parameters with `NULL` (**Trap `#52`** guard!). Explicit `HYQ_PSR_FALLBACK_FD` opts into central FD. Works directly inside `hyq_vqe_new`, `hyq_vqd_new`, `hyq_ssvqe_new`, and commensurate `hyq_qaoa_new`.
4. **`hyq_rotosolve_opt_new(const hyq_circuit *c, const double *x0, const hyq_rotosolve_options *opts)` -> `hyq_opt *`:**
   - `R_p = 1`: closed-form 3-point cosine update (`2` evals noiseless reusing `E_0`, **`3` fresh evals whenever `variances != NULL && variances[0] > 0`** — Trap `#52`d!). Dead-parameter guard: `hypot(alpha, beta) == 0 ? 0.0 : atan2(-beta, -alpha)` (Trap `#52`e!).
   - `2 <= R_p <= max_fourier_degree`: exact `2R_p+1`-point DFT Generalized Fourier Rotosolve (`O(R^2)` reconstruction + `16R` bracket + Brent/Newton global min on `[-pi, pi)`). Rejects incommensurate / `R_p > max_fourier_degree` with `NULL`.
5. **`hyq_qnspsa_new(const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0, const hyq_qnspsa_options *opts)` -> `hyq_alg *` (+ `hyq_qnspsa_trajectory`):**
   - Gacon et al. (2021) **$O(1)$-circuit Quantum Natural SPSA**: `2` energy QWC points + `4` overlap circuits (`ADJOINT` / `DESTRUCTIVE_SWAP` / `SWAP_TEST`) in **1 `hyq_request` per step**.
   - Exact metric prefactor matching `adaptive.h`'s $\frac{1}{4}\mathrm{Cov}$ convention: $\hat{g}^{(k)} = -\frac{\delta F_k}{8 c_k^2}(\Delta_1\Delta_2^T + \Delta_2\Delta_1^T)$, moving average $\bar{g}^{(k)} = \frac{k}{k+1}\bar{g}^{(k-1)} + \frac{1}{k+1}\hat{g}^{(k)}$ ($\bar{g}^{(0)} = I_P$), pre-normalized Jacobi PSD floor + Tikhonov damping, `max_step_norm` cap, optional blocking check.
6. **`hyq_grad_vqe_new(const hyq_circuit *ansatz, const hyq_observable *H, hyq_grad_opt *grad_opt, const hyq_grad_vqe_options *opts)` -> `hyq_alg *` (+ `hyq_grad_vqe_trajectory`):**
   - Untied-lowering exact PSR VQE/QAOA runner driving any `hyq_grad_opt`, with optional `metric_kind in {NONE, DIAG, BLOCK_DIAG, FULL}` Fubini-Study preconditioning (**Natural-Adam / Natural-Momentum**).
7. **Inner-opt enum extensions (zero struct layout changes):**
   - `ShadowAdapt`: `5=LBFGS_PSR, 6=ADAM_PSR, 7=ROTOSOLVE, 8=SPSA2, 9=QNSPSA` (and `VQD`: `5..8`).
   - Enforce Trap `#48` finite-angle checks (`isfinite(max_scale * theta[k]) -> HYQ_E_NUMERIC`) and Trap `#49` content-hashed circuit IDs.

## 2. Kill Gates (`alg/tests/test_grad.c`)
1. **Exact PSR:** `hyq_eval_psr_gradient` matches central FD (`h = 1e-7`) `< 1e-10` on `RY-CZ`, `U3` HEA, `PRX`, `NP-Fabric` (`Givens` & `QNP`), `UCCSD`, AND real-weighted `QAOA`.
2. **Trap `#52` Guards:** `hyq_psr_opt_new` (`STRICT`) and `hyq_rotosolve_opt_new` return `NULL` on irrational-weighted `QAOA`; solve `Givens` (`R=2`) & `RY-CZ` (`R=1`) `< 1e-8` Ha; flat/dead parameters stay stationary (`delta* = 0`); noisy Rotosolve never reuses stale `E_0`.
3. **Variance Propagation:** Sampled (`shots_per_group = 4096`) `grad_var` matches empirical variance over `200` independent seeds within `[0.75, 1.30]`.
4. **QN-SPSA & Cross-Algorithm:** On 6Q/8Q TFIM & `NP-Fabric` VQE (`P >= 16`), `QN-SPSA` (`6` items/step) beats equal-circuit `1-SPSA` and Trap `#2` untrained random control (`> 10x`), reaching `< 5e-3` Ha; `VQD` (`K=3` states) with `PSROpt(L-BFGS)` reaches `< 1e-7` Ha on all 3 eigenvalues.
5. **Regressions & 3-Host Sanitizers:** `test-adaptive`, `test-excited`, `test-grad` pass plain + ASan/UBSan on Air (UBSan), `laptop-01`, and `laptop-02`; `check_boundaries.py` `pass`; `links.py` `0 broken`.
