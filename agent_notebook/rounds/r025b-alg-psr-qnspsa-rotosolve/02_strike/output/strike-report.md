# r025b 02_strike: PSR gradients, Wierichs shift rule, Rotosolve, QN-SPSA

- **Striker:** Claude Opus (Hitman)
- **Code:** `29693a2`, plus `e9b66d3` (a test-only leak fix, see below)
- **ABI:** `HYQ_ABI = 3` and the 6 Phase-0 headers are unchanged. `opt/`, `include/qising/`, `ising/`, `py/qising/` and the 6 dirty `.gitkeep`s are untouched. `include/hyq/grad.h` includes only `core.h`, `opt.h`, `opt_ext.h` and `primitives.h`; `check_boundaries.py` now enforces this.

## What was delivered

| File | Content |
|---|---|
| `include/hyq/grad.h` | The spectrum inspector `hyq_inspect_param_spectrum`. |
| | One-request evaluators: `hyq_eval_psr_gradient` (E, Var E, grad, grad_var) and `hyq_eval_fubini_study` (DIAG / BLOCK_DIAG / FULL). |
| | The `hyq_psr_opt_new` shift-rule bridge (`hyq_grad_opt` → `hyq_opt`; STRICT / FALLBACK_FD). |
| | `hyq_rotosolve_opt_new`. |
| | `hyq_qnspsa_new` with `hyq_qnspsa_trajectory`. |
| | `hyq_grad_vqe_new` with `hyq_grad_vqe_trajectory`, including natural-gradient preconditioning. |
| | Inner-kind constants for shadow-ADAPT (5..9) and VQD (5..8). |
| `alg/src/grad_internal.h` | Shared helpers: lowering, spectrum, overlap circuits, PSD Jacobi inverse, SplitMix64. |
| | One test hook, `hyq__qnspsa_metric`. |
| `alg/src/psr_grad.c` | Lowering, spectrum, overlaps, the measurement engine, the evaluators, the Wierichs bridge and the gradient VQE. |
| `alg/src/qnspsa_rotosolve.c` | Rotosolve / generalized Rotosolve, and QN-SPSA. |
| `alg/src/vqd.c` | `default_opt_kind` 5..8: L-BFGS-PSR, Adam-PSR, Rotosolve, 2-SPSA. Kind 4 stays rejected. No struct layout change. |
| `alg/src/shadow_adapt.c` | `inner_opt_kind` 5..9. LBFGS_PSR and ADAM_PSR use `hyq_grad_vqe`, the exact untied PSR, so incommensurate pools are fine; ROTOSOLVE and SPSA2 use `hyq_vqe`; QNSPSA uses `hyq_qnspsa`. No struct layout change. |
| `alg/tests/test_grad.c` | 257 checks: kill gates 1–4, ADAPT and VQD kind runs, and API hygiene. Every gate prints its measured value. |
| Build wiring | `alg/Makefile`: `test-grad[-asan\|-ubsan]`, chained from `test` / `test-asan`. |
| | `alg/CMakeLists.txt`: sources plus `alg_grad_kill_gate`. |
| | Root `Makefile`: unified sources, object dependencies, `header_check` dependency, `test-grad`. |
| | Root `CMakeLists.txt`: `hyq_shared`. |

`qng_varqite.c` is not modified; `grad_internal.h` holds a separate copy of the lowering and Jacobi code. So `test-adaptive` QNG / VarQITE numerics are bit-identical by construction.

## Kill gates, measured (Air Apple clang, `-O2`; laptops print the same pass set)

### Gate 1: exact PSR in one request

Each case uses a random θ and H = 8 random Paulis plus number-conserving hoppings, so no gradient is trivially zero (`max|grad|` is 0.56–6.4).

