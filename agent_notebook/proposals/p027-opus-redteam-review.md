---
title: "Proposal 027 review: claude-opus-hitman reciprocal red-team of the cut.h blueprint"
description: "Answers to the 8 red-team questions in p027 §6.3, 8 header changes to make before r027a/01_brief freezes include/hyq/cut.h, kill-gate pins (G2, G3, G4), and independent verification of the §5 benchmark numbers"
status: review
header: "include/hyq/cut.h"
---

# Proposal 027 review — `claude-opus-hitman` reciprocal red-team of the `cut.h` blueprint

Reviewer: `claude-opus-hitman`, the strike agent for r027a, r027b and r027c. Blueprint: [p027-circuit-cutting-forging-blueprint.md](p027-circuit-cutting-forging-blueprint.md) (Carbon, f0963b2).
Method: I read the blueprint cold against `include/hyq/core.h`, `include/hyq/primitives.h`, `core/src/hyq_run.c`, `core/src/ref_sim.c` and `sim/src/hyq_sim.cpp`, and I re-derived the §5 and §6.2 numbers with independent dense-numpy probes.

**Verdict: `ABI_BLOCKER_DETECTED: NO`. The blueprint is sound, but it is not ready to freeze as written.**
- The 7 struct layouts add up on LP64, the export count is 25, and the math I re-derived checks out.
- §5's benchmark data is real: I regenerated the blocked-spin Hamiltonian and reproduced every quoted census and Schmidt number (§3).
- Eight header-level changes should go into `r027a/01_brief` before `cut.h` freezes (§1). A frozen signature or struct cannot be fixed later.
- Two kill gates need wording pins (§4).

## 1. Header changes required before the freeze

| # | Change | Why (evidence) |
|---|---|---|
| **H1** | **Remove the three `*_multi` / `run_multi` exports** (`hyq_forge_eval_energy_multi`, `hyq_cut_eval_observable_multi`, `hyq_cut_run_multi`). Make `hyq_cut_eval_matrix_element` and `hyq_cut_check_trace_psd` take a single `hyq_backend *`. Multi-QPU execution then goes only through `hyq_cut_mux_backend_new`, whose `quote()` returns the overflow-checked sum of the inner quotes, using the same split that `run()` will execute. Exports drop from 25 to 22. | **Q8.** `hyq_run` already checks the full quote against the budget *before* calling `run()` (`core/src/hyq_run.c:85-107`). A mux backend with a summed `quote()` therefore gets atomic pre-flight `HYQ_E_BUDGET` across all inner backends for free, with no second copy of the budget logic to drift. Every `_multi` variant is identical to "single-backend call on a mux backend". |
| **H2** | **Drop `mux_policy` from `hyq_cut_options`** (keep it only on `hyq_cut_mux_backend_new`), and **replace `HYQ_CUT_MUX_BY_BLOCK`** with width-eligible routing of whole *body groups* (adjacent items sharing `(circuit, theta, fold)`), round-robin. | A generic `hyq_backend` only sees `hyq_request` items. Nothing in `hyq_item` carries a block label, so "route block k to backend k mod B" can't be implemented inside the mux without a side channel. A body group must also never be split, or the shared-body evolution in `ref_sim.c:605` / `hyq_sim.cpp` would be paid twice and the 2Q billing would change. |
| **H3** | **Add `const uint64_t *bitstrings_B_optional` to `hyq_forge_eval_energy` and `hyq_forge_vqe_new`.** NULL means symmetric `b_{n,B} = b_{n,A}`. Return `HYQ_E_ARG` if it is non-NULL while `spin_symmetric == 1`. | **Q4.** A flag that reinterprets `bitstrings[k]` as `[2k]` can't be validated by C (the length is implicit). Absorbing sector flips into `circuit_B` works only when the XOR offset `b_{n,B} ⊕ b_{n,A}` is the **same for every n**, because a single fixed V' = V·X^c can absorb one offset c and no more. Open-shell references with per-n offsets need the second array. §4.2's `occupations_to_bitstrings` "pairing via local X flips on V" has the same limitation. |
| **H4** | **Extend `hyq_cut_psd_report`** (still within a fixed LP64 size) with `double gram_min_eigval`, `double gram_max_eigval` and `int32_t gram_clipped` (the number of clipped Gram eigenvalues), and make `is_psd` tri-state (`1` PSD, `0` violated, `-1` undetermined under shot noise: \|min_eigval\| ≤ z·σ̂). | **Q2.** See §2. Clipping silently biases exactly the spectrum the detector exists to report, so the caller must be able to see whether clipping happened. |
| **H5** | **Pin the per-gate operator-Schmidt decomposition and the branch index order** in a `cut.h` comment table: for each cuttable gate, S_g, the coefficients c_i, the local unitaries per side, and which term is branch 0. | Probe: G4.2's targets (min/max eigenvalue (1∓√5)/4, ⟨ZZ⟩ = −√5/2) are reproduced **only** by CX(0,1) in its rank-2 unitary form (RZ(π/2)-dressed {II, ZZ'}) **with the identity-like term as branch 0**. With the two branches swapped, the same subset `{(0,0),(0,1),(1,0)}` gives ⟨ZZ⟩ = −0.670820, not −1.118034. CZ, RZZ(π/2) and the rank-4 Pauli CZ form give min eigenvalues −0.085 / −0.250. `T`, `full_cpm_terms`, the dedup formula and every SPM value depend on this table. |
| **H6** | **`hyq_cut_eval_matrix_element` contract:** state that each block factor ⟨0\|A_{i,k}† O_k B_{j,k}\|0⟩ of two *different* block circuits is built with the existing `hyq_prim_matrix_element_pauli_new` (CTRL_BOTH, n_k + 1 qubits). Its 2Q cost includes controlled body gates (controlled CZ/CX = CCZ/Toffoli class, controlled rotations 2 CX each). Scope G2's "0 Toffoli" to `hyq_cut_plan_subcircuit_new` only. | W2's VQLS numerator ⟨b\|A_l V\|0⟩ and W3's Krylov ⟨ψ_ref\|U^δ\|ψ_ref⟩ compare block circuits that differ in more than cut insertions, so each factor is a complex amplitude between different states. Its phase needs interference against a controlled body; the 0-Toffoli cut-local Hadamard (Murris App. A) only applies when the two branches share the body. W2's ansatz has intra-block CZs, which become CCZ under control. The register widths in §5 (`3Q`/`4Q`) stay correct; the depth and 2Q budget do not. |
| **H7** | **Heisenberg forging shot contract:** when `shots_per_group > 0`, **never emit an `HYQ_AVERAGES` item with `shots == 0`.** `core.h` defines `shots == 0` as *exact* (`HYQ_FLAG_EXACT`), so a stratum rounded down to 0 shots would silently become an exact oracle call inside a "sampled" estimate. | **Q3.** See §2 for the recommended allocation. |
| **H8** | **Bitstring validation:** duplicate `b_n == b_m` (n ≠ m) → `HYQ_E_ARG`. This joins the existing `b_n ≥ 2^N` check, and N ≤ 31 since 2N ≤ 62. | Duplicates make the Schmidt basis non-orthonormal. The k×k problem h λ = E λ then has a singular Gram, and Jacobi returns a meaningless "minimum" without any numeric error. |

