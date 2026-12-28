# 15 — Horizontal Circuit Cutting & Entanglement Forging

> **Phase 17 status (`r027a`–`r027d` `done`, `46/46` rounds closed; `HYQ_ABI = 3` untouched).** This chapter is the undergraduate pedagogical guide to `hyq`'s **horizontal circuit partitioning** stack ([include/hyq/cut.h](../include/hyq/cut.h), [alg/src/cut.c](../alg/src/cut.c), [alg/src/forge.c](../alg/src/forge.c), [py/hyq/cut.py](../py/hyq/cut.py), [py/hyq/cut_ffsim.py](../py/hyq/cut_ffsim.py), [examples/cut_forge_workflows.py](../examples/cut_forge_workflows.py), and companion notebook [17_circuit_cutting_and_entanglement_forging.ipynb](jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb)). All `22` C99 exports and `7` zero-padding LP64 structs (`72/80/48/80/88/104/72 B`) are verified under sanitizers across Air, `laptop-01`, and `laptop-02` (`r027a` `PASS 0B/0M/1N`, `r027b` `PASS 0B/0M/2N`, `r027c` `PASS 0B/0M/1N`, `r027d` `PASS 0B/0M/0N`). Live verified measurements appear in §5 below; pre-implementation targets from [p027 v2](../agent_notebook/proposals/p027-circuit-cutting-forging-blueprint.md) and [claude-opus-hitman's pre-flight review](../agent_notebook/proposals/p027-opus-redteam-review.md) are labeled explicitly where contrasted.

Suppose you want to solve an **8-qubit** hybrid quantum algorithm—ground-state VQE, a $256 \times 256$ VQLS linear system, Real-Time Quantum Krylov diagonalization, or an 8-vertex QAOA Max-Cut graph—but your quantum processor only has **4 or 5 qubits** (like the legacy 5-qubit `ibmq_ourense` calibration), or you own several small QPUs / simulators you want to coordinate together.

In [Chapter 01](01-architecture-and-abi.md) we introduced the frozen `HYQ_ABI = 3` contract ([core.h](../include/hyq/core.h)), and in [Chapter 14](14-dissipative-quantum-eigensolver.md) we grew circuit *width* by adding fresh bath ancillas. **Horizontal circuit cutting** moves in the opposite direction: it slices an $n$-qubit quantum problem **across its wires** into sub-circuits of width $n_{\text{exec}} \le \max_k n_k + 1 \ll n$, runs each small piece sequentially on one small QPU or multiplexed across $K \ge 2$ small backends, and classically stitches the global expectation value or matrix element back together.

---

## 1. Two Ways to Partition Across Wires Under Frozen `HYQ_ABI = 3`

