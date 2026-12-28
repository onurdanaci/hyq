---
title: "Proposal 027: Phase 17 Horizontal Circuit Cutting & Entanglement Forging Blueprint"
description: "Purely additive include/hyq/cut.h (HYQ_ABI = 3 untouched): IBM Entanglement Forging (Schrodinger, Heisenberg, Jacobi) and Leiden Multi-Block Gate Cutting (CPM, SPM, PSD Violation Detector, Murris Homotopy Optimizer)"
status: proposed
header: "include/hyq/cut.h"
---

# Proposal 027 — Phase 17 Engineering Blueprint: Horizontal Circuit Cutting & Entanglement Forging (`include/hyq/cut.h`)

**Author:** Chief Quantum Algorithms & Systems Architect (`carbon`, Gemini Carbon High)  
**Target Phase:** Phase 17 (`r027a`–`r027d`)  
**Frozen ABI Baseline:** `HYQ_ABI = 3` (`include/hyq/core.h`, frozen at `r001/04_aufhebung`), sibling `QISING_ABI = 1` untouched  
**Verdict:** `ABI_BLOCKER_DETECTED: NO` — zero edits to frozen headers (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) or `py/hyq/_abi.py`

---

## 1. Executive Architecture & `HYQ_ABI = 3` Compatibility Assessment

### 1.1 Architectural Objective: Running $n$-Qubit Hybrid Workflows Across $K$ Small Registers

Phase 17 equips `hyq` with **horizontal quantum circuit partitioning**—executing an $n$-qubit hybrid algorithm (such as an 8-qubit VQE, VQLS, Real-Time Quantum Krylov solver, or QAOA Max-Cut instance) exclusively on sub-circuits of width $n_{\text{exec}} \le \max_k n_k + 1 \ll n$ (e.g., `2Q`–`5Q` registers on a single small QPU such as 5-qubit `ibmq_ourense`, or multiplexed in parallel across $K \ge 2$ small cloud QPUs / CUDA simulators) and reconstructing global expectation values and cross-state matrix elements in C99.

Two complementary, mathematically distinct horizontal partitioning paradigms are unified under one purely additive C99 header `include/hyq/cut.h` (`25` C function exports, `7` zero-padding LP64 structs):

1. **Track (a) — IBM Entanglement Forging** (*Eddins, Motta, Gujarati, Bravyi, Mezzacapo, Hadfield & Sheldon, PRX Quantum 3, 010309 (2022) / `arXiv:2104.10220` + optional lazy `ffsim` interop*):
   - **Ansatz-level bipartite forging ($2N \to N + N$):** Represents a $2N$-qubit correlated state across two $N$-qubit spin or subsystem sectors $(A, B)$ via its Schmidt expansion $|\psi\rangle = (U(\theta_A) \otimes V(\theta_B)) \sum_{n=0}^{k-1} \lambda_n |b_n\rangle_A |b_n\rangle_B$ ($1 \le k \le 64$).
   - **Zero ancilla overhead:** Every sub-circuit acts strictly on $N$ qubits (e.g., $8\text{Q} \to 4\text{Q}$).
   - **Dual physical pictures:** Implements both **Schrödinger-picture forging** (Eqs. 2–3, `HYQ_AVERAGES`, QWC-grouped, compatible with `hyq_zne_new` and `hyq_readout_fix_new(N)`, supporting both `SM.3` ladder-`CX` $|\phi^p_{b_n b_m}\rangle$ superpositions and zero-`CX` $4^{d_{n,m}}$ product-state initializations) and **Heisenberg-picture forging** (`SM.2` Eqs. 6–21, Lemmas 1–2, forward-backward $U^\dagger W U$ Born transitions on $N$ qubits with $O(1/\epsilon^2)$ shot variance independent of $N$ and $\|\lambda\|_1$ when $U$ is real orthogonal and $V = U$).
   - **Exact classical Schmidt solver & interacting hop fabric:** Embeds `SM.10` Eq. 32 normalized real-symmetric Jacobi diagonalization of the $k \times k$ forged matrix $h_{nm}$ at every outer variational evaluation, paired with Eddins Eq. 5's number-preserving **Hop Gate** $h(\varphi) = G(\varphi)\,\mathrm{CZ}$ (whose $-1$ phase on $|11\rangle$ breaks $SO(4) \subset SO(6)$ free-fermion integrability on 4-mode sectors).

2. **Track (b) — Leiden Multi-Block Gate Cutting & Circuit Partitioning** (*Marshall, Gyurik & Dunjko `arXiv:2203.13739`; Marshall, Tura & Dunjko `arXiv:2303.13422`; Casper A. Murris, Leiden University MSc Thesis, June 4, 2023*):
   - **Arbitrary multi-cut & multi-block circuit partitioning ($2 \le K \le 32$ blocks, $k_{\text{cuts}} \ge 1$ cut gates):** Cuts *any* existing $n$-qubit `hyq_circuit` across $K$ horizontal wire blocks $B_0 \sqcup B_1 \sqcup \dots \sqcup B_{K-1} = \{0, \dots, n-1\}$ (e.g., `4Q + 4Q`, `3Q + 3Q + 2Q`, or `2Q + 2Q + 2Q + 2Q`) by decomposing every cross-block multi-qubit gate (`HYQ_CZ`, `HYQ_CX`, `HYQ_RZZ`, `HYQ_ECR`, `HYQ_SWAP`, and multi-block `HYQ_PAULI_ROT`) into its exact unitary operator-Schmidt sum of rank $S_g \in \{2, 4\}$, yielding $T = \prod_{g=1}^{k_{\text{cuts}}} S_g$ global unitary branches.
   - **Cut-local Hadamard test (`Murris Appendix A`):** Diagonal pairs $(i, i)$ run on $n_k$ qubits (zero ancillas); off-diagonal interference pairs $(i, j)$ ($i < j$) run on $n_k + 1$ qubits controlling **only** the cut single-qubit insertions where $i_g \neq j_g$ (**never** controlling uncut 1Q or internal 2Q gates, emitting **zero** Toffolis and **1** two-qubit ancilla gate per differing cut wire).
   - **CPM, SPM & Variational-Bound Safety (`Murris Ch. 3 & Appendix B`):** Supports the exact **Circuit Partition Model (`CPM`)** ($I = [T] \times [T]$), **Subset Partition Models (`SPM`)** (`SPM_DIAG`, `SPM_CROSS`, `SPM_CUSTOM`), and a non-exponential $T \times T$ Gram-factorized trace-operator detector (`hyq_cut_check_trace_psd`) that computes the exact nonzero spectrum of $M^{\tilde{I}}(\theta)$ to flag indefinite subsets before they violate $\langle H \rangle_{\tilde{I}} \ge \lambda_0(H)$.
   - **Multi-block barren-plateau optimizers (`Murris Ch. 4`):** Implements cyclic block-coordinate optimization over blocks $\alpha \in \{0, \dots, K-1\}$ with cached complement products $C_{l,\alpha} = \prod_{k \neq \alpha} f_{l,k}(\theta_k)$ under **Sub-Cost** ($t = 1$), **Sign-Cost** ($t = 0$), and **Homotopy Cost** ($t : 0 \to 1$ after plateau-escape warmup sweeps).

```mermaid
flowchart TD
    IN["n-Qubit Hybrid Problem (H, A, cost_H, U(theta))"] --> TA["Track (a): IBM Entanglement Forging (2N -> N + N)"]
    IN --> TB["Track (b): Leiden Gate Cutting (n -> B_0 + ... + B_{K-1}, K = 2..32)"]
    TA --> TA1["Schrodinger (Eqs. 2-3): N-qubit |b_n> & |phi^p> or 4^d product preps"]
    TA --> TA2["Heisenberg (SM.2): N-qubit forward-backward U^dag W U Born transitions"]
    TA1 --> JAC["SM.10 Scale-Normalized k x k Jacobi Solver (h lambda = E lambda)"]
    TA2 --> JAC
    TB --> TB1["Operator-Schmidt Lowering (CZ, CX, RZZ, ECR, SWAP, PAULI_ROT; T = prod S_g)"]
    TB1 --> TB2["Block-Local Dedup + Appendix A Cut-Local Hadamard Test (n_k / n_k+1 qubits)"]
    TB2 --> TB3["CPM / SPM Stitcher + T x T Gram PSD Detector + Ch. 4 Homotopy Optimizer"]
    JAC --> MUX["Single hyq_backend (hyq_run) OR Multi-QPU Multiplexer (hyq_cut_run_multi / hyq_cut_mux_backend_new)"]
    TB3 --> MUX
```

### 1.2 Frozen `HYQ_ABI = 3` Contact-Point Audit (`ABI_BLOCKER_DETECTED: NO`)

Every interaction between Phase 17 and the frozen `HYQ_ABI = 3` contracts has been audited directly against `include/hyq/core.h`, `core/src/hyq_run.c`, `core/src/ref_sim.c`, and `core/src/wrappers.c`:

| Contact Point | Source Contract Verified | Phase 17 Compatibility & Design Resolution | Blocker? |
|---|---|---|---|
| Mixed-width sub-circuits in one `hyq_request` | `core/src/ref_sim.c` & `sim/src/hyq_sim.cpp`: each `hyq_item` carries its own `const hyq_circuit *circuit` (`circuit->nqubits`) | A single `hyq_request` batch legitimately mixes $n_k$-qubit diagonal items, $(n_k+1)$-qubit cut-local Hadamard items, and heterogeneous block widths (e.g., `3Q`, `4Q`, `2Q` in a `3+3+2` partition). Every simulator and `PythonQpuBackend` sizes each item from `item.circuit->nqubits`. | **NO** |
| Pre-execution budget enforcement in `hyq_run` | `core/src/hyq_run.c:52–108`: calls `backend->quote` (or sums `nitems` and overflow-checked `shots`) and aborts with `HYQ_E_BUDGET` *before* `backend->run` | Track (a) and Track (b) `hyq_alg` objects emit genuine sub-circuit `hyq_item`s in `next()`, so `hyq_run` quotes and bills the **actual** cut/forged sub-circuit count, shots, and 2Q gates automatically. Multi-backend `hyq_cut_run_multi` mirrors `core/src/hyq_run.c:52–168` line-for-line, quoting all $n_{\text{backends}}$ sub-requests before executing any backend. | **NO** |
| `hyq_readout_fix_new` on sub-circuits | `core/src/wrappers.c:1135–1168`: sets `valid_mask = qubit_mask(w->nqubits) & qubit_mask(circuit->nqubits)` and rejects `(pt->x \| pt->z) & ~valid_mask != 0` with `HYQ_E_ARG` | Track (a) Schrödinger forging runs $N$-qubit `HYQ_AVERAGES` items: `ReadoutFix(N)` works directly. Track (b) block $k$ runs $n_k$-qubit diagonal items and $(n_k+1)$-qubit Hadamard items measuring ancilla bit $n_k$ (`Z_{n_k} O_k`): wrapping with `ReadoutFix(max_k(n_k + (T_k > 1)))` (e.g., `ReadoutFix(5)` on 5Q `ibmq_ourense` for `4Q+4Q` cutting) satisfies `valid_mask` on both `4Q` (`0x0F`) and `5Q` (`0x1F`) items without error. Track (a) Heisenberg forging uses `HYQ_COUNTS` (`ReadoutFix` passes `HYQ_COUNTS` through unmitigated per Trap `#42`). | **NO** |
| Multi-QPU array execution (`hyq_backend **`) | `core.h:146–154`: `hyq_backend` vtable has `(abi, self, run, error, destroy, quote)` | Zero vtable edits needed. `hyq_cut_mux_backend_new(backends, nbackends, max_qubits, policy)` implements a valid `HYQ_ABI = 3` `hyq_backend` usable inside unmodified `hyq_run`, while `hyq_cut_run_multi`, `hyq_forge_eval_energy_multi`, `hyq_cut_eval_observable_multi`, and `hyq_cut_eval_matrix_element` accept `(hyq_backend *const *backends, size_t nbackends)` directly for deterministic per-block routing. | **NO** |
| Report semantics (`problem_size` vs `quantum_size`) | `core.h:156–164`: `hyq_report.{problem_size, quantum_size}` | `problem_size = 1ULL << n_global` (e.g., `256` for `8Q`), while `quantum_size = 1ULL << max_exec_qubits` (e.g., `16` for `4Q+4Q` forging, `32` for `4Q+4Q` Hadamard gate cutting, `16` for `3+3+2` gate cutting, `8` for `2+2+2+2` gate cutting)—using the existing frozen report fields for the exact reason they were designed in `r001`. | **NO** |

**Assessment Conclusion:** `ABI_BLOCKER_DETECTED: NO`. `HYQ_ABI` remains `3`; all 30 frozen struct sizes in `py/hyq/_abi.py` remain untouched.

---

## 2. Complete Mathematical Derivations (Zero Hand-Waving)

All gate conventions match `include/hyq/core.h` and `core/src/ref_sim.c` verbatim: $R_P(\theta) = \exp(-i\frac{\theta}{2} P)$, qubit $q$ corresponds to bit $q$ ($2^q$) of computational-basis indices, and `HYQ_PAULI_ROT` encodes $P(x, z) = \bigotimes_{q=0}^{n-1} \sigma_q(x_q, z_q)$ with $\sigma_q(0,0)=I$, $\sigma_q(1,0)=X$, $\sigma_q(0,1)=Z$, $\sigma_q(1,1)=Y$ (verified zero extra scalar phase against `core/src/ref_sim.c:130–163`).

### 2.1 Unitary Operator-Schmidt Decompositions for All `HYQ_ABI = 3` Multi-Qubit Gates

Let $B_0 \sqcup B_1 \sqcup \dots \sqcup B_{K-1} = \{0, \dots, n-1\}$ be a $K$-block horizontal partition ($2 \le K \le 32$). Every multi-qubit gate $G$ in `HYQ_ABI = 3` crossing two or more blocks admits an exact unitary operator-Schmidt expansion
$$G = \sum_{r=0}^{S_G - 1} \gamma_r \bigotimes_{k=0}^{K-1} W_{r, k}, \qquad W_{r, k}^\dagger W_{r, k} = I_{2^{n_k}},$$
where each $W_{r, k}$ is a tensor product of 1-qubit gates inside block $B_k$:

| `core.h` Gate | Rank $S_G$ | Exact Unitary Operator-Schmidt Expansion (Verified `< 2.3e-16` vs `ref_sim.c`) | Local 1Q Insertions $(W_{r, q_0}, W_{r, q_1})$ | $\sum_r |\gamma_r|$ |
|---|---|---|---|---|
| `HYQ_CZ(q0, q1)` | $2$ | $\dfrac{1 - i}{2}\,(S_{q_0} \otimes S_{q_1}) + \dfrac{1 + i}{2}\,(S^\dagger_{q_0} \otimes S^\dagger_{q_1})$ | $r=0: (S, S)$<br>$r=1: (\mathrm{SDG}, \mathrm{SDG})$ | $\sqrt{2}$ |
| `HYQ_CX(q0, q1)` | $2$ | $\dfrac{1 - i}{2}\,\bigl(S_{q_0} \otimes \mathrm{SX}_{q_1}\bigr) + \dfrac{1 + i}{2}\,\bigl(S^\dagger_{q_0} \otimes \mathrm{SX}^\dagger_{q_1}\bigr)$<br>$= \dfrac{1}{\sqrt{2}}\,\bigl(S_{q_0} \otimes R_X(+\tfrac{\pi}{2})_{q_1} + S^\dagger_{q_0} \otimes R_X(-\tfrac{\pi}{2})_{q_1}\bigr)$ | $r=0: (S, \mathrm{SX})$ with $\gamma_0 = \frac{1-i}{2}$<br>$r=1: (\mathrm{SDG}, H\,\mathrm{SDG}\,H)$ with $\gamma_1 = \frac{1+i}{2}$ | $\sqrt{2}$ |
| `HYQ_RZZ(q0, q1, \theta)` | $2$ | $\cos\!\left(\dfrac{\theta}{2}\right)(I_{q_0} \otimes I_{q_1}) - i\sin\!\left(\dfrac{\theta}{2}\right)(Z_{q_0} \otimes Z_{q_1})$ | $r=0: (I, I)$ with $\gamma_0 = \cos(\theta/2)$<br>$r=1: (Z, Z)$ with $\gamma_1 = -i\sin(\theta/2)$ | $|\cos\frac{\theta}{2}| + |\sin\frac{\theta}{2}| \le \sqrt{2}$ |
| `HYQ_ECR(q0, q1)` | $2$ | $\dfrac{1}{\sqrt{2}}\,(X_{q_0} \otimes I_{q_1}) - \dfrac{1}{\sqrt{2}}\,(Y_{q_0} \otimes X_{q_1})$ | $r=0: (X, I)$ with $\gamma_0 = +\frac{1}{\sqrt{2}}$<br>$r=1: (Y, X)$ with $\gamma_1 = -\frac{1}{\sqrt{2}}$ | $\sqrt{2}$ |
| `HYQ_SWAP(q0, q1)` | $4$ | $\dfrac{1}{2}\,(I\otimes I + X\otimes X + Y\otimes Y + Z\otimes Z)$ | $r \in \{0..3\}: (\sigma_r, \sigma_r)$, $\sigma = (I, X, Y, Z)$, $\gamma_r = \frac{1}{2}$ | $2$ |
| `HYQ_PAULI_ROT(\theta, x, z)` (across $m \ge 2$ blocks) | $2$ | $\cos\!\left(\dfrac{\theta}{2}\right)\bigotimes_{k=0}^{K-1} I_{B_k} - i\sin\!\left(\dfrac{\theta}{2}\right)\bigotimes_{k=0}^{K-1} P_k$, $P_k = \bigotimes_{q \in B_k} \sigma_q(x_q, z_q)$ | $r=0: I_{B_k}$ on all blocks ($\gamma_0 = \cos\frac{\theta}{2}$)<br>$r=1: P_k$ (1Q Paulis on $B_k$, $\gamma_1 = -i\sin\frac{\theta}{2}$) | $|\cos\frac{\theta}{2}| + |\sin\frac{\theta}{2}| \le \sqrt{2}$ |

