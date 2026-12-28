---
title: "Proposal 027 (v2 Pre-Freeze Reconciled): Phase 17 Horizontal Circuit Cutting & Entanglement Forging Blueprint"
description: "Purely additive include/hyq/cut.h (HYQ_ABI = 3 untouched, 22 C99 exports, 7 zero-pad LP64 structs): IBM Entanglement Forging (Schrodinger, stratified Heisenberg, Jacobi) and Leiden Multi-Block Gate Cutting (CPM, SPM, PSD Detector, Murris Homotopy Optimizer) — reconciled with claude-opus-hitman pre-flight review"
status: pre-freeze-reconciled
header: "include/hyq/cut.h"
---

# Proposal 027 (v2) — Phase 17 Engineering Blueprint: Horizontal Circuit Cutting & Entanglement Forging (`include/hyq/cut.h`)

**Author:** Chief Quantum Algorithms & Systems Architect (`carbon`, Gemini Carbon High)  
**Revision:** `v2` (`Pre-Freeze Reconciled` — accepts `H1`–`H8`, §2 Answers `1`–`8`, and §3–§4 kill-gate pins from `claude-opus-hitman`'s reciprocal pre-flight review in `agent_notebook/proposals/p027-opus-redteam-review.md` verbatim; ready for `r027a/01_brief` header freeze)  
**Target Phase:** Phase 17 (`r027a`–`r027d`)  
**Frozen ABI Baseline:** `HYQ_ABI = 3` (`include/hyq/core.h`, frozen at `r001/04_aufhebung`), sibling `QISING_ABI = 1` untouched  
**Verdict:** `ABI_BLOCKER_DETECTED: NO` — zero edits to frozen headers (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) or `py/hyq/_abi.py`

---

## 1. Executive Architecture & `HYQ_ABI = 3` Compatibility Assessment

### 1.1 Architectural Objective: Running $n$-Qubit Hybrid Workflows Across $K$ Small Registers

Phase 17 equips `hyq` with **horizontal quantum circuit partitioning**—executing an $n$-qubit hybrid algorithm (such as an 8-qubit VQE, VQLS, Real-Time Quantum Krylov solver, or QAOA Max-Cut instance) exclusively on sub-circuits of width $n_{\text{exec}} \le \max_k n_k + 1 \ll n$ (e.g., `2Q`–`5Q` registers on a single small QPU such as 5-qubit `ibmq_ourense`, or multiplexed across $K \ge 2$ small cloud QPUs / CUDA simulators through `hyq_cut_mux_backend_new`) and reconstructing global expectation values and cross-state matrix elements in C99.

Two complementary, mathematically distinct horizontal partitioning paradigms are unified under one purely additive C99 header `include/hyq/cut.h` (**`22` C function exports**, **`7` zero-padding LP64 structs**):

1. **Track (a) — IBM Entanglement Forging** (*Eddins, Motta, Gujarati, Bravyi, Mezzacapo, Hadfield & Sheldon, PRX Quantum 3, 010309 (2022) / `arXiv:2104.10220` + optional lazy `ffsim` interop*):
   - **Ansatz-level bipartite forging ($2N \to N + N$, $1 \le N \le 31$):** Represents a $2N$-qubit correlated state across two $N$-qubit spin or subsystem sectors $(A, B)$ via its Schmidt expansion $|\psi\rangle = (U(\theta_A) \otimes V(\theta_B)) \sum_{n=0}^{k-1} \lambda_n |b_{n,A}\rangle_A |b_{n,B}\rangle_B$ ($1 \le k \le 64$, with optional `bitstrings_B_optional` supporting asymmetric open-shell reference configurations `H3`, and strict distinctness validation `H8`).
   - **Zero ancilla overhead:** Every sub-circuit acts strictly on $N$ qubits (e.g., $8\text{Q} \to 4\text{Q}$).
   - **Dual physical pictures:** Implements both **Schrödinger-picture forging** (Eqs. 2–3, `HYQ_AVERAGES`, QWC-grouped, compatible with `hyq_zne_new` and `hyq_readout_fix_new(N)`, supporting both `SM.3` ladder-`CX` $|\phi^p_{b_n b_m}\rangle$ superpositions and zero-`CX` $4^{d_{n,m}}$ product-state initializations) and **Heisenberg-picture forging** (`SM.2` Eqs. 6–21, Lemmas 1–2, forward-backward $U^\dagger W U$ Born transitions on $N$ qubits with $O(1/\epsilon^2)$ shot variance independent of $N$ and $\|\lambda\|_1$ when $U$ is real orthogonal and $V = U$, defaulting under shots to **deterministic largest-remainder proportional stratified allocation** with $n_i \ge 1$ for every $\lambda_i \neq 0$ and zero `shots == 0` leakage `H7`).
   - **Exact classical Schmidt solver & interacting hop fabric:** Embeds `SM.10` Eq. 32 normalized real-symmetric Jacobi diagonalization of the $k \times k$ forged matrix $h_{nm}$ at every outer variational evaluation (with `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS` disclosing concave winner's-curse downward bias on shot-sampled matrices), paired with Eddins Eq. 5's number-preserving **Hop Gate** $h(\varphi) = G(\varphi)\,\mathrm{CZ}$ (whose $-1$ phase on $|11\rangle$ breaks $SO(4) \subset SO(6)$ free-fermion integrability on 4-mode sectors).

2. **Track (b) — Leiden Multi-Block Gate Cutting & Circuit Partitioning** (*Marshall, Gyurik & Dunjko `arXiv:2203.13739`; Marshall, Tura & Dunjko `arXiv:2303.13422`; Casper A. Murris, Leiden University MSc Thesis, June 4, 2023*):
   - **Arbitrary multi-cut & multi-block circuit partitioning ($2 \le K \le 32$ blocks, $k_{\text{cuts}} \ge 1$ cut gates):** Cuts *any* existing $n$-qubit `hyq_circuit` across $K$ horizontal wire blocks $B_0 \sqcup B_1 \sqcup \dots \sqcup B_{K-1} = \{0, \dots, n-1\}$ (e.g., `4Q + 4Q`, `3Q + 3Q + 2Q`, or `2Q + 2Q + 2Q + 2Q`) by decomposing every cross-block multi-qubit gate (`HYQ_CZ`, `HYQ_CX`, `HYQ_RZZ`, `HYQ_ECR`, `HYQ_SWAP`, and multi-block `HYQ_PAULI_ROT`) into its pinned unitary operator-Schmidt sum (`H5`) of rank $S_g \in \{2, 4\}$, yielding $T = \prod_{g=1}^{k_{\text{cuts}}} S_g$ global unitary branches.
   - **Cut-local Hadamard test (`Murris Appendix A`) vs Cross-Circuit `CTRL_BOTH` (`H6`):** Intra-circuit diagonal pairs $(i, i)$ run on $n_k$ qubits (`0` ancillas); intra-circuit off-diagonal pairs $(i, j)$ ($i|_k \neq j|_k$) in `hyq_cut_plan_subcircuit_new` and `hyq_cut_eval_observable` run on $n_k + 1$ qubits controlling **only** the cut single-qubit insertions where $i_g \neq j_g$ (**never** controlling uncut 1Q or internal 2Q gates, emitting **zero** Toffolis and **1** two-qubit ancilla gate per differing cut wire). Cross-circuit matrix elements (`hyq_cut_eval_matrix_element`) between two *distinct* block circuits lower each block factor via `hyq_prim_matrix_element_pauli_new` (`HYQ_OVERLAP_CTRL_BOTH`, $n_k + 1$ qubits, whose 2Q gate count includes controlled internal body gates).
   - **CPM, SPM & Variational-Bound Safety (`Murris Ch. 3 & Appendix B`):** Supports the exact **Circuit Partition Model (`CPM`)** ($I = [T] \times [T]$), **Subset Partition Models (`SPM`)** (`SPM_DIAG`, `SPM_CROSS`, `SPM_CUSTOM`), and a $T \times T$ Gram-factorized trace-operator detector (`hyq_cut_check_trace_psd`, non-exponential in $n$, polynomial $O(T^3)$ in $T = \prod S_g$) reporting both the trace-operator spectrum and unclipped Gram eigenvalues / clipping count (`H4`) with tri-state `is_psd` (`1`, `0`, `-1` under shot noise).
   - **Multi-block barren-plateau optimizers (`Murris Ch. 4`):** Implements cyclic block-coordinate optimization over blocks $\alpha \in \{0, \dots, K-1\}$ with cached complement products $C_{l,\alpha} = \prod_{k \neq \alpha} f_{l,k}(\theta_k)$ under **Sub-Cost** ($t = 1$), **Sign-Cost** ($t = 0$), and **Homotopy Cost** ($t : 0 \to 1$), with plan-time 3-class parameter routing (`block-exclusive` coordinate steps, `coefficient-only` exact classical trigonometric updates with `0` extra quantum calls, and `tied` end-of-sweep global updates with per-parameter version-counter cache invalidation).

```mermaid
flowchart TD
    IN["n-Qubit Hybrid Problem (H, A, cost_H, U(theta))"] --> TA["Track (a): IBM Entanglement Forging (2N -> N + N)"]
    IN --> TB["Track (b): Leiden Gate Cutting (n -> B_0 + ... + B_{K-1}, K = 2..32)"]
    TA --> TA1["Schrodinger (Eqs. 2-3): N-qubit |b_n> & |phi^p> or 4^d product preps"]
    TA --> TA2["Heisenberg (SM.2): N-qubit stratified U^dag W U Born transitions"]
    TA1 --> JAC["SM.10 Scale-Normalized k x k Jacobi Solver (h lambda = E lambda)"]
    TA2 --> JAC
    TB --> TB1["Pinned Operator-Schmidt Lowering (CZ, CX, RZZ, ECR, SWAP, PAULI_ROT; T = prod S_g)"]
    TB1 --> TB2["Block-Local Dedup + App. A Cut-Local Hadamard (0 Toffoli) / Cross CTRL_BOTH (n_k+1)"]
    TB2 --> TB3["CPM / SPM Stitcher + T x T Gram PSD Detector + Ch. 4 3-Class Homotopy Optimizer"]
    JAC --> MUX["Unmodified hyq_run / Evaluators on Single hyq_backend OR hyq_cut_mux_backend_new"]
    TB3 --> MUX
```

### 1.2 Frozen `HYQ_ABI = 3` Contact-Point Audit (`ABI_BLOCKER_DETECTED: NO`)

Every interaction between Phase 17 and the frozen `HYQ_ABI = 3` contracts has been audited directly against `include/hyq/core.h`, `include/hyq/primitives.h`, `core/src/hyq_run.c`, `core/src/ref_sim.c`, `core/src/wrappers.c`, and `sim/src/hyq_sim.cpp`:

| Contact Point | Source Contract Verified | Phase 17 Compatibility & v2 Design Resolution | Blocker? |
|---|---|---|---|
| Mixed-width sub-circuits & QWC tails in one `hyq_request` | `core/src/ref_sim.c` permits `tail->nqubits <= circuit->nqubits`, whereas `sim/src/hyq_sim.cpp:970` enforces `tail->nqubits == circuit->nqubits`; `ref_sim.c:499` `same_body` checks `(circuit, fold, theta values)` on adjacent items | `alg/src/cut.c` always emits basis `tail` circuits of **exact** body width ($n_k$ or $n_k + 1$), deduplicates off-diagonal observables on `(k, i\|_k, j\|_k, O_k, REAL/IMAG)`, and keeps each body's QWC tails strictly contiguous in `req.items` (§2 #5). Interleaving $n_k$ and $n_k + 1$ body groups in one `hyq_request` then works identically across `ref_sim`, CPU/GPU `hyq_sim`, and `PythonQpuBackend`. | **NO** |
| Atomic pre-flight budget enforcement across 1 or $B$ backends (`H1`, §2 #8) | `core/src/hyq_run.c:85–107`: checks `backend->quote` against `budget` using `UINT64_MAX - acc` overflow guards *before* calling `backend->run` | All multi-QPU execution routes through `hyq_cut_mux_backend_new` (`H1`, eliminating duplicate `*_multi` exports). Its `quote()` partitions `req->items` with the **exact same whole-body-group split** that `run()` executes and returns the overflow-checked sum of inner quotes, giving atomic pre-flight `HYQ_E_BUDGET` inside unmodified `hyq_run` for free. If inner backend $b > 0$ fails mid-batch after earlier inner backend(s) ran, the mux writes the already-incurred partial cost into its `error()` string (§2 #8). | **NO** |
| `hyq_readout_fix_new` on sub-circuits | `core/src/wrappers.c:1135–1168`: sets `valid_mask = qubit_mask(w->nqubits) & qubit_mask(circuit->nqubits)` and rejects `(pt->x \| pt->z) & ~valid_mask != 0` with `HYQ_E_ARG` | Track (a) Schrödinger forging runs $N$-qubit `HYQ_AVERAGES` items: `ReadoutFix(N)` works directly. Track (b) block $k$ runs $n_k$-qubit diagonal items and $(n_k+1)$-qubit Hadamard items measuring ancilla bit $n_k$ (`Z_{n_k} O_k`): wrapping with `ReadoutFix(max_k(n_k + (T_k > 1)))` (e.g., `ReadoutFix(5)` on 5Q `ibmq_ourense` for `4Q+4Q` cutting) satisfies `valid_mask` on both `4Q` (`0x0F`) and `5Q` (`0x1F`) items without error. Track (a) Heisenberg forging uses `HYQ_COUNTS` (`ReadoutFix` passes `HYQ_COUNTS` through unmitigated per Trap `#42`). | **NO** |
| Generic body-group multi-QPU routing (`H2`) | `core.h:99–109`: `hyq_item` carries `(circuit, theta, tail, kind, fold, shots, nobs, obs)` with no block tag; `core.h:146–154`: `hyq_backend` vtable `(abi, self, run, error, destroy, quote)` | Zero vtable edits needed. `hyq_cut_mux_backend_new(backends, nbackends, max_qubits_optional, mux_policy)` scans `req->items` into maximal contiguous `(circuit, theta, fold)` **body groups** (never splitting shared bodies so 2Q billing and single-body evolution in `ref_sim.c:605` / `hyq_sim.cpp` stay invariant) and routes whole body groups across width-eligible inner backends (`HYQ_CUT_MUX_BODY_ROUND_ROBIN` or `HYQ_CUT_MUX_BODY_TIGHTEST_FIT`). | **NO** |
| Report semantics (`problem_size` vs `quantum_size`) | `core.h:156–164`: `hyq_report.{problem_size, quantum_size}` | `problem_size = 1ULL << n_global` (e.g., `256` for `8Q`), while `quantum_size = 1ULL << max_exec_qubits` (e.g., `16` for `4Q+4Q` forging, `32` for `4Q+4Q` Hadamard gate cutting, `16` for `3+3+2` gate cutting, `8` for `2+2+2+2` gate cutting)—using the existing frozen report fields for the exact reason they were designed in `r001`. | **NO** |

**Assessment Conclusion:** `ABI_BLOCKER_DETECTED: NO`. `HYQ_ABI` remains `3`; all 30 frozen struct sizes in `py/hyq/_abi.py` remain untouched.

---

## 2. Complete Mathematical Derivations (Zero Hand-Waving)

All gate conventions match `include/hyq/core.h` and `core/src/ref_sim.c` verbatim: $R_P(\theta) = \exp(-i\frac{\theta}{2} P)$, qubit $q$ corresponds to bit $q$ ($2^q$) of computational-basis indices, and `HYQ_PAULI_ROT` encodes $P(x, z) = \bigotimes_{q=0}^{n-1} \sigma_q(x_q, z_q)$ with $\sigma_q(0,0)=I$, $\sigma_q(1,0)=X$, $\sigma_q(0,1)=Z$, $\sigma_q(1,1)=Y$ (verified zero extra scalar phase against `core/src/ref_sim.c:130–163`).

### 2.1 Pinned Unitary Operator-Schmidt Decompositions & Branch-0 Order (`H5`)

Let $B_0 \sqcup B_1 \sqcup \dots \sqcup B_{K-1} = \{0, \dots, n-1\}$ be a $K$-block horizontal partition ($2 \le K \le 32$). Every multi-qubit gate $G$ in `HYQ_ABI = 3` crossing two or more blocks admits an exact unitary operator-Schmidt expansion
$$G = \sum_{r=0}^{S_G - 1} \gamma_r \bigotimes_{k=0}^{K-1} W_{r, k}, \qquad W_{r, k}^\dagger W_{r, k} = I_{2^{n_k}},$$
where each $W_{r, k}$ is a tensor product of native `core.h` 1-qubit gates inside block $B_k$. Both the **decomposition** and the **branch index order** ($r = 0, \dots, S_G - 1$, with **`r = 0` always pinned to the identity / identity-dressed branch**) are frozen ABI contracts (`H5`), because `T`, `full_cpm_terms`, `deduplicated_subcircuits`, and every `SPM` expectation value depend on branch numbering:

| `core.h` Gate | Rank $S_G$ | Pinned Branch-Ordered Operator-Schmidt Sum (Verified `< 2.3e-16` vs `ref_sim.c`) | Native `core.h` 1Q Ops Emitted $(W_{r, q_0}, W_{r, q_1})$ | $\sum_r |\gamma_r|$ |
|---|---|---|---|---|
| `HYQ_CZ(q0, q1)` | $2$ | $\dfrac{1 - i}{2}\,(S_{q_0} \otimes S_{q_1}) + \dfrac{1 + i}{2}\,(S^\dagger_{q_0} \otimes S^\dagger_{q_1})$ | $r=0$ (id-dressed): `(S, S)`, $\gamma_0 = \frac{1-i}{2}$<br>$r=1$ (`ZZ`-dressed): `(SDG, SDG)`, $\gamma_1 = \frac{1+i}{2}$ | $\sqrt{2}$ |
| `HYQ_CX(q0, q1)` | $2$ | $\dfrac{1 - i}{2}\,\bigl(S_{q_0} \otimes \mathrm{SX}_{q_1}\bigr) + \dfrac{1 + i}{2}\,\bigl(S^\dagger_{q_0} \otimes \mathrm{SX}^\dagger_{q_1}\bigr)$<br>$= (S_{q_0} \otimes \mathrm{SX}_{q_1})\!\left[\dfrac{1-i}{2}(I \otimes I) + \dfrac{1+i}{2}(Z \otimes X)\right]$ | $r=0$ (id-dressed): `(S, SX)`, $\gamma_0 = \frac{1-i}{2}$<br>$r=1$ (`ZX`-dressed): `(SDG, SX; X)`, $\gamma_1 = \frac{1+i}{2}$ | $\sqrt{2}$ |
| `HYQ_RZZ(q0, q1, \theta)` | $2$ | $\cos\!\left(\dfrac{\theta}{2}\right)(I_{q_0} \otimes I_{q_1}) - i\sin\!\left(\dfrac{\theta}{2}\right)(Z_{q_0} \otimes Z_{q_1})$ | $r=0$ (identity): `(I, I)`, $\gamma_0 = \cos(\theta/2)$<br>$r=1$ (`ZZ`): `(Z, Z)`, $\gamma_1 = -i\sin(\theta/2)$ | $|\cos\frac{\theta}{2}| + |\sin\frac{\theta}{2}| \le \sqrt{2}$ |
| `HYQ_ECR(q0, q1)` | $2$ | $\dfrac{1}{\sqrt{2}}\,(X_{q_0} \otimes I_{q_1}) - \dfrac{1}{\sqrt{2}}\,(Y_{q_0} \otimes X_{q_1})$ | $r=0$: `(X, I)`, $\gamma_0 = +\frac{1}{\sqrt{2}}$<br>$r=1$: `(Y, X)`, $\gamma_1 = -\frac{1}{\sqrt{2}}$ | $\sqrt{2}$ |
| `HYQ_SWAP(q0, q1)` | $4$ | $\dfrac{1}{2}\,(I\otimes I + X\otimes X + Y\otimes Y + Z\otimes Z)$ | $r=0$: `(I, I)`, $r=1$: `(X, X)`,<br>$r=2$: `(Y, Y)`, $r=3$: `(Z, Z)`, $\gamma_r = \frac{1}{2}$ | $2$ |
| `HYQ_PAULI_ROT(\theta, x, z)` (across $m \ge 2$ blocks) | $2$ | $\cos\!\left(\dfrac{\theta}{2}\right)\bigotimes_{k=0}^{K-1} I_{B_k} - i\sin\!\left(\dfrac{\theta}{2}\right)\bigotimes_{k=0}^{K-1} P_k$, $P_k = \bigotimes_{q \in B_k} \sigma_q(x_q, z_q)$ | $r=0$ (identity): $I_{B_k}$ on all blocks, $\gamma_0 = \cos\frac{\theta}{2}$<br>$r=1$: 1Q Paulis $P_k$ on $B_k$, $\gamma_1 = -i\sin\frac{\theta}{2}$ | $|\cos\frac{\theta}{2}| + |\sin\frac{\theta}{2}| \le \sqrt{2}$ |

> **Source-Verified Notes on `HYQ_CX` (`Murris Ch. 2` & `H5`):**
> 1. Murris Ch. 2 writes $\mathrm{CNOT} = \frac{1}{1+i}(S \otimes HSH + S^\dagger \otimes HS^\dagger H)$, factoring $\frac{1}{1+i} = \frac{1-i}{2}$ out of both terms instead of conjugating the second coefficient to $\frac{1}{1-i} = \frac{1+i}{2}$ (an error of `0.70710678` in max norm). Using $\gamma_0 = \frac{1-i}{2}, \gamma_1 = \frac{1+i}{2}$ with native `HYQ_SX` ($= HSH = e^{+i\pi/4} R_X(+\frac{\pi}{2})$) on $r = 0$ and native `HYQ_SX; HYQ_X` ($= \mathrm{SX}^\dagger = HS^\dagger H = e^{-i\pi/4} R_X(-\frac{\pi}{2})$, matching `include/hyq/primitives.h:55`) on $r = 1$ is exact (`max_err = 2.22e-16`).
> 2. Notice $(S \otimes \mathrm{SX})(I \otimes I) = S \otimes \mathrm{SX}$ (`r = 0`, identity-dressed branch) and $(S \otimes \mathrm{SX})(Z \otimes X) = \mathrm{SDG} \otimes \mathrm{SX}^\dagger$ (`r = 1`, `ZX`-dressed branch). Pinning `r = 0` to the identity-dressed branch is essential: on `G4.2`'s asymmetric subset `{(0,0), (0,1), (1,0)}`, `r = 0` reproduces Murris's $\langle Z \otimes Z \rangle = -\sqrt{5}/2 = -1.118033988749895$, whereas swapping branches `0 <-> 1` gives `-0.670820393249937` (`p027-opus-redteam-review.md` `H5`).
> 3. Cutting a multi-block `HYQ_PAULI_ROT` directly as $\cos(\frac{\theta}{2})I - i\sin(\frac{\theta}{2})P$ gives $S_G = 2$ ($T^2 = 4$) rather than $T^2 = 16$ from lowering to a two-crossing `CX` ladder first.

#### Multi-Index Decoding, Multi-Cut Reconstruction (Murris Theorems 1 & 2) & Covariance-Aware Variance

Order the $k_{\text{cuts}}$ cross-block operations $g = 0, \dots, k_{\text{cuts}} - 1$ by ascending operation index in `circuit->ops`, with ranks $S_0, \dots, S_{k_{\text{cuts}} - 1}$ and $T = \prod_{g=0}^{k_{\text{cuts}} - 1} S_g$. Each flat branch index `branch` $\in \{0, \dots, T - 1\}$ decodes in **mixed-radix little-endian order**:
$$i_g = \left\lfloor \frac{\text{branch}}{\text{stride}_g} \right\rfloor \bmod S_g, \qquad \text{stride}_0 = 1, \quad \text{stride}_{g+1} = \text{stride}_g \cdot S_g, \qquad a_i(\theta) = \prod_{g=0}^{k_{\text{cuts}}-1} \gamma^{(g)}_{i_g}(\theta)$$
(and analogously for block $B_k$'s projected multi-index $i|_k \in \{0, \dots, T_k - 1\}$ over the subset of cuts $\mathcal{G}_k$ touching $B_k$). **Theorem 1** factors the global unitary into $K$ disjoint sub-circuits $C(\theta) = \sum_{i=0}^{T-1} a_i(\theta) \bigotimes_{k=0}^{K-1} U_{i, k}(\theta)$, and **Theorem 2** reconstructs any global Pauli observable $H = \sum_{m=0}^{M-1} w_m \bigotimes_{k=0}^{K-1} O_{m, k}$ over index set $I = [T] \times [T]$ (`CPM`) or $\tilde{I} \subseteq I$ (`SPM`):
$$\langle H \rangle_{\theta}^{\tilde{I}} = \sum_{m=0}^{M-1} w_m \sum_{(i, j) \in \tilde{I}} \alpha_{ij}(\theta) \prod_{k=0}^{K-1} z_{m, k}(i, j; \theta), \qquad \alpha_{ij}(\theta) = a_i(\theta) a_j^*(\theta), \quad z_{m, k}(i, j; \theta) = \langle 0^{\otimes n_k} | U_{j, k}^\dagger(\theta) O_{m, k} U_{i, k}(\theta) | 0^{\otimes n_k} \rangle.$$

**Two Exact Classical Deduplications (Zero Approximation):**
1. **Hermitian Conjugate Folding:** Because $O_{m, k}^\dagger = O_{m, k}$, $z_{m, k}(j, i; \theta) = z_{m, k}(i, j; \theta)^*$ and $\alpha_{ji} = \alpha_{ij}^*$. Every symmetric pair $\{(i, j), (j, i)\} \subseteq \tilde{I}$ ($i < j$) collapses to $2 \operatorname{Re}\bigl(\alpha_{ij} \prod_{k=0}^{K-1} z_{m, k}(i, j; \theta)\bigr)$, halving off-diagonal evaluations.
2. **Block-Local Cut-Signature Deduplication:** With $T_k = \prod_{g \in \mathcal{G}_k} S_g \le T$, $U_{i, k}$ depends only on $i|_k = (i_g)_{g \in \mathcal{G}_k} \in \{0, \dots, T_k - 1\}$. Any pair $(i, j)$ with $i|_k == j|_k$ reuses the $n_k$-qubit diagonal expectation $z_{m, k}(i|_k, i|_k) \in \mathbb{R}$ (`0` ancillas). Across all $K$ blocks, the total distinct sub-circuit count per parameter point is
   $$N_{\text{subcirc}}^{\text{dedup}} = \sum_{k=0}^{K-1} \frac{T_k(T_k + 1)}{2} \ll K \cdot T^2.$$
   *(Example: for $K = 4$ blocks in a chain with $k_{\text{cuts}} = 3$ rank-2 bridge cuts, $T = 8$ and $K \cdot T^2 = 256$, whereas $T_0 = 2, T_1 = 4, T_2 = 4, T_3 = 2$ yields $N_{\text{subcirc}}^{\text{dedup}} = 3 + 10 + 10 + 3 = \mathbf{26}$ distinct sub-circuits.)*

**Covariance-Aware Shot Variance Propagation (`hyq_cut_eval_result.variance`):**  
Under shot sampling (`shots_per_group > 0`), a single deduplicated block measurement $\hat{\mu}_u$ (indexed by unique tuple $u = (k, i|_k, j|_k, O_k, \text{basis})$, where $\text{basis} \in \{\text{DIAG}, \text{REAL}, \text{IMAG}\}$) is reused across many $(m, i, j)$ product terms. Summing per-term variances as if terms were independent ignores the positive/negative covariance from shared factors and under-reports true estimator variance. `alg/src/cut.c` therefore accumulates the **total partial sensitivity** $g_u = \partial \hat{E} / \partial \hat{\mu}_u$ of the reconstructed estimator $\hat{E}$ with respect to each independent measurement $\hat{\mu}_u$ via the delta method:
$$\widehat{\mathrm{Var}}(\hat{E}) = \sum_{u \in \mathcal{U}_{\text{indep}}} \left|\frac{\partial \hat{E}}{\partial \hat{\mu}_u}\right|^2 \widehat{\mathrm{Var}}(\hat{\mu}_u),$$
capturing the full cross-term covariance induced by reusing deduplicated block estimates.

---

### 2.2 Intra-Circuit Cut-Local Hadamard Test (`Murris Appendix A`) vs Cross-Circuit `CTRL_BOTH` (`H6`)

#### Intra-Circuit Off-Diagonal Factors (`hyq_cut_plan_subcircuit_new` & `hyq_cut_eval_observable`, `0` Toffolis)

For two branches $U_{i, k}$ and $U_{j, k}$ of the **same** cut plan (`hyq_cut_plan`), all uncut internal 1Q and 2Q gates in block $B_k$ are identical; the two branches differ **only** at cut sites $g \in \mathcal{G}_k$ where $i_g \neq j_g$.

**Phased-Pauli Dressing-Cancellation Property (§2 #6, Verified `< 5.8e-16` across all Table 2.1 gates):**  
Every local factor $V_r$ in Table 2.1 is a single-qubit Pauli up to a fixed branch-independent 1Q Clifford dressing $D$ ($V_r = D P_r$, e.g., $D = S$ on `CZ`, $D = (S, \mathrm{SX})$ on `CX`, $D = I$ on `RZZ`/`ECR`/`SWAP`/`PAULI_ROT`). Consequently, for every $r \neq s$ with $V_r \neq V_s$, the dressing cancels identically in $V_r V_s^\dagger = D P_r P_s^\dagger D^\dagger = i^p P$ ($p \in \{0, 1, 2, 3\}$, $P \in \{X, Y, Z\}$ or $P_k = \bigotimes_{q \in \mathrm{supp}_{B_k}(P)} \sigma_q$):
- **`CZ` & `CX` ($q_0$ wire):** $V_0 = S, V_1 = \mathrm{SDG} \implies V_0 V_1^\dagger = V_1 V_0^\dagger = +Z$ ($p = 0 \implies \mathrm{CZ}(a, q_0)$).
- **`CX` ($q_1$ wire):** $V_0 = \mathrm{SX}, V_1 = \mathrm{SX}; X = \mathrm{SX}^\dagger \implies V_0 V_1^\dagger = V_1 V_0^\dagger = +X$ ($p = 0 \implies \mathrm{CX}(a, q_1)$).
- **`RZZ` (either wire):** $V_0 = I, V_1 = Z \implies V_0 V_1^\dagger = V_1 V_0^\dagger = +Z$ ($p = 0 \implies \mathrm{CZ}(a, q)$).
- **`ECR` ($q_0$ wire):** $V_0 = X, V_1 = Y \implies V_0 V_1^\dagger = +i Z$ ($p = 1 \implies \mathrm{S}(a);\,\mathrm{CZ}(a, q_0)$), $V_1 V_0^\dagger = -i Z$ ($p = 3 \implies \mathrm{SDG}(a);\,\mathrm{CZ}(a, q_0)$); on $q_1$: $+X$ ($\mathrm{CX}(a, q_1)$).
- **`SWAP` (either wire):** $V_r, V_s \in \{I, X, Y, Z\}$ ($r \neq s$) $\implies V_r V_s^\dagger = i^p P$ ($p \in \{0,1,2,3\}, P \in \{X,Y,Z\}$), lowered as 1Q phase `{I, S, Z, SDG}` on ancilla $a$ plus $\mathrm{CX}(a, q)$ ($P=X$), $\mathrm{SDG}(q);\,\mathrm{CX}(a, q);\,\mathrm{S}(q)$ ($P=Y$), or $\mathrm{CZ}(a, q)$ ($P=Z$).
- **Multi-block `PAULI_ROT`:** $V_0 = I_{B_k}, V_1 = P_k = \bigotimes_{q \in \mathrm{supp}_{B_k}(P)} \sigma_q \implies V_0 V_1^\dagger = V_1 V_0^\dagger = +P_k$ ($p = 0$), controlled wire-by-wire via $w = |\mathrm{supp}_{B_k}(P)|$ ancilla-controlled Paulis on the **same** ancilla wire $a = n_k$ (confirming `max_exec_qubits = max_k(n_k + [T_k > 1])` is exact for arbitrary multi-wire `PAULI_ROT` cuts, §2 #6).

**Exact $(n_k + 1)$-Qubit Cut-Local Hadamard Circuit ($i|_k \neq j|_k$, ancilla $a = n_k$):**
1. Initialize $|0\rangle_a \otimes |0^{\otimes n_k}\rangle$ and apply `HYQ_H(a)`.
2. Traverse block $B_k$'s operations in topological order:
   - Emit every **uncut** 1Q or internal multi-qubit gate **uncontrolled** on data wires $0 \dots n_k - 1$ (**zero Toffoli expansions**).
   - At each cut site $g \in \mathcal{G}_k$: if $V_{i_g} == V_{j_g}$, emit $V_{i_g}$ uncontrolled; if $V_{i_g} \neq V_{j_g}$, emit $V_{j_g}$ uncontrolled followed by $C_a(V_{i_g} V_{j_g}^\dagger)$, applying the 1Q phase gate `{I, S, Z, SDG}` for $i^p$ directly on ancilla $a$ (**`0` extra 2Q gates**, keeping $\alpha_{ij}(\theta) = a_i(\theta) a_j^*(\theta)$ unmodified and making `hyq_cut_plan_subcircuit_new` standalone-exact).
3. Measure $X_a \otimes O_{m, k}$ (`HYQ_PRIM_REAL`: `H(a)` + data basis rotations, **tail width strictly $n_k + 1$**) and $Y_a \otimes O_{m, k}$ (`HYQ_PRIM_IMAG`: `SDG(a); H(a)` + data basis rotations, **tail width strictly $n_k + 1$**) as adjacent items sharing the body:
   $$\langle \Phi_{ij, k} | (X_a \otimes O_{m, k}) | \Phi_{ij, k} \rangle + i \langle \Phi_{ij, k} | (Y_a \otimes O_{m, k}) | \Phi_{ij, k} \rangle = +\langle 0^{\otimes n_k} | U_{j, k}^\dagger O_{m, k} U_{i, k} | 0^{\otimes n_k} \rangle = z_{m, k}(i, j; \theta).$$
4. **Exact 2Q Gate Count (Scoped strictly to `hyq_cut_plan_subcircuit_new`, `G2`):**
   $$N_{2\text{Q}}\!\left(C^{\text{had}}_{k, (i, j)}\right) = N_{2\text{Q}}^{\text{internal}}(B_k) + \sum_{\substack{g \in \mathcal{G}_k \\ V^{(g)}_{i_g, k} \neq V^{(g)}_{j_g, k}}} |\mathrm{supp}_{B_k}(g)|.$$

#### Cross-Circuit Block Factors (`hyq_cut_eval_matrix_element`, `H6` & `G2'`)

When `hyq_cut_eval_matrix_element(plan_a, theta_a, plan_b, theta_b, O_optional, ...)` evaluates $\langle 0^{\otimes n} | U_a(\theta_a)^\dagger O U_b(\theta_b) | 0^{\otimes n} \rangle$ across two **different** global circuits (such as VQLS numerator terms $\langle b | A_l V(\theta) | 0^{\otimes n} \rangle$ in Workflow 2 or Krylov lags $\langle \psi_{\text{ref}} | U_{\text{step}}^\delta | \psi_{\text{ref}} \rangle$ in Workflow 3), the block circuits $A_{i, k}$ and $B_{j, k}$ differ in their uncut bodies as well as cut insertions. Appendix A's cut-local shortcut therefore does not apply; each distinct-body block factor $\langle 0^{\otimes n_k} | A_{i, k}^\dagger O_{m, k} B_{j, k} | 0^{\otimes n_k} \rangle$ is constructed via `hyq_prim_matrix_element_pauli_new` (`HYQ_OVERLAP_CTRL_BOTH`, $n_k + 1$ qubits, `include/hyq/primitives.h:83`). The required QPU register width stays strictly $\le \max_k n_k + 1$ (`3Q` for `4x2Q`, `4Q` for `3+3+2`), while the 2Q gate count follows `primitives.h`'s exact controlled-body lowering (`6 CX` Toffoli class per controlled internal `CX`/`CZ`, `2 CX`/`CZ` per controlled `RX`/`RY`/`RZ`, `1 RZZ` per controlled `S`/`SDG`/`RZZ`, verified by kill gate `G2'`).

---

### 2.3 IBM Entanglement Forging (Eddins et al., *PRX Quantum* 3, 010309 (2022))

#### Schrödinger-Picture Forging (Eqs. 1–4, Asymmetric Sectors `H3`, Distinctness `H8`, SM.3, SM.5, SM.6)

Consider a $2N$-qubit Hamiltonian $H = \sum_{m=0}^{M-1} w_m (P_{m, A} \otimes P_{m, B})$ ($1 \le N \le 31$, $2N \le 62$) partitioned across two $N$-qubit registers $A = \{0, \dots, N-1\}$ and $B = \{N, \dots, 2N-1\}$, and a rank-$k$ forged state ($1 \le k \le 64$) over $k$ **pairwise distinct** sector-$A$ configurations $\{b_{0,A}, \dots, b_{k-1,A}\} \subset \{0, \dots, 2^N - 1\}$ and $k$ **pairwise distinct** sector-$B$ configurations $\{b_{0,B}, \dots, b_{k-1,B}\} \subset \{0, \dots, 2^N - 1\}$ (defaulting to symmetric $b_{n,B} = b_{n,A}$ when `bitstrings_B_optional == NULL`, `H3` & `H8`):
$$|\psi(\theta_A, \theta_B, \vec{\lambda})\rangle = \bigl(U(\theta_A) \otimes V(\theta_B)\bigr) \sum_{n=0}^{k-1} \lambda_n \, |b_{n,A}\rangle_A \otimes |b_{n,B}\rangle_B, \qquad \lambda_n \in \mathbb{R}, \quad \sum_{n=0}^{k-1} \lambda_n^2 = 1 \quad \text{(Eq. 1)}.$$
*(Duplicate bitstrings $b_{n,A} == b_{m,A}$ or $b_{n,B} == b_{m,B}$ for $n \neq m$ make the sector basis non-orthonormal and singularize the $k \times k$ Schmidt eigenproblem, and are rejected immediately with `HYQ_E_ARG`, `H8`.)*

Define the $\mathbb{Z}_4$-phased superposition states $|\phi^p_{x y}\rangle = \frac{|x\rangle + i^p |y\rangle}{\sqrt{2}}$ for $p \in \mathbb{Z}_4 = \{0, 1, 2, 3\}$. Using the exact polarization identity
$$|b_{n,A}\rangle\langle b_{m,A}| \otimes |b_{n,B}\rangle\langle b_{m,B}| + |b_{m,A}\rangle\langle b_{n,A}| \otimes |b_{m,B}\rangle\langle b_{n,B}| = \sum_{p \in \mathbb{Z}_4} (-1)^p |\phi^p_{b_{n,A} b_{m,A}}\rangle\langle \phi^p_{b_{n,A} b_{m,A}}| \otimes |\phi^p_{b_{n,B} b_{m,B}}\rangle\langle \phi^p_{b_{n,B} b_{m,B}}|$$
yields the forged expectation value (**Eqs. 2–3**):
$$\langle H \rangle = \sum_{m=0}^{M-1} w_m \left[ \sum_{n=0}^{k-1} \lambda_n^2 \, \mathcal{E}_A(P_{m,A}; b_{n,A}) \, \mathcal{E}_B(P_{m,B}; b_{n,B}) + \sum_{0 \le n < m' < k} \lambda_n \lambda_{m'} \sum_{p=0}^3 (-1)^p \, \mathcal{E}_A(P_{m,A}; \phi^p_{b_{n,A} b_{m',A}}) \, \mathcal{E}_B(P_{m,B}; \phi^p_{b_{n,B} b_{m',B}}) \right],$$
where $\mathcal{E}_A(P; \varphi) = \langle \varphi | U^\dagger P U | \varphi \rangle$ and $\mathcal{E}_B(P; \varphi) = \langle \varphi | V^\dagger P V | \varphi \rangle$ are standard $N$-qubit `HYQ_AVERAGES` expectations.

**Sampling Overhead (`Eq. 4 & SM.5 Eqs. 27–31`) & Copysampling (`SM.6`):**
- In the unfiltered channel mixture, $\|\mu_{\text{raw}}\|_1 = 2\|\lambda\|_1^2 - 1$; with real-symmetric odd-$p$ skipping ($p \in \{0, 2\}$ only), the channel $L_1$-norm drops to $\|\mu_{\text{even}}\|_1 = \|\lambda\|_1^2$, giving total shot scaling $S_{\text{total}} = O(\|w\|_1^2 \|\lambda\|_1^4 / \epsilon^2)$ (**Eq. 4**).
- When `copysamples == 0` (default), `hyq` evaluates every unique deduplicated $N$-qubit circuit deterministically in a single batched `hyq_request` with `shots_per_group` shots per QWC clique (**never** emitting an item with `shots == 0` when `shots_per_group > 0`, `H7`). When `copysamples = C >= 1`, `SM.6` random channel draws execute $C \ge 1$ shots per draw keyed on Trap `#8` SplitMix64 streams.

#### Exact State-Preparation Circuits (`SM.3`: Entangling Prep vs $4^{d_{n,m}}$ Product-State Prep)

Let $D_{n,m} = \{q \in \{0, \dots, N-1\} : (b_n)_q \neq (b_m)_q\} = \{q_0 < q_1 < \dots < q_{d-1}\}$ with Hamming distance $d = d_{n,m} \ge 1$.

1. **`HYQ_FORGE_PREP_ENTANGLING` (`SM.3`, $d - 1$ `CX` gates, default):**
   - Start from $|0^{\otimes N}\rangle$, apply `HYQ_H(q_0)` on pivot $q_0 = \min D_{n,m}$, apply $\mathbb{Z}_4$ phase gate on $q_0$ (`I` for $p=0$, `HYQ_S` for $p=1$, `HYQ_Z` for $p=2$, `HYQ_SDG` for $p=3$), apply ladder `HYQ_CX(q_{r-1}, q_r)` for $r = 1 \dots d - 1$, and apply `HYQ_X(q)` for every $q$ with $(b_n)_q == 1$ (including $q_0$). Prepares $|\phi^p_{b_n b_m}\rangle$ **exactly** (`< 1e-15`) using strictly $d_{n,m} - 1$ CNOTs.
2. **`HYQ_FORGE_PREP_PRODUCT` (`SM.3 Eqs. 22–26`, zero `CX` gates, $4^{d_{n,m}}$ circuits per subsystem):**
   - With $s_q = -1$ if $(b_n)_q = 0, (b_m)_q = 1$ and $s_q = +1$ if $(b_n)_q = 1, (b_m)_q = 0$ for $q \in D_{n,m}$ (verified `< 1e-14`):
     $$\langle b_n | U^\dagger P_A U | b_m \rangle = \frac{1}{2^d} \sum_{\mathbf{p} \in \mathbb{Z}_4^d} i^{\sum_{r=0}^{d-1} s_{q_r} p_r} \, \langle \Phi(\mathbf{p}) | U^\dagger P_A U | \Phi(\mathbf{p}) \rangle, \qquad |\Phi(\mathbf{p})\rangle = \bigotimes_{q \notin D_{n,m}} |(b_n)_q\rangle \otimes \bigotimes_{r=0}^{d-1} |\phi^{p_r}_{01}\rangle_{q_r}.$$
     `max_product_hamming` defaults to `4` ($4^4 = 256$), rejecting $d_{n,m} > \text{max\_product\_hamming}$ with `HYQ_E_BUDGET`.

#### Number-Preserving Hop Gate (`Eq. 5`), Symmetry Skipping, `SM.10` Jacobi & Sampled Winner's-Curse Disclosure

- **Hop Gate (`Eddins Eq. 5`):** On wires $(q_0, q_1)$ in computational basis $\{|00\rangle, |01\rangle, |10\rangle, |11\rangle\}$:
  $$h(\varphi) = G_{\text{hyq}}(\varphi)\,\mathrm{CZ}_{q_0, q_1} = \exp\!\left(-i\frac{\varphi}{4}(X_{q_0} Y_{q_1} - Y_{q_0} X_{q_1})\right)\mathrm{CZ}_{q_0, q_1} = \begin{pmatrix} 1 & 0 & 0 & 0 \\ 0 & \cos(\varphi/2) & -\sin(\varphi/2) & 0 \\ 0 & \sin(\varphi/2) & \cos(\varphi/2) & 0 \\ 0 & 0 & 0 & -1 \end{pmatrix}.$$
  Pure 1-body Givens gates (`+1` on $|11\rangle$) generate only free-fermion $SO(4) \subset SO(6)$ on $\binom{4}{2} = 6$ two-particle determinants (`2.8396 mHa` floor at $k = 6$), whereas the `-1` `CZ` phase in $h(\varphi)$ spans all of $SO(6)$, reaching `1.3090 mHa` at $k = 3$ (3 layers, pairs `(0,1),(2,3),(1,2)` per layer, 9 params) and `0.0000 mHa` at $k = 6$ (4 layers) while preserving exact particle numbers and `grad.h` Fourier degree $R_p = 1$ (`base_scale = 0.5`).
- **Single-Subsystem & Real-Circuit Odd-$p$ Selection Rules (`skip_pauli_symmetries == 1`):**
  1. *Single-subsystem skip:* When $P_{m, B} = I_B$ (or $P_{m, A} = I_A$), $\langle b_{n,B} | V^\dagger I_B V | b_{m',B} \rangle = \delta_{n, m'}$ by distinctness (`H8`), so **100% of off-diagonal pairs ($n < m'$) vanish identically**.
  2. *Real-circuit $Y$-parity selection:* When $U$ and $V$ contain only real-amplitude gates, $n_Y(P_A) + n_Y(P_B)$ odd implies $2\operatorname{Re}(\text{real} \times \text{imag}) \equiv 0$; when $n_Y(P_A)$ and $n_Y(P_B)$ are both even (holding for **128 / 128** cross-sector terms of the 185-term blocked-spin 8Q benchmark), $\sum_{p=0}^3 (-1)^p \mathcal{E}_A(\phi^p)\mathcal{E}_B(\phi^p) = \mathcal{E}_A(\phi^0)\mathcal{E}_B(\phi^0) + \mathcal{E}_A(\phi^2)\mathcal{E}_B(\phi^2) - 2 D_A D_B$ with $D_A = \frac{1}{2}(\mathcal{E}_A(b_{n,A}) + \mathcal{E}_A(b_{m',A}))$, skipping $p \in \{1, 3\}$ completely and reducing unique $N$-qubit circuits for $V = U, b_B = b_A$ to **$k^2$** (`9` circuits at $k = 3$).
- **Exact Classical Jacobi Solver (`SM.10 Eq. 32`) & Noisy Winner's-Curse Disclosure:**
  `hyq_forge_solve_lambdas_jacobi` checks `isfinite`, normalizes $h / h_{\max}$ (Traps `#30`, `#33`), runs cyclic Jacobi rotations skipping subnormal pivots `!(|h_pq| > 1e-30)`, rescales $E_0$, and canonicalizes $\lambda_{\arg\max |\lambda_n|} > 0$. **Statistical honesty disclosure (§4 of `p027-opus-redteam-review.md`):** Because $\lambda_{\min}(\cdot)$ is concave over symmetric matrices, evaluating `HYQ_FORGE_LAMBDA_JACOBI` on a shot-noisy matrix $\hat{h}$ ($k > 1$, `shots_per_group > 0`) has **downward winner's-curse bias** $\mathbb{E}[\lambda_{\min}(\hat{h})] \le \lambda_{\min}(\mathbb{E}[\hat{h}])$ (and can dip below $E_{\text{FCI}}$). `hyq_forge_eval_energy` explicitly sets `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS` (`1u << 16`) in `out->flags` whenever `shots_per_group > 0 && lambda_mode == HYQ_FORGE_LAMBDA_JACOBI && k > 1`; for an unbiased final energy estimate under shots, callers evaluate an independent hold-out shot batch with `HYQ_FORGE_LAMBDA_FIXED` at the converged $\vec{\lambda}^*$.

#### Heisenberg-Picture Forging (`SM.2 Eqs. 6–21, Lemmas 1–2`) & Stratified Shot Contract (`H7`, §2 #3)

When $U$ is real orthogonal ($U^\dagger = U^\top$), $V = U$ (`spin_symmetric == 1`, `bitstrings_B_optional == NULL`), and $\lambda_n \in \mathbb{R}$ ($\sum_{n=0}^{k-1} \lambda_n^2 = 1$), every symmetrized cross-sector expectation $\mathcal{S}(O_1, O_2) = \frac{1}{2}\langle \psi | (O_1 \otimes O_2 + O_2 \otimes O_1) | \psi \rangle$ reduces to $N$-qubit forward-backward Born transitions $\mathcal{B}(W) = \sum_{n,m=0}^{k-1} \lambda_n \lambda_m |\langle b_m | U^\dagger W U | b_n \rangle|^2$ (verified `< 2.8e-16` across all $225$ two-qubit Pauli pairs):
1. **Opposite $Y$-parity ($n_Y(O_1) + n_Y(O_2)$ odd):** $\mathcal{S}(O_1, O_2) \equiv 0$.
2. **Identical Paulis ($O_1 = O_2$):** $\mathcal{S}(O_1, O_1) = (-1)^{n_Y(O_1)} \mathcal{B}(O_1)$.
3. **Anti-commuting Paulis ($\{O_1, O_2\} = 0$, same $Y$-parity, `SM.2 Lemma 1`):** With Hermitian $P_{12} = -i O_1 O_2$ and $V_\pm = \mathrm{PAULI\_ROT}(\pm\frac{\pi}{2}, P_{12}) O_1$, $\mathcal{S}(O_1, O_2) = \frac{(-1)^{n_Y(O_1)}}{2}(\mathcal{B}(V_+) - \mathcal{B}(V_-))$.
4. **Commuting distinct Paulis ($[O_1, O_2] = 0, O_1 \neq O_2$, same $Y$-parity, `SM.2 Lemma 2`):** With $O_3 = O_1 O_2$ and $\tilde{W}_{a, b} = \mathrm{PAULI\_ROT}(-a\frac{\pi}{2}, O_1)\,\mathrm{PAULI\_ROT}(-b\frac{\pi}{2}, O_2)\,\mathrm{PAULI\_ROT}(+a b\frac{\pi}{2}, O_3)$ for $(a, b) \in \{\pm 1\}^2$, $\mathcal{S}(O_1, O_2) = (-1)^{n_Y(O_1)}\bigl[\frac{1}{2}\sum_{a,b} a b\,\mathcal{B}(\tilde{W}_{a,b}) + \sum_{n=0}^{k-1} \lambda_n^2 \langle b_n | U^\dagger O_3 U | b_n \rangle\bigr]$.

**Deterministic Stratified Shot Allocation & Zero-Shot Prohibition (`H7`, §2 #3):**
- In `core.h:106`, `HYQ_AVERAGES` with `shots == 0` means **exact oracle evaluation** (`HYQ_FLAG_EXACT`), while `HYQ_COUNTS` with `shots == 0` is invalid (`HYQ_E_ARG`). Rounding a small-weight stratum $i$ ($\lambda_i \neq 0$) down to `0` shots would silently turn an `HYQ_AVERAGES` diagonal correction into an exact oracle call inside a sampled run! Therefore, when `shots_per_group > 0`, `alg/src/forge.c` **never emits any `HYQ_AVERAGES` or `HYQ_COUNTS` item with `shots == 0`**.
- **Default (`copysamples == 0`):** Let $\mathcal{A} = \{i \in \{0, \dots, k-1\} : \lambda_i \neq 0\}$ ($k_{\text{act}} = |\mathcal{A}| \ge 1$; strata with $\lambda_i == 0$ exactly have zero contribution and emit `0` items) with weights $p_i = \lambda_i^2 / \sum_{j \in \mathcal{A}} \lambda_j^2$. Given shot budget $S = \max(\text{shots\_per\_group}, k_{\text{act}})$, allocate $n_i = 1 + \lfloor (S - k_{\text{act}}) p_i \rfloor$ shots to each $i \in \mathcal{A}$ and distribute the remaining $(S - k_{\text{act}}) - \sum_{i \in \mathcal{A}} \lfloor (S - k_{\text{act}}) p_i \rfloor$ shots one apiece in descending order of fractional remainder (tie-broken by ascending index $i$), guaranteeing $n_i \ge 1$ and $\sum_{i \in \mathcal{A}} n_i = S$ deterministically with **zero RNG**. Each stratum mean $\hat{r}_i$ (e.g., $\frac{1}{n_i}\sum_{y} c_{i,y} (\lambda_y / \lambda_i)$ for `HYQ_COUNTS`, or $\hat{\mu}_i$ for `HYQ_AVERAGES`) is re-weighted by its **exact** probability $p_i$ ($\hat{\mathcal{B}} = \sum_{i \in \mathcal{A}} p_i \hat{r}_i$, NOT $n_i / S$), achieving unbiasedness with stratified variance $\mathrm{Var}_{\text{strat}} \le 1 / S_{\text{eff}}$ ($\le$ i.i.d. importance sampling, independent of $N$ and $\|\lambda\|_1$) and reporting actual allocated shots in `cost`.
- **Opt-in random importance sampling (`copysamples >= 1`, `SM.6`):** Draws strata $i \sim p_i$ via Trap `#8` keyed SplitMix64 streams and executes `shots = copysamples >= 1` per draw.

---

### 2.4 Breaking the Variational Principle (`Murris Ch. 3 & Appendix B`), `H4` Gram Spectrum & `CX` Counterexamples

Define the trace operator (**Murris Eq. 3.4**) over $\tilde{I} \subseteq [T] \times [T]$ (with $|v_i(\theta)\rangle = a_i(\theta) \bigotimes_{k=0}^{K-1} U_{i, k}(\theta)|0^{\otimes n_k}\rangle$):
$$M^{\tilde{I}}(\theta) = \sum_{(i, j) \in \tilde{I}} |v_i(\theta)\rangle\langle v_j(\theta)|, \qquad M^{\tilde{I}}_{\text{sym}}(\theta) = V \tilde{A} V^\dagger, \qquad \tilde{A}_{ij} = \frac{1}{2}\bigl(\mathbf{1}_{(i,j)\in\tilde{I}} + \mathbf{1}_{(j,i)\in\tilde{I}}\bigr).$$
- **Murris Theorem 3 & Appendix B.1–B.2:** When $\mathrm{Tr}(M^{\tilde{I}}(\theta)) > 0$, $\mathrm{Tr}(M^{\tilde{I}} O)/\mathrm{Tr}(M^{\tilde{I}}) \ge \lambda_0(O)$ holds for all Hermitian $O$ **if and only if** $M^{\tilde{I}}_{\text{sym}}(\theta) \succeq 0$. Dropping even one diagonal element $(0,0)$ from $[2]\times[2]$ produces $\mathrm{spec}(\tilde{A}) = \frac{1 \pm \sqrt{5}}{2}$ (indefinite whenever $|v_0\rangle, |v_1\rangle$ are linearly independent), while state-independent binary PSD subsets reduce to disjoint principal cliques $\bigsqcup_x (S_x \times S_x)$ (`algebraic_psd == 1`, e.g., `SPM_DIAG`).
- **$T \times T$ Gram-Factorized PSD Detector (`hyq_cut_check_trace_psd`, `H4` & §2 #2 — non-exponential in $n$, polynomial $O(T^3)$ in $T = \prod S_g$, exponential in $k_{\text{cuts}}$ capped by `max_cut_terms`):**
  1. Measure the $T \times T$ subsystem-factored Gram matrix $G_{ij}(\theta) = \langle v_i | v_j \rangle = a_i^* a_j \prod_{k=0}^{K-1} \langle 0^{\otimes n_k} | U_{i, k}^\dagger U_{j, k} | 0^{\otimes n_k} \rangle$ via cut-local Hadamard overlaps and diagonalize $G$ (scale-normalized by $\max |G_{ij}|$, Trap `#30`), recording the **unclipped** extremal eigenvalues `gram_min_eigval` $= \lambda_{\min}(G)$ and `gram_max_eigval` $= \lambda_{\max}(G)$.
  2. **Exact mode (`shots_per_group == 0`):** $G$ must be PSD up to roundoff; if `gram_min_eigval < -1e-13 * gram_max_eigval` (relative tolerance preserving `G8`'s $10^{\pm 250}$ scale invariance), return `HYQ_E_NUMERIC`. Eigenvalues in `[-1e-13 * gram_max_eigval, 0)` are clipped to `0` to form $G_+$ (`gram_clipped` records the clipped count).
  3. **Shot mode (`shots_per_group > 0`):** Statistical noise can make $\hat{G}$ slightly indefinite; project $\hat{G} \mapsto \hat{G}_+ = \sum_{\mu_a > 0} \mu_a u_a u_a^\dagger$, record `gram_clipped`, and form the factor $L$ ($G_+ = L L^\dagger$).
  4. Compute the nonzero spectrum of $M^{\tilde{I}}_{\text{sym}}$ (identical by similarity to the nonzero spectrum of $G_+^{1/2} \tilde{A} G_+^{1/2}$ and $\tilde{A} G_+$) from the explicitly Hermitian $T \times T$ matrix $L^\dagger \tilde{A} L$. In exact mode, `is_psd = (min_eigval >= -rel_tol * max(|min_eigval|, |max_eigval|)) ? 1 : 0` (`rel_tol = psd_tol > 0 ? psd_tol : 1e-12`). In shot mode, propagate first-order overlap variance to $\hat{\sigma}_{\min}$ and set **tri-state `is_psd`**: `1` if `min_eigval > +z * sigma_hat`, `0` if `min_eigval < -z * sigma_hat`, and **`-1` (undetermined under shot noise)** whenever `|min_eigval| <= z * sigma_hat` ($z = \text{psd\_tol} > 0 ? \text{psd\_tol} : 2.0$).

**Exact Closed-Form 2-Qubit `HYQ_CX(0, 1)` Counterexamples (`Murris Ch. 3.2`, Pinned Branch-0 Form `H5`):**  
With input $|a\rangle_0 \otimes |b\rangle_1$ before a single cut `HYQ_CX(0, 1)` in Table 2.1's pinned rank-2 unitary form ($|v_0\rangle = \frac{1-i}{2} S|a\rangle \otimes \mathrm{SX}|b\rangle$, $|v_1\rangle = \frac{1+i}{2} \mathrm{SDG}|a\rangle \otimes \mathrm{SX}^\dagger|b\rangle$):
1. **`SPM_CROSS` ($\tilde{I} = \{(0, 1), (1, 0)\}$, $\mathrm{Tr}(M^{\tilde{I}}) \equiv 0$):** $\mathrm{Tr}(M^{\tilde{I}}(Z \otimes Z)) = \langle b | Z | b \rangle \in [-1, +1]$ never violates $-1$, whereas on $O' = (Z + I) \otimes (Z + I) \succeq 0$ ($\lambda_0(O') = 0$) at $|0\rangle \otimes |1\rangle$ (`HYQ_X(1)`), $\mathrm{spec}(M^{\tilde{I}}) = \{-\frac{1}{2}, 0, 0, +\frac{1}{2}\}$ and $\mathrm{Tr}(M^{\tilde{I}} O') = \mathbf{-2.000000000000000} < 0$.
2. **`SPM_CUSTOM` ($\tilde{I} = \{(0, 0), (0, 1), (1, 0)\}$, $\mathrm{Tr}(M^{\tilde{I}}) \equiv \frac{1}{2}$, `HYQ_CX(0, 1)` identity-dressed branch `0`):** At $|1\rangle \otimes R_X(\arctan(\tfrac{1}{2}) - \pi)|0\rangle$, $\langle v_0 | v_1 \rangle = 0$, $\mathrm{spec}(M^{\tilde{I}}) = \{\frac{1 - \sqrt{5}}{4}, 0, 0, \frac{1 + \sqrt{5}}{4}\} = \{-0.309016994374947, 0, 0, +0.809016994374947\}$, unnormalized $\langle Z \otimes Z \rangle = -\frac{\sqrt{5}}{2} = \mathbf{-1.118033988749895} < -1$, and trace-normalized $\langle Z \otimes Z \rangle / \mathrm{Tr}(M^{\tilde{I}}) = -\sqrt{5} = \mathbf{-2.236067977499790} < -1$.

---

### 2.5 Multi-Block Barren-Plateau Coordinate Optimizers (`Murris Ch. 4`) & 3-Class Parameter Routing (§2 #1)

At `hyq_cut_block_vqe_new` construction, every circuit parameter $p \in \{0, \dots, n_{\text{params}} - 1\}$ is classified deterministically from all `hyq_op.a[r].param` references into three disjoint classes (§2 #1):
- **(a) Block-exclusive parameters** (used solely by uncut internal operations inside a single block $B_\alpha$): updated during block $\alpha$'s `inner_steps` coordinate updates (`PSR_GD`, `ROTOSOLVE`, or `COBYLA`) against cached complement factors $C_{l, \alpha} = \prod_{k \neq \alpha} f_{l, k}(\theta_k)$.
- **(b) Coefficient-only parameters** (used solely by cut cross-block gate angles, e.g., an independent bridge `HYQ_RZZ` or multi-block `HYQ_PAULI_ROT`): because Table 2.1's inserted local 1Q gates (`I`, `Z`, `P_k`) are parameter-free, $\theta_p$ enters **only** through the classical coefficients $\alpha_{ij}(\theta)$! With all block values $f_{l, k}$ already cached, the objective is a classical trigonometric polynomial in $\theta_p$ and is **updated exactly and classically in closed form (Rotosolve-style) with `0` extra quantum evaluations per sweep**.
- **(c) Tied parameters** (shared across multiple blocks or across an internal op and a cut gate — e.g., QAOA $\gamma_l$ driving both intra-block and bridge `HYQ_RZZ`s in Workflow 4): **never rejected**; updated in a global mini-step at the end of each sweep via full evaluation. Every block cache entry keys on a **per-parameter monotonic version counter** `param_epoch[p]`, guaranteeing exact deterministic invalidation whenever a tied parameter moves.

For block-exclusive updates on block $\alpha$, let $l = (m, i, j)$ index active triples with $c_l = w_m \alpha_{ij}$ and $\tilde{C}_{l, \alpha}(t) = (C_{l,\alpha} / |C_{l,\alpha}|)|C_{l,\alpha}|^t$ for $|C_{l,\alpha}| > \tau_{\text{zero}}$ (else `0`, $\tau_{\text{zero}} = 10^{-30}$, Trap `#33`):
1. **Sub-Cost (`Eq. 4.2`, $t = 1$):** $f_\alpha^{\text{sub}}(\theta_\alpha) = \operatorname{Re}\bigl(\sum_l c_l f_{l,\alpha}(\theta_\alpha) C_{l,\alpha}\bigr)$ — exact slice, gradient still suppressed by $|C_{l,\alpha}| \sim 2^{-\Omega(n)}$ on global observables.
2. **Sign-Cost (`Eq. 4.3`, $t = 0$):** $f_\alpha^{\text{sign}}(\theta_\alpha) = \operatorname{Re}\bigl(\sum_l c_l f_{l,\alpha}(\theta_\alpha) \tilde{C}_{l,\alpha}(0)\bigr)$ — $O(1)$ Sweep-0 escape gradient, with explicit fixed-point caveat $\phi^* \notin \Theta^*$ when $T > 1$ (`9.26e-2` bias on 8Q $K=4, k_{\text{cuts}}=3$).
3. **Homotopy Cost (`Eq. 4.4`, $t_s : 0 \to 1$):** Holds $t_s = t_{\text{start}} = 0$ for `homotopy_warmup_sweeps` ($S_{\text{warm}} = 3$) to escape the plateau, then ramps linearly to $t_{\text{end}} = 1$ to recover the exact Sub-Cost optimum (`3.54e-4` error on 8Q $K=4, k_{\text{cuts}}=3$).

---

### 2.6 Fundamental Complexity & Non-Unitality Lower Bounds (`Marshall, Tura & Dunjko, arXiv:2303.13422`)

Per `_shared/honesty-rules.md`, `hyq` discloses the exact complexity boundaries of horizontal partitioning:
- **Theorems 2 & 3 (`arXiv:2303.13422`):** Cutting even a single qubit out of a polynomial-depth circuit across $k_{\text{cuts}}$ interactions with $\mathrm{poly}(k_{\text{cuts}}, n)$ channel terms and polynomial classical post-processing would imply $\mathsf{BPP} = \mathsf{BQP}$; unitary-independent gate cutting obeys the unconditional lower bound $L = \Omega(2^{k_{\text{cuts}}})$ ($T^2 = 4^{k_{\text{cuts}}}$ coherent branch pairs), while Schrödinger forging scales as $O(\|w\|_1^2 \|\lambda\|_1^4 / \epsilon^2)$.
- **Corollary 4 (Necessity of Non-Unital Channels):** Valid circuit cutting requires non-unital quantum channels ($\Phi(I) \neq I$)—realized in Track (b) by freshly initialized $|0\rangle_a\langle 0|_a$ Hadamard-test ancillas and in Track (a) by fresh low-entropy reference states $|b_n\rangle\langle b_n|$ and $|\phi^p_{b_n b_m}\rangle\langle\phi^p_{b_n b_m}|$.
- **Budget Guard in `include/hyq/cut.h`:** `hyq_cut_options.max_cut_terms` defaults to `HYQ_CUT_DEFAULT_MAX_TERMS = 1024`, returning `HYQ_E_BUDGET` deterministically before allocation or backend execution whenever $|\tilde{I}|$ exceeds the cap.

---

## 3. Exact Additive C99 API Specification (`include/hyq/cut.h`, v2 Reconciled)

### 3.1 Complete C99 Header (`include/hyq/cut.h`)

Verified `rc = 0` under both `clang -std=c99 -pedantic -Wall -Wextra -Wpadded -Werror -fsyntax-only` and `clang++ -std=c++17 -Wall -Wextra -Wpadded -Werror -fsyntax-only` (**`0` bytes** of implicit compiler padding across all **`7` structs**; **`22` `hyq_*` C99 function exports**):

```c
/* hyq/cut.h - Horizontal Circuit Cutting & Entanglement Forging (Phase 17, r027a, v2 pre-freeze reconciled):
   Track (a): IBM Entanglement Forging (Eddins et al., PRX Quantum 3, 010309, 2022 / arXiv:2104.10220)
              Schrodinger (SM.3 entangling & 4^d product init) + Heisenberg (SM.2 stratified) + SM.10 Jacobi solver.
   Track (b): Leiden Multi-Block Gate Cutting (Marshall-Gyurik-Dunjko arXiv:2203.13739, Marshall-Tura-Dunjko
              arXiv:2303.13422, Murris 2023) for 2 <= K <= 32 blocks, cut-local Hadamard tests (App. A),
              CPM/SPM trace-operator PSD violation detector (Ch. 3), and Sub/Sign/Homotopy optimizers (Ch. 4).
   Additive to HYQ_ABI = 3: includes core.h, opt.h and primitives.h only; pure C99, zero mutable global state.

   Pinned Operator-Schmidt Decomposition & Branch-Index Contract (H5):
   - Cut ops g = 0 .. ncut_ops - 1 are ordered by ascending op index in circuit->ops. Global branch index
     branch in 0 .. T - 1 decodes in mixed-radix little-endian order: i_g = (branch / stride_g) % S_g with
     stride_0 = 1, stride_{g+1} = stride_g * S_g (and analogously for block k's local index i|_k in 0 .. T_k - 1).
   - Every cuttable gate G = sum_{r=0}^{S_g - 1} c_r (A_{r,0} (x) A_{r,1} ...) uses the exact branch order below
     (branch r = 0 is ALWAYS the identity / identity-dressed branch):
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | Gate                 | S_g | r     | Coeff c_r   | Local 1Q ops  | A_r A_s^dag = i^p P (r != s) & C_a(i^pP) |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_CZ(q0, q1)       |  2  | r = 0 | (1 - i) / 2 | q0:S,   q1:S  | q0:+Z, q1:+Z (1Q S dressing cancels);    |
     |                      |     | r = 1 | (1 + i) / 2 | q0:SDG, q1:SDG| CZ(a, q0) / CZ(a, q1), 0 anc phase ops   |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_CX(q0, q1)       |  2  | r = 0 | (1 - i) / 2 | q0:S,   q1:SX | q0:+Z, q1:+X ((S,SX) dressing cancels;   |
     | (rank-2 unitary,     |     | r = 1 | (1 + i) / 2 | q0:SDG,       | SX^dag emitted as native HYQ_SX; HYQ_X); |
     | identity-dressed r=0)|     |       |             | q1:SX;X       | CZ(a, q0) / CX(a, q1), 0 anc phase ops   |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_RZZ(q0, q1, th)  |  2  | r = 0 | cos(th / 2) | q0:I,   q1:I  | q0:+Z, q1:+Z;                            |
     |                      |     | r = 1 | -i sin(th/2)| q0:Z,   q1:Z  | CZ(a, q0) / CZ(a, q1), 0 anc phase ops   |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_ECR(q0, q1)      |  2  | r = 0 | +1 / sqrt(2)| q0:X,   q1:I  | q0: A_0 A_1^dag = +i Z (S(a);CZ(a,q0)),  |
     |                      |     | r = 1 | -1 / sqrt(2)| q0:Y,   q1:X  |     A_1 A_0^dag = -i Z (SDG(a);CZ(a,q0));|
     |                      |     |       |             |               | q1: +X (CX(a, q1))                       |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_SWAP(q0, q1)     |  4  | r = 0 | 1 / 2       | q0:I,   q1:I  | sigma_r sigma_s = i^p P (p in 0..3,      |
     |                      |     | r = 1 | 1 / 2       | q0:X,   q1:X  | P in {X,Y,Z}); 1Q phase {I,S,Z,SDG} on a |
     |                      |     | r = 2 | 1 / 2       | q0:Y,   q1:Y  | + CX(a,q) / SDG(q);CX(a,q);S(q) / CZ(a,q)|
     |                      |     | r = 3 | 1 / 2       | q0:Z,   q1:Z  |                                          |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_PAULI_ROT(th,x,z)|  2  | r = 0 | cos(th / 2) | B_k: I        | P_k = (x)_{q in supp(P) cap B_k} sigma_q |
     | (across >= 2 blocks) |     | r = 1 | -i sin(th/2)| B_k: P_k      | (eta = +1): w = |supp_{B_k}(P)| C_a(P_q) |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
   - In hyq_cut_plan_subcircuit_new (Murris App. A, intra-circuit pairs), the 1Q phase {I, S, Z, SDG} for i^p is
     applied directly on ancilla a = n_k inside C_a(A_{i_g} A_{j_g}^dag) (0 extra 2Q gates, alpha_ij = a_i a_j*
     unmodified, 0 Toffoli gates). By contrast, hyq_cut_eval_matrix_element across two distinct block circuits
     builds each block factor via hyq_prim_matrix_element_pauli_new (HYQ_OVERLAP_CTRL_BOTH, n_k + 1 qubits), whose
     2Q gate count includes controlled body gates (CCX/CCZ Toffoli class for internal 2Q gates, 2 CX per C-rot). */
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

/* Disclosed in hyq_forge_eval_result.flags when shots_per_group > 0 && lambda_mode == JACOBI && k > 1:
   E[lambda_min(h_hat)] <= lambda_min(E[h_hat]) (concave winner's-curse downward bias on noisy k x k matrices). */
enum {
    HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS = 1u << 16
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
    HYQ_CUT_MUX_BODY_ROUND_ROBIN  = 1, /* Route whole (circuit, theta, fold) body groups round-robin (default) */
    HYQ_CUT_MUX_BODY_TIGHTEST_FIT = 2  /* Route whole body groups to tightest width-eligible backend, RR ties  */
};

/* LP64 layout: 8 + 8*4 + 3*8 + 8 = 72 bytes exact, zero implicit compiler padding.
   Shot contract (H7): when shots_per_group > 0, NEVER emit an HYQ_AVERAGES or HYQ_COUNTS item with shots == 0;
   in HEISENBERG mode, copysamples == 0 uses deterministic largest-remainder proportional stratified allocation
   across active strata (n_i >= 1 for every lambda_i != 0, re-weighted by p_i = lambda_i^2), while copysamples >= 1
   enables SM.6 random importance draws keyed on Trap #8 SplitMix64 streams. */
typedef struct {
    size_t        struct_size;           /* offset 0:  sizeof(hyq_forge_options) == 72 on LP64            */
    int32_t       picture;               /* offset 8:  HYQ_FORGE_PICTURE_* (default SCHRODINGER)          */
    int32_t       prep_kind;             /* offset 12: HYQ_FORGE_PREP_* (default ENTANGLING)              */
    int32_t       lambda_mode;           /* offset 16: HYQ_FORGE_LAMBDA_* (default JACOBI)                */
    int32_t       spin_symmetric;        /* offset 20: 0 | 1 share V == U & b_B == b_A (default 1)        */
    int32_t       skip_pauli_symmetries; /* offset 24: 0 | 1 1-sector + real odd-p selection (default 1)  */
    int32_t       group_commuting;       /* offset 28: 0 | 1 QWC cliques when shots_per_group > 0 (def 1) */
    int32_t       fold;                  /* offset 32: odd >= 1 native gate folding factor (default 1)    */
    int32_t       max_product_hamming;   /* offset 36: 1..8 max d_{n,m} in PREP_PRODUCT (default 4)       */
    uint64_t      shots_per_group;       /* offset 40: 0 => exact; > 0 => QWC / stratified shots (def 0)  */
    uint64_t      copysamples;           /* offset 48: 0 => deterministic batch; >= 1 => SM.6 draws (0)   */
    uint64_t      seed;                  /* offset 56: SplitMix64 seed (default 1)                        */
    const double *fixed_lambdas;         /* offset 64: [k] weights when LAMBDA_FIXED (default NULL)       */
} hyq_forge_options;

/* LP64 layout: 4*8 + 8 + 2*4 + 32 = 80 bytes exact, zero implicit compiler padding */
typedef struct {
    double   energy;               /* offset 0:  forged <H> (see HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS)     */
    double   energy_var;           /* offset 8:  propagated fixed-lambda variance of <H> (0 if exact)  */
    double   lambda_l1_norm;       /* offset 16: ||lambda||_1 = sum_n |lambda_n|                       */
    double   sampling_l1_overhead; /* offset 24: executed channel L1 weight sum ||mu||_1               */
    size_t   unique_subcircuits;   /* offset 32: distinct N-qubit circuits evaluated                   */
    uint32_t flags;                /* offset 40: OR of reply flags | HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS  */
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
    int32_t       reserved;          /* offset 28: explicit 0 pad (must be 0; mux_policy lives on mux)     */
    size_t        max_cut_terms;     /* offset 32: cap on |tilde I| (0 => 1024; > cap => HYQ_E_BUDGET)     */
    uint64_t      shots_per_group;   /* offset 40: 0 => exact HYQ_AVERAGES; > 0 => QWC shots (default 0)   */
    uint64_t      seed;              /* offset 48: SplitMix64 request_id seed (default 1)                  */
    size_t        ncustom_pairs;     /* offset 56: number of pairs when SPM_CUSTOM (default 0)             */
    const size_t *custom_pair_i;     /* offset 64: [ncustom_pairs] row indices in 0..T-1 (default NULL)    */
    const size_t *custom_pair_j;     /* offset 72: [ncustom_pairs] col indices in 0..T-1 (default NULL)    */
} hyq_cut_options;

/* LP64 layout: 4*8 + 2*8 + 2*4 + 32 = 88 bytes exact, zero implicit compiler padding.
   variance includes shared-measurement covariance across product terms reusing deduplicated block estimates. */
typedef struct {
    double   value;            /* offset 0:  reconstructed <O> (or Re <0|U_a^dag O U_b|0>)         */
    double   value_im;         /* offset 8:  0.0 for Hermitian <O>, Im for cross matrix elements   */
    double   variance;         /* offset 16: covariance-aware shot variance of value (0 if exact)  */
    double   trace_m;          /* offset 24: Re Tr(M^{tilde I}(theta)) (1.0 for CPM / SPM_DIAG)    */
    size_t   terms_evaluated;  /* offset 32: |tilde I| active branch pairs                         */
    size_t   subcircuits_run;  /* offset 40: distinct block sub-circuits executed                  */
    uint32_t flags;            /* offset 48: OR of consumed hyq_result.flags                       */
    int32_t  variational_safe; /* offset 52: 1 if subset is algebraically PSD (App. B.2), else 0   */
    hyq_cost cost;             /* offset 56: aggregated backend execution cost (32 bytes)          */
} hyq_cut_eval_result;

/* LP64 layout: 6*8 + 4*4 + 8 + 32 = 104 bytes exact, zero implicit compiler padding (H4) */
typedef struct {
    double   min_eigval;      /* offset 0:  lambda_min(M^{tilde I}_sym(theta)); < 0 => bound broken    */
    double   max_eigval;      /* offset 8:  lambda_max(M^{tilde I}_sym(theta))                         */
    double   trace_m;         /* offset 16: Tr(M^{tilde I}_sym(theta)) = Tr(tilde_A G)                 */
    double   neg_mass;        /* offset 24: sum_{lambda_a < 0} |lambda_a|                              */
    double   gram_min_eigval; /* offset 32: unclipped lambda_min(G) before G_+ projection              */
    double   gram_max_eigval; /* offset 40: unclipped lambda_max(G)                                    */
    int32_t  is_psd;          /* offset 48: 1 PSD, 0 violated, -1 undetermined (|min_eigval|<=z*sigma) */
    int32_t  algebraic_psd;   /* offset 52: 1 iff tilde_A >= 0 state-independently, else 0             */
    int32_t  gram_clipped;    /* offset 56: count of negative Gram eigenvalues clipped to 0 in G_+     */
    int32_t  reserved;        /* offset 60: explicit 0 pad                                             */
    size_t   gram_dim;        /* offset 64: T (dimension of subsystem-factored Gram matrix G)          */
    hyq_cost cost;            /* offset 72: backend cost to measure subsystem overlaps (32 bytes)      */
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

/* ---- Track (a): IBM Entanglement Forging builders, Jacobi solver & runners (7 exports) ---- */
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

/* Evaluate forged 2N-qubit <H> (1 <= N <= 31, 1 <= k <= 64; bits 0..N-1 = sector A, bits N..2N-1 = sector B).
   bitstrings_A [k] (and bitstrings_B_optional [k] when non-NULL) must satisfy b_n < 2^N with all entries distinct
   (b_n == b_m for n != m => HYQ_E_ARG, H8). bitstrings_B_optional == NULL uses symmetric b_{n,B} = b_{n,A};
   non-NULL while spin_symmetric == 1 (or in HEISENBERG picture) returns HYQ_E_ARG (H3).
   Multi-QPU execution runs via hyq_cut_mux_backend_new passed as backend (H1). */
int hyq_forge_eval_energy(const hyq_circuit *circuit_A, const hyq_circuit *circuit_B_optional,
                          const double *theta_A, const double *theta_B_optional,
                          const uint64_t *bitstrings_A, const uint64_t *bitstrings_B_optional,
                          size_t k, const hyq_observable *H_2n,
                          hyq_backend *backend, const hyq_forge_options *opts,
                          hyq_forge_eval_result *out, double *lambdas_out, double *h_matrix_out);

/* Variational Entanglement Forging hyq_alg: opt (borrowed) optimizes nparams_A (+ nparams_B when circuit_B != NULL
   or spin_symmetric == 0); inner SM.10 Jacobi updates lambda[0..k-1] at every evaluation.
   Report: values = [E_best, lambda_best[0..k-1], theta_best...], problem_size = 2^(2N), quantum_size = 2^N. */
hyq_alg *hyq_forge_vqe_new    (const hyq_circuit *circuit_A, const hyq_circuit *circuit_B_optional,
                               const uint64_t *bitstrings_A, const uint64_t *bitstrings_B_optional,
                               size_t k, const hyq_observable *H_2n,
                               hyq_opt *opt, const hyq_forge_options *opts);

int      hyq_forge_vqe_lambdas(const hyq_alg *alg, size_t *k_out,
                               const double **lambdas_out, const double **h_matrix_out);

/* ---- Track (b): Leiden Multi-Block Partitioner, Evaluators, PSD Detector & Optimizers (11 exports) ---- */
/* Exact canonical K-way partitioner minimizing integer sum_{g cut} log2(S_g) subject to 1 <= n_k <= max_block_qubits,
   tie-broken lexicographically on (int_log2_cost, max_k n_k, sum_k n_k^2, qubit_block[0..n-1]) with qubit_block[0]==0.
   Enumerates exact canonical partitions when Stirling S(n, K) <= 2^20; returns HYQ_E_UNSUPPORTED otherwise. */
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
   - when branch_i|_k != branch_j|_k: (n_k + 1)-qubit Appendix A cut-local Hadamard circuit (0 Toffolis; BODY/REAL/IMAG). */
int hyq_cut_plan_subcircuit_new(const hyq_cut_plan *plan, int32_t block_k, size_t branch_i, size_t branch_j,
                                int32_t imag_part, hyq_owned_circuit **out);

/* Reconstruct <O>_theta under CPM or SPM on backend (pass hyq_cut_mux_backend_new for multi-QPU execution).
   Emits exact-width tails (n_k or n_k + 1) grouped contiguously per body and deduplicated on (k,i|_k,j|_k,O_k,basis). */
int hyq_cut_eval_observable(const hyq_cut_plan *plan, const hyq_observable *O, const double *theta,
                            hyq_backend *backend, const hyq_cut_options *opts, hyq_cut_eval_result *out);

/* Cross-circuit cut matrix element <0^n | U_a(theta_a)^dag O U_b(theta_b) | 0^n> across identical K-block wire maps.
   Each block factor between distinct block circuits A_{i,k} and B_{j,k} is lowered via
   hyq_prim_matrix_element_pauli_new (HYQ_OVERLAP_CTRL_BOTH, n_k + 1 qubits, including controlled body gates / CCZ
   Toffoli class where internal 2Q gates exist, H6). */
int hyq_cut_eval_matrix_element(const hyq_cut_plan *plan_a, const double *theta_a,
                                const hyq_cut_plan *plan_b, const double *theta_b,
                                const hyq_observable *O_optional /* NULL => identity overlap <psi_a|psi_b> */,
                                hyq_backend *backend, const hyq_cut_options *opts, hyq_cut_eval_result *out);

/* Murris Ch. 3 Gram-factorized trace-operator PSD & variational-violation detector (non-exponential in n, polynomial
   O(T^3) in T = prod S_g, capped by max_cut_terms). Exact mode (shots == 0): gram_min_eigval < -1e-13*gram_max_eigval
   => HYQ_E_NUMERIC; psd_tol (<= 0 => 1e-12) is relative to max(|min_eigval|, |max_eigval|). Shot mode (shots > 0):
   projects G -> G_+, reports gram_clipped, and sets is_psd = -1 when |min_eigval| <= z * sigma_hat (z = psd_tol > 0
   ? psd_tol : 2.0). Nonzero spectrum of G_+^{1/2} tilde_A G_+^{1/2} matches the similar matrix tilde_A G_+. */
int hyq_cut_check_trace_psd(const hyq_cut_plan *plan, const double *theta,
                            hyq_backend *backend, const hyq_cut_options *opts,
                            double psd_tol /* <= 0 => 1e-12 exact rel tol, or z = 2.0 in shot mode */,
                            hyq_cut_psd_report *out);

/* Standard hyq_opt-driven cut VQE (report: values = [E_best, theta_best...], quantum_size = 2^max_exec_qubits). */
hyq_alg *hyq_cut_vqe_new(const hyq_cut_plan *plan, const hyq_observable *H,
                         hyq_opt *opt, const hyq_cut_options *opts);

/* Murris Ch. 4 multi-block Sub / Sign / Homotopy coordinate-descent VQE hyq_alg (deep-copies plan, H, theta0).
   Classifies parameters at plan time into (a) block-exclusive (inner coordinate updates on cached C_{l,alpha}),
   (b) coefficient-only cut angles (exact classical closed-form Rotosolve update, 0 extra quantum evals), and
   (c) tied parameters (end-of-sweep global update with per-parameter version-counter cache invalidation). */
hyq_alg *hyq_cut_block_vqe_new      (const hyq_cut_plan *plan, const hyq_observable *H, const double *theta0,
                                     const hyq_cut_options *cut_opts, const hyq_cut_block_opt_options *block_opts);

int      hyq_cut_block_vqe_trajectory(const hyq_alg *alg, size_t *nsweeps_out,
                                      const double **energies_out, const double **homotopy_t_out);

/* ---- Multi-Backend Multiplexing over Frozen HYQ_ABI = 3 (1 export) ---- */
/* Wrap nbackends >= 1 inner backends (borrowed) into a single HYQ_ABI = 3 hyq_backend usable in hyq_run and all
   single-backend evaluators (H1, H2). Routes whole contiguous (circuit, theta, fold) body groups without splitting
   shared bodies; quote() returns the UINT64_MAX-overflow-checked sum of inner quotes on the exact run() split for
   atomic pre-flight HYQ_E_BUDGET enforcement, and error() records incurred partial spend if an inner backend fails
   mid-batch after earlier inner backend(s) ran. */
hyq_backend *hyq_cut_mux_backend_new(hyq_backend *const *backends, size_t nbackends,
                                     const int32_t *max_qubits_optional, int32_t mux_policy);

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
| `hyq_cut_options` | **`80` B** | `struct_size:0`, `model:8`, `norm_mode:12`, `group_commuting:16`, `fold:20`, `deduplicate_local:24`, `reserved:28`, `max_cut_terms:32`, `shots_per_group:40`, `seed:48`, `ncustom_pairs:56`, `custom_pair_i:64`, `custom_pair_j:72` | **`0` B** |
| `hyq_cut_eval_result` | **`88` B** | `value:0`, `value_im:8`, `variance:16`, `trace_m:24`, `terms_evaluated:32`, `subcircuits_run:40`, `flags:48`, `variational_safe:52`, `cost:56` (`32` B) | **`0` B** |
| `hyq_cut_psd_report` | **`104` B** | `min_eigval:0`, `max_eigval:8`, `trace_m:16`, `neg_mass:24`, `gram_min_eigval:32`, `gram_max_eigval:40`, `is_psd:48`, `algebraic_psd:52`, `gram_clipped:56`, `reserved:60`, `gram_dim:64`, `cost:72` (`32` B) | **`0` B** |
| `hyq_cut_block_opt_options` | **`72` B** | `struct_size:0`, `surrogate_kind:8`, `inner_opt_kind:12`, `max_sweeps:16`, `inner_steps:20`, `homotopy_warmup_sweeps:24`, `polish_true_cost:28`, `homotopy_t_start:32`, `homotopy_t_end:40`, `inner_lr:48`, `sign_zero_tol:56`, `ftol:64` | **`0` B** |

### 3.3 Mandatory Trap-Enforcement Matrix & Boundary Script Updates

- **Traps `#35`, `#39`, `#49` (ASLR-safe content-hashed `hyq_circuit.id` & unused angle scrubbing):** Every sub-circuit built by `alg/src/forge.c` and `alg/src/cut.c` scrubs unused `hyq_op.a[k]` slots (`param = -1, scale = 0.0, shift = 0.0`), canonicalizes `-0.0` to `+0.0`, hashes `(seed, nqubits, nparams, ops...)` via SplitMix64 clamped to `[1, UINT64_MAX - 3]`, and **never** mixes `(uintptr_t)self` into `id` or `request_id`.
- **Trap `#8` & `H7` (Stateless keyed RNG & zero-shot prohibition):** When `shots_per_group > 0`, neither `forge.c` nor `cut.c` ever emits an `HYQ_AVERAGES` or `HYQ_COUNTS` item with `shots == 0` (`H7`). Default Heisenberg mode (`copysamples == 0`) uses RNG-free largest-remainder proportional stratified allocation ($n_i \ge 1$ for every $\lambda_i \neq 0$, re-weighted by $p_i = \lambda_i^2$); opt-in `copysamples >= 1` (`SM.6`) keys SplitMix64 strictly on `(opts->seed, step_index, stream_tag, draw_index)`.
- **Trap `#19`, `H3` & `H8` (Strict bitmask, distinctness & wire validation):** Forging validates `1 <= N <= 31` (`2*N <= 62`), `1 <= k <= 64`, `b_n < (1ULL << N)`, **pairwise distinctness** `b_n != b_m` (`n != m`) within `bitstrings_A` and within `bitstrings_B_optional` (`H8`), and rejects `bitstrings_B_optional != NULL` when `spin_symmetric == 1` or `picture == HEISENBERG` (`H3`). Cutting rejects any Pauli bit `>= plan->nqubits`, `opts->reserved != 0`, or `qubit_block[q]` outside `0..nblocks-1` with `HYQ_E_ARG`.
- **Traps `#20` & `#31` + §2 #8 (Backend reply validation & mux partial-spend honesty):** All evaluators and `feed()` paths check `backend->abi == HYQ_ABI`, `rep != NULL`, `rep->request_id == req.id`, `rep->nitems == req.nitems`, `isfinite(rep->cost.seconds) && rep->cost.seconds >= 0.0`, `r->status >= 0` before dereferencing `mean`/`var`/`keys`/`counts`, `shots > 0 && !r->var -> HYQ_E_NUMERIC`, full `HYQ_COUNTS` sum/key-range validation, and `!isfinite` propagation before `opt->tell`. In `hyq_cut_mux_backend_new`, if inner backend $b > 0$ fails after backends $0 \dots b-1$ succeeded, `error()` formats the exact partial spend (`circuits`, `shots`, `two_qubit_gates`, `seconds`) alongside the inner error message.
- **Traps `#30`, `#33`, `#34` & `H4` (Scale-invariant linear algebra & Gram PSD reporting):** Both `hyq_forge_solve_lambdas_jacobi` and `hyq_cut_check_trace_psd` pre-normalize by `mx = max|entry|` across `1e-300 .. 1e300`, skip pivots `!(hypot(re, im) > 1e-30 * mx)`, check exact-mode Gram PSD via relative `gram_min_eigval < -1e-13 * gram_max_eigval -> HYQ_E_NUMERIC`, project shot-mode $\hat{G} \mapsto \hat{G}_+$ while recording `gram_min_eigval`, `gram_max_eigval`, `gram_clipped`, and tri-state `is_psd in {1, 0, -1}`, and guard `|C_{l,alpha}| <= sign_zero_tol` in Sign/Homotopy surrogates.
- **Trap `#48` (Bound-angle finiteness):** Before issuing any backend request, every bound angle `scale * theta[param] + shift` (including cut `RZZ` / `PAULI_ROT` weight angles $\cos(\theta_{\text{eff}}/2), \sin(\theta_{\text{eff}}/2)$) is checked `isfinite`, returning `HYQ_E_NUMERIC` prior to simulator/QPU dispatch.
- **Trap `#52`, §2 #1, §2 #5 & §2 #7 (Block optimizer, tail widths & integer auto-partitioning):**
  - `hyq_cut_block_vqe_new` classifies parameters into block-exclusive, coefficient-only (0-quantum-eval classical Rotosolve), and tied (end-of-sweep global step + per-param version-counter cache invalidation); `HYQ_CUT_INNER_OPT_PSR_GD` lowers block occurrences to untied $\pm\pi/2$ Pauli shifts, while `HYQ_CUT_INNER_OPT_ROTOSOLVE` inspects `hyq_inspect_param_spectrum` and returns `NULL` if any active block parameter is incommensurate or exceeds Fourier degree `8`.
  - `alg/src/cut.c` always emits `tail` circuits with `tail->nqubits == item.circuit->nqubits` ($n_k$ or $n_k + 1$) and contiguous body-tail runs.
  - `hyq_cut_auto_partition` compares **exact integer** $\sum_{g \text{ cut}} \log_2 S_g$ (never floating `ln`), tie-breaks lexicographically on `(int_log2_cost, max_k n_k, sum_k n_k^2, qubit_block[])` with canonical `qubit_block[0] == 0`, enumerates exact canonical partitions when Stirling $S(n, K) \le 2^{20}$, and returns `HYQ_E_UNSUPPORTED` otherwise.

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

- **Import-time ABI guard `_layout_check()`:** Calls `hyq_forge_options_init`, `hyq_cut_options_init`, and `hyq_cut_block_opt_options_init` into 512-byte scratch buffers to verify `struct_size == ctypes.sizeof(T)` (`72`, `80`, `72` B) alongside `ctypes.sizeof` assertions on `HyqForgeEvalResult` (`80` B), `HyqCutPlanInfo` (`48` B), `HyqCutEvalResult` (`88` B), and `HyqCutPsdReport` (**`104` B**); exposes `HAVE_CUT_SYMBOLS: bool`.
- **Borrow-counted handles & strict validation (Traps `#38` & `#47`):**
  - `CutPlan(circuit, nblocks, qubit_block=None, *, max_block_qubits=None)` (calls `hyq_cut_auto_partition` when `qubit_block is None`, wraps `hyq_cut_plan *` with `_retain` / `_release` borrow counting, exposes `.info`, `.block_qubits`, `.block_branches`, and `.subcircuit(block_k, branch_i, branch_j, imag_part="real") -> OwnedCircuit`).
  - `MuxBackend(backends, *, max_qubits=None, policy="body_round_robin")`: `Backend` subclass wrapping `hyq_cut_mux_backend_new` (`H1`, `H2`), usable directly inside `hyq.run(alg, mux)` and all evaluators (`forge_eval_energy`, `cut_eval_observable`, `cut_eval_matrix_element`, `cut_check_trace_psd`), retaining every inner `Backend` handle until `MuxBackend.close()` so closing an inner backend early cannot trigger C Use-After-Free.
  - `ForgedVQE(..., bitstrings_B=None)` (`H3`), `CutVQE(...)`, `CutBlockVQE(...)`: `Algorithm` subclasses retaining `opt` / `CutPlan` handles, plus functional helpers `forge_hop_ansatz`, `forge_prep_phi_circuit`, `forge_solve_lambdas`, `forge_eval_energy(..., bitstrings_B=None)`, `cut_auto_partition`, `cut_eval_observable`, `cut_eval_matrix_element`, and `cut_check_trace_psd`.
  - Refuses `bool` for integer arguments and `float`/`str` pre-coercion (Trap `#47`); range-checks every `uint64` bitstring and `size_t` pair index before `ctypes` marshaling (Trap `#38`).
- **`CircuitTap` & `hyq.draw` Sub-Circuit Visualization:** Because `CutPlan.subcircuit(...)` and `forge_prep_phi_circuit(...)` return standard `OwnedCircuit` handles, callers can render any diagonal $n_k$-qubit or off-diagonal $(n_k+1)$-qubit cut-local Hadamard sub-circuit directly via `hyq.draw(sub, output="text" | "svg" | "mpl")`, or wrap any inner backend inside `MuxBackend([CircuitTap(b) for b in backends])` during `hyq.run` to inspect the exact routed whole-body-group stream per small QPU.
- **Parallel Cloud Multi-QPU Multiplexing (`Eddins SM.8`):** Alongside C-level `MuxBackend`, `py/hyq/cut.py` provides `ParallelMultiQpuBackend(backends, *, max_qubits=None, policy="body_round_robin", max_workers=len(backends))` (a `PythonQpuBackend` subclass dispatching whole body groups concurrently via `ThreadPoolExecutor`) so when `backends` are `hyq.providers.CloudQpuAdapter` instances backed by SQLite WAL `JobManifest`, independent small-QPU queues submit concurrently and resume crash-safely with `0` duplicate cloud jobs.

### 4.2 Lazy `ffsim` & Qiskit Spin-Sector Adapter (`py/hyq/cut_ffsim.py`)

`py/hyq/cut_ffsim.py` is **not** imported by `py/hyq/__init__.py` until explicitly requested (or lazily accessed via `hyq.cut_ffsim`), keeping `hyq` stdlib-only while providing seamless interoperability with standalone `ffsim` (`https://qiskit.github.io/ffsim/dev/how-to-guides/entanglement-forging`) and `hyq.Compiler` (`USE_QISKIT_C=1`):

1. **`from_ffsim_hop_operator(hop_op, *, hop_variant="givens") -> Tuple[OwnedCircuit, List[float]]`:**
   - Duck-types `ffsim.HopGateAnsatzOperator(n_modes, interaction_pairs, thetas)` without requiring `ffsim` at import time. Maps `ffsim`'s $\exp(\theta(c^\dagger_i c_j - c^\dagger_j c_i))$ (`cos theta, +-sin theta`) to `hyq`'s JW-dressed commuting `HYQ_PAULI_ROT` pairs (`scale = ±0.5`, interior $Z_{i+1 \dots j-1}$ strings when $|i - j| > 1$) with $\varphi_r = 2 \theta_r$, reproducing `ffsim.multireference_state_prod` energies to **`<= 1e-12` Ha**.
2. **`blocked_jw_from_fermion_tensors(one_body, two_body_chemist, core_energy=0.0, *, tol=1e-12) -> Observable`:**
   - Converts active-space 1-body $h_{pq}$ (`[N, N]`) and chemist's-notation 2-body $g_{pqrs}$ (`[N, N, N, N]`) spatial tensors into a $2N$-qubit **blocked-spin** (`mode (p, sigma) -> qubit p + N*sigma`: `0..N-1` = $\alpha$, `N..2N-1` = $\beta$) `hyq.Observable`, using zero banned domain words in any identifier, parameter name, or docstring (§3 of `p027-opus-redteam-review.md`).
3. **`occupations_to_bitstrings(reference_occupations, n_modes)`:**
   - Converts spatial or `(occ_a, occ_b)` occupation lists into `(bitstrings_A, bitstrings_B_or_None)` `uint64` sector bitmasks `b_n = sum(1 << p for p in occ)`. **Explicit asymmetric-sector rule (`H3`, §2 #4):** Absorbing sector bit flips into `circuit_B` ($V' = V X^c$) is exact *only* when the XOR offset $b_{n, B} \oplus b_{n, A} = c$ is identical for every $n = 0 \dots k - 1$; open-shell multi-reference lists with $n$-dependent XOR offsets return a distinct `bitstrings_B` list passed directly to `bitstrings_B_optional` with `spin_symmetric = False`.
4. **`compile_forged_subcircuits(circuit_A, bitstrings_A, compiler_or_hw, **compile_opts)`:**
   - Feeds every generated $N$-qubit `OwnedCircuit` (`|b_n>` and `|\phi^p_{b_n b_m}>`) through `hyq.Compiler(hw, backend_kind=HYQ_COMPILER_QISKIT_C, ...)` (mandatory 6-step pass order: route $\to$ fold $\to$ twirl $\to$ 1Q merge $\to$ schedule $\to$ DD) or exports OpenQASM 3 strings via `hyq.providers.emit_qasm3`.
5. **Stdlib Mock Fallback for CI:** Exercises `cut_ffsim.py` against a pure-Python `SimpleNamespace` protocol double when `ffsim` is absent, and runs live `import ffsim` parity checks automatically whenever `importlib.util.find_spec("ffsim") is not None`.

---

## 5. Four Mandatory 8-Qubit Hybrid Algorithm Workflows (`4Q+4Q` & Multi-Cut $K = 3, 4$)

Every workflow below has been simulated and independently cross-checked (`p027-opus-redteam-review.md` §3) so that all cut counts, register widths, deduplicated sub-circuit counts, and target figures are exact.

### 5.1 Workflow 1 — 8Q VQE on the Active-Space Electronic Benchmark (`185` Pauli Terms)

- **System & Blocked-Spin Provenance (`p027-opus-redteam-review.md` §3, zero banned nouns):** 8-qubit $(2\alpha, 2\beta)$ in 4 active spatial modes built from the spatial active-space tensors $(h_{pq}, g_{pqrs}, E_{\text{core}} = -69.10487997\text{ Ha})$ in **blocked-spin Jordan–Wigner order** (`mode (p, sigma) -> p + 4*sigma`, `hf_mask = 0x33`). *(Note: `wiki/jupyter_tutorials/_tutorial_utils.py` uses **interleaved** spin order `hf_mask = 0x0F`, whose `4Q|4Q` census is `1 / 14 / 14 / 92 / 64`; `py/hyq/cut_ffsim.py::blocked_jw_from_fermion_tensors` in `r027b` and `examples/circuit_cutting_forging_8q.py` in `r027c` generate the blocked-spin operator cleanly.)* Verified census: `185` Pauli terms (`1` identity, `28` $A$-only, `28` $B$-only, `128` even-$Y$ $A \otimes B$ cross terms, `0` odd-$Y$ cross terms), $E_{\text{RHF}} = -74.96292721\text{ Ha}$, $E_{\text{FCI}} = -74.99542977\text{ Ha}$, $\Delta E_{\text{corr}} = 32.502558\text{ mHa}$, exact bipartite Schmidt weights $\vec{\lambda}^* = (+0.990780, -0.110940, -0.075916, -0.010691, +0.009197, -0.009187)$, $\|\vec{\lambda}^*\|_1 = 1.206712$.
- **Arm 1A — Track (a) `4Q + 4Q` Entanglement Forging ($N = 4$, `0` ancillas, max QPU width `4Q`):**
  - *Ansatz:* 3-layer brick-wall `HYQ_FORGE_HOP_EDDINS_CZ` on 4 wires (`9` parameters, pairs `(0,1),(2,3),(1,2)` per layer, $V = U$, `spin_symmetric = 1`) + `SM.10` Jacobi solver over reference bitstrings $\{0\text{b}0011, 0\text{b}0101, 0\text{b}1010\}$ ($k = 3$) and all $\binom{4}{2} = 6$ two-particle bitstrings ($k = 6$).
  - *Verified Energies & Sub-Circuit Budgets:*
    - $k = 1$ (`{0b0011}`): $E = -74.96292721\text{ Ha}$ (`32.503 mHa` error, `1` unique `4Q` circuit — product state cannot capture $\alpha\beta$ correlation).
    - $k = 3$ (`{0b0011, 0b0101, 0b1010}`): `HYQ_FORGE_HOP_EDDINS_CZ` reaches dense optimum $E = -74.99412076\text{ Ha}$ (`1.3090 mHa < 1.6 mHa` chemical accuracy; Opus's multi-start BFGS probe in `p027-opus-redteam-review.md` §3 independently checks this ansatz optimum) using only **$k^2 = 9$ unique `4Q` circuits** per evaluation (odd $p \in \{1, 3\}$ skipped identically!), vs pure Givens (`HYQ_FORGE_HOP_GIVENS`) stalling at `3.6112 mHa` ($k=3$) / `2.8396 mHa` ($k=6$ $SO(4)$ floor).
    - $k = 6$ (`3` layers): $E = -74.99470539\text{ Ha}$ (`0.7244 mHa` error, `36` unique `4Q` circuits); with `4` layers (`12` params), $k = 3$ reaches `0.6045 mHa` and $k = 6$ reaches exact $E_{\text{FCI}}$ (`< 1e-6 mHa`).
    - *Schrödinger vs Heisenberg check:* At converged $\theta^*$, `HYQ_FORGE_PICTURE_SCHRODINGER` (`ENTANGLING` and `PRODUCT` $4^2 = 16$ zero-`CX` preps) and `HYQ_FORGE_PICTURE_HEISENBERG` (`shots_per_group == 0`) agree to **`<= 1e-12` Ha**.
- **Arm 1B — Track (b) Leiden Multi-Cut Gate Cutting (`4Q + 4Q` $k_{\text{cuts}} = 2$ AND $K = 4 \times 2\text{Q}$ $k_{\text{cuts}} = 3$):**
  - *`4Q + 4Q` Multi-Cut ($K = 2$, $k_{\text{cuts}} = 2$ cross-sector `CZ`/`RZZ` correlators):* $T = 4$, $T^2 = 16$, deduplicated sub-circuits $= 10 + 10 = \mathbf{20}$ on **`4Q`/`5Q` registers** (runnable on 5-qubit `ibmq_ourense` with `ReadoutFix(5)`).
  - *`2Q + 2Q + 2Q + 2Q` Multi-Block Multi-Cut ($K = 4$, $k_{\text{cuts}} = 3$ bridge `CZ`s):* $T = 8$, $T^2 = 64$, deduplicated sub-circuits $= 3 + 10 + 10 + 3 = \mathbf{26}$ on **`2Q`/`3Q` registers** (`quantum_size = 8` vs `problem_size = 256`), optimized via `hyq_cut_block_vqe_new` (`HOMOTOPY`) over `hyq_cut_mux_backend_new`, matching uncut 8Q energy at every angle to **`<= 1e-12` Ha**.

### 5.2 Workflow 2 — 8Q Multi-Cut & Forged VQLS ($256 \times 256$ Coupled Linear System $A x = b$)

- **System:** Positive-definite 8-qubit Pauli-LCU operator ($L = 16$ Pauli terms, condition number $\kappa(A) = 17.5850$):
  $$A = 2.5\,I - 0.25\sum_{q=0}^7 X_q - 0.20\bigl(Z_0 Z_1 + Z_2 Z_3 + Z_4 Z_5 + Z_6 Z_7\bigr) - 0.15\bigl(Z_1 Z_2 + Z_3 Z_4 + Z_5 Z_6\bigr), \qquad |b\rangle = H^{\otimes 8}|0^{\otimes 8}\rangle.$$
- **Track (b) Multi-Block Multi-Cut Execution ($K = 4$ blocks of `2Q`: `{0,1}, {2,3}, {4,5}, {6,7}`, $k_{\text{cuts}} = 3$):**
  - *Ansatz (Trap `#1`-compliant staggered `RY-CZ`):* `RY^8 -> intra-block CZs (0,1),(2,3),(4,5),(6,7) -> RY^8 -> 3 CUT bridge CZs (1,2),(3,4),(5,6) -> RY^8 -> intra-block CZs -> RY^8` (`32` parameters, **$k_{\text{cuts}} = 3 \implies T = 8, T^2 = 64$**, max execution width **`3Q`**).
  - *Cut Cost Evaluation (`H1`, `H6`):* Denominator $\langle \psi(\theta) | A^\dagger A | \psi(\theta) \rangle$ via `hyq_cut_eval_observable` on single or `hyq_cut_mux_backend_new` backends ($T^2 = 64$, **`26` deduplicated `2Q/3Q` 0-Toffoli circuits**); numerator $|\langle b | A | \psi(\theta) \rangle|^2 = |\sum_{l=1}^{16} c_l \langle 0^8 | H^{\otimes 8} A_l V(\theta) | 0^8 \rangle|^2$ via `hyq_cut_eval_matrix_element` (**$T_a = 1$ on uncut $H^{\otimes 8}$, so only $T_a T_b = 8$ linear terms**, with each `3Q` distinct-body block factor lowered via `hyq_prim_matrix_element_pauli_new` `CTRL_BOTH`, including controlled intra-block `CZ`s per `H6`).
  - *Verified Performance & Trap `#2` Control:* Converges to solution fidelity $|\langle x^* | \psi(\theta^*) \rangle|^2 = \mathbf{0.981854}$ on `2Q/3Q` registers (matching uncut 8Q VQLS to `<= 1e-12` at identical $\theta$), beating an equal-budget random-parameter control (Trap `#2`, median fidelity `< 0.12`) by `> 8x`, alongside a companion `4Q + 4Q` ($K = 2, k_{\text{cuts}} = 1$, $T^2 = 4$) vs `4Q + 4Q` forged LCU VQLS ($k = 2$) tradeoff table.

### 5.3 Workflow 3 — 8Q Real-Time Quantum Krylov Diagonalization (`RT-QK` / `NO-QKD`) Across Cut Bridges

- **System:** 8-qubit 3-cluster transverse-field Ising model partitioned into **$K = 3$ horizontal blocks (`3Q + 3Q + 2Q`: `{0,1,2}`, `{3,4,5}`, `{6,7}`)** with 5 intra-cluster bonds ($J_{\text{intra}} = 1.0$) and **2 inter-cluster bridge bonds** ($J_{\text{bridge}} = 0.35$ on `(2,3)` and `(5,6)`), transverse field $h_x = 0.7$ ($E_0 = -7.448788$).
- **Multi-Cut Krylov Construction (`M = 2, 3, 4` Krylov basis states $|\psi_m\rangle = (U_{\text{step}}(\Delta t))^m |\psi_{\text{ref}}\rangle$, $\Delta t = 0.40$):**
  - Block-product tilted reference $|\psi_{\text{ref}}\rangle = R_Y(0.65)^{\otimes 8}|0^{\otimes 8}\rangle$ ($E_{\text{init}} = -7.001416$, `0` cuts in reference prep); each Trotter step cuts **only** the `2` bridge `HYQ_RZZ(-0.70 * dt)` gates across `(2,3)` and `(5,6)`.
  - Toeplitz matrix elements $S_{m, m'} = \langle \psi_{\text{ref}} | U_{\text{step}}^{m' - m} | \psi_{\text{ref}} \rangle$ and $H_{m, m'} = \langle \psi_{\text{ref}} | H U_{\text{step}}^{m' - m} | \psi_{\text{ref}} \rangle$ evaluated via **`hyq_cut_eval_matrix_element`** ($T_a = 1$, max QPU width **`4Q`**, lowered per block via `CTRL_BOTH` `H6`) followed by `hyq_gevp_solve_hermitian` (`include/hyq/excited.h`, ZNE **off** by default per Trap `#9`):
    - Lag $\delta = 1$ ($M = 2$): $k_{\text{cuts}} = 2 \implies T_b = 4$ (`4` linear branch terms, max width **`4Q`**), $E_{\text{QKD}} = -7.183306$.
    - Lag $\delta = 2$ ($M = 3$): $k_{\text{cuts}} = 4 \implies T_b = 16$ (`16` terms, max width **`4Q`**), $E_{\text{QKD}} = -7.196388$.
    - Lag $\delta = 3$ ($M = 4$): $k_{\text{cuts}} = 6 \implies T_b = 64$ (`64 <= 1024` terms, max width **`4Q`**), $E_{\text{QKD}} = -7.212246$ (matching uncut 8Q `NOQKD` matrix elements $S_{m,m'}, H_{m,m'}$ to **`<= 1e-12`** with **zero** variational parameters).

### 5.4 Workflow 4 — 8Q Multi-Cut QAOA Max-Cut ("Cutting the Circuit to Solve Max-Cut")

- **System:** Weighted 8-vertex clustered graph $G_8$ (`9` edges, exact classical Max-Cut optimum **`6.2000`**, $\min H_C = -6.2000$) partitioned horizontally into **$K = 3$ vertex clusters (`3Q + 3Q + 2Q`)**:
  - Cluster $B_0 = \{0, 1, 2\}$ (triangle, weights `1.0`), Cluster $B_1 = \{3, 4, 5\}$ (triangle, weights `1.0`), Cluster $B_2 = \{6, 7\}$ (dimer, weight `1.2`), coupled by **2 inter-cluster bridge edges** $(2, 3)$ and $(5, 6)$ of weight `0.5` (exercising tied QAOA parameters $\gamma_l$ shared across intra-block and bridge `HYQ_RZZ`s, §2 #1).
- **Multi-Cut Scaling Across QAOA Depths $p = 1, 2$ & $K = 4 \times 2\text{Q}$ Multiplexed Comparison:**
  - **$p = 1$ ($K = 3$, `3Q + 3Q + 2Q`, max QPU width `4Q`):** Cuts `2` bridge `HYQ_RZZ` gates $\implies k_{\text{cuts}} = 2, T = 4, T^2 = 16$, running only **`16` deduplicated `2Q`–`4Q` sub-circuits** (vs `48` naive). Converges to $\langle H_C \rangle = \mathbf{-5.572792}$ (**approximation ratio `0.898837`**), matching uncut 8Q `hyq_qaoa_new` to `<= 1e-12`.
  - **$p = 2$ ($K = 3$, `3Q + 3Q + 2Q`, max QPU width `4Q`):** Cuts `4` bridge `HYQ_RZZ` gates $\implies k_{\text{cuts}} = 4, T = 16, T^2 = 256 \le 1024$ (**`156` deduplicated `2Q`–`4Q` sub-circuits** vs `768` naive). Converges to $\langle H_C \rangle = \mathbf{-5.846103}$ (**approximation ratio `0.942920`**).
  - **$p = 1$ Four-Way Cut ($K = 4 \times 2\text{Q}$ clusters, $k_{\text{cuts}} = 3$ bridge edges, max QPU width `3Q`):** $T = 8, T^2 = 64$, **`26` deduplicated `2Q/3Q` sub-circuits**, routed across 4 simulated 3-qubit nodes via `hyq_run` + `hyq_cut_mux_backend_new` (`MuxBackend`).

### 5.5 Honest Paradigm Comparison Summary

| Metric | Uncut 8Q Baseline | Track (a) `4Q+4Q` Forging (Schrödinger) | Track (a) `4Q+4Q` Forging (Heisenberg) | Track (b) Leiden Gate Cutting ($K$ blocks, $k_{\text{cuts}}$) |
|---|---|---|---|---|
| Required QPU Register Width | $8\text{Q}$ ($9\text{Q}$ Hadamard) | **$4\text{Q}$** (`0` ancillas) | **$4\text{Q}$** (`0` ancillas) | **$\max_k n_k + 1$** (`3Q` for `4x2Q`, `4Q` for `3+3+2`, `5Q` for `4+4`) |
| Circuit Expressivity | Arbitrary $8\text{Q}$ circuit | Bipartite rank-$k$ Schmidt ansatz (incl. asym `b_B`) | Real $U$, $V=U, b_B=b_A$ symmetric Schmidt ansatz | **Arbitrary $8\text{Q}$ circuit** (exact for all gates) |
| Sub-Circuit Depth / 2Q Cost | $D_{\text{8Q}}$ | $D_{\text{4Q}} + (d_{n,m}-1)$ (`0` extra in `PRODUCT`) | **$2 D_{\text{4Q}} + O(1)$** (forward + backward) | `<O>`: $D_{\text{block}} + k_{\text{local cuts}}$ (**`0` Toffoli**); `<psi_a\|O\|psi_b>`: `CTRL_BOTH` controlled body (`H6`) |
| Shot / Term Scaling | $O(\|w\|_1^2 / \epsilon^2)$ | $O(\|w\|_1^2 \|\lambda\|_1^4 / \epsilon^2)$ (`4^d` if `PRODUCT`) | **$O(\|w\|_1^2 / \epsilon^2)$** stratified (indep. of $\|\lambda\|_1, N$) | $T = \prod S_g$, $T^2 = 4^{k_{\text{cuts}}}$ (`CPM`, rank-2 cuts) |
| `ZNE` & `ReadoutFix` | `HYQ_AVERAGES` safe | **Full `ZNE` + `ReadoutFix(4)`** | `HYQ_COUNTS` (`ReadoutFix` skipped, Trap `#42`) | **Full `ZNE` + `ReadoutFix(max_k n_k + 1)`** |

---

## 6. Phase 17 Round Decomposition (`r027a`–`r027d`), Reciprocal Polemos Plan & Kill Gates (`G1`–`G8`)

### 6.1 Four-Round Tactical Decomposition & Reciprocal Cross-Vendor Audit Plan

| Round | Target Writable Scope | Strike Agent | `03_polemos` Red-Team Auditor | Deliverables |
|---|---|---|---|---|
| **`r027a-alg-cut-forge`** | `include/hyq/cut.h`, `alg/src/{forge,cut}.c`, `alg/tests/test_cut.c`, `_tools/check_boundaries.py`, `Makefile`, `CMakeLists.txt` | `claude-opus-hitman` | `carbon` (Gemini Carbon High) | All `22` `hyq_*` C99 exports, `7` zero-pad LP64 structs, Track (a) Schrödinger (`ENTANGLING` + `PRODUCT` + `bitstrings_B_optional`) + stratified Heisenberg (`H7`) + `SM.10` Jacobi + HopGate, Track (b) integer-cost $K$-block partitioner + Appendix A Hadamard (`0` Toffoli) + `CTRL_BOTH` cross matrix elements (`H6`) + `CPM`/`SPM` + $T\times T$ PSD detector (`H4`) + Ch. 4 3-class `Sub`/`Sign`/`Homotopy` VQE + `hyq_cut_mux_backend_new` (`H1`/`H2`), sanitizer-clean C kill gates `G1`, `G2`, `G2'`, `G3.1`, `G4`, `G5`, `G8` |
| **`r027b-py-cut-ffsim`** | `py/hyq/cut.py`, `py/hyq/cut_ffsim.py`, `py/hyq/__init__.py`, `py/tests/test_cut.py` | `claude-opus-hitman` | `carbon` (Gemini Carbon High) | Stdlib-only `ctypes` bindings (`_layout_check()` incl. `104`-B `HyqCutPsdReport`, Traps `#38`/`#47` guards), `MuxBackend` & `ParallelMultiQpuBackend`, `CircuitTap`/`hyq.draw` sub-circuit rendering, lazy `ffsim` + `blocked_jw_from_fermion_tensors` + `USE_QISKIT_C=1` adapter + pure-stdlib protocol mock tests |
| **`r027c-cut-workflows-gpu`** | `examples/circuit_cutting_forging_8q.py`, `examples/Makefile`, `py/tests/test_cut_gpu.py` | `claude-opus-hitman` | `carbon` (Gemini Carbon High) | Blocked-spin JW benchmark builder + all 4 mandatory 8Q hybrid workflows (`VQE`, `VQLS`, `RT-QK`, `QAOA` multi-cut), 5Q `ibmq_ourense` noisy small-QPU execution with `ReadoutFix(4)`/`ReadoutFix(5)`, live `laptop-01` `RTX 3050 Ti` (`sm_86`) CUDA parity (`G7`), fleet runs on `Air`, `laptop-02`, `laptop-01` |
| **`r027d-cut-docs-tutorial`** | `wiki/15-circuit-cutting-and-entanglement-forging.md`, `wiki/CONTEXT.md`, `glossary/circuit-cutting-forging.md`, `glossary/CONTEXT.md`, `map/objects/abi/hyq-cut.md`, `map/`, `wiki/jupyter_tutorials/17_horizontal_circuit_cutting_and_forging_8q.ipynb` | `helium-writer` (Wave 1 draft + Wave 2 live outputs) | **`claude-opus-hitman` (Reciprocal Cross-Vendor Audit!)** | Undergraduate Wiki Ch. `15`, Glossary & System Map cards, and live CPU + `RTX 3050 Ti` Tutorial `4.17` featuring multi-cut circuit drawings, variational-violation plots, Homotopy escape curves, and 4-algorithm 8Q tables |

### 6.2 Strict Quantitative Kill Gates (`G1`–`G8`, incl. `G2'`)

Nothing advances past `02_strike` or `03_polemos` in `r027a`–`r027d` unless **every** applicable quantitative gate passes:

- **`G1` — Multi-Cut & Multi-Block Exact `CPM` Parity + Mux & Covariance-Aware Variance (`r027a`, `r027b`):** Across all 6 cuttable gate types (`HYQ_CZ`, `HYQ_CX`, `HYQ_RZZ`, `HYQ_ECR`, `HYQ_SWAP`, and 3-block `HYQ_PAULI_ROT` in pinned Table 2.1 form `H5`), for cut counts **$k_{\text{cuts}} \in \{1, 2, 3, 4\}$** and block counts **$K \in \{2, 3, 4\}$** (`4Q+4Q`, `3Q+3Q+2Q`, `2Q+2Q+2Q+2Q`) on random multi-term `hyq_observable`s $H$ (with all $X/Y/Z$ combinations):
  - `|E_cut_cpm - E_uncut_8q| <= 1e-12` on both a single backend and `hyq_cut_mux_backend_new` (`nbackends = K`, verifying whole-body-group routing, atomic summed `quote()` `HYQ_E_BUDGET` rejection, and mid-batch failure partial-spend `error()` reporting `H1`/`H2`/§2 #8),
  - `deduplicate_local = 1` matches `deduplicate_local = 0` to `<= 1e-14` while executing the exact formula $\sum_k T_k(T_k+1)/2$ sub-circuits with exact-width tails (`tail->nqubits == circuit->nqubits`, §2 #5),
  - Under shot sampling (`shots_per_group > 0`, `deduplicate_local = 1`), `hyq_cut_eval_result.variance` includes shared-block reuse covariance and agrees with empirical sample variance across `>= 128` independent seeds within `[0.65, 1.45]x`.
- **`G2` & `G2'` — Intra-Circuit 0-Toffoli Cut-Local Hadamard vs Cross-Circuit `CTRL_BOTH` 2Q Counts & Budget Cap (`r027a`, `H6`):**
  - **`G2` (Scoped strictly to `hyq_cut_plan_subcircuit_new`):** Inspecting `hyq_cut_plan_subcircuit_new` verifies **`0` Toffoli (`6-CX`) expansions** of internal uncut `CX`/`CZ` gates and exact 2Q gate count $N_{2\text{Q}}^{\text{internal}}(B_k) + \sum_{g: V_{i_g} \neq V_{j_g}} |\mathrm{supp}_{B_k}(g)|$; setting `k_cuts = 6` rank-2 cuts ($T^2 = 4096 > 1024$) with default `max_cut_terms = 0` (`1024`) returns `HYQ_E_BUDGET` with `0` backend calls.
  - **`G2'` (`hyq_cut_eval_matrix_element` `CTRL_BOTH` Lowering):** Verifies `hyq_cut_eval_matrix_element` keeps sub-circuit width $\le \max_k n_k + 1$, matches uncut $n$-qubit $\langle \psi_a | O | \psi_b \rangle$ (`value` and `value_im`) to `<= 1e-12`, and emits exact `hyq_prim_matrix_element_pauli_new` (`CTRL_BOTH`) controlled-body 2Q gate counts (`6` 2Q gates per controlled internal `CX`/`CZ`, `2` per controlled `RX`/`RY`/`RZ`, `1` per controlled `S`/`SDG`/`RZZ`).
- **`G3` — Entanglement Forging Exact Parity Across All Modes, Shot Hygiene & 8Q Benchmark (`r027a`, `r027c`):**
  1. **Exact-mode parity (`shots_per_group == 0`):** For random real orthogonal 4Q $U(\theta)$, $k = 3$ distinct bitstrings, and general 8Q observables (both even-$Y$ and odd-$Y$ cross terms), `SCHRODINGER + ENTANGLING`, `SCHRODINGER + PRODUCT` ($4^d$), `HEISENBERG`, and direct $8\text{Q}$ statevector $(U \otimes U)\sum_n \lambda_n |b_n\rangle|b_n\rangle$ agree within **`<= 1e-12`**; complex asymmetric $U \neq V$ with distinct `bitstrings_B_optional` (`H3`) agrees with direct $8\text{Q}$ statevector within **`<= 1e-12`**; duplicate bitstrings (`H8`) or `bitstrings_B_optional != NULL` with `spin_symmetric == 1` return `HYQ_E_ARG`.
  2. **8Q blocked-spin benchmark (`shots_per_group == 0`):** On the 185-term blocked-spin 8Q active-space benchmark (`E_FCI = -74.99542977 Ha`), 3-layer `HYQ_FORGE_HOP_EDDINS_CZ` (`9` params, $k = 3$ bitstrings `{0b0011, 0b0101, 0b1010}`, `9` unique `4Q` circuits) satisfies **`|E_forged(theta*) - E_exact_forged_optimum(ansatz, theta*)| <= 1e-8 Ha`** evaluated at the same parameter vector $\theta^*$, and reports the measured FCI correlation gap `|E_forged - E_FCI|` explicitly (reference dense optimum `1.3090 mHa < 1.6 mHa` for pairs `(0,1),(2,3),(1,2)` per layer; Opus's pending row in `p027-opus-redteam-review.md` §3 independently verifies the exact ansatz optimum).
  3. **Shot-mode hygiene (`H7` & winner's-curse flag):** When `shots_per_group > 0` (including highly skewed $\lambda_n$ such as $(0.9999, 0.01, 0.01)$), `0` items are emitted with `shots == 0`, deterministic stratified Heisenberg estimation is unbiased within `3.5 sigma`, and `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS` is set in `out.flags` whenever `lambda_mode == HYQ_FORGE_LAMBDA_JACOBI && k > 1`.
- **`G4` — Murris Ch. 3 Variational-Bound Counterexamples & `H4` $T \times T$ PSD Detector (`r027a`):**
  1. On 2Q cut **`HYQ_CX(0, 1)`** (pinned Table 2.1 rank-2 unitary form, identity-dressed branch `0`, `H5`) at input `|01>` (`HYQ_X(1)`), `SPM_CROSS` evaluates `<(Z+I)x(Z+I)> = -2.0` (`<= 1e-12`, `< 0 = lambda_0`) while `<Z x Z>` stays in `[-1.0 - 1e-12, +1.0 + 1e-12]` across 50 random product inputs, and `hyq_cut_check_trace_psd` reports `is_psd == 0`, `trace_m == 0.0` (`<= 1e-14`), `min_eigval == -0.5` (`<= 1e-12`), `gram_clipped == 0`.
  2. On 2Q cut **`HYQ_CX(0, 1)` (rank-2 unitary form, identity-dressed `(S, SX)` branch `0`, `H5`)** under 3-term `SPM_CUSTOM` `{(0,0), (0,1), (1,0)}` at `|1> x RX(atan(0.5) - pi)|0>`, `hyq_cut_check_trace_psd` reports `is_psd == 0`, `min_eigval == (1 - sqrt(5))/4` (`-0.309016994374947`, `<= 1e-12`), `max_eigval == (1 + sqrt(5))/4` (`<= 1e-12`), unnormalized `<Z x Z> == -sqrt(5)/2` (`-1.118033988749895`, `<= 1e-12`), and trace-normalized `<Z x Z> / Tr(M) == -sqrt(5)` (`-2.236067977499790`, `<= 1e-12`), while `SPM_DIAG` reports `is_psd == 1, algebraic_psd == 1`, and shot-noisy boundary states report `is_psd == -1` with unclipped `gram_min_eigval` / `gram_clipped` populated (`H4`).
- **`G5` — Murris Ch. 4 Multi-Block Barren-Plateau Escape (`r027a`, `r027c`):** On the 8Q $K = 4$ (`2+2+2+2`), $k_{\text{cuts}} = 3$ (`T = 8, T^2 = 64`) global-observable plateau benchmark initialized at `theta_q = pi/2 - 0.005` ($E^* = -1.0$), under equal inner-step budget (`10` sweeps, `6` inner `PSR_GD` steps/block):
  - Vanilla full-circuit PSR-GD and fixed `HYQ_CUT_SURROGATE_SUB` stall on the plateau (`E > -1e-4`),
  - `HYQ_CUT_SURROGATE_SIGN` escapes immediately (`E < -0.80`) while exhibiting fixed-point bias `E - E* >= 0.03` ($\phi^* \notin \Theta^*$),
  - Default `HYQ_CUT_SURROGATE_HOMOTOPY` escapes the plateau **and** converges to **`|E - E*| <= 2e-3`**, while coefficient-only cut parameters update with `0` extra quantum calls and tied QAOA parameters invalidate caches cleanly (§2 #1).
- **`G6` — Four 8Q Hybrid Workflows & Small-QPU `ReadoutFix` Execution (`r027c`, `r027d`):** All 4 mandatory 8Q workflows (`VQE`, `VQLS` with fidelity `>= 0.97` & `> 5x` random control margin, `RT-QK` $M=4$ cutting error by `>= 45%` with `0` variational params, and `QAOA` $K=3$ Max-Cut reaching ratio `>= 0.89` at $p=1$ and `>= 0.94` at $p=2$) match uncut 8Q evaluations to `<= 1e-12` in exact mode and execute cleanly through 5-qubit `ibmq-ourense-2019-09-29` `SUPEROP_2N` + `ReadoutFix(4)` (Track a) / `ReadoutFix(5)` (Track b).
- **`G7` — Live `RTX 3050 Ti` (`sm_86`) CUDA Parity (`r027c`, `r027d`):** Across `GpuNoiselessSim` (`NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`) and `GpuNoisySim` (`PTM_PAULI`, `SUPEROP_2N`, `TRAJECTORIES`), CPU vs GPU forged and multi-cut evaluations agree to **`<= 1e-12`** (deterministic engines) and within `3.5 sigma` (`TRAJECTORIES` shot sampling), with `compute-sanitizer --tool memcheck` reporting `0` errors.
- **`G8` — Scale Invariance, Sanitizer & Boundary Cleanliness (`r027a`–`r027d`):** `hyq_forge_solve_lambdas_jacobi` and `hyq_cut_check_trace_psd` preserve relative accuracy `<= 1e-11` under Hamiltonian/Gram rescaling $\alpha \in \{10^{-250}, 10^{+250}\}$ (Trap `#30`); `gcc`/`clang` `ASan + UBSan + LSan` (`laptop-01`, `laptop-02`) and `UBSan + Guard Malloc` (`Air`) report `0` errors / `0` leaks; `python3 _tools/check_boundaries.py` and `python3 -I _tools/links.py` both pass with `0` banned domain nouns.

---

### 6.3 Pre-Freeze Reconciliation Ledger (`p027-opus-redteam-review.md` $\to$ `p027` v2)

All 8 header changes (`H1`–`H8`), all 8 red-team answers (§2 `#1`–`#8`), and all §3–§4 kill-gate pins from `claude-opus-hitman`'s pre-flight review are locked into this v2 specification:

| Review Item | Locked v2 Resolution in `include/hyq/cut.h` & §§1–6 |
|---|---|
| **`H1` + §2 `#8`** (`25 -> 22` exports & mux budget/partial-spend honesty) | Removed `hyq_forge_eval_energy_multi`, `hyq_cut_eval_observable_multi`, `hyq_cut_run_multi`; `hyq_cut_eval_matrix_element` and `hyq_cut_check_trace_psd` take a single `hyq_backend *`. Multi-QPU goes strictly through `hyq_cut_mux_backend_new`, whose `quote()` sums inner quotes (`UINT64_MAX`-guarded) on the exact `run()` split for atomic `hyq_run` `HYQ_E_BUDGET` checks, and whose `error()` records partial spend on mid-batch inner failure. |
| **`H2` + §2 `#5`** (Mux routing & mixed-width QWC grouping) | Dropped `mux_policy` from `hyq_cut_options` (`reserved` at offset 28, `80` B zero-pad); replaced `HYQ_CUT_MUX_BY_BLOCK` with whole contiguous `(circuit, theta, fold)` body-group routing (`HYQ_CUT_MUX_BODY_ROUND_ROBIN` / `TIGHTEST_FIT`). `cut.c` emits exact-width tails (`n_k` or `n_k + 1`), deduplicates on `(k, i\|_k, j\|_k, O_k, REAL/IMAG)`, and keeps body tails adjacent. |
| **`H3` + §2 `#4`** (Asymmetric open-shell spin sectors) | Added `const uint64_t *bitstrings_B_optional` (`NULL` => `b_{n,B} = b_{n,A}`; non-`NULL` with `spin_symmetric == 1` or `HEISENBERG` => `HYQ_E_ARG`) to `hyq_forge_eval_energy` and `hyq_forge_vqe_new`; documented constant-XOR-offset limitation in §4.2. |
| **`H4` + §2 `#2`** (`hyq_cut_psd_report` Gram spectrum & tri-state `is_psd`) | Extended `hyq_cut_psd_report` (`104` B, `0` implicit pad) with `gram_min_eigval`, `gram_max_eigval`, `gram_clipped`, `reserved`, and tri-state `is_psd` (`1`, `0`, `-1` when `\|min_eigval\| <= z * sigma_hat`); exact-mode `-1e-13 * gram_max_eigval` relative check, `G_+` projection, `tilde_A * G_+` similarity spectrum, and "non-exponential in $n$, exponential in $k_{\text{cuts}}$" wording. |
| **`H5` + §2 `#6`** (Pinned decomposition table, branch-0 order & `PAULI_ROT` width) | Pinned per-gate operator-Schmidt table, `r = 0` identity-dressed branch order, mixed-radix multi-index decoding, and $A_r A_s^\dagger = i^p P$ dressing cancellation directly inside `include/hyq/cut.h`; named `HYQ_CX(0,1)` rank-2 branch-0 form in `G4.2`; confirmed `max_exec_qubits = max_k(n_k + [T_k > 1])` for multi-wire `PAULI_ROT`. |
| **`H6` + §4** (`hyq_cut_eval_matrix_element` contract, `G2` & `G2'`) | Stated in `cut.h` that cross-circuit distinct-body block factors use `hyq_prim_matrix_element_pauli_new` (`CTRL_BOTH`, $n_k + 1$ qubits, incl. CCZ/Toffoli class for internal 2Q gates); scoped `G2`'s `"0 Toffoli"` to `hyq_cut_plan_subcircuit_new` and added `G2'`. |
| **`H7` + §2 `#3`** (Heisenberg shot contract & deterministic stratification) | Prohibited emitting `HYQ_AVERAGES` / `HYQ_COUNTS` items with `shots == 0` when `shots_per_group > 0`; defaulted Heisenberg shot allocation (`copysamples == 0`) to deterministic largest-remainder proportional stratification ($n_i \ge 1$ for $\lambda_i \neq 0$, re-weighted by $p_i = \lambda_i^2$), keeping `copysamples >= 1` (`SM.6`) as Trap `#8` opt-in. |
| **`H8`** (Bitstring validation) | Duplicate `b_n == b_m` ($n \neq m$) in `bitstrings_A` or `bitstrings_B_optional` returns `HYQ_E_ARG`, alongside `b_n >= 2^N` and `1 <= N <= 31`. |
| **§2 `#1`** (3-class parameters in `hyq_cut_block_vqe_new`) | Classified parameters at plan time into block-exclusive (cached $C_{l,\alpha}$), coefficient-only (exact classical trigonometric Rotosolve update, `0` extra quantum calls), and tied (end-of-sweep global step + per-parameter version-counter cache invalidation). |
| **§2 `#7`** (`hyq_cut_auto_partition` integer cost & Stirling bound) | Integer $\sum \log_2 S_g$ cost (no float `ln`), canonical `qubit_block[0] == 0`, lexicographic tie-break, exact enumeration for Stirling $S(n, K) \le 2^{20}$, else `HYQ_E_UNSUPPORTED`. |
| **§3 & §4** (Blocked-JW builder, `G3.2` pin, Jacobi bias & cut covariance) | Noted blocked-JW generator (`r027b`/`r027c`), pinned `G3.2` on `\|E_forged - E_exact_forged_optimum(ansatz)\| <= 1e-8` from identical $\theta^*$ (reporting FCI gap as measured figure), added `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS`, and mandated delta-method shared-measurement covariance in `hyq_cut_eval_result.variance`. |

---

## Blast Radius (`map/effects/CONTEXT.md`)

- **Hits (Additive Only in Phase 17 `r027a`–`r027d`):**
  - New additive header: `include/hyq/cut.h` (`HYQ_ABI = 3` untouched, `22` exports, `7` zero-pad LP64 structs)
  - New C99 sources & tests: `alg/src/forge.c`, `alg/src/cut.c`, `alg/tests/test_cut.c`
  - New Python modules & tests: `py/hyq/cut.py`, `py/hyq/cut_ffsim.py` (lazy optional), `py/tests/test_cut.py`, `py/tests/test_cut_gpu.py`, re-exports in `py/hyq/__init__.py`
  - Build & firewall updates: `_tools/check_boundaries.py`, `Makefile`, `CMakeLists.txt`, `alg/Makefile`
  - Examples & pedagogy: `examples/circuit_cutting_forging_8q.py`, `wiki/15-circuit-cutting-and-entanglement-forging.md`, `glossary/circuit-cutting-forging.md`, `map/objects/abi/hyq-cut.md`, `wiki/jupyter_tutorials/17_horizontal_circuit_cutting_and_forging_8q.ipynb`
- **Does NOT Hit (Zero Modifications):**
  - Frozen `HYQ_ABI = 3` headers (`include/hyq/core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) and `py/hyq/_abi.py`
  - Prior additive headers (`cal.h`, `qaoa.h`, `gpu.h`, `shadows.h`, `primitives.h`, `ansatz.h`, `excited.h`, `adaptive.h`, `opt_ext.h`, `grad.h`, `dqe.h`)
  - `core/`, `compile/`, `sim/`, `opt/`, `cal/`, and the standalone sibling `qising` track (`include/qising/`, `ising/`, `py/qising/`, `QISING_ABI = 1`)

## Owner Decision

Reconciled `v2` (`H1`–`H8`, §2 `#1`–`#8`, §3–§4 kill-gate pins incorporated from `agent_notebook/proposals/p027-opus-redteam-review.md`); ready for owner sign-off to freeze `include/hyq/cut.h` in `r027a/01_brief`.
