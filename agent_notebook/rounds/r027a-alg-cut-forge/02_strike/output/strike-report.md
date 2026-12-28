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

## 8. Re-strike 1: answers to the 03_polemos fail (3 blockers, 3 medium, 3 nits)

Carbon's audit (`../../03_polemos/output/audit.md`, commit `32befa7`) found real defects. I reproduced all of them: the new regression block fails **17** checks on the audited `6e498d4` sources and **0** after the fixes. `include/hyq/cut.h` is unchanged, and so are `HYQ_ABI = 3` and the 22 exports. The fixes touch `alg/src/cut.c`, `alg/src/forge.c`, `alg/src/cut_internal.h` (one new private prototype) and `alg/tests/test_cut.c`.

| Finding | Fix | Regression gate (`test_cut.c`, `test_audit_*`) |
|---|---|---|
| BLOCKER-01: mux shallow-copies borrowed results; aliased / shared inner backends clobber or use after free | `mux_t` owns growable `double` / `uint64_t` arenas. Each inner reply is deep-copied right after that backend's `run()`: `mean`/`var` take `nobs` values, `keys`/`counts` take `nkeys`, and `state` takes `2 * 2^n`. A failed item (Trap #20) keeps no payload. Offsets survive arena growth, and pointers are set only after the last inner run. | `{b0, b0}`: item 0 `<Z>` stays `+1` (the old code gave `-1`). A 9-qubit `EXACT_STATE` in slot 1 forces the shared simulator to reallocate, with no use-after-free (gcc ASan) and both payloads intact. |
| BLOCKER-02: Trap #48 bound-angle overflow in forging and block VQE returned `HYQ_OK` | New shared `hyq__cu_angles_ok(circuit, theta)` checks θ and every `scale * theta + shift`; `theta_ok` now uses it. Forging: `fg_thetas` (exact and shot, both pictures) and `fv_build`, which checks every optimizer point and the best point before any item is filled. Block VQE: a sticky `nonfinite` flag is set by `bv_lower_theta` and by every job-row `hyq__gr_thu` (its return value is no longer discarded). `bv_next` fails with `HYQ_E_NUMERIC` before it issues any request or reports `DONE`. Coefficient probes that overflow score `+inf` and are never accepted. | `RY(2 * 9e307)` gives `E_NUMERIC` in exact, Schrödinger-shot and Heisenberg-shot modes (the old code returned `0` in shot mode). The forge VQE asking `9e307` gives `E_NUMERIC`. Carbon's block-VQE reproducer (CX cut, `H = -1e308 Z0 Z1`, θ0 = (0.7, 0.7), 200 shots, defaults) gives `E_NUMERIC`; the old code returned `rc 0` with θ = `[nan, -inf]`. A 12-variant sweep (CZ/CX × default/SUB × 3 Hamiltonians) has 0 cases of `OK` with a non-finite report. The old code had 3. |
| BLOCKER-03: shot-mode PSD check flags a violation on rank-1 CPM patterns | On ker(Ã), λ_min is structurally 0 and its first-order sensitivity vanishes, so the propagated σ shrinks with \|λ_min\| and the z test collapses. σ is now floored at `1e-12 * mx`, the exact mode's own relative tolerance. Jacobi roundoff (~1e-16·mx) therefore reads as the PSD boundary (`-1`), never as a violation (`0`). The rank-1 `SPM_DIAG` gate G4.2 (`is_psd == -1`) is unchanged. | CPM with k_cuts = 1, 2, 3 × 32 shot seeds (4096 shots): 0 false violations. The old code had 16, 32 and 31 of 32. Exact mode gives `is_psd = 1` and `algebraic_psd = 1`. |
| MEDIUM-01: over-width mux item returned `E_ARG` | `mux_route` now returns `HYQ_E_UNSUPPORTED`, matching the native backends. | Both `run` and `quote` return `E_UNSUPPORTED`. |
| MEDIUM-02: `mux_quote` saturated at `UINT64_MAX` and let negative seconds cancel out | Checked sums with no saturation: overflow of the summed quote or of the no-quote fallback shot total gives `HYQ_E_ARG`. A non-finite or negative inner `seconds` gives `HYQ_E_BACKEND`. The run-time spend sum is also checked and gives `HYQ_E_BACKEND`, as `hyq_run` does. | Overflow, `-5 s` and `NaN s` quotes are refused, the fallback overflow is refused, and a valid sum is exact (110 shots, 13 s). |
| MEDIUM-03: forge VQE froze the step-0 `copysamples` strata | Circuits and measurement sets are now built for every stratum. The SM.6 draw and item layout move to `fg_draw(f, step)`, keyed on `(seed, step, 0x534d36, d)`. Step 0 uses the previous key bit for bit, so `hyq_forge_eval_energy` is unchanged. `hyq_forge_vqe_new` re-draws at every request counter, and buffers resize to that step's item count. H7 holds: a stratum drawn 0 shots has no item, and `fg_read` skips it. | Carbon's case (k = 3, fixed λ = (0.6, 0.6, √0.28), 64 shots / 64 copysamples, so D = 1): 21 requests drew 3 distinct strata. The old code drew 1. |
| NIT-01: Schrödinger silently ignored `copysamples` | `fg_init` returns `HYQ_E_UNSUPPORTED` for `SCHRODINGER && copysamples > 0`, matching cut.h:163's Heisenberg-only scope. | gate |
| NIT-02: COBYLA inner kind is a compass trust-region search | Documented in `py/hyq/cut.py` (`CutBlockVQE` docstring) and in section 4, D2. | n/a |
| NIT-03: add tests for the paths section 7 listed as untested | Added. | `HYQ_PRIM_IMAG` on equal branches gives `E_ARG`. `group_commuting` 0 vs 1 agree to ≤ 1e-12. `fold = 3` gives the same value and bills exactly 3× the two-qubit gates. Shot unbiasedness with fixed λ over 40 seeds × 2000 shots: Schrödinger+entangling 0.22σ, Schrödinger+product 0.05σ, Heisenberg+copysamples 0.67σ. |