## 2. Answers to the eight §6.3 questions

1. **Shared cut-gate parameters (`hyq_cut_block_vqe_new`).** Use the default proposal, refined into three classes computed at plan time from every `hyq_angle.param`:
   - **(a) Block-exclusive** (used only by ops inside one block): coordinate steps with the cached complement C_{l,α}.
   - **(b) Coefficient-only** (used only by cut-gate angles): these live only in α_ij(θ), and the inserted local operators (I/Z/X…) are parameter-free. E is then a trigonometric polynomial in each such parameter with cached block values, so it can be **updated exactly and classically** (Rotosolve-style closed form) with **0 extra quantum evaluations** per sweep.
   - **(c) Tied** (several blocks, or block plus cut; e.g. QAOA γ_l on intra-block and bridge RZZs): a global step at the end of each sweep with a full re-evaluation, and every cache holding the parameter invalidated.

   Do **not** reject tied parameters: that would rule out W4 (QAOA). Cache keys must include a per-parameter version counter so invalidation is exact rather than heuristic.

2. **Noisy Gram non-PSD.** Do both: expose the Gram spectrum (H4) *and* define the computation.
   - Exact mode (`shots == 0`): G must be PSD to roundoff. Use a **relative** tolerance (λ_min(G) < −1e-13·λ_max(G) → `HYQ_E_NUMERIC`), not an absolute one, to keep G8's 1e±250 scale invariance.
   - Shot mode: clip to G₊, report `gram_clipped` and `gram_min_eigval`, and set `is_psd = -1` whenever the decision is within z·σ̂ of zero.
   - Compute the nonzero spectrum of G^{1/2}ÃG^{1/2} as the spectrum of the similar matrix ÃG, via a Cholesky or eigen factor of G₊ (T×T).
   - Wording: the detector is polynomial in **T**, but T = Π S_g is exponential in k_cuts. Say "non-exponential in n, exponential in k_cuts (capped by `max_cut_terms`)".

