# r009 02_strike report: `hyq_qkernel` (Claude Opus Hitman)

`hyq_qkernel` is implemented in `alg/src/qkernel.c` against the frozen `HYQ_ABI = 3` headers. The kill gate is `alg/tests/test_qkernel.c`, which gives **161 checks / 0 failures** everywhere:

| Host | Toolchain | Builds tested | Result |
|---|---|---|---|
| Air | clang | UBSan + libgmalloc/MallocScribble | 161/0 |
| laptop-01 | gcc | normal, ASan+UBSan | 161/0 |
| laptop-02 | clang | normal, ASan+UBSan | 161/0 |

- Root `ctest` on laptop-02 passes 11/11, including `alg_qkernel_kill_gate` (0.34 s).
- `check_boundaries.py` is clean, and no banned words appear.

## Implementation (follows `brief.md` §1–§3)

Before coding, I checked two circuit identities numerically (laptop-01, numpy):
- the brief's 6-CX Toffoli with `T = RZ(+pi/4)`, `Tdg = RZ(-pi/4)` equals CCX up to a global phase (error 1.0e-16);
- `CSWAP = CX(t,d) CCX(anc,d,t) CX(t,d)` (error 1.0e-16).

### `HYQ_KERNEL_FIDELITY`
- **Circuit:** one parametric circuit with `2·nf` parameters: `U(theta[0..nf-1])`, then the reverse-order adjoint `U^dagger(theta[nf..])`. Each item's theta is `[x_j, x_i]`.
- **Adjoint rules:**
  - `S <-> SDG`;
  - `SX -> [X, SX]`;
  - `RX/RY/RZ/RZZ/PAULI_ROT`: negate scale and shift;
  - `PRX(-t, +p)`;
  - `U3(-t, -l, -p)` (`a1 <-> a2` swapped and all negated);
  - `H/X/Y/Z/CX/CZ/SWAP/ECR` unchanged.
- **Observable:** `|0..0><0..0| = 2^-n sum_S Z_S` (all `x = 0`, `n_q <= 10`). For `n_q > 10` with `shots > 0`, it switches to the `HYQ_COUNTS` key-0 frequency, with full Trap #31 validation.
- **Kernel:** `K_ij = clamp(p_0, 0, 1)^copies` and `K_ii = 1`. In KRR/SVM mode, test-vs-test pairs are skipped (`M(M-1)/2 + (N-M)M` items).

### `HYQ_KERNEL_PROJECTED`
- Each sample gets 3 adjacent `HYQ_AVERAGES` items sharing `(feature_map copy, &X[i·nf])`, with tails `H` (X), `SDG, H` (Y) and `NULL` (Z), and `n_q` observables `Z_q`.
- `K_ij = exp(-gamma |v_i - v_j|^2)`.

### `HYQ_KERNEL_SWAP_CLASSIFIER` + `HELSTROM` (Blank et al.)
- **Qubit layout:** `anc = 0`, then `idx` with `k = max(1, ceil log2 M)` qubits, then `data` (`n_c × n_q`), `test` (`n_c × n_q`), and `label`. For `M = 2, n_c = 1, n_q = 1` that is exactly 5 qubits, which the test checks.
- **Index state:** `sum sqrt(w_m)|m>` from a tree of Gray-code `UCR_Y`, one per bit from the top, each controlled by the bits above it. Pad weights are 0.
- **Data copies:**
  - Fixed gates run once per copy.
  - Every parametric rotation becomes a k-controlled Gray-code UCR. Its angles come from a fast Walsh–Hadamard transform, so the cost is `O(2^k k)`, not `O(4^k)`.
  - The flip gate anti-commutes with the rotation on its lowest qubit: `CX`, or `CZ` when that letter is X (for example `RX`, or `PAULI_ROT X0Y1`).
  - `PRX` and `U3` are split into `RZ/RX/RZ` and `RZ/RY/RZ`.
- **Label:** `l_m = (y_m < 0)`.
  - k = 1: `X(label)` when `l_0 = 1`, then `CX(idx_0, label)` when `l_0 != l_1`. This covers every label pair, not only `(+1, -1)`.
  - k ≥ 2: `H`, `UCR_Z(pi l_m)`, `H`. The relative phase `-i` between branches cancels, because `Z_anc Z_label` is diagonal in `idx`.