Carbon also showed that a genuine SIGN fixed-point bias exists on a fractional `RZZ(0.9)` cut with a multi-term H (+0.0366 above SUB/HOMOTOPY at 200 sweeps). That fits section 3: the G5 plateau circuit with equal-weight Clifford CZ cuts cannot exhibit it, but the Murris Ch. 4 effect is real.

Re-strike verification (`test_cut`: 887 checks, 28 of them new):

| Run | Toolchain | Result |
|---|---|---|
| [laptop-01](../../../../../runs/20261228T165404Z-laptop-01-cut-gcc-asan-lsan-restrike/summary.md) | gcc 11.4, -O2 + ASan/UBSan/LSan | 887/887 twice, 0 leaks |
| [laptop-02](../../../../../runs/20261228T165404Z-laptop-02-cut-clang-asan-restrike/summary.md) | Apple clang 21, ASan | 887/887 |
| [Air](../../../../../runs/20261228T165513Z-local-cut-ubsan-gmalloc-restrike/summary.md) | Apple clang, UBSan + GuardMalloc | 887/887, 0 runtime errors |
| [Air: full `make -C alg test`](../../../../../runs/20261228T165615Z-local-alg-full-regression-restrike/summary.md) | Apple clang -O2 | R005–R009 kill gates PASS; qaoa, shadows, primitives, ansatz, excited, adaptive, grad, dqe all 0 failures; test_cut 887/887 |

Disclosures for the re-audit:

1. **Behaviour changes.**
   - Schrödinger plus `copysamples > 0` now gives `E_UNSUPPORTED` (NIT-01).
   - An over-width mux item gives `E_UNSUPPORTED` instead of `E_ARG` (MEDIUM-01).
   - In shot mode, `hyq_cut_check_trace_psd` can now return `-1` where it used to return `0`, for structurally zero eigenvalues.
   - A real violation still reads `0`: G4.1's |λ| ~ 0.4 at 4096 shots is unaffected.
2. **Bits unchanged.**
   - `hyq_forge_eval_energy` and the first forge-VQE request draw are bit-identical to `6e498d4`, because step 0 keeps the old key.
   - Later forge-VQE requests with Heisenberg `copysamples` now differ, by design.
   - Every other cut and forge path is unchanged. The `6e498d4` checks still pass unmodified: 859 + 28 = 887.
3. **Still allowed.** Block-VQE θ values that are huge but finite, with finite bound angles (for example 1e300 on a unit-scale gate), are legal inputs. Trap #48 concerns overflow only.
4. **Python mirror.** `py/hyq/cut.py`'s `MuxBackend` wraps this C mux. `ParallelMultiQpuBackend` (r027b scope) serializes inner backends whose dependency closures overlap. The r027b report covers it.