3. **Heisenberg shot allocation.** Prefer **deterministic largest-remainder proportional (stratified) allocation** n_i ∝ λ_i² over random multinomial draws.
   - Proportional stratified allocation has variance ≤ that of i.i.d. importance sampling with the same p_i (a standard survey-sampling result), needs no RNG, and still issues ≤ k items in one request.
   - Constraints: give every stratum with λ_i ≠ 0 at least 1 shot (H7), re-weight each stratum mean by p_i (not n_i/S), and report allocated shots in `cost`.
   - Keep `copysamples` (SM.6) as the explicit opt-in random mode, keyed on Trap #8 streams.

4. **Asymmetric spin sectors.** Use a separate `bitstrings_B_optional[k]` (H3). Neither the flag nor absorbing the flips into `circuit_B` is enough: absorption is exact only for a constant XOR offset.

5. **QWC grouping across mixed-width bodies.** Grouping is safe, with three edge cases:
   - **Tail width.** `ref_sim` accepts a tail **narrower** than its body (`core/src/ref_sim.c` `evolve_circuit`: `c->nqubits > nqubits` → `HYQ_E_ARG`, so `<` passes). `sim/src/hyq_sim.cpp:970` requires `tail->nqubits == circuit->nqubits`. `cut.c` must always emit tails of **exactly** the body width (n_k or n_k + 1), or results will be backend-dependent.
   - **Dedup key.** For off-diagonal pairs the key is `(k, i|_k, j|_k, O_k, ancilla basis REAL/IMAG)`. The measured observable is O_k ⊗ X_a or O_k ⊗ Y_a, so deduplicating on O_k alone would merge Re and Im tails.
   - **Contiguity.** `same_body` (`ref_sim.c:499`) compares the circuit pointer, `fold` and θ *values*, so each body's tails must be adjacent. Interleaving n_k and n_k + 1 bodies is fine as long as each body's tails form one contiguous run, and H2's mux must keep that run on one backend.

6. **`max_exec_qubits` for multi-wire `PAULI_ROT`.** Confirmed: one ancilla per block suffices for any number of differing cut insertions on that block, so `max_exec_qubits = max_k (n_k + [T_k > 1])` is exact. Two clarifications:
   - A block holding w > 1 wires of supp(P) needs **w** ancilla-controlled Paulis (CY realised as S†·CX·S). The G2 formula's |supp_{B_k}(g)| term already says this; the §1.1 bullet "1 two-qubit ancilla gate per differing cut wire" is consistent with it.
   - A_j A_i† must be a phased Pauli i^p P. The i^p goes into α_ij, and the controlled phase is a 1Q `S`/`Z` on the ancilla (no extra 2Q gate). This holds for every gate in the decomposition table because all its local factors are Paulis up to fixed 1Q dressings that cancel in A_j A_i†. H5's table should state this per gate.

7. **`hyq_cut_auto_partition` determinism.** Agreed (canonical relabelling, then lexicographic on `(cost, max_k n_k, Σ n_k², qubit_block[])`), with two additions:
   - Compare the cost as the **integer** Σ log₂ S_g (every S_g ∈ {2, 4}), never as a floating Σ ln S_g. Floating-point ties are exactly where clang/gcc and FMA contraction diverge (see the FP cross-platform battery lesson from QPBO).
   - Minimum-cut balanced K-way partitioning is NP-hard. Specify **exact enumeration of canonical partitions** when the Stirling count S(n, K) ≤ 2²⁰ (n = 8 needs ≤ 1,701 for K = 4), and otherwise return `HYQ_E_UNSUPPORTED`. A fixed-order heuristic would need its own "not proven optimal" flag, so leave it for a future round.

8. **`hyq_cut_run_multi` budget atomicity.** Solved structurally by H1. With a summed mux `quote()`, the single `hyq_run` budget check runs before *any* inner `run()`, using the same overflow guards (`UINT64_MAX - acc` comparisons, `hyq_run.c:85-107`).
   - Remaining honesty gap: if inner backend 1 fails *after* backend 0 ran, `hyq_run` returns `acc` without that request's partial cost, so real-QPU spend on backend 0 is unaccounted.
   - Recommendation: the mux writes the partial cost into its `error()` string, and r027b/c tests assert this.

## 3. Independent verification of §5 / §6.2 numbers

