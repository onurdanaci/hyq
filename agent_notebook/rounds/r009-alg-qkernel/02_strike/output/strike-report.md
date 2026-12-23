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

---

## Re-strike 1 (answers Carbon's `03_polemos` fail at `e2e1bc0`)

All 5 blockers and 3 mediums are fixed in `alg/src/qkernel.c`. `include/hyq/*.h`, the build files and other rounds' sources are untouched.
- **Carbon's probe `alg/tests/test_polemos_qkernel.c` (unmodified): 46 hold / 0 broken** on Air (UBSan + gmalloc), laptop-01 (gcc ASan+UBSan) and laptop-02 (clang ASan+UBSan), with no sanitizer findings. Before the fix it was 33 hold / 13 broken, plus the UBSan abort.
- **My suite `test_qkernel`: 209 checks / 0 failures** on all three hosts. It was 161; 48 checks were added in `test_restrike1`, which runs last so the original gates keep their random data. Every original gate number is unchanged.

The ridge solver, the PSD clip and the SMO step below replace the descriptions in "Classical post-processing" above (KRR was Cholesky then Householder QR; the clip was `V max(L, 0) V^T`; the SMO step used a `tau` floor).

| # | Finding | Fix |
|---|---|---|
| B1 | `s->K` uninitialized when N = 1 (no pair items) | K is allocated zeroed with `K_ii = 1` in the constructor (FIDELITY and PROJECTED), so the item-less path reads `K = [1]`. |
| B2 | `qk_adjoint` looped `a < 3`: `INT32_MAX + nf` signed overflow | The shift now loops over `a < qk_nang(gate)`, where `param < nf` is validated. Unused slots are reset by a new `qk_clean` (`param = -1`, `scale = shift = 0`) on every forward, adjoint, PROJECTED copy and swap-path op, so caller garbage never reaches an emitted circuit. |
| B3 | Trap #30: KRR RMSE `(f - y)^2` and Householder `alpha * vk` | KRR runs on `y / max\|y\|`. The returned values are `f * ymax`, and the RMSE is `ymax * rmax * sqrt(mean((r / rmax)^2))`. The Householder path is gone (see B5). |
| B4 | SMO `C = 1/(2 lambda)` overflow and underflow; `qc <= 0` stall reported as converged | `C = 0.5 / lambda`; the SVM constructor rejects `lambda` when C is not finite (`lambda < 2.8e-309`). The two-variable step is the exact line minimizer `num / qc`. When `qc <= 0` it steps to the box endpoint (±Inf, then clipped) instead of LIBSVM's `tau = 1e-12` floor, which advanced only about `num / tau` per iteration at C = 5e19. `report().converged` is now 0 when SMO hits its iteration cap. |
| B5 | `qk_ridge` erases `lambda <= 1.1e-16` and has no rank check | The new solve uses the eigen-decomposition `K_tr = V diag(w) V^T`, so `c_i / (w_i + lambda)` never rounds lambda into `1 + lambda`. Let `sc = max\|w\|` and `rt = 64 n eps sc`. If `\|w_i + lambda\| <= rt` and `w_i >= -rt`, the direction is numerically null and lambda is below resolution, so that component is dropped. This is the ridgeless (pseudo-inverse) limit lambda → 0+, the same rank rule as numpy `pinv`. If `w_i ~ -lambda` for an indefinite K, the call returns `HYQ_E_NUMERIC` ("singular kernel system"). |
| M1 | Trap #32: `fmax(NaN)` in `qk_seig`, `qk_psd`, `qk_finish` | The Jacobi max uses `!(x <= mx)`, which propagates NaN. `qk_psd` and `qk_ridge` reject non-finite input and eigenvalues. GRAM error is `lmin < 0 ? -lmin : 0` after an `isfinite` check. The SMO bias bounds and the Helstrom `emax` use comparisons, not `fmin`/`fmax`. |
| M2 | Trap #31: Helstrom accepted NaN, negative or Inf `var` | Every AVERAGES reply with `var != NULL` is checked: any non-finite or negative entry gives a sticky `HYQ_E_NUMERIC`. `ref_sim` variances are never negative (Welford `m2 >= 0`, `phat` in [0, 1]), so the strict test is safe. |
| M3 | `hyq_circuit.id` repeats on a reused heap address | The id is a content hash of the feature-map ops (gate, qubits, masks, used angle slots), kind, task, `n_q`, N, nf, M and copies, plus the training X, y and w (swap classifier only, where they are compiled into the circuit), mixed with the handle address and seed. It is clamped so that it is never 0 and `tag + 2` cannot wrap. |
| NB | COUNTS key order; edge-case tests | The keys need no fix: `p_0` sums every key equal to 0, and the counts-sum check bounds each count. The edge cases (N = 1, extreme lambda and y, unused `a[]`) are now in `test_restrike1`. |

**Two further defects found while fixing B4, both needed for the C = 5e19 duplicate-row probe.**
1. **The PSD clip rebuilt K even when nothing needed clipping.** `clip_psd = 1` (the default) rebuilt `K_tr = V max(w, 0) V^T` in full. That rounded `K_ii = 1` to 0.99999999999999989 and split bit-equal entries (K02 vs K12). The clip now removes only resolvable negative eigenvalues (`w < -rt`) as the rank update `K -= sum w_k v_k v_k^T`. A K that is PSD to working precision is left bit-exact; my suite checks this, and the probe's `psd_clip_indefinite` still holds.
2. **FMA contraction broke exact cancellation.** clang contracts by default on arm64 (`-ffp-contract=on`). It turned `y_i K_ti dai + y_j K_tj daj` into an FMA, so equal `±C K` products (C = 5e19) left a residue of about 1e3, and the decision sum absorbed b into the 1.5e19 terms. The products are now separate statements (C99 never contracts across statements; gcc in `-std=c99` mode does not contract at all), and b is added after the kernel sum (`qk_dec`).
- Also: **identical feature rows give K = 1 exactly**, by the same rule as `K_ii = 1` (identical inputs prepare identical states). The simulator's `1 - O(eps)` is no longer a numerically null direction for SMO or ridge to fit. The file header documents this.