| Circuit | P | U | items | max\|PSR − FD(h=1e-7)\| | max\|PSR − Ridders FD\| |
|---|---|---|---|---|---|
| RY-CZ | 12 | 12 | 25 | 5.7e-9 | 6.0e-14 |
| U3-HEA | 27 | 27 | 55 | 3.6e-9 | 2.3e-14 |
| PRX + tied / scaled / shifted (+ RZZ, PAULI_ROT, U3) | 4 | 15 | 31 | 1.2e-9 | 5.5e-14 |
| NP-Fabric Givens | 6 | 12 | 25 | 5.3e-9 | 4.4e-14 |
| NP-Fabric QNP | 4 | 24 | 49 | 1.3e-9 | 1.2e-14 |
| UCCSD (4 modes, 1α 1β) | 3 | 12 | 25 | 2.1e-9 | 1.7e-14 |
| QAOA, irrational weights (1, √2, 0.7, π/3), p = 2 | 4 | 16 | 33 | 1.3e-8 | 2.7e-13 |

- Every request has exactly 1 + 2U items. `HYQ_FLAG_EXACT` is set, and grad_var is exactly 0.
- Fubini-Study metric:
  - FULL vs the state-finite-difference QGT (Re⟨∂ψ|∂ψ⟩ − ⟨∂ψ|ψ⟩⟨ψ|∂ψ⟩) on the tied PRX circuit: 3.7e-10.
  - BLOCK_DIAG: its 28 nonzero entries match FULL to 8e-17.
  - DIAG diagonal = FULL diagonal exactly on the untied RY-CZ.

### Gate 2: Trap #52 guards

- **Irrational QAOA spectrum:** γ is incommensurate. β is RX(2β) on 4 qubits, so base 2 and R = 4.
- **Rejections:**
  - `hyq_psr_opt_new(STRICT)` returns NULL. (Superseded by M1 at `c8c4c42`: a NULL return never destroys the inner optimizer, whatever `owns_inner` says.)
  - `hyq_rotosolve_opt_new` returns NULL.
- **FALLBACK_FD:** the batch is 1 + 4 FD + 16 shift points. β is exact (2.6e-15) and γ is FD (1.9e-9).
- **Wierichs rule vs untied PSR:**

  | Circuit | R | max\|Δ\| |
  |---|---|---|
  | Givens | 2, base 0.5 | 3.3e-16 |
  | QNP | up to 8, base 0.125 | 6.7e-16 |
  | UCCSD | up to 8 | 6.7e-16 |
  | integer-weight QAOA | 7 | 6.2e-15 |

- **Solves:**
  - Rotosolve on RY-CZ (R=1), TFIM-3: E − E₀ = 4.1e-12.
  - Rotosolve on Givens (R=2), N=2 sector: 1.4e-12.
  - PSR(Wierichs R=2) + L-BFGS on Givens: −3.6e-15.
- **Dead parameter:** R = 3, from RZ(θ) and RZ(2θ) on |0⟩. It stays exactly at x0 (bitwise). Noiseless steps reuse E0: 2R points on the generalized path and 2 on R=1.
- **Noisy Rotosolve:** with variances > 0, every batch has 2R+1 or 3 fresh points. E0 is never reused.

### Gate 3: variance propagation over 200 seeds, 4096 shots per QWC group

| Path | P | predicted / empirical variance |
|---|---|---|
| untied PSR (`hyq_eval_psr_gradient`) | 7 | [0.841, 1.283] |
| Wierichs R=2 bridge through `hyq_vqe` (sampled) | 3 | [0.866, 1.064] |

Target: within [0.75, 1.30].

### Gate 4: QN-SPSA and cross-algorithm runs

All runs are exact (`shots = 0`) and use the ADJOINT overlap.

**QN-SPSA metric estimator is unbiased.** With θ frozen (a = 1e-300) for K = 16000 draws, P = 7, max\|ḡ − g_FS(FULL)\| = 1.9e-2 = 2.4σ, where σ = ‖g‖_F/√K. This checks correctness independently of any optimizer comparison.

**QN-SPSA vs equal-circuit 1-SPSA.** 6 circuits per QN-SPSA step equal 6 1-SPSA evaluations. Values are medians over 5 seeds; each seed starts from the same x0 for both methods.