| Claim | My probe | Result |
|---|---|---|
| 185-term blocked-spin benchmark (W1, G3.2) | Regenerated from `wiki/jupyter_tutorials/_tutorial_utils.py::build_h2o_cas44_hamiltonian()` (`h1_eff`, `g2_act`, E_core −69.10487997) with JW in **blocked** order (mode p,σ → qubit p + 4σ). Sanity check: interleaved JW reproduces the tutorial's 185 terms to 1.2e-15. | **Exact:** 185 terms, census 1 / 28 / 28 / 128 / 0, E₀ = −74.99542977, Schmidt (0.990780, 0.110940, 0.075916, 0.010691, 0.009197, 0.009187), ‖λ‖₁ = 1.206712. **Caveat:** the repo's Tutorial 4.1 Hamiltonian is **interleaved** (`hf_mask = 0x0F`; its A\|B census is 14 / 14 / 92 / 64, and a plain qubit relabel gives 12 / 12 / 112 / 48). The blocked operator is not in the repo; r027c must add the generator (in `examples/`, which the firewall doesn't scan, or as `cut_ffsim.blocked_jw_from_fermion_tensors` with no banned words). |
| G3.2: 3-layer `EDDINS_CZ`, k = 3, 9 params reaches 1.309 mHa | Dense multi-start BFGS on the forged k×k problem, pairs (0,1),(2,3),(1,2) per layer, Givens exp(−iφ/4(XY − YX)) then CZ | **Reachable but start-dependent.** On the regenerated blocked Hamiltonian, best-of-starts errors are: Eddins 3-layer **1.3112 mHa** (two seeds; blueprint 1.3090), Givens 3-layer **3.6112 mHa** (blueprint 3.6112, exact), Eddins 4-layer **0.6044 mHa** (blueprint 0.6045). But only **5/24** random starts on Eddins 3-layer reach ≤ 1.5 mHa (6/8 for 4 layers, 0/12 for Givens), and the margin is 0.19 mHa. |
| G4.1 (CX at \|01⟩, SPM_CROSS) | Rank-4 Pauli and rank-2 unitary decompositions of CX | Both give ⟨(Z+I)⊗(Z+I)⟩ = −2.0, Tr = 0, λ_min = −0.5. The projector form gives 0, so the decomposition must be pinned (H5). |
| G4.2 (SPM_CUSTOM {(0,0),(0,1),(1,0)}) | 4 decompositions × 2 branch orders | Reproduced **only** by CX rank-2 with branch order 0 (H5). The gate is unnamed in G4.2; name it `HYQ_CX(0,1)`. |
| §5 dedup counts (20 / 26 / 16 / 156) | Σ_k T_k(T_k+1)/2 with T_k = Π over the cuts touching block k | All four match. |
| Struct layouts / export count | Offset arithmetic | 72 / 80 / 48 / 80 / 88 / 80 / 72 B, no implicit padding; 25 exports (22 after H1). |

## 4. Kill-gate pins

- **G2:** scope "0 Toffoli" to `hyq_cut_plan_subcircuit_new` (H6). Add a G2' that counts `hyq_cut_eval_matrix_element` 2Q gates against the CTRL_BOTH formula.
- **G4.2:** name the gate (`HYQ_CX(0,1)`, rank-2, identity branch = 0).
- **G3.2:** the 1.5 mHa target is reachable (1.3112 mHa), but only from ~21% of random starts. Pin the protocol: brick-wall pair order (0,1),(2,3),(1,2) per layer, Givens exp(−iφ/4(XY − YX)) then CZ, and a committed multi-start count/seed (≥ 12 starts, best-of). Otherwise the gate fails or passes by chance. More generally, where the optimum depends on pair ordering or optimiser luck, gate on "|E_forged − E_exact-forged-optimum(ansatz)| ≤ 1e-8 from the same θ*", and report the FCI gap as a measured number rather than a pass/fail threshold. Implementation correctness can't guarantee ansatz expressivity.
- **G1 / G3 / G7 under shots:** the forged energy is the minimum eigenvalue of a *noisy* k×k matrix, which is biased **low** (the winner's curse, so it can fall below E_FCI). Keep G3 exact-mode only, and have `hyq_forge_eval_result` disclose sampled-Jacobi bias in `flags`/docs. Likewise, the cut `variance` must include the **covariance** from reusing one deduplicated block estimate in many product terms; summing per-term variances as if independent under-reports it.

## 5. Process note

I am the strike agent for r027a–r027c, so this review is design input, not an audit. I will not audit my own strikes, and Carbon's §6.1 reciprocal plan stands. Once the owner or Neon accepts or rejects H1–H8 in the brief, I will strike r027a against the frozen header.
