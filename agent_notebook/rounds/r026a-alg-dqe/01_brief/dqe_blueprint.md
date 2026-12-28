# Phase 16 Engineering Blueprint — Dissipative Quantum Eigensolver (`hyq/dqe.h`)

- **Target Track:** Gate-Model `hyq` Engine (`HYQ_ABI = 3` frozen; sibling `qising` `QISING_ABI = 1` untouched)
- **Phase / Rounds:** Phase 16 — `r026a-alg-dqe` (C99 core & tests), `r026b-py-dqe` (stdlib `ctypes` bindings, GPU/noisy demo & benchmarks), `r026c-dqe-docs-tutorial` (Wiki Ch. 14, Glossary, ICM Map & Tutorial `4.16`)
- **Architect (01_brief):** Gemini Carbon (High)
- **Strike Implementer (02_strike):** Claude Opus ("The Hitman")
- **ABI Verdict:** **`ABI_BLOCKER_DETECTED: NO`** — strictly additive `include/hyq/dqe.h` (`#include`s `"core.h"` and `"primitives.h"` only), zero edits to frozen `HYQ_ABI = 3` headers (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) or `py/hyq/_abi.py`.

---

## 1. Architecture Decision & `HYQ_ABI = 3` Compatibility Assessment

### 1.1 `ABI_BLOCKER_DETECTED: NO` — Unitary-Only `hyq_op` & Deferred Bath Reset

In frozen `HYQ_ABI = 3` (`include/hyq/core.h`), `hyq_op` defines 18 strictly unitary logical opcodes (`HYQ_H = 0` through `HYQ_PAULI_ROT = 17`), with **no mid-circuit `RESET`**, **no mid-circuit `MEASURE`**, and **no classical feed-forward (`c_if`)**. Every backend (`hyq_backend::run`) evolves a `hyq_circuit` body (plus an optional parameter-free basis `tail`) from $|0\dots 0\rangle\langle 0\dots 0|$ and evaluates end-of-circuit `HYQ_AVERAGES`, `HYQ_COUNTS`, or `HYQ_EXACT_STATE`.

**Does unitary-only `hyq_op` create a mathematical or physical blocker for multi-round dissipative cooling?**
**No (`ABI_BLOCKER_DETECTED: NO`).** By **Stinespring's Dilation Theorem** combined with the **Deferred Bath-Reset Principle (Unrolled Fresh Ancilla Bath)**, any sequence of $M$ single-ancilla completely positive trace-preserving (CPTP) dissipative channels $\{\mathcal{E}_m\}_{m=0}^{M-1}$ acting on an $n$-qubit system register $\mathcal{H}_{\text{sys}}$ ($\dim = 2^n$),
$$
\mathcal{E}_m(\rho) = \mathrm{Tr}_{a}\!\Big( U_m \big(\rho \otimes |0\rangle\langle 0|_a\big) U_m^\dagger \Big) = M_{m,0} \rho M_{m,0}^\dagger + M_{m,1} \rho M_{m,1}^\dagger,
$$
is **mathematically identical** to executing a single unitary circuit on $N = n + M$ logical qubits — system qubits $\{0, \dots, n-1\}$ plus $M$ distinct fresh bath ancilla qubits $\{a_0, \dots, a_{M-1}\}$ with $a_m = n + m$, all initialized natively in $|0\rangle$:
$$
U_{\text{unrolled}} = U_{M-1}^{(\text{sys}, a_{M-1})} \cdots U_1^{(\text{sys}, a_1)} U_0^{(\text{sys}, a_0)} \big(U_{\text{init}}^{(\text{sys})} \otimes I_{\text{anc}}^{\otimes M}\big).
$$
Because each dilated step $U_m^{(\text{sys}, a_m)}$ acts exclusively on $\mathcal{H}_{\text{sys}} \otimes \mathcal{H}_{a_m}$ and **never touches** $a_0, \dots, a_{m-1}$ thereafter, tracing out all bath ancillas $\{n, \dots, n + M - 1\}$ at the end of the circuit yields the exact reduced system state:
$$
\rho_{\text{sys}}(M) := \mathrm{Tr}_{a_0, \dots, a_{M-1}}\!\Big( U_{\text{unrolled}} |0\rangle\langle 0|^{\otimes (n+M)} U_{\text{unrolled}}^\dagger \Big) = (\mathcal{E}_{M-1} \circ \cdots \circ \mathcal{E}_0)\big(\rho_{\text{init}}\big).
$$
Crucially, in `hyq`, evaluating any system observable $H_{\text{sys}} = \sum_{t} c_t P_t$ whose `hyq_pauli` bitmasks `(x, z)` satisfy `(x | z) < (1ULL << n)` on an $(n+M)$-qubit `hyq_circuit` evaluates
$$
\mathrm{Tr}_{\text{sys}+\text{anc}}\!\Big(\tilde{\rho}_{n+M}\, \big(H_{\text{sys}} \otimes I_{\text{anc}}^{\otimes M}\big)\Big) = \mathrm{Tr}_{\text{sys}}\!\big(\rho_{\text{sys}}(M)\, H_{\text{sys}}\big),
$$
tracing out all $M$ bath ancillas **automatically, unconditionally (100% survival probability, zero post-selection), and identically** across every backend in the workspace:

1. **Noiseless statevector backends:** `hyq_ref_statevector_new`, `HYQ_SIM_NATIVE_SV`, `HYQ_SIM_SCALUQ_SV`, `HYQ_SIM_QULACS_SV`, and CUDA `hyq_sim_gpu_noiseless_new(HYQ_SIM_NATIVE_SV, ...)`.
2. **Exact noisy Liouville / superoperator backends:** `HYQ_SIM_PTM_PAULI`, `HYQ_SIM_SUPEROP_2N`, `HYQ_SIM_DENSITY_MAT`, and CUDA `hyq_sim_gpu_noisy_new` (`PTM_PAULI`, `SUPEROP_2N`).
3. **Stochastic noisy trajectory backends:** CPU & CUDA `HYQ_SIM_TRAJECTORIES`.
4. **Error-mitigation & reproducibility wrappers:** `hyq_zne_new` (native gate folding across system-bath couplings), `hyq_readout_fix_new` (confusion-matrix inversion on `HYQ_AVERAGES`), `hyq_record_new` / `hyq_replay_new`.
5. **Inspection & Cloud QPU execution:** `CircuitTap`, `hyq.draw`, Qiskit C / TKET transpilation (`compile/`), and `py/hyq/providers/` (IBM, Braket, IonQ, IQM, Quantinuum, Azure) without requiring slow ($1\text{–}2\,\mu\text{s}$) or high-leakage hardware mid-circuit resets.

### 1.2 Dual-Mode `alg/`-Layer DQE Engine

`include/hyq/dqe.h` provides two complementary, parameter-free, 100% post-selection-free CPTP dissipative cooling engines implemented inside `libhyq_alg` (`alg/src/dqe.c`):

- **Mode A — Ding–Chen–Lin (2024) Filtered Single-Ancilla Lindbladian Cooling (`HYQ_DQE_LINDBLAD`, `hyq_dqe_lindblad_new`):**
  Based on Ding, Chen & Lin (*Phys. Rev. Research* **6**, 033297, 2024; `arXiv:2308.15676`). Implements discrete-time Stinespring steps of the energy-filtered Lindbladian
  $$
  \mathcal{L}_m(\rho) = -i[H, \rho] + K_m \rho K_m^\dagger - \frac{1}{2}\{K_m^\dagger K_m, \rho\}, \qquad K_m = \int_{-\infty}^{+\infty} f(s)\, e^{i H s} A_m e^{-i H s}\, ds,
  $$
  where $\hat{f}(\omega) = \int_{-\infty}^\infty f(s) e^{i\omega s}\,ds$ is concentrated exclusively on negative Bohr frequencies $\omega = E_k - E_l < 0$ (energy-lowering transitions) and vanishes on $\omega \ge 0$ (elastic and heating transitions). By cycling Hermitian local coupling operators $A^{(r)} = A_{r \bmod M_A}$ across rounds $r = 0, \dots, R-1$, **each round consumes exactly 1 fresh bath ancilla** ($M_{\text{anc}} = R$, total width $N = n + R$) and compiles into a telescoped time-walk of symmetric Strang Trotter steps $U_{\Delta s} \approx e^{-i H \Delta s}$ interleaved with single-ancilla rotated Pauli couplings.
  - **Strength:** Senses **global** eigenvalues of $H$; converges cleanly on **frustrated** non-commuting Hamiltonians (e.g., antiferromagnetic Heisenberg/XXZ triangles and Majumdar–Ghosh $J_1$–$J_2$ chains) and cools **exact zero-overlap** orthogonal excited states ($|\langle\psi_0|\psi_{\text{init}}\rangle| = 0$) to high ground-state fidelity.
  - **Cost:** $O(N_q \cdot N_{\text{trot}} \cdot L)$ gates per round due to coherent filter resolution $S_{\max} \sim O(\Delta^{-1})$.

- **Mode B — Cubitt (2023) Weak-Measurement Local-Projector DQE (`HYQ_DQE_LOCAL`, `hyq_dqe_local_new`):**
  Inspired by Cubitt (`arXiv:2303.11962`) and Verstraete–Wolf–Cirac local dissipative state preparation. Decomposes any merged Pauli Hamiltonian $H = c_I I + \sum_{b=0}^{B-1} c_b P_b$ canonically into exact positive local violation projectors
  $$
  H = \left(c_I - \sum_{b=0}^{B-1} |c_b|\right) I + \sum_{b=0}^{B-1} 2|c_b|\, \Pi_b, \qquad \Pi_b := \frac{I + s_b P_b}{2}, \quad s_b := \mathrm{sgn}(c_b) \in \{+1, -1\},
  $$
  and applies a two-Kraus weak-measurement + conditional spin-flip channel $\mathcal{C}_b(\rho) = W_{b,0}\rho W_{b,0}^\dagger + W_{b,1}\rho W_{b,1}^\dagger$ with $W_{b,0} = (I - \Pi_b) + \cos\alpha_b\,\Pi_b$ and $W_{b,1} = \sin\alpha_b\, Q_b \Pi_b$, where $Q_b \in \{X_q, Z_q\}$ is a single-qubit Pauli on $q \in \mathrm{supp}(P_b)$ anti-commuting with $P_b$ ($Q_b P_b = -P_b Q_b$). Each local step dilates **exactly** (zero Trotter error) into **3 `hyq_op` instructions** (`HYQ_RY`, `HYQ_PAULI_ROT`, and `HYQ_CX` or `HYQ_CZ`) using 1 fresh bath ancilla ($N = n + S$).
  - **Strength:** Ultra-shallow NISQ depth ($3$ logical ops per ancilla, zero coherent Hamiltonian Trotterization); exact fixed point on frustration-free / commuting Hamiltonians; rapid pre-cooling of excited states on general local Hamiltonians.
  - **Caveat:** On frustrated Hamiltonians ($\bigcap_b \ker(\Pi_b) = \{0\}$), unconditional local kicks converge to a non-equilibrium **frustration steady-state floor** $E_{\text{floor}}^{\text{loc}} > E_0$ (quantified analytically in §2.6).

### 1.3 Ancilla-Count / Depth Feasibility & Exact VRAM / RAM Budgets

