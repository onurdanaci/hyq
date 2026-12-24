# Algorithms (`alg.h`)

Source: [alg.h](../include/hyq/alg.h). `alg.h` includes only `core.h` and `opt.h`; it never includes `device.h`, `compile.h`, or `sim.h`.

## 1. Shared Input Structs

### `hyq_csr` (LP64: `40` bytes)

Compressed Sparse Row real matrix for general linear systems $Ax = b$:

| Field | Type | Notes |
|---|---|---|
| `nrows` | `size_t` | Number of rows |
| `ncols` | `size_t` | Number of columns |
| `row_ptr` | `const size_t *` | `[nrows + 1]` non-decreasing, starting at `0` |
| `col_ind` | `const int32_t *` | `[row_ptr[nrows]]` |
| `values` | `const double *` | `[row_ptr[nrows]]` |

### `hyq_symmetry_rule` (LP64: `16` bytes)

| Field | Type | Notes |
|---|---|---|
| `mask` | `uint64_t` | Bitmask selecting qubits |
| `popcount` | `int32_t` | Keep bitstrings `b` where `popcount(b & mask) == popcount` |
| `reserved` | `int32_t` | Reserved |

## 2. Algorithm Options & Constructors

### VQE (`hyq_vqe_options`, LP64: `32` bytes)

```c
void     hyq_vqe_options_init(hyq_vqe_options *opts);
hyq_alg *hyq_vqe_new(const hyq_circuit *ansatz, const hyq_observable *H,
                     hyq_opt *opt, const hyq_vqe_options *opts);
```

- Fields & `hyq_vqe_options_init` defaults: `size_t struct_size`, `uint64_t shots_per_group` (default `0` => direct `<H>`, sets `HYQ_FLAG_EXACT`), `int32_t group_commuting` (default `1` => group QWC Pauli cliques via tail circuits), `uint64_t seed` (default `0`).
- `hyq_report`: `nvalues = 1 + nparams` (`values[0]` = best energy, `values[1..nparams]` = best `theta`); `error` = `0.0` when `shots_per_group == 0`, else `sqrt(max(0.0, var_best))` (shot std-error of best energy); `problem_size = quantum_size = 2^nqubits`.
- Classical controls in acceptance/examples: exact diagonalization (`E0`), untrained optimizer at same budget (`sigma0=1e-12`), uniform random draws at equal eval budget.

### VQLS (`hyq_vqls_options`, LP64: `56` bytes)

```c
void     hyq_vqls_options_init(hyq_vqls_options *opts);
hyq_alg *hyq_vqls_new(const hyq_csr *A, const double *b, const hyq_vqls_options *opts);
```

- Fields & `hyq_vqls_options_init` defaults: `size_t struct_size`, `uint64_t shots_per_setting` (default `0`), `int32_t ansatz_bonds` (default `0` => `4` on 3Q, `9` on 4Q), `int32_t max_iters` (default `40`), `int32_t refine_passes` (default `0`; iterative residual refinement passes), `int32_t purify_state` (default `1` => leading eigenvector of reconstructed `R`), `double gn_damping` (default `1e-2`), `double tol` (default `1e-6`), `uint64_t seed` (default `1`). Matrix `A` must be square with `1 <= nrows == ncols <= 1024`.
- `hyq_report`: `nvalues = A.nrows` (solution vector `x`); `error = ||Ax - b||_2 / ||b||_2`; `converged = (error <= tol)`; `problem_size = quantum_size = A.nrows`.
- Classical controls in acceptance/examples: Gaussian elimination exact `A^-1 b`, untrained (`max_iters = 0`) single and equal-circuit repeated draws.

### SKQD (`hyq_skqd_options`, LP64: `56` bytes)

```c
void     hyq_skqd_options_init(hyq_skqd_options *opts);
hyq_alg *hyq_skqd_new(const hyq_observable *H, const hyq_circuit *ref_prep,
                      const hyq_skqd_options *opts);
```