- **Test copies:** bound through the item's theta (one circuit per model, one item per test row).
- **Swap test:** `H(anc)`, CSWAP per qubit pair, `H(anc)`. One observable, `Z_anc Z_label` (`x = 0`, coeff 1).

### Classical solvers
- **PSD clip:** a scale-safe symmetric Jacobi eigendecomposition on `K_tr` (on the full K in `GRAM_ONLY`), with `lambda <- max(lambda, 0)`. `GRAM_ONLY` reports `error = max(0, -lambda_min_raw)` whether or not the clip is on.
- **KRR:** Cholesky on `K_tr + lambda I`, falling back to Householder QR when the matrix is not positive definite.
- **SVM:** dual SMO with a maximal-violating-pair working set and the LIBSVM two-variable clipped update, `C = 1/(2 lambda)`, tolerance 1e-8. The bias comes from free support vectors, or from the bound midpoint (with infinity guards for single-class data).

### Report layout
| Task | `nvalues` | Contents | `error` |
|---|---|---|---|
| GRAM_ONLY | `N^2` | row-major K | `max(0, -lambda_min_raw)` |
| KRR | `n_out` | predictions | train RMSE |
| SVM | `n_out` | margins | train misclassification rate |
| HELSTROM | `n_out` | `<Z_anc Z_label>` | max shot std-error (backend `var`, falling back to binomial); `0` at `shots = 0` |

### ABI and validation
- `y_optional[m]` is never read for `m >= n_train`. Every learning test allocates exactly `n_train` labels on the heap, so ASan would catch an over-read.
- All caller data is deep-copied. Circuit ids are `splitmix64(self ^ tag ^ seed) + slot`.
- `status < 0` is checked across all items before any payload is read. Flags are ORed. Failures are sticky. `error(NULL)` is guarded.
- Every brief validation returns NULL, plus:
  - non-finite features;
  - parameter index `>= nfeatures`;
  - non-finite scale on a parametric angle (a NaN scale on a constant angle is ignored, as the ABI defines);
  - overflowing multiplexed angles;
  - SWAP circuits over 16 qubits (exactly 16 is accepted).

## Kill-gate results (backend seed 11)

| Check | Result |
|---|---|
| **Helstrom identity**, `<Z_anc Z_label> = sum w_m y_m \|<phi(x_m)\|phi(x~)>\|^(2 n_c)` (gate ≤ 1e-12) | M=2, n_q=1, n_c=1, uniform, **5 qubits**: 6.7e-16. M=2, n_c=2, w = {.3, .7}, y = {-1, +1}, 7Q: 1.6e-15. y = {-1, -1}, 5Q: 2.2e-16. M=3 (padded), n_q=2, w = {.2, .5, .3}, 8Q: 1.9e-16. M=4, n_c=2, 8Q: 5.6e-16. M=3, n_q=2, n_c=2, predicting on train, 12Q: 1.1e-15. |
| **Helstrom with 20000 shots** | Max deviation 1.36e-2, within 2 std-errors (7.07e-3); no EXACT or SYNTHETIC flag. |
| **FIDELITY Gram, fmB** (gates H, RZ, RX, CX, RZZ, PAULI_ROT X0Y1, **ECR**, RY, **SX**, CZ, SWAP, **PRX**, **U3**, S, SDG, X, Y, Z) | copies = 1: 2.2e-15. copies = 2: 4.4e-15. Raw `-lambda_min` is 0. |
| **FIDELITY with 400 shots** | Max z-score 2.48. The clipped Gram is symmetric and PSD (Cholesky of `K + 1e-9 I` succeeds). The error equals the raw `-lambda_min` (1.3e-2). |
| **FIDELITY on 11 qubits, COUNTS fallback** | `K01` = 0.9910 against exact 0.9895 (sd 0.0016). |
| **PROJECTED Gram** (gamma = 0.7) | 0.0e+00, against `v` computed from statevectors in the test. |

