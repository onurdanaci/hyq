# 06 — Optimizers & Hybrid Quantum Algorithms

This chapter introduces the classical optimizers in [opt.h](../include/hyq/opt.h), the six hybrid quantum algorithm families in [alg.h](../include/hyq/alg.h), and the additive `QAOA` constructor in [qaoa.h](../include/hyq/qaoa.h) (`r016`, shipped on frozen `HYQ_ABI = 3` alongside `cal.h`).

## 1. Classical Optimizers for Noisy Landscapes (`opt.h`)

Quantum objective functions are noisy (due to finite shots and hardware drift) and expensive to evaluate. Every optimizer in `hyq` implements the `hyq_opt` ask/tell vtable (`ask()`, `tell()`, `best()`).

| Optimizer / Helper | Constructor | Core Idea | Best For |
|---|---|---|---|
| **SPSA** | `hyq_spsa_new` | Perturbs *all* parameters simultaneously along a random $\pm 1$ direction; estimates the gradient in just **2 evaluations** regardless of `nparams` | High-dimensional noisy variational landscapes |
| **CMA-ES** | `hyq_cmaes_new` | Maintains a multivariate Gaussian search distribution (mean, step size $\sigma$, covariance $C$) and adapts it from the top-ranked population samples | Non-convex, multimodal, or ill-conditioned landscapes |
| **COBYLA** | `hyq_cobyla_new` | Builds a linear model on an $n+1$-vertex simplex inside a trust region of radius $\Delta$ / $\rho$ | Smooth, low-to-moderate-dimension problems |
| **Damped Gauss-Newton** | `hyq_gauss_newton_step` | Solves $(J^T J + \lambda I)\,\Delta\theta = -J^T r$ for $m$ residuals and $n$ parameters | Nonlinear least-squares subproblems (e.g., `VQLS`) |

### 2D Optimizer Intuition & SPSA Gradient Formula

```text
  SPSA: 2 random ±1 probes/step        CMA-ES: adapt Gaussian (μ, σ, C)     COBYLA: linear simplex TR
     θ+ = θ + cΔ  (eval 1)                 • •  ○   elite top-μ               v2
          ╲                                 • ● ↗   stretch ellipse            ╱ ╲
           θ ──► step −a ĝ                 ○  ○                               v0──v1 (radius Δ/ρ)
          ╱
     θ− = θ − cΔ  (eval 2)
```

$$\hat{g}_k(\theta) = \frac{f(\theta + c_t \Delta) - f(\theta - c_t \Delta)}{2 c_t \Delta_k}, \qquad \Delta_k \in \{-1, +1\}$$