> **Source-Verified Correction to Murris Ch. 2 `CNOT` Equation:** Murris Ch. 2 writes $\mathrm{CNOT} = \frac{1}{1+i}(S \otimes HSH + S^\dagger \otimes HS^\dagger H)$, factoring $\frac{1}{1+i} = \frac{1-i}{2}$ out of both terms instead of conjugating the second coefficient to $\frac{1}{1-i} = \frac{1+i}{2}$. That un-conjugated expression fails unitarity and differs from `HYQ_CX` by `0.70710678` in max norm. Using $\gamma_0 = \frac{1-i}{2}, \gamma_1 = \frac{1+i}{2}$ with $HSH = \mathrm{SX} = e^{+i\pi/4} R_X(+\frac{\pi}{2})$ and $HS^\dagger H = \mathrm{SX}^\dagger = e^{-i\pi/4} R_X(-\frac{\pi}{2})$ is exact (`max_err = 2.22e-16`) and agrees identically with $\frac{1}{\sqrt{2}}(S \otimes R_X(+\frac{\pi}{2}) + S^\dagger \otimes R_X(-\frac{\pi}{2}))$. Also note that cutting a multi-block `HYQ_PAULI_ROT` directly as $\cos(\frac{\theta}{2})I - i\sin(\frac{\theta}{2})P$ gives $S_G = 2$ ($T^2 = 4$) rather than $T^2 = 16$ from lowering to a two-crossing `CX` ladder first.

#### Multi-Cut & Multi-Block Reconstruction (Murris Theorems 1 & 2)

For a circuit $C(\theta)$ containing $k_{\text{cuts}}$ cross-block operations with ranks $S_1, \dots, S_{k_{\text{cuts}}}$, let $T = \prod_{g=1}^{k_{\text{cuts}}} S_g$. Indexing multi-indices $i = (i_1, \dots, i_{k_{\text{cuts}}}) \in \{0, \dots, T-1\}$ with $a_i(\theta) = \prod_{g=1}^{k_{\text{cuts}}} \gamma^{(g)}_{i_g}(\theta)$, **Theorem 1** factors the global unitary into $K$ disjoint sub-circuits:
$$C(\theta) = \sum_{i=0}^{T-1} a_i(\theta) \bigotimes_{k=0}^{K-1} U_{i, k}(\theta).$$
For any global observable $H = \sum_{m=0}^{M-1} w_m \bigotimes_{k=0}^{K-1} O_{m, k}$ (where $O_{m, k} = \bigotimes_{q \in B_k} \sigma_q(x_{m,q}, z_{m,q})$ is Hermitian on block $B_k$ and $w_m \in \mathbb{R}$) and product input $|\psi_0\rangle = \bigotimes_{k=0}^{K-1} |0^{\otimes n_k}\rangle$, **Theorem 2** gives, for index set $I = [T] \times [T]$ (full `CPM`) or any subset $\tilde{I} \subseteq I$ (`SPM`):
$$\langle H \rangle_{\theta}^{\tilde{I}} = \sum_{m=0}^{M-1} w_m \sum_{(i, j) \in \tilde{I}} \alpha_{ij}(\theta) \prod_{k=0}^{K-1} z_{m, k}(i, j; \theta), \qquad \alpha_{ij}(\theta) = a_i(\theta) a_j^*(\theta), \quad z_{m, k}(i, j; \theta) = \langle 0^{\otimes n_k} | U_{j, k}^\dagger(\theta) O_{m, k} U_{i, k}(\theta) | 0^{\otimes n_k} \rangle.$$

**Two Exact Classical Deduplications (Zero Approximation):**
1. **Hermitian Conjugate Folding:** Because $O_{m, k}^\dagger = O_{m, k}$, $z_{m, k}(j, i; \theta) = z_{m, k}(i, j; \theta)^*$ and $\alpha_{ji} = \alpha_{ij}^*$. For every symmetric pair $\{(i, j), (j, i)\} \subseteq \tilde{I}$ ($i < j$), the two terms collapse to $2 \operatorname{Re}\bigl(\alpha_{ij} \prod_{k=0}^{K-1} z_{m, k}(i, j; \theta)\bigr)$, halving off-diagonal evaluations.
2. **Block-Local Cut-Signature Deduplication:** Let $\mathcal{G}_k \subseteq \{1, \dots, k_{\text{cuts}}\}$ be the subset of cut gates touching block $B_k$, with local branch count $T_k = \prod_{g \in \mathcal{G}_k} S_g \le T$. Because $U_{i, k}$ depends only on the projected multi-index $i|_k = (i_g)_{g \in \mathcal{G}_k} \in \{0, \dots, T_k - 1\}$, any pair $(i, j)$ with $i|_k == j|_k$ satisfies $U_{i, k} \equiv U_{j, k}$ and reuses the $n_k$-qubit diagonal expectation $z_{m, k}(i|_k, i|_k) \in \mathbb{R}$ (**zero ancilla test**). Across all $K$ blocks, the total number of distinct sub-circuits executed per parameter point is
   $$N_{\text{subcirc}}^{\text{dedup}} = \sum_{k=0}^{K-1} \left( T_k + \frac{T_k(T_k - 1)}{2} \right) = \sum_{k=0}^{K-1} \frac{T_k(T_k + 1)}{2} \ll K \cdot T^2.$$
   *(Example: for $K = 4$ blocks in a chain with $k_{\text{cuts}} = 3$ rank-2 bridge cuts, $T = 8$ and $K \cdot T^2 = 256$, whereas $T_0 = 2, T_1 = 4, T_2 = 4, T_3 = 2$ yields $N_{\text{subcirc}}^{\text{dedup}} = 3 + 10 + 10 + 3 = \mathbf{26}$ distinct sub-circuits—nearly a $10\times$ exact reduction.)*

---

### 2.2 Cut-Local Hadamard Test (`Murris Appendix A`) & Phased-Pauli Difference Theorem

Naively evaluating $z_{m, k}(i, j) = \langle 0^{\otimes n_k} | U_{j, k}^\dagger O_{m, k} U_{i, k} | 0^{\otimes n_k} \rangle$ via `hyq_prim_eval_matrix_element` would control *every* gate in $U_{i, k}$ and $U_{j, k}$ on an ancilla wire $a = n_k$, decomposing every internal `CX` inside block $B_k$ into a 6-`CX` Toffoli. Murris Appendix A eliminates all controlled internal gates by exploiting the fact that $U_{i, k}$ and $U_{j, k}$ share **identical** uncut operations and differ **only** at cut sites $g \in \mathcal{G}_k$ where $i_g \neq j_g$.

**Phased-Pauli Difference Theorem (Verified `< 5.8e-16` across all `HYQ_ABI = 3` gates):**  
For every 2-qubit gate in Table 2.1 (`CZ`, `CX`, `RZZ`, `ECR`, `SWAP`), whenever $r \neq s \in \{0, \dots, S_G - 1\}$ have distinct local unitaries $V_r \neq V_s$ on wire $q$, their difference operator $D_{rs} = V_r V_s^\dagger$ is **always a phased single-qubit Pauli** $D_{rs} = \eta_{rs} \sigma_{rs}$ with $\eta_{rs} \in \{\pm 1, \pm i\}$ and $\sigma_{rs} \in \{X, Y, Z\}$:
- **`CZ` & `CX` (control wire):** $V_0 = S, V_1 = S^\dagger \implies V_0 V_1^\dagger = S^2 = +Z$, $V_1 V_0^\dagger = (S^\dagger)^2 = +Z$ ($\eta = +1, \sigma = Z \implies \mathrm{CZ}(a, q)$).
- **`CX` (target wire):** $V_0 = HSH = \mathrm{SX}, V_1 = HS^\dagger H = \mathrm{SX}^\dagger \implies V_0 V_1^\dagger = H S^2 H = +X$, $V_1 V_0^\dagger = +X$ ($\eta = +1, \sigma = X \implies \mathrm{CX}(a, q)$).
- **`RZZ` (either wire):** $V_0 = I, V_1 = Z \implies V_0 V_1^\dagger = V_1 V_0^\dagger = +Z$ ($\eta = +1, \sigma = Z \implies \mathrm{CZ}(a, q)$).
- **`ECR` ($q_0$ wire):** $V_0 = X, V_1 = Y \implies V_0 V_1^\dagger = X Y = +i Z$ ($\mathrm{S}(a);\,\mathrm{CZ}(a, q_0)$), $V_1 V_0^\dagger = Y X = -i Z$ ($\mathrm{SDG}(a);\,\mathrm{CZ}(a, q_0)$).
- **`ECR` ($q_1$ wire):** $V_0 = I, V_1 = X \implies V_0 V_1^\dagger = V_1 V_0^\dagger = +X$ ($\mathrm{CX}(a, q_1)$).
- **`SWAP` (either wire):** $V_r, V_s \in \{I, X, Y, Z\}$ ($r \neq s$) $\implies V_r V_s^\dagger = \eta_{rs}\sigma_{rs}$ with $\eta_{rs} \in \{\pm 1, \pm i\}, \sigma_{rs} \in \{X, Y, Z\}$ (1 ancilla phase gate `{I, Z, S, SDG}` on $a$ + $\mathrm{CX}(a, q)$ for $X$, $\mathrm{CZ}(a, q)$ for $Z$, or $\mathrm{SDG}(q);\,\mathrm{CX}(a, q);\,\mathrm{S}(q)$ for $Y$).
- **Multi-block `PAULI_ROT`:** $V_0 = I_{B_k}, V_1 = P_k = \bigotimes_{q \in \mathrm{supp}(P_k)} \sigma_q \implies V_0 V_1^\dagger = V_1 V_0^\dagger = P_k$, controlled wire-by-wire via $\prod_{q \in \mathrm{supp}(P_k)} C_a(\sigma_q)$.

**Exact $(n_k + 1)$-Qubit Cut-Local Hadamard Circuit ($i|_k \neq j|_k$, ancilla $a = n_k$):**
1. Initialize $|0\rangle_a \otimes |0^{\otimes n_k}\rangle$ and apply `HYQ_H(a)`.
2. Traverse block $B_k$'s operations in topological order:
   - Every **uncut** 1Q or internal multi-qubit gate in $B_k$ is emitted **uncontrolled** on data wires $0 \dots n_k - 1$.
   - At each cut site $g \in \mathcal{G}_k$: if $i_g == j_g$ (or $V_{i_g} == V_{j_g}$), emit $V_{i_g}$ **uncontrolled**; if $V_{i_g} \neq V_{j_g}$, emit $V_{j_g}$ **uncontrolled** on the cut wire followed by $C_a(V_{i_g} V_{j_g}^\dagger)$.
3. By induction, $|0\rangle_a$ evolves under $U_{j, k}$ while $|1\rangle_a$ evolves under $(V_{i_g} V_{j_g}^\dagger) V_{j_g} = V_{i_g}$, producing $|\Phi_{ij, k}\rangle = \frac{1}{\sqrt{2}}(|0\rangle_a U_{j, k}|0^{\otimes n_k}\rangle + |1\rangle_a U_{i, k}|0^{\otimes n_k}\rangle)$.
4. Because $X_a + i Y_a = 2 |0\rangle\langle 1|_a$, measuring $X_a \otimes O_{m, k}$ (`H(a)` tail) and $Y_a \otimes O_{m, k}$ (`SDG(a); H(a)` tail) sharing the body yields
   $$\langle \Phi_{ij, k} | (X_a \otimes O_{m, k}) | \Phi_{ij, k} \rangle + i \langle \Phi_{ij, k} | (Y_a \otimes O_{m, k}) | \Phi_{ij, k} \rangle = +\langle 0^{\otimes n_k} | U_{j, k}^\dagger O_{m, k} U_{i, k} | 0^{\otimes n_k} \rangle = z_{m, k}(i, j; \theta),$$
   matching the exact `+Im` sign convention of `hyq_prim_matrix_element_pauli_new` (`include/hyq/primitives.h:76`).

**Exact 2-Qubit Gate Count per Off-Diagonal Sub-Circuit:**
$$N_{2\text{Q}}\!\left(C^{\text{had}}_{k, (i, j)}\right) = N_{2\text{Q}}^{\text{internal}}(B_k) + \sum_{\substack{g \in \mathcal{G}_k \\ V^{(g)}_{i_g, k} \neq V^{(g)}_{j_g, k}}} |\mathrm{supp}_{B_k}(g)|,$$
where $|\mathrm{supp}_{B_k}(g)| = 1$ for every 2Q gate (`CZ`, `CX`, `RZZ`, `ECR`, `SWAP`) and $\mathrm{popcount}((x_g \mid z_g) \cap B_k)$ for `PAULI_ROT`.

---

### 2.3 IBM Entanglement Forging (Eddins et al., *PRX Quantum* 3, 010309 (2022))

#### Schrödinger-Picture Forging (Eqs. 1–4, SM.3, SM.5, SM.6)

Consider a $2N$-qubit Hamiltonian $H = \sum_{m=0}^{M-1} w_m (P_{m, A} \otimes P_{m, B})$ partitioned across two $N$-qubit registers $A = \{0, \dots, N-1\}$ and $B = \{N, \dots, 2N-1\}$, and a rank-$k$ forged state over $k$ distinct $N$-bit computational basis configurations $\{b_0, \dots, b_{k-1}\} \subset \{0, \dots, 2^N - 1\}$:
$$|\psi(\theta_A, \theta_B, \vec{\lambda})\rangle = \bigl(U(\theta_A) \otimes V(\theta_B)\bigr) \sum_{n=0}^{k-1} \lambda_n \, |b_n\rangle_A \otimes |b_n\rangle_B, \qquad \lambda_n \in \mathbb{R}, \quad \sum_{n=0}^{k-1} \lambda_n^2 = 1 \quad \text{(Eq. 1)}.$$
Define the $\mathbb{Z}_4$-phased superposition states $|\phi^p_{x y}\rangle = \frac{|x\rangle + i^p |y\rangle}{\sqrt{2}}$ for $p \in \mathbb{Z}_4 = \{0, 1, 2, 3\}$. Because $\sum_{p=0}^3 (-1)^p = 0$, $\sum_{p=0}^3 (-1)^p (\pm i)^p = 0$, and $\sum_{p=0}^3 (-1)^p (\pm i)^{2p} = 4$, the cross-dyads satisfy the exact identity
$$|b_n\rangle\langle b_m|^{\otimes 2} + |b_m\rangle\langle b_n|^{\otimes 2} = \sum_{p \in \mathbb{Z}_4} (-1)^p \left(|\phi^p_{b_n b_m}\rangle\langle \phi^p_{b_n b_m}|\right)^{\otimes 2}.$$
Substituting into $|\psi\rangle\langle\psi|$ gives the forged density matrix (**Eq. 2**) and expectation value (**Eq. 3**):
$$|\psi\rangle\langle\psi| = (U \otimes V) \left[ \sum_{n=0}^{k-1} \lambda_n^2 \bigl(|b_n\rangle\langle b_n|\bigr)^{\otimes 2} + \sum_{0 \le n < m < k} \lambda_n \lambda_m \sum_{p=0}^3 (-1)^p \bigl(|\phi^p_{b_n b_m}\rangle\langle \phi^p_{b_n b_m}|\bigr)^{\otimes 2} \right] (U^\dagger \otimes V^\dagger),$$
$$\langle H \rangle = \sum_{m=0}^{M-1} w_m \left[ \sum_{n=0}^{k-1} \lambda_n^2 \, \mathcal{E}_A(P_{m,A}; b_n) \, \mathcal{E}_B(P_{m,B}; b_n) + \sum_{0 \le n < m' < k} \lambda_n \lambda_{m'} \sum_{p=0}^3 (-1)^p \, \mathcal{E}_A(P_{m,A}; \phi^p_{b_n b_{m'}}) \, \mathcal{E}_B(P_{m,B}; \phi^p_{b_n b_{m'}}) \right],$$
where $\mathcal{E}_A(P; \varphi) = \langle \varphi | U^\dagger P U | \varphi \rangle$ and $\mathcal{E}_B(P; \varphi) = \langle \varphi | V^\dagger P V | \varphi \rangle$ are standard $N$-qubit `HYQ_AVERAGES` expectations.

**Sampling Overhead (`Eq. 4 & SM.5 Eqs. 27–31`) & Copysampling (`SM.6`):**
- In the unfiltered channel mixture (Eq. 2), the diagonal weights sum to $\sum_n \lambda_n^2 = 1$ and the $4\binom{k}{2}$ off-diagonal weights sum in magnitude to $4\sum_{n < m} |\lambda_n \lambda_m| = 2(\|\lambda\|_1^2 - 1)$, giving channel $L_1$-norm $\|\mu_{\text{raw}}\|_1 = 2\|\lambda\|_1^2 - 1$ (bounded above by $1 + 2\|\lambda\|_1^2 < 1 + 4\|\lambda\|_1^2$; when $p \in \mathbb{Z}_4$ are expanded without diagonal grouping or with complex phases, $\|\mu\|_1 = O(\|\lambda\|_1^2)$). With real-symmetric odd-$p$ skipping ($p \in \{0, 2\}$ only, §2.3 below), the off-diagonal weight per pair drops by $2\times$ to $\|\mu_{\text{even}}\|_1 = \|\lambda\|_1^2$!
- Across all $M$ Hamiltonian terms $w_m$, importance sampling channels with probability $\propto |\mu_\alpha|$ requires total shot budget (**Eq. 4**)
  $$S_{\text{total}} \sim \frac{\|\mu_H\|_1^2}{\epsilon^2} = O\!\left(\frac{\|w\|_1^2 \, \|\lambda\|_1^4}{\epsilon^2}\right).$$
