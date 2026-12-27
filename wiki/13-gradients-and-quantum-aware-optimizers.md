# 13 — Gradients & Quantum-Aware Optimizers

> **Draft chapter (Phase 15: `r025a`–`r025c`).** This chapter documents the architecture, math, and safety invariants for the Phase 15 gradient, quasi-Newton, analytic coordinate-sweep, and $O(1)$-circuit natural-gradient optimizers being implemented across `r025a` (`opt_ext.h`), `r025b` (`grad.h`), and `r025c` (Python bindings and benchmarks). Live executed code snippets and measured benchmark numbers will be filled in during **Wave 2** after `r025c` closes.

In [Chapter 06](06-optimizers-and-algorithms.md), we introduced `hyq`'s frozen `HYQ_ABI = 3` derivative-free workhorses (`SPSA`, `CMA-ES`, `COBYLA`) and damped Gauss-Newton (`hyq_gauss_newton_step`) in [opt.h](../include/hyq/opt.h). Later, [Chapter 11](11-excited-states-varqite-and-shadow-adapt.md) added exact Fubini-Study quantum natural gradient (`hyq_qng_new`) in [adaptive.h](../include/hyq/adaptive.h).

Those tools already cover black-box noisy search and small-to-medium Hilbert-space geometry, but many variational circuits let us do much better once we expose **structure**:

- **Analytic derivatives (PSR):** Because parameterized Pauli rotations are exact trigonometric functions of their angles, we can compute *exact* gradients without finite-difference truncation error—and propagate shot variances analytically.
- **Curvature & momentum (`Adam`, `L-BFGS-B`):** Once a gradient is available, adaptive moments, SNR shot-noise damping, and quasi-Newton inverse-Hessian approximations converge orders of magnitude faster than isotropic random steps on ill-conditioned bowls.
- **Exact 1D slices (`Rotosolve` / `NFT`):** Along a single commensurate parameter, the energy landscape is a low-degree Fourier series, so we can jump straight to its **global 1D minimum** in closed form (or via a tiny DFT) with no learning rate to tune.
- **Scalable geometry (`QN-SPSA`):** Full Fubini-Study metric estimation scales as $O(P^2)$ circuits per step, whereas Gacon et al.'s `QN-SPSA` estimates the metric curvature in a constant **$O(1)$** (`6` items/step) regardless of parameter count $P$.

---

## 1. Two-Layer Architecture (`HYQ_ABI = 3` Untouched)

To keep the frozen Phase-0 ABI ([core.h](../include/hyq/core.h), [device.h](../include/hyq/device.h), [opt.h](../include/hyq/opt.h), [compile.h](../include/hyq/compile.h), [sim.h](../include/hyq/sim.h), [alg.h](../include/hyq/alg.h)) completely untouched, Phase 15 splits the new optimizers into two strictly separated additive layers:

```mermaid
flowchart LR
    ABI["Frozen Phase-0 ABI (HYQ_ABI = 3): core.h, opt.h"] --> LA["Layer A: include/hyq/opt_ext.h (pure opt/, zero circuit coupling)"]
    LA --> OPT1["hyq_grad_opt: Adam, AMSGrad, AdamW, Momentum-SGD, L-BFGS / L-BFGS-B"]
    LA --> OPT2["hyq_opt: FDGradOpt bridge, 2-SPSA, Powell, Gao-Han Nelder-Mead"]
    OPT1 --> LB["Layer B: include/hyq/grad.h (circuit-aware alg/)"]
    PRIMS["primitives.h + adaptive.h (existing hyq_qng_new)"] --> LB
    LB --> GRAD1["hyq_inspect_param_spectrum & hyq_eval_psr_gradient & hyq_eval_fubini_study"]
    LB --> GRAD2["hyq_psr_opt_new & hyq_rotosolve_opt_new (hyq_opt adapters)"]
    LB --> GRAD3["hyq_qnspsa_new & hyq_grad_vqe_new (Natural-Adam / Momentum)"]
    GRAD2 --> ALGS["Existing VQE / QAOA / VQD / SSVQE / ShadowAdapt"]
    GRAD3 --> ALGS
```

### Header Firewall & Vtable Design

