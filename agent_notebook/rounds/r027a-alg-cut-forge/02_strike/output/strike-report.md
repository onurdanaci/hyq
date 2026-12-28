# r027a Strike Report: C99 Circuit Cutting & Entanglement Forging Core

- **Strike agent:** `claude-opus-hitman` · **Auditor:** `carbon` · **Date:** 2026-12-28
- **ABI:** `HYQ_ABI = 3` untouched. `include/hyq/cut.h` is verbatim `p027` v2: 22 exports, 7 zero-pad LP64 structs (72/80/48/80/88/104/72 B). It is `_Static_assert`-verified, `clang -Wpadded -Werror` clean, and passes `header_check.stamp` (C99 + C++17).
- **Result:** `alg/tests/test_cut.c` **859 / 859** on all four sanitizer/compiler builds. The full `make -C alg test` regression is green.

## 1. Files

| File | Lines | Notes |
|---|---|---|
| `include/hyq/cut.h` | 344 | Verbatim p027 v2. `libhyq` exports exactly the 22 `hyq_cut_*` / `hyq_forge_*` symbols (diffed against the header). |
| `alg/src/cut.c` | 2594 | Track (b) and the mux: plan/partition, Appendix A Hadamard bodies, CPM/SPM evaluators, `CTRL_BOTH` matrix elements, T×T PSD detector, Ch. 4 block VQE, `hyq_cut_vqe_new`. |
| `alg/src/forge.c` | 1143 | Track (a): Schrödinger ENT/PRODUCT, stratified Heisenberg, SM.10 Jacobi, HopGate ansatz, forge VQE. |
| `alg/src/cut_internal.h` | 87 | **Disclosure:** a private header *outside* the brief's listed writable files, shared by `cut.c`, `forge.c` and the test. It holds the Jacobi eigensolver, measurement sets, reply hygiene, `hyq__cu_calloc2` and `hyq__cu_psd_spectrum`. It is not installed and its symbols use the existing `hyq__` internal prefix (as `hyq__gr_*` does). |
| `alg/tests/test_cut.c` | 1584 | Kill gates G1–G5 and G8 (below). |
| `alg/Makefile`, `alg/CMakeLists.txt`, `Makefile`, `CMakeLists.txt` | wiring | `cut.c` and `forge.c` are added to ALG_SRC / UNIFIED_C_SRCS / CMake. `test-cut[-asan|-ubsan]` targets added. `include/hyq/cut.h` is added to the `header_check.stamp` prerequisites, and shlib object deps are declared. |

## 2. Kill gates: measured values

Every number below is identical across gcc 11.4 (x86-64) and Apple clang 15 / 21 (arm64) to the stated precision unless noted.