- **Copysampling (`SM.6`):** When `copysamples = C >= 1` shots are executed per sampled sub-circuit draw rather than $C = 1$, the variance decomposes into between-circuit and within-circuit variance $\mathrm{Var}(\hat{E}) = \frac{\sigma_{\text{between}}^2}{N_{\text{draws}}} + \frac{\sigma_{\text{within}}^2}{N_{\text{draws}} C}$, minimizing QPU compilation/reconfiguration latency when $C \approx \sqrt{\tau_{\text{reconfig}} / \tau_{\text{shot}}} \cdot (\sigma_{\text{within}} / \sigma_{\text{between}})$. When `copysamples == 0` (default), `hyq` evaluates every unique deduplicated $N$-qubit circuit deterministically in a single batched `hyq_request` with `shots_per_group` per QWC clique.

#### Exact State-Preparation Circuits (`SM.3`: Entangling Prep vs $4^{d_{n,m}}$ Product-State Prep)

Let $D_{n,m} = \{q \in \{0, \dots, N-1\} : (b_n)_q \neq (b_m)_q\} = \{q_0 < q_1 < \dots < q_{d-1}\}$ with Hamming distance $d = d_{n,m} \ge 1$.

1. **`HYQ_FORGE_PREP_ENTANGLING` (`SM.3`, $d - 1$ `CX` gates, default):**
   - Start from $|0^{\otimes N}\rangle$.
   - Apply `HYQ_H(q_0)` on pivot $q_0 = \min D_{n,m}$.
   - Apply $\mathbb{Z}_4$ phase gate on $q_0$: none ($p=0$), `HYQ_S(q_0)` ($p=1$), `HYQ_Z(q_0)` ($p=2$), `HYQ_SDG(q_0)` ($p=3$).
   - For $r = 1, \dots, d - 1$, apply linear ladder `HYQ_CX(q_{r-1}, q_r)` producing $\frac{|0\dots 0\rangle_D + i^p |1\dots 1\rangle_D}{\sqrt{2}} \otimes |0\rangle_{\bar{D}}$.
   - For every $q \in \{0, \dots, N-1\}$ with $(b_n)_q == 1$ (*including* $q_0$ when $(b_n)_{q_0} = 1$), apply `HYQ_X(q)`. Because $X_q$ carries no relative phase and $1 \oplus (b_n)_q = (b_m)_q$ for $q \in D_{n,m}$, this prepares $|\phi^p_{b_n b_m}\rangle = \frac{|b_n\rangle + i^p |b_m\rangle}{\sqrt{2}}$ **exactly** (`< 1e-15`) for all $b_n \neq b_m$ and all $p \in \mathbb{Z}_4$ using strictly $d_{n,m} - 1$ CNOTs.

2. **`HYQ_FORGE_PREP_PRODUCT` (`SM.3 Eqs. 22–26`, zero `CX` gates, $4^{d_{n,m}}$ circuits per subsystem):**
   - Notice $\langle b_n | U^\dagger P_A U | b_m \rangle = \mathrm{Tr}\bigl(U^\dagger P_A U \, |b_m\rangle\langle b_n|\bigr)$. Since $|1\rangle\langle 0| = \frac{X - i Y}{2} = \frac{1}{2}\sum_{p=0}^3 (-i)^p |\phi^p_{01}\rangle\langle \phi^p_{01}|$ and $|0\rangle\langle 1| = \frac{X + i Y}{2} = \frac{1}{2}\sum_{p=0}^3 (+i)^p |\phi^p_{01}\rangle\langle \phi^p_{01}|$, define $s_q = -1$ if $(b_n)_q = 0, (b_m)_q = 1$ and $s_q = +1$ if $(b_n)_q = 1, (b_m)_q = 0$ for each $q \in D_{n,m}$.
   - Then (**verified `< 1e-14`**; note the cyclic-trace transpose sign $s_q$):
     $$\langle b_n | U^\dagger P_A U | b_m \rangle = \frac{1}{2^d} \sum_{\mathbf{p} \in \mathbb{Z}_4^d} i^{\sum_{r=0}^{d-1} s_{q_r} p_r} \, \langle \Phi(\mathbf{p}) | U^\dagger P_A U | \Phi(\mathbf{p}) \rangle, \qquad |\Phi(\mathbf{p})\rangle = \bigotimes_{q \notin D_{n,m}} |(b_n)_q\rangle \otimes \bigotimes_{r=0}^{d-1} |\phi^{p_r}_{01}\rangle_{q_r},$$
     and $2\operatorname{Re}\bigl(\langle b_n | U^\dagger P_A U | b_m \rangle \langle b_n | V^\dagger P_B V | b_m \rangle\bigr)$ is reconstructed from **$4^{d_{n,m}}$ zero-CNOT product-state circuits per subsystem** (with joint $L_1$ sampling factor $(4^d / 2^d)^2 = 4^{d_{n,m}}$). To prevent exponential blowup on large Hamming distances, `max_product_hamming` defaults to `4` ($4^4 = 256$), rejecting $d_{n,m} > \text{max\_product\_hamming}$ with `HYQ_E_BUDGET`.

#### Number-Preserving Hop Gate (`Eq. 5`), Symmetry Skipping, and `SM.10` Jacobi Solver

- **Hop Gate (`Eddins Eq. 5`):** On wires $(q_0, q_1)$ in computational basis $\{|00\rangle, |01\rangle, |10\rangle, |11\rangle\}$:
  $$h(\varphi) = G_{\text{hyq}}(\varphi)\,\mathrm{CZ}_{q_0, q_1} = \exp\!\left(-i\frac{\varphi}{4}(X_{q_0} Y_{q_1} - Y_{q_0} X_{q_1})\right)\mathrm{CZ}_{q_0, q_1} = \begin{pmatrix} 1 & 0 & 0 & 0 \\ 0 & \cos(\varphi/2) & -\sin(\varphi/2) & 0 \\ 0 & \sin(\varphi/2) & \cos(\varphi/2) & 0 \\ 0 & 0 & 0 & -1 \end{pmatrix}.$$
  *Physical significance verified on `hyq`'s 8Q active-space benchmark:* Pure 1-body Givens gates (`+1` on $|11\rangle$) generate only the 6-parameter free-fermion subgroup $SO(4) \subset SO(6)$ on the $\binom{4}{2} = 6$ two-particle determinants, hitting an irreducible `2.8396 mHa` error floor even at full Schmidt rank $k = 6$. The interacting `CZ` phase (`-1` on $|11\rangle$) in $h(\varphi)$ breaks Gaussian free-fermion integrability to span all of $SO(6)$, reaching **`1.3090 mHa < 1.6 mHa` at $k = 3$ (3 layers, 9 params)** and **`0.0000 mHa` at $k = 6$ (4 layers)** while preserving exact particle numbers $(N_\alpha, N_\beta)$, real orthogonality, and `grad.h` Fourier degree $R_p = 1$ (`base_scale = 0.5`).
- **Single-Subsystem & Real-Circuit Odd-$p$ Selection Rules (`skip_pauli_symmetries == 1`):**
  1. *Single-subsystem skip:* If $P_{m, B} = I_B$ (or $P_{m, A} = I_A$), then $\langle b_n | V^\dagger I_B V | b_{m'} \rangle = \delta_{n, m'}$, so **100% of off-diagonal pairs ($n < m'$) vanish identically**; single-sector terms depend only on the $k$ diagonal $|b_n\rangle$ circuits.
  2. *Real-circuit $Y$-parity selection:* When $U$ and $V$ contain only real-amplitude gates (`H`, `X`, `Z`, `RY`, `CX`, `CZ`, `SWAP`, `ECR`, odd-`Y` `PAULI_ROT` such as Givens/HopGate), let $n_Y(P) = \mathrm{popcount}(x_P \ \& \ z_P)$. Then $P^* = (-1)^{n_Y(P)} P$, so $\langle b_n | U^\top P_A U | b_{m'} \rangle$ is purely real when $n_Y(P_A)$ is even and purely imaginary when $n_Y(P_A)$ is odd:
     - If $n_Y(P_A) + n_Y(P_B)$ is **odd**, $2\operatorname{Re}(\text{real} \times \text{imag}) \equiv 0$ (term skipped completely).
     - If $n_Y(P_A)$ and $n_Y(P_B)$ are **both even** (which holds for **128 / 128** cross-sector terms of `hyq`'s 185-term blocked-spin 8Q benchmark Hamiltonian due to 8-fold real integral symmetry $g_{pqrs} = g_{qprs} = g_{pqsr}$!), $p = 1$ and $p = 3$ carry zero off-diagonal signal and equal $D_A D_B$ with $D_A = \frac{1}{2}(\mathcal{E}_A(b_n) + \mathcal{E}_A(b_{m'}))$ already measured on the diagonal circuits:
       $$\sum_{p=0}^3 (-1)^p \mathcal{E}_A(\phi^p) \mathcal{E}_B(\phi^p) = \mathcal{E}_A(\phi^0)\mathcal{E}_B(\phi^0) + \mathcal{E}_A(\phi^2)\mathcal{E}_B(\phi^2) - 2 D_A D_B.$$
       Thus **zero odd-$p$ circuits ($p = 1, 3$) are built or executed**, cutting unique $N$-qubit circuits for $V = U$ from $k + 2k(k-1)$ down to **$k^2$** ($9$ circuits at $k = 3$).
     - If any cross-sector term has $n_Y(P_A)$ and $n_Y(P_B)$ **both odd**, $|\phi^3\rangle = (|\phi^1\rangle)^*$ implies $\mathcal{E}_A(\phi^3)\mathcal{E}_B(\phi^3) \equiv \mathcal{E}_A(\phi^1)\mathcal{E}_B(\phi^1)$, so $p = 3$ is still skipped ($p \in \{0, 1, 2\}$ run).
- **Exact Classical Jacobi Schmidt Solver (`SM.10 Eq. 32`):**
  Writing $\langle H \rangle = \sum_{n, m=0}^{k-1} \lambda_n \lambda_m h_{nm}(\theta_A, \theta_B)$ where $h_{nn}$ is the diagonal energy on $|b_n\rangle|b_n\rangle$ and $h_{nm} = h_{mn}$ ($n < m$) is half the off-diagonal pair contribution, minimizing $\langle H \rangle$ subject to $\|\vec{\lambda}\|_2 = 1$ is the $k \times k$ real symmetric eigenproblem $h \vec{\lambda} = E_0 \vec{\lambda}$. Per **Traps `#30` and `#33`**, `hyq_forge_solve_lambdas_jacobi` verifies `isfinite(h[i])`, scales $h / h_{\max}$ ($h_{\max} = \max_{n,m} |h_{nm}|$; if $h_{\max} == 0$, returns $E_0 = 0, \lambda_0 = 1$), runs cyclic Jacobi rotations skipping subnormal pivots `!(|h_pq| > 1e-30)`, rescales $E_0 \leftarrow h_{\max} \tilde{E}_0$, and canonicalizes the sign of $\vec{\lambda}$ so $\lambda_{\arg\max |\lambda_n|} > 0$.

#### Heisenberg-Picture Forging (`SM.2 Eqs. 6–21, Lemmas 1–2`)

When $U$ is real orthogonal ($U^\dagger = U^\top$), $V = U$ (`spin_symmetric == 1`), and $\lambda_n \in \mathbb{R}$ ($\sum_{n=0}^{k-1} \lambda_n^2 = 1$), define $\Lambda = \sum_{n=0}^{k-1} \lambda_n |b_n\rangle\langle b_n|$. Using $\langle \chi | (A \otimes B) | \chi \rangle = \mathrm{Tr}(\Lambda A \Lambda B^\top)$ and $(U^\top O_2 U)^\top = (-1)^{n_Y(O_2)} U^\top O_2 U$, every symmetrized cross-sector expectation $\mathcal{S}(O_1, O_2) = \frac{1}{2}\langle \psi | (O_1 \otimes O_2 + O_2 \otimes O_1) | \psi \rangle$ reduces to $N$-qubit forward-backward Born transition probabilities
$$\mathcal{B}(W) = \sum_{n=0}^{k-1} \sum_{m=0}^{k-1} \lambda_n \lambda_m \, \bigl|\langle b_m | U^\dagger W U | b_n \rangle\bigr|^2$$
of unitary $N$-qubit operators $W$ (**verified `< 2.8e-16` across all $15 \times 15 = 225$ two-qubit Pauli pairs, commuting and anti-commuting, even and odd $n_Y$**):

1. **Opposite $Y$-parity ($n_Y(O_1) + n_Y(O_2)$ odd):** $\mathcal{S}(O_1, O_2) \equiv 0$.
2. **Identical Paulis ($O_1 = O_2$):** $\mathcal{S}(O_1, O_1) = (-1)^{n_Y(O_1)} \mathcal{B}(O_1)$, where $W = O_1$ is applied as 1Q Pauli gates between $U$ and $U^\dagger$.
3. **Anti-commuting Paulis ($\{O_1, O_2\} = 0$, $n_Y(O_1) \equiv n_Y(O_2) \pmod 2$, `SM.2 Lemma 1`):** Let $P_{12} = -i O_1 O_2$ (a Hermitian $N$-qubit Pauli string computed via `e = popc(x1&z1)+popc(x2&z2)-popc((x1^x2)&(z1^z2))+2*popc(z1&x2) mod 4`). Because $O_1 O_2 O_1 = -O_2$, the operators
   $$V_\pm = \frac{O_1 \pm O_2}{\sqrt{2}} = \exp\!\left(\mp i\frac{\pi}{4} P_{12}\right) O_1 = \mathrm{PAULI\_ROT}(\pm \tfrac{\pi}{2}, P_{12}) \, O_1$$
   are unitary, and
   $$\mathcal{S}(O_1, O_2) = \frac{(-1)^{n_Y(O_1)}}{2}\,\bigl(\mathcal{B}(V_+) - \mathcal{B}(V_-)\bigr).$$
4. **Commuting distinct Paulis ($[O_1, O_2] = 0, O_1 \neq O_2$, $n_Y(O_1) \equiv n_Y(O_2) \pmod 2$, `SM.2 Lemma 2`):** Let $O_3 = O_1 O_2$ (Hermitian, commuting with $O_1, O_2$, and always even-$n_Y$). For $(a, b) \in \{+1, -1\}^2$, the four generalized-`CZ` operators $W_{a, b} = \frac{1}{2}(I + a O_1 + b O_2 - a b O_3)$ are unitary and factor up to an irrelevant global phase $e^{+i\pi/4}$ into three commuting `HYQ_PAULI_ROT` gates:
   $$\tilde{W}_{a, b} = \mathrm{PAULI\_ROT}(-a\tfrac{\pi}{2}, O_1)\,\mathrm{PAULI\_ROT}(-b\tfrac{\pi}{2}, O_2)\,\mathrm{PAULI\_ROT}(+a b\tfrac{\pi}{2}, O_3),$$
   yielding
   $$\mathcal{S}(O_1, O_2) = (-1)^{n_Y(O_1)} \left[ \frac{1}{2}\sum_{a \in \{\pm 1\}} \sum_{b \in \{\pm 1\}} a b \, \mathcal{B}(\tilde{W}_{a, b}) + \sum_{n=0}^{k-1} \lambda_n^2 \langle b_n | U^\dagger O_3 U | b_n \rangle \right].$$

**$O(1/\epsilon^2)$ Entanglement-Independent Variance Proof & Honest Tradeoff:**  
Sampling input index $n \sim p_n = \lambda_n^2$ ($\sum_n p_n = 1$), executing 1 shot of `X(b_n) -> U -> W -> U^dagger` to observe bitstring $y \in \{0, 1\}^N$, and scoring $\hat{r} = \lambda_y / \lambda_{b_n}$ (with $\lambda_y = 0$ outside $\{b_0, \dots, b_{k-1}\}$) is unbiased ($\mathbb{E}[\hat{r}] = \mathcal{B}(W)$) with second moment
$$\mathbb{E}[\hat{r}^2] = \sum_{n : \lambda_n \neq 0} \lambda_n^2 \sum_{y \in \{0,1\}^N} P(y \mid b_n; W) \frac{\lambda_y^2}{\lambda_n^2} = \sum_{m=0}^{k-1} \lambda_m^2 \underbrace{\sum_{n : \lambda_n \neq 0} P(b_m \mid b_n; W)}_{\le 1 \text{ by unitarity of } U^\dagger W U} \le \sum_{m=0}^{k-1} \lambda_m^2 = 1.$$
Thus $\mathrm{Var}(\hat{r}) \le 1$ **independently of $N$, $k$, and $\|\lambda\|_1$** (even at maximum Bell entanglement $\|\lambda\|_1 = 2^{N/2}$ where Schrödinger forging requires $2^{2N}$ shots). *Honest hardware disclosure:* Heisenberg forging requires real $U$ with $V = U$, doubles circuit depth ($U$ plus $U^\dagger$ plus up to three multi-qubit $\pm\pi/2$ Pauli rotations in $\tilde{W}_{a,b}$), and relies on `HYQ_COUNTS` bitstrings (unmitigated by `ReadoutFix`, Trap `#42`). Schrödinger forging remains the default for shallow NISQ hardware.

---

### 2.4 Breaking the Variational Principle (`Murris Ch. 3 & Appendix B`) & Exact 2Q `CX` Counterexamples