The honest price of preserving `HYQ_ABI = 3` without mid-circuit reset is linear width growth $N = n + M_{\text{anc}} \le 62$. On `laptop-01` (`NVIDIA GeForce RTX 3050 Ti Laptop GPU`, Ampere `sm_86`, `4096 MiB` physical GDDR6, `~3889–3895 MiB` free at idle probe, minus `libhyq_sim`'s hard `128 MiB` safety reserve = **`~3761–3767 MiB` net device ceiling**, `include/hyq/gpu.h`), the GPU engine ceilings are `N <= 26` (`NATIVE_SV`), `N <= 13` (`PTM_PAULI`, `SUPEROP_2N`), and `N <= 24` (`TRAJECTORIES`):

| Total Qubits $N = n + M_{\text{anc}}$ | Example $(n, R)$ Mode A | `NATIVE_SV` ($16 \cdot 2^N$ B) | `PTM_PAULI` ($8 \cdot 4^N$ B; `2x` twirled) | `SUPEROP_2N` ($16 \cdot 4^N$ B; `2x` twirled) | `TRAJECTORIES` (`(B+1)*16*2^N` B) | Fits `RTX 3050 Ti` (`sm_86`)? |
|---:|---|---:|---:|---:|---:|---|
| `5` | `n=2, R=3` / `n=3, R=2` | `512 B` | `8 KiB` (`16 KiB`) | `16 KiB` (`32 KiB`) | `131.5 KiB` (`B=256`) | **Yes — all 4 GPU engines** |
| `8` | `n=4, R=4` / `n=2, R=6` | `4 KiB` | `512 KiB` (`1 MiB`) | `1 MiB` (`2 MiB`) | `1,028 KiB` (`B=256`) | **Yes — all 4 GPU engines** |
| `10` | `n=4, R=6` / `n=6, R=4` | `16 KiB` | `8 MiB` (`16 MiB`) | `16 MiB` (`32 MiB`) | `4.016 MiB` (`B=256`) | **Yes — all 4 GPU engines** |
| `12` | `n=6, R=6` (full target!) | `64 KiB` | `128 MiB` (`256 MiB`) | `256 MiB` (`512 MiB`) | `16.063 MiB` (`B=256`) | **Yes — all 4 GPU engines** |
| `13` | `n=6, R=7` / `n=3, S=10` | `128 KiB` | `512 MiB` (`1,024 MiB`) | `1,024 MiB` (`2,048 MiB`) | `32.125 MiB` (`B=256`) | **Yes — GPU `PTM`/`SO` ceiling** |
| `14` | `n=6, R=8` / `n=4, S=10` | `256 KiB` | `2,048 MiB` (`4,096 MiB`) | `4,096 MiB` (`8,192 MiB`) | `64.25 MiB` (`B=256`) | `SV` & `TRAJ` on GPU; `PTM`/`SO` CPU/HPC only |
| `20` | `n=4, S=16` / `n=6, R=14` | `16 MiB` | — | — | `1,040 MiB` (`B=64`) | `SV` & `TRAJ` on GPU & CPU |
| `24` | `n=6, R=18` / `n=4, S=20` | `256 MiB` | — | — | `2,304 MiB` (`B=8`) | `SV` & `TRAJ` (`TRAJ` GPU ceiling) |
| `26` | `n=6, R=20` | `1,024 MiB` | — | — | — | `SV` (`NATIVE_SV` GPU ceiling) |

Thus **every Mode A target in `n = 2..6`, `R = 1..6` (`N = 3..12`) fits simultaneously inside `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, and `TRAJECTORIES` on both `Air` CPU RAM and `laptop-01`'s `RTX 3050 Ti` VRAM** with $> 3.2\text{ GiB}$ of VRAM headroom to spare.

### 1.4 Convergence Theorems & QMA-Hardness Caveats (Zero Overclaiming)

Finding the ground-state energy of a general $k$-local Hamiltonian ($k \ge 2$) to $1/\mathrm{poly}(n)$ accuracy is **QMA-complete** (Kitaev; Kempe–Kitaev–Regev). No dissipative quantum algorithm prepares arbitrary ground states in unconditional $\mathrm{poly}(n)$ time:

1. **Ding–Chen–Lin Mode A Convergence Conditions (`arXiv:2308.15676`, Theorem 2):** Achieving steady-state infidelity $\epsilon$ requires:
   - Spectral gap $\Delta = E_1 - E_0 > 0$ (filter smoothing $\sigma = O(\Delta)$, coherent evolution window $S_{\max} = O(\Delta^{-1}\sqrt{\log(1/\epsilon)})$);
   - Non-vanishing **Lindblad mixing gap** $\gamma_{\text{mix}} > 0$ of the CPTP map $\mathcal{E}_\tau$, which holds when the coupling pool $\{A_m\}$ connects high-lying eigenstates down to $|\psi_0\rangle$ through a polynomial-length chain of non-zero dipole matrix elements $|\langle\psi_k|A_m|\psi_l\rangle| \ge 1/\mathrm{poly}(n)$ without dark excited traps. On glassy / QMA-hard instances with exponentially small spectral gaps or localized kinetic bottlenecks, $S_{\max}$ or $R \sim \gamma_{\text{mix}}^{-1}\log(1/\epsilon)$ grows super-polynomially.
2. **Cubitt Mode B Convergence Conditions (`arXiv:2303.11962`):**
   - **Frustration-free local Hamiltonians** ($\Pi_b |\psi_0\rangle = 0\;\forall b$): $|\psi_0\rangle\langle\psi_0|$ is an exact stationary state of every $\mathcal{C}_b$; convergence time is governed by the local dissipative spectral gap (polynomial for rapid-mixing frustration-free models, exponential on frustrated/planted-CSP gadgets).
   - **Frustrated local Hamiltonians** ($\Pi_b |\psi_0\rangle \neq 0$): Post-selection-free local kicks (`HYQ_DQE_LOCAL`) cool high-energy states rapidly to a finite frustration bias $E_{\text{floor}}^{\text{loc}} - E_0 = O\!\big(\frac{\sum_b \varepsilon_b |c_b| \langle\psi_0|\Pi_b|\psi_0\rangle}{\gamma_{\text{loc}}}\big) > 0$. Eliminating that bias within local weak measurements requires either post-selecting the all-zero ancilla imaginary-time branch (whose survival probability decays exponentially as $e^{-\beta(E_0 - E_{\text{base}})}$) or global replenishment over exponentially many expected resets on QMA-hard instances. Mode A eliminates the frustration floor without post-selection by resolving global Bohr frequencies via $e^{\pm i H s}$.

### 1.5 Why Single-Ancilla Reset-Emulated / Variational Dissipative Modes Are Excluded

We explicitly evaluated and **rejected** adding a single-ancilla classically reset-emulated or variational-projected mode inside `dqe.h`:

1. **Classical partial-trace + `hyq_prep_amplitudes_new` reset emulation is scientifically dishonest:** After 1 dissipative step, $\rho_1 = \mathrm{Tr}_{a_0}(|\Psi_1\rangle\langle\Psi_1|)$ is a **mixed** density matrix ($\mathrm{Tr}(\rho_1^2) < 1$). Re-preparing it on $n$ wires would require reading `HYQ_EXACT_STATE`, classically computing the partial trace or sampling pure-state trajectories on the host CPU, and synthesizing an $O(2^n)$-CX Mottonen tree (`hyq_prep_amplitudes_new`) per round — breaking `shots > 0` QPU equivalence, breaking `ZNE`/`ReadoutFix`, and violating `_shared/honesty-rules.md` Rule 1 and Trap `#2`.
2. **Variational imaginary-time projection already lives in `adaptive.h`:** McLachlan `hyq_varqite_new` (`include/hyq/adaptive.h`) already solves $g\,\dot{\theta} = -\frac{1}{2}\nabla E$ on parameterized ansatze. Keeping `dqe.h` strictly non-variational (`nparams == 0` Stinespring bath circuits) avoids ansatz reachability traps (Trap `#1`) while allowing seamless composition: callers can pass any `hyq_owned_circuit` returned by `hyq_dqe_lindblad_circuit_new` / `hyq_dqe_local_circuit_new` directly as the reference preparation circuit to `hyq_qse_new`, `hyq_noqkd_new`, or `hyq_shadow_adapt_new` on $H \otimes I_{\text{anc}}$.

### 1.6 Exactness, Honesty Rules & Equal-Budget Control Architecture

- **Zero runtime shortcuts:** `libhyq_alg` (`alg/src/dqe.c`) **never** forms $2^n \times 2^n$ matrices, **never** diagonalizes $H$, **never** calls `HYQ_EXACT_STATE`, and **never** peeks at $E_0$ when choosing filter parameters (Honesty Rule 5: automatic defaults use only $\|H_{\text{non-id}}\|_1 = \sum_{P_t \neq I} |c_t|$ and user-supplied `gap_est`).
- **Flag & cost propagation:** Every evaluation runs exclusively as `HYQ_AVERAGES` through `hyq_backend::run`. When `shots_per_group == 0`, simulators set `HYQ_FLAG_EXACT`, which `hyq_report.flags` ORs across all replies (Honesty Rule 1). All circuits, shots, folded 2Q gates, and elapsed seconds accumulate in `hyq_cost` and obey `hyq_run` `quote` budgets (Honesty Rule 4).
- **Problem vs. quantum size (Honesty Rule 3):** `report.problem_size = 1ULL << n_sys` ($2^n$) and `report.quantum_size = 1ULL << (n_sys + max_ancillas_used)` ($2^{n+M}$).
- **Equal-budget classical / quantum control (Honesty Rule 2):** Every DQE benchmark and demo (`r026b` / `r026c`) MUST report alongside DQE:
  1. Initial unprepared state energy $E_{\text{init}} = \langle\psi_{\text{init}}|H|\psi_{\text{init}}\rangle$;
  2. **Unfiltered infinite-temperature bath control** ($f(s) = \delta(s)$, i.e., identical ancilla count and coupling pool with zero energy filtering $K = A$, which drives $\rho \to I/2^n$, $E \to \mathrm{Tr}(H)/2^n = c_I$) at equal round/shot budget, proving energy descent comes from spectral filtering rather than random state mixing (Trap `#2`).

---

## 2. Complete Mathematical Derivations

### 2.1 Exact `hyq` Gate, Pauli Bitmask & Qubit Conventions

1. **Qubit layout:** Little-endian indexing (`core.h`). System qubits occupy logical indices $q \in \{0, \dots, n-1\}$; bath ancilla qubits occupy $a_m = n + m$ for $m \in \{0, \dots, M_{\text{anc}}-1\}$, with $1 \le n + M_{\text{anc}} \le 62$.
2. **Hermitian Pauli bitmasks (`core.h`, `excited.h`):** Each `hyq_pauli` has 64-bit masks `(x, z)` and real `coeff`:
   $$
   P(x, z) = i^{\mathrm{popc}(x \& z)} X^x Z^z = \bigotimes_{q=0}^{N-1} \sigma_q(x_q, z_q), \qquad \sigma_q(0,0)=I,\; \sigma_q(1,0)=X,\; \sigma_q(0,1)=Z,\; \sigma_q(1,1)=Y,
   $$
   with $P(x, z)^\dagger = P(x, z)$, $P(x, z)^2 = I$, and product $P(x_1, z_1)P(x_2, z_2) = i^e P(x_1 \oplus x_2, z_1 \oplus z_2)$ where $e \equiv \mathrm{popc}(x_1 \& z_1) + \mathrm{popc}(x_2 \& z_2) - \mathrm{popc}((x_1 \oplus x_2) \& (z_1 \oplus z_2)) + 2\,\mathrm{popc}(z_1 \& x_2) \pmod 4$. Two Paulis commute iff $\mathrm{popc}((x_1 \& z_2) \oplus (z_1 \& x_2)) \equiv 0 \pmod 2$, and anti-commute iff $\equiv 1 \pmod 2$.
3. **Rotation sign convention (`core.h`):** `HYQ_RX`, `HYQ_RY`, `HYQ_RZ`, `HYQ_RZZ`, and `HYQ_PAULI_ROT` all implement
   $$
   R_P(\theta) = \exp\!\left(-i \frac{\theta}{2} P\right), \qquad \theta = \text{effective angle } (\texttt{scale} \cdot \theta_{\texttt{param}} + \texttt{shift}).
   $$
   Therefore, implementing $\exp(-i \phi P)$ for a constant phase $\phi \in \mathbb{R}$ requires `a[0].param = -1`, `a[0].scale = 0.0`, **`a[0].shift = 2.0 * phi`**.

### 2.2 Mode A Filter Convention & Proof That $\hat{f}(0) \approx 0$ Is Mandatory

Let $H = \sum_{k=0}^{2^n-1} E_k |\psi_k\rangle\langle\psi_k|$ ($E_0 \le E_1 \le \cdots$) and let $A = A^\dagger$ be a Hermitian system coupling operator. Define the filtered jump operator and positive-exponent Fourier transform:
$$
K := \int_{-\infty}^{+\infty} f(s)\, e^{i H s} A e^{-i H s}\, ds, \qquad
\hat{f}(\omega) := \int_{-\infty}^{+\infty} f(s)\, e^{+i \omega s}\, ds \iff f(s) = \frac{1}{2\pi}\int_{-\infty}^{+\infty} \hat{f}(\omega)\, e^{-i \omega s}\, d\omega.
$$
In the energy eigenbasis,
$$
\langle \psi_k | K | \psi_l \rangle = \langle \psi_k | A | \psi_l \rangle \int_{-\infty}^{+\infty} f(s)\, e^{i (E_k - E_l) s}\, ds = \hat{f}(E_k - E_l)\, A_{kl}.
$$
- **Cooling transitions ($E_k < E_l$):** Bohr frequency $\omega_{kl} = E_k - E_l < 0 \implies$ want $\hat{f}(\omega_{kl}) \approx 1$.
- **Heating transitions ($E_k > E_l$):** Bohr frequency $\omega_{kl} = E_k - E_l > 0 \implies$ want $\hat{f}(\omega_{kl}) \approx 0$.
- **Elastic transitions ($E_k = E_l$, including $k = l = 0$):** Bohr frequency $\omega_{kk} = 0 \implies$ **MUST ALSO HAVE $\hat{f}(0) \approx 0$!**

> **Theorem 2.1 (Non-Normal Dark-State Condition — Why $\hat{f}(0) = 0$ Is Mandatory):**
> Let $\mathcal{D}_K(\rho) = K \rho K^\dagger - \frac{1}{2}\{K^\dagger K, \rho\}$. Suppose $\hat{f}(\omega) = 0$ for all $\omega \ge \Delta$ so $K |\psi_0\rangle = c |\psi_0\rangle$ with $c = \hat{f}(0) A_{00}$. Unlike a normal operator, $K$ is unidirectional, so $K^\dagger |\psi_0\rangle = \bar{c}|\psi_0\rangle + \sum_{l \ge 1} \overline{\hat{f}(E_0 - E_l)}\, A_{0l} |\psi_l\rangle$. Evaluating $\mathcal{D}_K(|\psi_0\rangle\langle\psi_0|)$ gives
> $$
> \mathcal{D}_K(|\psi_0\rangle\langle\psi_0|) = |c|^2 |\psi_0\rangle\langle\psi_0| - \frac{1}{2} c (K^\dagger |\psi_0\rangle)\langle\psi_0| - \frac{1}{2} \bar{c} |\psi_0\rangle (\langle\psi_0|K)
> = -\frac{1}{2} \sum_{l \ge 1} \Big( c\, \overline{\hat{f}(E_0 - E_l)}\, A_{0l}\, |\psi_l\rangle\langle\psi_0| + \text{h.c.} \Big).
> $$
> Whenever $\hat{f}(E_0 - E_l) A_{0l} \neq 0$ (which is required to cool $|\psi_l\rangle \to |\psi_0\rangle$!), $\mathcal{D}_K(|\psi_0\rangle\langle\psi_0|) = 0$ **if and only if $c = \hat{f}(0) A_{00} = 0$**. Since $A_{00} = \langle\psi_0|A|\psi_0\rangle$ is generically non-zero for an unknown ground state, the filter transition from $1$ to $0$ MUST occur strictly inside $(-\Delta, 0)$ so $\hat{f}(0) \approx 0$ and $K|\psi_0\rangle \approx 0$. $\blacksquare$

### 2.3 Filter Families, Quadrature Discretization & Nyquist Anti-Aliasing Bound

Both supported real-valued spectral filters satisfy $\hat{f}(\omega) \in [0, 1]$, implying $f(-s) = \overline{f(s)}$:

1. **Ding–Chen–Lin Soft-Box Error-Function Filter (`HYQ_DQE_FILTER_ERF`, default; `arXiv:2308.15676` Eq. 21):**
   Convolution of indicator $\mathbf{1}_{[-a, -b]}(\omega)$ ($0 < b < \Delta < a$) with a Gaussian of width $\sigma > 0$:
   $$
   \hat{f}_{\text{erf}}(\omega) = \frac{1}{2}\left[\mathrm{erf}\!\left(\frac{\omega + a}{\sqrt{2}\sigma}\right) - \mathrm{erf}\!\left(\frac{\omega + b}{\sqrt{2}\sigma}\right)\right],
   \qquad
   f_{\text{erf}}(s) = e^{-\frac{1}{2}\sigma^2 s^2}\, e^{+i \frac{a + b}{2} s} \cdot \begin{cases}
   \dfrac{a - b}{2\pi}, & s = 0, \\[8pt]
   \dfrac{\sin\!\big(\frac{a - b}{2} s\big)}{\pi s}, & s \neq 0.
   \end{cases}
   $$
   *(Sign verification: $\frac{1}{2\pi}\int_{-a}^{-b} e^{-i u s}\,du = \frac{e^{+i b s} - e^{+i a s}}{-2\pi i s} = \frac{e^{+i a s} - e^{+i b s}}{+2\pi i s} = e^{+i\frac{a+b}{2}s}\frac{\sin(\frac{a-b}{2}s)}{\pi s} \to +\frac{a-b}{2\pi}$ as $s \to 0$. Never flip $e^{ias} - e^{ibs}$!)*
   Automatic parameter defaults (zero answer-tuning, Honesty Rule 5): let $\|H_{\text{non-id}}\|_1 = \sum_{P_t \neq I} |c_t|$ (so $E_{\max} - E_0 \le 2\|H_{\text{non-id}}\|_1 =: W_{\text{est}}$) and $\Delta = \texttt{gap\_est} > 0$ (auto: $\max(0.1, 0.25 \|H_{\text{non-id}}\|_1)$ when `0.0`):
   - $a = \texttt{spec\_bound} > 0$ (auto: $W_{\text{est}}$), $b = 0.55\,\Delta$, $\sigma = \texttt{filter\_sigma} > 0$ (auto: $0.22\,\Delta$, giving $b/\sigma = 2.5 \implies \hat{f}_{\text{erf}}(0) \le 6.21 \times 10^{-3}$ and $\hat{f}_{\text{erf}}(+\Delta) \le 9.6 \times 10^{-13}$).

2. **Gaussian Bandpass Filter (`HYQ_DQE_FILTER_GAUSSIAN`):**
   Centered at $-\omega_0 < 0$ (with $\omega_0 = \texttt{spec\_bound} > 0$, auto: $\max(\Delta, 0.5(W_{\text{est}} + \Delta))$ or $\Delta$ when $W_{\text{est}} \le 2\Delta$) and width $\sigma > 0$ (auto: $0.35\,\Delta$):
   $$
   \hat{f}_{\text{gauss}}(\omega) = \exp\!\left(-\frac{(\omega + \omega_0)^2}{2\sigma^2}\right), \qquad
   f_{\text{gauss}}(s) = \frac{\sigma}{\sqrt{2\pi}}\, e^{-\frac{1}{2}\sigma^2 s^2}\, e^{+i \omega_0 s}.
   $$

3. **Composite Trapezoidal Quadrature & Poisson-Summation Nyquist Bound:**
   Truncate $s \in [-S_{\max}, +S_{\max}]$ (auto: $S_{\max} = 3.0 / \sigma$, where $e^{-\frac{1}{2}(\sigma S_{\max})^2} = e^{-4.5} \approx 0.0111$) onto $2 N_q + 1$ uniform nodes $s_j = j \Delta s$ ($j = -N_q, \dots, +N_q$, $\Delta s = S_{\max} / N_q$) with endpoint half-weights:
   $$
   K_Q = \sum_{j=-N_q}^{+N_q} w_j\, e^{i H s_j} A e^{-i H s_j}, \qquad
   w_j = \begin{cases}
   \frac{1}{2} \Delta s\, f(s_j), & |j| = N_q, \\
   \Delta s\, f(s_j), & |j| < N_q.
   \end{cases}
   $$
   **Spectral-norm bound:** Since $\|e^{iHs_j} A e^{-iHs_j}\|_2 = \|A\|_2$, the triangle inequality gives
   $$
   \|K_Q\|_2 \le \|A\|_2 \sum_{j=-N_q}^{+N_q} |w_j| = \|A\|_2 \, \|w\|_1 \le \|A\|_1 \, \|w\|_1.
   $$
   **Nyquist Anti-Aliasing Theorem (cf. Trap `#40`):** By Poisson summation, $\hat{f}_Q(\omega) = \sum_{j} w_j e^{i\omega s_j} \approx \sum_{m \in \mathbb{Z}} \hat{f}\!\big(\omega + \frac{2\pi m}{\Delta s}\big)$. To prevent the $m = -1$ periodic alias from placing passband weight at positive heating frequencies $\omega \in [0, +W_{\text{est}}]$, we require $W_{\text{est}} - \frac{2\pi}{\Delta s} \le -\omega_{\max} - 3.5\sigma$ (where $\omega_{\max} = a$ for `ERF` and $\omega_{\max} = \omega_0$ for `GAUSSIAN`), yielding the mandatory step bound:
   $$
   \Delta s \le \Delta s_{\text{Nyquist}} := \frac{2\pi}{W_{\text{est}} + \omega_{\max} + 3.5\,\sigma}, \qquad
   N_{q,\text{auto}} = \max\!\left(4,\; \left\lceil \frac{S_{\max}}{\Delta s_{\text{Nyquist}}} \right\rceil\right).
   $$

### 2.4 Block-Matrix Lindbladian Dilation, Non-Perturbative Kraus Map & Error Orders

On $\mathcal{H}_{a_r} \otimes \mathcal{H}_{\text{sys}}$ with ancilla computational basis $|0\rangle_a = \binom{1}{0}$, $|1\rangle_a = \binom{0}{1}$, recall
$$
\sigma_+^{(a)} := |0\rangle\langle 1|_a = \begin{pmatrix} 0 & 1 \\ 0 & 0 \end{pmatrix} = \frac{X_a + i Y_a}{2}, \qquad
\sigma_-^{(a)} := |1\rangle\langle 0|_a = \begin{pmatrix} 0 & 0 \\ 1 & 0 \end{pmatrix} = \frac{X_a - i Y_a}{2}.
$$
Define the Hermitian dilation generator $G = G^\dagger$:
$$
G := \begin{pmatrix} 0 & K^\dagger \\ K & 0 \end{pmatrix}_a
= \sigma_+^{(a)} \otimes K^\dagger + \sigma_-^{(a)} \otimes K
= X_a \otimes \underbrace{\frac{K + K^\dagger}{2}}_{=: K_R = K_R^\dagger} + Y_a \otimes \underbrace{\frac{K - K^\dagger}{2i}}_{=: K_I = K_I^\dagger}.
$$
*(Sign double-check: $X_a \otimes K_R + Y_a \otimes K_I = \begin{pmatrix} 0 & K_R - i K_I \\ K_R + i K_I & 0 \end{pmatrix} = \begin{pmatrix} 0 & K^\dagger \\ K & 0 \end{pmatrix}$ because $(K_R - i K_I) = \frac{K+K^\dagger}{2} - \frac{K-K^\dagger}{2} = K^\dagger$ and $(K_R + i K_I) = K$. Exact!)*

Since $G^{2m} = \mathrm{diag}\big((K^\dagger K)^m, (K K^\dagger)^m\big)$ and $G^{2m+1} = \begin{pmatrix} 0 & (K^\dagger K)^m K^\dagger \\ K (K^\dagger K)^m & 0 \end{pmatrix}$, for **every** $\tau \ge 0$ ($\eta := \sqrt{\tau}$):
$$
\exp(-i \sqrt{\tau} G) \big(|0\rangle_a \otimes |\psi\rangle\big)
= |0\rangle_a \otimes M_0(\tau) |\psi\rangle + |1\rangle_a \otimes M_1(\tau) |\psi\rangle,
$$
with **exact non-perturbative Kraus operators** ($|K| := \sqrt{K^\dagger K}$, $\mathrm{sinc}(x) := \frac{\sin x}{x}$):
$$
M_0(\tau) = \cos\!\big(\sqrt{\tau}\,|K|\big) = I - \frac{\tau}{2} K^\dagger K + \frac{\tau^2}{24}(K^\dagger K)^2 - \cdots, \qquad
M_1(\tau) = -i \sqrt{\tau}\, K\, \mathrm{sinc}\!\big(\sqrt{\tau}\,|K|\big) = -i\sqrt{\tau}\, K + \frac{i \tau^{3/2}}{6} K K^\dagger K - \cdots.
$$
Check CPTP: $M_0(\tau)^\dagger M_0(\tau) + M_1(\tau)^\dagger M_1(\tau) = \cos^2(\sqrt{\tau}|K|) + \sin^2(\sqrt{\tau}|K|) = I$ for all $\tau \ge 0$. Tracing out $a$ and appending coherent drift $U_{\text{drift}}(\tau) = e^{-i H \tau}$ (optional when interested solely in eigenstates of $H$, enabled by default for full Lindbladian simulation):
$$
\mathcal{E}_\tau(\rho) = e^{-i H \tau} \big(M_0(\tau) \rho M_0(\tau)^\dagger + M_1(\tau) \rho M_1(\tau)^\dagger\big) e^{+i H \tau} = e^{\tau \mathcal{L}}(\rho) + O\!\big(\tau^2 (\|K\|_2^4 + \|[H, K]\|_2 \|K\|_2)\big).
$$

**Quadrature-Sum Splitting Error Orders (`HYQ_DQE_SPLIT_FIRST` vs. `HYQ_DQE_SPLIT_STRANG`):**
Write $K_Q = \sum_{j=-N_q}^{N_q} w_j A(s_j)$ with $A(s_j) = e^{iHs_j} A e^{-iHs_j} = A(s_j)^\dagger$ and $w_j = \alpha_j + i \beta_j$. Then $G = \sum_{j=-N_q}^{N_q} G_j$ with $G_j = (\alpha_j X_a + \beta_j Y_a) \otimes A(s_j)$.
1. **First-order product (`HYQ_DQE_SPLIT_FIRST`):** $U_G^{(1)}(\tau) = \prod_{j=-N_q}^{N_q} e^{-i\sqrt{\tau} G_j}$. By BCH, the leading error is $-\frac{\tau}{2}\sum_{j < k} [G_k, G_j]$. Because $[G_k, G_j] = \mathrm{diag}\big(K_k^\dagger K_j - K_j^\dagger K_k,\; K_k K_j^\dagger - K_j K_k^\dagger\big)$ is **block-diagonal** on the ancilla, it injects an $O(\tau)$ coherent **Lamb-shift Hamiltonian** $-i\tau [H_{\text{Lamb}}, \rho]$ directly into the $|0\rangle_a$ branch, yielding unitary error **$O(\tau)$** and reduced density-matrix error **$O(\tau)$**.
2. **Second-order symmetric Strang splitting (`HYQ_DQE_SPLIT_STRANG`, default):**
   $$
   U_G^{(2)}(\tau) = \left(\prod_{j=+N_q}^{-N_q} e^{-i \frac{\sqrt{\tau}}{2} G_j}\right) \left(\prod_{j=-N_q}^{+N_q} e^{-i \frac{\sqrt{\tau}}{2} G_j}\right)
   $$
   (or repeated $m_G = \texttt{dilation\_substeps} \ge 1$ times with $\eta = \sqrt{\tau / m_G}$, scaling error by $m_G^{-2}$). Every $O(\tau)$ pair commutator $[G_k, G_j]$ vanishes identically. The leading BCH remainder in $U_G^{(2)}(\tau)$ is $O(\tau^{3/2})$ nested triple commutators $[G_a, [G_b, G_c]]$, which are strictly **off-diagonal** on the ancilla ($|0\rangle_a \leftrightarrow |1\rangle_a$). Consequently:
   - In the $(0,0)$ ancilla block, all odd powers of $\sqrt{\tau}$ vanish by ancilla parity, leaving error **$O(\tau^2)$**.
   - In the $(1,0)$ ancilla block, $M_1^{(2)}(\tau) = -i\sqrt{\tau} K_Q + O(\tau^{3/2})$, whose outer product $M_1^{(2)} \rho M_1^{(2)\dagger}$ has cross-term $O(\tau^{1/2} \cdot \tau^{3/2}) =$ **$O(\tau^2)$**!
   Thus symmetric Strang achieves **$O(\tau^{3/2})$ dilated unitary error and $O(\tau^2)$ reduced density-matrix error** — matching the $O(\tau^2)$ single-step Lindbladian accuracy!

**Optimal Step-Size Regimes ($\tau$):**
- *Perturbative Lindblad simulation regime:* $\tau \|K_Q\|_2^2 \ll 1$ (e.g., $\tau \in [0.05, 0.25]$) faithfully tracks the continuous ODE $\dot{\rho} = \mathcal{L}(\rho)$.
- *Non-perturbative Rabi "shoveling" cooling regime:* Because $M_0(\tau)|\psi_0\rangle = \cos(\sqrt{\tau}|K|)|\psi_0\rangle = |\psi_0\rangle$ holds **non-perturbatively for all $\tau > 0$** whenever $K|\psi_0\rangle = 0$, ground-state preparation does NOT require $\tau \ll 1$! Choosing $\sqrt{\tau}\, \sigma_{\text{cool}}(K) \in [0.8, \frac{\pi}{2}]$ (typically $\tau \in [0.8, 2.5]$ for unit-norm Pauli $A$, with $m_G = 1\text{–}2$) maximizes the single-round jump probability $\sin^2(\sqrt{\tau}\sigma_{\text{cool}}) \to 1$ while avoiding Rabi over-rotation past $\pi/2$.

### 2.5 Dark-State Bound, Energy Descent & Zero-Overlap Initial-State Cooling Proof

1. **Approximate Dark-State Theorem:** Suppose $\|K_Q |\psi_0\rangle\|_2 \le \varepsilon_{\text{dark}}$ (governed by $\hat{f}_Q(0)|A_{00}| + \big(\sum_{k \ge 1} |\hat{f}_Q(E_k - E_0) A_{k0}|^2\big)^{1/2}$). Using $1 - \cos x \le \frac{1}{2}x^2$:
   $$
   \langle\psi_0| \mathcal{E}_\tau(|\psi_0\rangle\langle\psi_0|) |\psi_0\rangle \ge |\langle\psi_0| \cos(\sqrt{\tau}|K_Q|) |\psi_0\rangle|^2 \ge \left(1 - \frac{\tau}{2}\|K_Q|\psi_0\rangle\|_2^2\right)^2 \ge 1 - \tau \varepsilon_{\text{dark}}^2.
   $$
   In the ideal filter limit $\varepsilon_{\text{dark}} \to 0$, $|\psi_0\rangle\langle\psi_0|$ is an **exact dark fixed point** for every $\tau > 0$.

2. **Energy-Descent Theorem:** In the ideal filter limit ($\hat{f}(\omega) = 0$ for $\omega \ge 0$), $K = \sum_{E_k < E_l} \hat{f}(E_k - E_l) A_{kl} |\psi_k\rangle\langle\psi_l|$ strictly lowers energy on every jump. For any diagonal population $\rho = \sum_l p_l |\psi_l\rangle\langle\psi_l|$:
   $$
   \left.\frac{d}{dt}\mathrm{Tr}(H \rho_t)\right|_{t=0} = \mathrm{Tr}\!\big(H \mathcal{D}_K(\rho)\big) = \sum_{l=1}^{2^n-1} p_l \sum_{k: E_k < E_l} \underbrace{(E_k - E_l)}_{< -\Delta_{\min} < 0} |\hat{f}(E_k - E_l)|^2 |A_{kl}|^2 \le 0,
   $$
   with equality iff $\rho$ has support purely on states annihilated by all $K_m$ (uniquely $|\psi_0\rangle\langle\psi_0|$ when $\{A_m\}$ is ergodic).

3. **Zero-Overlap Initial-State Cooling Proof:** Let $|\psi_{\text{init}}\rangle$ have **identically zero overlap** with the ground subspace ($\Pi_{\text{gs}} |\psi_{\text{init}}\rangle = 0$, e.g., $|\psi_{\text{init}}\rangle = |\psi_{2^n-1}\rangle$ or ferromagnetic $|0\dots 0\rangle$ on an $S_{\text{tot}}=0$ singlet Hamiltonian). Unitary adiabatic evolution under symmetry, QPE, imaginary-time projection $e^{-\beta H}|\psi_{\text{init}}\rangle / \|e^{-\beta H}|\psi_{\text{init}}\rangle\|$, and Krylov/SKQD subspaces $\mathrm{span}\{e^{-ik\Delta t H}|\psi_{\text{init}}\rangle\}$ satisfy $\langle\psi_0|\psi(t)\rangle \equiv 0$ **forever**. By contrast, under 1 round of Mode A with coupling $A_m$:
   $$
   F_{\text{gs}}(1) = \mathrm{Tr}\!\big(\Pi_{\text{gs}}\, \mathcal{E}_\tau(|\psi_{\text{init}}\rangle\langle\psi_{\text{init}}|)\big) \ge \langle\psi_{\text{init}}| M_1(\tau)^\dagger \Pi_{\text{gs}} M_1(\tau) |\psi_{\text{init}}\rangle
   = \tau \sum_{g \in \text{gs}} |\hat{f}_Q(E_0 - E_{\text{init}})|^2 |\langle\psi_g| A_m |\psi_{\text{init}}\rangle|^2 + O(\tau^2) > 0
   $$
   (or after $d \le \mathrm{diam}(G_A)$ rounds via intermediate cascade states when $A_m$ is 1-local and $\mathrm{dist}_{\text{Hamming}}$ requires $d$ flips), strictly breaking orthogonality via irreversible entropy export into the traced-out bath ancilla $|1\rangle_{a_r}$!

### 2.6 Mode B — Cubitt (2023) Local Weak-Measurement CPTP Channel & Frustration Analysis

Given $H = c_I I + \sum_{b=0}^{B-1} c_b P_b$ ($P_b \neq I$, merged unique Paulis, $c_b \neq 0$), set $s_b = \mathrm{sgn}(c_b) \in \{\pm 1\}$, $\Pi_b = \frac{I + s_b P_b}{2}$ ($\Pi_b^2 = \Pi_b$), and choose an anti-commuting single-qubit Pauli $Q_b$ on qubit $q \in \mathrm{supp}(P_b)$:
- If $(x_b)_q = 0, (z_b)_q = 1$ ($P_b$ has $Z_q$): set $Q_b = X_q$ ($X_q Z_q = -Z_q X_q \implies Q_b P_b = -P_b Q_b$).
- If $(x_b)_q = 1, (z_b)_q = 0$ ($P_b$ has $X_q$): set $Q_b = Z_q$ ($Z_q X_q = -X_q Z_q \implies Q_b P_b = -P_b Q_b$).
- If $(x_b)_q = 1, (z_b)_q = 1$ ($P_b$ has $Y_q$): set $Q_b = Z_q$ ($Z_q Y_q = -Y_q Z_q \implies Q_b P_b = -P_b Q_b$).

Note the algebraic reflection identity: $Q_b \Pi_b Q_b^\dagger = Q_b \frac{I + s_b P_b}{2} Q_b = \frac{I - s_b P_b}{2} = I - \Pi_b$, meaning **$Q_b$ maps 100% of the locally violated subspace ($\Pi_b = 1$, local energy $+|c_b|$) onto the locally satisfied subspace ($\Pi_b = 0$, local energy $-|c_b|$)**!

With weak-measurement click probability $\varepsilon_b \in (0, 1]$ and angle $\alpha_b := \arcsin(\sqrt{\varepsilon_b}) \in (0, \frac{\pi}{2}]$, define
$$
W_{b,0} := (I - \Pi_b) + \cos\alpha_b\,\Pi_b, \qquad W_{b,1} := \sin\alpha_b\, Q_b \Pi_b, \qquad \mathcal{C}_b(\rho) := W_{b,0}\rho W_{b,0}^\dagger + W_{b,1}\rho W_{b,1}^\dagger.
$$
1. **Exact CPTP:** $W_{b,0}^\dagger W_{b,0} + W_{b,1}^\dagger W_{b,1} = (I - \Pi_b) + (\cos^2\alpha_b + \sin^2\alpha_b)\Pi_b = I$.
2. **Exact Local Energy Monotonicity:** Since $\Pi_b W_{b,1} = \sin\alpha_b (\Pi_b Q_b) \Pi_b = \sin\alpha_b Q_b (I - \Pi_b)\Pi_b = 0$, we have $\mathrm{Tr}(\Pi_b\, \mathcal{C}_b(\rho)) = \cos^2\alpha_b\, \mathrm{Tr}(\Pi_b \rho) = (1 - \varepsilon_b)\mathrm{Tr}(\Pi_b \rho)$, so **every step strictly reduces its own term's energy** by $\Delta\langle c_b P_b\rangle = -2|c_b|\varepsilon_b \langle\Pi_b\rangle \le 0$!
3. **Frustration-Free Fixed Point vs. Frustrated Steady-State Balance:**
   Expand $\langle H \rangle$ after one step $\mathcal{C}_b$ using $H = c_b P_b + H_{\text{comm}, b} + H_{\text{anti}, b}$, where $[H_{\text{comm}, b}, Q_b] = 0$ and $\{H_{\text{anti}, b}, Q_b\} = 0$:
   - If $|\psi_0\rangle \in \bigcap_{b=0}^{B-1} \ker(\Pi_b)$ (**frustration-free**), then $\Pi_b|\psi_0\rangle = 0 \implies W_{b,0}|\psi_0\rangle = |\psi_0\rangle, W_{b,1}|\psi_0\rangle = 0$ for all $b$, so $|\psi_0\rangle\langle\psi_0|$ is an **exact zero-error fixed point** for any $\varepsilon_b \in (0, 1]$.
   - If $\bigcap_b \ker(\Pi_b) = \{0\}$ (**frustrated**, e.g., antiferromagnetic 3Q XXZ triangle where $E_0 = -1.60$ while $\sum_b -|c_b| = -4.80$), $\langle\psi_0|\Pi_b|\psi_0\rangle > 0$. In the weak-measurement limit $\varepsilon_b = \eta_{\text{loc}} |c_b| \ll 1$, a full sweep generates $\dot{\rho} = \sum_b 2|c_b| \big(L_b \rho L_b^\dagger - \frac{1}{2}\{L_b^\dagger L_b, \rho\}\big) + O(\eta_{\text{loc}})$ with $L_b = Q_b \Pi_b$. At $|\psi_0\rangle$, the induced heating rate $\sum_b \varepsilon_b \langle\psi_0|\Pi_b (Q_b H Q_b - H) \Pi_b|\psi_0\rangle > 0$ balances local cooling at a stationary frustration floor $E_{\text{floor}}^{\text{loc}} > E_0$ (e.g., cooling from $E_{\text{init}} = +3.50$ down to $E_{\text{floor}}^{\text{loc}} \approx -1.52$ vs. $E_0 = -3.10$ on the unscaled 3Q frustrated triangle, whereas Mode A reaches $E \le -2.21 \to -3.01$, $F_{\text{gs}} > 0.88\text{–}0.97$). Decaying $\varepsilon_b(\text{sw}) = \varepsilon_0 / (1 + \kappa_{\text{decay}}\cdot\text{sw})$ lowers the final steady-state agitation after rapid initial cooling.

### 2.7 Analytical Hardware Noise-Resilience & Error-Mitigation Interaction

1. **Contractive Noise Floor vs. Unitary Runaway Drift:**
   Suppose each noiseless cooling round $\mathcal{E}_{\text{cool}}$ contracts ground-state infidelity at rate $\gamma_{\text{cool}} \in (0, 1)$:
   $$
   1 - \mathrm{Tr}\!\big(\Pi_{\text{gs}}\, \mathcal{E}_{\text{cool}}(\rho)\big) \le (1 - \gamma_{\text{cool}})\big(1 - \mathrm{Tr}(\Pi_{\text{gs}}\, \rho)\big) + \delta_{\text{filter}},
   $$
   where $\delta_{\text{filter}} = \tau \varepsilon_{\text{dark}}^2 \ll 1$. Now perturb each round by Markovian hardware gate/relaxation noise $\mathcal{N}_{\text{hw}}$ with diamond-norm error $\|\mathcal{E}_{\text{noisy}} - \mathcal{E}_{\text{cool}}\|_\diamond \le 2\,\gamma_{\text{hw}}$ ($\gamma_{\text{hw}} \approx N_{2Q,\text{round}} \epsilon_{2Q} + n_{\text{active}} t_{\text{round}} / T_2$). By trace-norm Hölder duality, $F_r := \mathrm{Tr}(\Pi_{\text{gs}}\,\rho_r)$ obeys
   $$
   1 - F_{r+1} \le (1 - \gamma_{\text{cool}})(1 - F_r) + \delta_{\text{filter}} + \gamma_{\text{hw}}
   \implies
   1 - F_r \le (1 - \gamma_{\text{cool}})^r (1 - F_0) + \frac{\delta_{\text{filter}} + \gamma_{\text{hw}}}{\gamma_{\text{cool}}}.
   $$
   Unlike deep unitary Trotter/QPE/Krylov circuits where infidelity accumulates linearly as $r \cdot \gamma_{\text{hw}} \to 1 - 2^{-n}$ without bound, **DQE actively shovels hardware-induced excitations back into fresh bath ancillas every round**, stabilizing at a finite steady-state bias $O(\gamma_{\text{hw}} / \gamma_{\text{cool}})$!

2. **Causal Immunity of Post-Round Bath Ancillas & Mitigation Interplay:**
   - **Post-round spectator decoherence is physically invisible:** Once round $r$ finishes touching bath ancilla $a_r = n + r$, no subsequent gate or observable ($H_{\text{sys}} \otimes I_{\text{anc}}$) ever acts on $a_r$. For any CPTP idle noise channel $\mathcal{N}_{a_r}$ on $a_r$, trace preservation $\mathrm{Tr}_{a_r}(\mathcal{N}_{a_r}(\tilde{\rho})) = \mathrm{Tr}_{a_r}(\tilde{\rho})$ guarantees **identically zero degradation** of $\rho_{\text{sys}}$ after round $r$!
   - **Pre-round spectator waiting (`Trap #16`):** Before round $r$, $a_r$ waits in $|0\rangle$ during rounds $0 \dots r-1$. Pure dephasing ($T_2 / T_2^*$) leaves $|0\rangle\langle 0|$ **strictly invariant**! Only finite-temperature thermal excitation $p_e = (1 + e^{hf / k_B T})^{-1}$ (`Trap #13`, typically $p_e \lesssim 0.01$ on superconducting transmons) slightly warms $a_r$ toward $(1 - p_e)|0\rangle\langle 0| + p_e(1 - e^{-t_{\text{wait}}/T_1})|1\rangle\langle 1|$, injecting a minor reverse-jump perturbation $O(p_e t_{\text{wait}}/T_1)$. Moreover, in `HYQ_DQE_EVAL_PROGRESSIVE`, round $r$ allocates **only** $n + r$ qubits (zero unused future wires!).
   - **ZNE, Twirling, DD & ReadoutFix:** All 2Q gates lower to Clifford `CX`/`CZ` ladders (`Trap #14`), enabling exact 2Q Pauli twirling + `HYQ_ZNE_LINEAR` / `HYQ_ZNE_EXP_ASYMPTOTIC` (`Trap #21`, noting `Trap #39`/`#41` equal-shot variance penalty), scheduled DD $T_2$ protection (`Trap #12`, `#15`, `#28`), and `hyq_readout_fix_new` on `HYQ_AVERAGES` (`Trap #42`).

### 2.8 Hand-Calculated & 16-Digit Verified `1Q` Sanity Numbers ($H = -Z/2, A = X, \Delta = 1$)

Opus MUST use these two exact analytical/numerical anchors in `alg/tests/test_dqe.c`:

1. **Anchor 1 — Exact Ideal-Filter Trigonometry ($\hat{f}(-1) = 1, \hat{f}(+1) = 0$):**
   For $n = 1$, $H = -\frac{1}{2}Z$ ($|0\rangle$ ground state $E_0 = -0.5$, $|1\rangle$ excited state $E_1 = +0.5$, gap $\Delta = 1.0$) and $A = X$:
   - $e^{iHs} X e^{-iHs} = e^{-is}|0\rangle\langle 1| + e^{+is}|1\rangle\langle 0| \implies K = \kappa_- |0\rangle\langle 1| + \kappa_+ |1\rangle\langle 0|$ with $\kappa_- = \hat{f}(-1)$, $\kappa_+ = \hat{f}(+1)$.
   - Ideal limit ($\kappa_- = 1, \kappa_+ = 0$): $K|0\rangle = 0$, $K|1\rangle = |0\rangle$, $K^\dagger K = |1\rangle\langle 1|$.
   - Starting from zero-overlap excited state $|1\rangle_{\text{sys}} \otimes |0\rangle_{\text{anc}}$:
     $$
     \exp(-i\sqrt{\tau}G)\big(|1\rangle_{\text{sys}}|0\rangle_{\text{anc}}\big) = \cos(\sqrt{\tau})\,|1\rangle_{\text{sys}}|0\rangle_{\text{anc}} - i\sin(\sqrt{\tau})\,|0\rangle_{\text{sys}}|1\rangle_{\text{anc}}.
     $$
     - At $\tau = 0.25$ ($\sqrt{\tau} = 0.5$): $F_1 = \sin^2(0.5) = 0.22984884706593015$, $E_1 = \frac{1}{2}\cos(1.0) = +0.27015115293406988$.
     - At $\tau = 1.0$ ($\sqrt{\tau} = 1.0$), $R = 4$ unrolled rounds: $F_4 = 1 - \cos^8(1.0) = 0.9979687075290505$, $E_4 = -0.4979687075290505$.
     - At $\tau = \frac{\pi^2}{4} \approx 2.4674011002723395$ ($\sqrt{\tau} = \frac{\pi}{2}$), $R = 1$: **$F_1 = 1.0000000000000000$, $E_1 = -0.5000000000000000$** in 1 step!

2. **Anchor 2 — Explicit 5-Point ($N_q = 2$) Gaussian Quadrature (`HYQ_DQE_FILTER_GAUSSIAN`):**
   Set $n = 1$, $H = -0.5 Z$, $A = X$, $\omega_0 = 1.0$ (`spec_bound = 1.0`), $\sigma = 0.4$ (`filter_sigma = 0.4`), $S_{\max} = 3.0$ (`quad_s_max = 3.0`), $N_q = 2$ (`quad_order = 2`, $\Delta s = 1.5$, nodes $s_j \in \{-3.0, -1.5, 0.0, +1.5, +3.0\}$), $\tau = 1.0$, `coherent_drift = 0`:
   - Quadrature weights $w_j$ (endpoint half-weighted at $j = \pm 2$):
     - $j = \pm 2$ ($s = \pm 3.0$): $w_{\pm 2} = -0.0576728212133467 \pm 0.0082210612933034\,i$ ($|w_{\pm 2}| = 0.0582558164949639$, $\varphi_{\pm 2} = \pm 3.0$)
     - $j = \pm 1$ ($s = \pm 1.5$): $w_{\pm 1} = +0.0141428255612385 \pm 0.1994339224786182\,i$ ($|w_{\pm 1}| = 0.1999347617350798$, $\varphi_{\pm 1} = \pm 1.5$)
     - $j = 0$ ($s = 0.0$): $w_0 = +0.2393653682408596 + 0.0\,i$ ($|w_0| = 0.2393653682408596$, $\varphi_0 = 0.0$)
   - Resulting $2 \times 2$ jump matrix $K_Q$: $\kappa_- = \hat{f}_Q(-1) = +0.7557465247009471$, $\kappa_+ = \hat{f}_Q(+1) = -0.0446314515677530$.
   - Exact matrix exponential $\exp(-i\sqrt{1.0} G_Q)(|1\rangle_{\text{sys}} \otimes |0\rangle_{\text{anc}})$ yields:
     - $F_1^{\text{exact}} = \sin^2(0.7557465247009471) = \mathbf{0.4703657384503572}$, $E_1^{\text{exact}} = \mathbf{+0.0296342615496428}$.
   - Gate-level 2nd-order Strang telescoped `hyq_circuit` ($m_G = 1$) yields:
     - $F_1^{\text{circuit}} = \mathbf{0.4703657384503567}$ (**15-digit agreement** with exact matrix `expm`; $\|U_{\text{circuit}} - \exp(-i G_Q)\|_2 = 6.304347 \times 10^{-5}$!).

---

## 3. Exact `hyq_op` Circuit Constructions & Resource Budgets

### 3.1 Primitive Pauli Exponential Lowering & Scrubbing Rules

Every DQE circuit builder uses a growable `hyq_op` emitter (mirroring `an_em` in `alg/src/ansatz.c`) finalized through `hyq_owned_circuit_new(&tmp, out)` (`include/hyq/primitives.h`), which validates every qubit/mask/angle, scrubs unused `a[1..2]` slots to `{param = -1, reserved = 0, scale = 0.0, shift = 0.0}` (`Trap #35`, `#39`), canonicalizes `-0.0 -> +0.0`, and stamps an ASLR-free deterministic content hash into `hyq_circuit.id` (`Trap #49`).

For any non-identity Pauli rotation $\exp(-i \phi P(x, z))$ (effective gate angle $\theta = 2.0 \cdot \phi$; skip emission whenever $|\theta| == 0.0$; reject `!isfinite(theta)` with `HYQ_E_NUMERIC` per `Trap #48`):
1. **Weight 1 (`popc(x | z) == 1`, qubit $q = \mathrm{ctz}(x | z)$):** Emit native 1Q gate directly:
   - `x != 0 && z == 0` $\implies$ `HYQ_RX(q, theta)`
   - `x != 0 && z != 0` $\implies$ `HYQ_RY(q, theta)`
   - `x == 0 && z != 0` $\implies$ `HYQ_RZ(q, theta)`
2. **Weight 2 ZZ (`x == 0 && popc(z) == 2`, $q_0 < q_1$):** Emit native `HYQ_RZZ(q0, q1, theta)` directly.
3. **General weight $w \ge 2$:** Emit `HYQ_PAULI_ROT` with `q[0] = ctz(x | z)`, `q[1] = -1`, `x`, `z`, `a[0] = {-1, 0, 0.0, theta}`.

### 3.2 Coherent System Step $U_{\Delta s}$ & The Critical Unitary-Conjugation Invariant

Let $H_{\text{non-id}} = \sum_{t=0}^{L-1} c_t P_t$ be the merged non-identity Pauli terms of $H$ (duplicate `(x, z)` masks summed at construction; terms with `coeff == 0.0` stripped; `!isfinite(2.0 * coeff)` rejected per `Trap #48`). Define `emit_trotter_step(dt, steps, order)` for $e^{-i H_{\text{non-id}} \mathrm{dt}}$ with sub-step $\delta = \mathrm{dt} / \texttt{steps}$:
- `order == 1`: repeat `steps` times: for $t = 0 \dots L-1$, emit $\exp(-i c_t \delta P_t)$ (gate angle `2.0 * c_t * delta`).
- `order == 2` (symmetric Strang, default): repeat `steps` times:
  - forward half-sweep $t = 0 \dots L-1$: emit $\exp(-i \frac{1}{2} c_t \delta P_t)$ (gate angle `c_t * delta`);
  - reverse half-sweep $t = L-1 \dots 0$: emit $\exp(-i \frac{1}{2} c_t \delta P_t)$ (gate angle `c_t * delta`).
  *(Note: the two adjacent half-steps at the turnaround term $t = L-1$ combine $0.5\,\delta + 0.5\,\delta = \delta$ into one rotation of gate angle `2.0 * c_{L-1} * delta`, reducing ops per Strang sub-step from $2L$ to **$2L - 1$**.)*

> **CRITICAL IMPLEMENTATION INVARIANT (Telescoped Unitary-Conjugation Exactness):**
> Let $U_{\Delta s}$ be the circuit emitted by `emit_trotter_step(+ds, trotter_steps_ds, trotter_order)` ($\approx e^{-i H \Delta s}$), and let $U_{\Delta s}^\dagger$ be its **exact gate-by-gate adjoint**:
> - For `trotter_order == 2` (symmetric Strang), $U_{\Delta s}(-\Delta s) = U_{\Delta s}(+\Delta s)^\dagger$ holds **identically**!
> - For `trotter_order == 1`, $U_{\Delta s}^\dagger$ MUST traverse $t = L-1 \dots 0$ in **reverse term order** with negated angles (`-2.0 * c_t * delta`), NOT forward order!
> Furthermore, the boundary pre-walk $e^{+i H N_q \Delta s}$ and post-walk $e^{\pm i H N_q \Delta s}$ MUST be emitted as **$N_q$ exact repetitions of $U_{\Delta s}^\dagger$ (or $U_{\Delta s}$)** — NEVER approximated with a coarser boundary step count! Why? Because only when $U_{\text{pre}} = (U_{\Delta s}^\dagger)^{N_q}$ does $(U_{\Delta s})^{N_q} U_{\text{pre}} = I$ cancel to the exact identity at node $j = 0$, guaranteeing that every node $j \in [-N_q, +N_q]$ conjugates $A$ by the exact same Floquet unitary $(U_{\Delta s}^\dagger)^j A (U_{\Delta s})^j = e^{i \tilde{H}_{\text{eff}} s_j} A e^{-i \tilde{H}_{\text{eff}} s_j}$ without destroying dark-state destructive interference!

### 3.3 Mode A — Exact 3-Op Jump Node $V_j(\eta)$ & Telescoped Round Compilation

In round $r \in \{0, \dots, R-1\}$, let bath ancilla index be $a_r = n + r$ and let the active Hermitian coupling observable be $A^{(r)} = A_{r \bmod M_A} = \sum_{u=0}^{L_A - 1} d_u P_u^{(A)}$ (`(x_u | z_u) != 0`, `(x_u | z_u) < (1ULL << n)`).

**Single-Quadrature-Node Unitary $V_j(\eta) \approx \exp\!\big(-i \eta [(\alpha_j X_{a_r} + \beta_j Y_{a_r}) \otimes A^{(r)}]\big)$:**
Write $w_j = |w_j| e^{i \varphi_j}$ with $|w_j| = \mathrm{hypot}(\alpha_j, \beta_j)$ and $\varphi_j = \mathrm{atan2}(\beta_j, \alpha_j)$. Using the exact identity
$$
\mathrm{RZ}_{a_r}(+\varphi_j)\, X_{a_r}\, \mathrm{RZ}_{a_r}(-\varphi_j) = \cos\varphi_j\, X_{a_r} + \sin\varphi_j\, Y_{a_r},
$$
we emit $V_j(\eta)$ in **circuit time order** (zero matrix exponentiation in C99 runtime!):
1. If $|\varphi_j| > 0.0$: emit `HYQ_RZ(a_r, -varphi_j)`.
2. For each term $u = 0 \dots L_A - 1$ of $A^{(r)}$: emit `HYQ_PAULI_ROT` on mask `(x = x_u | (1ULL << a_r), z = z_u)` (i.e., $X_{a_r} \otimes P_u^{(A)}$) with gate angle **`2.0 * eta * |w_j| * d_u`**.
   *(Note: when $A^{(r)}$ is a single Pauli string $L_A = 1$, which holds for the entire default $3n$ pool $\{Z_q, X_q, Y_q\}$, Step 2 is **ONE exact `HYQ_PAULI_ROT`** with zero Trotter error between $\mathrm{Re}(w_j)$ and $\mathrm{Im}(w_j)$! When $L_A > 1$ with non-commuting terms and `split_order == HYQ_DQE_SPLIT_STRANG`, Step 2 emits forward half-angles `eta * |w_j| * d_u` for $u = 0 \dots L_A-1$ then reverse for $u = L_A-1 \dots 0$.)*
3. If $|\varphi_j| > 0.0$: emit `HYQ_RZ(a_r, +varphi_j)`.
*(Adjacent `HYQ_RZ(a_r, ...)` gates between consecutive sweeps or turnaround nodes may optionally be left separate or summed; `sim/` and `compile/` fuse consecutive 1Q gates automatically in AOT wire fusion!)*

**Full Round-$r$ Gate Sequence on $(\text{sys } 0\dots n-1,\; a_r = n+r)$:**
Let $m_G = \texttt{dilation\_substeps} \ge 1$ and $\eta = \sqrt{\tau} / m_G$:
- **Case `HYQ_DQE_SPLIT_STRANG` (default, $O(\tau^2)$ density-matrix accuracy):** Repeat $s_{\text{sub}} = 0 \dots m_G - 1$:
  1. **Pre-walk ($s = 0 \to -N_q \Delta s$):** Emit $U_{\Delta s}^\dagger$ repeated $N_q$ times ($e^{+i \tilde{H} N_q \Delta s}$).
  2. **Forward half-sweep ($j = -N_q \dots +N_q - 1$):** For $k = 0 \dots 2N_q - 1$ ($j = k - N_q$):
     - Emit $V_j(0.5\,\eta)$;
     - Emit $U_{\Delta s}$ ($e^{-i \tilde{H} \Delta s}$, advancing conjugated time $s_j \to s_{j+1}$).
  3. **Turnaround node ($j = +N_q$, merged half-steps $0.5\eta + 0.5\eta = \eta$):** Emit $V_{+N_q}(\eta)$.
  4. **Reverse half-sweep ($j = +N_q - 1 \dots -N_q$):** For $k = 2N_q - 1 \dots 0$ ($j = k - N_q$):
     - Emit $U_{\Delta s}^\dagger$ ($e^{+i \tilde{H} \Delta s}$, retreating conjugated time $s_{j+1} \to s_j$);
     - Emit $V_j(0.5\,\eta)$.
  5. **Post-walk ($s = -N_q \Delta s \to 0$):** Emit $U_{\Delta s}$ repeated $N_q$ times ($e^{-i \tilde{H} N_q \Delta s}$).
  *(Note: when $m_G > 1$, Step 5 of substep $s_{\text{sub}}$ is $(U_{\Delta s})^{N_q}$ and Step 1 of substep $s_{\text{sub}}+1$ is $(U_{\Delta s}^\dagger)^{N_q}$, which **CANCEL IDENTICALLY**! Emit $(U_{\Delta s}^\dagger)^{N_q}$ only before substep $0$ and $(U_{\Delta s})^{N_q}$ only after substep $m_G - 1$, saving $2(m_G - 1) N_q$ Trotter blocks!)*
- **Case `HYQ_DQE_SPLIT_FIRST` ($O(\tau)$ first-order forward walk):** Repeat $s_{\text{sub}} = 0 \dots m_G - 1$:
  1. Emit $(U_{\Delta s}^\dagger)^{N_q}$ ($e^{+i \tilde{H} N_q \Delta s}$).
  2. For $k = 0 \dots 2N_q$ ($j = k - N_q$): emit $V_j(\eta)$; if $k < 2N_q$, emit $U_{\Delta s}$ ($e^{-i \tilde{H} \Delta s}$).
  3. Emit $(U_{\Delta s}^\dagger)^{N_q}$ ($e^{+i \tilde{H} N_q \Delta s}$ — note **BOTH** boundaries are $U_{\Delta s}^\dagger$ in unidirectional forward walk because $W_{+N_q} \cdots W_{-N_q}$ has $e^{+i H s_{+N_q}}$ on the left and $e^{-i H s_{-N_q}} = e^{+i H N_q \Delta s}$ on the right!).
- **Coherent Drift (`coherent_drift == 1`):** Emit `emit_trotter_step(+tau, max(1, (int32_t)ceil(tau / ds) * trotter_steps_ds), trotter_order)`.

### 3.4 Mode B — Exact 3-Op Cubitt Local Weak-Measurement Block Compilation

Let the active non-identity Hamiltonian terms be $\{ (c_b, x_b, z_b) \}_{b=0}^{B-1}$ (ordered by descending $|c_b|$ with stable input-index tie-breaking when `sort_by_weight == 1`). At local step $s \in \{0, \dots, S-1\}$ (`S = max_steps > 0 ? max_steps : sweeps * B`), let:
- bath ancilla index $a_s = n + s$, term index $b = s \bmod B$, sweep index $\text{sw} = s / B$;
- base strength $\varepsilon_{\text{sw}} = \dfrac{\texttt{strength}}{1.0 + \texttt{cooling\_decay} \cdot \text{sw}}$, local click probability $\varepsilon_{b,\text{sw}} = \texttt{weight\_proportional} ? \varepsilon_{\text{sw}} \dfrac{|c_b|}{\max_k |c_k|} : \varepsilon_{\text{sw}}$ (clamped to $[0, 1]$), and rotation angle $\alpha = \arcsin(\sqrt{\varepsilon_{b,\text{sw}}}) \in [0, \frac{\pi}{2}]$;
- kick qubit $q_{\text{kick}} \in \mathrm{supp}(P_b)$: let $q_0 < q_1 < \dots < q_{w-1}$ be the set bits of `x_b | z_b`; choose $q_{\text{kick}} = q_0$ when `kick_kind == HYQ_DQE_KICK_FIRST_QUBIT`, or $q_{\text{kick}} = q_{\text{sw} \bmod w}$ when `kick_kind == HYQ_DQE_KICK_CYCLE_SUPPORT`.

Because $Y_{a_s} \otimes I$ and $Y_{a_s} \otimes P_b$ commute, $\exp\!\big(-i \alpha Y_{a_s} \otimes \frac{I + s_b P_b}{2}\big)$ factors **without Trotter error** into **3 `hyq_op` instructions** in circuit time order:
1. `HYQ_RY(a_s, alpha)` — implements $\exp(-i \frac{\alpha}{2} Y_{a_s})$.
2. `HYQ_PAULI_ROT(x = x_b | (1ULL << a_s), z = z_b | (1ULL << a_s), angle = s_b * alpha)` — implements $\exp(-i \frac{s_b \alpha}{2} (Y_{a_s} \otimes P_b))$ (note BOTH `x` and `z` have bit `a_s` set $\implies Y_{a_s}$!).
3. **Controlled anti-commuting kick $C_{a_s}(Q_b)$:**
   - If $((x_b \gg q_{\text{kick}}) \& 1) == 0$ ($P_b$ has pure $Z$ on $q_{\text{kick}}$, so $Q_b = X_{q_{\text{kick}}}$): emit **`HYQ_CX(a_s, q_kick)`** (`q[0] = a_s` control, `q[1] = q_kick` target).
   - Otherwise ($P_b$ has $X$ or $Y$ on $q_{\text{kick}}$, so $Q_b = Z_{q_{\text{kick}}}$): emit **`HYQ_CZ(a_s, q_kick)`**.

### 3.5 Exact Qubit, Op-Count & 2Q-Gate Budget Table

Let $L$ be merged non-identity terms in $H$ ($L_{2Q}$ of weight 2, $L_{1Q}$ of weight 1; all standard spin/lattice models below have weight $\le 2$). Under 1-local coupling pool ($|A^{(r)}| = 1$, so $X_{a_r} \otimes P^{(A)}$ has Pauli weight $2$), each Strang round ($m_G = 1$, `trotter_steps_ds = k_t`, `trotter_order = 2`) executes:
- $6 N_q$ invocations of $U_{\Delta s} / U_{\Delta s}^\dagger$ ($N_q$ pre-walk + $2 N_q$ forward + $2 N_q$ reverse + $N_q$ post-walk, plus coherent drift), where each `k_t`-substep Strang block emits $k_t \cdot (2 L_{2Q} - [t_{L-1}\text{ is }2Q])$ 2Q rotations, plus **$4 N_q + 1$** weight-2 system-ancilla `HYQ_PAULI_ROT` gates!
*(Note on 2Q gate billing: `core/src/ref_sim.c` bills a weight-$w$ `HYQ_PAULI_ROT` or `HYQ_RZZ` as $w - 1 = 1$ logical 2Q op, whereas physical `CX` transpilation lowers each fractional weight-2 rotation to $2$ physical `CX` gates. Mode A rows below report the exact unmerged dissipative block count $12 N_q k_t L_{2Q} + (4 N_q + 1)$ (`coherent_drift == 0`; enabling `coherent_drift == 1` adds $+2 k_{\text{drift}} L_{2Q}$ logical 2Q ops per round, while turnaround Strang merging saves $6 N_q k_t [t_{L-1}\text{ is }2Q]$ ops).*

| Benchmark System | Mode | $(n, R\text{ or }S)$ | Total $N$ | Config ($N_q, k_t, m_G$) | Logical 2Q Ops / Round (`ref_sim` Total) | Physical `CX` Equiv. Total | `SV` / `PTM` / `SO` RAM |
|---|---|---|---:|---|---:|---:|---|
| `1Q` Toy $H = -Z/2$ ($L_{1Q}=1, L_{2Q}=0$) | Mode A | `n=1, R=1..4` | `2..5` | `Nq=2, kt=1, mG=1` | `9` / round (`9..36`) | `18..72 CX` | `<= 512 B` / `8 KiB` / `16 KiB` |
| `2Q` TFIM ($L_{1Q}=3, L_{2Q}=1$) | Mode A | `n=2, R=4` (`R=6`) | `6` (`8`) | `Nq=10, kt=1, mG=1` | `161` / round (`644` / `966`) | `1,288` (`1,932`) `CX` | `1` (`4`) `KiB` / `32` (`512`) `KiB` / `64 KiB` (`1 MiB`) |
| `2Q` TFIM ($B=4$) | Mode B | `n=2, sweeps=2` (`S=8`) | `10` | `8` local blocks | `1.25` / step (`10` total!) | `12 CX` total! | `16 KiB` / `8 MiB` / `16 MiB` |
| `4Q` TFIM Chain ($L_{1Q}=4, L_{2Q}=3$) | Mode A | `n=4, R=4` | `8` | `Nq=10, kt=1, mG=1` | `401` / round (`1,604`) | `3,208 CX` | `4 KiB` / `512 KiB` / `1 MiB` |
| `4Q` Frustrated TFIM/Ising ($B=7$) | Mode B | `n=4, S=8` (`1..2` sw) | `12` | `8` local blocks | `1.43` / step (`11` total) | `15 CX` total | `64 KiB` / `128 MiB` / `256 MiB` |
| `3Q` Frustrated XXZ Triangle ($L_{1Q}=3, L_{2Q}=9$) | Mode A | `n=3, R=4` (`R=6`) | `7` (`9`) | `Nq=14, kt=1, mG=1` | `1,569` / round (`6,276` / `9,414`) | `12,552` (`18,828`) `CX` | `2` (`8`) `KiB` / `128 KiB` (`2 MiB`) / `256 KiB` (`4 MiB`) |
| `4Q` Frustrated $J_1$–$J_2$ Chain ($L_{2Q}=15$) | Mode A | `n=4, R=4` (`R=6`) | `8` (`10`) | `Nq=12, kt=1, mG=1` | `2,209` / round (`8,836` / `13,254`) | `17,672` (`26,508`) `CX` | `4` (`16`) `KiB` / `512 KiB` (`8 MiB`) / `1` (`16`) `MiB` |
| `6Q` Frustrated $J_1$–$J_2$ Chain ($L_{2Q}=27$) | Mode A | `n=6, R=4` (`R=6`) | `10` (`12`) | `Nq=12, kt=1, mG=1` | `3,937` / round (`15,748` / `23,622`) | `31,496` (`47,244`) `CX` | `16` (`64`) `KiB` / `8` (`128`) `MiB` / `16` (`256`) `MiB` |

---

## 4. Exact Additive C99 API Specification (`include/hyq/dqe.h`)

### 4.1 Complete Implementation-Ready Header (`include/hyq/dqe.h`)

```c
/* hyq/dqe.h - Dissipative Quantum Eigensolver (Phase 16, r026a): Ding-Chen-Lin (2024, arXiv:2308.15676)
   quadrature-filtered single-ancilla Lindbladian cooling and Cubitt (2023, arXiv:2303.11962) weak-measurement
   local-projector cooling via unrolled Stinespring bath ancillas.
   Additive to HYQ_ABI = 3: includes core.h and primitives.h only; pure C99, zero mutable global state. */
#ifndef HYQ_DQE_H
#define HYQ_DQE_H

#include "core.h"
#include "primitives.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HYQ_DQE_MAX_QUBITS     = 62,
    HYQ_DQE_MAX_QUAD_ORDER = 512
};

/* Mode A spectral filter family */
enum {
    HYQ_DQE_FILTER_ERF      = 1, /* Soft-box difference of erfs on [-a, -b] smoothed by sigma (default) */
    HYQ_DQE_FILTER_GAUSSIAN = 2  /* Gaussian bandpass exp(-(omega + omega_0)^2 / (2 sigma^2))           */
};

/* Mode A quadrature dilation splitting order */
enum {
    HYQ_DQE_SPLIT_FIRST  = 1, /* 1st-order forward time-walk (O(tau) Lamb-shift error)                  */
    HYQ_DQE_SPLIT_STRANG = 2  /* 2nd-order symmetric Strang time-walk (O(tau^2) reduced error, default) */
};

/* Checkpoint evaluation schedule for hyq_alg::next / feed */
enum {
    HYQ_DQE_EVAL_PROGRESSIVE = 1, /* One request per checkpoint r = 0..K (budget + energy_tol stop, def) */
    HYQ_DQE_EVAL_BATCH_ALL   = 2, /* Single batched request evaluating all checkpoints r = 0..K at once  */
    HYQ_DQE_EVAL_FINAL_ONLY  = 3  /* Single request evaluating only final cooled circuit r = K           */
};

/* Mode B local anti-commuting Pauli kick selection on supp(P_b) */
enum {
    HYQ_DQE_KICK_CYCLE_SUPPORT = 1, /* Deterministically cycle qubit q across supp(P_b) per sweep (def) */
    HYQ_DQE_KICK_FIRST_QUBIT   = 2  /* Always kick lowest-index qubit q = ctz(x_b | z_b)                */
};

/* LP64 layout: 8 + 14*4 + 6*8 + 2*8 = 128 bytes exact, zero implicit compiler padding */
typedef struct {
    size_t   struct_size;           /* offset 0:   sizeof(hyq_dqe_lindblad_options) == 128 on LP64      */
    int32_t  rounds;                /* offset 8:   R >= 1 cooling rounds (default 4; n + R <= 62)       */
    int32_t  filter_kind;           /* offset 12:  HYQ_DQE_FILTER_* (default HYQ_DQE_FILTER_ERF)        */
    int32_t  quad_order;            /* offset 16:  N_q in 0..512 (0 => auto Nyquist >= 4; default 0)    */
    int32_t  split_order;           /* offset 20:  HYQ_DQE_SPLIT_* (default HYQ_DQE_SPLIT_STRANG)       */
    int32_t  trotter_order;         /* offset 24:  1 | 2 for coherent H steps (default 2)               */
    int32_t  trotter_steps_ds;      /* offset 28:  >= 1 sub-steps per delta_s increment (default 1)     */
    int32_t  dilation_substeps;     /* offset 32:  m_G >= 1 sub-steps for exp(-i sqrt(tau) G) (def 1)   */
    int32_t  coherent_drift;        /* offset 36:  0 | 1 append exp(-i H tau) per round (default 1)     */
    int32_t  eval_schedule;         /* offset 40:  HYQ_DQE_EVAL_* (default HYQ_DQE_EVAL_PROGRESSIVE)    */
    int32_t  group_commuting;       /* offset 44:  0 | 1 QWC cliques when shots_per_group > 0 (def 1)   */
    int32_t  fold;                  /* offset 48:  odd >= 1 native gate-folding factor (default 1)      */
    int32_t  stall_rounds;          /* offset 52:  >= 1 consecutive tol hits to stop early (default 2)  */
    int32_t  measure_ancilla_jumps; /* offset 56:  0 (def, ReadoutFix(n_sys)-safe) | 1 (<(I-Z_anc)/2>)  */
    int32_t  reserved;              /* offset 60:  explicit LP64 pad (always 0)                         */
    double   tau;                   /* offset 64:  dissipative step size tau > 0 (default 1.0)          */
    double   gap_est;               /* offset 72:  Delta > 0 (0.0 => auto max(0.1, 0.25 * ||H_nid||_1)) */
    double   spec_bound;            /* offset 80:  ERF a or GAUSS omega_0 > 0 (0.0 => auto 2*||H_nid||_1)*/
    double   filter_sigma;          /* offset 88:  sigma > 0 (0.0 => auto 0.22*Delta ERF, 0.35*Delta G) */
    double   quad_s_max;            /* offset 96:  S_max > 0 (0.0 => auto 3.0 / sigma)                  */
    double   energy_tol;            /* offset 104: PROGRESSIVE rel tol >= 0 (default 0.0 = disabled)    */
    uint64_t shots_per_group;       /* offset 112: 0 => exact HYQ_AVERAGES; > 0 => QWC shot sampling    */
    uint64_t seed;                  /* offset 120: SplitMix64 request_id seed (default 1)               */
} hyq_dqe_lindblad_options;

/* LP64 layout: 8 + 10*4 + 3*8 + 2*8 = 88 bytes exact, zero implicit compiler padding */
typedef struct {
    size_t   struct_size;           /* offset 0:  sizeof(hyq_dqe_local_options) == 88 on LP64           */
    int32_t  sweeps;                /* offset 8:  >= 1 passes over B non-id terms (def 2; if max_steps=0)*/
    int32_t  max_steps;             /* offset 12: 0 => sweeps * B; > 0 => exact S ancillas (n + S <= 62)*/
    int32_t  kick_kind;             /* offset 16: HYQ_DQE_KICK_* (default HYQ_DQE_KICK_CYCLE_SUPPORT)   */
    int32_t  weight_proportional;   /* offset 20: 0 | 1 eps_b = strength * |c_b|/max|c| (default 1)     */
    int32_t  sort_by_weight;        /* offset 24: 0 | 1 descending |c_b| order (default 1)              */
    int32_t  eval_schedule;         /* offset 28: HYQ_DQE_EVAL_* (default HYQ_DQE_EVAL_PROGRESSIVE)     */
    int32_t  group_commuting;       /* offset 32: 0 | 1 QWC cliques when shots_per_group > 0 (def 1)    */
    int32_t  fold;                  /* offset 36: odd >= 1 native gate-folding factor (default 1)       */
    int32_t  stall_rounds;          /* offset 40: >= 1 consecutive tol hits to stop early (default 2)   */
    int32_t  measure_ancilla_jumps; /* offset 44: 0 (def, ReadoutFix(n_sys)-safe) | 1 (<(I-Z_anc)/2>)   */
    double   strength;              /* offset 48: weak-measurement click prob in (0, 1] (default 0.5)   */
    double   cooling_decay;         /* offset 56: >= 0 per-sweep decay (default 0.0)                    */
    double   energy_tol;            /* offset 64: PROGRESSIVE rel tol >= 0 (default 0.0 = disabled)     */
    uint64_t shots_per_group;       /* offset 72: 0 => exact HYQ_AVERAGES; > 0 => QWC shot sampling     */
    uint64_t seed;                  /* offset 80: SplitMix64 request_id seed (default 1)                */
} hyq_dqe_local_options;

typedef struct {
    double   energy;        /* <H x I_anc> expectation value */
    double   energy_var;    /* variance of <H x I_anc> (0.0 when shots_per_group == 0) */
    double   anc_jump_rate; /* <(I - Z_{N-1})/2> in [0, 1] if measured, else -1.0 */
    int32_t  total_qubits;  /* circuit->nqubits (n_sys + ancillas_used) */
    uint32_t flags;         /* OR of consumed hyq_result.flags */
    hyq_cost cost;          /* backend cost of the single request */
} hyq_dqe_round_value;

void hyq_dqe_lindblad_options_init(hyq_dqe_lindblad_options *opts);
void hyq_dqe_local_options_init   (hyq_dqe_local_options *opts);

/* Owned, content-hashed, parameter-free (nparams == 0) circuit builders.
   - init_circuit == NULL prepares |0...0> on qubits 0..nqubits-1; when non-NULL, init_circuit->nqubits must equal
     nqubits, and init_theta (NULL iff init_circuit->nparams == 0) is bound into constant angles (HYQ_E_NUMERIC if
     any bound angle is non-finite, Trap #48).
   - couplings == NULL (with n_couplings == 0) uses the default 3*nqubits interleaved 1-local Pauli pool
     {Z_0, X_0, Y_0, Z_1, X_1, Y_1, ...}. Non-NULL couplings require n_couplings >= 1 valid non-identity Hermitian
     observables on nqubits.
   - round_upto in 0..opts->rounds (0 => nqubits-wide bound init_circuit; r => (nqubits + r)-qubit unrolled circuit).
   - steps_upto in 0..S_total (0 => nqubits-wide bound init_circuit; s => (nqubits + s)-qubit unrolled circuit). */
int hyq_dqe_lindblad_circuit_new(int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                                 const hyq_observable *H, const hyq_observable *couplings, size_t n_couplings,
                                 const hyq_dqe_lindblad_options *opts, int32_t round_upto,
                                 hyq_owned_circuit **out);

int hyq_dqe_local_circuit_new   (int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                                 const hyq_observable *H, const hyq_dqe_local_options *opts, int32_t steps_upto,
                                 hyq_owned_circuit **out);

/* One-request evaluator of <H x I_anc> (and optional last-ancilla jump probability <(I - Z_{N-1})/2> when
   measure_last_ancilla == 1 and cooled_circuit->nqubits > n_sys) on any hyq_backend. */
int hyq_dqe_eval_round          (const hyq_circuit *cooled_circuit, int32_t n_sys, const hyq_observable *H,
                                 hyq_backend *backend, uint64_t shots_per_group, int32_t group_commuting,
                                 int32_t fold, int32_t measure_last_ancilla, uint64_t request_id,
                                 hyq_dqe_round_value *out);

/* Algorithm constructors (all inputs deep-copied; NULL on invalid arguments).
   Report contract: values = [E_final] (nvalues == 1), error = sqrt(Var E_final) when sampled else |E_final - E_prev|
   (0.0 if 1 checkpoint), problem_size = 2^nqubits, quantum_size = 2^(nqubits + max_ancillas_evaluated). */
hyq_alg *hyq_dqe_lindblad_new   (int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                                 const hyq_observable *H, const hyq_observable *couplings, size_t n_couplings,
                                 const hyq_dqe_lindblad_options *opts);

hyq_alg *hyq_dqe_local_new      (int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                                 const hyq_observable *H, const hyq_dqe_local_options *opts);

/* Borrowed trajectory arrays of length *npoints_out (valid until next feed() or destroy()).
   Optional output pointers (ancillas_out, energies_out, variances_out, jump_rates_out) may be NULL.
   ancillas_out[k] is the number of bath ancillas at checkpoint k (0, 1, ..., R in Mode A; 0, B, 2B, ..., S in Mode B);
   jump_rates_out[k] is <(I - Z_{n + anc - 1})/2> when measure_ancilla_jumps == 1 and anc > 0, else -1.0. */
int hyq_dqe_history             (const hyq_alg *alg, size_t *npoints_out, const int32_t **ancillas_out,
                                 const double **energies_out, const double **variances_out,
                                 const double **jump_rates_out);

/* Owned copy of the cooled circuit at checkpoint_index (0..ncheckpoints-1; -1 => lowest-energy evaluated checkpoint,
   or the final target checkpoint if no feed() has completed yet). Free with hyq_owned_circuit_destroy. */
int hyq_dqe_circuit             (const hyq_alg *alg, int32_t checkpoint_index, hyq_owned_circuit **out);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_DQE_H */
```

### 4.2 Constructor Validation, Checkpoints & Error-Code Semantics

1. **Argument checks (`HYQ_E_ARG` in builders/evaluators; `NULL` in `*_new` constructors):**
   - `opts != NULL` requires `opts->struct_size == sizeof(*opts)` (`opts == NULL` uses `*_options_init` defaults).
   - `1 <= nqubits <= HYQ_DQE_MAX_QUBITS`, `H != NULL`, `H->nterms >= 1`, `H->terms != NULL`, all `(x | z) < (1ULL << nqubits)`, all `coeff` finite with `2.0 * coeff` finite on merged non-identity terms (`Trap #19`, `#48`).
   - Merged $H$ MUST have at least `1` non-zero non-identity Pauli term (`B >= 1`); a purely trivial identity Hamiltonian $H = c_I I$ has zero Bohr transitions / zero local projectors and is rejected cleanly (`HYQ_E_ARG` / `NULL`) rather than dividing by `||H_nid||_1 == 0` (`Trap #30`).
   - Mode A: `rounds >= 1`, `nqubits + rounds <= HYQ_DQE_MAX_QUBITS`, `filter_kind in {1, 2}`, `0 <= quad_order <= HYQ_DQE_MAX_QUAD_ORDER` (and if `quad_order == 0`, computed `N_q,auto <= HYQ_DQE_MAX_QUAD_ORDER`, else reject — never silently alias!), `split_order in {1, 2}`, `trotter_order in {1, 2}`, `trotter_steps_ds >= 1`, `dilation_substeps >= 1`, `tau > 0 && isfinite(tau)`, `gap_est >= 0`, `spec_bound >= 0`, `filter_sigma >= 0`, `quad_s_max >= 0`, `energy_tol >= 0`, `stall_rounds >= 1`, `fold >= 1 && (fold & 1) == 1`, boolean switches in `{0, 1}`. For `ERF`, require resolved `b = 0.55 * Delta < a` (auto `a = max(2.0 * ||H_nid||_1, 1.5 * Delta)` so `a > b` always holds!).
   - Mode B: `sweeps >= 1`, `max_steps >= 0`, total steps `S = (max_steps > 0 ? max_steps : sweeps * B)` checked for `int32_t` overflow and `1 <= S` with `nqubits + S <= HYQ_DQE_MAX_QUBITS`, `0.0 < strength <= 1.0`, `cooling_decay >= 0.0`, `kick_kind in {1, 2}`.
2. **Checkpoint granularity in Mode A vs. Mode B:**
   - **Mode A:** Checkpoints $k = 0, 1, \dots, R$ correspond to $0, 1, \dots, R$ cooling rounds (`ancillas = k`).
   - **Mode B:** Checkpoints $k = 0, 1, \dots, K$ stand at sweep boundaries `ancillas = min(k * B, S)` (e.g., $0, B, 2B, \dots, S$, so `PROGRESSIVE` issues $K + 1 = \lceil S / B \rceil + 1$ requests rather than $S + 1$ micro-requests!).

### 4.3 `hyq_alg` State Machine, `hyq_run` Budget Compliance & Tail-Width Invariant

- **Request ID seeding (`Trap #8`):** Request $q$ (`0, 1, ...`) sets `req.id = hyq__gr_mix(seed ^ (0xD0E1600000000000ULL + (uint64_t)q))` (clamped $\ge 1$) so shot draws are statistically independent across progressive rounds while reproducible from `seed`.
- **QWC Tail-Width Invariant (`CRITICAL`):** Both `core/src/ref_sim.c` (line 176) and `sim/src/hyq_sim.cpp` require `item.tail->nqubits == item.circuit->nqubits`. Because checkpoint $k$ has width $N_k = n + \text{anc}_k$, QWC clique masks `(gmx[c], gmz[c])` are computed once on $n$ system qubits, and for each evaluated checkpoint width $N_k$ with `shots_per_group > 0`, `hyq__ex_tail(N_k, gmx[c], gmz[c], -1, 0, &tail)` builds an $N_k$-qubit content-hashed basis tail!
- **`measure_ancilla_jumps` at zero extra cost:** When `measure_ancilla_jumps == 1` and $\text{anc}_k > 0$, clique item `0` (`shots > 0`) or the single direct item (`shots == 0`) sets `nobs = 2`, where `obs[0]` is `<H_clique_0>` (or `<H_direct>`) and `obs[1]` is the 1-term observable $+1.0 \cdot Z_{N_k - 1}$ (`x = 0, z = 1ULL << (N_k - 1)` — already diagonal because `gmx[0] | gmz[0] < (1ULL << n)` never rotates bit $N_k - 1 \ge n$!). Then `jump_rate = 0.5 * (1.0 - r->mean[1])`, clamped to `[0.0, 1.0]` only on `EXACT | NOISELESS` replies (`Trap #34`).
- **`hyq_run` `quote` & early stopping:** In `PROGRESSIVE` mode, `next()` emits one checkpoint's items at a time; `hyq_run` calls `backend->quote` before running it and halts cleanly (`HYQ_E_BUDGET`) if the next round would exceed `max_circuits`, `max_shots`, or `max_seconds`, leaving interim `report()` and `hyq_dqe_history()` valid over all completed rounds!

### 4.4 Mandatory Trap Compliance & `_tools/check_boundaries.py` Update

| Trap | DQE Enforcement in `alg/src/dqe.c` & `py/hyq/dqe.py` |
|---|---|
| `#8` | Request IDs mixed with `(seed, step_idx)` via SplitMix64; zero reused shot landscapes. |
| `#9` | `fold` defaults to `1` (ZNE off by default). |
| `#19` | Strict `0 <= q < nqubits` and `(x \| z) < (1ULL << nqubits)` checks with `nqubits <= 62` shift guard. |
| `#20` / `#31` | Check `rep != NULL`, `rep->request_id == req.id`, `rep->nitems == req.nitems`, `r->status >= 0`, `r->mean != NULL`, `(shots > 0 ? r->var != NULL && r->var[o] >= 0 : 1)`, and `isfinite` on every mean/var (`HYQ_E_BACKEND` / `HYQ_E_NUMERIC`). |
| `#30` | Reject `||H_non_id||_1 == 0` (`HYQ_E_ARG`); guard `s == 0` removable `sinc` limit (`|s| < 1e-12`); guard `|w_j| == 0` (`atan2(0, 0)` skipped). |
| `#35` / `#39` / `#49` | All circuits built through `hyq_owned_circuit_new`: unused `a[1..2]` scrubbed to `param = -1`, `-0.0 -> +0.0`, ASLR-free content-hashed `id` in `[1, UINT64_MAX - 3]`. |
| `#38` / `#47` | `_layout_check()` verifies C `sizeof` == `ctypes.sizeof` (`128` and `88` bytes); `bool` rejected on integer fields; integers range-checked; borrow-counted handles. |
| `#40` | Mandatory Nyquist step check `ds <= 2*pi / (W_est + omega_max + 3.5*sigma)` for `quad_order == 0`. |
| `#42` | All items use `HYQ_AVERAGES` (`ReadoutFix`-compatible); `measure_ancilla_jumps` defaults to `0` so `ReadoutFix(..., n_sys)` never sees bit `>= n_sys`. |
| `#48` | Reject non-finite `2.0 * coeff`, bound `init_theta` angles, Trotter angles `2.0 * c_t * delta`, and jump angles `2.0 * eta * |w_j| * d_u` with `HYQ_E_NUMERIC`. |

**`_tools/check_boundaries.py` Strike Update (`r026a`):**
1. Add explicit header check for `include/hyq/dqe.h`: allowed `#include`s strictly `{"core.h", "primitives.h"}`.
2. Add `"dqe.h"` to `FORBIDDEN_INCLUDES["core"]`, `FORBIDDEN_INCLUDES["opt"]`, `FORBIDDEN_INCLUDES["sim"]`, `FORBIDDEN_INCLUDES["compile"]`, `FORBIDDEN_INCLUDES["cal"]`, and `ISING_FORBIDDEN_HEADERS`.

---

## 5. Python Wrapper (`py/hyq/dqe.py`), Examples & Docs Scope (`r026b` & `r026c`)

### 5.1 Stdlib `ctypes` Bindings (`py/hyq/dqe.py` & `py/hyq/__init__.py`)

Mirroring `py/hyq/adaptive.py` and `py/hyq/excited.py` (stdlib-only `ctypes`, zero `numpy` dependency):
- `HAVE_DQE_SYMBOLS` runtime symbol probe + `_layout_check()` verifying `HyqDqeLindbladOptions` (`128` B) and `HyqDqeLocalOptions` (`88` B) against `hyq_dqe_*_options_init`.
- Classes & helpers re-exported in `py/hyq/__init__.py`:
  - `DQELindblad(nqubits, H, init_circuit=None, init_theta=None, couplings=None, filter="erf", split="strang", eval_schedule="progressive", **options)` (subclass of `Algorithm`, with `.history() -> List[Tuple[int, float, float, float]]` returning `(ancillas, energy, variance, jump_rate)` and `.circuit(checkpoint=-1) -> OwnedCircuit`).
  - `DQELocal(nqubits, H, init_circuit=None, init_theta=None, kick="cycle_support", eval_schedule="progressive", **options)` (subclass of `Algorithm`, `.history()`, `.circuit(checkpoint=-1) -> OwnedCircuit`).
  - `dqe_lindblad_circuit(...) -> OwnedCircuit`, `dqe_local_circuit(...) -> OwnedCircuit`, and `dqe_eval_round(circuit, n_sys, H, backend, ...) -> dict`.
- Because `.circuit()` and `dqe_*_circuit()` return standard `OwnedCircuit` objects (`py/hyq/primitives.py`), they work out of the box with `hyq.CircuitTap`, `hyq.draw(..., fmt="ascii" | "svg")`, `hyq.ZNE`, `hyq.ReadoutFix`, `hyq.QSE`, and `py/hyq/providers/`.

### 5.2 Demo Script Contract (`examples/dqe_cooling_demo.py`, `r026b`)

Must run cleanly under stdlib Python on `Air` CPU (`HYQ_USE_GPU=0`) and on `laptop-01` `RTX 3050 Ti` (`HYQ_USE_GPU=1` via `hyq.gpu_available()`):
1. **Zero-overlap cooling showcase:** 2Q TFIM & 3Q frustrated XXZ triangle initialized in the exact highest excited eigenstate ($F_{\text{init}} = 0.0000$), showing per-round energy curve $E_0 \dots E_R$, bath jump witness $p_{\text{jump}}(r) \searrow 0$, equal-budget unfiltered bath control (`Trap #2`), and ASCII `hyq.draw` of a 1-round `DQELocal` circuit.
2. **Mode A vs. Mode B comparison:** Frustration-free ferromagnetic Ising chain (both Mode A and 3-op Mode B reach $E_0$) vs. frustrated 3Q XXZ triangle / 4Q $J_1$–$J_2$ Majumdar–Ghosh chain (Mode B pre-cools to frustration floor; Mode A cools past the floor toward $E_0$).
3. **Noisy hardware resilience & GPU parity:** Noisy `PTM_PAULI` / `SUPEROP_2N` / `TRAJECTORIES` cooling curve under `hardware_configs/` calibration showing bounded steady-state floor vs. noiseless curve, with CPU vs. CUDA `RTX 3050 Ti` parity (`<= 1e-11` on `SV`/`PTM`/`SO`).

### 5.3 Pedagogy, System Map & Jupyter Tutorial Scope (`r026c`)

1. **Wiki Chapter `14` (`wiki/14-dissipative-quantum-eigensolver.md`) & `wiki/CONTEXT.md` roadmap update:** Physical intuition (open-system bath cooling vs. variational optimization), Stinespring unrolled ancillas, why $\hat{f}(0) = 0$ and Nyquist $\Delta s$ matter, 1Q worked trigonometry example, Cubitt weak measurements & frustration floors, noise-resilience fixed-point math, and runnable Python snippets.
2. **Glossary & ICM System Map:** New glossary card(s) (`glossary/dissipative-quantum-eigensolver.md` + `glossary/CONTEXT.md`) and ABI map card `map/objects/abi/hyq-dqe.md` (+ `map/effects/` blast-radius link).
3. **Verified Jupyter Notebook `4.16` (`wiki/jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb`):** Executed end-to-end (`0` cell errors, figures saved, `HYQ_USE_GPU=1` verified on `laptop-01`), benchmarking Mode A, Mode B, `VarQITE`, and `VQE` (warm-started from DQE!) across zero-overlap, frustrated $J_1$–$J_2$, and noisy mitigated regimes.

---

## 6. Strict Quantitative Kill Gates & Open Red-Team Questions for Claude Opus

### 6.1 Quantitative Physics & Algorithmic Kill Gates (`r026a` & `r026b`)

- **`G1` — Exact Classical Matrix-Exponential / Kraus Referee Gate (`test_dqe.c`, test-only oracle):**
  - On `1Q` Anchor 1 & Anchor 2 (§2.8), circuit fidelity and energy match §2.8 analytical/16-digit values to **`<= 1e-12`** (when $H$ has commuting terms, $m_G$ large or single node) and match the exact `5`-point Strang matrix product to **`<= 1e-12`**.
  - On `n = 1..3` random non-commuting Pauli Hamiltonians, `DQELocal` $S$-step circuit expectations on `ref_sim` / `NATIVE_SV` / `PTM_PAULI` / `SUPEROP_2N` match explicit host $2^n \times 2^n$ Kraus iteration $\rho \mapsto W_0\rho W_0^\dagger + W_1\rho W_1^\dagger$ to **`<= 1e-12`** (zero Trotter error in Mode B!).
  - On `n = 2` non-commuting TFIM, `DQELindblad` (`HYQ_DQE_SPLIT_STRANG`) reduced density-matrix error $\|\rho_{\text{circuit}}(\tau) - \mathrm{Tr}_a(e^{-i\sqrt{\tau}G_Q}(\rho\otimes|0\rangle\langle 0|)e^{+i\sqrt{\tau}G_Q})\|_F$ scales empirically as **$O(\tau^2)$** (halving $\tau$ reduces single-step error by `>= 3.7x` once `trotter_steps_ds` resolves $\Delta s$), while `HYQ_DQE_SPLIT_FIRST` scales as $O(\tau)$.
- **`G2` — Zero-Overlap Orthogonal Initial-State Cooling Gate:**
  - Starting from an exact orthogonal excited eigenstate with **$|\langle\psi_0|\psi_{\text{init}}\rangle|^2 \le 10^{-30}$** (`2Q` asymmetric TFIM highest excited eigenstate prepared via `hyq_prep_amplitudes_new`, $E_{\text{init}} = +1.76491, E_0 = -1.76491$), `DQELindblad` ($R \le 6$ rounds, $N \le 8$) MUST achieve ground-state fidelity **`F_gs >= 0.80`** and close **`>= 92%`** of the spectral energy range $(E_{\text{init}} - E_R)/(E_{\text{init}} - E_0) \ge 0.92$, while beating the equal-budget unfiltered bath control by **`>= 1.40`** energy units.
- **`G3` — Frustrated Hamiltonian Cooling Gate (`3Q` XXZ Triangle & `4Q` $J_1$–$J_2$ Majumdar–Ghosh Chain):**
  - **3Q Frustrated XXZ Triangle** ($H = \sum_{(i,j)\in\triangle} (0.5 X_i X_j + 0.5 Y_i Y_j + 0.4 Z_i Z_j) + 0.2\sum_i Z_i$, degenerate doublet $E_0 = -1.60$, zero-overlap $E_{\text{init}} = +1.80$): `DQELindblad` ($R = 6, N = 9$) achieves ground-subspace fidelity **`F_gs >= 0.85`** and **`E_6 <= -1.48`** (`>= 96%` of spectral span closed!).
  - **4Q Frustrated $J_1$–$J_2$ Heisenberg Chain** ($J_1 = 0.5, J_2 = 0.25$, $E_0 = -3.00$, Néel $|0101\rangle$ $E_{\text{init}} = -1.00$): `DQELindblad` ($R = 6, N = 10$, default `{Z, X, Y}` pool) achieves **`E_6 <= -2.45`** and ground-subspace fidelity **`F_gs >= 0.70`**; also verify `6Q` TFIM / $J_1$–$J_2$ ($R = 4, N = 10$) runs cleanly with monotonic energy reduction across rounds.
  - **Mode B Frustration-Free vs. Frustrated Contrast Gate:** Verify `DQELocal` reaches **`|E - E_0| <= 1e-3`** on a 3Q/4Q frustration-free ferromagnetic Ising/stabilizer system from an orthogonal excited bitstring, and pre-cools the frustrated 3Q triangle by **`>= 70%`** of $(E_{\text{init}} - E_0)$ before stabilizing at its documented frustration floor above Mode A.
- **`G4` — Shot-Sampled, Budget-Quoted & Early-Stopping Gate:**
  - `shots_per_group > 0` (`20,000` shots/clique) agrees with `shots_per_group == 0` within **`3.5 * report.error`**, carries **`(report.flags & HYQ_FLAG_EXACT) == 0`**, respects `hyq_budget` (`HYQ_E_BUDGET` pre-flight stop via `quote`), and stops early (`converged == 1`) when `energy_tol` triggers.
- **`G5` — Multi-Backend Noisy Simulation, Mitigation & CUDA `RTX 3050 Ti` Gate (`r026a`/`r026b`):**
  - Cross-engine parity on `N <= 10` (`NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, and `RTX 3050 Ti` GPU `SV`/`PTM`/`SO` **`<= 1e-11`**; `TRAJECTORIES` within `4 sigma`).
  - Under realistic depolarizing + $T_1/T_2$ device calibration (`hardware_configs/`), verify contractive noise resilience (starting from an excited state, noisy DQE cools substantially below $E_{\text{init}}$ and stabilizes at a bounded steady-state floor rather than drifting monotonically to $c_I = \mathrm{Tr}(H)/2^n$), and benchmark `hyq_zne_new` + `hyq_readout_fix_new` composition (`measure_ancilla_jumps == 0` compatibility with `n_sys`-wide `ReadoutFix` explicitly tested!).

### 6.2 Engineering, Sanitizer & Hygiene Kill Gates (`r026a`–`r026c`)

- **`G6` — Sanitizers & Memory Safety:** `0` warnings under `-std=c99 -Wall -Wextra -Werror -pedantic`; ASan + UBSan + LSan `0` errors / `0` leaks on `laptop-01` & `laptop-02`; UBSan + Guard Malloc clean on `Air`; `compute-sanitizer --tool memcheck` `0` errors / `0` bytes leaked on `laptop-01` `RTX 3050 Ti` (never touch `snellius`!).
- **`G7` — Firewalls & Links:** `python3 _tools/check_boundaries.py` `pass` (zero forbidden `#include`s, zero sibling `qising` coupling, zero banned domain nouns), `python3 _tools/links.py` `0` broken links, frozen `HYQ_ABI = 3` headers `git diff` empty.

### 6.3 Explicit Adversarial Red-Team Challenge List for Claude Opus ("The Hitman")

During `02_strike` implementation and our reciprocal `03_polemos` audit, Opus is explicitly invited to stress-test, challenge, and try to break the following 8 design assumptions:

1. **Coherent Trotter Error vs. Lindbladian $O(\tau^2)$ Step Error Crossover:** At large filter resolution ($S_{\max} \propto \Delta^{-1}$), does Trotter error $O(N_q \Delta s^3 \|[H_a, [H_b, H_c]]\|)$ in $U_{\Delta s}$ shift the effective Floquet spectrum $\tilde{H}_{\text{eff}}$ enough to misalign $\hat{f}(\tilde{E}_k - \tilde{E}_l)$ from true eigenvalues $E_k$ when `trotter_steps_ds == 1`? Test whether `trotter_steps_ds` needs an automatic norm-aware floor `max(1, ceil(||H_nid||_1 * ds / 1.5))` when `trotter_steps_ds == 0` or `1`!
2. **Hermitian Conjugate & Time-Order Sign Traps in $G$ and $V_j(\eta)$:** Double-check both matrix-order vs. circuit-time-order signs in $\mathrm{RZ}_a(-\varphi_j) \to \mathrm{PAULI\_ROT}(X_a \otimes P, 2\eta|w_j|d_u) \to \mathrm{RZ}_a(+\varphi_j)$ AND the boundary-walk asymmetry between `SPLIT_STRANG` (pre-walk $(U_{\Delta s}^\dagger)^{N_q}$, post-walk $(U_{\Delta s})^{N_q}$) vs. `SPLIT_FIRST` (BOTH pre-walk and post-walk are $(U_{\Delta s}^\dagger)^{N_q}$!). One flipped sign turns cooling into active heating toward $|\psi_{\max}\rangle$!
3. **Multi-Term Non-Commuting Coupling Operators $A^{(r)}$ ($L_A > 1$):** When a caller passes a custom multi-Pauli Hermitian observable $A^{(r)} = \sum_u d_u P_u^{(A)}$, note that $(X_a \otimes P_u)$ and $(X_a \otimes P_v)$ **COMMUTE** when $P_u, P_v$ **COMMUTE** (`(X_a P_u)(X_a P_v) = I_a \otimes P_u P_v`!), and **ANTI-COMMUTE** when $P_u, P_v$ **ANTI-COMMUTE**! Verify that Strang splitting inside $V_j(\eta)$ preserves $O(\tau^2)$ reduced-state accuracy for non-commuting custom $A^{(r)}$.
4. **Quadrature Truncation Gibbs Ringing vs. Nyquist Aliasing at Small `quad_order`:** If a caller manually forces a small `quad_order` (e.g., `quad_order = 3`) on a wide-spectrum Hamiltonian where $\Delta s > \Delta s_{\text{Nyquist}}$, the $m = -1$ alias lands inside $[0, +W_H]$ and actively heats $|\psi_0\rangle \to |\psi_{\max}\rangle$. Decide during `02_strike` whether manual `quad_order > 0` violating strict Nyquist should be allowed (for expert experimentation) or clamped/flagged!
5. **Rabi Over-Rotation at Large $\tau$ ($\sqrt{\tau}\|K_Q\|_2 > \pi/2$):** For multi-term $A^{(r)}$ with large $\|A^{(r)}\|_1$, $\sqrt{\tau}\sigma_{\max}(K_Q)$ can exceed $\pi$, causing $\sin^2(\sqrt{\tau}|K|)$ to wrap past $1$ back toward $0$. Stress-test large-coeff `couplings` and verify no `NaN`/overflow occurs (`Trap #48`).
6. **Exponential Hilbert-Space Scaling of Unrolled Ancillas ($2^{n+M}$) vs. Future Hardware Reset:** Challenge our `N = n + M` budget on `Mode B` when $H$ has $B \ge 25$ Pauli terms (e.g., 6Q $J_1$–$J_2$ has $B = 27$ terms, so even `1` full sweep of `DQELocal` needs $N = 6 + 27 = 33$ qubits, exceeding `26Q` statevector simulators unless `max_steps` caps $S \le 20$!). Ensure `DQELocal` error messages clearly report `nqubits + S > 62` (and backend `HYQ_E_UNSUPPORTED` / `HYQ_E_MEMORY` propagates cleanly when $N > 26$).
7. **Cubitt Local-Block Limit Cycles on Frustrated Triangles:** Verify whether deterministic term ordering in `DQELocal` creates a small periodic intra-sweep energy oscillation across the 3 frustrated triangle edges (so checkpointing at sweep boundaries $B, 2B, \dots$ is monotonic while step-by-step intermediate energies ripple).
8. **Shot-Noise Cost of `PROGRESSIVE` Energy Curves vs. `FINAL_ONLY`:** Evaluating all $R + 1$ checkpoints in `PROGRESSIVE` mode multiplies total QPU shot cost by $(R + 1)\times$ compared to `FINAL_ONLY` (which jumps straight to round $R$ in 1 request). Verify that `HYQ_DQE_EVAL_FINAL_ONLY` and `HYQ_DQE_EVAL_PROGRESSIVE` produce bit-identical `E_final` on exact backends and statistically consistent estimates under shot budgets.