> **Subtle optimizer traps already fixed in `hyq`:**
> - **COBYLA** can enter a `TR <-> GEOM` period-2 cycle for $n \ge 17$ unless gated by a per-$\rho$ failure counter and factored row scales ([Trap #36](../_shared/traps.md)).
> - **CMA-ES**'s lazy eigendecomposition schedule counts **evaluations**, not generations, and must check finiteness of $C$ on every generation ([Trap #37](../_shared/traps.md)).
> - **Never pass a fixed RNG seed** across optimizer steps—otherwise shot noise becomes a frozen landscape that `COBYLA`/`CMA-ES` overfit ([Trap #8](../_shared/traps.md)).

## 2. The Seven Hybrid Algorithm Families (`alg.h` + `qaoa.h`)

All seven algorithms construct a `hyq_alg` handle that talks exclusively through [core.h](../include/hyq/core.h) requests—never touching `device.h`, `compile.h`, `sim.h`, or `cal.h`.

### 1. `VQE` — Variational Quantum Eigensolver (`hyq_vqe_new`)
- **Goal:** Find the ground-state energy (smallest eigenvalue) of a Pauli Hamiltonian $H = \sum_k c_k P_k$.
- **Intuition:** Prepare a parameterized trial state $|\psi(\theta)\rangle$ and ask a classical `hyq_opt` optimizer to minimize $\langle \psi(\theta) | H | \psi(\theta) \rangle$.
- **Key options (`hyq_vqe_options`):** `group_commuting = 1` groups qubit-wise commuting (QWC) Pauli terms into shared measurement basis tails (`hyq_item.tail`) to cut circuit counts; `shots_per_group = 0` computes direct $\langle H \rangle$ and sets `HYQ_FLAG_EXACT`.

```text
  VQE shared body + QWC basis tail:
  q0 ──[  U(θ)  ]──[ H ]── Mz   (measures X on q0,
  q1 ──[  U(θ)  ]──[S†H]── Mz    Y on q1 in one shot batch)
```

- **Links:** [c_molecule_vqe_skqd.c](../examples/c_molecule_vqe_skqd.c), [py_fault_tolerant_vqe.py](../examples/py_fault_tolerant_vqe.py), [01 — VQE H₂O 8Q](jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb)

### 2. `SKQD` — Sample-Based Krylov Quantum Diagonalization (`hyq_skqd_new`)
- **Goal:** Estimate low-lying energies of a sparse Hamiltonian $H$ without a variational optimization loop.
- **Intuition:** Starting from a reference state $|\phi_0\rangle$, evolve forward in discrete Trotter time steps $e^{-i H k \Delta t}|\phi_0\rangle$ for $k = 0, \dots, K-1$, measure bitstrings (`HYQ_COUNTS`), filter them by physical particle/spin symmetry rules (`hyq_symmetry_rule`: `popcount(b & mask) == popcount`), and classically diagonalize $H$ projected onto that compact subspace.
- **Caveats:** Do not trust small-subspace noise luck ([Trap #17](../_shared/traps.md)), keep ZNE off ([Trap #9](../_shared/traps.md)), and note that `HYQ_COUNTS` validation rejects mismatched shot sums or out-of-range keys ([Trap #31](../_shared/traps.md)).
- **Links:** [c_molecule_vqe_skqd.c](../examples/c_molecule_vqe_skqd.c), [06 — QKD/SKQD & VQE H₂O 8Q](jupyter_tutorials/06_qkd_skqd_vqe_h2o_8q.ipynb)

### 3. `VQLS` — Variational Quantum Linear Solver (`hyq_vqls_new`)
- **Goal:** Solve a real sparse linear system $A x = b$ (where $A$ is given as `hyq_csr`).
- **Intuition:** Adjust an ansatz circuit (with optional iterative residual refinement `refine_passes`) so the normalized state $|x(\theta)\rangle$ aligns with $|b\rangle$ under $A$, using `hyq_gauss_newton_step` with damping `gn_damping`.
- **Ansatz reachability trap ([Trap #1](../_shared/traps.md)):** Simultaneous full-layer `CZ` ansatze fail to reach random real states on both 3Q and 4Q lines. Always apply `CZ` on one bond at a time dressed with `RY` on both active qubits.
- **Honesty trap ([Trap #2](../_shared/traps.md)):** Classical history mixing of old trial vectors can let *random* circuits appear to solve $Ax = b$—always compare against the equal-budget random control!

```text
  VQLS ansatz — single-bond RY-CZ (reachable) vs. full-layer CZ (Trap #1):
  GOOD: q0 ─[RY]─●─      q1 ─[RY]─●─[RY]─●─      q2 ─      [RY]─●─
  BAD:  q0 ──────●──     q1 ──────●──────●──     q2 ────────────●──  (conserves <Y0Y2>)
```

- **Links:** [c_hydraulic_vqls.c](../examples/c_hydraulic_vqls.c), [04 — VQLS 8Q Linear System](jupyter_tutorials/04_vqls_8q_linear_system.ipynb)

### 4. `RT-QKLS` — Real-Time Quantum Krylov Linear Solver (`hyq_rtqkls_new`)
- **Goal:** Solve a Pauli-decomposed linear system $A x = b$ using a real-time Krylov subspace.
- **Intuition:** Build the Krylov basis $\{e^{-i A k \Delta t}|b\rangle\}_{k=0}^{K-1}$, measure the overlap matrix $S_{jk}$ and projected normal-equation vectors (`assume_toeplitz = 1` reduces overlaps from $O(K^2)$ to $O(K)$), and solve the $S$-whitened system classically with singular-value cutoff `svd_reg_cutoff`.
- **Caveats:** Apply the `1e-12` numerical floor strictly to $S$, never to $W^H M W$ ([Trap #32](../_shared/traps.md)), and keep ZNE off by default ([Trap #9](../_shared/traps.md)).
- **Links:** [05 — RT-QKLS 8Q Linear System](jupyter_tutorials/05_rtqkls_8q_linear_system.ipynb)

### 5. `HHL` — Harrow-Hassidim-Lloyd Linear Solver (`hyq_hhl_new`)
- **Goal:** Prepare a quantum state proportional to $|x\rangle \propto A^{-1}|b\rangle$.
- **Intuition:** Three conceptual stages:
  1. **Quantum Phase Estimation (QPE):** Use `clock_qubits = m` phase bits to estimate the eigenvalues $\lambda$ of $A$ via evolution $e^{i A t_0}$.
  2. **Controlled Rotation:** Rotate an ancilla qubit by $\arcsin(C / \tilde{\lambda})$ where `inv_scale_c` $= C \le \min|\lambda|$.
  3. **Uncompute QPE & Post-Select:** Measure the ancilla in $|1\rangle$ to leave $|x\rangle \propto A^{-1}|b\rangle$.
- **Critical QPE Nyquist Bound (Trap #40):** Because `hyq_hhl` decodes the $m$-qubit QPE register as **signed two's complement** $k_s \in [-2^{m-1} + 1, 2^{m-1}]$ (supporting indefinite Hermitian matrices), any eigenvalue with $|\lambda| t_0 > \pi$ **aliases into a negative phase bin** and gets inverted with the wrong sign ([Trap #40](../_shared/traps.md))!
  - Always enforce:
    $$t_0 \le \frac{\pi}{\|A\|_1} \qquad \left(\sum_t |c_t|\, t_0 \le \pi\right)$$
  - Increasing $m$ while violating $t_0 \le \pi / |\lambda|_{\max}$ actually makes fidelity *drop* by sharpening the aliased peak!

```text
  HHL 3-stage circuit + Trap #40 signed two's-complement Nyquist circle:
  |0⟩_a  ───────────[  UCR_Y(C/λ)  ]─────────── M=|1⟩     phase +π (alias boundary!)
  |0⟩^m  ──[ H ]────[  QPE(e^iAt0) ]──[QPE†]──             ╱   |   ╲
  |b⟩    ───────────[  data reg.   ]─────────── |x⟩      (−)   0   (+)  λ·t0 ∈ (−π, +π]
```

> **Which linear solver?**
> - **VQLS (`alg.h`):** Best for sparse real CSR matrices $A$ with short variational depth (watch Trap `#1`/`#2`).
> - **RT-QKLS (`alg.h`):** Best for Pauli-decomposed $A$ without variational optimization (`assume_toeplitz = 1` cuts overlaps to $O(K)$; watch Trap `#9`/`#32`).
> - **HHL (`alg.h`):** Best for studying coherent $|x\rangle \propto A^{-1}|b\rangle$ state preparation and QPE scaling (enforce $t_0 \le \pi / \|A\|_1$; watch Trap `#40`).

- **Links:** [03 — HHL 8Q Linear System](jupyter_tutorials/03_hhl_8q_linear_system.ipynb)

### 6. `QKernel` — Quantum Kernel Methods (`hyq_qkernel_new`)
- **Goal:** Use a quantum feature map $U(x)$ to build a kernel matrix $K_{ij}$ for classification or regression (`HYQ_KERNEL_TASK_GRAM_ONLY`, `KRR`, `SVM`, or `HELSTROM`).
- **Three kernel kinds (`hyq_qkernel_options`):**
  - `HYQ_KERNEL_FIDELITY`: $K_{ij} = |\langle 0 | U^\dagger(x_i) U(x_j) | 0 \rangle|^2$ ($O(N^2)$ pair circuits).
  - `HYQ_KERNEL_PROJECTED`: classical RBF kernel over 1-local Pauli expectations $\langle X_q, Y_q, Z_q \rangle(x_i)$ ($O(N)$ circuits).
  - `HYQ_KERNEL_SWAP_CLASSIFIER`: $n$-copy swap-test Helstrom classifier measuring $\langle Z_a Z_l \rangle$ directly without post-selection. Unlike Gram-matrix kernels, it evaluates training states in coherent superposition (`HYQ_KERNEL_TASK_HELSTROM`) in $O(N_{\text{test}})$ circuits *without* forming an $N \times N$ Gram matrix $K_{ij}$.
- **Numerical safety:** `clip_psd = 1` projects noisy Gram matrices back onto the positive semidefinite cone; KRR solves in the eigenbasis rather than forming $K + \lambda I$ directly when $\lambda$ is tiny; and off-diagonal duplicate rows $x_i = x_j$ are never snapped to `1.0` on noisy/shot backends ([Trap #34](../_shared/traps.md)).

```text
  QKernel 3-way dispatch:
  FIDELITY:        |0⟩──[U(x_j)]──[U†(x_i)]── P(0) = K_ij       (O(N²) circuits)
  PROJECTED:       |0⟩──[U(x_i)]── ⟨X_q, Y_q, Z_q⟩ → RBF        (O(N) circuits)
  SWAP_CLASSIFIER: |0⟩_a─[H]─●─[H]─⟨Z_a Z_l⟩  (coherent train)  (O(N_test) circuits)
```

- **Links:** [py_ourense_qkernel.py](../examples/py_ourense_qkernel.py), [07 — QML PQK Kriging & BO](jupyter_tutorials/07_qml_pqk_kriging_voronoi_bo.ipynb), [08 — QML PQK MNIST PCA+SVM](jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb)

### 7. `QAOA` — Quantum Approximate Optimization Algorithm (`hyq_qaoa_new`)
- **Goal:** Minimize a diagonal classical cost Hamiltonian $H_C = \sum_t c_t Z_{z_t}$ (`x == 0`, `1 <= nqubits <= 62`) over bitstrings $z \in \{0, 1\}^n$ using an alternating cost/mixer circuit of depth $p$ (`1 <= depth_p <= HYQ_QAOA_MAX_DEPTH = 65536`; `nparams = 2p`: $\gamma_0 \dots \gamma_{p-1}, \beta_0 \dots \beta_{p-1}$).
- **Additive ABI:** Lives in [qaoa.h](../include/hyq/qaoa.h) on frozen `HYQ_ABI = 3` (alongside `cal.h`), borrowing the caller's `hyq_opt` without destroying it.
- **Diagonal cost lowering & twirling:** Each diagonal term lowers to `RZ` (1-local), `RZZ` (2-local), or a CNOT-ladder `Z...Z` (higher weight). Because `RZZ` is non-Clifford, Pass 1 decomposes `RZZ` into Clifford 2Q + 1Q before Pauli twirling ([Trap #14](../_shared/traps.md)).
- **Two mixers (`hyq_qaoa_options.mixer_kind`):**
  - `HYQ_QAOA_MIXER_X` *(default)*: prepares $|+\rangle^{\otimes n}$ and applies $\prod_q R_X(2\beta_\ell)$.
  - `HYQ_QAOA_MIXER_XY_RING`: prepares `init_bitstring` with `X` gates and applies even-then-odd ring bonds $\exp(-i\beta_\ell (X_a X_b + Y_a Y_b)/2)$, conserving Hamming weight ($n \ge 2$). Starting from an answer-blind Néel state `0x55` avoids the `0x0F` $\beta = 0$ stationary trap where domain walls never mix at small initial angles.
- **Bitstring decoding (`HYQ_COUNTS`):** Setting `final_sample_shots > 0` runs one final `HYQ_COUNTS` batch at the best angles and reports `values[0]` (best $\langle H_C \rangle$), `values[1]` (best sampled bitstring as `double`, **exact for `nqubits <= 53`**), and `values[2]` (its classical cost $C(z)$ via `hyq_qaoa_eval_cost`).
- **Validated highlights (`M_8` / Exact-Cover):** Achieves `0.9473` / `0.9859` approximation ratios, recovers optimal `z* = 75`, and preserves Hamming weight under `XY_RING` with subspace leakage `<= 2.5e-32`.
- **Gate-angle overflow guard ([Trap #48](../_shared/traps.md)):** Checking only `isfinite(coeff)` and `isfinite(theta[k])` lets `2 * c * theta` (e.g., `RX(2 * beta_l)` at `beta_l = 9e307`) overflow to `+-Inf`, turning `cos/sin(+-Inf)` into `NaN` and collapsing 100% of Z-basis shots to `|11...1>` with `HYQ_OK`. `hyq_qaoa_new` rejects `!isfinite(2 * coeff)` by returning `NULL` at construction (`alg/src/qaoa.c:442`), whereas `!isfinite(max_sc * gamma)` / `!isfinite(2 * beta)` returns `HYQ_E_NUMERIC` during `next()`/`feed()` before calling the backend.

```text
  QAOA mixers:
  MIXER_X: |0⟩─[H]─[ exp(-iγ H_C) ]─[RX(2β)]─      (unconstrained bitstrings)
  XY_RING: |z0⟩────[ exp(-iγ H_C) ]─[XY(β) even/odd ring]─  (fixed Hamming weight)
```

- **Links:** [02 — QAOA 8Q MaxCut/SAT](jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb)

> **Phase 15 update (`HYQ_ABI = 3` untouched):** Additive gradient, quasi-Newton, derivative-free, analytic coordinate-sweep, and $O(1)$-circuit natural-gradient optimizers now live in [opt_ext.h](../include/hyq/opt_ext.h) (`Adam`/`AMSGrad`/`AdamW`, `SGD`, `L-BFGS`/`L-BFGS-B`, `FDGradOpt`, `2-SPSA`, `Powell`, `Nelder-Mead`), [grad.h](../include/hyq/grad.h) (`hyq_inspect_param_spectrum`, `hyq_eval_psr_gradient`, `hyq_eval_fubini_study`, `PSROpt`, `RotosolveOpt`, `QNSPSA`, `GradVQE`), and [py/hyq/optimizers.py](../py/hyq/optimizers.py). See [13 — Gradients & Quantum-Aware Optimizers](13-gradients-and-quantum-aware-optimizers.md) and [glossary/optimizers.md](../glossary/optimizers.md).

### 8. `DQE` — Dissipative Quantum Eigensolver (`hyq_dqe_lindblad_new`, `hyq_dqe_local_new`)
- **Goal:** Cool an $n$-qubit system toward its ground state with **zero classical optimization loop** (`nparams == 0`), **no post-selection**, and **orthogonality breaking** from exact excited eigenstates (when the coupling pool breaks any symmetry protecting the initial sector so $\langle\psi_g|A_m|\psi_{\text{init}}\rangle \neq 0$ and `gap_est` resolves the gap), via unrolled fresh bath ancillas ($a_m = n + m$) on frozen `HYQ_ABI = 3`.
- **Two modes ([dqe.h](../include/hyq/dqe.h), [py/hyq/dqe.py](../py/hyq/dqe.py)):**
  - **Mode A (`DQELindblad`, Ding–Chen–Lin 2024):** quadrature-filtered single-ancilla Lindbladian (`ERF` / `GAUSSIAN`, `STRANG` $O(\tau^2)$ / `FIRST` $O(\tau)$ walk); breaks frustration floors (`3Q` XXZ triangle: $F_{\text{gs}} = 0.9692$ with tuned `gap_est = 0.4, tau = 2`, `{X_q, Y_q}`).
  - **Mode B (`DQELocal`, Cubitt 2023):** zero-Trotter-error `3`-op weak-measurement local projector cooling (`RY`, `PAULI_ROT`, `CX`/`CZ` kick); exact fixed point on frustration-free models, shallow pre-cooler on frustrated models.
- **Safety:** `measure_ancilla_jumps` defaults to `0` because `ReadoutFix(n_sys)` refuses (`HYQ_E_ARG`) jump observables on bath wire `N - 1 >= n_sys` outside the `n_sys` system qubits it corrects.
- **Links:** [14 — Dissipative Quantum Eigensolver](14-dissipative-quantum-eigensolver.md) · [dqe_cooling_demo.py](../examples/dqe_cooling_demo.py) · [glossary/dissipative-quantum-eigensolver.md](../glossary/dissipative-quantum-eigensolver.md)

### 9. Circuit Cutting & Entanglement Forging (`cut.h`, `r027a`–`r027c` `done`)
- **Goal:** Slice an $n$-qubit problem horizontally across wires so it executes on smaller QPUs or multiple coordinated backends (`MuxBackend` / `ParallelMultiQpuBackend`), leaving `HYQ_ABI = 3` frozen.
- **Two tracks ([cut.h](../include/hyq/cut.h), [py/hyq/cut.py](../py/hyq/cut.py), [py/hyq/cut_ffsim.py](../py/hyq/cut_ffsim.py)):**
  - **Track (a) IBM Entanglement Forging (`2N -> N + N`, `0` ancillas):** Schmidt-decomposed `SCHRODINGER` (`ENTANGLING` & `4^d` `PRODUCT`) and stratified `HEISENBERG` Born-transition forging with `SM.10` Jacobi optimization (`HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS` warning on shot-sampled matrices).
  - **Track (b) Leiden Multi-Block Gate Cutting (`2 <= K <= 32`, `max_k n_k + 1`):** pinned branch-0 operator-Schmidt decompositions (corrected `HYQ_CX`), `0`-Toffoli `App. A` cut-local Hadamard tests vs cross-circuit `CTRL_BOTH`, `104 B` `hyq_cut_psd_report` trace-operator violation detector, and `Sub`/`Sign`/`Homotopy` block-coordinate VQE (`HYQ_CUT_INNER_OPT_COBYLA` is a batched compass trust-region search).
- **Links:** [15 — Horizontal Circuit Cutting & Entanglement Forging](15-circuit-cutting-and-entanglement-forging.md) · [cut_forge_workflows.py](../examples/cut_forge_workflows.py) · [glossary/circuit-cutting-and-forging.md](../glossary/circuit-cutting-and-forging.md)

## Further Reading

- Previous: [05 — Error Mitigation: ZNE, DD, Twirling & Readout](05-error-mitigation-zne-dd-twirl-ro.md)
- Next: [07 — Honesty & Reproducibility](07-honesty-and-reproducibility.md) · Phase 15 optimizers: [13 — Gradients & Quantum-Aware Optimizers](13-gradients-and-quantum-aware-optimizers.md) · Phase 16 DQE: [14 — Dissipative Quantum Eigensolver](14-dissipative-quantum-eigensolver.md) · Phase 17 cutting/forging: [15 — Horizontal Circuit Cutting & Entanglement Forging](15-circuit-cutting-and-entanglement-forging.md)
- Primary specs: [opt.h](../include/hyq/opt.h), [opt_ext.h](../include/hyq/opt_ext.h), [alg.h](../include/hyq/alg.h), [grad.h](../include/hyq/grad.h), [qaoa.h](../include/hyq/qaoa.h), [dqe.h](../include/hyq/dqe.h), [cut.h](../include/hyq/cut.h), [traps.md](../_shared/traps.md)