Define the trace operator (**Murris Eq. 3.4**) over a subset $\tilde{I} \subseteq [T] \times [T]$ (with $|v_i(\theta)\rangle = a_i(\theta) \bigotimes_{k=0}^{K-1} U_{i, k}(\theta)|0^{\otimes n_k}\rangle$):
$$M^{\tilde{I}}(\theta) = \sum_{(i, j) \in \tilde{I}} M_{ij}(\theta), \qquad M_{ij}(\theta) = |v_i(\theta)\rangle\langle v_j(\theta)|, \qquad \langle O \rangle_\theta^{\tilde{I}} = \mathrm{Tr}\!\left(M^{\tilde{I}}(\theta) O\right).$$
For Hermitian observables, $M^{\tilde{I}}$ may be Hermitized to $M^{\tilde{I}}_{\text{sym}} = \frac{1}{2}(M^{\tilde{I}} + (M^{\tilde{I}})^\dagger) = V \tilde{A} V^\dagger$, where $V = [|v_0\rangle, \dots, |v_{T-1}\rangle] \in \mathbb{C}^{2^n \times T}$ and $\tilde{A}_{ij} = \frac{1}{2}(\mathbf{1}_{(i,j)\in\tilde{I}} + \mathbf{1}_{(j,i)\in\tilde{I}})$.

- **Murris Theorem 3:** Whenever $\mathrm{Tr}(M^{\tilde{I}}(\theta)) > 0$, the trace-normalized SPM objective $f^{\tilde{I}}_{\text{norm}}(\theta) = \mathrm{Tr}(M^{\tilde{I}}(\theta) O) / \mathrm{Tr}(M^{\tilde{I}}(\theta))$ satisfies the Rayleigh–Ritz variational bound $f^{\tilde{I}}_{\text{norm}}(\theta^*) \ge \lambda_0(O)$ for *all* Hermitian $O$ **if and only if** $M^{\tilde{I}}_{\text{sym}}(\theta^*) \succeq 0$.
- **Appendix B.1 (Dropping One Diagonal Term Breaks PSD):** Even dropping a single diagonal element $(0, 0)$ from $[2] \times [2]$ leaves $\tilde{A} = \begin{pmatrix} 0 & 1 \\ 1 & 1 \end{pmatrix}$ with eigenvalues $\frac{1 \pm \sqrt{5}}{2}$ ($\lambda_- = \frac{1 - \sqrt{5}}{2} < 0$). On any state $|\phi\rangle$ with amplitudes $A_i = \langle v_i | \phi \rangle$ where $A_1 \neq 0$ and $A_0 = -A_1^*$, $\langle \phi | M^{\tilde{I}} | \phi \rangle = 2\operatorname{Re}(A_0 A_1) + |A_1|^2 = |A_0 + A_1^*|^2 - |A_0|^2 - \dots \to -|A_1|^2 < 0$, proving $M^{\tilde{I}}$ is indefinite whenever $|v_0\rangle, |v_1\rangle$ are linearly independent.
- **Appendix B.2 (Principal Block Unions Are Trivial Mixed States):** Any state-independent PSD subset of binary weights corresponds to a disjoint union of principal cliques $\tilde{I} = \bigsqcup_x (S_x \times S_x)$, for which $M^{\tilde{I}} = \sum_x |\Psi_{S_x}\rangle\langle \Psi_{S_x}| \succeq 0$ reduces to an incoherent classical mixture (e.g., `SPM_DIAG` $\tilde{I} = \{(i, i)\}$ removes inter-branch interference completely).
- **Non-Exponential $T \times T$ Gram-Factorized PSD Detector (`hyq_cut_check_trace_psd`):** Instead of forming the $2^n \times 2^n$ matrix $M^{\tilde{I}}$, `hyq` measures the $T \times T$ subsystem-factored Gram matrix $G_{ij}(\theta) = \langle v_i | v_j \rangle = a_i^* a_j \prod_{k=0}^{K-1} \langle 0^{\otimes n_k} | U_{i, k}^\dagger U_{j, k} | 0^{\otimes n_k} \rangle$ via cut-local Hadamard overlaps ($O(K T^2)$ small circuits) and diagonalizes the $T \times T$ Hermitian matrix $K^{\tilde{I}}(\theta) = G(\theta)^{1/2} \tilde{A} G(\theta)^{1/2}$. By Sylvester's nonzero-spectrum identity, $\mathrm{spec}_{\neq 0}(M^{\tilde{I}}_{\text{sym}}) = \mathrm{spec}_{\neq 0}(K^{\tilde{I}})$, yielding $\lambda_{\min}(M^{\tilde{I}}_{\text{sym}})$ exactly at $n = 40+$ qubits in $O(T^3)$ classical time.