- Fields & `hyq_skqd_options_init` defaults: `size_t struct_size`, `int32_t krylov_dim` (`K`, default `6`), `int32_t trotter_steps` (steps per `dt`, default `2`), `double dt` (default `0.25`), `uint64_t shots_per_step` (default `1000`), `size_t nsymmetries` (default `0`), `const hyq_symmetry_rule *symmetries` (default `NULL`), `uint64_t seed` (default `0`).
- `hyq_report`: `nvalues = 2` (`values[0]` = lowest subspace energy, `values[1]` = discovered subspace dimension); `error = ||H psi - E psi||_2`; `problem_size = quantum_size = 2^nqubits`.
- Classical controls in acceptance/examples: exact subspace diagonalization, reference determinant alone, reference + `(dim - 1)` random symmetry-matched bitstrings.

### RT-QKLS (`hyq_rtqkls_options`, LP64: `56` bytes)

```c
void     hyq_rtqkls_options_init(hyq_rtqkls_options *opts);
hyq_alg *hyq_rtqkls_new(const hyq_observable *A_pauli, const hyq_circuit *b_prep,
                        const hyq_rtqkls_options *opts);
```

- Fields & `hyq_rtqkls_options_init` defaults: `size_t struct_size`, `int32_t krylov_dim` (`K`, default `6`), `int32_t trotter_steps` (default `2`), `double dt` (default `0.25`), `double svd_reg_cutoff` (default `1e-3`; singular-value threshold on overlap matrix `S`), `int32_t assume_toeplitz` (default `0`; `1` => `O(K)` overlaps, `0` => full `O(K^2)` noisy overlaps), `uint64_t shots_per_circuit` (default `0`), `uint64_t seed` (default `1`).
- `hyq_report`: `nvalues = 2 * krylov_dim` (`c_k = values[2*k] + i * values[2*k + 1]`); `error` = estimated Krylov normal-equation relative residual `||Ax - b|| / ||b||` (subject to Trap #32 downward shot bias); `problem_size = quantum_size = 2^nqubits`.
- Classical controls in acceptance: exact classical Krylov projection (`expm(-i A k dt) b`), equal-dimension random complex subspace least-squares residual.

### HHL (`hyq_hhl_options`, LP64: `48` bytes)

```c
void     hyq_hhl_options_init(hyq_hhl_options *opts);
hyq_alg *hyq_hhl_new(const hyq_observable *A_pauli, const hyq_circuit *b_prep,
                     const hyq_hhl_options *opts);
```

- Fields & `hyq_hhl_options_init` defaults: `size_t struct_size`, `int32_t clock_qubits` (`m` QPE phase bits, default `4`), `int32_t trotter_steps` (default `4`), `double evolution_time` (`t0`, default `1.0`; signed-QPE Nyquist condition $|\lambda|_{\max} t_0 \le \pi$), `double inv_scale_c` (default `0.1`; $C \le \min |\lambda|$ for $\arcsin(C / \tilde{\lambda})$), `uint64_t shots` (default `0`), `uint64_t seed` (default `1`).
- `hyq_report`: `nvalues = 1 + 2 * 2^nqubits` (`values[0]` = ancilla `|1>` survival probability; `values[1 + 2*i]`, `values[2 + 2*i]` = `Re(x_i)`, `Im(x_i)` of normalized post-selected state with largest-magnitude entry phase-fixed real positive); `error = max(0.0, 1.0 - lambda_max(rho_post))` (tomographic impurity of reconstructed post-selected density matrix); `problem_size = quantum_size = 2^nqubits`.
- Classical controls in acceptance: exact `A^-1 b` solve, no-inversion control (fidelity of `|b>` itself against exact `x`).

### QKernel (`hyq_qkernel_options`, LP64: `72` bytes)

#### Enums (`alg.h`)

| Enum Group | Name | Value | Meaning |
|---|---|---:|---|
| `kernel_kind` | `HYQ_KERNEL_FIDELITY` | `1` | Gram $K_{ij} = \lvert\langle 0 \vert U^\dagger(x_i) U(x_j) \vert 0 \rangle\rvert^2$, `O(N^2)` |
| `kernel_kind` | `HYQ_KERNEL_PROJECTED` | `2` | RBF over 1-local `<X_q, Y_q, Z_q>(x_i)`, `O(N)` |
| `kernel_kind` | `HYQ_KERNEL_SWAP_CLASSIFIER` | `3` | Blank et al. (arXiv:1909.02611) `n`-copy swap-test Helstrom `<Z_a Z_l>` |
| `task_kind` | `HYQ_KERNEL_TASK_GRAM_ONLY` | `0` | Gram matrix only |
| `task_kind` | `HYQ_KERNEL_TASK_KRR` | `1` | Kernel Ridge Regression in C |
| `task_kind` | `HYQ_KERNEL_TASK_SVM` | `2` | Dual SMO SVM binary classifier in C |
| `task_kind` | `HYQ_KERNEL_TASK_HELSTROM` | `3` | Direct `sign(<Z_a Z_l>)` classification without post-selection |

```c
void     hyq_qkernel_options_init(hyq_qkernel_options *opts);
hyq_alg *hyq_qkernel_new(const hyq_circuit *feature_map, const double *X_row_major,
                         size_t nsamples, size_t nfeatures, const double *y_optional,
                         const hyq_qkernel_options *opts);
```

- Fields & `hyq_qkernel_options_init` defaults: `size_t struct_size`, `int32_t kernel_kind` (default `HYQ_KERNEL_FIDELITY` = `1`), `int32_t task_kind` (default `HYQ_KERNEL_TASK_GRAM_ONLY` = `0`), `int32_t fidelity_copies` (`n >= 1`, default `1`), `int32_t clip_psd` (default `1` => project noisy Gram matrix onto PSD cone), `double rbf_gamma` (default `1.0`; for `HYQ_KERNEL_PROJECTED`), `double reg_lambda` (default `1e-3`; KRR ridge or `1 / (2 C_svm)`), `const double *sample_weights` (default `NULL` => uniform `1/M`), `uint64_t shots_per_entry` (default `0` => exact kernel, `HYQ_FLAG_EXACT`), `size_t n_train` (default `0`; first `n_train` rows train, remaining test), `uint64_t seed` (default `1`).
- Valid pairings: `HYQ_KERNEL_SWAP_CLASSIFIER` strictly with `HYQ_KERNEL_TASK_HELSTROM`; `HYQ_KERNEL_FIDELITY` / `HYQ_KERNEL_PROJECTED` with `GRAM_ONLY`, `KRR`, or `SVM`. `1 <= n_train <= nsamples` and `y_optional != NULL` are required for `KRR`, `SVM`, and `HELSTROM`.
- `hyq_report` (`problem_size = quantum_size = nsamples`):
  - `HYQ_KERNEL_TASK_GRAM_ONLY`: `nvalues = nsamples * nsamples` (row-major $N \times N$ Gram matrix $K$, PSD-clipped if `clip_psd == 1`); `error = max(0.0, -lambda_min(K_raw))`.
  - `HYQ_KERNEL_TASK_KRR` / `HYQ_KERNEL_TASK_SVM`: `nvalues = (n_train < nsamples) ? (nsamples - n_train) : n_train` (predictions on test split, or training rows if `n_train == nsamples`); `error` = training RMSE (`KRR`) or training misclassification rate (`SVM`).
  - `HYQ_KERNEL_TASK_HELSTROM`: `nvalues = (n_train < nsamples) ? (nsamples - n_train) : n_train` (`<Z_anc Z_label>` expectations); `error` = max per-point shot std-error (`0.0` if `shots_per_entry == 0`).
- Classical controls in acceptance/examples: exact stdlib Gram + KRR, classical RBF KRR/SVM, linear KRR/SVM, 1-NN, and majority-class accuracy.