`hyq` unifies two complementary, mathematically distinct partitioning paradigms under a single purely additive header (`include/hyq/cut.h`), **without changing a single byte** of `HYQ_ABI = 3` (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`, and `py/hyq/_abi.py` stay frozen):

1. **Track (a) — IBM Entanglement Forging** (*Eddins, Motta, Gujarati, Bravyi, Mezzacapo, Hadfield & Sheldon, PRX Quantum 3, 010309 (2022) / `arXiv:2104.10220`*): splits a $2N$-qubit correlated **ansatz** into two $N$-qubit subsystems $(A, B)$ using a classical **Schmidt decomposition** of the reference state. **Zero ancillas are added** ($8\text{Q} \to 4\text{Q} + 4\text{Q}$). Optional lazy interoperability with `ffsim` and `USE_QISKIT_C=1` lives in `py/hyq/cut_ffsim.py`.
2. **Track (b) — Leiden Multi-Block Gate Cutting** (*Marshall, Gyurik & Dunjko `arXiv:2203.13739`; Marshall, Tura & Dunjko `arXiv:2303.13422`; Casper A. Murris, Leiden University MSc Thesis, June 4, 2023*): slices **any existing $n$-qubit circuit** across $K$ wire blocks $B_0 \sqcup \dots \sqcup B_{K-1} = \{0, \dots, n-1\}$ ($2 \le K \le 32$, $k_{\text{cuts}} \ge 1$) by decomposing every cross-block multi-qubit gate into a finite unitary operator-Schmidt sum. Off-diagonal interference terms require at most **1 ancilla qubit per block** ($n_k + 1$).

```mermaid
flowchart LR
    IN["n-Qubit Hybrid Problem (H, A, cost_H, U(theta))"] --> TA["Track (a): IBM Entanglement Forging (2N -> N + N, 0 ancillas)"]
    IN --> TB["Track (b): Leiden Multi-Block Gate Cutting (K = 2..32 blocks, k_cuts >= 1)"]
    TA --> TA1["Schrodinger (Eqs. 2-3): N-qubit |b_n>, |phi^p>, or 4^d product preps"]
    TA --> TA2["Heisenberg (SM.2): N-qubit stratified U^dag W U Born transitions"]
    TA1 --> JAC["SM.10 Normalized k x k Jacobi Solver (h lambda = E lambda)"]
    TA2 --> JAC
    TB --> TB1["Pinned Operator-Schmidt Lowering (CZ, CX, RZZ, ECR, SWAP, PAULI_ROT)"]
    TB1 --> TB2["Block-Local Dedup + App. A Hadamard (0 Toffoli) / Cross CTRL_BOTH (n_k + 1)"]
    TB2 --> TB3["CPM / SPM Stitcher + T x T Gram PSD Detector + Ch. 4 Homotopy Optimizer"]
    JAC --> MUX["hyq_cut_mux_backend_new (HYQ_ABI = 3 MuxBackend, whole-body-group routing)"]
    TB3 --> MUX
    MUX --> QPUS["Single Small QPU / K Cloud QPUs / CPU or CUDA Simulators"]
```

### Why Zero ABI Changes Are Needed (`ABI_BLOCKER_DETECTED: NO`)

Every contract mismatch between mixed-width sub-circuits and frozen `HYQ_ABI = 3` resolves cleanly inside `include/hyq/cut.h` and `alg/src/{forge,cut}.c`:

- **Single multi-QPU seam (`H1`):** Instead of duplicating `*_multi` variants of every evaluator, multi-QPU execution routes exclusively through `hyq_cut_mux_backend_new` (wrapped in Python as `MuxBackend`). Its `quote()` splits `req->items` using the **exact same whole-body-group partition** as `run()` and returns the `UINT64_MAX`-overflow-checked sum of inner quotes. Unmodified `hyq_run` therefore enforces atomic pre-flight `HYQ_E_BUDGET` checks before any inner backend runs. If inner backend $b > 0$ fails *after* earlier backend(s) ran, the mux writes the already-incurred partial cost (`circuits`, `shots`, `two_qubit_gates`, `seconds`) into its `error()` message so real-QPU spend is never hidden.
- **Whole-body-group routing (`H2`):** A generic `hyq_backend` sees only `hyq_item` tuples `(circuit, theta, tail, kind, fold, shots, nobs, obs)` with no block label. The mux scans maximal contiguous `(circuit, theta, fold)` **body groups**—never splitting a shared body, so single-body evolution and 2Q billing stay invariant—and assigns whole groups to width-eligible inner backends (`HYQ_CUT_MUX_BODY_ROUND_ROBIN` or `HYQ_CUT_MUX_BODY_TIGHTEST_FIT`).
- **Exact-width contiguous QWC tails:** `core/src/ref_sim.c` tolerates tails narrower than their body, whereas `sim/src/hyq_sim.cpp` enforces `tail->nqubits == circuit->nqubits`. `alg/src/cut.c` always emits basis tails matching the exact body width ($n_k$ or $n_k + 1$) and keeps each body's QWC clique tails contiguous in `req.items` so `same_body` coalescing works identically on `ref_sim`, CPU/GPU `hyq_sim`, and cloud QPU adapters.
- **`problem_size` vs. `quantum_size`:** Frozen `hyq_report` naturally records `problem_size = 1ULL << n_global` (e.g., `256` for `8Q`) and `quantum_size = 1ULL << max_exec_qubits` (e.g., `16` for `4Q+4Q` forging, `32` for `4Q+4Q` Hadamard cutting, `16` for `3+3+2`, `8` for `2+2+2+2`).
- **`ReadoutFix` compatibility:** Schrödinger forging emits $N$-qubit `HYQ_AVERAGES` items, working directly with `hyq_readout_fix_new(N)`. Gate cutting runs $n_k$-qubit diagonal items and $(n_k + 1)$-qubit Hadamard items measuring ancilla bit $n_k$, so `ReadoutFix(max_k(n_k + (T_k > 1)))` (e.g., `ReadoutFix(5)` on 5Q `ibmq_ourense` for `4Q+4Q` cutting) satisfies `valid_mask` on every item. Heisenberg forging uses `HYQ_COUNTS`, which `ReadoutFix` passes through unmitigated ([Trap #42](../_shared/traps.md)).

---

## 2. Track (a) — IBM Entanglement Forging (`2N -> N + N`, Zero Ancillas)

In many physical and electronic problems, a $2N$-qubit system splits naturally into two $N$-qubit sectors—for instance, spin-$\alpha$ qubits $A = \{0, \dots, N-1\}$ and spin-$\beta$ qubits $B = \{N, \dots, 2N-1\}$. Rather than entangling $A$ and $B$ on a single $2N$-qubit register, **Entanglement Forging** puts all cross-sector entanglement into a classical **Schmidt decomposition** of the reference state.

### 2.1 Schmidt Expansion & Asymmetric Sector Validation (`H3`, `H8`)

For $1 \le N \le 31$ ($2N \le 62$) and Schmidt rank $1 \le k \le 64$, define the forged state (**Eddins Eq. 1**):

$$|\psi(\theta_A, \theta_B, \vec{\lambda})\rangle = \bigl(U(\theta_A) \otimes V(\theta_B)\bigr) \sum_{n=0}^{k-1} \lambda_n \, |b_{n,A}\rangle_A \otimes |b_{n,B}\rangle_B, \qquad \lambda_n \in \mathbb{R}, \quad \sum_{n=0}^{k-1} \lambda_n^2 = 1.$$

- **Separate `bitstrings_B_optional` (`H3`):** When `bitstrings_B_optional == NULL`, `hyq` uses symmetric configurations $b_{n,B} = b_{n,A}$. Why can't we just absorb sector-flip `X` gates into `circuit_B` for open-shell references? A single fixed gate string $V' = V X^c$ can absorb a sector flip **only** when the XOR offset $b_{n,B} \oplus b_{n,A} = c$ is identical for every $n$. Per-$n$ asymmetric open-shell references require passing `bitstrings_B_optional[k]` with `spin_symmetric == 0` (passing non-`NULL` while `spin_symmetric == 1` or in Heisenberg mode returns `HYQ_E_ARG`).
- **Strict distinctness (`H8`):** Every bitstring must satisfy $b_n < 2^N$, and **all entries within `bitstrings_A` (and within `bitstrings_B_optional`) must be pairwise distinct** ($b_n \neq b_m$ for $n \neq m$). Duplicates break orthonormality of the sector basis, making the $k \times k$ Schmidt problem singular so Jacobi would emit a meaningless eigenvalue without triggering a numeric error; `hyq` rejects duplicates immediately with `HYQ_E_ARG`.

### 2.2 Schrödinger-Picture Forging (`Eqs. 2–4`) & Selection Rules

For a $2N$-qubit Pauli Hamiltonian $H = \sum_{m=0}^{M-1} w_m (P_{m,A} \otimes P_{m,B})$, introduce the $\mathbb{Z}_4$-phased superposition states $|\phi^p_{xy}\rangle = (|x\rangle + i^p|y\rangle)/\sqrt{2}$ ($p \in \{0, 1, 2, 3\}$). By the exact polarization identity:

$$|b_{n,A}\rangle\langle b_{m',A}| \otimes |b_{n,B}\rangle\langle b_{m',B}| + \text{h.c.} = \sum_{p=0}^{3} (-1)^p \, |\phi^p_{b_{n,A} b_{m',A}}\rangle\langle \phi^p_{b_{n,A} b_{m',A}}| \otimes |\phi^p_{b_{n,B} b_{m',B}}\rangle\langle \phi^p_{b_{n,B} b_{m',B}}|,$$

the global expectation value reduces strictly to $N$-qubit `HYQ_AVERAGES` expectations $\mathcal{E}_A(P; \varphi) = \langle \varphi | U^\dagger P U | \varphi \rangle$ and $\mathcal{E}_B(P; \varphi) = \langle \varphi | V^\dagger P V | \varphi \rangle$ (**Eddins Eqs. 2–3**):

$$\langle H \rangle = \sum_{m=0}^{M-1} w_m \left[ \sum_{n=0}^{k-1} \lambda_n^2 \, \mathcal{E}_A(P_{m,A}; b_{n,A})\,\mathcal{E}_B(P_{m,B}; b_{n,B}) + \sum_{0 \le n < m' < k} \lambda_n \lambda_{m'} \sum_{p=0}^{3} (-1)^p \, \mathcal{E}_A(P_{m,A}; \phi^p_{b_{n,A} b_{m',A}})\,\mathcal{E}_B(P_{m,B}; \phi^p_{b_{n,B} b_{m',B}}) \right].$$

**Two exact selection rules (`skip_pauli_symmetries == 1`):**
1. **Single-subsystem skip:** Whenever $P_{m,B} = I_B$ (or $P_{m,A} = I_A$), distinctness (`H8`) gives $\langle b_{n,B} | V^\dagger I_B V | b_{m',B} \rangle = \delta_{n,m'}$, killing **100%** of off-diagonal pairs ($n < m'$).
2. **Real-circuit odd-$p$ skip:** When $U$ and $V$ contain only real-amplitude gates, cross terms with odd $n_Y(P_A) + n_Y(P_B)$ vanish identically. When $n_Y(P_A)$ and $n_Y(P_B)$ are both even (true for all `128 / 128` cross terms in Workflow 1's blocked-spin benchmark), the odd phases $p \in \{1, 3\}$ cancel out:
   $$\sum_{p=0}^{3} (-1)^p \mathcal{E}_A(\phi^p)\mathcal{E}_B(\phi^p) = \mathcal{E}_A(\phi^0)\mathcal{E}_B(\phi^0) + \mathcal{E}_A(\phi^2)\mathcal{E}_B(\phi^2) - 2 D_A D_B, \qquad D_A = \frac{\mathcal{E}_A(b_{n,A}) + \mathcal{E}_A(b_{m',A})}{2}.$$
   For symmetric $V = U, b_B = b_A$, this collapses unique $N$-qubit circuits to **$k^2$** (`9` circuits at $k = 3$), shrinking the channel $L_1$ overhead from $\|\mu_{\text{raw}}\|_1 = 2\|\lambda\|_1^2 - 1$ to $\|\mu_{\text{even}}\|_1 = \|\lambda\|_1^2$ and yielding shot scaling $S_{\text{total}} = O(\|w\|_1^2 \|\lambda\|_1^4 / \epsilon^2)$ (**Eq. 4**).

When `copysamples == 0` (default), `hyq` evaluates every unique deduplicated $N$-qubit circuit deterministically in one batched request with `shots_per_group` shots per QWC clique (never emitting `shots == 0` when `shots_per_group > 0`). In `HYQ_FORGE_PICTURE_SCHRODINGER`, setting `copysamples > 0` returns `HYQ_E_UNSUPPORTED` (`r027a` `NIT-01`). Setting `copysamples >= 1` in `HYQ_FORGE_PICTURE_HEISENBERG` activates **SM.6** random channel sampling re-drawn at every optimizer step and keyed on [Trap #8](../_shared/traps.md) SplitMix64 streams `(seed, step, 0x534d36, d)` (`r027a` `MEDIUM-03`).

### 2.3 Exact `SM.3` State Preparation: Entangling vs. $4^d$ Product-State Init

For two distinct sector bitstrings $b_n \neq b_m$ differing at $d = d_{n,m} \ge 1$ qubit indices $D_{n,m} = \{q_0 < q_1 < \dots < q_{d-1}\}$:

| Mode (`prep_kind`) | Circuit Cost on $N$ Qubits | Construction |
|---|---|---|
| `HYQ_FORGE_PREP_ENTANGLING` (`SM.3`, default) | **$d - 1$ `CX` gates**, $\le 4$ phases | Apply `H(q_0)`, phase gate `{I, S, Z, SDG}` for $p$ on $q_0$, ladder `CX(q_{r-1}, q_r)` for $r = 1 \dots d-1$, and `X(q)` wherever $(b_n)_q = 1$. Prepares $|\phi^p_{b_n b_m}\rangle$ exactly. |
| `HYQ_FORGE_PREP_PRODUCT` (`SM.3 Eqs. 22–26`) | **`0` `CX` gates**, **$4^d$ circuits / sector** | Expands $\langle b_n \| U^\dagger P_A U \| b_m \rangle = \frac{1}{2^d} \sum_{\mathbf{p} \in \mathbb{Z}_4^d} i^{\sum_r s_{q_r} p_r} \langle \Phi(\mathbf{p}) \| U^\dagger P_A U \| \Phi(\mathbf{p}) \rangle$ using only 1Q product states $\|\phi^{p_r}_{01}\rangle_{q_r}$ on $D_{n,m}$ ($s_q = -1$ if $(b_n)_q = 0$, $+1$ if $(b_n)_q = 1$). `max_product_hamming` defaults to `4` ($4^4 = 256$), returning `HYQ_E_BUDGET` if $d > \text{max\_product\_hamming}$. |

### 2.4 Number-Preserving Hop Gate (`Eq. 5`): `SO(6)` vs. Free-Fermion `SO(4)`

For particle-conserving sector unitaries $U(\theta)$, **Eddins Eq. 5** attaches a `CZ` gate to a 2-wire Givens rotation:

$$h(\varphi) = G(\varphi)\,\mathrm{CZ}_{q_0, q_1} = \exp\!\left(-i\frac{\varphi}{4}(X_{q_0}Y_{q_1} - Y_{q_0}X_{q_1})\right)\mathrm{CZ}_{q_0, q_1} = \begin{pmatrix} 1 & 0 & 0 & 0 \\ 0 & \cos(\varphi/2) & -\sin(\varphi/2) & 0 \\ 0 & \sin(\varphi/2) & \cos(\varphi/2) & 0 \\ 0 & 0 & 0 & -1 \end{pmatrix}.$$

Why does that tiny $-1$ phase on $|11\rangle$ matter so much? On a 4-mode, 2-particle sector ($\binom{4}{2} = 6$ basis determinants), pure 1-body Givens rotations (`+1` on $|11\rangle$, `HYQ_FORGE_HOP_GIVENS`) stay trapped inside the integrable free-fermion subgroup $SO(4) \subset SO(6)$, stalling above chemical accuracy (`2.8396 mHa` blueprint floor at $k = 6$). Flipping $|11\rangle \to -|11\rangle$ (`HYQ_FORGE_HOP_EDDINS_CZ`) breaks integrability and generates the full interacting $SO(6)$ group—preserving exact particle number and parameter-shift Fourier degree $R_p = 1$ (`base_scale = 0.5`).

### 2.5 `SM.10` Jacobi Eigensolver & Honest Noisy Winner's-Curse Disclosure

Because the forged energy is a quadratic form $\vec{\lambda}^\top h(\theta) \vec{\lambda}$ subject to $\|\vec{\lambda}\|_2 = 1$, optimizing the Schmidt weights $\vec{\lambda}$ requires **no extra quantum calls**: `hyq_forge_solve_lambdas_jacobi` diagonalizes the real-symmetric $k \times k$ matrix $h_{nm}$ classically (**SM.10 Eq. 32**). It validates `isfinite`, pre-normalizes $h / h_{\max}$ ([Traps #30 and #33](../_shared/traps.md)), executes cyclic Jacobi rotations skipping subnormal pivots `!(|h_pq| > 1e-30)`, rescales $E_0$, and canonicalizes $\lambda_{\arg\max|\lambda_n|} > 0$.

> **Statistical honesty — noisy Jacobi winner's curse:** Because the minimum-eigenvalue function $\lambda_{\min}(\cdot)$ is **concave** over real-symmetric matrices, Jensen's inequality guarantees
> $$\mathbb{E}\bigl[\lambda_{\min}(\hat{h})\bigr] \le \lambda_{\min}\bigl(\mathbb{E}[\hat{h}]\bigr).$$
> Running `HYQ_FORGE_LAMBDA_JACOBI` directly on a shot-sampled matrix $\hat{h}$ ($k > 1$, `shots_per_group > 0`) introduces a **downward winner's-curse bias** that can even dip below $E_{\text{FCI}}$. `hyq_forge_eval_energy` explicitly sets `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS` (`1u << 16`) in `out->flags` whenever `shots_per_group > 0 && lambda_mode == HYQ_FORGE_LAMBDA_JACOBI && k > 1`. For an unbiased final shot-sampled energy, evaluate a fresh hold-out shot batch with `HYQ_FORGE_LAMBDA_FIXED` at the converged $\vec{\lambda}^*$.

### 2.6 Heisenberg-Picture Forging (`SM.2`) & Stratified Shot Allocation (`H7`)

When $U$ is real orthogonal ($U^\dagger = U^\top$), $V = U$ (`spin_symmetric == 1`, `bitstrings_B_optional == NULL`), and $\lambda_n \in \mathbb{R}$, every symmetrized cross-sector term $\mathcal{S}(O_1, O_2) = \frac{1}{2}\langle \psi | (O_1 \otimes O_2 + O_2 \otimes O_1) | \psi \rangle$ converts to $N$-qubit forward-backward Born transitions $\mathcal{B}(W) = \sum_{n,m=0}^{k-1} \lambda_n \lambda_m |\langle b_m | U^\dagger W U | b_n \rangle|^2$ (**Eddins SM.2 Eqs. 6–21, Lemmas 1–2**):

1. **Opposite $Y$-parity ($n_Y(O_1) + n_Y(O_2)$ odd):** $\mathcal{S}(O_1, O_2) \equiv 0$.
2. **Identical Paulis ($O_1 = O_2$):** $\mathcal{S}(O_1, O_1) = (-1)^{n_Y(O_1)}\,\mathcal{B}(O_1)$.
3. **Anti-commuting ($\{O_1, O_2\} = 0$, same $Y$-parity, Lemma 1):** With $P_{12} = -i O_1 O_2$ and $V_\pm = \mathrm{PAULI\_ROT}(\pm\frac{\pi}{2}, P_{12})\,O_1$, $\mathcal{S}(O_1, O_2) = \frac{(-1)^{n_Y(O_1)}}{2}(\mathcal{B}(V_+) - \mathcal{B}(V_-))$.
4. **Commuting distinct ($[O_1, O_2] = 0, O_1 \neq O_2$, same $Y$-parity, Lemma 2):** With $O_3 = O_1 O_2$ and $\tilde{W}_{a,b} = \mathrm{PAULI\_ROT}(-a\frac{\pi}{2}, O_1)\,\mathrm{PAULI\_ROT}(-b\frac{\pi}{2}, O_2)\,\mathrm{PAULI\_ROT}(+ab\frac{\pi}{2}, O_3)$ for $(a, b) \in \{\pm 1\}^2$, $\mathcal{S}(O_1, O_2) = (-1)^{n_Y(O_1)}\bigl[\frac{1}{2}\sum_{a,b} ab\,\mathcal{B}(\tilde{W}_{a,b}) + \sum_{n=0}^{k-1} \lambda_n^2 \langle b_n | U^\dagger O_3 U | b_n \rangle\bigr]$.

The payoff is dramatic: Heisenberg forging eliminates the $\|\lambda\|_1^4$ shot overhead, achieving $O(\|w\|_1^2 / \epsilon^2)$ shots **independent of $N$ and $\|\lambda\|_1$**, at the cost of roughly double circuit depth ($U^\dagger W U$).

**Stratified allocation & the zero-shot prohibition (`H7`):** In `core.h`, `HYQ_AVERAGES` with `shots == 0` means **exact oracle evaluation** (`HYQ_FLAG_EXACT`), while `HYQ_COUNTS` with `shots == 0` is invalid (`HYQ_E_ARG`). Rounding a tiny-weight stratum ($\lambda_i = 0.01$) down to `0` shots would silently leak an exact oracle call into a sampled run! Therefore, when `shots_per_group > 0`, `alg/src/forge.c` **never emits any `HYQ_AVERAGES` or `HYQ_COUNTS` item with `shots == 0`**.
- **Default (`copysamples == 0`):** Over active strata $\mathcal{A} = \{i : \lambda_i \neq 0\}$ ($k_{\text{act}} = |\mathcal{A}|$, $p_i = \lambda_i^2 / \sum_{j \in \mathcal{A}} \lambda_j^2$, budget $S = \max(\text{shots\_per\_group}, k_{\text{act}})$), **deterministic largest-remainder proportional stratified allocation** sets $n_i = 1 + \lfloor (S - k_{\text{act}}) p_i \rfloor$ and assigns remainders in descending fractional order (ascending $i$ ties). That guarantees $n_i \ge 1$ and $\sum_{i \in \mathcal{A}} n_i = S$ with **zero RNG**. Each stratum mean $\hat{r}_i$ is re-weighted by its exact probability $p_i$ (not $n_i / S$), giving stratified variance $\le$ i.i.d. importance sampling.
- **Opt-in (`copysamples >= 1`):** **SM.6** random importance draws $i \sim p_i$ keyed on [Trap #8](../_shared/traps.md) streams with `shots = copysamples >= 1`.

### 2.7 Optional Lazy `ffsim` & `USE_QISKIT_C=1` Interop (`py/hyq/cut_ffsim.py`)

`py/hyq/cut.py` remains 100% Python stdlib (`ctypes`, `math`, `concurrent.futures`, `typing`), preserving zero-third-party `import hyq` purity. Users who want `ffsim` or Qiskit C transpilation import the lazy module `py/hyq/cut_ffsim.py`, which provides:
- `from_ffsim_hop_operator(hop_op, *, hop_variant="givens")` — duck-types `ffsim.HopGateAnsatzOperator`, mapping $\exp(\theta(c^\dagger_i c_j - c^\dagger_j c_i))$ to JW-dressed `HYQ_PAULI_ROT` pairs with $\varphi_r = 2\theta_r$ (blueprint target: `<= 1e-12` Ha parity with `ffsim.multireference_state_prod`).
- `blocked_jw_from_fermion_tensors(one_body, two_body_chemist, core_energy=0.0, *, tol=1e-12)` — maps spatial 1- and 2-body tensors into a $2N$-qubit **blocked-spin** (`(p, sigma) -> p + N*sigma`) `hyq.Observable`.
- `occupations_to_bitstrings(reference_occupations, n_modes)` — returns `(bitstrings_A, bitstrings_B_or_None)`, using `bitstrings_B` whenever the XOR offset $b_{n,B} \oplus b_{n,A}$ varies with $n$ (`H3`).
- `compile_forged_subcircuits(...)` — routes generated $N$-qubit sub-circuits through `hyq.Compiler(..., backend_kind=HYQ_COMPILER_QISKIT_C)` (6-step pass pipeline, see [Chapter 02](02-compilation-and-routing.md)) or OpenQASM 3 export ([Chapter 10](10-cloud-qpu-orchestration-blueprint.md)). CI exercises a pure-stdlib `SimpleNamespace` protocol double when `ffsim` is absent.

---

## 3. Track (b) — Leiden Multi-Cut Partitioning (`K >= 2`, `k_cuts >= 1`)

Entanglement forging needs a bipartite Schmidt ansatz. What if you already have an *arbitrary* $n$-qubit circuit and want to slice it horizontally across $K$ blocks ($2 \le K \le 32$), e.g. `4Q + 4Q`, `3Q + 3Q + 2Q`, or `2Q + 2Q + 2Q + 2Q`? That is **Leiden multi-block gate cutting**.

### 3.1 Pinned Operator-Schmidt Table & the Corrected `CNOT` Identity (`H5`)

Every cross-block multi-qubit gate $G$ in `HYQ_ABI = 3` expands exactly as a sum of tensor products of native 1-qubit gates inside each block:

$$G = \sum_{r=0}^{S_G - 1} \gamma_r \bigotimes_{k=0}^{K-1} W_{r, k}, \qquad W_{r, k}^\dagger W_{r, k} = I_{2^{n_k}}.$$

Both the decomposition and the **branch index ordering** ($r = 0$ always pinned to the identity / identity-dressed branch) are frozen ABI contracts (`H5`), because `T`, deduplication counts, and every Subset Partition Model (`SPM`) expectation value depend on which term is branch `0`:

| `core.h` Gate | Rank $S_G$ | Pinned Branch-Ordered Sum (`r = 0` Identity / Identity-Dressed) | Native `core.h` 1Q Ops $(W_{r, q_0}, W_{r, q_1})$ | $\sum_r \|\gamma_r\|$ |
|---|---:|---|---|---:|
| `HYQ_CZ(q0, q1)` | `2` | $\frac{1-i}{2}(S \otimes S) + \frac{1+i}{2}(S^\dagger \otimes S^\dagger)$ | `r=0`: `(S, S)` · `r=1`: `(SDG, SDG)` | $\sqrt{2}$ |
| `HYQ_CX(q0, q1)` | `2` | $\frac{1-i}{2}(S \otimes \mathrm{SX}) + \frac{1+i}{2}(S^\dagger \otimes \mathrm{SX}^\dagger)$ | `r=0`: `(S, SX)` · `r=1`: `(SDG, SX; X)` | $\sqrt{2}$ |
| `HYQ_RZZ(q0, q1, th)` | `2` | $\cos(\frac{\theta}{2})(I \otimes I) - i\sin(\frac{\theta}{2})(Z \otimes Z)$ | `r=0`: `(I, I)` · `r=1`: `(Z, Z)` | $\le \sqrt{2}$ |
| `HYQ_ECR(q0, q1)` | `2` | $+\frac{1}{\sqrt{2}}(X \otimes I) - \frac{1}{\sqrt{2}}(Y \otimes X)$ | `r=0`: `(X, I)` · `r=1`: `(Y, X)` | $\sqrt{2}$ |
| `HYQ_SWAP(q0, q1)` | `4` | $\frac{1}{2}(I\otimes I + X\otimes X + Y\otimes Y + Z\otimes Z)$ | `r=0..3`: `(I,I), (X,X), (Y,Y), (Z,Z)` | `2` |
| `HYQ_PAULI_ROT(th, x, z)` | `2` | $\cos(\frac{\theta}{2})\bigotimes_k I_{B_k} - i\sin(\frac{\theta}{2})\bigotimes_k P_k$ | `r=0`: $I_{B_k}$ · `r=1`: $P_k$ | $\le \sqrt{2}$ |

> **Correction of the Murris Ch. 2 `CNOT` typo:** Murris's 2023 MSc thesis (Ch. 2) writes $\mathrm{CNOT} = \frac{1}{1+i}(S \otimes HSH + S^\dagger \otimes HS^\dagger H)$, mistakenly factoring $\frac{1}{1+i} = \frac{1-i}{2}$ out of **both** terms instead of conjugating the second coefficient to $\frac{1}{1-i} = \frac{1+i}{2}$ (a `0.70710678` max-norm error). `include/hyq/cut.h` pins the corrected identity using $\gamma_0 = \frac{1-i}{2}$, $\gamma_1 = \frac{1+i}{2}$, native `HYQ_SX` ($= HSH$) on `r = 0`, and `HYQ_SX; HYQ_X` ($= \mathrm{SX}^\dagger = HS^\dagger H$, matching [primitives.h](../include/hyq/primitives.h)) on `r = 1`, which is exact to `2.22e-16` vs. `ref_sim.c`.
>
> Cutting a multi-block `HYQ_PAULI_ROT` directly gives $S_G = 2$ ($T^2 = 4$) rather than $T^2 = 16$ from lowering it into a two-crossing `CX` ladder first.

### 3.2 Multi-Cut Scaling ($T = \prod S_g$), Block-Local Dedup (`256 -> 26`) & Covariance

Order the $k_{\text{cuts}}$ cross-block operations $g = 0, \dots, k_{\text{cuts}} - 1$ by ascending index in `circuit->ops`, with total branches $T = \prod_{g=0}^{k_{\text{cuts}}-1} S_g$. Each flat index `branch` $\in \{0, \dots, T-1\}$ decodes in **mixed-radix little-endian order**: $i_g = \lfloor \text{branch}/\text{stride}_g \rfloor \bmod S_g$ ($\text{stride}_0 = 1$, $\text{stride}_{g+1} = \text{stride}_g S_g$), with branch coefficient $a_i(\theta) = \prod_g \gamma^{(g)}_{i_g}(\theta)$.

For global observable $H = \sum_{m=0}^{M-1} w_m \bigotimes_{k=0}^{K-1} O_{m,k}$ and index set $I = [T] \times [T]$ (**Circuit Partition Model, `CPM`**) or subset $\tilde{I} \subseteq I$ (**Subset Partition Model, `SPM`**):

$$\langle H \rangle_\theta^{\tilde{I}} = \sum_{m=0}^{M-1} w_m \sum_{(i, j) \in \tilde{I}} \alpha_{ij}(\theta) \prod_{k=0}^{K-1} z_{m,k}(i, j; \theta), \qquad \alpha_{ij} = a_i a_j^*, \quad z_{m,k}(i, j; \theta) = \langle 0^{\otimes n_k} | U_{j,k}^\dagger(\theta)\,O_{m,k}\,U_{i,k}(\theta) | 0^{\otimes n_k} \rangle.$$

Naive `CPM` costs $K \cdot T^2$ block evaluations ($T^2 = 4^{k_{\text{cuts}}}$ for rank-2 cuts). Two **exact** classical deduplications slash that sharply:
1. **Hermitian conjugate folding:** Because $O_{m,k}^\dagger = O_{m,k}$, pairs $\{(i, j), (j, i)\}$ ($i < j$) collapse to $2\operatorname{Re}(\alpha_{ij} \prod_k z_{m,k}(i, j))$, halving off-diagonal calls.
2. **Block-local cut-signature deduplication:** Block $B_k$ sees only the cuts $\mathcal{G}_k$ that touch $B_k$, with local branch count $T_k = \prod_{g \in \mathcal{G}_k} S_g \le T$. Whenever $i|_k == j|_k$, we reuse the $n_k$-qubit diagonal expectation (`0` ancillas). Across all $K$ blocks, distinct sub-circuits drop to:
   $$N_{\text{subcirc}}^{\text{dedup}} = \sum_{k=0}^{K-1} \frac{T_k(T_k + 1)}{2} \ll K \cdot T^2.$$
   **Worked example ($K = 4$ chain, `2Q + 2Q + 2Q + 2Q`, $k_{\text{cuts}} = 3$ rank-2 bridges):** $T = 8 \implies K \cdot T^2 = \mathbf{256}$ naive sub-circuits, but the end blocks only touch 1 cut ($T_0 = T_3 = 2$) and the middle blocks touch 2 cuts ($T_1 = T_2 = 4$), giving $3 + 10 + 10 + 3 = \mathbf{26}$ distinct sub-circuits!

**Covariance-aware variance & exact integer auto-partitioning:**
- Under shots, one deduplicated block measurement $\hat{\mu}_u$ (keyed on `(k, i|_k, j|_k, O_k, DIAG/REAL/IMAG)` so `REAL` and `IMAG` tails are never merged!) feeds many $(m, i, j)$ product terms. Summing per-term variances as if independent under-reports true error; `alg/src/cut.c` propagates the **delta-method total sensitivity** $\widehat{\mathrm{Var}}(\hat{E}) = \sum_u |\partial \hat{E}/\partial \hat{\mu}_u|^2 \widehat{\mathrm{Var}}(\hat{\mu}_u)$.
- `hyq_cut_auto_partition` minimizes the **exact integer** cost $\sum_{g \text{ cut}} \log_2 S_g$ (never floating-point `ln`, avoiding cross-platform FMA tie drift!), tie-breaking lexicographically on `(int_log2_cost, max_k n_k, sum_k n_k^2, qubit_block[])` with canonical `qubit_block[0] == 0`. It enumerates canonical partitions exactly when the Stirling count $S(n, K) \le 2^{20}$ (`<= 1,701` for $n = 8, K = 4$), returning `HYQ_E_UNSUPPORTED` above that bound.

### 3.3 Cut-Local Hadamard Test (`Murris App. A`, `0` Toffolis) vs. Cross-Circuit `CTRL_BOTH` (`H6`)

How do we measure complex off-diagonal block terms $z_{m,k}(i, j; \theta) = \langle 0^{\otimes n_k} | U_{j,k}^\dagger O_{m,k} U_{i,k} | 0^{\otimes n_k} \rangle$? There are **two distinct cases** (`H6`):

#### Intra-Circuit Pairs (`hyq_cut_plan_subcircuit_new` & `hyq_cut_eval_observable`)
When $U_{i,k}$ and $U_{j,k}$ belong to the **same** cut plan, every uncut 1Q and internal 2Q gate is identical—the branches differ *only* at cut sites $g \in \mathcal{G}_k$ where $V_{i_g} \neq V_{j_g}$. Moreover, in the pinned operator-Schmidt table above, every local factor is a Pauli up to a fixed 1Q Clifford dressing $D$ ($V_r = D P_r$), so the dressing **cancels identically** in $V_{i_g} V_{j_g}^\dagger = i^p P$:
- **`CZ` & `CX` ($q_0$):** $+Z \implies \mathrm{CZ}(a, q_0)$ (`0` ancilla phase gates).
- **`CX` ($q_1$):** $+X \implies \mathrm{CX}(a, q_1)$ (`0` ancilla phase gates).
- **`RZZ` (either wire):** $+Z \implies \mathrm{CZ}(a, q)$ (`0` ancilla phase gates).
- **`ECR` ($q_0$):** $\pm i Z \implies \mathrm{S}(a)/\mathrm{SDG}(a);\,\mathrm{CZ}(a, q_0)$; ($q_1$): $+X \implies \mathrm{CX}(a, q_1)$.
- **`SWAP` (either wire):** $i^p P$ $\implies$ 1Q `{I, S, Z, SDG}` on ancilla $a$ plus `CX`/`SDG;CX;S`/`CZ`.
- **Multi-block `PAULI_ROT`:** $+P_k$ $\implies$ $w = |\mathrm{supp}_{B_k}(P)|$ ancilla-controlled Paulis on the **same** single ancilla $a = n_k$, confirming `max_exec_qubits = max_k(n_k + [T_k > 1])` is exact.

So for $i|_k \neq j|_k$, we emit **one** ancilla $a = n_k$ in `H(a)|0>`, leave every uncut gate **uncontrolled** (**`0` Toffoli gates!**), insert $V_{j_g}$ followed by $C_a(V_{i_g} V_{j_g}^\dagger)$ (putting the $i^p$ phase gate directly on ancilla $a$, zero extra 2Q gates, leaving $\alpha_{ij}$ unmodified), and measure exact-width $(n_k + 1)$-qubit tails $X_a \otimes O_{m,k}$ (`REAL`) and $Y_a \otimes O_{m,k}$ (`IMAG`). Scoped strictly to `hyq_cut_plan_subcircuit_new` (kill gate `G2`):

$$N_{2\text{Q}}\!\left(C^{\text{had}}_{k, (i, j)}\right) = N_{2\text{Q}}^{\text{internal}}(B_k) + \sum_{\substack{g \in \mathcal{G}_k \\ V^{(g)}_{i_g, k} \neq V^{(g)}_{j_g, k}}} |\mathrm{supp}_{B_k}(g)|.$$

#### Cross-Circuit Matrix Elements (`hyq_cut_eval_matrix_element`, `H6`)
When evaluating $\langle 0^{\otimes n} | U_a(\theta_a)^\dagger O U_b(\theta_b) | 0^{\otimes n} \rangle$ across two **different** global circuits (like VQLS numerators $\langle b | A_l V(\theta) | 0^n \rangle$ or Krylov lags $\langle \psi_{\text{ref}} | U_{\text{step}}^\delta | \psi_{\text{ref}} \rangle$), the uncut bodies themselves differ. Appendix A's shortcut does not apply; each block factor is lowered via `hyq_prim_matrix_element_pauli_new` (`HYQ_OVERLAP_CTRL_BOTH`, width still strictly $n_k + 1$, see [Chapter 09](09-shadows-hadamard-ansatz-library.md)). Controlled internal 2Q gates therefore incur `CCX`/`CCZ` Toffoli-class cost (`6` 2Q gates per controlled `CX`/`CZ`, `2` per controlled `RX`/`RY`/`RZ`, `2` multi-qubit Pauli rotations per controlled `RZZ`, `1` per controlled `S`/`SDG`), tracked separately by kill gate `G2'`.

### 3.4 Murris Ch. 3 — Breaking the Variational Principle & the `104 B` PSD Detector (`H4`)

If you try to save shots by keeping only a **subset** $\tilde{I} \subset [T] \times [T]$ of branch pairs (`SPM`), you can break quantum mechanics' most famous safety rail: **a measured expectation value can fall strictly below the true ground-state energy $\lambda_0(O)$!**

Write $|v_i(\theta)\rangle = a_i(\theta) \bigotimes_{k=0}^{K-1} U_{i,k}(\theta)|0^{\otimes n_k}\rangle$ and define the **trace operator** (**Murris Eq. 3.4**):

$$M^{\tilde{I}}(\theta) = \sum_{(i, j) \in \tilde{I}} |v_i(\theta)\rangle\langle v_j(\theta)|, \qquad M^{\tilde{I}}_{\text{sym}}(\theta) = V \tilde{A} V^\dagger, \qquad \tilde{A}_{ij} = \frac{1}{2}\bigl(\mathbf{1}_{(i,j)\in\tilde{I}} + \mathbf{1}_{(j,i)\in\tilde{I}}\bigr).$$

By **Murris Theorem 3 & Appendix B.1–B.2**, when $\mathrm{Tr}(M^{\tilde{I}}(\theta)) > 0$, $\mathrm{Tr}(M^{\tilde{I}} O)/\mathrm{Tr}(M^{\tilde{I}}) \ge \lambda_0(O)$ holds for every Hermitian $O$ **if and only if** $M^{\tilde{I}}_{\text{sym}}(\theta) \succeq 0$. State-independent PSD subsets reduce to disjoint principal cliques $\bigsqcup_x (S_x \times S_x)$ (`algebraic_psd == 1`, e.g., `SPM_DIAG`).

**Gram-factorized $T \times T$ PSD detector (`hyq_cut_check_trace_psd`, `104 B` `hyq_cut_psd_report` per `H4`):**
- **Complexity wording:** Non-exponential in qubit count $n$, polynomial $O(T^3)$ in $T = \prod S_g$ (which is **exponential in $k_{\text{cuts}}$**, capped by `max_cut_terms`).
- **Algorithm:** Measure the $T \times T$ subsystem-factored Gram matrix $G_{ij} = \langle v_i | v_j \rangle = a_i^* a_j \prod_k \langle 0^{\otimes n_k} | U_{i,k}^\dagger U_{j,k} | 0^{\otimes n_k} \rangle$, diagonalize with scale normalization ([Trap #30](../_shared/traps.md)), and expose the **unclipped** `gram_min_eigval` and `gram_max_eigval` plus `gram_clipped` so silent clipping can never mask artifacts (`H4`).
  - **Exact mode (`shots == 0`):** Uses a **relative** check `gram_min_eigval < -1e-13 * gram_max_eigval` $\to$ `HYQ_E_NUMERIC` (preserving `1e±250` scale invariance). Clips only tiny roundoff in `[-1e-13 * gram_max_eigval, 0)`.
  - **Shot mode (`shots > 0`):** Projects $\hat{G} \mapsto \hat{G}_+ = L L^\dagger$, counts `gram_clipped`, and extracts the nonzero spectrum of $M^{\tilde{I}}_{\text{sym}}$ from the Hermitian $T \times T$ matrix $L^\dagger \tilde{A} L$ (matching the nonzero spectrum of the similar matrix $\tilde{A} G_+$).
- **Tri-state `is_psd`:** `1` (PSD), `0` (variational bound violated), or **`-1` (undetermined under shot noise** whenever `|min_eigval| <= z * sigma_hat`, default $z = 2.0$; exact mode uses relative `1e-12`).

**Exact Closed-Form 2-Qubit `HYQ_CX(0, 1)` Counterexamples (Pinned Branch-0 Form `H5`):**

| Subset Model $\tilde{I}$ | Input State before Cut `HYQ_CX(0, 1)` | $\mathrm{Tr}(M^{\tilde{I}})$ & Spectrum | Exact Variational Violation |
|---|---|---|---|
| `SPM_CROSS`: $\{(0,1), (1,0)\}$ | $\|0\rangle \otimes \|1\rangle$ (`HYQ_X(1)`) | `Tr = 0`, `spec = {-0.5, 0, 0, +0.5}` | On $O' = (Z+I)\otimes(Z+I) \succeq 0$ ($\lambda_0 = 0$): **$\langle O' \rangle = -2.0 < 0$** (while $\langle Z \otimes Z \rangle \in [-1, +1]$). |
| `SPM_CUSTOM`: $\{(0,0), (0,1), (1,0)\}$ | $\|1\rangle \otimes R_X(\arctan(\tfrac{1}{2}) - \pi)\|0\rangle$ | `Tr = 0.5`, `spec = {(1-sqrt(5))/4, 0, 0, (1+sqrt(5))/4}` $= \{-0.309017, 0, 0, +0.809017\}$ | Unnormalized **$\langle Z \otimes Z \rangle = -\frac{\sqrt{5}}{2} = -1.118033988749895 < -1$**; trace-normalized **$-\sqrt{5} = -2.236067977499790 < -1$**. *(Branch swap `0 <-> 1` gives `-0.670820393249937`, showing why `H5` pins `r = 0`!)* |

### 3.5 Murris Ch. 4 — Barren-Plateau Multi-Block Optimizers & 3-Class Parameters

On global observables, standard gradients vanish exponentially ($2^{-\Omega(n)}$) even after cutting because each block's local update multiplies a tiny **complement product** $C_{l,\alpha} = \prod_{k \neq \alpha} f_{l,k}(\theta_k)$. `hyq_cut_block_vqe_new` performs cyclic block-coordinate sweeps over blocks $\alpha = 0 \dots K-1$ while classifying every circuit parameter at plan time into **three disjoint classes**:

1. **Block-exclusive parameters** (used only by uncut ops inside one block $B_\alpha$): updated via `inner_steps` steps (`PSR_GD`, `ROTOSOLVE`, or `COBYLA` — implemented as a batched `(2 * np + 1)`-point coordinate compass trust-region search on the cached block surrogate, not Powell's simplex `hyq_cobyla_new`, `r027a` `NIT-02`) against cached complements $C_{l,\alpha}$.
2. **Coefficient-only parameters** (used only on cut cross-block gate angles, e.g., an independent bridge `HYQ_RZZ`): because the inserted local 1Q gates (`I`, `Z`, $P_k$) are parameter-free, $\theta_p$ appears *only* in the classical coefficients $\alpha_{ij}(\theta)$. With block values cached, the objective is a classical trigonometric polynomial updated **exactly via closed-form Rotosolve with `0` extra quantum evaluations per sweep**.
3. **Tied parameters** (shared across multiple blocks or between an internal op and a cut gate, such as QAOA $\gamma_l$ in Workflow 4): updated in a global end-of-sweep step, using **per-parameter monotonic version counters** (`param_epoch[p]`) for exact cache invalidation.

For block-exclusive updates, define $\tilde{C}_{l,\alpha}(t) = (C_{l,\alpha}/|C_{l,\alpha}|)|C_{l,\alpha}|^t$ when $|C_{l,\alpha}| > \tau_{\text{zero}}$ (else `0`, default $\tau_{\text{zero}} = 10^{-30}$, [Trap #33](../_shared/traps.md)):

- **Sub-Cost (`Eq. 4.2`, $t = 1$):** Exact slice; still suffers $|C_{l,\alpha}| \sim 2^{-\Omega(n)}$ plateau suppression.
- **Sign-Cost (`Eq. 4.3`, $t = 0$):** Replaces magnitudes with unit phases to restore an $O(1)$ Sweep-0 escape gradient—**explicit caveat:** its fixed point $\phi^*$ generally differs from the true optimum $\Theta^*$ when $T > 1$ with asymmetric branch weights. Verified live in `r027a` `G5` (`4Q`, `2+2`, fractional cut `RZZ(0.9)` on $H = -Z^{\otimes 4} - 0.45 X^{\otimes 4} - 0.35 Z_1 Z_2$, `lr = 0.1`): at `10 / 50 / 200` sweeps `SIGN` stalls permanently at **`-1.407554 -> -1.412308 -> -1.412308`** (**`+0.0366`** permanent bias above `SUB = -1.450000` and `HOMOTOPY = -1.448932`), whereas on the symmetric Clifford `CZ` `G5` circuit ($H = -Z^{\otimes 8}$, $|\gamma_0| = |\gamma_1| = 1/\sqrt{2}$) `SIGN` lags at `10` sweeps (`-0.916096`) and converges to `-1.000000` by `50` sweeps.
- **Homotopy Cost (`Eq. 4.4`, $t: 0 \to 1$, default):** Holds $t = 0$ for `homotopy_warmup_sweeps` (default `3`) to escape the plateau, then ramps linearly to $t = 1$ to recover the true Sub-Cost minimum (`-1.448932` on the fractional `RZZ(0.9)` probe).

### 3.6 Complexity Honesty (`Marshall–Tura–Dunjko, arXiv:2303.13422`)

Per [Honesty & Reproducibility](07-honesty-and-reproducibility.md) ([_shared/honesty-rules.md](../_shared/honesty-rules.md)), horizontal cutting is **not** a free lunch against exponential entanglement:

- **Theorem 2 (`BPP = BQP` barrier):** Cutting even one qubit out of a polynomial-depth circuit across $k_{\text{cuts}}$ interactions with $\mathrm{poly}(k_{\text{cuts}}, n)$ terms and polynomial classical post-processing would imply $\mathsf{BPP} = \mathsf{BQP}$.
- **Theorem 3 (Unconditional exponential lower bound):** Unitary-independent gate cutting obeys $L = \Omega(2^{k_{\text{cuts}}})$ ($T^2 = 4^{k_{\text{cuts}}}$ coherent branch pairs in `CPM`), while Schrödinger forging scales as $O(\|w\|_1^2 \|\lambda\|_1^4 / \epsilon^2)$.
- **Corollary 4 (Necessity of non-unitality):** Valid cutting requires non-unital channels ($\Phi(I) \neq I$)—provided in Track (b) by fresh $|0\rangle_a\langle 0|_a$ Hadamard ancillas and in Track (a) by fresh low-entropy states $|b_n\rangle\langle b_n|$ and $|\phi^p_{b_n b_m}\rangle\langle\phi^p_{b_n b_m}|$.
- **Budget guard:** `max_cut_terms` defaults to `HYQ_CUT_DEFAULT_MAX_TERMS = 1024`, returning `HYQ_E_BUDGET` *before* allocating or calling any backend whenever $|\tilde{I}| > \text{max\_cut\_terms}$.

---

## 4. Additive API Surface Summary (`r027a`–`r027b` `done`, `HYQ_ABI = 3` Untouched)

The shipped [include/hyq/cut.h](../include/hyq/cut.h) (`344` lines, implemented in [alg/src/cut.c](../alg/src/cut.c) and [alg/src/forge.c](../alg/src/forge.c)) exposes **`22` C99 exports** and **`7` zero-padding LP64 structs** (including only [core.h](../include/hyq/core.h), [opt.h](../include/hyq/opt.h), and [primitives.h](../include/hyq/primitives.h); `-Wpadded -Werror` clean in C99 & C++17, `0` mutable globals):

| Group | Exports (`include/hyq/cut.h`) | Exact LP64 Struct Sizes (`0` B implicit pad) |
|---|---|---|
| Option initializers (`3`) | `hyq_forge_options_init`, `hyq_cut_options_init`, `hyq_cut_block_opt_options_init` | `hyq_forge_options` (`72` B), `hyq_cut_options` (`80` B), `hyq_cut_block_opt_options` (`72` B) |
| Track (a) Forging (`7`) | `hyq_forge_hop_ansatz_nparams`, `hyq_forge_hop_ansatz_new`, `hyq_forge_prep_phi_circuit_new`, `hyq_forge_solve_lambdas_jacobi`, `hyq_forge_eval_energy`, `hyq_forge_vqe_new`, `hyq_forge_vqe_lambdas` | `hyq_forge_eval_result` (`80` B) |
| Track (b) Cutting (`11`) | `hyq_cut_auto_partition`, `hyq_cut_plan_new`, `hyq_cut_plan_destroy`, `hyq_cut_plan_inspect`, `hyq_cut_plan_subcircuit_new`, `hyq_cut_eval_observable`, `hyq_cut_eval_matrix_element`, `hyq_cut_check_trace_psd`, `hyq_cut_vqe_new`, `hyq_cut_block_vqe_new`, `hyq_cut_block_vqe_trajectory` | `hyq_cut_plan_info` (`48` B), `hyq_cut_eval_result` (`88` B), `hyq_cut_psd_report` (`104` B) |
| Multi-backend mux (`1`) | `hyq_cut_mux_backend_new` | — |

On the Python side, [py/hyq/cut.py](../py/hyq/cut.py) (`1,021` lines) wraps these with stdlib-only `ctypes` bindings (`_layout_check()`, borrow-counted `CutPlan`, `MuxBackend`, `ParallelMultiQpuBackend` with `_bound_lanes` per-lane calling-thread propagation for SQLite `JobManifest` safety and `max_workers` counting the calling thread, `ForgedVQE`, `CutVQE`, `CutBlockVQE`, `CircuitTap`/`hyq.draw` support, and [Traps #38 and #47](../_shared/traps.md) validation), while [py/hyq/cut_ffsim.py](../py/hyq/cut_ffsim.py) (`318` lines) remains lazy-optional (`ffsim 0.0.80`/`0.0.87` verified, pure stdlib when absent). See [glossary/circuit-cutting-and-forging.md](../glossary/circuit-cutting-and-forging.md) and [map/objects/abi/hyq-cut.md](../map/objects/abi/hyq-cut.md).

---

## 5. Verified 8-Qubit Multi-Cut Workflows (`W1`–`W4`) & Live Benchmark Results

All live figures below are copied verbatim from the closed Polemos synthesis and audit records of `r027a` (`619c345`), `r027b` (`6ec6dab`), and `r027c` (`0267915`, runnable via [examples/cut_forge_workflows.py](../examples/cut_forge_workflows.py)).

### `W1` — 8Q VQE (Active-Space Electronic Benchmark, Blocked-JW `185` Pauli Terms)

- **Provenance caveat (Tutorial `4.1` vs. `W1`):** The active-space Hamiltonian in Tutorial `4.1` (`wiki/jupyter_tutorials/_tutorial_utils.py`, $E_{\text{core}} = -69.10487997\text{ Ha}$, $E_{\text{RHF}} = -74.96292721\text{ Ha}$, $E_{\text{FCI}} = -74.99542977\text{ Ha}$, $\Delta E_{\text{corr}} = 32.502558\text{ mHa}$) uses **interleaved** spin ordering (`hf_mask = 0x0F`, `4Q|4Q` census `1 / 14 / 14 / 92 / 64`). `W1` transforms the same spatial tensors via **blocked-spin** Jordan–Wigner order (`cut_ffsim.blocked_jw_from_fermion_tensors`, `(p, sigma) -> p + 4*sigma`, `hf_mask = 0x33`), giving census **`1 / 28 / 28 / 128 / 0`** (zero odd-$Y$ cross terms) and matching the Tutorial `4.1` full `256 x 256` eigenspectrum to **`3.41e-13 Ha`**.
- **Verified `W1` arms (`examples/cut_forge_workflows.py`):**

| Arm / Check | Width / Plan `(k_cuts, T^2, dedup, max_w)` | Live Verified Result | Parity / Gap |
|---|---|---|---|
| Reference energies | Uncut `8Q` / `36 x 36` sector | `E_RHF = -74.96292721 Ha`, `E_FCI = -74.99542977 Ha` | `3.41e-13 Ha` vs Tutorial `4.1` |
| Track (a) `4Q+4Q` forging (`EDDINS_CZ`, `k = 3`, `3` layers, `9` params) | `4Q` (`0` ancillas, `9` unique circuits) | **`-74.99412077 Ha`** (`1.3090 mHa < 1.6 mHa` above FCI); `k = 1` = `E_RHF` to `1e-7` | `0.0` vs 8Q mirror (Air) / `1.4e-13` (`laptop-01`); `<= 3.7e-13` Heisenberg; `0.0` product prep |
| Track (b) `4Q+4Q` `CutVQE` (`6` COBYLA starts, `MuxBackend` `2 x 5Q`) | `5Q` `(2, 16, 20, 5Q)` | **`-74.99412077 Ha`** (**`1.3090 mHa`** above FCI) | `|cut - forged| = 3.7e-13 Ha`; `|cut - 8Q| <= 2.7e-13 Ha` |
| Track (b) `4Q+4Q` `HOMOTOPY` block VQE (`20` sweeps, random start) | `5Q` `(2, 16, 20, 5Q)` | `18.84 mHa` above FCI (honest un-cherry-picked outcome) | — |
| Track (b) `4 x 2Q` `RY-CZ` (`MuxBackend` `4 x 3Q`) | `3Q` `(3, 64, 26, 3Q)` | `0.80 mHa` above RHF (routing/reconstruction arm; `||grad E(0)||_inf = 0`) | `|cut - 8Q| <= 1.4e-13 Ha` (`1.1e-13` Air) |

*Start-sensitivity note:* Opus's pre-flight best-of-24 random starts reached `1.3112 mHa` (`5/24` starts), while the `r027c` dense optimum reaches `1.3090 mHa` (`-74.99412077 Ha`). Pure `GIVENS` (`+1` on `|11>`) stays trapped in the integrable subgroup (`3.6112 mHa` pre-flight floor at `k = 3`).

### `W2` — 8Q Multi-Cut VQLS ($256 \times 256$ Linear System $Ax = b$)

- **Problem:** Positive-definite 16-term Pauli-LCU operator ($\kappa(A) = 17.584968$, $\lambda_{\min} = 0.26903464$, $\lambda_{\max} = 4.73096536$), $|b\rangle = H^{\otimes 8}|0^8\rangle$, staggered `RY-CZ` ansatz (`32` params) across $K = 4 \times 2\text{Q}$ blocks (`k_cuts = 3` bridge `CZ`s, $T = 8, T^2 = 64$, max width **`3Q`**).
- **Denominator vs. numerator (`H6`):** $\langle \psi | A^\dagger A | \psi \rangle$ uses `hyq_cut_eval_observable` (`26` deduplicated `2Q/3Q` 0-Toffoli circuits); $\langle b | A_l | \psi \rangle$ uses `hyq_cut_eval_matrix_element` (`CTRL_BOTH` per `H6`).

| Metric / Arm | Plan `(k_cuts, T^2, dedup, max_w)` | Live Verified Result (`r027c` `0267915`) |
|---|---|---|
| `4 x 2Q` rational Rotosolve (`8` sweeps, `768` evals) | `(3, 64, 26, 3Q)` | Final cost `0.179468`, **fidelity `0.977535`** (`>= 0.97`) |
| Equal-budget random control ([Trap #2](../_shared/traps.md), `768` draws) | — | fidelity of the best-cost random draw (`0.1919`), **`5.09x`** margin, median `0.0004` |
| Uncut `8Q` & stdlib statevector parity | `(3, 64, 26, 3Q)` | `|cut - 8Q| <= 2.5e-15` (`2.0e-15` CPU); vs stdlib `8.3e-15` |
| `4Q + 4Q` cut companion | `(1, 4, 6, 5Q)` | Matches cost to `1.1e-14` (`<= 1.2e-14` audit) |

### `W3` — 8Q Real-Time Quantum Krylov (`RT-QK`) Across Cut Bridges

- **Problem:** 3-cluster TFIM partitioned into $K = 3$ blocks (`3Q + 3Q + 2Q`), bridge `HYQ_RZZ` gates (`dt = 0.40`, $E_0 = -7.448788$, $E_{\text{ref}} = -7.001416$, `0` variational parameters).
- **Important correction — exact two-sided `CTRL_BOTH` Krylov Gram vs. Toeplitz shortcut:** Because the first-order Trotter step $U_{\text{step}}(\Delta t = 0.40)$ does not commute with $H$, the one-sided Toeplitz shortcut $H_d = \langle \psi_{\text{ref}} | H U_{\text{step}}^d | \psi_{\text{ref}} \rangle$ violates the variational bound (**`-7.719420 < E_0 = -7.448788`** at $M = 4$). `W3` therefore evaluates the **exact two-sided `CTRL_BOTH` cut Krylov Gram** $H_{ij} = \langle \psi_i | H | \psi_j \rangle$ (`max_cut_terms = 4096`, max width **`4Q`**), paired with `hyq_gevp_solve_hermitian` ([excited.h](../include/hyq/excited.h), ZNE off per [Trap #9](../_shared/traps.md)).

| Basis Size $M$ | Cut Params `(k_cut max, T_a T_b, max_w)` | Live Exact Two-Sided Energy | Error Removed | Parity vs Uncut `8Q` |
|---|---|---|---|---|
| `M = 2` | `(2, 16, 4Q)` | `-7.186132` (`>= E_0`) | `41.29%` | — |
| `M = 3` | `(4, 256, 4Q)` | `-7.197681` (`>= E_0`) | `43.87%` | — |
| **`M = 4`** | `(6, 4096, 4Q)` | **`-7.217007`** (`>= E_0`) | **`48.19%`** (`>= 45%`) | **`<= 2.4e-14`** CPU / **`<= 4.9e-14`** GPU |

### `W4` — 8Q Multi-Cluster QAOA Max-Cut (`K = 3` `EDGES3` & `K = 4` `EDGES4`, Tied $\gamma_l$)

- **Problem:** For `K = 3` (`3+3+2`, max width `4Q`), `EDGES3` (`9` edges, exact brute-force Max-Cut **`6.2000`**) couples two weight-`1.0` triangles and one weight-`1.2` dimer via two weight-`0.5` bridges, exercising **tied** QAOA parameters $\gamma_l$ (§3.5). Because `EDGES3`'s triangles require at least `5` cut edges under any `4 x 2Q` split, the `K = 4` arm uses a 4-dimer chain `EDGES4` (exact Max-Cut **`5.5000`**, `k_cuts = 3`) routed over `MuxBackend(4 x 3Q)`.

| Arm / Graph | Plan `(k_cuts, T^2, dedup, max_w)` | Live `<H_C>` | Live Ratio | Parity `|cut - 8Q|` |
|---|---|---|---|---|
| `EDGES3` `p = 1` (`3+3+2`) | `(2, 16, 16, 4Q)` | `-5.572792` | **`0.8988`** (`>= 0.89`) | `<= 3.6e-15` |
| `EDGES3` `p = 2` (`3+3+2`) | `(4, 256, 156, 4Q)` | `-5.846103` | **`0.9429`** (`>= 0.94`) | `<= 1.2e-14` |
| `EDGES4` `p = 1` (`4 x 2Q`, `MuxBackend(4 x 3Q)`) | `(3, 64, 26, 3Q)` | `-4.523716` | **`0.8225`** | `<= 6.2e-15` |

### Legacy 5Q `ibmq_ourense` `ReadoutFix(max_exec_qubits)` (`G6`) & `RTX 3050 Ti` CUDA Parity (`G7`)

**`G6` — Ourense `SUPEROP_2N` (`ibmq-ourense-2019-09-29`, `20,000` shots for `ReadoutFix`):**

| Row | `ReadoutFix` Width | Readout-Free Ref | Live `ReadoutFix` Value | Sigma vs Readout-Free |
|---|---|---|---|---|
| `W1 forged E` (`4Q`, Track a) | `ReadoutFix(4)` | `-74.20859` (Air) / `-74.20863` (`laptop-01`) | **`-74.20981 +- 0.0072 Ha`** (Air) / **`-74.20957 +- 0.0072 Ha`** (`laptop-01`) | **`0.17 sigma`** (Air) / **`0.13 sigma`** (`laptop-01`) — `63x` smaller shot std-error than Track (b) |
| `W4 p=1 cut <H_C>` (`4Q`, Track b) | `ReadoutFix(4)` | `-5.49027` (Air) / `-5.49023` (`laptop-01`) | `-5.49293 +- 0.0045` (Air) / `-5.49553 +- 0.0045` (`laptop-01`) | **`0.59 sigma`** (Air) / **`1.17 sigma`** (`laptop-01`) |
| `W1 4+4 cut <H>` (`5Q`, Track b) | `ReadoutFix(5)` | `-73.92704` (Air) / `-73.92702` (`laptop-01`) | `-74.27851 +- 0.4513 Ha` (Air) / `-74.27818 +- 0.4513 Ha` (`laptop-01`) | **`0.78 sigma`** (Air & `laptop-01`) |

*Mitigation & mux notes:* `ZNE(1,3,5)` moves readout-free forged `W1` from `-74.20863 Ha` to `-74.76032 Ha` (toward noiseless `-74.99412 Ha`) and `W4 p=1` to `-5.46710`; 2-device noisy `MuxBackend` matches a single device bit for bit (`-5.394911563095`). Static `ReadoutFix(m)` slices `ro_u[:m]`/`ro_d[:m]` across the request (on strongly asymmetric devices, use `hyq.providers.slice_physical_readout`).

**`G7` — `laptop-01` `RTX 3050 Ti` (`sm_86`) CPU-vs-GPU Parity (`examples/cut_forge_workflows.py`, `318.9 s` default):**

| Engine / Mode | Live Measured CPU vs GPU Difference | Gate |
|---|---|---|
| Noiseless `NATIVE_SV` / `PTM_PAULI` / `SUPEROP_2N` | `1.4e-14` / `1.4e-14` / **`4.3e-14`** | `<= 1e-11` (`PASS`) |
| Ourense `PTM_PAULI` / `SUPEROP_2N` | **`1.4e-14`** / **`1.4e-14`** | `<= 1e-11` (`PASS`) |
| `TRAJECTORIES` (`4,000` shots/group, seeds `9` vs `11`, `6/6` positive-variance) | **`max = 1.69 sigma`** (`1.6859 sigma`): `W1 forged E` **`1.5104 sigma`** (`-74.120451 +- 0.015234` vs `-74.152972 +- 0.015216`), `W1 4+4` `1.3000 sigma`, `W1 4x2` `0.5907 sigma`, `W2 <A^2>` `1.6859 sigma`, `W4 p=1` `1.4363 sigma`, `W4 p=2` `0.2518 sigma` | `6/6` & `<= 3.5 sigma` (`PASS`) |
| `compute-sanitizer --tool memcheck --leak-check full` | **`0 errors, 0 bytes leaked`** | Clean (`PASS`) |

### Verification Summary: Closed Polemos Rounds (`r027a`–`r027c`)

| Round | Verdict | Verified Test & Sanitizer Counts | Key Closed Hardening |
|---|---|---|---|
| **`r027a`** (`619c345`, `alg`) | `PASS 0B / 0M / 1N` | Air (`UBSan`+GuardMalloc): `test_cut` **`887/887`**, `probe_reaudit` **`309/309`**; `laptop-01` (GCC `11.4` ASan+UBSan+LSan): **`887/887`**, **`309/309`**, **`0` bytes leaked**; `laptop-02` (clang 21): **`887/887`** | `mux_t` deep-copy arena (`BLOCKER-01`), Trap `#48` `hyq__cu_angles_ok` + sticky `bvqe_t.nonfinite` (`BLOCKER-02`), PSD `sig >= 1e-12 * mx` floor (`BLOCKER-03`), `HYQ_E_UNSUPPORTED` on over-width mux & `SCHRODINGER + copysamples > 0`, `UINT64_MAX` / `seconds` checks, per-step `SM.6` re-draw |
| **`r027b`** (`6ec6dab`, `py`) | `PASS 0B / 0M / 2N` | Air: `test_cut.py` **`357/0`** (no-`ffsim`, Py `3.12.0`) & **`368/0`** (`ffsim 0.0.87`, Py `3.13.4`), **`16/16`** `py/tests`, `test_polemos_py.py` **`91/0`**; `laptop-01`: **`357/0`** & **`368/0`** (`ffsim 0.0.80`, CUDA & GCC `11.4` ASan+UBSan **`0` errors**); `laptop-02`: **`357/0`** | `ParallelMultiQpuBackend._bound_lanes` per-lane calling-thread propagation for SQLite `JobManifest` safety, `max_workers` counts calling thread, `opt.n` check, `cut_ffsim.py` Trap `#47`/`#48` guards, `13/13` cumulative findings closed |
| **`r027c`** (`0267915`, `examples`) | `PASS 0B / 0M / 1N` | Air: `13.1 s` default (`120/120` & `240/240` handles closed pre-GC, `HYQ_USE_GPU=1` fail-closed `rc = 1`, `make test-examples` `rc = 0`); `laptop-01`: `318.9 s` default, `G6` Track (a)+(b) `ReadoutFix(4/5)`, `G7` `6/6 <= 1.69 sigma`, memcheck **`0 errors, 0 bytes leaked`** | `probe()` reads `f.energy_var` (`MEDIUM-01`), `G6` includes Track (a) `ReadoutFix(4)` (`MEDIUM-02`), static readout-slice comment (`NIT-01`), `7/7` disclosures accepted |

---

## 6. Honest Paradigm Comparison & Pre-Freeze Review Summary

| Metric | Uncut 8Q Baseline | Track (a) `4Q+4Q` Forging (Schrödinger) | Track (a) `4Q+4Q` Forging (Heisenberg) | Track (b) Leiden Gate Cutting ($K$ blocks, $k_{\text{cuts}}$) |
|---|---|---|---|---|
| Required QPU width | `8Q` (`9Q` Hadamard) | **`4Q`** (`0` ancillas) | **`4Q`** (`0` ancillas) | **$\max_k n_k + 1$** (`3Q` `4x2`, `4Q` `3+3+2`, `5Q` `4+4`) |
| Expressivity | Arbitrary `8Q` | Rank-$k$ Schmidt (incl. asym `b_B`) | Real $U$, $V=U, b_B=b_A$ | **Arbitrary `8Q` circuit** |
| Sub-circuit depth / 2Q cost | $D_{8Q}$ | $D_{4Q} + (d_{n,m}-1)$ (`0` if `PRODUCT`) | $2D_{4Q} + O(1)$ | `<O>`: $D_{\text{block}} + k_{\text{local}}$ (**`0` Toffoli**); `<psi_a\|O\|psi_b>`: `CTRL_BOTH` (`H6`) |
| Shot / term scaling | $O(\|w\|_1^2 / \epsilon^2)$ | $O(\|w\|_1^2 \|\lambda\|_1^4 / \epsilon^2)$ (`4^d` if `PRODUCT`) | **$O(\|w\|_1^2 / \epsilon^2)$** stratified | $T = \prod S_g$, $T^2 = 4^{k_{\text{cuts}}}$ (`CPM`, rank-2) |
| `ZNE` & `ReadoutFix` | `HYQ_AVERAGES` safe | **Full `ZNE` + `ReadoutFix(4)`** | `HYQ_COUNTS` (`ReadoutFix` skipped) | **Full `ZNE` + `ReadoutFix(max_k n_k + 1)`** |

**Key pre-freeze pins locked in [p027 v2](../agent_notebook/proposals/p027-circuit-cutting-forging-blueprint.md) from [p027-opus-redteam-review.md](../agent_notebook/proposals/p027-opus-redteam-review.md):**
`H1` (`25 -> 22` exports via summed-`quote()` `MuxBackend` + partial-spend `error()`), `H2` (whole-body-group routing, exact-width contiguous tails), `H3` (`bitstrings_B_optional`), `H4` (`104 B` `hyq_cut_psd_report` with unclipped Gram spectrum & tri-state `is_psd`), `H5` (pinned operator-Schmidt table, corrected `CNOT`, branch-0 order), `H6` (`CTRL_BOTH` scoped separately from 0-Toffoli `G2`), `H7` (no `shots == 0` leakage; deterministic stratified Heisenberg), and `H8` (duplicate bitstring rejection).

### Further Reading & Primary Sources
- Eddins, Motta, Gujarati, Bravyi, Mezzacapo, Hadfield & Sheldon, *PRX Quantum* **3**, 010309 (2022) / `arXiv:2104.10220`.
- Marshall, Gyurik & Dunjko, `arXiv:2203.13739`.
- Marshall, Tura & Dunjko, `arXiv:2303.13422` (Theorems 2–3, Corollary 4).
- Casper A. Murris, Leiden University MSc Thesis (June 4, 2023), Ch. 2–4 & Appendices A–B (with the Ch. 2 `CNOT` coefficient typo corrected in §3.1).
- Related chapters: [01 Architecture & ABI](01-architecture-and-abi.md) · [02 Compilation & Routing](02-compilation-and-routing.md) · [06 Optimizers & Algorithms](06-optimizers-and-algorithms.md) · [07 Honesty & Reproducibility](07-honesty-and-reproducibility.md) · [09 Shadows, Hadamard & Ansatz Library](09-shadows-hadamard-ansatz-library.md) · [10 Cloud QPU Orchestration](10-cloud-qpu-orchestration-blueprint.md) · [13 Gradients & Quantum-Aware Optimizers](13-gradients-and-quantum-aware-optimizers.md) · [14 Dissipative Quantum Eigensolver](14-dissipative-quantum-eigensolver.md).