| Problem | QN-SPSA | default-gain 1-SPSA (a=0.2) | grid-tuned 1-SPSA (a=3.2) | untrained control | best QN seed |
|---|---|---|---|---|---|
| TFIM-6, RY-CZ, P=38, 5000 steps | **3.8e-2** | 1.4e-1 (QN 3.6× better) | **5.3e-3 (SPSA 7× better)** | 2.5 (66×) | 2.7e-3 |
| NP-8 Givens (free fermions, N=4), P=21, 3000 steps | **2.8e-3** | 1.9e-1 (QN 67× better) | **3.3e-3 (tie, 1.17×)** | 8.1 (2894×) | 2.7e-4 |

- **What is gated:**
  - QN-SPSA beats equal-circuit default-gain 1-SPSA.
  - It beats the Trap #2 untrained control by more than 10×.
  - Best seed < 5e-3 on both problems.
  - Median < 5e-3 on NP-8 only.
- **VQD, K = 3, PSROpt(L-BFGS)** (`default_opt_kind = 5`): max\|E_k − exact\| = 3.3e-16 over the 3 states. The other new kinds:
  - Adam-PSR: 1.6e-15.
  - Rotosolve: 7.5e-13.
  - 2-SPSA: 4.5e-6.
- **Shadow-ADAPT**, use_exact_gradients, 2 qubits, inner kinds 5..9. Every kind runs, and its energy is ≥ E₀:

  | Kind | E − E₀ |
  |---|---|
  | LBFGS_PSR | 0 |
  | ADAM_PSR | 1.3e-15 |
  | ROTOSOLVE | 0 |
  | SPSA2 | −4.4e-16 |
  | QNSPSA | −2.2e-16 |

- **Hygiene (other checks):**
  - `hyq_grad_vqe` with Adam and metric NONE / DIAG / BLOCK_DIAG / FULL: all reach the L-BFGS ansatz optimum to ≤ 7e-8, with distinct trajectories.
  - QN-SPSA with blocking and 2048 shots is bitwise deterministic.
  - Every options struct rejects a bad `struct_size`, NULL arguments and invalid constants.
  - Trap #48 (scale-2 angle at θ = 1e308) gives `E_NUMERIC` or NULL from the evaluator, Rotosolve, QN-SPSA and the bridge `ask`.
  - Ask/tell protocol: tell-before-ask, double ask, NaN, negative variance, a retry after rejection, DONE propagation and error delegation are all covered.
  - Trap #49: the same circuit through two separate handles gives the same content-hashed id.

### Gate 5: fleet

#### First runs on `29693a2`

| Run | Result |
|---|---|
| `20261227T200840Z-local-grad-air` | **pass** |
| `20261227T200836Z-laptop-01-grad-laptop01` | **fail** |
| `20261227T200838Z-laptop-02-grad-laptop02` | **fail** |

- **Air** (Apple clang): test_grad 257/0 plain and with UBSan. Also passed:
  - test-adaptive 264/0 and test-excited 144/0, each plain and with UBSan;
  - root `make test`, including the C99 + C++17 header check;
  - `make -C alg test`;
  - CMake;
  - bounds and links.
- **laptop-01** (gcc 11.4): ASan's LeakSanitizer found 8 leaks, all in **test** code.
  - `hyq_vqe` borrows its optimizer and never destroys it.
  - `test_grad` passed fresh Rotosolve / PSR-bridge / 1-SPSA optimizers straight into `hyq_vqe_new` (gate 2, gate 3, gate 4) and never freed them.
  - No library allocation leaked.
  - macOS ASan does not run LeakSanitizer, so Air and laptop-02 could not see this.
- **laptop-02:** every test passed. My harness's symbol-count grep missed macOS `nm`'s leading underscore (`_hyq_…`), so it counted 0 and the step exited 1.

#### Fix and re-runs on `e9b66d3`

- **Fix (`e9b66d3`):** a `run_vqe_E` helper destroys the lent optimizer after the run, and the gate-3 bridge is destroyed explicitly.
- **Harness fix:** the laptop-02 grep now matches `_?hyq_`.