| Gate | Spec | Measured |
|---|---|---|
| **G1** multi-cut exact parity | ≤ 1e-12 vs uncut, k = 1..4, K = 2..4 | worst 3.19e-16 over 6 cut-gate types (CX, CZ, ECR, SWAP, RZZ, PAULI_ROT); mux 3.19e-16; dedup on/off 8.3e-17 (≤ 1e-14) |
| G1 dedup count, tails | Σ_k T_k(T_k+1)/2; `tail->nqubits == circuit->nqubits` | exact in every case |
| G1 shot variance | ≥ 128 seeds, ratio in [0.65, 1.45] | R = 192, reported/empirical = **1.136**; mean − exact = 9.9e-4 (se 7.7e-4) |
| G1 mux (H1/H2) | summed quote → atomic `HYQ_E_BUDGET`; partial spend in `error()` | 0 inner runs on budget reject. The mid-batch failure message reports `partial spend circuits=3 shots=0 two_qubit_gates=7 seconds=…`. `TIGHTEST_FIT` respects `max_qubits`. |
| **G2** | 0 Toffoli; 2Q count formula; k_cuts = 6 → `HYQ_E_BUDGET`, 0 calls | 4096 sub-circuits (T = 32, K = 4) match the formula exactly; budget reject with 0 backend calls |
| **G2′** | width ≤ max n_k + 1; ≤ 1e-12 vs dense ⟨a\|O\|b⟩; exact `CTRL_BOTH` 2Q counts | 1.35e-16; width bound holds; 2Q count equals the per-gate controlled cost sum (see §4 D3) |
| **G3.1** forging parity | ≤ 1e-12 vs dense 8Q, all modes; H3 / H8 rejects | worst **6.7e-16** across ENT, PRODUCT, HEISENBERG (FIXED and JACOBI λ) and complex U ≠ V with `bitstrings_B`. Duplicate bitstrings (A or B) and `bitstrings_B` + `spin_symmetric` → `HYQ_E_ARG`; a complex U under HEISENBERG → `HYQ_E_ARG`. |
| **G3.2** 185-term benchmark | \|E_forged(θ*) − E_dense(θ*)\| ≤ 1e-8; 9 circuits; report FCI gap | \|Δ\| = 0 (clang) / 8.5e-14 (gcc); E = −74.9941185710 Ha (matches the independent numpy optimum to 1e-8); E_FCI = −74.99542977 recomputed in-test from the dense 256×256 H; **gap 1.3112 mHa**; 9 unique 4Q circuits |
| G3.2 forge VQE | (not a pinned gate) | COBYLA from θ* + U(±0.075): −74.99005 → **−74.99411790** (gap 1.3119 mHa); E_best equals the forged E(θ_best) to 1e-10; ‖λ‖ = 1; h symmetric |
| **G3.3** shot hygiene | 0 zero-shot items; unbiased within 3.5σ; winner's-curse flag | 0 `shots == 0` items over 5 shot modes, including λ = (0.9999, 0.01, 0.01). Stratified Heisenberg mean − exact = 2.7e-3 vs se 2.3e-3 (1.2σ). `NOISY_JACOBI_BIAS` is set iff JACOBI ∧ k > 1 ∧ shots > 0. |
| **G4.1** | ⟨(Z+I)⊗(Z+I)⟩ = −2; Tr(M) = 0; λ_min = −0.5; ZZ ∈ [−1, 1] | −2.000000000000001; Tr = 0 (≤ 1e-14); λ_min = −0.5 (≤ 1e-12); `gram_clipped` = 0; ZZ in range over 50 random inputs |
| **G4.2** | λ = (1 ± √5)/4; ⟨ZZ⟩ = −√5/2; normalized −√5; DIAG PSD | −0.309016994374947 / 0.809016994374947; −1.118033988749895; −2.236067977499791; DIAG `is_psd` = 1, `algebraic_psd` = 1 |
| G4.3 (brief) = G4.2 shot clause | shot-noisy boundary → `is_psd = −1` | on 8/8 seeds; unclipped `gram_min_eigval` down to −1.4e-3; `gram_clipped` populated |
| **G5** | see §3 | vanilla / SUB 1.25e-9 (stall); SIGN@10 **−0.91610** (gap 0.0839); HOMOTOPY **\|E − E*\| = 1.5e-12** |
| G5 class (b) | coefficient-only params: 0 extra quantum calls | RZZ(φ) bridge with φ free: 10486 backend items, the same as with φ frozen; φ 0.4 → 1e-6 classically |
| G5 class (c) | tied params invalidate caches | reported E equals the statevector ⟨H⟩(θ) to 1e-12 at 6 stopping points (4/7/10 sweeps × polish 0/1) |
| G5 inner kinds | (coverage) | ROTOSOLVE −1.00000000; compass ("COBYLA" kind) −0.99999176; both equal true ⟨H⟩ |
| **G8** scale | ≤ 1e-11 under 1e±250 | Jacobi λ/E and T×T PSD spectrum worst 3.1e-15; cut ⟨O⟩ and forged JACOBI E worst 1.6e-16 |
| G8 traps | | `reserved ≠ 0`, `struct_size`, even fold, bad model, `SPM_CUSTOM` with 0 pairs, Pauli bit ≥ n, out-of-range / empty / negative `qubit_block`, K = 1, sub-circuit index out of range, NaN / zero-norm / NULL fixed λ, Hamming 0, bitstring bit ≥ N → `HYQ_E_ARG`. NaN θ and 2 × 9e307 bound-angle overflow → `HYQ_E_NUMERIC` (Trap #48). Bad block-opt options → NULL. Matrix element with `NORM_TRACE` → `HYQ_E_UNSUPPORTED`. |
| G8 hostile replies | | short reply, wrong `request_id`, NaN mean, item status < 0, NULL reply, NULL mean and negative seconds are all rejected by both the cut and forge evaluators |
| G8 partition | | `auto_partition` attains the brute-force minimum Σ log2 S_g (SWAP = 2) on 40/40 random 4–6Q circuits; `ncut_ops` exact; S(30, 4) → `HYQ_E_UNSUPPORTED`; K·max < n → `HYQ_E_ARG` |
| G8 cut VQE | smoke | SPSA (300 evals): 0.141 → −0.024; E_best equals true ⟨H⟩(θ_best) to 1e-12; `quantum_size` = 2^max_exec_qubits |
| G8 hygiene | | `check_boundaries.py` pass; `links.py` pass; 0 banned domain nouns in all 5 files |

## 3. G5: the benchmark and a claim that did not reproduce

**Benchmark (8Q, K = 4 = 2+2+2+2, k_cuts = 3, T = 8, T² = 64):**
- Circuit: RY on all 8 qubits → intra-block CX(0,1), (2,3), (4,5), (6,7) → bridge CZ(1,2), (3,4), (5,6) → RY on qubits {1, 3, 4, 5}. That is 12 parameters, all initialized at π/2 − 0.005.
- Observable: H = −Z^{⊗8}, E* = −1, E(θ0) = 1.25e-9.
- Budget: 10 sweeps × 6 inner `PSR_GD` steps, lr 0.3. Vanilla gets 60 full-gradient steps.

**Selection.** My first benchmark (RY/CZ/CZ, then RY on qubits 1..6) gave SIGN = −0.935 on Apple clang but −0.99998 on gcc. A per-sweep trace showed the platforms within 1e-12 at sweep 0, about 1e-9 by sweep 5, then splitting at a point where SIGN's discontinuous surrogate froze θ bit-for-bit for a whole sweep.

I therefore scanned 1024 variants (layer-2 mask × RY/RX × CZ/CX intra-block) on **both** compilers. I kept only the one variant where vanilla and SUB stall and the 10-sweep SIGN energy is reproducible across compilers and under three 1e-9-perturbed starts. The test now asserts that perturbation spread is ≤ 1e-4 (measured 0.9–2.6e-6), so a platform-chaotic benchmark cannot pass silently.

**Not reproduced: "SIGN fixed-point bias φ* ∉ Θ*".** At the equal 10-sweep budget SIGN escapes (−0.9161 < −0.80) and sits 0.084 above E*, and the test asserts this. But at 40 sweeps SIGN reaches **−1.000000**. On this benchmark the gap is a convergence lag, not a biased fixed point.

Across the scan, every reproducible SIGN run either kept converging toward E* or drifted *away* from it (for example −0.952 → −0.539 by 40 sweeps, reproducible on both compilers). Every SIGN "fixed point" with E > E* was a rounding-sensitive stuck point. Starting SIGN at the HOMOTOPY optimum moves it away from an exact start (−0.52) but not from perturbed starts (−0.9997), so "Θ* is not a SIGN fixed point" is also not robustly demonstrable here.

I therefore do **not** claim the p027 G5 "fixed-point bias" interpretation. The asserted SIGN criterion is the literal G5 inequality at the stated budget. The test prints the 40-sweep value as a disclosure line.

## 4. Deviations, disclosures, design choices

- **D1 `cut_internal.h`:** a private header outside the listed writable files (see §1).
- **D2 `HYQ_CUT_INNER_OPT_COBYLA`:** this is a derivative-free **compass trust-region search** on the cached block surrogate: base ± ρ per coordinate, ρ halved on failure, ρ_beg = `inner_lr`. It is *not* Powell's COBYLA. The header comment says only "Derivative-free trust-region steps", which is accurate, but the enum name suggests more.
- **D3 controlled-RZZ cost:** p027 G2′ says "1 per controlled S/SDG/RZZ". `hyq_prim_matrix_element_pauli_new` lowers a controlled RZZ into **2** multi-qubit rotations: P(+a/2), then (Z_c P)(−a/2). The test checks the emitted count against the per-gate cost table, which uses 2 for RZZ, and prints a note. The blueprint number is wrong for the frozen primitives; primitives.h is unchanged (out of scope).
- **D4 hostile |⟨P⟩| > 1:** accepted by design. Readout- or ZNE-mitigated backends can legitimately return |⟨P⟩| slightly above 1, and no other `alg/` module range-checks means. Every structural hostility listed in §2 is rejected.
- **D5 NaN θ → `HYQ_E_NUMERIC`** (not `HYQ_E_ARG`), per Trap #48.
- **D6 real-state skip:** with sector factors of mixed Y-parity, the real skip still needs all 4 phase circuits per off-diagonal pair. Here k = 3 gives 15 circuits, and the skip only lowers ‖μ‖₁ (4.32 → 2.66). The k² = 9 count holds when all sector factors have even Y-parity (asserted on an 11-term even-Y subset), and it holds on the 185-term benchmark.
- **D7 gcc findings fixed during the strike:**
  - `-Wmisleading-indentation` (6 one-line `if (…) return …; stmt;` sites).
  - `-Walloc-size-larger-than`: the saturating `hyq__cu_mul` can reach SIZE_MAX inside `calloc`. Fixed with `hyq__cu_calloc2`, which returns NULL above PTRDIFF_MAX. Two sites computed `hyq__cu_mul(…) + 1`, which wraps to `calloc(0)` on saturation; that real latent defect is fixed.
  - Apple clang flagged neither issue.
- **D8 G3.2 gap:** p027 quotes a reference gap of 1.3090 mHa. My θ* (independent scipy optimum, `p027-opus-redteam-review.md`) gives **1.3112 mHa**; forge VQE from a perturbed θ* reaches 1.3119 mHa. The 2 µHa difference is a different local optimum and is not a parity failure: parity is exact at the same θ.

## 5. Timings (wall clock)

| Build | Host | Time |
|---|---|---|
| `test_cut` -O2 | Air (M-series, clang 15) | 2.8 s |
| gcc -O2 build+run, then ASan+UBSan+LSan build+run | laptop-01 | 41.4 s total |
| clang ASan+UBSan build+run | laptop-02 | 13.5 s |
| UBSan build + Guard Malloc run | Air | 49.4 s |

## 6. Runs

| Run | Toolchain | Result |
|---|---|---|
| `runs/20261228T161113Z-laptop-01-cut-gcc-asan-lsan-final2` | gcc 11.4 `-O2 -Werror`, then ASan+UBSan+LSan (`detect_leaks=1`) | 859/859 twice, 0 reports |
| `runs/20261228T161113Z-laptop-02-cut-clang-asan-final2` | Apple clang 21 ASan+UBSan | 859/859 |
| `runs/20261228T161113Z-local-cut-ubsan-gmalloc-final2` | Apple clang 15 UBSan + `libgmalloc` | 859/859 |
| `runs/20261228T160300Z-local-alg-full-regression` | `make -C alg test` | all PASS (qaoa 591, shadows 30277, primitives 234, ansatz 1201, excited 144, adaptive 264, grad 281, dqe 172, R005–R009, cut 857) |

The full run trail, including the superseded and failed runs and why, is in `runs/20261228T161113Z-laptop-01-cut-gcc-asan-lsan-final2/step-logs.md`.

## 7. What was NOT tested

- **`compute-sanitizer` on laptop-01:** not applicable. r027a adds no CUDA code. GPU parity is r027c's G7.
- **Shot-mode unbiasedness:** not tested for PRODUCT, ENT, `copysamples > 0` Heisenberg, or cut CPM / SPM variance under `group_commuting = 0`. Only stratified Heisenberg (G3.3) and CPM shot variance (G1) are checked statistically. The other shot modes are checked only for the H7 zero-shot contract.
- **`hyq_cut_vqe_new` / `hyq_forge_vqe_new` in shot mode:** both are tested in exact mode only.
- **The `IMAG`-on-a == b refusal** inside `hyq_cut_plan_subcircuit_new`: not exercised.
- **Asymmetric open-shell forging under `HEISENBERG`:** this is rejected by contract (H3), and only the reject is tested.
- **`fold > 1`:** threaded through but never compared against the folded native simulation.
- **ALICE / DelftBlue:** not used; the three fleet hosts covered every sanitizer the brief names.
- **CMake:** wired, but no CMake build was run (Make is the tested path).