- **Layer A (`include/hyq/opt_ext.h`, `opt/`):** Includes **only** `"core.h"` and `"opt.h"`. It knows nothing about circuits, qubits, simulators, devices, or algorithms.
- **Layer B (`include/hyq/grad.h`, `alg/`):** Includes **only** `"core.h"`, `"opt.h"`, `"opt_ext.h"`, and `"primitives.h"`. It does **not** duplicate the already-shipped `hyq_qng_new` in [adaptive.h](../include/hyq/adaptive.h).
- **Callback-free `hyq_grad_opt` ask/tell vtable:** Mirrors `hyq_opt` with `abi`, `self`, `ask`, `tell`, `best`, `error`, and `destroy`. Crucially, `ask` reports two demand flags:
  - `need_value_out` and `need_grad_out` let `Adam`/`SGD` run value-tracked `(1, 1)` or shot-frugal gradient-only `(0, 1)` steps.
  - `L-BFGS-B` requests `(1, 1)` on Strong Wolfe trials—reusing accepted $\alpha = 1$ evaluations at zero extra circuit cost—and `(1, 0)` on Armijo backtracks.
- **Backward-compatible inner-opt enum extensions:** Existing `ShadowAdapt` adds inner optimizer codes `5=LBFGS_PSR`, `6=ADAM_PSR`, `7=ROTOSOLVE`, `8=SPSA2`, `9=QNSPSA` (and `VQD` adds `5..8`) with zero struct layout changes.
- **Safety invariants carried forward:** Every options struct begins with `size_t struct_size` plus a `hyq_*_options_init()` default helper; non-finite inputs and negative variances are rejected cleanly; `alg/` enforces [Trap #48](../_shared/traps.md) finite-angle checks (`!isfinite(max_scale * theta[k]) -> HYQ_E_NUMERIC`) and [Trap #49](../_shared/traps.md) ASLR-invariant content-hashed circuit IDs.

---

## 2. Exact Parameter-Shift Rules (Untied Lowering vs. Wierichs $2R_p$-Shift)

### Single Pauli Rotation (2-Shift Rule)

Consider a single parameterized Pauli rotation gate $U(\theta) = \exp\!\left(-i \frac{s \theta}{2} P\right)$ with $P^2 = I$ and real scale $s$. Because $P$ has eigenvalues $\pm 1$, the expectation value of any Hermitian observable $O$ is a pure single-frequency trigonometric function of the gate angle $\phi = s\theta$:

$$E(\theta) = a_0 + a_1 \cos(s\theta) + b_1 \sin(s\theta)$$

Evaluating the shifted expectations at $\phi \pm \frac{\pi}{2}$ (i.e., shifting parameter $\theta$ by $\pm \frac{\pi}{2s}$, or shifting the gate angle directly by $\pm \frac{\pi}{2}$) gives:

$$E\!\left(\phi + \frac{\pi}{2}\right) - E\!\left(\phi - \frac{\pi}{2}\right) = 2\bigl(-a_1 \sin\phi + b_1 \cos\phi\bigr) = 2\frac{\partial E}{\partial \phi}$$

By the chain rule, $\partial_\theta E = s\,\partial_\phi E$, so summing over every Pauli-rotation occurrence $u$ tied to parameter $\theta_p$ (after lowering `PRX`/`U3` gates into Pauli rotations) yields the **exact untied parameter-shift gradient**:

$$\frac{\partial E}{\partial \theta_p} = \sum_{u:\,p(u)=p} \frac{s_u}{2}\left(E_u^+ - E_u^-\right)$$

When the positive and negative shifted expectations are estimated from independent shot batches (with variances $\mathrm{Var}_u^+$ and $\mathrm{Var}_u^-$), the variance of the gradient estimator propagates exactly as:

$$\mathrm{Var}\!\left(\partial_{\theta_p}\hat{E}\right) = \sum_{u:\,p(u)=p} \frac{s_u^2}{4}\left(\mathrm{Var}_u^+ + \mathrm{Var}_u^-\right)$$

In `grad.h`, **`hyq_eval_psr_gradient`** performs this untied Pauli-rotation lowering and chain rule in a **single `hyq_request`** (exact at `shots = 0` or QWC-grouped at `shots > 0`), returning `(E, Var(E), grad[P], grad_var[P], flags, cost)`. Because each gate occurrence is shifted independently, it is **100% exact for every circuit**—including `RY-CZ`, `U3` HEA, `PRX`, `NP-Fabric` (`Givens`/`QNP`), `UCCSD`, and arbitrary real- or irrational-weighted `QAOA`.

### Generalized Wierichs Paired $2R_p$-Shift Rule (Commensurate Parameters)

When a parameter $\theta_p$ drives multiple gates whose scales $s_u$ are all exact integer multiples of a common base scale $s_{p,0}$, the slice $E(\theta_p)$ is a finite trigonometric polynomial of degree $R_p$ in $x = s_{p,0}\theta_p$:

$$E(\theta_p) = a_0 + \sum_{k=1}^{R_p}\bigl(a_k \cos(k s_{p,0}\theta_p) + b_k \sin(k s_{p,0}\theta_p)\bigr)$$

Wierichs et al.'s general parameter-shift rule differentiates any degree-$R_p$ trigonometric polynomial using $R_p$ symmetric shift pairs ($\delta_\mu$ measured in base-scale angle units, so parameter $\theta_p$ shifts by $\pm \delta_\mu / s_{p,0}$):

$$\delta_\mu = \frac{(2\mu - 1)\pi}{2 R_p}, \qquad w_\mu = \frac{(-1)^{\mu - 1}}{4 R_p \sin^2(\delta_\mu / 2)}, \qquad \mu = 1, \dots, R_p$$

$$\frac{\partial E}{\partial \theta_p} = s_{p,0} \sum_{\mu=1}^{R_p} w_\mu \left[E\!\left(\theta_p + \frac{\delta_\mu}{s_{p,0}}\right) - E\!\left(\theta_p - \frac{\delta_\mu}{s_{p,0}}\right)\right]$$

$$\mathrm{Var}\!\left(\partial_{\theta_p}\hat{E}\right) = s_{p,0}^2 \sum_{\mu=1}^{R_p} w_\mu^2 \left(\mathrm{Var}_+^{(\mu)} + \mathrm{Var}_-^{(\mu)}\right)$$

Check the two most common cases:
- **$R_p = 1$:** $\delta_1 = \frac{\pi}{2}$, $\sin^2(\pi/4) = \frac{1}{2}$, so $w_1 = \frac{1}{2}$—recovering the standard 2-shift rule with variance factor $s_{p,0}^2 / 4$.
- **$R_p = 2$ (e.g., `Givens` rotations):** $\delta_1 = \frac{\pi}{4}, \delta_2 = \frac{3\pi}{4}$, requiring `4` evaluations instead of approximating a period-$4\pi$ curve with a single `±π/2` shift.

Because **`hyq_psr_opt_new`** only shifts the parameter vector $\theta$ itself, it works as a drop-in `hyq_opt` adapter directly inside **`hyq_vqe_new`**, **`hyq_vqd_new`**, **`hyq_ssvqe_new`**, and commensurate **`hyq_qaoa_new`**. Why do `VQD` and `SSVQE` work without modification? By **linearity of differentiation**:

- `VQD` optimizes $E(\theta) + \sum_k \beta_k |\langle \psi_k | \psi(\theta)\rangle|^2$, where each overlap penalty is the expectation value of the Hermitian projector $O_k = |\psi_k\rangle\langle\psi_k|$.
- `SSVQE` optimizes $\sum_k w_k \langle \phi_k | U^\dagger(\theta) H U(\theta) | \phi_k \rangle$, a weighted sum of expectations over orthogonal input states.

Any finite sum of expectations obeys the exact same Wierichs shift frequencies and weights!

### Choosing Between Untied Lowering and Wierichs $2R_p$-Shift

| Mechanism | API (Phase 15 `grad.h`) | Circuit Requirement | Incommensurate `QAOA`? | Where Used |
|---|---|---|---|---|
| **Untied Pauli lowering** | `hyq_eval_psr_gradient`, `hyq_grad_vqe_new` | Any circuit (`PRX`/`U3` lowered to Pauli rotations) | **Exact** (always works) | Standalone grads, `Natural-Adam`, arbitrary `QAOA` |
| **Wierichs $2R_p$-shift** | `hyq_psr_opt_new` (`HYQ_PSR_STRICT` default) | Commensurate parameter scales (`hyq_inspect_param_spectrum`) | **Rejected (`NULL`)** unless `HYQ_PSR_FALLBACK_FD` | Drop-in `hyq_opt` for `VQE`, `VQD`, `SSVQE`, commensurate `QAOA` |

---

## 3. Trap `#52`: Why Circuit-Blind Shifts Fail Silently

> **Pedagogical Warning — [Trap #52](../_shared/traps.md):** Never implement a "circuit-blind" scalar `±π/2` PSR or 3-point period-$2\pi$ Rotosolve/NFT inside `opt/` without inspecting `hyq_circuit`'s occurrence spectrum. Five distinct failure modes produce **silently wrong gradients or false convergence**:

1. **(a) `QAOA` `RX(2 * beta_l)` identically-`0.0` gradient bug:**
   Under `HYQ_QAOA_MIXER_X`, each mixer parameter $\beta_\ell$ drives $n$ gates `RX(2 * beta_l)` (`scale = 2.0`). A blind scalar shift $\beta_\ell \pm \frac{\pi}{2}$ shifts every gate angle by $2(\pm \frac{\pi}{2}) = \pm \pi$. Because $\cos(\phi + \pi) = \cos(\phi - \pi)$ and $\sin(\phi + \pi) = \sin(\phi - \pi)$ identically, $E(\beta_\ell + \pi/2) - E(\beta_\ell - \pi/2) \equiv 0.0$ for every state and every Hamiltonian—reporting a zero gradient and false `converged = 1` on **step `0`**.

2. **(b) `Givens` `scale = ±0.5` `41.4%` gradient bias:**
   `HYQ_NP_QUBIT_GIVENS` drives $R_p = 2$ Pauli rotations at `scale = ±0.5` (period $4\pi$). Applying a blind `±π/2` shift to a single $\sin(\theta/2)$ term yields $\frac{1}{2}[\sin(\pi/4) - \sin(-\pi/4)] = \frac{\sqrt{2}}{2} \approx 0.7071$ instead of the true derivative $\frac{1}{2} = 0.5$—a relative bias of:
   $$\frac{\sqrt{2}/2 - 1/2}{1/2} = \sqrt{2} - 1 \approx 41.4\%$$

3. **(c) Incommensurate weighted `QAOA` `gamma_l`:**
   A cost parameter $\gamma_\ell$ multiplies every diagonal term by `2 * c_t`. When weights $c_t$ have irrational or incommensurate ratios, $E(\gamma_\ell)$ is almost-periodic rather than a finite-degree trigonometric polynomial. No scalar shift rule is exact; `hyq_psr_opt_new` (`HYQ_PSR_STRICT`) and `hyq_rotosolve_opt_new` reject the circuit with `NULL` instead of returning a silent biased answer. Use untied lowering (`hyq_eval_psr_gradient` / `hyq_grad_vqe_new`) or explicitly opt into `HYQ_PSR_FALLBACK_FD`.

4. **(d) Noisy NFT / Rotosolve stale `E_0` reuse drift:**
   In noiseless 2-eval sweeps, the optimal energy found for coordinate $p - 1$ is reused as $E_0$ for coordinate $p$. Under finite shot noise (`variances != NULL && variances[0] > 0`), taking the minimum of the previous noisy cosine curve introduces downward selection bias: reusing that artificially low $E_0$ biases $\alpha = E_0 - (E_+ + E_-)/2$ systematically negative and stalls optimization. **Rule:** always re-evaluate all `3` points (or all `2R_p + 1` DFT points) fresh whenever variance is non-zero.

5. **(e) Dead-parameter `atan2(0, 0)` `-π/2` jump:**
   Ostaszewski's classic formula $-\frac{\pi}{2} - \operatorname{atan2}(2E_0 - E_+ - E_-,\; E_+ - E_-)$ evaluates $\operatorname{atan2}(0, 0) = 0$ on a flat or unused parameter ($\alpha = \beta = 0$), jumping the parameter by $-\frac{\pi}{2}$ on every sweep! Guarding with `hypot(alpha, beta) == 0 ? 0.0 : atan2(-beta, -alpha)` keeps dead parameters strictly stationary ($\delta^* = 0$).

---

## 4. Rotosolve / NFT (3-Point Cosine & Generalized DFT)

`hyq_rotosolve_opt_new` performs exact coordinate-wise global minimization along each commensurate parameter $\theta_p$ (in scaled angle $\delta = s_{p,0}(\theta_p - \theta_{p,0})$):

### Degree $R_p = 1$: Exact 3-Point Cosine Update

Because $E(\delta) = c_0 + \alpha\cos\delta + \beta\sin\delta$, evaluating at $\delta \in \{0, +\pi/2, -\pi/2\}$ yields $(E_0, E_+, E_-)$ and determines the curve uniquely:

$$c_0 = \frac{E_+ + E_-}{2}, \qquad \alpha = E_0 - \frac{E_+ + E_-}{2}, \qquad \beta = \frac{E_+ - E_-}{2}$$

Rewriting $(\alpha, \beta) = A(\cos\phi, \sin\phi)$ with $A = \operatorname{hypot}(\alpha, \beta)$ gives $E(\delta) = c_0 + A\cos(\delta - \phi)$, minimized when $\cos(\delta^* - \phi) = -1$:

$$\delta^* = \begin{cases} 0, & \operatorname{hypot}(\alpha, \beta) = 0, \\ \operatorname{atan2}(-\beta, -\alpha), & \operatorname{hypot}(\alpha, \beta) > 0. \end{cases}$$

- **Evaluation count:** `2` evaluations per coordinate when noiseless (reusing $E_0$ from the previous step), or **`3` fresh evaluations** whenever `variances != NULL && variances[0] > 0` ([Trap #52d](../_shared/traps.md)).
- **Dead-parameter safety:** $\alpha = \beta = 0$ returns $\delta^* = 0$ ([Trap #52e](../_shared/traps.md)).

### Degree $2 \le R_p \le \text{max\_fourier\_degree}$: Generalized DFT Rotosolve

For commensurate multi-occurrence parameters (such as `Givens` rotations with $R_p = 2$), $E(\delta)$ is a degree-$R_p$ trigonometric polynomial with $2R_p + 1$ real coefficients:

$$E(\delta) = a_0 + \sum_{k=1}^{R_p}\bigl(a_k \cos(k\delta) + b_k \sin(k\delta)\bigr)$$

Sampling $E(\delta_j)$ on the uniform grid $\delta_j = \frac{2\pi j}{2R_p + 1}$ ($j = 0, \dots, 2R_p$) reconstructs every Fourier coefficient exactly via an $O(R_p^2)$ discrete Fourier transform:

$$a_0 = \frac{1}{2R_p + 1}\sum_{j=0}^{2R_p} E(\delta_j), \qquad a_k = \frac{2}{2R_p + 1}\sum_{j=0}^{2R_p} E(\delta_j)\cos(k\delta_j), \qquad b_k = \frac{2}{2R_p + 1}\sum_{j=0}^{2R_p} E(\delta_j)\sin(k\delta_j)$$

`hyq_rotosolve_opt_new` then locates the global 1D minimum on $[-\pi, \pi)$ using a `16 R_p`-point bracket scan followed by local Brent/Newton refinement. Any circuit containing an incommensurate parameter or `fourier_degree > max_fourier_degree` is cleanly rejected with `NULL` rather than returning a biased fit.

---

## 5. Classical First-Order, Quasi-Newton & Derivative-Free Workhorses

All Layer A constructors live in `include/hyq/opt_ext.h` (pure C99, zero circuit coupling, zero mutable global state):

### First-Order Gradient Optimizers (`hyq_grad_opt *`)

- **`Adam` / `AMSGrad` / `AdamW` (`hyq_adam_new`):** Adaptive first/second moment updates with optional `amsgrad = 1` (enforcing non-decreasing effective variance $\hat{v}_t = \max(\hat{v}_{t-1}, v_t)$), decoupled `AdamW` `weight_decay`, L2 `max_grad_norm` clipping, and learning-rate schedules (`CONSTANT`, `COSINE`, `INV_SQRT`).
- **`Momentum-SGD` (`hyq_sgd_new`):** Classical and Nesterov momentum with the same learning-rate schedules, clipping, and variance damping.
- **Rosalin / iCANS-Style SNR Variance Step-Damping (`snr_damping > 0`):** On shot-noisy circuits, `hyq_grad_opt::tell` receives per-coordinate gradient variances `grad_var[j]`. Whenever `grad_var != NULL`, coordinate $j$'s update is damped by its signal-to-noise factor:
  $$\text{scale}_j = \frac{\hat{g}_j^2}{\hat{g}_j^2 + c_{\mathrm{snr}}\,\mathrm{grad\_var}_j}$$
  When the estimated slope is well above its shot error bar, $\text{scale}_j \approx 1$ (full step). When noise dominates ($\hat{g}_j^2 \ll \mathrm{grad\_var}_j$), the factor shrinks smoothly toward $0$, suppressing random-walk jitter without stopping progress along high-SNR coordinates.

### Quasi-Newton Optimizer (`hyq_grad_opt *`)

- **`L-BFGS` / `L-BFGS-B` (`hyq_lbfgs_new`):**
  - **Box constraints:** Optional `[lower_bounds, upper_bounds]` with projected-gradient convergence, generalized Cauchy point, and active-set subspace step.
  - **Cautious Li-Fukushima curvature filter:** Non-convex VQA landscapes can produce zero or negative curvature pairs $(s_k, y_k)$. Pairs are accepted into the limited-memory buffer only when:
    $$s_k^T y_k > 10^{-10}\,\|s_k\|_2\,\|y_k\|_2$$
  - **Strong Wolfe / Armijo backtracking state machine:** Uses `need_value_out`/`need_grad_out` so Strong Wolfe trials request `(1, 1)` (reusing accepted $\alpha = 1$ evaluations with zero extra calls) and Armijo backtracks request `(1, 0)`.

### Finite-Difference Bridge & Derivative-Free Optimizers (`hyq_opt *`)

- **`FDGradOpt` bridge (`hyq_fd_grad_opt_new`):** Wraps any `hyq_grad_opt *` as a standard `hyq_opt *`, emitting **one** `hyq_opt::ask` batch per gradient step—either central (`2n`/`2n+1` points) or forward (`n+1` points)—and only `1` point when `need_grad == 0`. Shot variances propagate analytically:
  $$\mathrm{Var}(g_j) = \frac{\mathrm{Var}_+ + \mathrm{Var}_-}{4 h^2} \quad (\text{central}), \qquad \mathrm{Var}(g_j) = \frac{\mathrm{Var}_+ + \mathrm{Var}_0}{h^2} \quad (\text{forward})$$
- **`2-SPSA` (`hyq_spsa2_new`, Spall 2000):** Second-order stochastic approximation emitting `4` points per iteration in one batch using stateless SplitMix64 Rademacher draws, a moving-average symmetrized Hessian, a pre-normalized Jacobi PSD floor, and a `max_step_norm` cap.
- **`Powell` (`hyq_powell_new`):** Conjugate-direction search using safeguarded Brent 1D line searches and maximum-decrease direction replacement.
- **Gao-Han `Nelder-Mead` (`hyq_nelder_mead_new`, 2012):** Dimension-adaptive simplex parameters improving scaling over fixed-coefficient Nelder-Mead, emitting the initial `n+1` simplex and `n`-point shrinks as single batches.

---

## 6. `QNG` vs. $O(1)$-Circuit `QN-SPSA` & `Natural-Adam`

Standard gradient descent updates $\theta \leftarrow \theta - \eta \nabla E(\theta)$, treating every parameter angle as equally important. **Quantum Natural Gradient (QNG)** replaces the Euclidean step with the geometry of Hilbert space via the Fubini-Study metric tensor $g(\theta)$:

$$g(\theta)\,\Delta\theta = -\eta\,\nabla E(\theta)$$

Following [adaptive.h](../include/hyq/adaptive.h)'s convention ($g = \frac{1}{4}\mathrm{Cov}$), for a small displacement $\delta$ the state fidelity satisfies:

$$F(\theta, \theta + \delta) = |\langle \psi(\theta) | \psi(\theta + \delta)\rangle|^2 = 1 - \delta^T g(\theta)\,\delta + O(\|\delta\|^3)$$

- **Already shipped (`adaptive.h`):** `hyq_qng_new` evaluates exact `DIAG`, `BLOCK_DIAG`, or `FULL` Fubini-Study metrics.
- **Phase 15 additions (`grad.h`):** `hyq_eval_fubini_study` exposes standalone `DIAG`/`BLOCK_DIAG`/`FULL` metric evaluation in 1 `hyq_request`, and `hyq_grad_vqe_new` pairs exact untied PSR gradients with any `hyq_grad_opt` plus optional `metric_kind` in `{NONE, DIAG, BLOCK_DIAG, FULL}`—giving **`Natural-Adam`** and **`Natural-Momentum`**.

### Gacon et al. (2021) $O(1)$-Circuit `QN-SPSA` (`hyq_qnspsa_new`)

Instead of measuring $O(P)$ or $O(P^2)$ metric entries directly, **`QN-SPSA`** probes the fidelity curvature along two independent Rademacher vectors $\Delta_1, \Delta_2 \in \{-1, +1\}^P$ using just **4 overlap circuits** (`ADJOINT`, `DESTRUCTIVE_SWAP`, or `SWAP_TEST`) plus **2 energy QWC points**—all packed into **1 `hyq_request` (`6` items/step)** regardless of parameter count $P$:

$$\delta F_k = F(\theta_k, \theta_k + c_k\Delta_1 + c_k\Delta_2) - F(\theta_k, \theta_k + c_k\Delta_1) - F(\theta_k, \theta_k - c_k\Delta_1 + c_k\Delta_2) + F(\theta_k, \theta_k - c_k\Delta_1)$$

Because $\delta F_k \approx -4 c_k^2 (\Delta_1^T g \Delta_2)$, the unbiased symmetrized single-step metric estimator matching `adaptive.h`'s $\frac{1}{4}\mathrm{Cov}$ convention is:

$$\hat{g}^{(k)} = -\frac{\delta F_k}{8 c_k^2}\left(\Delta_1 \Delta_2^T + \Delta_2 \Delta_1^T\right)$$

Check the expectation: $\mathbb{E}\!\left[\frac{4 c_k^2 (\Delta_1^T g \Delta_2)}{8 c_k^2}(\Delta_1\Delta_2^T + \Delta_2\Delta_1^T)\right] = \frac{1}{2}(g + g^T) = g$. Because a single-step rank-2 estimate is noisy and indefinite, `hyq_qnspsa_new` stabilizes it with:
1. **Moving average:** $\bar{g}^{(k)} = \frac{k}{k+1}\bar{g}^{(k-1)} + \frac{1}{k+1}\hat{g}^{(k)}$, initialized at $\bar{g}^{(0)} = I_P$.
2. **Pre-normalized Jacobi PSD floor + Tikhonov damping** before solving $\bar{g}^{(k)}\,\Delta\theta = -\eta\,\hat{\nabla} E$.
3. **`max_step_norm` cap** and an optional **blocking check** to reject harmful noisy jumps.

### Circuit-Cost-Per-Step Comparison

Let $P$ be the number of parameters, $G$ the number of QWC Hamiltonian measurement groups, $L$ the number of ansatz layers, and $R_p$ the Fourier degree of parameter $p$ (with $n_{\text{occ}}$ total Pauli-rotation occurrences after lowering).

| Optimizer | Energy Items / Step | Metric / Extra Items / Step | Asymptotic Scaling | Noise Tolerance | Step-Size Tuning |
|---|---|---|---|---|---|
| **`1-SPSA`** (`opt.h`) | $2 G$ | $0$ | **$O(1)$** | High | Sensitive (`a`, `c`) |
| **`2-SPSA`** (`opt_ext.h`) | $4 G$ | $0$ | **$O(1)$** | High (better conditioning) | Moderate |
| **`QN-SPSA`** (`grad.h`) | $2 G$ | $4$ overlap circuits | **$O(1)$** (`6` base items) | High + geometry-aware | Moderate |
| **`Rotosolve` ($R_p = 1$)** | $2 P G$ (noiseless) / $3 P G$ (noisy) | $0$ | $O(P)$ per sweep | Moderate (`3` fresh evals) | **None** |
| **`Rotosolve` (DFT, $R_p \ge 2$)** | $\sum_p (2R_p + 1) G$ | $0$ | $O(\sum_p R_p)$ per sweep | Moderate (fresh evals) | **None** |
| **`PSR + Adam / L-BFGS`** | $2 n_{\text{occ}} G$ (untied) or $\sum_p 2R_p G$ (Wierichs) | $0$ | $O(n_{\text{occ}})$ or $O(\sum_p R_p)$ | High with `snr_damping` (`Adam`) / Low (`L-BFGS`) | Low |
| **`QNG` (`DIAG`)** (`adaptive.h` / `grad.h`) | $2 n_{\text{occ}} G$ (gradient) | $O(P)$ expectation circuits | $O(P)$ | Moderate | Low |
| **`QNG` (`BLOCK_DIAG`)** | $2 n_{\text{occ}} G$ (gradient) | $O(L)$ layer-cov circuits | $O(P + L)$ | Moderate | Low |
| **`QNG` (`FULL`)** | $2 n_{\text{occ}} G$ (gradient) | $O(P^2)$ metric circuits | $O(P^2)$ | Sensitive to shot noise | Low |

*(For `Natural-Adam` via `hyq_grad_vqe_new`, add the chosen `metric_kind` cost column to the untied PSR gradient row. Concrete wall-clock and equal-shot benchmark numbers will be inserted in Wave 2 after `r025c` completes.)*

---

## 7. Decision Guide: "Which Optimizer Should I Pick?"

| Problem Regime | Recommended First Choice | Why / Key Settings |
|---|---|---|
| **Noiseless / exact (`shots = 0`), smooth, moderate $P$** | **`L-BFGS` + exact PSR** (`hyq_lbfgs_new` + `hyq_psr_opt_new` or `hyq_grad_vqe_new`) | Superlinear convergence with Strong Wolfe reuse; cautious Li-Fukushima filter handles non-convexity |
| **Noiseless, box-constrained parameters** | **`L-BFGS-B` + exact PSR** | Generalized Cauchy point + active-set subspace enforces `[lower_bounds, upper_bounds]` cleanly |
| **Noiseless or light shots, tied `R_p = 1` / `Givens` `R_p = 2` ansatz** | **`Rotosolve` / DFT** (`hyq_rotosolve_opt_new`) | Zero learning-rate tuning; exact global 1D coordinate minimum; always re-evals fresh when noisy |
| **Weighted / irrational `QAOA` `gamma_l`** | **`hyq_grad_vqe_new` + `Adam` or `L-BFGS`** (untied PSR) | Exact chain rule on arbitrary real weights; `HYQ_PSR_STRICT` / `Rotosolve` intentionally reject incommensurate scales ([Trap #52](../_shared/traps.md)) |
| **Shot-noisy, moderate-to-high $P$, gradient available** | **`Adam` / `AMSGrad` + SNR damping** (`snr_damping > 0`) | Smoothly damps low-SNR coordinates using analytic `grad_var` from PSR |
| **Shot-noisy, high $P$ ($P \ge 16$), tight circuit budget** | **`QN-SPSA`** (`hyq_qnspsa_new`) or **`2-SPSA`** | Constant `O(1)` circuits per step (`6` items for `QN-SPSA`, `4` for `2-SPSA`) beats equal-budget `1-SPSA` on ill-conditioned bowls |
| **Low-D derivative-free or non-smooth black box** | **`Powell`**, **Gao-Han `Nelder-Mead`**, or **`COBYLA`** | Zero gradient assumptions; watch [Trap #36](../_shared/traps.md) for `COBYLA` at $n \ge 17$ |
| **Multimodal / non-convex noisy search** | **`CMA-ES`** (`hyq_cmaes_new`) | Adapts full Gaussian covariance from ranked population samples ([Trap #37](../_shared/traps.md)) |
| **Small-to-medium $P$ needing exact Hilbert-space geometry** | **`hyq_qng_new`** (`adaptive.h`) or **`Natural-Adam`** (`hyq_grad_vqe_new`) | Exact `DIAG`/`BLOCK_DIAG`/`FULL` Fubini-Study preconditioning |

### Wave 2 Preview & Live Tutorial

In **Wave 2** (after `r025a`–`r025c` close), this chapter will be updated with verified code snippets and measured equal-circuit / equal-shot convergence tables, alongside a new live-executed Jupyter notebook (Tutorial `4.15`) registered in [wiki/jupyter_tutorials/CONTEXT.md](jupyter_tutorials/CONTEXT.md).

---

## Further Reading

- Previous: [12 — Ising, QUBO, HUBO & D-Wave Annealing (`qising`)](12-ising-qubo-hubo-and-dwave-annealing.md)
- Related chapters: [06 — Optimizers & Hybrid Quantum Algorithms](06-optimizers-and-algorithms.md) · [11 — Excited States, VarQITE & Shadow-Pool ADAPT-VQE (plus Live Cloud Providers)](11-excited-states-varqite-and-shadow-adapt.md) · [07 — Honesty & Reproducibility](07-honesty-and-reproducibility.md)
- Existing specs & traps: [opt.h](../include/hyq/opt.h) · [adaptive.h](../include/hyq/adaptive.h) · [traps.md](../_shared/traps.md) (`#2`, `#8`, `#36`, `#37`, `#48`, `#49`, `#52`)
- Tutorials index: [jupyter_tutorials/CONTEXT.md](jupyter_tutorials/CONTEXT.md)