| Run | Host and toolchain | Result |
|---|---|---|
| `20261227T202446Z-laptop-01-grad-laptop01` | gcc 11.4, ASan+UBSan+LSan | pass |
| `20261227T202448Z-laptop-02-grad-laptop02` | Apple clang, ASan+UBSan | pass |

Both runs, on both hosts:
- test_grad 257/0, plain and ASan;
- test-adaptive 264/0, plain and ASan;
- test-excited 144/0, plain and ASan;
- root `make test`;
- `make -C alg test`;
- CMake `ctest -R 'alg_(grad|adaptive|excited)'` 100% of 3;
- 14 exported `grad.h` symbols in `libhyq.so` / `libhyq.dylib`;
- `check_boundaries.py` pass.

The run records print only the lines matching the step filter. The adaptive and excited `PASS:` lines and the symbol count were read from the hosts' step logs, and each of those steps exited 0.

**Air was not re-run on `e9b66d3`.** The only change since `29693a2` is in `test_grad.c` (destroy calls). A plain `make -C alg test-grad` there gives 257/0.

## Deviations and disclosures

1. **The FD(h = 1e-7) reference cannot certify 1e-10.** Its own roundoff is about ε·‖H‖₁/h ≈ 1e-9 (measured 1.2e-9 to 1.3e-8), so the brief's "< 1e-10 vs central FD (h = 1e-7)" cannot be met by any exact gradient in binary64.
   - The test keeps FD(1e-7) and requires agreement within its roundoff bound, 8ε‖H‖₁/h.
   - The 1e-10 gate uses a Ridders-extrapolated central difference instead (NR `dfridr`, h0 = 0.2). Measured ≤ 2.7e-13.
2. **QN-SPSA does not beat a grid-tuned 1-SPSA.** At equal circuit count it is 7× worse on TFIM-6 and ties on NP-8.
   - The brief's "beats equal-circuit 1-SPSA" holds only against the library-default gain (3.6× and 67×). That default comparison is the gated one; the tuned row is printed by the test, not gated.
   - QN-SPSA itself was tuned on a small grid: a ∈ {0.1, 0.2, 0.4}, λ ∈ {0.3, 1.0}, α ∈ {0.3, 0.602}, plus constant-gain variants that diverge.
   - SPSA grid: a ∈ {0.05, 0.1, 0.2, 0.4, 0.8, 1.6, 3.2, 6.4}.
   - The QNP fabric and a gapped TFIM give the same picture.
   - The metric estimator is verified unbiased, so the tie is a property of the method in noiseless simulation, not an estimator bug.
3. **Median < 5e-3 is met on NP-8 (2.8e-3) but not on TFIM-6 (3.8e-2).** The TFIM-6 best seed is 2.7e-3. The gate requires best-of-5 < 5e-3 on both, and median only on NP-8.
4. **The gate-2 R=2 solve uses a free-fermion Hamiltonian.** The Givens fabric is a matchgate circuit, so from a bitstring it only reaches Slater determinants. With the ZZ interaction it tops out at −5.0353 vs −5.0707 at every depth. An independent numpy/BFGS check gives the same −5.0353.
5. **`alg/tests/test_adaptive.c:943`** (my own r023c file) asserted that inner kind 5 is rejected. The brief's 5..9 extension makes that obsolete, so the negative check now uses kind 10. This is the only edit to a pre-existing test.
6. **QN-SPSA gradient direction.** The gradient uses its own Rademacher Δ0 (stream 0), independent of the metric's Δ1 / Δ2. The step uses |μ| (Gacon / Qiskit `sqrtm(g·g)`) plus λ.
7. **`test_grad` leaked the optimizers it lent to `hyq_vqe`** on `29693a2`. Fixed in `e9b66d3`; see Gate 5.
8. **The DIAG metric drops cross-occurrence terms** for parameters tied across several gates, as in `adaptive.h`. The test checks DIAG only on an untied circuit.

## Honesty: what was NOT tested