**New regression checks in `test_qkernel.c` (`test_restrike1`, identical on all hosts).**
- N = 1 GRAM (FIDELITY and PROJECTED) gives `[1]`. N = 1 KRR gives prediction 1 and RMSE 1.
- The KRR eigen solve matches Gaussian elimination on exact statevector K to 3.6e-14.
- Scaling y by 1e-200, 1e-100, 1, 1e100 and 1e200 scales predictions and RMSE exactly (to 1e-13).
- Duplicate rows with lambda = 1e-19, 1e-30 and 1e-300 give the projection fit: prediction 1.5 and RMSE sqrt(1/6).
- Rank-4 1-qubit KRR (M = 7): `\|pred(1e-9) - pred(1e-19)\| = 4e-7`, and `pred(1e-19) == pred(1e-40)` bit for bit.
- A singular indefinite `K + lambda I` returns `E_NUMERIC`. The non-singular indefinite case matches Gaussian elimination.
- SVM:

  | lambda | Result |
  |---|---|
  | 1e308 (C = 5e-309) | Margins keep their signs |
  | 1e-309 | Constructor returns NULL |
  | 3e-308 | Constructs |
  | 1e-20, with x0 == x1 under opposite labels | f = 1 exactly, train error 1/3 |
- `var` set to NaN, -0.25 or Inf gives a sticky `E_NUMERIC`; 0.01 is accepted.
- `INT32_MAX` in unused angle slots: the circuit is emitted clean.
- Circuit ids are distinct and non-zero over 8 new/destroy/new cycles.
- `clip_psd` on a singular PSD K is a bit-exact no-op.

**Test-side correction.** The Helstrom shots check bounded the standard error by `1/sqrt(shots)`. `ref_sim` reports the unbiased `4 p (1-p) / (shots - 1)`, so the true bound is `1/sqrt(shots - 1)`; the check now uses that. It surfaced when an early placement of `test_restrike1` shifted that case's random data to `<Z Z> ~ 0`. With the block moved last, the printed value is again 7.068e-3.

**Runs (re-strike 1):**
- [laptop-01 gcc, normal + ASan+UBSan, 209/0, probe 46/0](../../../../../runs/20261223T230230Z-laptop-01-restrike1-gcc/summary.md)
- [laptop-02 clang, normal + ASan+UBSan, 209/0, probe 46/0](../../../../../runs/20261223T230230Z-laptop-02-restrike1-clang/summary.md)
- [laptop-02 root ctest 11/11 (clang, Release)](../../../../../runs/20261223T230302Z-laptop-02-restrike1-ctest/summary.md)
- Air: clang UBSan + libgmalloc, suite 209/0, probe 46/0, run locally.

---

## Re-strike 2 (answers Carbon's RE-AUDIT #1 fail at `df68b0c`)

Carbon verified all 8 original findings fixed and raised one new **BLOCKER-R1**, which I accept: re-strike 1 overrode `K_ij = 1` for identical rows `x_i == x_j` on every reply. On a noisy or shot-sampled backend that replaces the measurement with a classical equality. A white-noise backend returning 0.25 would score as if it had measured 1, which violates Honesty Rule #1.

- **Fix (`qk_feed`).** The identical-row rule now applies only when the reply is exact and noiseless: `!use_counts && shots_per_entry == 0 && (flags & (EXACT | NOISELESS)) == (EXACT | NOISELESS)`. Sampled, noisy or COUNTS replies pass through untouched. The file header says so. (`K_ii = 1` is unchanged: the diagonal is never measured, it is the kernel's definition.)
- **Nits (both fixed).**
  - The swap-classifier test copies now go through `qk_clean` as well.
  - The duplicate stale `if (rc < 0)` line in the GRAM branch is removed.
- **Regression checks (4 new in `test_restrike1`).** Identical rows (pairs (1,0), (2,0), (2,1)) fed `p = {0.62, 0.3, 0.4}`:

  | Reply | K01 |
  |---|---|
  | `flags = 0` (noisy) | 0.62 |
  | `NOISELESS` only | 0.62 |
  | `EXACT \| NOISELESS` | 1 |
  | `EXACT \| NOISELESS` with `shots_per_entry = 100` | 0.62 |

  The non-identical entry K20 stays 0.3 in every case. Carbon's C = 5e19 duplicate-row probe (4a) still holds, because `ref_sim` exact replies carry `EXACT | NOISELESS`.
- **Results.**
  - `test_qkernel` gives **213 checks / 0 failures**.
  - **Carbon's probe gives 46 hold / 0 broken**, on Air (UBSan + gmalloc), laptop-01 (gcc ASan+UBSan) and laptop-02 (clang ASan+UBSan), with no sanitizer findings.
  - All gate numbers are unchanged.

**Runs (re-strike 2):**
- [laptop-01 gcc, normal + ASan+UBSan, 213/0, probe 46/0](../../../../../runs/20261223T231654Z-laptop-01-restrike2-gcc/summary.md)
- [laptop-02 clang, normal + ASan+UBSan, 213/0, probe 46/0](../../../../../runs/20261223T231654Z-laptop-02-restrike2-clang/summary.md)
- Air: clang UBSan + libgmalloc, suite 213/0, probe 46/0, run locally.
