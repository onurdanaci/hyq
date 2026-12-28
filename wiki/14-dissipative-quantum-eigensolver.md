# 14 — Dissipative Quantum Eigensolver (`DQE`)

> **Phase 16 status (`r026a`–`r026b` `done`, `r026c` Wave 2 drafted — `HYQ_ABI = 3` untouched).** This chapter presents the mathematical foundations, unrolled Stinespring circuit constructions, exact `1Q` analytical anchors, resource budgets, blueprint errata alignments (`E1`–`E9`), and honest convergence limits of `hyq`'s additive Dissipative Quantum Eigensolver ([dqe.h](../include/hyq/dqe.h), [py/hyq/dqe.py](../py/hyq/dqe.py)), with verified live outputs from `Air` CPU and `laptop-01` `RTX 3050 Ti` (`sm_86`) runs.

In [Chapter 06](06-optimizers-and-algorithms.md) and [Chapter 13](13-gradients-and-quantum-aware-optimizers.md), we prepared ground states with **variational quantum algorithms** (`VQE`, `QAOA`, `VQD`, `SSVQE`, `ShadowAdapt`). Those methods place a parameterized ansatz $U(\theta)$ on a quantum processor and let a **classical optimizer** (`SPSA`, `L-BFGS`, `Adam`, `Rotosolve`, `QN-SPSA`) iteratively minimize $\langle\psi(\theta)|H|\psi(\theta)\rangle$.

Variational circuits work well when an ansatz is expressive, trainable, and shallow, yet they face three structural obstacles:

