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
  - `hyq_psr_opt_new(STRICT)` returns NULL. With `owns_inner = 1` it also destroys the inner optimizer.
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