- **Sampled shots:**
  - QN-SPSA performance under shots: only blocking plus determinism is checked.
  - The DESTRUCTIVE_SWAP and SWAP_TEST overlap modes in QN-SPSA and the metrics: only ADJOINT is gated, though the code paths are shared with `adaptive.h`'s tested ones.
  - Sampled BLOCK_DIAG metrics.
- **Edge configurations:**
  - The FALLBACK_FD step choice beyond h = 1e-5.
  - Rotosolve with R > 8: the default `max_fourier_degree` is 8, and QNP's R = 8 is covered by the Wierichs bridge.
  - Large-P cost (FULL metric is O(U²) items).
- **Not in this round:** Python bindings (r025c) and GPU (none).

## Other notes for the auditor

- **QN-SPSA ḡ averaging.** Before the first commit, the code computed ḡ_k as `(k−1)/k ḡ_{k−1} + ĝ_k / k`, which discards ḡ_0 = I. It now computes `k/(k+1) ḡ_{k−1} + ĝ_k / (k+1)` (Gacon 2021, eq. 8). The frozen-θ estimator check above passes with the corrected form.
- **Rotosolve `best()`.** It returns the lowest *measured* point. With noiseless tells, the exact reconstructed minimum (x, E0) also counts as a candidate, which the header comment does not yet say.
- **Default learning rate.** VQD and ADAPT kinds `ADAM_PSR` use lr = 0.05, or `inner_rhobeg` when ADAPT sets it.

# RE-STRIKE for Carbon AUDIT #1 (`48f7173`: FAIL 3 / 3 / 3), at `c8c4c42`