**Exact Closed-Form 2-Qubit `HYQ_CX(0, 1)` Counterexamples (`Murris Ch. 3.2`, Python-Verified to `1e-15`):**  
Let $|\psi_{\text{in}}\rangle = |a\rangle_0 \otimes |b\rangle_1$ precede a single cut `HYQ_CX(0, 1)` ($T = 2$, $|v_0\rangle = \frac{1}{\sqrt{2}} S|a\rangle \otimes R_X(+\frac{\pi}{2})|b\rangle$, $|v_1\rangle = \frac{1}{\sqrt{2}} S^\dagger|a\rangle \otimes R_X(-\frac{\pi}{2})|b\rangle$). Note $\|v_0\|^2 = \|v_1\|^2 = \frac{1}{2}$ and $\langle v_0 | v_1 \rangle = \frac{i}{2}\langle a | Z | a \rangle \langle b | X | b \rangle$ is purely imaginary ($\operatorname{Re}\langle v_0 | v_1 \rangle \equiv 0$ for every product state!).
1. **Cross-terms only (`SPM_CROSS`, $\tilde{I} = \{(0, 1), (1, 0)\}$, $\mathrm{Tr}(M^{\tilde{I}}) \equiv 0$):**
   - For $O = Z \otimes Z$ ($\lambda_0 = -1$): $\mathrm{Tr}(M^{\tilde{I}} (Z \otimes Z)) = \langle b | Z | b \rangle \in [-1, +1]$ — **never** violates $-1$ despite $\mathrm{Tr}(M^{\tilde{I}}) = 0$!
   - For $O' = (Z + I) \otimes (Z + I) = 4 |00\rangle\langle 00| \succeq 0$ ($\lambda_0(O') = 0$): at $|a\rangle \otimes |b\rangle = |0\rangle \otimes |1\rangle$ (`HYQ_X(1)` before cut `HYQ_CX(0, 1)`), $M^{\tilde{I}}$ has eigenvalues $\{-\frac{1}{2}, 0, 0, +\frac{1}{2}\}$ with $-\frac{1}{2}$ eigenvector $|00\rangle$, yielding
     $$\mathrm{Tr}\!\left(M^{\{(0,1),(1,0)\}} ((Z + I) \otimes (Z + I))\right) = \mathbf{-2.000000000000000} < 0 = \lambda_0(O').$$
2. **Three-term subset (`SPM_CUSTOM`, $\tilde{I} = \{(0, 0), (0, 1), (1, 0)\}$, $\mathrm{Tr}(M^{\tilde{I}}) \equiv \frac{1}{2}$):**
   - Closed-form identity for all product states: $\mathrm{Tr}(M^{\tilde{I}} (Z \otimes Z)) = \frac{1}{2}\langle a | Z | a \rangle \langle b | Y | b \rangle + \langle b | Z | b \rangle$.
   - At $|a\rangle = |1\rangle$ (`HYQ_X(0)`) and $|b\rangle = R_X(\arctan(\tfrac{1}{2}) - \pi)|0\rangle$ (`HYQ_RX(1, atan(0.5) - pi)`), $\langle b | X | b \rangle = 0 \implies \langle v_0 | v_1 \rangle = 0$, so $M^{\tilde{I}}$ has **exact eigenvalues**
     $$\mathrm{spec}\!\left(M^{\{(0,0),(0,1),(1,0)\}}\right) = \left\{ \frac{1 - \sqrt{5}}{4},\; 0,\; 0,\; \frac{1 + \sqrt{5}}{4} \right\} = \{-0.309016994374947,\; 0,\; 0,\; +0.809016994374947\},$$
     achieving the global variational-bound violation on $O = Z \otimes Z$ ($\lambda_0 = -1$):
     $$\mathrm{Tr}\!\left(M^{\tilde{I}}(Z \otimes Z)\right) = -\frac{\sqrt{5}}{2} = \mathbf{-1.118033988749895} < -1 \quad (\text{Murris's truncated } {-1.11}), \qquad \frac{\mathrm{Tr}(M^{\tilde{I}}(Z \otimes Z))}{\mathrm{Tr}(M^{\tilde{I}})} = -\sqrt{5} = \mathbf{-2.236067977499790} < -1.$$

---

### 2.5 Multi-Block Barren-Plateau Coordinate Optimizers (`Murris Ch. 4`)

Partition parameters by block $\theta = (\theta_0, \dots, \theta_{K-1})$ (parameters appearing solely inside block $B_\alpha$ belong to $\theta_\alpha$; any cut-gate angle shared across blocks is assigned cleanly to the lowest-index incident block or updated in a dedicated cut-angle micro-step). Let $l = (m, i, j)$ index active triples with $c_l = w_m \alpha_{ij} \in \mathbb{C}$, $f_{l, \alpha}(\theta_\alpha) = z_{m, \alpha}(i, j; \theta_\alpha) \in \mathbb{C}$, and cached complement factor
$$C_{l, \alpha} = \prod_{\substack{k=0 \\ k \neq \alpha}}^{K-1} f_{l, k}(\theta_k) \in \mathbb{C}.$$
On global observables (such as $Z^{\otimes n}$ across $K$ blocks), $|f_{l, k}| \sim \varepsilon \ll 1$ implies $|C_{l, \alpha}| \sim \varepsilon^{K-1} = 2^{-\Omega(n)}$, exponentially suppressing the gradient of both full-circuit VQE and raw block coordinate descent. Murris Ch. 4 defines three block surrogates unified by homotopy exponent $t \in [0, 1]$:

1. **Sub-Cost (`Eq. 4.2`, $t = 1$):**
   $$f_\alpha^{\text{sub}}(\theta_\alpha) = \operatorname{Re}\!\left(\sum_{l} c_l \, f_{l, \alpha}(\theta_\alpha) \, C_{l, \alpha}\right).$$
   Exact slice of the global cut cost; caches all $k \neq \alpha$ sub-circuits across `inner_steps` updates of block $\alpha$, saving $(K - 1)/K$ of circuit evaluations per inner step, though its gradient still scales with $|C_{l, \alpha}|$.
2. **Sign-Cost (`Eq. 4.3`, $t = 0$):**
   $$f_\alpha^{\text{sign}}(\theta_\alpha) = \operatorname{Re}\!\left(\sum_{l} c_l \, f_{l, \alpha}(\theta_\alpha) \, \tilde{C}_{l, \alpha}(0)\right), \qquad \tilde{C}_{l, \alpha}(t) = \begin{cases} \dfrac{C_{l, \alpha}}{|C_{l, \alpha}|}\,|C_{l, \alpha}|^t, & |C_{l, \alpha}| > \tau_{\text{zero}}, \\[6pt] 0, & |C_{l, \alpha}| \le \tau_{\text{zero}} \end{cases}$$
   ($\tau_{\text{zero}} = 10^{-30}$ default, guarding subnormal `0/0` per Trap `#33`). Strips the $2^{-\Omega(n)}$ magnitude decay so block $\alpha$ experiences an $O(1)$ gradient immediately on Sweep 0. **Explicit theoretical caveat (`Murris Ch. 4.2`):** When $T > 1$ (or $M > 1$), rescaling unequal $|C_{l, \alpha}| \mapsto 1$ alters the relative weights of cut branches, so the Nash/coordinate stationary set satisfies **$\phi^* \notin \Theta^*$** in general (verified `9.26e-2` fixed-point bias on our 8Q $K=4, k=3$ benchmark).
3. **Homotopy Cost (`Eq. 4.4`, $t : 0 \to 1$):**
   $$f_\alpha^{\text{hom}}(\theta_\alpha, t_s) = \operatorname{Re}\!\left(\sum_{l} c_l \, f_{l, \alpha}(\theta_\alpha) \, \tilde{C}_{l, \alpha}(t_s)\right), \qquad t_s = \begin{cases} t_{\text{start}}, & 0 \le s < S_{\text{warm}}, \\ t_{\text{start}} + (t_{\text{end}} - t_{\text{start}})\dfrac{s - S_{\text{warm}}}{\max(1, S_{\text{total}} - 1 - S_{\text{warm}})}, & s \ge S_{\text{warm}}. \end{cases}$$
   Holding $t_s = 0$ for `homotopy_warmup_sweeps` ($S_{\text{warm}} = 3$ default) lets all $K$ blocks escape the product plateau before continuously deforming the surrogate back to the exact Sub-Cost ($t_{\text{end}} = 1$), eliminating Sign-Cost's $\phi^* \notin \Theta^*$ bias (verified `3.54e-4` error vs `1.00` vanilla/sub stall and `9.26e-2` sign bias on 8Q $K=4, k=3$).

---

### 2.6 Fundamental Complexity & Non-Unitality Lower Bounds (`Marshall, Tura & Dunjko, arXiv:2303.13422`)

Per `_shared/honesty-rules.md`, `hyq` never markets circuit cutting or entanglement forging as an exponential free lunch:
- **Cut-Local Quantum Comb Formalism & Theorem 2 (`arXiv:2303.13422`):** Any local gate-cutting protocol replaces $k_{\text{cuts}}$ entangling gates crossing a cut by a classical linear combination of $L$ local quantum channels (quantum combs) on each partition. **Theorem 2** proves that if even a *single* qubit could be cut out of a polynomial-depth $n$-qubit circuit across $k_{\text{cuts}}$ interactions with $L = \mathrm{poly}(k_{\text{cuts}}, n)$ overhead and polynomial classical post-processing, then $\mathsf{BPP} = \mathsf{BQP}$.
- **Theorem 3 (Unconditional Exponential Lower Bound):** For unitary-independent gate-cutting schemes (which decompose each cut gate independently of surrounding uncut circuit structure, as in Track b), the operator-Schmidt rank of $k_{\text{cuts}}$ two-qubit gates capable of generating $k_{\text{cuts}}$ Bell pairs across a cut forces an **unconditional exponential lower bound** $L = \Omega(2^{k_{\text{cuts}}})$ (and $T^2 = 4^{k_{\text{cuts}}}$ in coherent branch pairs, or $9^{k_{\text{cuts}}}$ in Pauli-channel QPD variance). Track (a) similarly scales as $O(\|\lambda\|_1^4 / \epsilon^2)$ in Schrödinger mode (`Eq. 4`), which becomes $O(4^N / \epsilon^2)$ for volume-law states.
- **Corollary 4 (Necessity of Non-Unital Channels):** **Every** valid circuit-cutting protocol must introduce **non-unital** quantum channels ($\Phi(I) \neq I$). Pure random mixtures of unitary gate insertions inside a trace-preserving channel remain strictly unital and cannot reset or teleport fresh low-entropy correlations across a wire/gate cut without non-unital resources. In Track (b), non-unitality enters through the freshly initialized $|0\rangle_a\langle 0|_a$ Hadamard-test ancilla register coupled with projective ancilla readout; in Track (a), non-unitality enters through the freshly prepared low-entropy reference registers $|b_n\rangle\langle b_n|$ and $|\phi^p_{b_n b_m}\rangle\langle\phi^p_{b_n b_m}|$.
- **Engineering Consequence in `include/hyq/cut.h`:** `hyq_cut_options.max_cut_terms` defaults to `HYQ_CUT_DEFAULT_MAX_TERMS = 1024` (at most $k_{\text{cuts}} = 5$ rank-2 gates in full `CPM`), returning `HYQ_E_BUDGET` deterministically before memory allocation or backend execution if $|\tilde{I}|$ exceeds the caller's cap.

---

## 3. Exact Additive C99 API Specification (`include/hyq/cut.h`)

### 3.1 Complete C99 Header (`include/hyq/cut.h`)

Verified clean under `clang -std=c99 -pedantic -Wall -Wextra -Wpadded -Werror` and `clang++ -std=c++17 -Wall -Wextra -Werror` (**zero** implicit compiler padding across all 7 structs; **25** `hyq_*` C function exports):

```c
/* hyq/cut.h - Horizontal Circuit Cutting & Entanglement Forging (Phase 17, r027a):
   Track (a): IBM Entanglement Forging (Eddins et al., PRX Quantum 3, 010309, 2022 / arXiv:2104.10220)
              Schrodinger (SM.3 entangling & 4^d product init) + Heisenberg (SM.2) + SM.10 Jacobi solver.
   Track (b): Leiden Multi-Block Gate Cutting (Marshall-Gyurik-Dunjko arXiv:2203.13739, Marshall-Tura-Dunjko
              arXiv:2303.13422, Murris 2023) for 2 <= K <= 32 blocks, cut-local Hadamard tests (App. A),
              CPM/SPM trace-operator PSD violation detector (Ch. 3), and Sub/Sign/Homotopy optimizers (Ch. 4).
   Additive to HYQ_ABI = 3: includes core.h, opt.h and primitives.h only; pure C99, zero mutable global state. */
#ifndef HYQ_CUT_H
#define HYQ_CUT_H

#include "core.h"
#include "opt.h"
#include "primitives.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HYQ_CUT_MAX_QUBITS        = 62,
    HYQ_CUT_MAX_BLOCKS        = 32,
    HYQ_CUT_MAX_SCHMIDT_K     = 64,
    HYQ_CUT_DEFAULT_MAX_TERMS = 1024
};

/* ---- Track (a): Entanglement Forging enums ---- */
enum {
    HYQ_FORGE_PICTURE_SCHRODINGER = 1, /* Eddins Eqs. 2-3: N-qubit HYQ_AVERAGES, ZNE + ReadoutFix(N) safe (def) */
    HYQ_FORGE_PICTURE_HEISENBERG  = 2  /* Eddins SM.2: N-qubit U^dag W U Born transitions (real U, V == U only) */
};

enum {
    HYQ_FORGE_PREP_ENTANGLING = 1, /* SM.3 ladder-CX prep of |phi^p_{bn,bm}> (d - 1 CXs, <= 4 phases, def) */
    HYQ_FORGE_PREP_PRODUCT    = 2  /* SM.3 Eqs. 22-26 zero-CX 1Q product prep (4^d circuits per sector)    */
};

enum {
    HYQ_FORGE_LAMBDA_JACOBI = 1, /* SM.10 Eq. 32 exact scale-normalized k x k Jacobi eigensolver (default) */
    HYQ_FORGE_LAMBDA_FIXED  = 2  /* Use caller-supplied fixed_lambdas[0..k-1] (L2-normalized in C)         */
};

enum {
    HYQ_FORGE_HOP_EDDINS_CZ = 1, /* Eddins Eq. 5 hop gate Givens(phi)*CZ (-1 on |11>, full SO(C(N,Ne)), def) */
    HYQ_FORGE_HOP_GIVENS    = 2  /* Pure 1-body Givens rotation (+1 on |11>, free-fermion SO(N) subgroup)    */
};

/* ---- Track (b): Leiden Circuit Cutting & Partitioning enums ---- */
enum {
    HYQ_CUT_MODEL_CPM        = 1, /* Full Circuit Partition Model I = [T] x [T] (exact uncut == cut, def) */
    HYQ_CUT_MODEL_SPM_DIAG   = 2, /* Diagonal subset {(i, i)}: PSD principal union, 0 ancillas, >= E_0    */
    HYQ_CUT_MODEL_SPM_CROSS  = 3, /* Cross subset {(i, j): i != j}: Tr(M) == 0, indefinite counterexample */
    HYQ_CUT_MODEL_SPM_CUSTOM = 4  /* Caller-supplied pairs (custom_pair_i[m], custom_pair_j[m])           */
};

enum {
    HYQ_CUT_NORM_NONE  = 0, /* Unnormalized Tr(M^{tilde I} O) (exact for CPM; required when Tr(M) == 0, def) */
    HYQ_CUT_NORM_TRACE = 1  /* Murris Thm. 3 Tr(M^{tilde I} O) / Tr(M^{tilde I}); HYQ_E_NUMERIC if |Tr|<=1e-15 */
};

enum {
    HYQ_CUT_SURROGATE_SUB      = 1, /* Murris Eq. 4.2 Sub-Cost (t == 1 fixed)                                  */
    HYQ_CUT_SURROGATE_SIGN     = 2, /* Murris Eq. 4.3 Sign-Cost (t == 0 fixed; phi* != Theta* when T > 1)      */
    HYQ_CUT_SURROGATE_HOMOTOPY = 3  /* Murris Eq. 4.4 Homotopy Cost (warmup at t_start, ramp to t_end, def)    */
};

enum {
    HYQ_CUT_INNER_OPT_ROTOSOLVE = 1, /* Coordinate 3-pt / DFT Rotosolve on block alpha (commensurate params) */
    HYQ_CUT_INNER_OPT_PSR_GD    = 2, /* Exact untied PSR gradient descent on cached block surrogate (def)    */
    HYQ_CUT_INNER_OPT_COBYLA    = 3  /* Derivative-free trust-region steps on cached block surrogate         */
};

enum {
    HYQ_CUT_MUX_BY_BLOCK    = 1, /* Route block/sector k items to backends[k % nbackends] (default) */
    HYQ_CUT_MUX_ROUND_ROBIN = 2  /* Stripe items round-robin across width-eligible backends         */
};

/* LP64 layout: 8 + 8*4 + 3*8 + 8 = 72 bytes exact, zero implicit compiler padding */
typedef struct {
    size_t        struct_size;           /* offset 0:  sizeof(hyq_forge_options) == 72 on LP64            */
    int32_t       picture;               /* offset 8:  HYQ_FORGE_PICTURE_* (default SCHRODINGER)          */
    int32_t       prep_kind;             /* offset 12: HYQ_FORGE_PREP_* (default ENTANGLING)              */
    int32_t       lambda_mode;           /* offset 16: HYQ_FORGE_LAMBDA_* (default JACOBI)                */
    int32_t       spin_symmetric;        /* offset 20: 0 | 1 share V == U when circuit_B == NULL (def 1)  */
    int32_t       skip_pauli_symmetries; /* offset 24: 0 | 1 1-sector + real odd-p selection (default 1)  */
    int32_t       group_commuting;       /* offset 28: 0 | 1 QWC cliques when shots_per_group > 0 (def 1) */
    int32_t       fold;                  /* offset 32: odd >= 1 native gate folding factor (default 1)    */
    int32_t       max_product_hamming;   /* offset 36: 1..8 max d_{n,m} in PREP_PRODUCT (default 4)       */
    uint64_t      shots_per_group;       /* offset 40: 0 => exact; > 0 => QWC / Born shots (default 0)    */
    uint64_t      copysamples;           /* offset 48: 0 => full batch; >= 1 => SM.6 shots/draw (def 0)   */
    uint64_t      seed;                  /* offset 56: SplitMix64 seed (default 1)                        */
    const double *fixed_lambdas;         /* offset 64: [k] weights when LAMBDA_FIXED (default NULL)       */
} hyq_forge_options;

/* LP64 layout: 4*8 + 8 + 2*4 + 32 = 80 bytes exact, zero implicit compiler padding */
typedef struct {
    double   energy;               /* offset 0:  forged <H> expectation value                          */
    double   energy_var;           /* offset 8:  propagated variance of <H> (0.0 when exact)           */
    double   lambda_l1_norm;       /* offset 16: ||lambda||_1 = sum_n |lambda_n|                       */
    double   sampling_l1_overhead; /* offset 24: executed channel L1 weight sum ||mu||_1               */
    size_t   unique_subcircuits;   /* offset 32: distinct N-qubit circuits evaluated                   */
    uint32_t flags;                /* offset 40: OR of consumed hyq_result.flags                       */
    uint32_t reserved;             /* offset 44: explicit 0 pad                                        */
    hyq_cost cost;                 /* offset 48: aggregated backend execution cost (32 bytes)          */
} hyq_forge_eval_result;

/* Opaque validated K-block horizontal circuit partition plan */
typedef struct hyq_cut_plan hyq_cut_plan;

/* LP64 layout: 4*4 + 8 + 2*8 + 8 = 48 bytes exact, zero implicit compiler padding */
typedef struct {
    int32_t  nqubits;                  /* offset 0:  global circuit qubit count n (2..62)                 */
    int32_t  nblocks;                  /* offset 4:  horizontal partition blocks K (2..min(n, 32))        */
    int32_t  max_block_qubits;         /* offset 8:  max_k n_k                                            */
    int32_t  max_exec_qubits;          /* offset 12: max_k (n_k + (T_k > 1 ? 1 : 0)) required QPU width   */
    size_t   ncut_ops;                 /* offset 16: number of cut cross-block multi-qubit ops            */
    uint64_t total_branches;           /* offset 24: T = prod_g S_g (UINT64_MAX if saturated)             */
    uint64_t full_cpm_terms;           /* offset 32: T^2 (UINT64_MAX if saturated)                        */
    size_t   deduplicated_subcircuits; /* offset 40: sum_k T_k*(T_k + 1)/2 distinct block circuits        */
} hyq_cut_plan_info;

/* LP64 layout: 8 + 6*4 + 8 + 2*8 + 8 + 2*8 = 80 bytes exact, zero implicit compiler padding */
typedef struct {
    size_t        struct_size;       /* offset 0:  sizeof(hyq_cut_options) == 80 on LP64                   */
    int32_t       model;             /* offset 8:  HYQ_CUT_MODEL_* (default HYQ_CUT_MODEL_CPM)             */
    int32_t       norm_mode;         /* offset 12: HYQ_CUT_NORM_* (default HYQ_CUT_NORM_NONE)              */
    int32_t       group_commuting;   /* offset 16: 0 | 1 QWC cliques when shots_per_group > 0 (default 1)  */
    int32_t       fold;              /* offset 20: odd >= 1 native gate folding factor (default 1)         */
    int32_t       deduplicate_local; /* offset 24: 0 | 1 block-local signature + conj dedup (default 1)    */
    int32_t       mux_policy;        /* offset 28: HYQ_CUT_MUX_* (default HYQ_CUT_MUX_BY_BLOCK)            */
    size_t        max_cut_terms;     /* offset 32: cap on |tilde I| (0 => 1024; > cap => HYQ_E_BUDGET)     */
    uint64_t      shots_per_group;   /* offset 40: 0 => exact HYQ_AVERAGES; > 0 => QWC shots (default 0)   */
    uint64_t      seed;              /* offset 48: SplitMix64 request_id seed (default 1)                  */
    size_t        ncustom_pairs;     /* offset 56: number of pairs when SPM_CUSTOM (default 0)             */
    const size_t *custom_pair_i;     /* offset 64: [ncustom_pairs] row indices in 0..T-1 (default NULL)    */
    const size_t *custom_pair_j;     /* offset 72: [ncustom_pairs] col indices in 0..T-1 (default NULL)    */
} hyq_cut_options;

/* LP64 layout: 4*8 + 2*8 + 2*4 + 32 = 88 bytes exact, zero implicit compiler padding */
typedef struct {
    double   value;            /* offset 0:  reconstructed <O> (or Re <0|U_a^dag O U_b|0>)         */
    double   value_im;         /* offset 8:  0.0 for Hermitian <O>, Im for cross matrix elements   */
    double   variance;         /* offset 16: propagated shot variance of value (0.0 when exact)    */
    double   trace_m;          /* offset 24: Re Tr(M^{tilde I}(theta)) (1.0 for CPM / SPM_DIAG)    */
    size_t   terms_evaluated;  /* offset 32: |tilde I| active branch pairs                         */
    size_t   subcircuits_run;  /* offset 40: distinct block sub-circuits executed                  */
    uint32_t flags;            /* offset 48: OR of consumed hyq_result.flags                       */
    int32_t  variational_safe; /* offset 52: 1 if subset is algebraically PSD (App. B.2), else 0   */
    hyq_cost cost;             /* offset 56: aggregated backend execution cost (32 bytes)          */
} hyq_cut_eval_result;

/* LP64 layout: 4*8 + 2*4 + 8 + 32 = 80 bytes exact, zero implicit compiler padding */
typedef struct {
    double   min_eigval;    /* offset 0:  lambda_min(M^{tilde I}_sym(theta)); < 0 => bound broken */
    double   max_eigval;    /* offset 8:  lambda_max(M^{tilde I}_sym(theta))                      */
    double   trace_m;       /* offset 16: Tr(M^{tilde I}_sym(theta)) = Tr(tilde_A G)              */
    double   neg_mass;      /* offset 24: sum_{lambda_a < 0} |lambda_a|                           */
    int32_t  is_psd;        /* offset 32: 1 iff min_eigval >= -psd_tol, else 0                    */
    int32_t  algebraic_psd; /* offset 36: 1 iff tilde_A >= 0 state-independently, else 0          */
    size_t   gram_dim;      /* offset 40: T (dimension of subsystem-factored Gram matrix G)       */
    hyq_cost cost;          /* offset 48: backend cost to measure subsystem overlaps (32 bytes)   */
} hyq_cut_psd_report;

/* LP64 layout: 8 + 6*4 + 5*8 = 72 bytes exact, zero implicit compiler padding */
typedef struct {
    size_t  struct_size;            /* offset 0:  sizeof(hyq_cut_block_opt_options) == 72 on LP64     */
    int32_t surrogate_kind;         /* offset 8:  HYQ_CUT_SURROGATE_* (default HOMOTOPY)              */
    int32_t inner_opt_kind;         /* offset 12: HYQ_CUT_INNER_OPT_* (default PSR_GD)                */
    int32_t max_sweeps;             /* offset 16: >= 1 cyclic passes over blocks 0..K-1 (default 12)  */
    int32_t inner_steps;            /* offset 20: >= 1 inner updates per block on cached C (def 6)    */
    int32_t homotopy_warmup_sweeps; /* offset 24: >= 0 sweeps held at homotopy_t_start (default 3)    */
    int32_t polish_true_cost;       /* offset 28: 0 | 1 final t=1 polish + true <H> eval (default 1)  */
    double  homotopy_t_start;       /* offset 32: initial exponent in [0, 1] (default 0.0)            */
    double  homotopy_t_end;         /* offset 40: final exponent in [0, 1] (default 1.0)              */
    double  inner_lr;               /* offset 48: inner PSR_GD step size or COBYLA rhobeg (def 0.30)  */
    double  sign_zero_tol;          /* offset 56: |C| cutoff >= 0 (default 1e-30, Trap #33)           */
    double  ftol;                   /* offset 64: relative sweep stop tol >= 0 (default 1e-9)         */
} hyq_cut_block_opt_options;

/* ---- Option initializers (3 exports) ---- */
void hyq_forge_options_init        (hyq_forge_options *opts);
void hyq_cut_options_init          (hyq_cut_options *opts);
void hyq_cut_block_opt_options_init(hyq_cut_block_opt_options *opts);

/* ---- Track (a): IBM Entanglement Forging builders, Jacobi solver & runners (8 exports) ---- */
/* Brick-wall number-preserving hop/Givens ansatz on nqubits >= 2 (layers >= 1, nparams = layers*(nqubits - 1)). */
int32_t hyq_forge_hop_ansatz_nparams(int32_t nqubits, int32_t layers, int32_t hop_variant);
int     hyq_forge_hop_ansatz_new    (int32_t nqubits, int32_t layers, int32_t hop_variant,
                                     hyq_owned_circuit **out);

/* Owned N-qubit circuit preparing |b_n> (when b_n == b_m, phase_p == 0) or SM.3 |phi^p_{b_n, b_m}> (b_n != b_m,
   phase_p in 0..3), followed optionally by sector unitary U (NULL => state-prep only). */
int hyq_forge_prep_phi_circuit_new(int32_t n_sector_qubits, uint64_t b_n, uint64_t b_m, int32_t phase_p,
                                   const hyq_circuit *sector_U_optional, hyq_owned_circuit **out);

/* Exact scale-normalized k x k real symmetric Jacobi solver for h * lambda = E_0 * lambda (SM.10 Eq. 32). */
int hyq_forge_solve_lambdas_jacobi(size_t k, const double *h_sym_row_major,
                                   double *min_energy_out, double *lambdas_out /* [k], ||lambda||_2 == 1 */);

/* Evaluate forged 2N-qubit <H> (H on 2*N qubits: bits 0..N-1 = sector A, bits N..2N-1 = sector B).
   circuit_B == NULL reuses circuit_A (theta_B == NULL => theta_A when spin_symmetric == 1, else theta + nparams_A).
   lambdas_out [k] and h_matrix_out [k * k] are optional (may be NULL). */
int hyq_forge_eval_energy      (const hyq_circuit *circuit_A, const hyq_circuit *circuit_B_optional,
                                const double *theta_A, const double *theta_B_optional,
                                const uint64_t *bitstrings, size_t k, const hyq_observable *H_2n,
                                hyq_backend *backend, const hyq_forge_options *opts,
                                hyq_forge_eval_result *out, double *lambdas_out, double *h_matrix_out);

int hyq_forge_eval_energy_multi(const hyq_circuit *circuit_A, const hyq_circuit *circuit_B_optional,
                                const double *theta_A, const double *theta_B_optional,
                                const uint64_t *bitstrings, size_t k, const hyq_observable *H_2n,
                                hyq_backend *const *backends, size_t nbackends,
                                const hyq_forge_options *opts, hyq_forge_eval_result *out,
                                double *lambdas_out, double *h_matrix_out);

/* Variational Entanglement Forging hyq_alg: opt (borrowed) optimizes nparams_A (+ nparams_B when circuit_B != NULL
   or spin_symmetric == 0); inner SM.10 Jacobi updates lambda[0..k-1] at every evaluation.
   Report: values = [E_best, lambda_best[0..k-1], theta_best...], problem_size = 2^(2N), quantum_size = 2^N. */
hyq_alg *hyq_forge_vqe_new    (const hyq_circuit *circuit_A, const hyq_circuit *circuit_B_optional,
                               const uint64_t *bitstrings, size_t k, const hyq_observable *H_2n,
                               hyq_opt *opt, const hyq_forge_options *opts);

int      hyq_forge_vqe_lambdas(const hyq_alg *alg, size_t *k_out,
                               const double **lambdas_out, const double **h_matrix_out);

/* ---- Track (b): Leiden Multi-Block Partitioner, Evaluators, PSD Detector & Optimizers (12 exports) ---- */
/* Automatic balanced K-way partitioner minimizing log(T) = sum_{g cut} log(S_g) subject to n_k <= max_block_qubits. */
int hyq_cut_auto_partition(const hyq_circuit *c, int32_t nblocks, int32_t max_block_qubits,
                           int32_t *qubit_block_out /* [c->nqubits] */, size_t *ncut_ops_out);

/* Build & validate an immutable K-block horizontal cut plan (qubit_block[q] in 0..nblocks-1; every block non-empty). */
int  hyq_cut_plan_new    (const hyq_circuit *c, int32_t nblocks, const int32_t *qubit_block, hyq_cut_plan **out);
void hyq_cut_plan_destroy(hyq_cut_plan *plan);
int  hyq_cut_plan_inspect(const hyq_cut_plan *plan, hyq_cut_plan_info *info_out,
                          int32_t *block_qubits_out /* optional [nblocks] */,
                          uint64_t *block_branches_out /* optional [nblocks] */);

/* Materialize block k's sub-circuit for global branch pair (branch_i, branch_j) in 0..T-1:
   - when branch_i|_k == branch_j|_k: n_k-qubit unitary circuit (imag_part must be HYQ_PRIM_BODY_ONLY or REAL);
   - when branch_i|_k != branch_j|_k: (n_k + 1)-qubit Appendix A cut-local Hadamard circuit (BODY_ONLY/REAL/IMAG). */
int hyq_cut_plan_subcircuit_new(const hyq_cut_plan *plan, int32_t block_k, size_t branch_i, size_t branch_j,
                                int32_t imag_part, hyq_owned_circuit **out);

/* Reconstruct <O>_theta under CPM or SPM on 1 or nbackends small QPU/simulator backends. */
int hyq_cut_eval_observable      (const hyq_cut_plan *plan, const hyq_observable *O, const double *theta,
                                  hyq_backend *backend, const hyq_cut_options *opts, hyq_cut_eval_result *out);

int hyq_cut_eval_observable_multi(const hyq_cut_plan *plan, const hyq_observable *O, const double *theta,
                                  hyq_backend *const *backends, size_t nbackends,
                                  const hyq_cut_options *opts, hyq_cut_eval_result *out);

/* Cross-circuit cut matrix element <0^n | U_a(theta_a)^dag O U_b(theta_b) | 0^n> across identical K-block wire maps
   (supports Global VQLS <b|A|psi(theta)> with T_a = 1 and RT-QK Krylov S_{m,m'}, H_{m,m'} with T_a * T_b <= cap). */
int hyq_cut_eval_matrix_element  (const hyq_cut_plan *plan_a, const double *theta_a,
                                  const hyq_cut_plan *plan_b, const double *theta_b,
                                  const hyq_observable *O_optional /* NULL => identity overlap <psi_a|psi_b> */,
                                  hyq_backend *const *backends, size_t nbackends,
                                  const hyq_cut_options *opts, hyq_cut_eval_result *out);

/* Murris Ch. 3 non-exponential T x T Gram-factorized trace-operator PSD & variational-violation detector. */
int hyq_cut_check_trace_psd(const hyq_cut_plan *plan, const double *theta,
                            hyq_backend *const *backends, size_t nbackends,
                            const hyq_cut_options *opts, double psd_tol /* <= 0 => 1e-12 */,
                            hyq_cut_psd_report *out);

/* Standard hyq_opt-driven cut VQE (report: values = [E_best, theta_best...], quantum_size = 2^max_exec_qubits). */
hyq_alg *hyq_cut_vqe_new            (const hyq_cut_plan *plan, const hyq_observable *H,
                                     hyq_opt *opt, const hyq_cut_options *opts);

/* Murris Ch. 4 multi-block Sub / Sign / Homotopy coordinate-descent VQE hyq_alg (deep-copies plan, H, theta0). */
hyq_alg *hyq_cut_block_vqe_new      (const hyq_cut_plan *plan, const hyq_observable *H, const double *theta0,
                                     const hyq_cut_options *cut_opts, const hyq_cut_block_opt_options *block_opts);

int      hyq_cut_block_vqe_trajectory(const hyq_alg *alg, size_t *nsweeps_out,
                                      const double **energies_out, const double **homotopy_t_out);

/* ---- Multi-Backend Multiplexing over Frozen HYQ_ABI = 3 (2 exports) ---- */
/* Wrap nbackends >= 1 inner backends (borrowed) into a single HYQ_ABI = 3 hyq_backend.
   max_qubits_optional [nbackends] caps wire count per backend (NULL => uncapped). */
hyq_backend *hyq_cut_mux_backend_new(hyq_backend *const *backends, size_t nbackends,
                                     const int32_t *max_qubits_optional, int32_t mux_policy);

/* Pre-flight quote()-compliant multi-backend execution loop mirroring hyq_run across backends[0..nbackends-1]. */
int hyq_cut_run_multi(hyq_alg *alg, hyq_backend *const *backends, size_t nbackends,
                      const hyq_budget *budget, hyq_cost *total);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_CUT_H */
```

### 3.2 LP64 Struct Size & Field Offset Table (Compiler-Verified `-Wpadded -Werror`)

| Struct | LP64 `sizeof` | Exact Byte Offsets (`offsetof`) | Implicit Padding |
|---|---|---|---|
| `hyq_forge_options` | **`72` B** | `struct_size:0`, `picture:8`, `prep_kind:12`, `lambda_mode:16`, `spin_symmetric:20`, `skip_pauli_symmetries:24`, `group_commuting:28`, `fold:32`, `max_product_hamming:36`, `shots_per_group:40`, `copysamples:48`, `seed:56`, `fixed_lambdas:64` | **`0` B** |
| `hyq_forge_eval_result` | **`80` B** | `energy:0`, `energy_var:8`, `lambda_l1_norm:16`, `sampling_l1_overhead:24`, `unique_subcircuits:32`, `flags:40`, `reserved:44`, `cost:48` (`32` B) | **`0` B** |
| `hyq_cut_plan_info` | **`48` B** | `nqubits:0`, `nblocks:4`, `max_block_qubits:8`, `max_exec_qubits:12`, `ncut_ops:16`, `total_branches:24`, `full_cpm_terms:32`, `deduplicated_subcircuits:40` | **`0` B** |
| `hyq_cut_options` | **`80` B** | `struct_size:0`, `model:8`, `norm_mode:12`, `group_commuting:16`, `fold:20`, `deduplicate_local:24`, `mux_policy:28`, `max_cut_terms:32`, `shots_per_group:40`, `seed:48`, `ncustom_pairs:56`, `custom_pair_i:64`, `custom_pair_j:72` | **`0` B** |
| `hyq_cut_eval_result` | **`88` B** | `value:0`, `value_im:8`, `variance:16`, `trace_m:24`, `terms_evaluated:32`, `subcircuits_run:40`, `flags:48`, `variational_safe:52`, `cost:56` (`32` B) | **`0` B** |
| `hyq_cut_psd_report` | **`80` B** | `min_eigval:0`, `max_eigval:8`, `trace_m:16`, `neg_mass:24`, `is_psd:32`, `algebraic_psd:36`, `gram_dim:40`, `cost:48` (`32` B) | **`0` B** |
| `hyq_cut_block_opt_options` | **`72` B** | `struct_size:0`, `surrogate_kind:8`, `inner_opt_kind:12`, `max_sweeps:16`, `inner_steps:20`, `homotopy_warmup_sweeps:24`, `polish_true_cost:28`, `homotopy_t_start:32`, `homotopy_t_end:40`, `inner_lr:48`, `sign_zero_tol:56`, `ftol:64` | **`0` B** |

### 3.3 Mandatory Trap-Enforcement Matrix & Boundary Script Updates

- **Traps `#35`, `#39`, `#49` (ASLR-safe content-hashed `hyq_circuit.id` & unused angle scrubbing):** Every sub-circuit built by `alg/src/forge.c` and `alg/src/cut.c` scrubs unused `hyq_op.a[k]` slots (`param = -1, scale = 0.0, shift = 0.0`), canonicalizes `-0.0` to `+0.0`, hashes `(seed, nqubits, nparams, ops...)` via SplitMix64 clamped to `[1, UINT64_MAX - 3]`, and **never** mixes `(uintptr_t)self` into `id` or `request_id`.
- **Trap `#8` (Stateless keyed RNG):** Copysampling (`SM.6`), Heisenberg input-state draws, and `request_id` progression key SplitMix64 strictly on `(opts->seed, step_index, stream_tag, draw_index)` so noisy evaluations never freeze a deterministic landscape across optimizer steps.
- **Trap `#19` (Strict bitmask & wire validation):** Any Pauli bit `>= n_global` (`2*N` in forging, `plan->nqubits` in cutting) or bitstring `b_n >= (1ULL << N)` (guarded for `N >= 64`) or `qubit_block[q]` outside `0..nblocks-1` returns `HYQ_E_ARG` (or `NULL` from constructors), never silently masking bits.
- **Traps `#20` & `#31` (Backend reply validation):** All evaluators and `feed()` paths check `backend->abi == HYQ_ABI`, `rep != NULL`, `rep->request_id == req.id`, `rep->nitems == req.nitems`, `isfinite(rep->cost.seconds) && rep->cost.seconds >= 0.0`, `r->status >= 0` before dereferencing `mean`/`var`/`keys`/`counts`, `shots > 0 && !r->var -> HYQ_E_NUMERIC`, full `HYQ_COUNTS` sum/key-range validation in Heisenberg mode, and `!isfinite` propagation before `opt->tell`.
- **Traps `#30`, `#33`, `#34` (Scale-invariant linear algebra):** Both `hyq_forge_solve_lambdas_jacobi` and `hyq_cut_check_trace_psd` pre-normalize by `mx = max|entry|` across `1e-300 .. 1e300`, skip pivots `!(hypot(re, im) > 1e-30 * mx)`, floor tiny negative Gram noise in ` [-1e-13 * g_max, 0)` to `0.0` when forming $G^{1/2}$ while rejecting genuinely non-PSD corrupted noisy Gram matrices cleanly, and guard `|C_{l,alpha}| <= sign_zero_tol` in Sign/Homotopy surrogates.
- **Trap `#48` (Bound-angle finiteness):** Before issuing any backend request, every bound angle `scale * theta[param] + shift` (including cut `RZZ` / `PAULI_ROT` weight angles $\cos(\theta_{\text{eff}}/2), \sin(\theta_{\text{eff}}/2)$!) is checked `isfinite`, returning `HYQ_E_NUMERIC` prior to simulator/QPU dispatch.
- **Trap `#52` (Parameter-spectrum safety in `hyq_cut_block_vqe_new`):** `HYQ_CUT_INNER_OPT_PSR_GD` lowers every block occurrence to untied $\pm\pi/2$ Pauli-rotation shifts (exact even for incommensurate scales such as weighted QAOA), while `HYQ_CUT_INNER_OPT_ROTOSOLVE` inspects `hyq_inspect_param_spectrum` on block $\alpha$ and returns `NULL` at construction if any active parameter on block $\alpha$ is incommensurate or exceeds Fourier degree `8`.

**Required Build & `_tools/check_boundaries.py` Updates (`r027a`):**
1. **`_tools/check_boundaries.py`:**
   - Add `"cut.h"` to `FORBIDDEN_INCLUDES["core"]`, `FORBIDDEN_INCLUDES["opt"]`, `FORBIDDEN_INCLUDES["sim"]`, `FORBIDDEN_INCLUDES["compile"]`, `FORBIDDEN_INCLUDES["cal"]`, and `ISING_FORBIDDEN_HEADERS`.
   - In `scan()`, add explicit header-include firewall:
     ```python
     cut_h = ROOT / "include" / "hyq" / "cut.h"
     if cut_h.is_file():
         allowed = {"core.h", "opt.h", "primitives.h"}
         extra = [i for i in INCLUDE_RE.findall(cut_h.read_text(encoding="utf-8")) if i not in allowed]
         if extra:
             errors.append(f"include/hyq/cut.h includes headers beyond core.h / opt.h / primitives.h: {extra}")
     ```
2. **`Makefile` & `CMakeLists.txt`:** Add `alg/src/forge.c` and `alg/src/cut.c` to `UNIFIED_C_SRCS`, add `include/hyq/cut.h` to `build/header_check.stamp` prerequisites (preventing `r026a` NIT-03), and add `test-cut` target invoking `$(MAKE) -C alg test-cut` and `py/tests/test_cut.py`.

---

## 4. Thin Python Layer (`py/hyq/cut.py`) & Lazy `ffsim` / Qiskit Interop (`py/hyq/cut_ffsim.py`)

### 4.1 Stdlib-Only Core Wrapper (`py/hyq/cut.py`)

`py/hyq/cut.py` uses **only the Python standard library** (`ctypes`, `math`, `concurrent.futures`, `typing`), preserving `import hyq` zero-third-party-dependency purity and `'qising' not in sys.modules` sibling isolation:

- **Import-time ABI guard `_layout_check()`:** Calls `hyq_forge_options_init`, `hyq_cut_options_init`, and `hyq_cut_block_opt_options_init` into 512-byte scratch buffers to verify `struct_size == ctypes.sizeof(T)` (`72`, `80`, `72` B) alongside `ctypes.sizeof` assertions on `HyqForgeEvalResult` (`80` B), `HyqCutPlanInfo` (`48` B), `HyqCutEvalResult` (`88` B), and `HyqCutPsdReport` (`80` B); exposes `HAVE_CUT_SYMBOLS: bool`.
- **Borrow-counted handles & strict validation (Traps `#38` & `#47`):**
  - `CutPlan(circuit, nblocks, qubit_block=None, *, max_block_qubits=None)` (calls `hyq_cut_auto_partition` when `qubit_block is None`, wraps `hyq_cut_plan *` with `_retain` / `_release` borrow counting, exposes `.info`, `.block_qubits`, `.block_branches`, and `.subcircuit(block_k, branch_i, branch_j, imag_part="real") -> OwnedCircuit`).
  - `MuxBackend(backends, *, max_qubits=None, policy="by_block")`: `Backend` subclass retaining every inner `Backend` handle until `MuxBackend.close()` so closing an inner backend early cannot trigger C Use-After-Free.
  - `ForgedVQE(...)`, `CutVQE(...)`, `CutBlockVQE(...)`: `Algorithm` subclasses retaining `opt` / `CutPlan` handles, plus functional helpers `forge_hop_ansatz`, `forge_prep_phi_circuit`, `forge_solve_lambdas`, `forge_eval_energy`, `cut_auto_partition`, `cut_eval_observable`, `cut_eval_matrix_element`, `cut_check_trace_psd`, and `cut_run_multi`.
  - Refuses `bool` for integer arguments and `float`/`str` pre-coercion (Trap `#47`); range-checks every `uint64` bitstring and `size_t` pair index before `ctypes` marshaling (Trap `#38`).
- **`CircuitTap` & `hyq.draw` Sub-Circuit Visualization:** Because `CutPlan.subcircuit(...)` and `forge_prep_phi_circuit(...)` return standard `OwnedCircuit` handles, callers can render any diagonal $n_k$-qubit or off-diagonal $(n_k+1)$-qubit cut-local Hadamard sub-circuit directly via `hyq.draw(sub, output="text" | "svg" | "mpl")`, or wrap any backend in `CircuitTap(backend)` during `cut_run_multi` to inspect the exact routed sub-circuit stream per small QPU.
- **Parallel Cloud Multi-QPU Multiplexing (`Eddins SM.8`):** In addition to C-level `cut_run_multi(alg, backends)`, `py/hyq/cut.py` provides `ParallelMultiQpuDispatcher(backends, max_workers=len(backends))` (a `PythonQpuBackend`-compatible coordinator using `ThreadPoolExecutor`) so when `backends` are `hyq.providers.CloudQpuAdapter` instances (e.g., two or four small QPU queues backed by SQLite WAL `JobManifest`), sub-requests for blocks $B_0, \dots, B_{K-1}$ submit concurrently and resume crash-safely with `0` duplicate cloud jobs.

### 4.2 Lazy `ffsim` & Qiskit Spin-Sector Adapter (`py/hyq/cut_ffsim.py`)

`py/hyq/cut_ffsim.py` is **not** imported by `py/hyq/__init__.py` until explicitly requested (or lazily accessed via `hyq.cut_ffsim`), keeping `hyq` stdlib-only while providing seamless interoperability with standalone `ffsim` (`https://qiskit.github.io/ffsim/dev/how-to-guides/entanglement-forging`) and `hyq.Compiler` (`USE_QISKIT_C=1`):

1. **`from_ffsim_hop_operator(hop_op, *, hop_variant="givens") -> Tuple[OwnedCircuit, List[float]]`:**
   - Duck-types `ffsim.HopGateAnsatzOperator(n_modes, interaction_pairs, thetas)` (without requiring `ffsim` at import time!). Note that `ffsim`'s hop gate $\exp(\theta(c^\dagger_i c_j - c^\dagger_j c_i))$ rotates single-particle amplitudes by $\cos\theta, \pm\sin\theta$, whereas `hyq`'s Givens rotation $\exp(-i\frac{\varphi}{4}(X_i Y_j - Y_i X_j))$ rotates by $\cos(\varphi/2), \pm\sin(\varphi/2)$ with interior Jordan-Wigner parity strings $Z_{i+1 \dots j-1}$ when $|i - j| > 1$. The converter maps each pair $(i, j)$ to exact JW-dressed commuting `HYQ_PAULI_ROT` pairs (`scale = ±0.5`) and maps parameter values $\varphi_r = 2 \theta_r$ so `hyq` reproduces `ffsim.multireference_state_prod` energies to **`<= 1e-12` Ha**!
2. **`blocked_jw_from_fermion_tensors(one_body, two_body_chemist, core_energy=0.0, *, tol=1e-12) -> Observable`:**
   - Converts active-space 1-body $h_{pq}$ (`[N, N]`) and chemist's-notation 2-body $g_{pqrs}$ (`[N, N, N, N]`) spatial tensors (extracted from an `ffsim` Hamiltonian object via `getattr` duck-typing on `one_body_tensor`, `two_body_tensor`, `constant`) into a $2N$-qubit **blocked-spin** (`0..N-1` = $\alpha$, `N..2N-1` = $\beta$) `hyq.Observable`, using zero banned domain words in any identifier, parameter name, or docstring.
3. **`occupations_to_bitstrings(reference_occupations, n_modes) -> List[int]`:**
   - Converts `ffsim`-style spatial or `(occ_a, occ_b)` tuples `[(0, 1), (0, 2), (1, 3)]` (requiring `occ_a == occ_b` for symmetric Schmidt forging, or pairing asymmetric sectors via local `X` bit-flips on $V$) into `uint64` sector bitmasks `b_n = sum(1 << p for p in occ)`.
4. **`compile_forged_subcircuits(circuit_A, bitstrings, compiler_or_hw, **compile_opts)`:**
   - Feeds every generated $N$-qubit `OwnedCircuit` (`|b_n>` and `|\phi^p_{b_n b_m}>`) directly through `hyq.Compiler(hw, backend_kind=HYQ_COMPILER_QISKIT_C, ...)` (mandatory 6-step pass order: route $\to$ fold $\to$ twirl $\to$ 1Q merge $\to$ schedule $\to$ DD) or exports OpenQASM 3 strings via `hyq.providers.emit_qasm3`.
5. **Stdlib Mock Fallback for CI:** When `ffsim` is not installed in the test environment, `py/tests/test_cut.py` exercises `cut_ffsim.py` against a 25-line pure-Python `SimpleNamespace(n_modes=..., interaction_pairs=..., thetas=...)` protocol double AND runs live `import ffsim` parity checks automatically whenever `importlib.util.find_spec("ffsim") is not None`.

---

## 5. Four Mandatory 8-Qubit Hybrid Algorithm Workflows (`4Q+4Q` & Multi-Cut $K = 3, 4$)

Every workflow below has been simulated and numerically verified in Python prior to authoring this blueprint so that all cut counts, register widths, and target figures are exact and achievable.

### 5.1 Workflow 1 — 8Q VQE on the Active-Space Electronic Benchmark (`185` Pauli Terms)

- **System (`Tutorial 4.1` benchmark in blocked-spin JW order, zero banned nouns):** 8-qubit $(2\alpha, 2\beta)$ in 4 active spatial modes (`185` Pauli terms: `1` identity, `28` $A$-only, `28` $B$-only, `128` even-$Y$ $A \otimes B$ cross terms, `0` odd-$Y$ cross terms; $E_{\text{RHF}} = -74.96292721\text{ Ha}$, $E_{\text{FCI}} = -74.99542977\text{ Ha}$, $\Delta E_{\text{corr}} = 32.502558\text{ mHa}$, exact bipartite ground-state Schmidt weights $\vec{\lambda}^* = (+0.990780, -0.110940, -0.075916, -0.010691, +0.009197, -0.009187)$, $\|\vec{\lambda}^*\|_1 = 1.206712$).
- **Arm 1A — Track (a) `4Q + 4Q` Entanglement Forging ($N = 4$, `0` ancillas, max QPU width `4Q`):**
  - *Ansatz:* 3-layer brick-wall `HYQ_FORGE_HOP_EDDINS_CZ` on 4 wires (`9` parameters, $V = U$, `spin_symmetric = 1`) + `SM.10` Jacobi solver over reference bitstrings $\{0\text{b}0011, 0\text{b}0101, 0\text{b}1010\}$ ($k = 3$) and all $\binom{4}{2} = 6$ two-particle bitstrings ($k = 6$).
  - *Verified Energies & Sub-Circuit Budgets:*
    - $k = 1$ (`{0b0011}`): $E = -74.96292721\text{ Ha}$ (`32.503 mHa` error, `1` unique `4Q` circuit — product state cannot capture $\alpha\beta$ correlation).
    - $k = 3$ (`{0b0011, 0b0101, 0b1010}`): **`HYQ_FORGE_HOP_EDDINS_CZ` reaches $E = -74.99412076\text{ Ha}$ (`1.3090 mHa < 1.6 mHa` chemical accuracy!)** using only **$k^2 = 9$ unique `4Q` circuits** per evaluation (odd $p \in \{1, 3\}$ skipped identically!), vs pure Givens (`HYQ_FORGE_HOP_GIVENS`) stalling at `3.6112 mHa` ($k=3$) / `2.8396 mHa` ($k=6$ $SO(4)$ floor).
    - $k = 6$ (`3` layers): $E = -74.99470539\text{ Ha}$ (`0.7244 mHa` error, `36` unique `4Q` circuits); with `4` layers (`12` params), $k = 3$ reaches `0.6045 mHa` and $k = 6$ reaches exact $E_{\text{FCI}}$ (`< 1e-6 mHa`).
    - *Schrödinger vs Heisenberg check:* At converged $\theta^*$, `HYQ_FORGE_PICTURE_SCHRODINGER` (`ENTANGLING` and `PRODUCT` $4^2 = 16$ zero-`CX` preps) and `HYQ_FORGE_PICTURE_HEISENBERG` agree to **`<= 1e-12` Ha**.
- **Arm 1B — Track (b) Leiden Multi-Cut Gate Cutting (`4Q + 4Q` $k_{\text{cuts}} = 2$ AND $K = 4 \times 2\text{Q}$ $k_{\text{cuts}} = 3$):**
  - *`4Q + 4Q` Multi-Cut ($K = 2$, $k_{\text{cuts}} = 2$ cross-sector `CZ`/`RZZ` correlators):* $T = 4$, $T^2 = 16$, deduplicated sub-circuits $= 10 + 10 = 20$ on **`4Q`/`5Q` registers** (runnable on 5-qubit `ibmq_ourense` with `ReadoutFix(5)`!).
  - *`2Q + 2Q + 2Q + 2Q` Multi-Block Multi-Cut ($K = 4$, $k_{\text{cuts}} = 3$ bridge `CZ`s):* $T = 8$, $T^2 = 64$, deduplicated sub-circuits $= 3 + 10 + 10 + 3 = \mathbf{26}$ on **`2Q`/`3Q` registers** (`quantum_size = 8` vs `problem_size = 256`), optimized via `hyq_cut_block_vqe_new` (`HOMOTOPY`), matching uncut 8Q energy at every angle to **`<= 1e-12` Ha**.

### 5.2 Workflow 2 — 8Q Multi-Cut & Forged VQLS ($256 \times 256$ Coupled Linear System $A x = b$)

- **System:** Positive-definite 8-qubit Pauli-LCU operator ($L = 16$ Pauli terms, condition number $\kappa(A) = 17.5850$):
  $$A = 2.5\,I - 0.25\sum_{q=0}^7 X_q - 0.20\bigl(Z_0 Z_1 + Z_2 Z_3 + Z_4 Z_5 + Z_6 Z_7\bigr) - 0.15\bigl(Z_1 Z_2 + Z_3 Z_4 + Z_5 Z_6\bigr), \qquad |b\rangle = H^{\otimes 8}|0^{\otimes 8}\rangle.$$
- **Track (b) Multi-Block Multi-Cut Execution ($K = 4$ blocks of `2Q`: `{0,1}, {2,3}, {4,5}, {6,7}`, $k_{\text{cuts}} = 3$):**
  - *Ansatz (Trap `#1`-compliant staggered `RY-CZ`):* `RY^8 -> intra-block CZs (0,1),(2,3),(4,5),(6,7) -> RY^8 -> 3 CUT bridge CZs (1,2),(3,4),(5,6) -> RY^8 -> intra-block CZs -> RY^8` (`32` parameters, **$k_{\text{cuts}} = 3 \implies T = 8, T^2 = 64$**, max execution width **`3Q`**!).
  - *Cut Cost Evaluation:* Denominator $\langle \psi(\theta) | A^\dagger A | \psi(\theta) \rangle$ (`hyq_observable` from symbolic Pauli product $A^\dagger A$) via `hyq_cut_eval_observable_multi` ($T^2 = 64$, `26` deduplicated `2Q/3Q` circuits); numerator $|\langle b | A | \psi(\theta) \rangle|^2 = |\sum_{l=1}^{16} c_l \langle 0^8 | H^{\otimes 8} A_l V(\theta) | 0^8 \rangle|^2$ via `hyq_cut_eval_matrix_element` (**$T_a = 1$ on uncut $H^{\otimes 8}$, so only $T_a T_b = 8$ linear terms!**).
  - *Verified Performance & Trap `#2` Control:* Converges to solution fidelity $|\langle x^* | \psi(\theta^*) \rangle|^2 = \mathbf{0.981854}$ on `2Q/3Q` circuits (matching uncut 8Q VQLS to `<= 1e-12` at identical $\theta$), beating an equal-budget random-parameter control (Trap `#2`, median fidelity `< 0.12`) by `> 8x`. A companion `4Q + 4Q` ($K = 2, k_{\text{cuts}} = 1$ bridge `(3,4)`, $T = 2, T^2 = 4$) comparison demonstrates the exact $T^2 : 4 \to 64$ variance/circuit tradeoff against `4Q + 4Q` forged LCU VQLS ($k = 2$).

### 5.3 Workflow 3 — 8Q Real-Time Quantum Krylov Diagonalization (`RT-QK` / `NO-QKD`) Across Cut Bridges

- **System:** 8-qubit 3-cluster transverse-field Ising model partitioned into **$K = 3$ horizontal blocks (`3Q + 3Q + 2Q`: `{0,1,2}`, `{3,4,5}`, `{6,7}`)** with 5 strong intra-cluster bonds ($J_{\text{intra}} = 1.0$ on `(0,1),(1,2),(3,4),(4,5),(6,7)`), **2 inter-cluster bridge bonds** ($J_{\text{bridge}} = 0.35$ on `(2,3)` and `(5,6)`), and transverse field $h_x = 0.7$ on all 8 wires ($E_0 = -7.448788$).
- **Multi-Cut Krylov Construction (`M = 2, 3, 4` Krylov basis states $|\psi_m\rangle = (U_{\text{step}}(\Delta t))^m |\psi_{\text{ref}}\rangle$, $\Delta t = 0.40$):**
  - Block-product tilted reference $|\psi_{\text{ref}}\rangle = R_Y(0.65)^{\otimes 8}|0^{\otimes 8}\rangle$ ($E_{\text{init}} = -7.001416$, `0` cuts in reference prep).
  - Each Trotter step $U_{\text{step}}(\Delta t)$ cuts **only** the `2` bridge `HYQ_RZZ(-0.70 * dt)` gates across `(2,3)` and `(5,6)`.
  - Using Toeplitz semigroup matrix elements $S_{m, m'} = \langle \psi_{\text{ref}} | U_{\text{step}}^{m' - m} | \psi_{\text{ref}} \rangle$ and $H_{m, m'} = \langle \psi_{\text{ref}} | H U_{\text{step}}^{m' - m} | \psi_{\text{ref}} \rangle$ evaluated via **`hyq_cut_eval_matrix_element`** ($plan_a = |\psi_{\text{ref}}\rangle$ has **$T_a = 1$**!) followed by `hyq_gevp_solve_hermitian` (`include/hyq/excited.h`, ZNE **off** by default per Trap `#9`):
    - Lag $\delta = 1$ ($M = 2$): $k_{\text{cuts}} = 2 \implies T_b = 4$ (`1 * 4 = 4` linear branch terms! Max QPU width **`4Q`**), $E_{\text{QKD}} = -7.183306$.
    - Lag $\delta = 2$ ($M = 3$): $k_{\text{cuts}} = 4 \implies T_b = 16$ (`16` terms, max width **`4Q`**), $E_{\text{QKD}} = -7.196388$.
    - Lag $\delta = 3$ ($M = 4$): $k_{\text{cuts}} = 6 \implies T_b = 64$ (`64 <= 1024` terms, max width **`4Q`**), $E_{\text{QKD}} = -7.212246$ (matching uncut 8Q `NOQKD` matrix elements $S_{m,m'}, H_{m,m'}$ to **`<= 1e-12`** and halving initial energy error with **zero** variational parameters!).

### 5.4 Workflow 4 — 8Q Multi-Cut QAOA Max-Cut ("Cutting the Circuit to Solve Max-Cut")

- **System:** Weighted 8-vertex clustered graph $G_8$ (`9` edges, exact classical Max-Cut optimum **`6.2000`**, $\min H_C = -6.2000$) partitioned horizontally into **$K = 3$ vertex clusters (`3Q + 3Q + 2Q`)**:
  - Cluster $B_0 = \{0, 1, 2\}$ (triangle, edge weights `1.0`), Cluster $B_1 = \{3, 4, 5\}$ (triangle, weights `1.0`), Cluster $B_2 = \{6, 7\}$ (dimer, weight `1.2`), coupled by **2 inter-cluster bridge edges** $(2, 3)$ and $(5, 6)$ of weight `0.5`.
- **Multi-Cut Scaling Across QAOA Depths $p = 1, 2$ & $K = 4 \times 2\text{Q}$ Comparison:**
  - **$p = 1$ ($K = 3$, `3Q + 3Q + 2Q`, max QPU width `4Q`):** Cuts `2` bridge `HYQ_RZZ` gates $\implies k_{\text{cuts}} = 2, T = 4, T^2 = 16$, running only **$3 + 10 + 3 = 16$ deduplicated `2Q`–`4Q` sub-circuits** (vs `48` naive). Converges to $\langle H_C \rangle = \mathbf{-5.572792}$ (**approximation ratio `0.898837`**), matching uncut 8Q `hyq_qaoa_new` to `<= 1e-12`.
  - **$p = 2$ ($K = 3$, `3Q + 3Q + 2Q`, max QPU width `4Q`):** Cuts `2 * 2 = 4` bridge `HYQ_RZZ` gates $\implies k_{\text{cuts}} = 4, T = 16, T^2 = 256 \le 1024$ (`T_0 = 4, T_1 = 16, T_2 = 4 \implies 10 + 136 + 10 = 156$ deduplicated `2Q`–`4Q` sub-circuits vs `768` naive). Converges to $\langle H_C \rangle = \mathbf{-5.846103}$ (**approximation ratio `0.942920`**).
  - **$p = 1$ Four-Way Cut ($K = 4 \times 2\text{Q}$ clusters with $k_{\text{cuts}} = 3$ bridge edges, max QPU width `3Q`):** $T = 8, T^2 = 64$, `26` deduplicated `2Q/3Q` sub-circuits, demonstrating live multi-QPU execution across 4 simulated 3-qubit nodes via `cut_run_multi`.

### 5.5 Honest Paradigm Comparison Summary

| Metric | Uncut 8Q Baseline | Track (a) `4Q+4Q` Forging (Schrödinger) | Track (a) `4Q+4Q` Forging (Heisenberg) | Track (b) Leiden Gate Cutting ($K$ blocks, $k_{\text{cuts}}$) |
|---|---|---|---|---|
| Required QPU Register Width | $8\text{Q}$ ($9\text{Q}$ Hadamard) | **$4\text{Q}$** (`0` ancillas) | **$4\text{Q}$** (`0` ancillas) | **$\max_k n_k + 1$** (`3Q` for `4x2Q`, `4Q` for `3+3+2`, `5Q` for `4+4`) |
| Circuit Expressivity | Arbitrary $8\text{Q}$ circuit | Bipartite rank-$k$ Schmidt ansatz | Real $U$, $V=U$ symmetric Schmidt ansatz | **Arbitrary $8\text{Q}$ circuit** (exact for all gates) |
| Sub-Circuit Depth | $D_{\text{8Q}}$ | $D_{\text{4Q}} + (d_{n,m}-1)$ (`0` extra in `PRODUCT`) | **$2 D_{\text{4Q}} + O(1)$** (forward + backward) | $D_{\text{block}} + k_{\text{local cuts}}$ (1Q + 1 ancilla 2Q/cut) |
| Shot / Term Scaling | $O(\|w\|_1^2 / \epsilon^2)$ | $O(\|w\|_1^2 \|\lambda\|_1^4 / \epsilon^2)$ (`4^d` if `PRODUCT`) | **$O(\|w\|_1^2 / \epsilon^2)$** (indep. of $\|\lambda\|_1, N$) | $T = \prod S_g = 2^{k_{\text{cuts}}}$, $T^2 = 4^{k_{\text{cuts}}}$ (`CPM`) |
| `ZNE` & `ReadoutFix` | `HYQ_AVERAGES` safe | **Full `ZNE` + `ReadoutFix(4)`** | `HYQ_COUNTS` (`ReadoutFix` skipped, Trap `#42`) | **Full `ZNE` + `ReadoutFix(max_k n_k + 1)`** |

---

## 6. Phase 17 Round Decomposition (`r027a`–`r027d`), Reciprocal Polemos Plan & Kill Gates (`G1`–`G8`)

### 6.1 Four-Round Tactical Decomposition & Reciprocal Cross-Vendor Audit Plan

| Round | Target Writable Scope | Strike Agent | `03_polemos` Red-Team Auditor | Deliverables |
|---|---|---|---|---|
| **`r027a-alg-cut-forge`** | `include/hyq/cut.h`, `alg/src/{forge,cut}.c`, `alg/tests/test_cut.c`, `_tools/check_boundaries.py`, `Makefile`, `CMakeLists.txt` | `claude-opus-hitman` | `carbon` (Gemini Carbon High) | All `25` `hyq_*` C99 exports, `7` zero-pad LP64 structs, Track (a) Schrödinger (`ENTANGLING` + `PRODUCT`) + Heisenberg + `SM.10` Jacobi + HopGate, Track (b) $K$-block partitioner + Appendix A Hadamard lowering + `CPM`/`SPM` + $T\times T$ PSD detector + Ch. 4 `Sub`/`Sign`/`Homotopy` VQE + `mux_backend` / `cut_run_multi`, sanitizer-clean C kill gates `G1`–`G6` & `G8` |
| **`r027b-py-cut-ffsim`** | `py/hyq/cut.py`, `py/hyq/cut_ffsim.py`, `py/hyq/__init__.py`, `py/tests/test_cut.py` | `claude-opus-hitman` | `carbon` (Gemini Carbon High) | Stdlib-only `ctypes` bindings (`_layout_check()`, Traps `#38`/`#47` guards), `CircuitTap`/`hyq.draw` sub-circuit rendering, `ParallelMultiQpuDispatcher` over `hyq.providers`, lazy `ffsim` + `USE_QISKIT_C=1` adapter + pure-stdlib protocol mock tests |
| **`r027c-cut-workflows-gpu`** | `examples/circuit_cutting_forging_8q.py`, `examples/Makefile`, `py/tests/test_cut_gpu.py` | `claude-opus-hitman` | `carbon` (Gemini Carbon High) | All 4 mandatory 8Q hybrid workflows (`VQE`, `VQLS`, `RT-QK`, `QAOA` multi-cut), 5Q `ibmq_ourense` noisy small-QPU execution with `ReadoutFix(4)`/`ReadoutFix(5)`, live `laptop-01` `RTX 3050 Ti` (`sm_86`) CUDA parity (`G7`), fleet runs on `Air`, `laptop-02`, `laptop-01` |
| **`r027d-cut-docs-tutorial`** | `wiki/15-circuit-cutting-and-entanglement-forging.md`, `wiki/CONTEXT.md`, `glossary/circuit-cutting-forging.md`, `glossary/CONTEXT.md`, `map/objects/abi/hyq-cut.md`, `map/`, `wiki/jupyter_tutorials/17_horizontal_circuit_cutting_and_forging_8q.ipynb` | `helium-writer` (Wave 1 draft + Wave 2 live outputs) | **`claude-opus-hitman` (Reciprocal Cross-Vendor Audit!)** | Undergraduate Wiki Ch. `15`, Glossary & System Map cards, and live CPU + `RTX 3050 Ti` Tutorial `4.17` featuring multi-cut circuit drawings, variational-violation plots, Homotopy escape curves, and 4-algorithm 8Q tables |

### 6.2 Strict Quantitative Kill Gates (`G1`–`G8`)

Nothing advances past `02_strike` or `03_polemos` in `r027a`–`r027d` unless **every** applicable quantitative gate passes:

- **`G1` — Multi-Cut & Multi-Block Exact `CPM` Parity (`r027a`, `r027b`):** Across all 6 cuttable gate types (`HYQ_CZ`, `HYQ_CX`, `HYQ_RZZ`, `HYQ_ECR`, `HYQ_SWAP`, and 3-block `HYQ_PAULI_ROT`), for cut counts **$k_{\text{cuts}} \in \{1, 2, 3, 4\}$** and block counts **$K \in \{2, 3, 4\}$** (`4Q+4Q`, `3Q+3Q+2Q`, `2Q+2Q+2Q+2Q`) on random multi-term `hyq_observable`s $H$ (with all $X/Y/Z$ combinations), `|E_cut_cpm - E_uncut_8q| <= 1e-12` on both single-backend and `nbackends = K` `hyq_cut_eval_observable_multi` runs, AND `deduplicate_local = 1` matches `deduplicate_local = 0` to `<= 1e-14` while executing the exact formula $\sum_k T_k(T_k+1)/2$ sub-circuits.
- **`G2` — Cut-Local Hadamard 2Q Gate Count & Budget Cap (`r027a`):** Inspecting `hyq_cut_plan_subcircuit_new` verifies `0` Toffoli (`6-CX`) expansions of internal uncut `CX`/`CZ` gates and exact 2Q count $N_{2\text{Q}}^{\text{internal}}(B_k) + \sum_{g: V_{i_g} \neq V_{j_g}} |\mathrm{supp}_{B_k}(g)|$; setting `k_cuts = 6` rank-2 cuts ($T^2 = 4096 > 1024$) with default `max_cut_terms = 0` (`1024`) returns `HYQ_E_BUDGET` with `0` backend calls.
- **`G3` — Entanglement Forging Exact Parity Across All 3 Modes + 8Q Benchmark Accuracy (`r027a`, `r027c`):**
  1. For random real orthogonal 4Q $U(\theta)$, $k = 3$ bitstrings, and general 8Q observables (including both even-$Y$ and odd-$Y$ cross terms), `SCHRODINGER + ENTANGLING`, `SCHRODINGER + PRODUCT` ($4^d$), `HEISENBERG` (`shots = 0`), and direct $8\text{Q}$ statevector $(U \otimes U)\sum_n \lambda_n |b_n\rangle|b_n\rangle$ all agree within **`<= 1e-12`**, and complex $U \neq V$ agrees between `SCHRODINGER` (`ENTANGLING` & `PRODUCT`) and $8\text{Q}$ statevector within **`<= 1e-12`**.
  2. On the 185-term blocked-spin 8Q active-space benchmark (`E_FCI = -74.99542977 Ha`), 3-layer `HYQ_FORGE_HOP_EDDINS_CZ` (`9` params, $k = 3$ bitstrings `{0b0011, 0b0101, 0b1010}`, `9` unique `4Q` circuits) converges to **`|E_forged - E_FCI| <= 1.5e-3 Ha` (`< 1.6 mHa` chemical accuracy)**.
- **`G4` — Murris Ch. 3 Variational-Bound Counterexamples & $T \times T$ PSD Detector (`r027a`):**
  1. On 2Q cut `HYQ_CX(0, 1)` at input `|01>` (`HYQ_X(1)`), `SPM_CROSS` evaluates `<(Z+I)x(Z+I)> = -2.0` (`|val - (-2.0)| <= 1e-12`, `< 0 = lambda_0`) while `<Z x Z>` stays in `[-1.0 - 1e-12, +1.0 + 1e-12]` across 50 random product inputs, and `hyq_cut_check_trace_psd` reports `is_psd == 0`, `trace_m == 0.0` (`<= 1e-14`), `min_eigval == -0.5` (`<= 1e-12`).
  2. On 3-term `SPM_CUSTOM` `{(0,0), (0,1), (1,0)}` at `|1> x RX(atan(0.5) - pi)|0>`, `hyq_cut_check_trace_psd` reports `is_psd == 0`, `min_eigval == (1 - sqrt(5))/4` (`-0.309016994374947`, `<= 1e-12`), `max_eigval == (1 + sqrt(5))/4` (`<= 1e-12`), unnormalized `<Z x Z> == -sqrt(5)/2` (`-1.118033988749895`, `<= 1e-12`), and trace-normalized `<Z x Z> / Tr(M) == -sqrt(5)` (`-2.236067977499790`, `<= 1e-12`), while `SPM_DIAG` reports `is_psd == 1, algebraic_psd == 1`.
- **`G5` — Murris Ch. 4 Multi-Block Barren-Plateau Escape (`r027a`, `r027c`):** On the 8Q $K = 4$ (`2+2+2+2`), $k_{\text{cuts}} = 3$ (`T = 8, T^2 = 64`) global-observable plateau benchmark initialized at `theta_q = pi/2 - 0.005` ($E^* = -1.0$), under equal inner-step budget (`10` sweeps, `6` inner `PSR_GD` steps/block):
  - Vanilla full-circuit PSR-GD and fixed `HYQ_CUT_SURROGATE_SUB` stall on the plateau (`E > -1e-4`),
  - `HYQ_CUT_SURROGATE_SIGN` escapes immediately (`E < -0.80`) while exhibiting fixed-point bias `E - E* >= 0.03` ($\phi^* \notin \Theta^*$),
  - Default `HYQ_CUT_SURROGATE_HOMOTOPY` escapes the plateau **and** converges to **`|E - E*| <= 2e-3`**.
- **`G6` — Four 8Q Hybrid Workflows & Small-QPU `ReadoutFix` Execution (`r027c`, `r027d`):** All 4 mandatory 8Q workflows (`VQE`, `VQLS` with fidelity `>= 0.97` & `> 5x` random control margin, `RT-QK` $M=4$ cutting error by `>= 45%` with `0` variational params, and `QAOA` $K=3$ Max-Cut reaching ratio `>= 0.89` at $p=1$ and `>= 0.94` at $p=2$) match uncut 8Q evaluations to `<= 1e-12` in exact mode and execute cleanly through 5-qubit `ibmq-ourense-2019-09-29` `SUPEROP_2N` + `ReadoutFix(4)` (Track a) / `ReadoutFix(5)` (Track b).
- **`G7` — Live `RTX 3050 Ti` (`sm_86`) CUDA Parity (`r027c`, `r027d`):** Across `GpuNoiselessSim` (`NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`) and `GpuNoisySim` (`PTM_PAULI`, `SUPEROP_2N`, `TRAJECTORIES`), CPU vs GPU forged and multi-cut evaluations agree to **`<= 1e-12`** (deterministic engines) and within `3.5 sigma` (`TRAJECTORIES` shot sampling), with `compute-sanitizer --tool memcheck` reporting `0` errors.
- **`G8` — Scale Invariance, Sanitizer & Boundary Cleanliness (`r027a`–`r027d`):** `hyq_forge_solve_lambdas_jacobi` and `hyq_cut_check_trace_psd` preserve relative accuracy `<= 1e-11` under Hamiltonian/Gram rescaling $\alpha \in \{10^{-250}, 10^{+250}\}$ (Trap `#30`); `gcc`/`clang` `ASan + UBSan + LSan` (`laptop-01`, `laptop-02`) and `UBSan + Guard Malloc` (`Air`) report `0` errors / `0` leaks; `python3 _tools/check_boundaries.py` and `python3 -I _tools/links.py` both pass with `0` banned domain nouns (as enforced by `_tools/check_boundaries.py::BANNED_WORDS`).

---

### 6.3 Eight Explicit Red-Team Questions for `claude-opus-hitman`

Before `r027a/01_brief` freezes `include/hyq/cut.h`, `claude-opus-hitman` is invited to red-team these 8 concrete architectural attack surfaces:

1. **Shared Cut-Gate Parameters in `hyq_cut_block_vqe_new`:** When a parametric cut gate (e.g., QAOA `gamma_l` driving both intra-block `RZZ`s and cut bridge `RZZ`s, or a cross-block `RZZ(theta_p)`) shares parameter `p` across multiple blocks, updating `p` inside block $\alpha$ also invalidates the cached complement $C_{l, \alpha}$ whenever `p` appears in block $k \neq \alpha$ or in $\alpha_{ij}(\theta)$. Should `hyq_cut_block_vqe_new` restrict block-coordinate caching strictly to **block-exclusive** parameters and update shared/cut-weight parameters in a separate global mini-step at the end of each sweep (default proposal), or recompute $\alpha_{ij}(\theta)$ dynamically while rejecting cross-block tied parameters?
2. **Noisy Gram Non-PSD Handling in `hyq_cut_check_trace_psd`:** Under finite shots (`shots_per_group > 0`), statistical noise on the $T \times T$ subsystem overlap matrix $\hat{G}$ can produce small negative eigenvalues $\mu < 0$ in $\hat{G}$ itself before forming $\hat{G}^{1/2} \tilde{A} \hat{G}^{1/2}$. Is eigenvalue clipping $\hat{G}_+ = \sum_{\mu_a > 0} \mu_a u_a u_a^\dagger$ (with `HYQ_E_NUMERIC` only if $\lambda_{\min}(\hat{G}) < -5\hat{\sigma}_G$ in exact mode `shots == 0`) the cleanest contract, or should `hyq_cut_psd_report` expose `gram_min_eigval` explicitly?
3. **Heisenberg Forging `copysamples` vs Deterministic `HYQ_COUNTS` Mode:** In `HYQ_FORGE_PICTURE_HEISENBERG`, when `shots_per_group > 0` and `copysamples == 0`, allocating `shots_per_group` shots deterministically to each of the $k$ input bitstrings $|b_n\rangle$ has variance bounded by $O(\|\lambda\|_1^2 / S)$ rather than importance-sampled $O(1 / S)$ when $k$ is large and $\lambda_n$ has a long tail. Should `shots_per_group > 0` in Heisenberg mode default to `n ~ lambda_n^2` multinomial shot allocation across the $k$ circuits (giving exact $\mathrm{Var} \le 1/S_{\text{tot}}$ in a single batched `hyq_request` of $\le k$ circuits!)? *(Note: multinomial shot allocation across the $\le k$ circuits achieves BOTH $\le k$ batched items AND exact $O(1/\epsilon^2)$ variance without needing 1-shot-per-item overhead!)*
4. **Asymmetric Spin Sectors ($N_\alpha \neq N_\beta$ or $b_{n, A} \neq b_{n, B}$) in `hyq_forge_eval_energy`:** Open-shell doublets/triplets have $b_{n, A} \neq b_{n, B}$ (`|\psi> = (U x V) sum_n lambda_n |b_{n,A}>|b_{n,B}>`). Should `bitstrings` accept `k` entries (symmetric `b_{n,A} == b_{n,B}`) by default while interpreting an optional `HYQ_FORGE_FLAG_ASYMMETRIC_PAIRS` or `[2 * k]` bitstring layout when `circuit_B_optional != NULL && spin_symmetric == 0`, or keep `bitstrings[k]` and absorb sector bit flips into `circuit_B`?
5. **QWC Grouping Across Shared Cut-Local Hadamard Bodies:** In `hyq_cut_eval_observable`, $M$ Hamiltonian terms induce up to $M$ local Pauli strings $O_{m, k}$ on block $B_k$, many of which are identical or qubit-wise commuting. Deduplicating unique Pauli observables on block $B_k$ *before* QWC clique grouping ensures each distinct $(k, i|_k, j|_k)$ Hadamard body runs only $2 C_k$ shared-body basis tails (where $C_k \le M_k \ll M$ is block $B_k$'s local QWC clique count). Verify no edge case in `core/src/hyq_run.c` or `sim` shared-body tail billing breaks when `nitems` mixes $n_k$-qubit and $(n_k+1)$-qubit bodies (provided shared-body tails for each circuit stay contiguous in `req.items`!).
6. **`HYQ_PAULI_ROT` Multi-Block Cut Rank vs `max_exec_qubits`:** Cutting a 4-wire `HYQ_PAULI_ROT` across $K = 4$ blocks keeps $S_G = 2$ ($T = 2$), and on any block $B_k$ containing 2 wires of `supp(P_k)`, `C_a(P_k)` emits 2 ancilla gates (`CX`/`CZ`) on the *same* ancilla $a = n_k$ (`n_k + 1` qubits total). Confirm `hyq_cut_plan_info.max_exec_qubits = max_k (n_k + (T_k > 1 ? 1 : 0))` remains exact for arbitrary multi-wire `HYQ_PAULI_ROT` cuts.
7. **`hyq_cut_auto_partition` Tie-Breaking Determinism:** When multiple balanced $K$-way partitions achieve the exact same minimal $\sum_{g \text{ cut}} \ln S_g$ (e.g., symmetric ring QAOA), enforce strict lexicographic tie-breaking on `(max_k n_k, sum_k n_k^2, qubit_block[0..n-1])` with canonical block relabeling (`qubit_block[0] == 0`, first new block label incrementing `0, 1, ..., K-1`) so partition plans are 100% platform- and compiler-deterministic.
8. **`hyq_cut_run_multi` Pre-Flight `HYQ_E_BUDGET` Atomicity:** Confirm that if `backends[0]->quote` and `backends[1]->quote` individually fit under `budget`, yet their sum `qcost_0 + qcost_1` (or `acc + sum_b qcost_b`) exceeds `budget->{max_circuits, max_shots, max_seconds}` (with `UINT64_MAX` overflow checks identical to `core/src/hyq_run.c:75–107`), `hyq_cut_run_multi` aborts with `HYQ_E_BUDGET` **before** calling `run()` on *any* backend in `0 .. nbackends - 1`.

---

## Blast Radius (`map/effects/CONTEXT.md`)

- **Hits (Additive Only in Phase 17 `r027a`–`r027d`):**
  - New additive header: `include/hyq/cut.h` (`HYQ_ABI = 3` untouched)
  - New C99 sources & tests: `alg/src/forge.c`, `alg/src/cut.c`, `alg/tests/test_cut.c`
  - New Python modules & tests: `py/hyq/cut.py`, `py/hyq/cut_ffsim.py` (lazy optional), `py/tests/test_cut.py`, `py/tests/test_cut_gpu.py`, re-exports in `py/hyq/__init__.py`
  - Build & firewall updates: `_tools/check_boundaries.py`, `Makefile`, `CMakeLists.txt`, `alg/Makefile`
  - Examples & pedagogy: `examples/circuit_cutting_forging_8q.py`, `wiki/15-circuit-cutting-and-entanglement-forging.md`, `glossary/circuit-cutting-forging.md`, `map/objects/abi/hyq-cut.md`, `wiki/jupyter_tutorials/17_horizontal_circuit_cutting_and_forging_8q.ipynb`
- **Does NOT Hit (Zero Modifications):**
  - Frozen `HYQ_ABI = 3` headers (`include/hyq/core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) and `py/hyq/_abi.py`
  - Prior additive headers (`cal.h`, `qaoa.h`, `gpu.h`, `shadows.h`, `primitives.h`, `ansatz.h`, `excited.h`, `adaptive.h`, `opt_ext.h`, `grad.h`, `dqe.h`)
  - `core/`, `compile/`, `sim/`, `opt/`, `cal/`, and the standalone sibling `qising` track (`include/qising/`, `ising/`, `py/qising/`, `QISING_ABI = 1`)

## Owner Decision

Pending project-owner & `claude-opus-hitman` reciprocal red-team review prior to `r027a/01_brief`.
