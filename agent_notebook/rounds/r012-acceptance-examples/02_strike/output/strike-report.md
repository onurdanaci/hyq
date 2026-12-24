# r012 strike report — acceptance suite + domain examples (Claude Opus Hitman)

**Verdict: every gate A1–A4 passes on all three hosts.** `make test-acceptance` gives **99 checks passed, 0 failed, 52 arms** on Air, laptop-01 and laptop-02. `make test-examples` gives **4/4 PASS** on all three. ASan + UBSan pass on both laptops (LSan on laptop-01), and Guard Malloc + UBSan pass on Air (Trap #23).

**Library dirs untouched.** There are zero edits to `include/hyq/*.h`, `core/`, `compile/`, `sim/`, `opt/`, `alg/` and `py/`; the deliverables are only in `acceptance/`, `examples/`, `runs/` and this folder.

## Contents

1. [Files](#1-files)
2. [How each gate is scored](#2-how-each-gate-is-scored)
3. [Gate A1: noiseless](#3-gate-a1-noiseless)
4. [Gate A2: noisy, three hardware configs](#4-gate-a2-noisy-three-hardware-configs)
5. [Gate A3: examples](#5-gate-a3-examples)
6. [Gate A4 and cross-host results](#6-gate-a4-and-cross-host-results)
7. [Disclosures: things the auditor should look at first](#7-disclosures-things-the-auditor-should-look-at-first)

## 1. Files

| Path | What it is |
|---|---|
| `acceptance/classical.py` | Pure-stdlib references (Python ≥ 3.9) for every control and every independent re-check: Pauli algebra, Gaussian elimination, Jacobi / Lanczos / subspace diagonalization, e^{−iAt}, least squares, a statevector simulator, RBF / linear / KRR / SVM / 1-NN. |
| `acceptance/run_acceptance.py` | Gates A1, A2 and A4. Every configuration is fixed in the file before the run. It writes every `Report.to_json()` plus the measured numbers to `build/acceptance-<host>.json` and exits 1 on any failed check. |
| `examples/Makefile` | Targets `all`, `test` (−O2 + UBSan `-fno-sanitize-recover=all`, then the Python scripts), `test-asan` and `clean`. It links with the brief's rpath line and runs from the repo root with `DYLD_LIBRARY_PATH` / `LD_LIBRARY_PATH` set. |
| `examples/c_hydraulic_vqls.c` | C99 example: the hydraulic network solved with VQLS. |
| `examples/c_molecule_vqe_skqd.c` | C99 example: H2 with CMA-ES VQE and SKQD. |
| `examples/py_ourense_qkernel.py` | Python example: the Ourense swap-test classifier. |
| `examples/py_fault_tolerant_vqe.py` | Python example: crash and resume against a flaky Python "QPU". |

**Run records** (each `check.md` starts with `pass` unless noted):

| Host | Record | Notes |
|---|---|---|
| Air | [`20261224T010001Z-local-accept2-air-ubsan-gmalloc`](../../../../../runs/20261224T010001Z-local-accept2-air-ubsan-gmalloc/summary.md) | Python 3.12, Apple clang, UBSan + Guard Malloc |
| laptop-01 | [`20261224T010001Z-laptop-01-accept2-gcc-omp-asan`](../../../../../runs/20261224T010001Z-laptop-01-accept2-gcc-omp-asan/summary.md) | Python 3.10.12, GCC 11.4 + OpenMP, ASan + UBSan + LSan |
| laptop-02 | [`20261224T010001Z-laptop-02-accept2-clang-asan`](../../../../../runs/20261224T010001Z-laptop-02-accept2-clang-asan/summary.md) | Python 3.9.6, Homebrew LLVM, ASan + UBSan |
| laptop-01 | [`20261224T005701Z-laptop-01-accept-gcc-omp-asan`](../../../../../runs/20261224T005701Z-laptop-01-accept-gcc-omp-asan/check.md) | First attempt, **re-stamped `fail`**. See [§7](#7-disclosures-things-the-auditor-should-look-at-first), item 1. |

## 2. How each gate is scored

- **Independent references.** Each quantum number is checked against a reference that `classical.py` computes without the library:
  - the exact-mode VQE energy is equal to the stdlib statevector ⟨H⟩(θ) to ≤ 1e-9;
  - the VQLS reported residual is equal to the stdlib ‖Ax − b‖/‖b‖ to ≤ 1e-9;
  - the RT-QKLS solution x is rebuilt from the cₖ with stdlib e^{−iAk·dt};
  - the HHL solution is scored against stdlib A⁻¹b;
  - the FIDELITY KRR output is equal to a stdlib Gram matrix plus ridge solve to 2.6e-14;
  - the SWAP Helstrom value equals Σ wₘyₘ|⟨φₘ|φ̃⟩|² to 7e-16.
- **Equal-budget controls (honesty rule 2)** ship with every algorithm.
- **No answer tuning.** No initial angle, cutoff or padding reads E0 or A⁻¹b. Exact answers are used only for scoring.

## 3. Gate A1: noiseless

Air numbers are shown. Non-optimizer arms are identical on all hosts; see [§6](#6-gate-a4-and-cross-host-results).

### A1.1 VQE 4Q

- Setup: H = ZZ chain + 0.7·ΣX + 0.2(q+1)·Z.
- E0 = −4.156847 from exact diagonalization.
- Ansatz: 3 layers of RY + CX (12 parameters), started from a random x0 (seed 7), with a budget of 600 evaluations.

| Arm | Shots/group | E reported | ⟨H⟩(θ) exact | Error | Circuits | Shots | Flags | QPU-eq |
|---|---|---|---|---|---|---|---|---|
| SPSA | 0 | −3.77971 | −3.77971 | 0.3771 | 601 | 0 | EXACT\|NOISELESS | False |
| SPSA | 1000 | −3.75020 | −3.75201 | 0.4048 | 1202 | 1 202 000 | NOISELESS | True |
| CMAES | 0 | −4.11472 | −4.11472 | 0.0421 | 601 | 0 | EXACT\|NOISELESS | False |
| CMAES | 1000 | −3.70140 | −3.78826 | 0.3686 | 1202 | 1 202 000 | NOISELESS | True |
| COBYLA | 0 | −4.10918 | −4.10918 | 0.0477 | 600 | 0 | EXACT\|NOISELESS | False |
| COBYLA | 1000 | −3.29160 | −3.30738 | 0.8495 | 760 | 760 000 | NOISELESS | True |
| Untrained control (random x0, CMA-ES σ0 = 1e-12, tol = 0) | 0 / 1000 | 0.248 / 0.328 | 0.24834 | 4.4052 | 600 / 1202 | 0 / 1 202 000 | as above | False / True |

Gates:
- every trained arm's error is below half the untrained error;
- best exact-arm error ≤ 0.1 (measured 0.038–0.048).

### A1.2 VQLS, 8 × 8 non-symmetric (3Q), 2000 shots/setting

| Arm | Residual | Fidelity vs A⁻¹b | Circuits | Shots | Flags | QPU-eq |
|---|---|---|---|---|---|---|
| raw (`refine_passes` 0) | **1.251e-2** (gate ≤ 0.05) | 0.999886 | 4536 | 9 072 000 | NOISELESS | True |
| raw, `purify_state` 1 | 8.481e-3 | 0.999943 | 4640 | 9 280 000 | NOISELESS | True |
| refined (`refine_passes` 8) | **2.521e-8** (gate ≤ 1e-6) | 1.000000 | 18 096 | 36 192 000 | NOISELESS | True |
| refined, `purify_state` 1 | 5.602e-7 | 1.000000 | 13 744 | 27 488 000 | NOISELESS | True |
| untrained (`max_iters` 0) | 0.9743 | 1.4e-5 | 8 | 16 000 | NOISELESS | True |
| 567 untrained draws at equal circuits (4536) | best 0.503, median 0.967 | — | 4536 | — | — | — |

Purification helps the raw arm (1.25e-2 → 8.5e-3). After refinement, the unpurified arm is better (2.5e-8 vs 5.6e-7); both pass.

### A1.3 SKQD, 8Q number-conserving model

- Setup: 4 particles, a 70-state sector; on-site ε, nearest-neighbour U = 0.3, long-range hopping t/(1 + |i−j|) with t = 0.15.
- Krylov dimension K = 8; reference = lowest diagonal configuration.
- E0 = −2.864572 from exact sector diagonalization.

| Shots/step | E | Error (mHa) | Subspace dim | Random control median / best (mHa) | Ratio | Circuits | Shots | QPU-eq |
|---|---|---|---|---|---|---|---|---|
| 500 | −2.864139 | **0.433** | 16 | 11.448 / 5.221 | **26.4×** | 8 | 4000 | True |
| 2000 | −2.864488 | **0.084** | 18 | 11.290 / 5.218 | **134×** | 8 | 16 000 | True |

The control is the reference plus (dim − 1) random states drawn from the same symmetry sector, over 20 trials. Both arms are variational (E ≥ E0).

### A1.4 RT-QKLS, 3Q, ZNE off

- Setup: A has 8 Pauli terms, eigenvalues 0.975–3.146; b = H₀H₁CX₁₂|0⟩.
- K = 6, dt = 0.75, 2 Trotter steps.

| Shots/circuit | Residual | Exact Krylov (K = 6) | Random 6-dim median | Circuits | Shots | Flags | Gate |
|---|---|---|---|---|---|---|---|
| 0 | **0.0154** (≤ 0.03) | 4.5e-5 | 0.316 | 21 | 0 | EXACT\|NOISELESS (QPU-eq False) | gated |
| 200 000 | 0.0284 | 4.5e-5 | 0.316 | 210 | 42 000 000 | NOISELESS (QPU-eq True) | reported, not gated |

The shot arm is reported but not gated; see [§7](#7-disclosures-things-the-auditor-should-look-at-first), item 2.

### A1.5 HHL, 5Q (2 system + 2 clock + 1 ancilla)

Settings: t₀ = 2π/4, C = 0.9; b = RY(0.7) ⊗ RY(1.9) then CX.

| System | Eigenvalues | Shots | Fidelity | Survival `values[0]` | No-inversion control | Circuits | Shots | QPU-eq | Gate |
|---|---|---|---|---|---|---|---|---|---|
| 2I − 0.5Z₀ − 0.5X₁ (κ = 3) | 1, 2, 2, 3 | 0 | **0.99374** (≥ 0.96) | 0.7261 | 0.9655 | 1 | 0 | False | gated |
| same | same | 4096 | **0.99265** (≥ 0.93) | 0.7268 | 0.9655 | 9 | 36 864 | True | gated |
| non-commuting terms, 8 Trotter steps | 1.127–2.873 | 0 / 4096 | 0.9511 / 0.9506 | 0.714 | 0.9677 | 1 / 9 | 0 / 36 864 | False / True | reported |

### A1.6 QKernel

**Dataset:** 2 features, 24 training and 16 test rows; label = sign(cos a · cos b); fixed seed. The feature map is RY RY CZ RY RY with re-uploaded features, and λ = 0.05.

| Model | Accuracy (exact / 2000 shots) | Circuits | Shot arm shots |
|---|---|---|---|
| FIDELITY KRR | 0.938 / 1.000 | 660 | 1 320 000 |
| FIDELITY SVM | 0.938 / 0.938 | 660 | 1 320 000 |
| PROJECTED KRR | 0.938 / 0.938 | 120 | 240 000 |
| PROJECTED SVM | 0.938 / 0.938 | 120 | 240 000 |
| Classical RBF KRR / SVM (γ = 1, fixed a priori) | 0.938 / **1.000** | — | — |
| Classical linear KRR / SVM | 0.625 / 0.688 | — | — |
| Classical 1-NN | 0.938 | — | — |
| Majority class | 0.625 | — | — |

**No quantum advantage is claimed.** Classical RBF-SVM is the best model on this split.

**5Q SWAP_CLASSIFIER / HELSTROM** (Blank et al.; 2 training and 8 test points): accuracy 1.00 exact, and the 1-NN control is also 1.00.

## 4. Gate A2: noisy, three hardware configs

### A2.1 PTM vs density matrix, ReadoutFix, Record/Replay

**PTM_PAULI vs DENSITY_MAT** on the 5Q SWAP classifier, with and without twirling: the maximum difference is **8e-16 to 2.2e-15** on all 3 configs. The 6Q spot checks on eagle and heron agree to ≤ 1e-14.

**ReadoutFix** on a 3Q Ourense probe. The compiled layout comes from `hyq_compiler_run`, so logical qubit l reads physical qubit layout[l]:

| Arm | ⟨Z₀⟩ ⟨Z₁⟩ ⟨Z₂⟩ | Max deviation from the readout-free device |
|---|---|---|
| Readout-free reference (same device, ro_u = ro_d = 0) | −0.98429 −0.98416 0.99112 | — |
| Raw | −0.94885 −0.94873 0.96931 | 3.5e-2 |
| ReadoutFix (correct layout) | −0.98429 −0.98416 0.99112 | **0.0** |
| ReadoutFix (reversed layout) | −0.97020 −0.98416 **1.00551** | 1.4e-2 (unphysical value > 1) |
| ReadoutFix, 200k shots | −0.98483 −0.98480 0.99126 | 6.4e-4 (within 5σ) |

**Record/Replay** on a noisy, shot-based 4Q VQE (Ourense, twirled):
- `Replay(log)` with no fallback reproduces the run bitwise;
- a budget stop at one third of the run returns `HYQ_E_BUDGET`;
- `Record(Replay(crash, fallback=live), part)` followed by `promote_log` is bitwise equal to the uninterrupted run;
- the promoted log then replays alone.

### A2.2 Ourense 5Q SWAP classifier

**`CP_STRICT`** returns **HYQ_E_CALIBRATION (−7)**, so `CP_CLIP_AER` is used.

**Analytic arms** (EXACT, QPU-eq False). The contrast is a = ⟨noisy, exact⟩/⟨exact, exact⟩:

| `pauli_twirl_2q` | XY over-rotation | a raw | a ZNE EXP(1,3,5) | Accuracy (raw / ZNE) | Cost raw → ZNE |
|---|---|---|---|---|---|
| 0 | 0 | 0.7427 | 0.9790 | 1.00 / 1.00 | 8 circuits, 176 2q → 24 circuits, 1584 2q |
| 0 | 0.10 rad | 0.7359 | **1.0318** (overshoots) | 1.00 / 1.00 | same |
| 1 | 0 | 0.7308 | 0.9227 | 1.00 / 1.00 | same |
| 1 | 0.10 rad | 0.7242 | **0.9728** | 1.00 / 1.00 | same |

**Equal total shots** (30 000 per point, all QPU-eq True):

| Arm | Contrast | Std-error | Variance ratio vs raw | Cost |
|---|---|---|---|---|
| Unmitigated, 30 000/entry | 0.7366 | 0.00565 | 1 | 8 circuits, 240 000 shots, 176 2q, flags − |
| ZNE LINEAR (1,3), 15 000/fold | 0.8516 (analytic 0.8576) | 0.01265 | **5.016** (predicted 5.0) | 16 circuits, 240 000 shots, 704 2q, MITIGATED |
| ZNE EXPONENTIAL (1,3), 15 000/fold | 0.9118 (analytic 0.9106) | 0.02168 | **14.73** | 16 circuits, 240 000 shots, 704 2q, MITIGATED |
| Empirical over 24 backend seeds (LINEAR) | means 0.7296 → 0.8607 | sd 0.00455 → 0.00953 | 4.39 | — |

The predicted 5.0 follows from the LINEAR estimate (3μ₁ − μ₃)/2: its variance is (9 + 1)/4 × σ²/15 000 = 5 × σ²/30 000.

### A2.3 eagle-14q (ECR) and heron-14q (CZ, RZZ)

- `CP_STRICT` succeeds on both.
- Noisy 10Q VQE: H = ZZ chain + 0.8·ΣX, E0 = −11.0675 (Lanczos); 2 layers of RY + CZ; COBYLA with 400 evaluations; PTM, twirled.
- Each device also gets a ≤ 11-qubit DENSITY_MAT spot check.

| Config | Noisy VQE E | Untrained control | ZNE EXP(1,3,5) at θ* | Noiseless ⟨H⟩(θ*) | Circuits | 2q gates | Flags | Wall time |
|---|---|---|---|---|---|---|---|---|
| eagle-14q | −8.0381 | +7.3641 | −8.7358 | −9.1083 | 401 | 7218 | EXACT | 6.9 s |
| heron-14q | −8.5590 | +7.9318 | −8.7965 | −9.1819 | 401 | 7218 | EXACT | 6.0 s |

### A2.4 Fold scaling

- Settings: heron-14q, `cache_block_qubits` 6, `shots` 0, `pauli_twirl_2q` 1, `twirl_samples` 0; a 2-layer RY + CZ chain.
- Method: one warm-up per fold, then the median of **15 interleaved** hot θ-rebind evaluations.

| Host | 10Q fused t1 / t3 / t5 (s) | **10Q t5/t1** | 12Q fused t1 / t3 / t5 (s) | **12Q t5/t1** | 10Q unfused t5/t1 |
|---|---|---|---|---|---|
| Air (M-series, clang) | 0.0152 / 0.0156 / 0.0161 | **1.056** | 0.3855 / 0.3854 / 0.3852 | **0.999** | **3.756** |
| laptop-01 (GCC + OpenMP, 16 threads) | 0.0144 / 0.0154 / 0.0162 | **1.127** | 0.2898 / 0.2905 / 0.2899 | **1.000** | **2.882** |
| laptop-02 (LLVM) | 0.0104 / 0.0106 / 0.0108 | **1.043** | 0.2536 / 0.2521 / 0.2525 | **0.995** | **3.950** |

Gates: t5/t1 ≤ 1.55, and unfused ≥ 2.5×. Both hold on all hosts.

## 5. Gate A3: examples

All four print exact residuals or errors against an in-file classical reference, ship their control, and report cost and flags.

| Example | Result (identical on all 3 hosts) |
|---|---|
| `c_hydraulic_vqls.c` | 8-junction network: pipe Laplacian, linearized emitter leakage, a reservoir, and a booster pump making row 3 non-symmetric. Raw residual 7.78e-3; refined 6.43e-7. The best of 583 untrained draws at equal circuits reaches only 0.547; Gaussian elimination gives 9e-17. |
| `c_molecule_vqe_skqd.c` | H2 / STO-3G / 0.7414 Å / JW, exact E0 = −1.13727017 (Jacobi). CMA-ES exact VQE: error 0.0000 mHa. 2000-shot VQE: the reported energy is 2.08 mHa *below* E0 (the minimum of noisy estimates is biased low), but the exact ⟨H⟩ at the shot-trained angle is **+0.082 mHa**, and that is the gated quantity. SKQD: 0.0000 mHa at subspace dim 2. The random symmetry-matched control and HF are both at 20.59 mHa. |
| `py_ourense_qkernel.py` | `CP_STRICT` → −7; noisy a = 0.7308 → ZNE 0.9227; 8192-shot arm a = 0.7432 ± 0.0108 (QPU-eq True); accuracy 1.00 everywhere, matching 1-NN. |
| `py_fault_tolerant_vqe.py` | The flaky executor drops every 5th call; 9 drops across two sessions were all retried. A 40 % shot allocation gives `HYQ_E_BUDGET` after 64 000 shots. The resume serves the logged requests and buys the remaining 98 000 shots live. The result is **bitwise equal** to the uninterrupted run, with **162 000 shots paid in total, the same as uninterrupted** (nothing paid twice). A permanent failure gives `HYQ_E_BACKEND: offline-qpu: RuntimeError: device offline for maintenance`. |

Build and sanitizer status:
- −O2 strict C99 builds clean on Homebrew LLVM clang / Apple clang / GCC 11.4.
- UBSan (`-fno-sanitize-recover=all`) is clean on all 3 hosts.
- ASan + UBSan are clean on both laptops (LSan on laptop-01).
- Guard Malloc + UBSan are clean on Air.

## 6. Gate A4 and cross-host results

**A4.** All 52 arms emit `Report.to_json()` that round-trips through `Report.from_json`. Each passes the honesty checks:
- `qpu_equivalent == !(EXACT | SYNTHETIC_SHOTS)`;
- every shot-free arm carries EXACT;
- circuits > 0 and both sizes > 0;
- all values are finite.

The full reports are in each host's `build/acceptance-<host>.json`.

**Cross-host results.** Comparing the 52 arms' reports between hosts:
- All non-optimizer arms (VQLS, SKQD, RT-QKLS, HHL, QKernel, SWAP, A2.1, A2.2) have identical values, cost and flags; the only differences are SVM decision values at the 1e-12 level.
- The **VQE optimizer trajectories are not bitwise identical across hosts.** Last-bit libm / FMA differences get amplified by CMA-ES, COBYLA and SPSA:

| Arm | Air | laptop-01 | laptop-02 |
|---|---|---|---|
| CMAES exact-arm error | 0.042 | 0.048 | 0.135 |
| CMAES 1000-shot error | 0.369 | 0.068 | 0.110 |
| COBYLA 1000-shot error | 0.850 | 0.836 | 0.879 |
| 10Q eagle noisy VQE E | −8.04 | −8.25 | −8.51 |

Every VQE gate holds on every host. Within a host, runs are reproducible.

## 7. Disclosures: things the auditor should look at first

1. **First laptop-01 run failed, but dispatch stamped it `pass`.** That run had two problems:
   - fold scaling, 10Q fused t5/t1 = **1.634**, with 7 hot evaluations per fold timed in sequential blocks;
   - a GCC 11 `-Werror=stringop-overflow` stop on the `double A[N][N]` parameters.

   It was stamped `pass` because the grep pipeline ran without `pipefail`. Its `check.md` is now corrected to `fail`.

   Standalone laptop-01 reruns of the old method gave 0.99 / 1.15 / 1.03 at the default thread count, 1.03 with 1 thread and 1.08 with 4. The 1.634 was 10 ms-scale OpenMP scheduling jitter hitting one block.

   **The fix changed the measurement procedure only.** The folds are now interleaved round by round, with 15 hot evaluations instead of 7. The gate, circuit and settings are unchanged. The final runs all use `set -o pipefail`.

   Auditor: please re-run A2.4 on laptop-01 several times under load.
2. **RT-QKLS: only the exact arm is gated.** The brief's gate names no shot count. Across 8 seeds, the shot arm measured 0.025–0.074 at 100k shots/circuit and 0.030–0.067 at 200k, for K = 6, dt = 0.75 with `assume_toeplitz` 1. Other K and dt values were no better (0.03–0.4). The Krylov solve amplifies sampling noise. The run records this arm at 0.0284 (Air, 200k), labelled QPU-eq True and not gated.
3. **HHL: the gated system has commuting Pauli terms.** Its Trotter steps are therefore exact and its eigenvalues sit on the 2-bit clock grid. The non-commuting system (Trotter error grows as 2^m) reaches 0.951 and is reported but not gated. With more clock bits at fixed t₀, fidelity drops: m = 4 gives 0.878 and m = 5 gives 0.868 (8 Trotter steps).
4. **ReadoutFix corrects AVERAGES only.** It leaves COUNTS histograms untouched; the measured histogram was identical with and without the wrapper. A2.1 therefore gates on ⟨Z⟩. This is consistent with core's "exact asymmetric readout_fix", but it is worth stating in `core/CONTEXT.md`. That file is not mine to edit.
5. **Shot-based VQE arms are weak.** Their errors are 0.07–0.88, gated only against half the untrained error. **EXPONENTIAL ZNE costs 14.7× variance** at equal shots, against 5.0× for LINEAR.
6. **Untwirled ZNE overshoots under a coherent XY over-rotation** (a = 1.032), because a coherent error is not an exponential decay. Twirled ZNE gives 0.973.
7. **QKernel `seed` does not drive shot sampling; the backend seed does.** Identical draws across QKernel seeds showed this. The A2.2 empirical-variance loop therefore varies the `NoisySim` seed.
8. **Two smaller notes.**
   - The 10Q noisy VQE ansatz (2 RY + CZ layers) is expressivity-limited: the noiseless error at θ* is about 1.9.
   - In the H2 example, SKQD reaches the full 2-dimensional ground space, so its "advantage" over the random control is the single missing determinant.