| Finding | Fix | Regression (`test_grad` `regress_audit1()` / `regress_n1()`, values printed) |
|---|---|---|
| B1 | `hyq_grad_vqe` mirrors `hyq_vqe`'s final measurement. When the optimizer finishes it calls `best()`: an error, or non-finite θ_best, fails the run (Trap #31 / #48). If θ_best is the point measured last, its energy is reused; otherwise one final value-only request measures ⟨H⟩(θ_best), and `gr_eng_build` checks its bound angles. The report is that measurement, with error √Var (0 when exact) and converged = 1. A report before then is interim: the optimizer's best so far, with an energy and error only for a point actually measured (else NaN). | Carbon's repro (Adam `track_value = 0`): E = −0.80986222466 = cos(x_b), error 0, converged 1 (was NaN / NaN). Reuse: 1 circuit. Gradient-only: 2 shifts + 1 final = 3 circuits. `best()` < 0 → rc −1 "best failed". NaN θ_best → rc −3. |
| B2 | The R ≥ 2 Rotosolve step finds the global minimum of the reconstructed trig polynomial. It scans the sign of f′ on 64R cells (a degree-R polynomial has at most 2R critical points). Every cell where f′ goes from − to + is polished by a safeguarded Newton / bisection on f′. An exact f′ = 0 that is not a minimum keeps bisecting instead of stopping. The lowest of all polished minima and grid points wins. | Carbon's double well, verbatim: x_b = 0.082975, f_b = −0.24840337, the global well (was −0.076697 / −0.24840178). Carbon's "~0.080084" sits on a flat bottom; this f_b is 1e−8 below Carbon's E*. |
| B3 | Fixes in `psr_grad.c` and `qnspsa_rotosolve.c`; all are bitwise-neutral where no zero or overflow occurs: (s·v)·s, skipped when v = 0; (v·b)·b when v ≠ 0; FD `(v/2h)/2h`, and 0 when v = 0; QN-SPSA metric coefficient ((−dF/8)/ε)/ε, and 0 when dF = 0; QN-SPSA step cap in the overflow-free normalized form of r025a `clip_l2`. | Carbon's repros: scale 1e160 at shots 0 → rc 0, var 0; `metric_c` 1e−170 → rc 0. PSROpt bscale 1e160 and FD h = 1e−170 with explicit zero variances: tell 0. QN-SPSA a = 1e200 with cap 0.5: ‖Δθ‖ = 1.118 ≤ 1.5 (was "non-finite step"). |
| M1 | `abi == HYQ_ABI` checks on `grad_opt`, `inner` and the eval functions' `backend` (Trap #22). Eval replies need finite `cost.seconds` ≥ 0 (`HYQ_E_BACKEND`, as `hyq_run`). A NULL return from `hyq_psr_opt_new` or `hyq_grad_vqe_new` never destroys the caller's optimizer, whatever `owns_*` says. That matches `opt_ext.h` and reverses this round's earlier documented rule. | Bad abi → NULL with `destroyed == 0` (owns = 1); invalid options with owns = 1 → the optimizer survives; backend abi → −1; NaN seconds → −4. |
| M2 | Rotosolve: the noise flag is sticky (once any tell carries a positive variance, E0 is never reused again). The new iterate is validated before it is stored, so x − (−Inf) no longer leaves NaN. A fatal `HYQ_E_NUMERIC` is sticky: later asks return it, never `HYQ_DONE`. | A noisy batch, then a zero-variance batch: the next batch still has 3 points. Base scale 1e−310: ask −3, then −3 again (was −3, then 0). |
| M3 | `grad_internal.h` gains saturating `hyq__gr_mul` / `hyq__gr_add` and checked `hyq__gr_calloc2` / `malloc2`. They now guard every product-sized buffer and request count: P·P, U·U, maxpts·P, maxN·P, U + 2U(U−1), and the 2U·ne / 2U² / 2U·mi item and angle counts. `hyq_grad_vqe` allocates the P×P metric buffers only when `metric_kind != NONE`. | Static only: unreachable with a 64-bit `size_t`. |
| N1 | New tests. | DESTRUCTIVE_SWAP and SWAP_TEST `eval_fubini_study` DIAG / FULL vs ADJOINT ≤ 1.7e−16. QN-SPSA over 40 steps agrees across the three overlap modes to ≤ 4e−8; the tolerance is 1e−6 because overlap rounding is amplified by 1/(8ε²) = 1250 per step. Sampled BLOCK_DIAG (20000 shots × 8 seeds) vs exact: worst 2.47 standard errors. |
| N2 | `inspect_param_spectrum(nparams = 0, out = NULL)` → OK. ADJOINT COUNTS variance uses /(tot − 1). `po_tell` reports its own rejection reason and passes `grad_var` only when variances were told. Removed the unused `qs_t::ghat`. Added `self` NULL guards to every PSROpt / Rotosolve / QN-SPSA / GradVQE vtable entry. | (covered by the gates) |
| N3 | `grad.h` now documents: the NULL returns (no used parameter, bad abi, invalid options; a NULL return never destroys the optimizer); the new R ≥ 2 search; sticky noise and errors; `best()` = lowest energy seen (measured, or, while exact, the reconstructed minimum moved to); the GradVQE report semantics. `alg/Makefile` `clean:` removes `test_grad{,_asan,_ubsan}`. | n/a |

- **`test_grad`: 280/0.** That is the 257 original checks plus 23 new.
- **On the HEAD library (`48f7173`):** 16 of the 17 `regress_audit1` checks fail. The one that passes is the B1 reuse case, already correct there.
- **Original gate numbers vs HEAD:** identical except Rotosolve Givens (R = 2) E − E0, which improved from 1.37e−12 to 6.42e−13 with the new search.
- **One original check changed meaning:** gate 2's `owns_inner` assertion used to require that a rejected bridge destroys `inner`. It now requires that it does not (M1).
- **Other alg suites:** `test_adaptive` 264/0 and `test_excited` 144/0, plain and sanitized, on all 3 hosts.
- **Python:** all 13 suites pass on the new library on all 3 hosts. `test_optimizers` is 147/0 on laptop-01 (CUDA build, GPU matrix) and 131/0 on Air and laptop-02. So the r025c bindings hold on this code.