1. **Barren plateaus & local traps:** Deep unstructured ansatze can exhibit exponentially vanishing gradients in $n$, trapping classical optimizers far above the ground-state energy $E_0$.
2. **Ansatz reachability ([Trap #1](../_shared/traps.md)):** If no parameter setting $\theta$ covers the true ground state $|\psi_0\rangle$, no optimizer can reach it.
3. **Closed-system orthogonality lock:** Unitary adiabatic evolution under symmetry, QPE, imaginary-time projection $e^{-\beta H}|\psi_{\text{init}}\rangle / \|e^{-\beta H}|\psi_{\text{init}}\rangle\|$, and Krylov subspaces keep $\langle\psi_0|\psi(t)\rangle \equiv 0$ forever if the initial state is orthogonal to $|\psi_0\rangle$.

**Dissipative quantum cooling** turns quantum mechanics in the opposite direction. Instead of isolating the system from its environment and optimizing parameters classically, we engineer an **artificial cold bath**—a sequence of completely positive trace-preserving (CPTP) quantum channels—that couples our $n$-qubit system to fresh $|0\rangle$ ancilla qubits, extracts excess energy and entropy into the bath, and discards the bath qubits. There is:

- **Zero classical optimization loop** (every emitted cooling circuit has `nparams == 0`);
- **No ansatz reachability bottleneck** — *provided* the coupling pool $\{A_m\}$ breaks every symmetry protecting the initial sector ($\langle\psi_g|A_m|\psi_{\text{init}}\rangle \neq 0$, directly or via intermediate levels) and `gap_est` resolves the spectral gap;
- **No post-selection required** (100% survival probability across every round);
- **Orthogonality breaking** (even an exact excited eigenstate with $|\langle\psi_0|\psi_{\text{init}}\rangle|^2 = 0$ can be cooled down to $|\psi_0\rangle$ when $\{A_m\}$ connects the initial sector to the ground sector and `gap_est` resolves the gap; see §6).

---

## 1. Deferred Bath Reset & Unrolled Stinespring Ancillas (`HYQ_ABI = 3`)

### Why Unitary-Only `hyq_op` Needs Zero ABI Change (`ABI_BLOCKER_DETECTED: NO`)

In frozen `HYQ_ABI = 3` ([core.h](../include/hyq/core.h)), `hyq_op` defines 18 strictly unitary logical opcodes (`HYQ_H = 0` through `HYQ_PAULI_ROT = 17`), with **no mid-circuit `RESET`**, **no mid-circuit `MEASURE`**, and **no classical feed-forward (`c_if`)**. Every backend evolves a circuit from $|0\dots 0\rangle\langle 0\dots 0|$ and evaluates end-of-circuit `HYQ_AVERAGES`, `HYQ_COUNTS`, or `HYQ_EXACT_STATE`.

By **Stinespring's Dilation Theorem** combined with the **Deferred Bath-Reset Principle**, any sequence of $M$ single-ancilla CPTP dissipative channels $\{\mathcal{E}_m\}_{m=0}^{M-1}$ acting on an $n$-qubit system register $\mathcal{H}_{\text{sys}}$ ($\dim = 2^n$),

$$\mathcal{E}_m(\rho) = \mathrm{Tr}_{a}\!\Big(U_m\big(\rho \otimes |0\rangle\langle 0|_a\big)U_m^\dagger\Big) = M_{m,0}\rho M_{m,0}^\dagger + M_{m,1}\rho M_{m,1}^\dagger,$$

is **mathematically identical** to executing a single unitary circuit on $N = n + M$ logical qubits—system qubits $\{0, \dots, n-1\}$ plus $M$ distinct fresh bath ancillas $\{a_0, \dots, a_{M-1}\}$ with $a_m = n + m$, all initialized natively in $|0\rangle$:

$$U_{\text{unrolled}} = U_{M-1}^{(\text{sys}, a_{M-1})} \cdots U_1^{(\text{sys}, a_1)} U_0^{(\text{sys}, a_0)} \big(U_{\text{init}}^{(\text{sys})} \otimes I_{\text{anc}}^{\otimes M}\big).$$

Because step $U_m^{(\text{sys}, a_m)}$ acts exclusively on $\mathcal{H}_{\text{sys}} \otimes \mathcal{H}_{a_m}$ and **never touches** $a_0, \dots, a_{m-1}$ afterward, deferring the partial trace over all bath qubits to the very end yields the exact reduced system density matrix:

$$\rho_{\text{sys}}(M) := \mathrm{Tr}_{a_0, \dots, a_{M-1}}\!\Big(U_{\text{unrolled}}\,|0\rangle\langle 0|^{\otimes (n+M)}\,U_{\text{unrolled}}^\dagger\Big) = (\mathcal{E}_{M-1} \circ \cdots \circ \mathcal{E}_0)\big(\rho_{\text{init}}\big).$$

In `hyq`, evaluating any system observable $H_{\text{sys}} = \sum_t c_t P_t$ whose Pauli bitmasks satisfy `(x | z) < (1ULL << n)` on an $(n+M)$-qubit circuit computes

$$\mathrm{Tr}_{\text{sys}+\text{anc}}\!\Big(\tilde{\rho}_{n+M}\,\big(H_{\text{sys}} \otimes I_{\text{anc}}^{\otimes M}\big)\Big) = \mathrm{Tr}_{\text{sys}}\!\big(\rho_{\text{sys}}(M)\,H_{\text{sys}}\big).$$

Tracing out all $M$ bath ancillas happens **automatically and unconditionally (100% survival probability, zero post-selection)** in the `HYQ_ABI = 3` execution model:

```mermaid
flowchart LR
    INIT["Init U_init on sys (0..n-1) and fresh bath |0> on a_0..a_{M-1}"] --> U0["Step U_0 on (sys, a_0)"]
    U0 --> U1["Step U_1 on (sys, a_1) (a_0 untouched)"]
    U1 --> UM["Step U_{M-1} on (sys, a_{M-1})"]
    UM --> OBS["Measure H_sys x I_anc on sys (automatic trace-out)"]
    OBS --> BACK["Tested in r026a/r026b: ref_sim, NATIVE_SV, PTM_PAULI, SUPEROP_2N, DENSITY_MAT, TRAJECTORIES, CUDA GPU, ZNE/ReadoutFix(n_sys)"]
```

**Exercised with DQE in `r026a`/`r026b`:**
- **Noiseless statevector:** `hyq_ref_statevector_new` (`ref_sim`), `HYQ_SIM_NATIVE_SV`, and CUDA `hyq_sim_gpu_noiseless_new`.
- **Exact noisy superoperators:** `HYQ_SIM_PTM_PAULI`, `HYQ_SIM_SUPEROP_2N`, `HYQ_SIM_DENSITY_MAT` (CPU), and CUDA `hyq_sim_gpu_noisy_new` (`PTM_PAULI`, `SUPEROP_2N`).
- **Stochastic noisy trajectories:** `HYQ_SIM_TRAJECTORIES`.
- **Error mitigation, inspection & downstream:** `hyq_zne_new`, `hyq_readout_fix_new` (safe on `n_sys` wires when `measure_ancilla_jumps = 0`), `CircuitTap`, `hyq.draw`, `QSE`, and `MockCloudProvider`—without needing slow ($1\text{–}2\,\mu\text{s}$) or high-leakage hardware mid-circuit resets.

**ABI-compatible backends not yet run with DQE in `r026a`/`r026b`:** `HYQ_SIM_SCALUQ_SV`, `HYQ_SIM_QULACS_SV`, `hyq_record_new` / `hyq_replay_new`, and Qiskit C / TKET transpilation (alongside live cloud QPU hardware runs).

### Why Single-Ancilla Reset-Emulated or Variational Modes Are Excluded

Two alternative designs are deliberately excluded from `include/hyq/dqe.h`:

1. **Classical partial-trace + amplitude re-preparation reset emulation:** After one dissipative round, $\rho_1$ is mixed ($\mathrm{Tr}(\rho_1^2) < 1$). Re-preparing it on $n$ wires would require peeking at `HYQ_EXACT_STATE`, classically tracing out the ancilla, and synthesizing an $O(2^n)$-CX state-prep tree every round—breaking shot/QPU equivalence, `ZNE`/`ReadoutFix`, and [honesty rules](07-honesty-and-reproducibility.md) ([Trap #2](../_shared/traps.md)).
2. **Variational imaginary-time projection:** McLachlan `VarQITE` (`hyq_varqite_new`) already lives in [adaptive.h](../include/hyq/adaptive.h) (see [Chapter 11](11-excited-states-varqite-and-shadow-adapt.md)). Keeping `dqe.h` strictly non-variational (`nparams == 0`) eliminates ansatz reachability traps while letting any cooled `hyq_owned_circuit` serve directly as the reference state for `hyq_qse_new`, `hyq_noqkd_new`, or `hyq_shadow_adapt_new` on $H \otimes I_{\text{anc}}$.

---

## 2. Mode A — Ding–Chen–Lin (2024) Filtered Lindbladian Cooling (`arXiv:2308.15676`)

### Plain-English Intuition: A One-Way Energy Ratchet

Think of a room full of quantum states sitting at different energy levels $E_0 \le E_1 \le E_2 \le \cdots$. A generic local coupling operator $A$ (such as $X_q$, $Y_q$, or $Z_q$) kicks the system randomly both **downhill** ($E_k < E_l$) and **uphill** ($E_k > E_l$), heating it toward the maximally mixed state $I / 2^n$.

Ding, Chen & Lin's filtered Lindbladian turns $A$ into a **one-way spectral ratchet**. By averaging the Heisenberg-evolved operator $A(s) = e^{i H s} A e^{-i H s}$ against a carefully shaped time-domain filter $f(s)$,

$$\mathcal{L}_m(\rho) = -i[H, \rho] + K_m\rho K_m^\dagger - \frac{1}{2}\{K_m^\dagger K_m, \rho\}, \qquad K_m = \int_{-\infty}^{+\infty} f(s)\,e^{i H s} A_m e^{-i H s}\,ds,$$

we obtain a jump operator $K_m$ whose matrix elements in the eigenbasis of $H = \sum_k E_k |\psi_k\rangle\langle\psi_k|$ are filtered by the positive-exponent Fourier transform $\hat{f}(\omega) = \int_{-\infty}^{+\infty} f(s) e^{+i\omega s}\,ds$:

$$\langle\psi_k | K_m | \psi_l\rangle = \hat{f}(E_k - E_l)\,\langle\psi_k | A_m | \psi_l\rangle.$$

- **Cooling transitions ($E_k < E_l$):** Bohr frequency $\omega_{kl} = E_k - E_l < 0 \implies$ we want $\hat{f}(\omega_{kl}) \approx 1$ (open gate).
- **Heating transitions ($E_k > E_l$):** Bohr frequency $\omega_{kl} = E_k - E_l > 0 \implies$ we want $\hat{f}(\omega_{kl}) \approx 0$ (locked gate).
- **Elastic transitions ($E_k = E_l$, including the ground state $k = l = 0$):** Bohr frequency $\omega_{kk} = 0 \implies$ **we must also have $\hat{f}(0) \approx 0$!**

Cycling Hermitian local couplings $A^{(r)} = A_{r \bmod M_A}$ across rounds $r = 0, \dots, R - 1$ (default $3n$ pool $\{Z_0, X_0, Y_0, Z_1, X_1, Y_1, \dots\}$) uses **1 fresh bath ancilla per round** ($M_{\text{anc}} = R$, total width $N = n + R$).

### Why $\hat{f}(0) \approx 0$ Is Mandatory (Dark-State Proof)

Students often wonder: *"If $|\psi_0\rangle$ is already the lowest energy state, why not allow $\hat{f}(0) = 1$? Where could it possibly go?"* The short answer is that $K$ is **non-normal** ($K^\dagger K \neq K K^\dagger$), so elastic terms create destructive interference errors that drag population *out* of $|\psi_0\rangle$.

Write the dissipator $\mathcal{D}_K(\rho) = K\rho K^\dagger - \frac{1}{2}\{K^\dagger K, \rho\}$ and assume $\hat{f}(\omega) = 0$ for all $\omega \ge \Delta$, so $K|\psi_0\rangle = c|\psi_0\rangle$ with $c = \hat{f}(0)A_{00}$. Meanwhile, $K^\dagger$ reverses transitions and therefore excites $|\psi_0\rangle$:

$$K^\dagger|\psi_0\rangle = \bar{c}|\psi_0\rangle + \sum_{l \ge 1} \overline{\hat{f}(E_0 - E_l)}\,A_{l0}|\psi_l\rangle \qquad \big(A_{l0} = \overline{A_{0l}}\big).$$

Plugging $|\psi_0\rangle\langle\psi_0|$ into $\mathcal{D}_K$ gives:

$$\mathcal{D}_K(|\psi_0\rangle\langle\psi_0|) = -\frac{1}{2}\sum_{l \ge 1}\Big(c\,\overline{\hat{f}(E_0 - E_l)}\,A_{l0}\,|\psi_l\rangle\langle\psi_0| + \text{h.c.}\Big).$$

Because cooling *requires* $\hat{f}(E_0 - E_l)A_{l0} \neq 0$ for excited states connected to $|\psi_0\rangle$, we get $\mathcal{D}_K(|\psi_0\rangle\langle\psi_0|) = 0$ **if and only if $c = \hat{f}(0)A_{00} = 0$**. Since $A_{00} = \langle\psi_0|A|\psi_0\rangle$ is generically non-zero for an unknown ground state, the filter cutoff from $1$ down to $0$ must sit strictly inside $(-\Delta, 0)$ so that $\hat{f}(0) \approx 0$ and $K|\psi_0\rangle \approx 0$.

### Filter Families, Quadrature & Nyquist Anti-Aliasing

Both real-valued spectral filters satisfy $\hat{f}(\omega) \in [0, 1]$ (implying $f(-s) = \overline{f(s)}$). Automatic defaults depend **only** on $\|H_{\text{non-id}}\|_1 = \sum_{P_t \neq I} |c_t|$ (so $W_{\text{est}} := 2\|H_{\text{non-id}}\|_1 \ge E_{\max} - E_0$) and user-supplied `gap_est` $\Delta$ (auto: $\max(0.1, 0.25\|H_{\text{non-id}}\|_1)$ when `0.0`)—zero peeking at $E_0$ (see [Honesty & Reproducibility](07-honesty-and-reproducibility.md)):

1. **Soft-Box Error-Function Filter (`HYQ_DQE_FILTER_ERF`, default; `arXiv:2308.15676` Eq. 21):**
   $$\hat{f}_{\text{erf}}(\omega) = \frac{1}{2}\left[\mathrm{erf}\!\left(\frac{\omega + a}{\sqrt{2}\sigma}\right) - \mathrm{erf}\!\left(\frac{\omega + b}{\sqrt{2}\sigma}\right)\right], \qquad f_{\text{erf}}(s) = e^{-\frac{1}{2}\sigma^2 s^2}\,e^{+i\frac{a+b}{2}s}\cdot\begin{cases}\dfrac{a-b}{2\pi}, & s = 0,\\[6pt]\dfrac{\sin\!\big(\frac{a-b}{2}s\big)}{\pi s}, & s \neq 0.\end{cases}$$
   Auto defaults: $a = \max(2\|H_{\text{non-id}}\|_1, 1.5\Delta)$, $b = 0.55\,\Delta$, $\sigma = 0.22\,\Delta$, giving $b/\sigma = 2.5 \implies \hat{f}_{\text{erf}}(0) \le 6.21 \times 10^{-3}$ and $\hat{f}_{\text{erf}}(+\Delta) \le 9.6 \times 10^{-13}$. (*Erratum `E1`:* blueprint §2.3 wrote $a = W_{\text{est}}$, which violates $b < a$ for large `gap_est`; `alg/src/dqe.c` implements §4.2's $\max(2\|H_{\text{non-id}}\|_1, 1.5\Delta)$.)

   To preserve exact **energy-scale invariance** under $(H, \Delta, a, b, \sigma, S_{\max}, \tau) \mapsto (\alpha H, \alpha\Delta, \alpha a, \alpha b, \alpha\sigma, S_{\max}/\alpha, \tau/\alpha^2)$ (or equivalently scaling `gap_est`, `spec_bound`, `filter_sigma`, `quad_s_max`, and `tau` with $H$) when `coherent_drift = 0`, `dq_wval` in `alg/src/dqe.c` computes every quadrature weight $w_j = \Delta s\,f(s_j)$ strictly from dimensionless products ($z = \sigma s$, $u = \frac{1}{2}(a - b)s$, $\sigma\Delta s$, $\frac{1}{2}(a - b)\Delta s$, $(\frac{1}{2}a + \frac{1}{2}b)s$) and replaces `sin(u)/u` with `1.0 - u*u/6.0` only when the **dimensionless** phase satisfies $|u| < 10^{-8}$ (*Erratum `E8`*: replacing blueprint §4.4's dimensional `|s| < 1e-12` parenthetical; verified across $\alpha \in [10^{-300}, 10^{300}]$ with `ERF` max diff $\le 6.44 \times 10^{-15}$ and `GAUSSIAN` max diff $\le 1.10 \times 10^{-14}$). **Important default caveat:** under *auto* defaults, `gap_est = max(0.1, 0.25 * ||H_nid||_1)` has an absolute `0.1` floor, so invariance holds automatically only for $\|H_{\text{nid}}\|_1 \ge 0.4$ (see Probe P2 in §6). When `coherent_drift = 0`, the `drift_steps > INT32_MAX` guard is skipped.

2. **Gaussian Bandpass Filter (`HYQ_DQE_FILTER_GAUSSIAN`):**
   $$\hat{f}_{\text{gauss}}(\omega) = \exp\!\left(-\frac{(\omega + \omega_0)^2}{2\sigma^2}\right), \qquad f_{\text{gauss}}(s) = \frac{\sigma}{\sqrt{2\pi}}\,e^{-\frac{1}{2}\sigma^2 s^2}\,e^{+i\omega_0 s}.$$
   Auto defaults: $\omega_0 = \max(\Delta, 0.5(W_{\text{est}} + \Delta))$ (or $\Delta$ when $W_{\text{est}} \le 2\Delta$) and $\sigma = 0.35\,\Delta$.

3. **Composite Trapezoidal Quadrature & Nyquist Bound ([Trap #40](../_shared/traps.md)):**
   Truncating $s \in [-S_{\max}, +S_{\max}]$ (auto $S_{\max} = 3.0/\sigma$, where $e^{-\frac{1}{2}(\sigma S_{\max})^2} \approx 0.0111$) onto $2N_q + 1$ uniform nodes $s_j = j\Delta s$ ($\Delta s = S_{\max}/N_q$) yields
   $$K_Q = \sum_{j=-N_q}^{+N_q} w_j\,e^{i H s_j} A e^{-i H s_j}, \qquad w_j = \begin{cases}\frac{1}{2}\Delta s\,f(s_j), & |j| = N_q,\\ \Delta s\,f(s_j), & |j| < N_q.\end{cases}$$
   By Poisson summation, discrete sampling repeats $\hat{f}(\omega)$ periodically every $2\pi/\Delta s$. If $\Delta s$ is too coarse, the $m = -1$ alias lands at positive **heating** frequencies $\omega \in [0, +W_{\text{est}}]$ and actively heats $|\psi_0\rangle$ upward! Keeping that alias outside the spectrum requires:

   $$\Delta s \le \Delta s_{\text{Nyquist}} := \frac{2\pi}{W_{\text{est}} + \omega_{\max} + 3.5\,\sigma}, \qquad N_{q,\text{auto}} = \max\!\left(4,\;\left\lceil\frac{S_{\max}}{\Delta s_{\text{Nyquist}}}\right\rceil\right),$$

   where $\omega_{\max} = a$ (`ERF`) or $\omega_{\max} = \omega_0$ (`GAUSSIAN`).

### Block-Matrix Dilation & Non-Perturbative Kraus Operators

Define the Hermitian dilation generator on $\mathcal{H}_{a_r} \otimes \mathcal{H}_{\text{sys}}$:

$$G := \begin{pmatrix} 0 & K^\dagger \\ K & 0 \end{pmatrix}_a = X_a \otimes \underbrace{\frac{K + K^\dagger}{2}}_{K_R} + Y_a \otimes \underbrace{\frac{K - K^\dagger}{2i}}_{K_I}.$$

Applying $\exp(-i\sqrt{\tau}\,G)$ to $|0\rangle_a \otimes |\psi\rangle$ yields exact, **non-perturbative** Kraus operators for every $\tau \ge 0$ (writing $|K| := \sqrt{K^\dagger K}$):

$$M_0(\tau) = \cos\!\big(\sqrt{\tau}\,|K|\big), \qquad M_1(\tau) = -i\sqrt{\tau}\,K\,\mathrm{sinc}\!\big(\sqrt{\tau}\,|K|\big),$$

satisfying $M_0^\dagger M_0 + M_1^\dagger M_1 = \cos^2(\sqrt{\tau}|K|) + \sin^2(\sqrt{\tau}|K|) = I$ identically. Tracing out $a$ (and optionally appending coherent drift $e^{-i H \tau}$) gives:

$$\mathcal{E}_\tau(\rho) = e^{-i H \tau}\big(M_0(\tau)\rho M_0(\tau)^\dagger + M_1(\tau)\rho M_1(\tau)^\dagger\big)e^{+i H \tau} = e^{\tau\mathcal{L}}(\rho) + O(\tau^2).$$

Because $M_0(\tau)|\psi_0\rangle = \cos(\sqrt{\tau}|K|)|\psi_0\rangle = |\psi_0\rangle$ whenever $K|\psi_0\rangle = 0$, ground-state preparation does **not** require $\tau \ll 1$: choosing $\sqrt{\tau}\,\sigma_{\text{cool}}(K) \in [0.8, \pi/2]$ drives the single-round jump probability $\sin^2(\sqrt{\tau}\sigma_{\text{cool}}) \to 1$ ("Rabi shoveling"), whereas $\tau \|K_Q\|_2^2 \ll 1$ tracks the continuous Lindblad ODE.

### 3-Op Ancilla-Rotated Jump Node & Telescoped Time-Walk

Each quadrature weight $w_j = |w_j|e^{i\varphi_j}$ ($\varphi_j = \mathrm{atan2}(\beta_j, \alpha_j)$) defines a term $G_j = |w_j|(\cos\varphi_j X_{a_r} + \sin\varphi_j Y_{a_r}) \otimes A^{(r)}(s_j)$. Using the exact rotation identity $\mathrm{RZ}_{a_r}(+\varphi_j)\,X_{a_r}\,\mathrm{RZ}_{a_r}(-\varphi_j) = \cos\varphi_j X_{a_r} + \sin\varphi_j Y_{a_r}$, each node $V_j(\eta) \approx \exp(-i\eta[(\alpha_j X_{a_r} + \beta_j Y_{a_r})\otimes A^{(r)}])$ lowers in **circuit time order** to:

1. `HYQ_RZ(a_r, -varphi_j)` (skipped if $|\varphi_j| = 0$);
2. `HYQ_PAULI_ROT` on $X_{a_r} \otimes P_u^{(A)}$ with gate angle `2.0 * eta * |w_j| * d_u` (for a single-Pauli default coupling $L_A = 1$, this is **one exact gate** with zero splitting error; for multi-term non-commuting $A^{(r)}$ under Strang, emit forward half-angles then reverse);
3. `HYQ_RZ(a_r, +varphi_j)` (skipped if $|\varphi_j| = 0$).

Rather than re-simulating $e^{\pm i H s_j}$ from scratch at every node $j$, the circuit executes a **telescoped time-walk** built from a single elementary Trotter step $U_{\Delta s} \approx e^{-i H \Delta s}$ and its **exact gate-by-gate adjoint** $U_{\Delta s}^\dagger$:

- **Critical unitary-conjugation invariant:** For `trotter_order == 2` (symmetric Strang), $U_{\Delta s}(-\Delta s) = U_{\Delta s}(+\Delta s)^\dagger$ holds identically. For `trotter_order == 1`, $U_{\Delta s}^\dagger$ **must** reverse the term order with negated angles. Moreover, boundary pre-/post-walks **must** emit $N_q$ exact repetitions of $U_{\Delta s}^\dagger$ (or $U_{\Delta s}$) so that $(U_{\Delta s})^{N_q}(U_{\Delta s}^\dagger)^{N_q} = I$ cancels identically at $j = 0$ and preserves dark-state interference!
- **Symmetric Strang (`HYQ_DQE_SPLIT_STRANG`, default — $O(\tau^2)$ reduced error):** For $m_G$ substeps ($\eta = \sqrt{\tau}/m_G$; *Erratum `E2`*: blueprint §2.4 parenthetically wrote $\sqrt{\tau / m_G}$, whereas §3.3 and `alg/src/dqe.c` use $\sqrt{\tau}/m_G$ so $(e^{-i\eta G})^{m_G} = e^{-i\sqrt{\tau}G}$):
  1. Pre-walk $(U_{\Delta s}^\dagger)^{N_q}$ (only before substep `0` when $m_G > 1$, since interior boundary walks cancel);
  2. Forward half-sweep $j = -N_q \dots N_q - 1$: $V_j(0.5\,\eta)$, then $U_{\Delta s}$;
  3. Turnaround node $j = +N_q$: merged $V_{+N_q}(\eta)$;
  4. Reverse half-sweep $j = N_q - 1 \dots -N_q$: $U_{\Delta s}^\dagger$, then $V_j(0.5\,\eta)$;
  5. Post-walk $(U_{\Delta s})^{N_q}$ (only after the last substep).
  Every $O(\tau)$ pair commutator $[G_k, G_j]$ cancels identically, leaving $O(\tau^{3/2})$ off-diagonal unitary error and **$O(\tau^2)$ reduced density-matrix error**.
- **First-order forward walk (`HYQ_DQE_SPLIT_FIRST` — $O(\tau)$ Lamb-shift error):** Pre-walk $(U_{\Delta s}^\dagger)^{N_q}$, sweep $V_j(\eta)$ interleaved with $U_{\Delta s}$, and **post-walk $(U_{\Delta s}^\dagger)^{N_q}$** (note both boundaries are $U_{\Delta s}^\dagger$ in a unidirectional walk). Pair commutators $[G_k, G_j]$ are block-diagonal on the ancilla and inject an $O(\tau)$ coherent Lamb-shift error.

### Energy Descent, Dark-State Stability & Zero-Overlap Cooling

- **Approximate dark-state bound:** If $\|K_Q|\psi_0\rangle\|_2 \le \varepsilon_{\text{dark}}$, then $\langle\psi_0|\mathcal{E}_\tau(|\psi_0\rangle\langle\psi_0|)|\psi_0\rangle \ge 1 - \tau\varepsilon_{\text{dark}}^2$.
- **Energy descent:** In the ideal filter limit ($\hat{f}(\omega) = 0$ for $\omega \ge 0$), any diagonal state $\rho = \sum_l p_l|\psi_l\rangle\langle\psi_l|$ satisfies $\frac{d}{dt}\mathrm{Tr}(H\rho_t)|_{t=0} = \sum_{l \ge 1} p_l \sum_{E_k < E_l} (E_k - E_l)|\hat{f}(E_k - E_l)|^2 |A_{kl}|^2 \le 0$.
- **Zero-overlap cooling (conditional on pool connectivity):** Even when $\Pi_{\text{gs}}|\psi_{\text{init}}\rangle = 0$ identically, one Mode A round transfers population into $|\psi_g\rangle$ at leading order $\tau\sum_{g \in \text{gs}}|\hat{f}_Q(E_0 - E_{\text{init}})|^2|\langle\psi_g|A_m|\psi_{\text{init}}\rangle|^2 + O(\tau^2)$, which is strictly positive **only when** $\{A_m\}$ breaks any symmetry protecting the initial sector so that $\langle\psi_g|A_m|\psi_{\text{init}}\rangle \neq 0$ (directly or across intermediate states over $d$ rounds) and `gap_est` resolves the gap—otherwise the leading term vanishes identically (see Probe P1 in §6).

### Worked `1Q` Analytical Example ($H = -\tfrac{1}{2}Z$, $A = X$, $\Delta = 1$)

Let $n = 1$, $H = -\frac{1}{2}Z$ ($|0\rangle$ ground state $E_0 = -0.5$, $|1\rangle$ excited state $E_1 = +0.5$, gap $\Delta = 1.0$), and $A = X$. Because $e^{iHs}Xe^{-iHs} = e^{-is}|0\rangle\langle 1| + e^{+is}|1\rangle\langle 0|$, the filtered jump operator is exact: $K = \kappa_-|0\rangle\langle 1| + \kappa_+|1\rangle\langle 0|$ with $\kappa_\pm = \hat{f}(\pm 1)$.

**Anchor 1 — Exact Ideal-Filter Trigonometry ($\kappa_- = 1, \kappa_+ = 0$):**
Starting from the **zero-overlap** excited state $|1\rangle_{\text{sys}} \otimes |0\rangle_{\text{anc}}$:

$$\exp(-i\sqrt{\tau}\,G)\big(|1\rangle_{\text{sys}}|0\rangle_{\text{anc}}\big) = \cos(\sqrt{\tau})\,|1\rangle_{\text{sys}}|0\rangle_{\text{anc}} - i\sin(\sqrt{\tau})\,|0\rangle_{\text{sys}}|1\rangle_{\text{anc}}.$$

| Step Size $\tau$ | Rounds $R$ | Ground-State Fidelity $F_R$ | Energy $E_R$ |
|---|---:|---:|---:|
| $\tau = 0.25$ ($\sqrt{\tau} = 0.5$) | `1` | $\sin^2(0.5) = 0.22984884706593015$ | $\frac{1}{2}\cos(1.0) = +0.27015115293406988$ |
| $\tau = 1.0$ ($\sqrt{\tau} = 1.0$) | `4` | $1 - \cos^8(1.0) = 0.9979687075290505$ | $-0.4979687075290505$ |
| $\tau = \pi^2/4 \approx 2.4674011002723395$ | `1` | **`1.0000000000000000`** | **`-0.5000000000000000`** |

> **Quadrature resolution note (*Erratum `E9`*):** Realizing the ideal $\kappa_- = 1, \kappa_+ = 0$ limit to $\le 10^{-12}$ with a narrow Gaussian ($\omega_0 = 1$, $\sigma = 0.2$, $S_{\max} = 50$) requires explicit `quad_order = 100` (discrete-sum $|\hat{f}(+1)| \approx 10^{-17}$; the library's `P_heat` observable hits a `2.66e-14` roundoff floor over ~`1,800` ops, bounding only $|\kappa_+| \le 1.6 \times 10^{-7}$), because automatic $N_{q,\text{auto}} = 22$ leaves an alias tail of discrete-sum $|\hat{f}(+1)| = 6.704 \times 10^{-4}$ (`6.7036e-04`, Probe P4) and library effective $\sqrt{P_{\text{heat}}}$ amplitude $|\kappa_+| = 4.105 \times 10^{-4}$. Under `quad_order = 100`, all three cases pass in `alg/tests/test_dqe.c` with worst error `2.2e-13` for $F$ and `1.1e-13` for $E$.

**Anchor 2 — Explicit 5-Point ($N_q = 2$) Gaussian Quadrature (`HYQ_DQE_FILTER_GAUSSIAN`):**
Set $\omega_0 = 1.0$, $\sigma = 0.4$, $S_{\max} = 3.0$, $N_q = 2$ ($\Delta s = 1.5$, nodes $s_j \in \{-3.0, -1.5, 0.0, +1.5, +3.0\}$), $\tau = 1.0$, `coherent_drift = 0`:

| Node $j$ | $s_j$ | Trapezoidal Weight $w_j$ | $\|w_j\|$ | Phase $\varphi_j$ |
|---:|---:|---|---:|---:|
| `±2` (half-weighted) | `±3.0` | `-0.0576728212133467 ± 0.0082210612933034 i` | `0.0582558164949639` | `±3.0` |
| `±1` | `±1.5` | `+0.0141428255612385 ± 0.1994339224786182 i` | `0.1999347617350798` | `±1.5` |
| `0` | `0.0` | `+0.2393653682408596 + 0.0 i` | `0.2393653682408596` | `0.0` |

This yields $\kappa_- = \hat{f}_Q(-1) = +0.7557465247009471$ and $\kappa_+ = \hat{f}_Q(+1) = -0.0446314515677530$. The exact matrix exponential gives $F_1^{\text{exact}} = \sin^2(0.7557465247009471) = 0.4703657384503572$ and $E_1^{\text{exact}} = +0.0296342615496428$; the 2nd-order Strang telescoped `hyq_circuit` ($m_G = 1$) evaluates to $F_1^{\text{circuit}} = 0.4703657384503570$–`...573` (~5 ULPs, `15`-digit agreement; *Erratum `E4`*: blueprint §2.8 quoted the 16th digit as `...567`).

*(Both anchors are verified in `alg/tests/test_dqe.c` against the reference oracle, and `G1` checks `18` `n = 1..3` Mode B cases vs. host Kraus iteration with worst entry error `4.6e-15`.)*

---

## 3. Mode B — Cubitt (2023) Weak-Measurement Local-Projector DQE (`arXiv:2303.11962`)

Where Mode A pays coherent Trotter depth to resolve *global* energy differences, Mode B trades global resolution for **ultra-shallow NISQ depth**—compiling each dissipative step into just **3 `hyq_op` instructions** with **zero Trotter error**.

### Canonical Pauli Violation Projectors

Decompose any merged non-identity Pauli Hamiltonian $H = c_I I + \sum_{b=0}^{B-1} c_b P_b$ ($c_b \neq 0$) into positive local violation projectors:

$$H = \left(c_I - \sum_{b=0}^{B-1}|c_b|\right)I + \sum_{b=0}^{B-1} 2|c_b|\,\Pi_b, \qquad \Pi_b := \frac{I + s_b P_b}{2}, \quad s_b := \mathrm{sgn}(c_b) \in \{+1, -1\}.$$

Pick a qubit $q \in \mathrm{supp}(P_b)$ and choose a single-qubit Pauli $Q_b$ that **anti-commutes** with $P_b$ ($Q_b P_b = -P_b Q_b$):
- If $P_b$ acts as $Z_q$: pick $Q_b = X_q$.
- If $P_b$ acts as $X_q$ or $Y_q$: pick $Q_b = Z_q$.

Because $Q_b \Pi_b Q_b^\dagger = \frac{I - s_b P_b}{2} = I - \Pi_b$, applying $Q_b$ flips **100%** of the locally violated subspace ($\Pi_b = 1$, energy $+|c_b|$) onto the locally satisfied subspace ($\Pi_b = 0$, energy $-|c_b|$).

With click probability $\varepsilon_b \in (0, 1]$ and angle $\alpha_b := \arcsin(\sqrt{\varepsilon_b}) \in (0, \pi/2]$, define the two-Kraus channel:

$$W_{b,0} := (I - \Pi_b) + \cos\alpha_b\,\Pi_b, \qquad W_{b,1} := \sin\alpha_b\,Q_b\Pi_b, \qquad \mathcal{C}_b(\rho) := W_{b,0}\rho W_{b,0}^\dagger + W_{b,1}\rho W_{b,1}^\dagger.$$

- **Exact CPTP:** $W_{b,0}^\dagger W_{b,0} + W_{b,1}^\dagger W_{b,1} = (I - \Pi_b) + (\cos^2\alpha_b + \sin^2\alpha_b)\Pi_b = I$.
- **Exact local energy monotonicity:** Since $\Pi_b W_{b,1} = \sin\alpha_b Q_b(I - \Pi_b)\Pi_b = 0$, every step shrinks its own term's violation by $\mathrm{Tr}(\Pi_b\,\mathcal{C}_b(\rho)) = (1 - \varepsilon_b)\mathrm{Tr}(\Pi_b\rho)$, lowering $\langle c_b P_b\rangle$ by $-2|c_b|\varepsilon_b\langle\Pi_b\rangle \le 0$.

### Zero-Trotter-Error 3-Op `hyq_op` Dilation

Because $Y_{a_s} \otimes I$ and $Y_{a_s} \otimes P_b$ commute, $\exp\!\big(-i\alpha_b Y_{a_s} \otimes \frac{I + s_b P_b}{2}\big)$ factors **identically** (zero Trotter error!) into three `hyq_op` instructions on fresh ancilla $a_s = n + s$:

1. **`HYQ_RY(a_s, alpha_b)`** — implements $\exp(-i\frac{\alpha_b}{2}Y_{a_s})$;
2. **`HYQ_PAULI_ROT(x = x_b | (1<<a_s), z = z_b | (1<<a_s), angle = s_b * alpha_b)`** — implements $\exp(-i\frac{s_b\alpha_b}{2}(Y_{a_s}\otimes P_b))$;
3. **Controlled kick $C_{a_s}(Q_b)$** — `HYQ_CX(a_s, q_kick)` if $P_b$ has $Z$ on `q_kick`, else `HYQ_CZ(a_s, q_kick)` (for $X$ or $Y$).

Options `kick_kind` (`HYQ_DQE_KICK_CYCLE_SUPPORT` vs. `HYQ_DQE_KICK_FIRST_QUBIT`), `weight_proportional`, `sort_by_weight`, and per-sweep `cooling_decay` ($\varepsilon_{\text{sw}} = \text{strength}/(1 + \text{cooling\_decay}\cdot\text{sw})$) control the sweep schedule.

### Exact Frustration-Free Convergence vs. Frustrated Steady-State Floor

- **Frustration-free Hamiltonians** ($\bigcap_{b=0}^{B-1}\ker(\Pi_b) \ni |\psi_0\rangle$): Every projector annihilates the ground state ($\Pi_b|\psi_0\rangle = 0$), so $W_{b,0}|\psi_0\rangle = |\psi_0\rangle$ and $W_{b,1}|\psi_0\rangle = 0$ for all $b$. Thus $|\psi_0\rangle\langle\psi_0|$ is an **exact zero-error fixed point** for any $\varepsilon_b \in (0, 1]$.
- **Frustrated Hamiltonians** ($\bigcap_b\ker(\Pi_b) = \{0\}$, e.g., an antiferromagnetic 3Q XXZ triangle): No state satisfies all terms simultaneously ($\langle\psi_0|\Pi_b|\psi_0\rangle > 0$). Kicking a violated bond occasionally breaks an adjacent satisfied bond, balancing cooling against heating at a **non-equilibrium frustration steady-state floor** $E_{\text{floor}}^{\text{loc}} > E_0$. Decaying $\varepsilon_b$ over sweeps reduces steady-state agitation, while Mode A eliminates the frustration floor without post-selection **when equipped with a symmetry-breaking coupling pool and a gap-resolving `gap_est`** (compare `G3` triangle defaults `F_gs = 0.015` vs. tuned `gap_est = 0.4, tau = 2, {X_q, Y_q}` `F_gs = 0.9692`).

---

## 4. Mode A vs. Mode B Comparison & Resource Budgets

### Algorithmic Comparison

| Dimension | Mode A — `DQELindblad` (`arXiv:2308.15676`) | Mode B — `DQELocal` (`arXiv:2303.11962`) |
|---|---|---|
| **Physical mechanism** | Energy-filtered global Lindblad jump $K_m$ | Local weak-measurement + conditional flip $Q_b\Pi_b$ |
| **Bath ancillas used** | $M = R$ (`1` per cooling round) | $M = S$ (`1` per local term step, `sweeps * B` default) |
| **Circuit depth per ancilla** | Coherent Strang time-walk ($O(N_q k_t L)$ ops) | **3 `hyq_op` instructions** (exact, zero Trotter error) |
| **Frustration-free models** | Converges to $E_0$ (up to $\delta_{\text{filter}}$) | **Exact** fixed point at $E_0$ |
| **Frustrated models (XXZ triangle, $J_1$–$J_2$)** | Cools past local floor toward $E_0$ (given sector-connecting $\{A_m\}$ & gap-resolving `gap_est`) | Pre-cools rapidly; stops at frustration floor $E_{\text{floor}}^{\text{loc}} > E_0$ |
| **Zero-overlap excited init** | Breaks orthogonality via $A_m$ cascade | Breaks orthogonality via local flips $Q_b$ |
| **Post-selection** | None (100% survival) | None (100% survival) |
| **Best use case** | Frustrated systems, high-fidelity cooling | Ultra-shallow NISQ pre-cooling, frustration-free states |

### Exact Qubit Width, RAM & `RTX 3050 Ti` VRAM Table

Unrolling fresh ancillas incurs linear width growth $N = n + M_{\text{anc}} \le 62$. On `laptop-01` (`NVIDIA GeForce RTX 3050 Ti Laptop GPU`, Ampere `sm_86`, `4096 MiB` physical GDDR6, `~3889–3895 MiB` free at idle probe minus `libhyq_sim`'s `128 MiB` safety reserve = **`~3761–3767 MiB` net ceiling**), engine ceilings are `N <= 26` (`NATIVE_SV`), `N <= 13` (`PTM_PAULI`, `SUPEROP_2N`), and `N <= 24` (`TRAJECTORIES`):

| Total Qubits $N = n + M_{\text{anc}}$ | Example $(n, R)$ Mode A | `NATIVE_SV` ($16\cdot 2^N$ B) | `PTM_PAULI` ($8\cdot 4^N$ B; `2x` twirled) | `SUPEROP_2N` ($16\cdot 4^N$ B; `2x` twirled) | `TRAJECTORIES` (`(B+1)*16*2^N` B) | Fits `RTX 3050 Ti` (`sm_86`)? |
|---:|---|---:|---:|---:|---:|---|
| `5` | `n=2, R=3` / `n=3, R=2` | `512 B` | `8 KiB` (`16 KiB`) | `16 KiB` (`32 KiB`) | `128.5 KiB` (`B=256`, `131,584 B`) | **Yes — all 4 GPU engines** |
| `8` | `n=4, R=4` / `n=2, R=6` | `4 KiB` | `512 KiB` (`1 MiB`) | `1 MiB` (`2 MiB`) | `1,028 KiB` (`B=256`) | **Yes — all 4 GPU engines** |
| `10` | `n=4, R=6` / `n=6, R=4` | `16 KiB` | `8 MiB` (`16 MiB`) | `16 MiB` (`32 MiB`) | `4.016 MiB` (`B=256`) | **Yes — all 4 GPU engines** |
| `12` | `n=6, R=6` (full target) | `64 KiB` | `128 MiB` (`256 MiB`) | `256 MiB` (`512 MiB`) | `16.063 MiB` (`B=256`) | **Yes — all 4 GPU engines** |
| `13` | `n=6, R=7` / `n=3, S=10` | `128 KiB` | `512 MiB` (`1,024 MiB`) | `1,024 MiB` (`2,048 MiB`) | `32.125 MiB` (`B=256`) | **Yes — GPU `PTM`/`SO` ceiling** |
| `14` | `n=6, R=8` / `n=4, S=10` | `256 KiB` | `2,048 MiB` (`4,096 MiB`) | `4,096 MiB` (`8,192 MiB`) | `64.25 MiB` (`B=256`) | `SV` & `TRAJ` GPU; `PTM`/`SO` CPU/HPC |
| `20` | `n=4, S=16` / `n=6, R=14` | `16 MiB` | — | — | `1,040 MiB` (`B=64`) | `SV` & `TRAJ` on GPU & CPU |
| `24` | `n=6, R=18` / `n=4, S=20` | `256 MiB` | — | — | `2,304 MiB` (`B=8`) | `SV` & `TRAJ` (`TRAJ` GPU ceiling) |
| `26` | `n=6, R=20` | `1,024 MiB` | — | — | — | `SV` (`NATIVE_SV` GPU ceiling) |

Every Mode A target in `n = 2..6`, `R = 1..6` (`N = 3..12`) therefore fits simultaneously inside all four GPU engines on `laptop-01` with `> 3.2 GiB` of VRAM headroom to spare.

### Exact Logical 2Q Op & Physical `CX` Budgets

In `core/src/ref_sim.c`, a weight-2 `HYQ_PAULI_ROT` or `HYQ_RZZ` bills as `1` logical 2Q op, whereas physical `CX` transpilation lowers each fractional weight-2 rotation to `2` physical `CX` gates. Mode A unmerged formula counts are $12 N_q k_t L_{2Q} + (4 N_q + 1)$ (`coherent_drift == 0`; enabling `coherent_drift == 1` adds $+2 k_{\text{drift}} L_{2Q}$ logical 2Q ops/round, while turnaround Strang merging saves $6 N_q k_t [t_{L-1}\text{ is }2Q]$ ops, e.g., `-222` ops/round on the `4Q`/`6Q` open $J_1$–$J_2$ chains). Because `dq_lind_setup`'s Nyquist rule gives **auto $N_q = 37$** for default ERF parameters (independent of $\|H_{\text{nid}}\|_1$ when $\|H_{\text{nid}}\|_1 \ge 0.4$) and **auto $N_q = 106$** for the tuned `3Q` triangle (`gap_est = 0.4, tau = 2.0`), the table below reports **measured library auto/tuned counts** alongside physical `CX` equivalents:

| Benchmark System | Mode | $(n, R\text{ or }S)$ | Total $N$ | Config (auto/tuned $N_q, k_t, m_G$) | Measured Logical 2Q Ops / Round (`R`-round Total) | Physical `CX` Equiv. Total | `SV` / `PTM` / `SO` RAM |
|---|---|---|---:|---|---:|---:|---|
| `1Q` Toy $H = -Z/2$ ($L_{1Q}=1, L_{2Q}=0$) | Mode A | `n=1, R=1..4` | `2..5` | auto `Nq=37, kt=1, mG=1` | `149` / round (`149..596`) | `298..1,192 CX` | `<= 512 B` / `8 KiB` / `16 KiB` |
| `2Q` TFIM (`E5`, $L_{1Q}=3, L_{2Q}=1$) | Mode A | `n=2, R=4` (`R=6`) | `6` (`8`) | auto `Nq=37, kt=1, mG=1` | **`593`** / round (`2,372` / `3,558`) | `4,744` (`7,116`) `CX` | `1` (`4`) `KiB` / `32` (`512`) `KiB` / `64 KiB` (`1 MiB`) |
| `2Q` TFIM ($B=4$) | Mode B | `n=2, sweeps=2` (`S=8`) | `10` | `8` local blocks | `1.25` / step (`10` total) | `12 CX` total | `16 KiB` / `8 MiB` / `16 MiB` |
| `4Q` TFIM Chain ($L_{1Q}=4, L_{2Q}=3$) | Mode A | `n=4, R=4` | `8` | auto `Nq=37, kt=1, mG=1` | `1,481` / round (`5,924`) | `11,848 CX` | `4 KiB` / `512 KiB` / `1 MiB` |
| `4Q` Frustrated TFIM/Ising ($B=7$) | Mode B | `n=4, S=8` (`1..2` sw) | `12` | `8` local blocks | `1.43` / step (`11` total) | `15 CX` total | `64 KiB` / `128 MiB` / `256 MiB` |
| `3Q` Frustrated XXZ Triangle ($L_{1Q}=3, L_{2Q}=9$) | Mode A | `n=3, R=4` (`R=6`) | `7` (`9`) | auto `Nq=37, kt=1, mG=1` | **`4,145`** / round (`16,580` / `24,870`) | `33,160` (`49,740`) `CX` | `2` (`8`) `KiB` / `128 KiB` (`2 MiB`) / `256 KiB` (`4 MiB`) |
| `3Q` XXZ Triangle — tuned (`F_gs=0.9692`) | Mode A | `n=3, R=6` | `9` | auto `Nq=106` (`gap=0.4, tau=2`, `{X,Y}`) | **`11,873`** / round (`71,238`) | `142,476 CX` | `8 KiB` / `2 MiB` / `4 MiB` |
| `4Q` Open $J_1$–$J_2$ Chain ($L_{2Q}=15$) | Mode A | `n=4, R=4` (`R=6`) | `8` (`10`) | auto `Nq=37, kt=1, mG=1` | `6,587` / round (`26,348` / `39,522`) | `52,696` (`79,044`) `CX` | `4` (`16`) `KiB` / `512 KiB` (`8 MiB`) / `1` (`16`) `MiB` |
| `6Q` Open $J_1$–$J_2$ Chain ($L_{2Q}=27$) | Mode A | `n=6, R=4` (`R=6`) | `10` (`12`) | auto `Nq=37, kt=1, mG=1` | `11,915` / round (`47,660` / `71,490`) | `95,320` (`142,980`) `CX` | `16` (`64`) `KiB` / `8` (`128`) `MiB` / `16` (`256`) `MiB` |

*(For reference, plugging explicit sub-Nyquist `quad_order = 10, 12, 14` into the unmerged formula $12 N_q k_t L_{2Q} + 4 N_q + 1$ gives `161` for `2Q` TFIM at `N_q=10` and `1,569` for `3Q` XXZ triangle at `N_q=14`, which understates measured auto-Nyquist cost by `2.6×–3.7×` and tuned triangle cost by `7.6×`, while allowing periodic heating aliases per §6 item 4.)*

---

## 5. Analytical Hardware Noise Resilience & Error Mitigation

In deep unitary circuits (Trotter evolution, QPE, Krylov), gate errors accumulate roughly linearly as $r\,\gamma_{\text{hw}}$ until fidelity collapses toward $2^{-n}$. Dissipative cooling behaves differently because each round exports excitations back into a fresh ancilla.

If a noiseless cooling round contracts ground-state infidelity at rate $\gamma_{\text{cool}} \in (0, 1)$ with dark-state error $\delta_{\text{filter}} = \tau\varepsilon_{\text{dark}}^2$, and hardware noise adds per-round diamond-norm perturbation $\gamma_{\text{hw}}$, then ground-state fidelity $F_r = \mathrm{Tr}(\Pi_{\text{gs}}\,\rho_r)$ satisfies:

$$1 - F_{r+1} \le (1 - \gamma_{\text{cool}})(1 - F_r) + \delta_{\text{filter}} + \gamma_{\text{hw}} \implies 1 - F_r \le (1 - \gamma_{\text{cool}})^r(1 - F_0) + \frac{\delta_{\text{filter}} + \gamma_{\text{hw}}}{\gamma_{\text{cool}}}.$$

Instead of drifting monotonically to $c_I = \mathrm{Tr}(H)/2^n$, noisy DQE stabilizes at a finite **contractive noise floor** $O(\gamma_{\text{hw}}/\gamma_{\text{cool}})$.

- **Post-round spectator immunity:** Once round $r$ finishes touching ancilla $a_r$, neither subsequent gates nor $H_{\text{sys}} \otimes I_{\text{anc}}$ ever touch $a_r$. By trace preservation, arbitrary idle decoherence on $a_r$ after round $r$ has **identically zero** effect on $\rho_{\text{sys}}$.
- **Pre-round spectator waiting ([Trap #16](../_shared/traps.md)):** Before round $r$, $a_r$ sits in $|0\rangle$. Pure dephasing ($T_2/T_2^*$) leaves $|0\rangle\langle 0|$ invariant; only finite-temperature thermal excitation $p_e$ ([Trap #13](../_shared/traps.md)) injects a minor reverse-jump perturbation $O(p_e t_{\text{wait}}/T_1)$. Under `HYQ_DQE_EVAL_PROGRESSIVE`, checkpoint $r$ allocates only $n + r$ qubits (zero unused future wires).
- **Mitigation & `ReadoutFix(n_sys)` safety:** All 2Q gates lower to Clifford `CX`/`CZ` ladders ([Trap #14](../_shared/traps.md)), supporting 2Q Pauli twirling, `ZNE` ([Trap #21](../_shared/traps.md)), and `hyq_readout_fix_new`. Crucially, `measure_ancilla_jumps` defaults to **`0`**. Passing `measure_ancilla_jumps=True` (`1`) with `ReadoutFix(n_sys)` is refused (`HYQ_E_ARG`) because the jump observable reads bath ancilla wire `N - 1 >= n_sys`, which lies **outside** the `n_sys` system qubits that `ReadoutFix` corrects. When `ReadoutFix` is not restricting bit width to `n_sys`, setting `measure_ancilla_jumps = 1` piggybacks $\langle(I - Z_{N-1})/2\rangle$ onto the already-diagonal last bath ancilla at zero extra circuit cost.

---

## 6. Honest Limits, QMA-Hardness Caveats & API Surface

Finding the ground-state energy of a general $k$-local Hamiltonian ($k \ge 2$) to $1/\mathrm{poly}(n)$ accuracy is **QMA-complete** (Kitaev; Kempe–Kitaev–Regev). No dissipative quantum algorithm prepares arbitrary ground states in unconditional polynomial time:

1. **Mode A mixing gap:** Achieving infidelity $\epsilon$ requires both spectral gap $\Delta = E_1 - E_0 > 0$ ($S_{\max} = O(\Delta^{-1}\sqrt{\log(1/\epsilon)})$) and a non-vanishing **Lindblad mixing gap** $\gamma_{\text{mix}} > 0$ connecting excited states to $|\psi_0\rangle$ through $\{A_m\}$ without dark excited traps. On glassy or QMA-hard instances, $S_{\max}$ or $R \sim \gamma_{\text{mix}}^{-1}\log(1/\epsilon)$ can grow super-polynomially.
2. **Mode B frustration, limit-cycle ripple & global traps (*Erratum `E7`*):** Post-selection-free local kicks reach an exact fixed point only when frustration-free ($\Pi_b|\psi_0\rangle = 0$). On frustrated models, local kicks stall at $E_{\text{floor}}^{\text{loc}} > E_0$ and can oscillate even **across sweep boundaries**: on the `3Q` XXZ triangle ($B = 12$), Mode B energies across sweeps `1..5` ripple `-0.342, -0.533, -0.527, -0.537, -0.527` (`S = 20` closes `72.3%` of the span, whereas `S = 24` closes `68.6%`; enabling `cooling_decay = 1` damps the ripple to `71.3%` at `S = 24`). Eliminating the frustration bias with local weak measurements alone requires post-selection (exponentially small survival) or exponentially many resets in the worst case.
3. **Linear qubit width $N = n + M \le 62$:** Unrolled ancillas make total simulation space $2^{n+M}$. For example, the **open** 4Q $J_1$–$J_2$ chain has $B = 15$ terms (*Erratum `E6`*), and a 6Q $J_1$–$J_2$ chain has $B = 27$ non-identity Pauli terms, so one full Mode B sweep requires $N = 6 + 27 = 33$ qubits—above the `26Q` statevector ceiling—unless `max_steps` caps $S$.
4. **Rabi over-rotation & Nyquist aliasing:** Pushing $\sqrt{\tau}\|K_Q\|_2 > \pi/2$ wraps $\sin^2(\sqrt{\tau}|K|)$ back down toward `0` (over-rotation). Manually setting `quad_order > 0` below the Nyquist bound allows periodic aliases to land at positive heating frequencies.
5. **Coherent Trotter Floquet shift:** If `trotter_steps_ds` is too coarse at large $S_{\max}$, Trotter error shifts effective eigenvalues $\tilde{E}_k$ relative to the spectral filter edges.
6. **Shot multiplier of `PROGRESSIVE` vs. `FINAL_ONLY`:** Evaluating checkpoints $0 \dots R$ under `HYQ_DQE_EVAL_PROGRESSIVE` gives an energy curve and early stopping (`energy_tol`, `hyq_budget`), but multiplies shot count by roughly $(R + 1)\times$ relative to `HYQ_DQE_EVAL_FINAL_ONLY`.
7. **Equal-budget control requirement ([Trap #2](../_shared/traps.md)):** Every benchmark must compare DQE against both the untrained initial energy $E_{\text{init}}$ and an **unfiltered infinite-temperature bath control** ($f(s) = \delta(s)$, same ancillas and couplings, which drives $E \to c_I = \mathrm{Tr}(H)/2^n$)—verifying cooling comes from spectral filtering rather than random mixing. `hyq_report` records `problem_size = 2^n` and `quantum_size = 2^(n + max_ancillas_evaluated)`.
8. **Hardware depth floor on legacy 5Q QPUs:** Under the `ibmq-ourense-2019-09-29` calibration (`R = 3`, `N = 5`), each Mode A round comprises hundreds to thousands of 2Q gates, so gate noise sets a floor well above $E_0$ (`1.1221 -> 0.1621` vs. `-1.2357` noiseless) and `ZNE(1,3,5)` yields modest improvement (`0.1135`).
9. **Symmetry-breaking coupling pool connectivity (Probe P1, `r026c` audit):** Cooling from a zero-overlap sector requires $\{A_m\}$ to break every symmetry separating $|\psi_{\text{init}}\rangle$ from $|\psi_0\rangle$ (`DQELindblad`'s analogue of ansatz reachability, [Trap #1](../_shared/traps.md)). On `2Q` TFIM $H = -Z_0 Z_1 - 0.8(X_0 + X_1)$ (`[H, X0X1] = 0`) starting in $|+-\rangle$ ($X_0 X_1 = -1$ sector, ground state in $+1$, `R = 10`, `RefStatevector`):
   - Default `{Z, X, Y}` pool: `E_final = -1.82975`, **`F_gs = 0.955618`**.
   - Symmetry-preserving `{X_0, X_1}` pool: `E_final = -0.99999` (sector minimum), **`F_gs = 0.000000`**.
   - Symmetry-preserving `{X_0 X_1, Z_0 Z_1}` pool: `E_final = 0.00000`, **`F_gs = 0.000000`**.
10. **Auto `gap_est` absolute floor breaks scale invariance below $\|H_{\text{nid}}\|_1 < 0.4$ (Probe P2, `r026c` audit):** Although `dq_wval` itself is scale-invariant over $10^{-300} \dots 10^{300}$ when explicit `gap_est`, `spec_bound`, `filter_sigma`, `quad_s_max`, and `tau` are scaled with $H$ (`coherent_drift = 0`), auto `gap_est = max(0.1, 0.25 * ||H_nid||_1)` imposes an absolute `0.1` floor. Scaling the Probe P1 TFIM by $\alpha$ under all defaults (`R = 10`) yields:

| Scale $\alpha$ | Auto `E_final / alpha` | Auto `F_gs` |
|---:|---:|---:|
| `1` | `-1.82975` | **`0.9556`** |
| `0.1` | `-1.79974` | `0.9175` |
| `0.01` | `-0.06031` | **`0.0184`** |
| `0.001` | `-0.00028` | **`0.00014`** |

   Passing explicit `gap_est = 0.01 * max(0.1, 0.25 * 2.6)` at $\alpha = 0.01$ restores `E_final / alpha = -1.83638`, **`F_gs = 0.9645`**.

### Live Additive API Surface

- **C99 header ([include/hyq/dqe.h](../include/hyq/dqe.h), pure additive to `HYQ_ABI = 3`):** includes only [core.h](../include/hyq/core.h) and [primitives.h](../include/hyq/primitives.h); exposes `hyq_dqe_lindblad_options` (`128` B LP64), `hyq_dqe_local_options` (`88` B LP64), `hyq_dqe_round_value`, `hyq_dqe_lindblad_options_init`, `hyq_dqe_local_options_init`, `hyq_dqe_lindblad_new`, `hyq_dqe_local_new`, `hyq_dqe_lindblad_circuit_new`, `hyq_dqe_local_circuit_new`, `hyq_dqe_eval_round`, `hyq_dqe_history`, and `hyq_dqe_circuit`.
- **Stdlib Python wrapper ([py/hyq/dqe.py](../py/hyq/dqe.py)):** exposes `DQELindblad`, `DQELocal`, `dqe_lindblad_circuit`, `dqe_local_circuit`, and `dqe_eval_round`—returning standard `OwnedCircuit` objects compatible with `CircuitTap`, `.draw(output="text"|"svg")`, `ZNE`, `ReadoutFix(n_sys)` (when `measure_ancilla_jumps=False`), `QSE`, and `py/hyq/providers/`.
- **Companion artifacts:** [examples/dqe_cooling_demo.py](../examples/dqe_cooling_demo.py), [glossary/dissipative-quantum-eigensolver.md](../glossary/dissipative-quantum-eigensolver.md), [map/objects/abi/hyq-dqe.md](../map/objects/abi/hyq-dqe.md), and Jupyter Tutorial [4.16](jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb) (see [jupyter_tutorials/CONTEXT.md](jupyter_tutorials/CONTEXT.md)).

### Summary of Blueprint Errata (`E1`–`E9`)

From `r026a` Polemos audit (`agent_notebook/rounds/r026a-alg-dqe/03_polemos/output/audit.md` §5):

| ID | Blueprint Discrepancy | Verified Implementation / Fact |
|---|---|---|
| `E1` | §2.3 auto ERF $a = W_{\text{est}}$ | §4.2 $a = \max(2\|H_{\text{non-id}}\|_1, 1.5\Delta)$ guarantees $b < a$ |
| `E2` | §2.4 $\eta = \sqrt{\tau / m_G}$ | §3.3 $\eta = \sqrt{\tau} / m_G$ so $(e^{-i\eta G})^{m_G} = e^{-i\sqrt{\tau}G}$ |
| `E3` | §2.6 3Q XXZ $E_0 = -3.10$, $E_{\text{init}} = +3.50$ | §6.1 `G3`: $E_0 = -1.60$ doublet (gap `0.40`), `|000>` $E_{\text{init}} = +1.80$, Mode B `S = 20` $\to -0.6599$ (`72.3%`) |
| `E4` | §2.8 Anchor 2 $F_1^{\text{circuit}} = 0.4703657384503567$ | Exact `expm`: `0.4703657384503572`; 5-node Strang: `0.4703657384503570`–`...573` (~5 ULPs) |
| `E5` | §6.1 `G2` implicit 2Q Hamiltonian & pool | $H = Z_0 Z_1 + 0.7 X_0 + 0.7 X_1 + 0.2 Z_0$; default `{Z, X, Y}` vs. tuned `{Y_0, Z_1}` both reported below |
| `E6` | §3.5 / §6.1 `G3` 4Q $J_1$–$J_2$ boundary condition | **Open** 5-edge chain (`15` terms, $E_0 = -3.00$, Néel $E_{\text{init}} = -1.00$); ring has $E_0 = -3.50$ |
| `E7` | §6.1 `G3` / §6.3 `#7` Mode B ripple & Mode A `gap_est` | Sweeps `1..5`: `-0.342, -0.533, -0.527, -0.537, -0.527` (`cooling_decay = 1` damps `S = 24` to `71.3%`); auto `gap_est = 1.20` is `3x` true `0.40` |
| `E8` | §4.4 Trap `#30` dimensional `|s| < 1e-12` guard | Dimensionless $|u| = |\frac{1}{2}(a-b)s| < 10^{-8}$ (`dq_wval`); scale-invariant over $10^{-300} \dots 10^{300}$ when explicit `gap_est`/`spec_bound`/`filter_sigma`/`quad_s_max`/`tau` scale with $H$ (`coherent_drift = 0`), or auto defaults only for $\|H_{\text{nid}}\|_1 \ge 0.4$ (Probe P2) |
| `E9` | §2.8 Anchor 1 ideal-filter resolution | Requires explicit `quad_order = 100` (discrete-sum $|\hat{f}(+1)| \approx 10^{-17}$; library `P_heat` roundoff floor `2.66e-14` bounds $|\kappa_+| \le 1.6 \times 10^{-7}$); auto $N_q = 22$ gives discrete-sum `6.704e-4` (`6.7036e-04`, Probe P4) and library effective `4.105e-4` |

---

## 7. Verified Live Snippets, Kill-Gate Results & `RTX 3050 Ti` Parity

### Live Python Walkthrough (Zero-Overlap Cooling & 1-Step `DQELocal` Circuit)

Verified verbatim on `Air` CPU (`HYQ_USE_GPU=0`, `python3 -B`):

```python
import hyq
from hyq._abi import HYQ_SIM_NATIVE_SV

H = hyq.Observable([("ZZ", -1.0), ("IX", -0.8), ("XI", -0.8)])
prep = hyq.Circuit(2, 0).h(0).x(1).h(1)  # |+->: zero ground overlap (X0X1 = -1)
with hyq.NoiselessSim(HYQ_SIM_NATIVE_SV, seed=1) as sim, \
     hyq.DQELindblad(2, H, init_circuit=prep, rounds=10, measure_ancilla_jumps=True) as alg:
    rep = hyq.run(alg, sim)
    print(f"E_final = {rep.values[0]:+.5f}, flags = {rep.flag_names}")
    print(f"problem_size = {rep.problem_size}, quantum_size = {rep.quantum_size}")
    for anc, E, var, jump in alg.history():
        j = "-" if jump < 0 else f"{jump:.4f}"
        print(f"  anc={anc:2d}  E={E:+.5f}  var={var:.1f}  jump={j}")
    best = alg.circuit(-1)
    print(f"best_ckpt: nqubits={best.nqubits}, nparams={best.nparams}, nops={best.nops}")
    best.close()

H_tri = hyq.Observable([
    ("IXX", 0.5), ("XIX", 0.5), ("XXI", 0.5),
    ("IYY", 0.5), ("YIY", 0.5), ("YYI", 0.5),
    ("IZZ", 0.4), ("ZIZ", 0.4), ("ZZI", 0.4),
    ("IIZ", 0.2), ("IZI", 0.2), ("ZII", 0.2),
])
loc1 = hyq.dqe_local_circuit(3, H_tri, steps_upto=1)
print("\n1-step DQELocal (system q0..q2, ancilla q3):")
print(loc1.draw(output="text"))
loc1.close()
```

Exact stdout:

```text
E_final = -1.82975, flags = ['EXACT', 'NOISELESS']
problem_size = 4, quantum_size = 4096
  anc= 0  E=+0.00000  var=0.0  jump=-
  anc= 1  E=+0.11541  var=0.0  jump=0.0243
  anc= 2  E=-0.68651  var=0.0  jump=0.4012
  anc= 3  E=-1.20775  var=0.0  jump=0.3612
  anc= 4  E=-1.52868  var=0.0  jump=0.3220
  anc= 5  E=-1.58743  var=0.0  jump=0.0326
  anc= 6  E=-1.68389  var=0.0  jump=0.0908
  anc= 7  E=-1.73606  var=0.0  jump=0.0865
  anc= 8  E=-1.75777  var=0.0  jump=0.0136
  anc= 9  E=-1.80308  var=0.0  jump=0.0386
  anc=10  E=-1.82975  var=0.0  jump=0.0382
best_ckpt: nqubits=12, nparams=0, nops=15633

1-step DQELocal (system q0..q2, ancilla q3):
q0: -------------[X:P(π/4)]--*--
                     |       |
q1: ----------------[X]------+--
                     |       |
q2: -----------------+-------+--
                     |       |
q3: --[RY(π/4)]-----[Y]------*--
```

In the matching [examples/dqe_cooling_demo.py](../examples/dqe_cooling_demo.py) run (`Air` CPU & `laptop-01` GPU), ground-state fidelity rises from `0.0000` to **`0.956`** (`E_0 = -1.8868`), mean ancilla jump rate falls from **`0.2282`** (rounds `1–5`) to **`0.0535`** (rounds `6–10`), and the equal-budget unfiltered bath control stalls at `E = -0.08165`, `F_gs = 0.2722`.

### Verified Kill-Gate & Fleet Suite Results (`r026a` & `r026b`)

- **`r026a` C99 (`3585081`, Polemos Re-Audit #1 `477/0` probes, `PASS 0/0/0`):** `test_dqe` **`172/0`** on `Air` (`UBSan` + Guard Malloc), `laptop-01` (GCC 11.4 `ASan+UBSan+LSan`, `0` leaks, CUDA `compute-sanitizer` memcheck clean, engine harness `167/0`), and `laptop-02` (clang `ASan+UBSan`, engine harness `161/0`).
- **`r026b` Python (`6e534f9`, Polemos `685/685` probes, `PASS 0/0/2`):** `py/tests/test_dqe.py` **`190/0`** CPU (`Air`, `laptop-02`) / **`194/0`** CUDA (`laptop-01` `RTX 3050 Ti`); `examples/dqe_cooling_demo.py` passes on all hosts (`9.8 s` `Air` CPU, `6.5 s` `laptop-02` CPU, `48.0 s` `laptop-01` GPU in `pydqe2`).

### Measured `G1`–`G3` Benchmark Table (Default vs. Disclosed Tuned Options)

Header defaults in [include/hyq/dqe.h](../include/hyq/dqe.h) are preserved verbatim (`tau = 1.0`, auto `gap_est = max(0.1, 0.25 ||H_nid||_1)`, default `{Z, X, Y}` pool); both untuned and disclosed tuned rows are shown per `r026a` Deviation `#1`:

| Benchmark (`G1`–`G3`) | Setup / Options | $E_{\text{init}}$ | $E_0$ | $E_{\text{final}}$ | $F_{\text{gs}}$ | Control / Notes |
|---|---|---:|---:|---:|---:|---|
| `G1` Anchor 1 (`1Q`, $H = -Z/2$) | narrow Gauss `quad_order=100` (`E9`) | `+0.5000` | `-0.5000` | exact to `1.1e-13` | exact to `2.2e-13` | $\tau = 0.25, 1.0, \pi^2/4$ |
| `G1` Anchor 2 (`1Q`, `Nq=2` Gauss) | `w0=1, sigma=0.4, S_max=3, tau=1` | `+0.5000` | `-0.5000` | `+0.0296342615496428` | `0.4703657384503570`–`...573` | within `1e-12` of exact (`E4`) |
| `G1` $O(\tau^2)$ vs. $O(\tau)$ (`2Q` TFIM) | `trotter_steps_ds=64`, `STRANG`/`FIRST` | — | — | — | — | halving: `4.04, 4.13, 4.30` vs. `1.98, 1.99, 1.99` |
| `G2` `2Q` Asym. TFIM (`E5`) — default | `{Z, X, Y}`, `tau=1, R=6, N=8` | `+1.76491` | `-1.76491` | `-1.4708` | `0.712` | `91.7%` closed (misses `0.80` gate) |
| `G2` `2Q` Asym. TFIM (`E5`) — tuned | **`{Y0, Z1}`**, `tau=1, R=6, N=8` | `+1.76491` | `-1.76491` | **`-1.6090`** | **`0.8948`** | `95.6%` closed; unfiltered `-0.1272` (`+1.4818` margin) |
| `G3` `3Q` XXZ Triangle (`E3`, `E7`) — default | `{Z, X, Y}`, auto `gap_est=1.2, tau=1, R=6` | `+1.8000` | `-1.6000` | `-1.0686` | `0.015` | auto gap `3x` true `0.40` |
| `G3` `3Q` XXZ Triangle (`E3`, `E7`) — tuned | **`{X_q, Y_q}`, `gap_est=0.4, tau=2`, `R=6`** | `+1.8000` | `-1.6000` | **`-1.56417`** | **`0.9692`** | unfiltered control `+1.52608` (`F=0.0043`) |
| `G3` `4Q` Open $J_1$–$J_2$ (`E6`) — default | `{Z, X, Y}`, `tau=1, R=6, N=10` | `-1.0000` | `-3.0000` | `-2.1881` | `0.552` | misses `tau=2` target |
| `G3` `4Q` Open $J_1$–$J_2$ (`E6`) — tuned | `{Z, X, Y}`, **`tau=2`**, `R=6, N=10` | `-1.0000` | `-3.0000` | **`-2.5077`** | **`0.7419`** | open 5-edge chain (`15` terms) |
| `G3` `6Q` Ferro TFIM (Mode A) | defaults, `|010101>`, `R=4, N=10` | `+5.0000` | `-5.522` | `+2.8328` | — | monotone: `5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328` |
| `G3` `3Q` Ferro Ising + Z (Mode B) | `|101>`, `S=10, strength=1, N=13` | — | `-3.5000` | **`-3.500000000000`** | **`1.0000`** | exact frustration-free fixed point |
| `G3` `4Q` Ferro Ising (Mode B) | `|1010>`, `S=14, strength=1, N=18` | — | `-5.0000` | **`-5.000000000000`** | — | exact (`py/tests/test_dqe.py` `NATIVE_SV`) |
| `G3` `3Q` XXZ Triangle (Mode B, `E7`) | defaults, `S=20, N=23` (`S=24` note) | `+1.8000` | `-1.6000` | **`-0.6599`** | — | `72.3%` span closed (`S=24`: `68.6%`; `cooling_decay=1`: `71.3%`) |

### Measured `G5` Cross-Engine, Noisy Ourense & `laptop-01` `RTX 3050 Ti` Parity

From the `pydqe2` `step-logs.md` records ([Air](../runs/20261228T115528Z-local-pydqe2-air/step-logs.md), [laptop-02](../runs/20261228T115453Z-laptop-02-pydqe2-laptop02/step-logs.md), [laptop-01](../runs/20261228T115805Z-laptop-01-pydqe2-laptop01/step-logs.md)) and `r026b` `py/tests/test_dqe.py`:

| Check (`G5`) | Engine / Calibration | Measured Result |
|---|---|---|
| Noiseless vs. `RefStatevector` (`pydqe2` Mode A / B) | `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT` | `Air`/`laptop-02` Mode A: `7.1e-15`, `1.3e-13`, `2.6e-13`, `5.8e-13` (Mode B: `2.2e-16`, `3.8e-15`, `3.8e-15`, `1.3e-15`); `laptop-01` Mode A: `0.0`, `1.4e-13`, `2.5e-13`, `5.7e-13` (Mode B: `0.0`, `4.1e-15`, `3.9e-15`, `1.9e-15`) |
| Python `gate_engines` worst CPU error | `DENSITY_MAT` (Mode A) | `5.9e-13` (bound `1e-11`) |
| `laptop-01` GPU vs. CPU (`test_dqe.py`, `194/0`) | `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N` | `2.2e-13`, `1.5e-15`, `4.4e-15` (bound `1e-11`) |
| `laptop-01` GPU vs. CPU (`dqe_cooling_demo.py`) | `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N` | `1.4e-12`, `5.8e-15`, `2.6e-13` |
| Noisy `ibmq-ourense-2019-09-29` (`G2` pool, `R=3, N=5`) | `PTM_PAULI`, `SUPEROP_2N` (exact) | **`+1.1221 -> +0.1621`** (noiseless `+1.2000 -> -1.2357`; GPU noisy `SUPEROP_2N` parity `3.3e-16`) |
| Noisy `TRAJECTORIES` (`4000` shots/group) | Ourense calibration | `+1.1017 -> +0.1420 ± 0.0229` (`0.88 sigma` vs. exact noisy) |
| Error Mitigation on Ourense | `ZNE(1,3,5)` Richardson / `ReadoutFix(n_sys=2)` | `ZNE`: **`0.1135`** (`FLAG_MITIGATED`); `ReadoutFix`: **`0.1625 ± 0.0106`** (`FLAG_MITIGATED`) |
| `ReadoutFix(n_sys)` + `measure_ancilla_jumps=True` | Any backend | refused with `HYQ_E_ARG` (`-1`): ancilla wire `N - 1 >= n_sys` lies outside `ReadoutFix(n_sys)` |

*(Shot-sampling gate `G4` on `20,000` shots/clique: `-0.72012 ± 0.00999` vs. exact `-0.72576` (`0.56 sigma`), `FLAG_EXACT == 0`, `max_circuits = 2` pre-flight `HYQ_E_BUDGET` keeps 2-point history valid, `energy_tol` stops early with `converged = 1`.)*

### Companion Jupyter Tutorial `4.16`

The interactive companion notebook [16_dissipative_quantum_eigensolver_dqe.ipynb](jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb) (`4.16`, see [jupyter_tutorials/CONTEXT.md](jupyter_tutorials/CONTEXT.md)) runs side-by-side live experiments on both Air CPU (`111/111` handles closed, `37.18 s`) and `laptop-01` RTX 3050 Ti GPU (`HYQ_USE_GPU=1`, `141/141` handles closed, `97.90 s`): circuit rendering & `E9` Nyquist aliasing, zero-overlap 2Q TFIM cooling vs. unfiltered bath control, Mode A vs. Mode B across frustration-free Ising, frustrated 3Q XXZ triangle (incl. intra-/inter-sweep ripple and `cooling_decay=1`), and open 4Q $J_1$–$J_2$ chains, Ourense noisy `ReadoutFix(n_sys)` + `ZNE` + `TRAJECTORIES` mitigation (showing `measure_ancilla_jumps=True` refusal), and a CPU vs. `RTX 3050 Ti` parity and wall-clock table (`SUPEROP_2N` `6.06×`).

---

## Further Reading

- Previous: [13 — Gradients & Quantum-Aware Optimizers](13-gradients-and-quantum-aware-optimizers.md)
- Related chapters: [06 — Optimizers & Hybrid Quantum Algorithms](06-optimizers-and-algorithms.md) · [07 — Honesty & Reproducibility](07-honesty-and-reproducibility.md) · [11 — Excited States, VarQITE & Shadow-Pool ADAPT-VQE (plus Live Cloud Providers)](11-excited-states-varqite-and-shadow-adapt.md)
- Frozen ABI & shared rules: [core.h](../include/hyq/core.h) · [primitives.h](../include/hyq/primitives.h) · [adaptive.h](../include/hyq/adaptive.h) · [traps.md](../_shared/traps.md) (`#1`, `#2`, `#8`, `#9`, `#13`, `#14`, `#16`, `#19`, `#20`, `#21`, `#30`, `#35`, `#38`, `#39`, `#40`, `#42`, `#48`, `#49`)
- Phase 16 blueprint & tutorials: [dqe_blueprint.md](../agent_notebook/rounds/r026a-alg-dqe/01_brief/dqe_blueprint.md) · [jupyter_tutorials/CONTEXT.md](jupyter_tutorials/CONTEXT.md)
- Primary papers: Ding, Chen & Lin, *Phys. Rev. Research* **6**, 033297 (2024), `arXiv:2308.15676`; Cubitt (2023), `arXiv:2303.11962`.