### Learning gates
- **Data:** 150 train / 150 test points, 2 features in `[-1, 1]^2`, learning map fmL (H, U3, PRX, ECR, SX, RZ, RY).
- **Circle and XOR** use a label margin (0.05 for the circle, 0.02 for XOR).
- **FIDELITY^2** means `fidelity_copies = 2`, the tailored power kernel `|<x~|x_m>|^4`.

| Dataset | Kernel / task | Quantum test | Classical RBF | Linear |
|---|---|---|---|---|
| circle `x0^2 + x1^2 < 0.5` | FIDELITY^2 SVM | **0.9933 acc** | 1.0000 | 0.5933 |
| circle | PROJECTED SVM (gamma 2) | **0.9867 acc** | 0.9800 | 0.6267 |
| XOR `sign(x0 x1)` | FIDELITY^2 SVM | **0.9933 acc** | 0.9867 | 0.4867 |
| XOR | PROJECTED SVM | **0.9933 acc** | 1.0000 | 0.6733 |
| `sin(1.5 x0) cos(x1) + 0.3 x0 x1` | FIDELITY^2 KRR (λ 5e-4) | **0.0050 RMSE** | 0.0017 | 0.1246 |
| same | PROJECTED KRR (λ 1e-4) | **0.0050 RMSE** | 0.0016 | 0.1458 |

- SVM uses `reg_lambda = 0.005`; `clip_psd = 1` throughout.
- The baselines are computed in the test file: RBF kernel ridge (`gamma = 2`, sign for classification) and linear ridge with bias.
- **Honesty Rule #2:** the quantum kernels match the classical RBF in classification and are 3–5x worse in regression. Linear fails both non-linear tasks.
- Train-set semantics are checked separately. With `n_train == N`, `report.error` equals the RMSE (KRR) and the misclassification rate (SVM) recomputed from the returned values.

## Disclosures

1. **Gate settings were chosen for robustness, then checked across seeds.** A sweep in a scratch harness drove two choices:
   - **FIDELITY uses `fidelity_copies = 2`.** With copies = 1, XOR scored 0.92–0.97 over dataset draws at 100/100, and KRR RMSE was about 0.035–0.038.
   - **150/150 instead of 100/100.** At 100/100, classification over 6 data seeds was 0.93–1.00, and the classical RBF itself was 0.89–1.00: every miss costs 1%, so a 0.95 gate measures data noise.

   With the final settings, all 54 gate cells pass across 9 data seeds (the committed one plus seeds 1–8): classification minimum 0.9533 (2 cells), KRR RMSE at most 0.0146. The committed test runs one seed.
2. **FIDELITY with `n_q > 10` and `shots == 0` returns NULL.** The brief specifies AVERAGES only for `n_q <= 10`, and COUNTS needs shots. I chose not to fall back silently to `EXACT_STATE`.
3. **Swap-classifier circuit structure.** Data-encoding rotations are applied as Gray-code UCRs. `PRX`/`U3` are split into Pauli rotations on the data register (identical unitaries); the test register keeps the original gates.
4. **Helstrom `report.error`** uses the backend `var` when it is finite, and otherwise `sqrt((1 - mu^2)/shots)`.
5. **Fixes before commit.**
   - The first laptop-01 run (`strike-qkernel-gcc`) failed to build: gcc `-Werror=misleading-indentation` on a test line (`if (a) destroy; next statement` on one line). This was whitespace-only and has been fixed and re-run.
   - Three of my own test expectations were wrong on the first local run and were corrected:
     - a 16-qubit SWAP case that is legal;
     - fmB's single SX;
     - check order after a sticky failure.

## Runs
- [laptop-01 gcc, first attempt (build error, see 5)](../../../../../runs/20261223T222736Z-laptop-01-strike-qkernel-gcc/summary.md)
- [laptop-01 gcc, normal + ASan+UBSan, 161/0](../../../../../runs/20261223T222757Z-laptop-01-strike-qkernel-gcc2/summary.md)
- [laptop-02 clang, normal + ASan+UBSan, 161/0](../../../../../runs/20261223T222736Z-laptop-02-strike-qkernel-clang/summary.md)
- [laptop-02 ASan re-run + root ctest 11/11, final tree](../../../../../runs/20261223T222819Z-laptop-02-strike-qkernel-root-ctest/summary.md)
- Air: clang UBSan + libgmalloc, 161/0, run locally.