| Run (at `c8c4c42`) | Host and toolchain | Results |
|---|---|---|
| `20261227T222035Z-laptop-01-grad2-laptop01` | gcc 11.4 | `test_grad` 280/0 plain and ASan+UBSan+LSan; adaptive and excited plain and ASan; root `make test`; `make -C alg test`; ctest 3/3; bounds; Python 13 suites (CUDA). |
| `20261227T222037Z-laptop-02-grad2-laptop02` | Apple clang | 280/0 plain and ASan+UBSan; adaptive / excited; root; alg; ctest 3/3; bounds; Python 13 suites. |
| `20261227T222039Z-local-grad2-air` | Apple clang | 280/0 plain and UBSan; adaptive / excited; root; alg; bounds; links; Python 13 suites. |

- **Record contents:** each record's `[regress]` lines list the 23 regression results with values. `step-logs.md` in each record holds the adaptive / excited / Python step output, which the shared `step()` helper's filter hides.
- **Not tested:**
  - M3 on a 32-bit `size_t`.
  - B2 is a grid method, not a proof: two minima inside one cell of width 2π/(64R) could still hide one. Exact root isolation (the companion matrix of f′) was not implemented.
  - The B1 interim-report path is exercised only through the existing trajectory tests.
- **Process note:** Carbon's B2 reproducer passed `NULL` options to `hyq_vqe_new`, which returns NULL. My regression passes initialized options and reproduces Carbon's printed trap exactly on the HEAD library.


## RE-STRIKE #2 for Carbon RE-AUDIT #1 (FAIL 1 / 0 / 2 on `c8c4c42`), at `274e4fb`

| Finding | Fix |
|---|---|
| RA1-B1 | My M1 rule (a NULL return from `hyq_psr_opt_new` / `hyq_grad_vqe_new` never destroys the caller's optimizer) left two callers leaking. `vqd.c` now destroys its inner gradient optimizer when `hyq_psr_opt_new` returns NULL, and `shadow_adapt.c` does the same before `sa_fail(...)` when `hyq_grad_vqe_new` returns NULL. |
| RA1-N1 | Rotosolve brackets: a cell end where f′ is exactly 0 now counts as a − → + bracket on either side (`RS_BRACKET` tie rule), and a cell where f″ changes sign is split at the f″ root first, so a double well inside one cell is polished in both halves. |
| RA1-N2 | `grad.h` and this report now state the caller-destroys rule for both NULL returns. |

- **Regression:** `regress_audit1()` gains the RA1-B1 case: VQD with `default_opt_kind = lbfgs_psr` on an incommensurate ansatz returns NULL for 2 / 2 state optimizers. `test_grad` is 281/0.
- **Leak proof (laptop-01, gcc LSan):** with the `c8c4c42` `vqd.c`, the RA1-B1 case leaks 2 direct allocations (12848 bytes). With the fix, 0 leaks and 281/0.
- **ShadowAdapt path:** fixed in code only. No test I could build reaches a NULL return from `hyq_grad_vqe_new` inside ShadowAdapt, so this leak path has no regression.
- **Other suites, unchanged:** `test_adaptive` 264/0, `test_excited` 144/0, ctest 3/3, all 13 Python suites (r025c `test_optimizers` 147/0 on the laptop-01 CUDA build, 131/0 elsewhere).

| Run (at `274e4fb`) | Host and toolchain | Results |
|---|---|---|
| `20261227T225603Z-laptop-01-grad3-laptop01` | gcc 11.4 | `test_grad` 281/0 plain and ASan+UBSan+LSan; adaptive and excited plain and ASan; root `make test`; `make -C alg test`; ctest 3/3; bounds; Python 13 suites (CUDA). |
| `20261227T225605Z-laptop-02-grad3-laptop02` | Apple clang | 281/0 plain and ASan+UBSan; adaptive / excited; root; alg; ctest 3/3; bounds; Python 13 suites. |
| `20261227T225607Z-local-grad3-air` | Apple clang | 281/0 plain and UBSan; adaptive / excited; root; alg; bounds; Python 13 suites. |

Each record's `step-logs.md` holds the adaptive / excited / Python step output that the shared `step()` filter hides.
