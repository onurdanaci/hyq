# Algorithms (`alg.h`)

Source: [alg.h](../include/hyq/alg.h). `alg.h` includes only `core.h` and `opt.h`; it never includes `device.h`, `compile.h`, or `sim.h`.

## Decision Matrix

| Algorithm | Input | Request Kind | Output (`hyq_report.values`) | Tutorial |
|---|---|---|---|---|
| `VQE` | `ansatz`, `H`, `opt` | `HYQ_AVERAGES` | `[E_best, theta_0..theta_{p-1}]` | [4.1](../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb) |
| `QAOA` | `nqubits`, diagonal `cost_H`, `opt` | `HYQ_AVERAGES` (+ opt. `HYQ_COUNTS`) | `[<H_C>, z_best, C(z_best), gamma..., beta...]` | [4.2](../wiki/jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb) |
| `HHL` | `A_pauli`, `b_prep` | `HYQ_AVERAGES` / `HYQ_COUNTS` | `[p_anc, Re(x_0), Im(x_0)..]` | [4.3](../wiki/jupyter_tutorials/03_hhl_8q_linear_system.ipynb) |
| `VQLS` | `hyq_csr A`, `b` | `HYQ_AVERAGES` | `[x_0..x_{N-1}]` | [4.4](../wiki/jupyter_tutorials/04_vqls_8q_linear_system.ipynb) |
| `RT-QKLS` | `A_pauli`, `b_prep` | `HYQ_AVERAGES` | `[Re(c_0), Im(c_0)..]` | [4.5](../wiki/jupyter_tutorials/05_rtqkls_8q_linear_system.ipynb) |
| `SKQD` | `H`, `ref_prep`, `symmetries` | `HYQ_COUNTS` | `[E_sub, dim]` | [4.6](../wiki/jupyter_tutorials/06_qkd_skqd_vqe_h2o_8q.ipynb) |
| `QKernel` | `feature_map`, `X`, opt. `y` | `HYQ_COUNTS` / `HYQ_AVERAGES` | Gram `N*N` or test predictions | [4.7](../wiki/jupyter_tutorials/07_qml_pqk_kriging_voronoi_bo.ipynb), [4.8](../wiki/jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb) |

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

### QAOA (`qaoa.h`, additive on `HYQ_ABI = 3`)

Source: [qaoa.h](../include/hyq/qaoa.h) (`r016`). Includes only `core.h` and `opt.h`; pure C99 and C++17 clean. Never includes `device.h`, `compile.h`, `sim.h`, or `cal.h`.

- Constant: `#define HYQ_QAOA_MAX_DEPTH 65536` (keeps `2 * p` and op count far from `int32` / `size_t` overflow).

| Mixer Enum | Value | Description |
|---|---:|---|
| `HYQ_QAOA_MIXER_X` | `1` | `|+>^n` init, mixer $\prod_q R_X(2\beta_\ell) = \exp(-i \beta_\ell \sum_q X_q)$ |
| `HYQ_QAOA_MIXER_XY_RING` | `2` | X-prepared `init_bitstring`, mixer over even-then-odd ring bonds `(a, b)` of $\exp(-i \beta_\ell (X_a X_b + Y_a Y_b)/2)$: conserves Hamming weight; requires `nqubits >= 2` |

```c
void     hyq_qaoa_options_init(hyq_qaoa_options *opts);
hyq_alg *hyq_qaoa_new(int32_t nqubits, const hyq_observable *cost_H,
                      const hyq_qaoa_options *opts, hyq_opt *opt);
double   hyq_qaoa_eval_cost(int32_t nqubits, const hyq_observable *cost_H, uint64_t bitstring);
```

- `hyq_qaoa_options` fields & `hyq_qaoa_options_init` defaults: `size_t struct_size`, `int32_t depth_p` (default `2`, valid `1 <= p <= HYQ_QAOA_MAX_DEPTH`; `nparams = 2 * p`, `theta = (gamma_0..gamma_{p-1}, beta_0..beta_{p-1})`), `int32_t mixer_kind` (default `HYQ_QAOA_MIXER_X`), `uint64_t init_bitstring` (default `0`; `XY_RING` initial state, ignored for `X`), `uint64_t shots_per_eval` (default `0` => exact `<H_C>` with `HYQ_FLAG_EXACT`; `> 0` => shot-sampled mean + variance), `uint64_t final_sample_shots` (default `0` => no decode; `> 0` => one `HYQ_COUNTS` item at best angles to decode best bitstring), `uint64_t seed` (default `0`; mixed into circuit ids).
- Validation & numeric guards: `cost_H` must be diagonal (every term `x == 0`, `z` bits `< nqubits`, finite `coeff`); `1 <= nqubits <= 62`; the optimizer `opt` is borrowed (never destroyed) and must ask points of dimension `2 * depth_p`. Returns `NULL` on invalid input, including `!isfinite(2 * coeff)` at construction (`alg/src/qaoa.c:442`). During `next()`/`feed()`, `!isfinite(max_sc * gamma)` or `!isfinite(2 * beta)` returns `HYQ_E_NUMERIC`.
- `hyq_qaoa_eval_cost`: computes classical $C(z) = \sum_t c_t (-1)^{\mathrm{popcount}(z \mathbin{\&} z_t)}$; returns `NAN` on invalid input (non-diagonal, out-of-range bits, non-finite coefficients, `bitstring >= 2^nqubits`, `nqubits` outside `[1, 62]`).
- `hyq_report`: `nvalues = 3 + 2 * p`:
  - `values[0]` = best expected cost `<H_C>` (identity offset included)
  - `values[1]` = best sampled bitstring as `double` (`-1.0` when `final_sample_shots == 0`; exact for `nqubits <= 53`)
  - `values[2]` = its classical cost `C(z)` (`0.0` when `final_sample_shots == 0`)
  - `values[3 .. 3+p-1]` = `gamma[0..p-1]` at the best point
  - `values[3+p .. 3+2*p-1]` = `beta[0..p-1]` at the best point
  - `error` = `0.0` (exact) or `sqrt(var)` of the best expected cost (`shots_per_eval > 0`).

### Classical Shadows (`shadows.h`, additive on `HYQ_ABI = 3`)

Source: [shadows.h](../include/hyq/shadows.h) (`r022a`). Includes only `core.h`; pure C99, no mutable global state. Implements local-Clifford (random Pauli basis) classical shadows with CSR histogram rows.

- Basis & overlap constants: `HYQ_SHADOW_X = 1`, `HYQ_SHADOW_Y = 2`, `HYQ_SHADOW_Z = 3`; `HYQ_SHADOW_MAX_QUBITS = 62`; `HYQ_SHADOW_BASES_AUTO = 0`, `HYQ_SHADOW_BASES_SHARED = 1`, `HYQ_SHADOW_BASES_INDEPENDENT = 2`.
- Measurement tails: `X -> H`, `Y -> SDG; H`, `Z -> none`. Single-shot factor: $\mu_q = 3 U_q^\dagger |b_q\rangle\langle b_q| U_q - I = (I + 3 s_q P_q)/2$, $s_q = (-1)^{b_q}$.
- Basis sampling & data (`hyq_shadow_data`, opaque, free with `hyq_shadow_data_destroy`):
  - `hyq_shadow_sample_bases(nqubits, n_snapshots, seed, bases_out)` — stateless SplitMix64 keyed on `(seed, s, q)` with rejection of `UINT64_MAX` (exact `1/3` each).
  - `hyq_shadow_from_bitstrings(...)`, `hyq_shadow_from_counts(...)` (strictly ascending keys per row, counts summing to uniform `reps`), `hyq_shadow_data_info(d, out)` (`hyq_shadow_info`), `hyq_shadow_data_bases(d)`, `hyq_shadow_data_row(d, snap_idx, nkeys, keys, counts)`, `hyq_shadow_status_text(status)`.
- Universal collector (`hyq_alg` emitting adjacent `HYQ_COUNTS` items sharing `(circuit, theta, fold)`):
  - `hyq_shadow_collect_options` defaults (`hyq_shadow_collect_options_init`): `n_snapshots = 1000`, `reps = 1`, `fold = 1`, `seed = 1`, `max_items_per_request = 1024` (`0` => all `S` in one request).
  - `hyq_shadow_collector_new`, `hyq_shadow_collector_data` (borrowed once `HYQ_DONE`), `hyq_shadow_collector_take` (ownership transfer), `hyq_shadow_collect` (`new + hyq_run + take + destroy`).
- Path (a) bare-bitstring estimators (`1 <= n <= 62`, no $2^n \times 2^n$ memory):
  - `hyq_shadow_est_options` defaults (`hyq_shadow_est_options_init`): `mom_k = 1` (median-of-means blocks `1 <= K <= S`), `alpha = 0.05` (two-sided CI level), optional `ro_u`, `ro_d` (`[nqubits]`, `ro_u[q] + ro_d[q] < 1`, sets `HYQ_FLAG_MITIGATED`).
  - `hyq_shadow_estimate` fields: `mean`, `var_mean`, `ci_low`, `ci_high`, `hits`, `flags`.
  - `hyq_shadow_estimate_pauli(d, x, z, opts, out)`, `hyq_shadow_estimate_observable(d, obs, opts, out)` (MoM over per-snapshot linear sum, never term-wise).
  - `hyq_shadow_1rdm(d, opts, bloch_xyz_out, rho1_out_opt)` (`bloch_xyz_out[3*q + {0,1,2}]`, optional 2x2 matrices).
  - `hyq_shadow_krdm(d, qubits, k, project_cptp, opts, rho_out)` (`1 <= k <= 4` distinct qubits; `project_cptp = 1` applies Smolin-Gambetta-Smith unit-trace PSD projection; `rho_out` has `2 * 4^k` interleaved `(re, im)` doubles).
- Path (b) factored 2x2 snapshots, U-statistics & dense reconstruction (path (b) CIs use `alpha = 0.05`):
  - `hyq_shadow_snapshot_factors(d, snap_idx, rep_idx, factors_2x2_out)` (`[8 * n]`).
  - `hyq_shadow_purity(d, subsys_mask, mom_k, out)` — U-statistic over distinct settings `s < t` per block (`S >= 2 * mom_k`); per-qubit trace factor `5` (same basis, same bit), `-4` (same basis, other bit), `1/2` (other basis).
  - `hyq_shadow_renyi2(d, subsys_mask, mom_k, clamp_physical, out)` — returns `hyq_shadow_renyi2_result` (`s2_bits`, `purity_raw`, `purity_used`, `was_clamped`, `purity`); `clamp_physical = 0` and `purity_raw <= 0` returns `HYQ_E_NUMERIC` (`s2_bits = +inf`).
  - `hyq_shadow_overlap(d_rho, d_sigma, subsys_mask, mom_k, shared_bases_policy, out)` — shared bases omit `s == t` and require `S_rho == S_sigma >= 2 * mom_k`.
  - `hyq_shadow_reconstruct_dense(d, subsys_qubits, n_subsys, project_cptp, rho_out)` (`1 <= n_subsys <= 10` distinct qubits).

### Hadamard-Test & SWAP-Test Primitives (`primitives.h`, additive on `HYQ_ABI = 3`)

Source: [primitives.h](../include/hyq/primitives.h) (`r022a`). Includes only `core.h`; pure C99, no mutable global state. Builds owned, content-hashed `hyq_circuit` objects (`hyq_owned_circuit`, unused angle slots scrubbed) with exact controlled-gate lowering for all 18 gates.

- Constants: `HYQ_PRIM_MAX_QUBITS = 62`; `HYQ_PRIM_BODY_ONLY = -1`, `HYQ_PRIM_REAL = 0`, `HYQ_PRIM_IMAG = 1`; `HYQ_OVERLAP_CTRL_BOTH = 0`, `HYQ_OVERLAP_CTRL_UDAG_U = 1`.
- Owned circuit handle: `hyq_owned_circuit_get(c)`, `hyq_owned_circuit_destroy(c)`, `hyq_owned_circuit_new(src, out)` (deep copy with scrubbed unused slots and content-hashed `id`).
- Generic transforms: `hyq_prim_controlled_new(U, out)` (`n + 1` qubits, control = `n`), `hyq_prim_adjoint_new(U, out)` (`n` qubits, exact $U^\dagger$).
- Hadamard tests (`n + 1` qubits, `anc = n`, measure `Z_anc`; combined circuits concatenate `theta`):
  - `hyq_prim_hadamard_pauli_new(prep, x, z, imag_part, out)` — `Re / Im <psi|P|psi>`.
  - `hyq_prim_hadamard_pauli_rot_new(prep, x, z, angle, imag_part, out)` — `Re / Im <psi|exp(-i angle/2 P)|psi>`.
  - `hyq_prim_hadamard_unitary_new(prep, U, imag_part, out)` — `Re / Im <psi|U|psi>`.
  - `hyq_prim_overlap_hadamard_new(U_a, U_b, mode, imag_part, out)` — `<X_anc> + i <Y_anc> = +<psi_a|psi_b>`.
  - `hyq_prim_matrix_element_pauli_new(U_a, U_b, x, z, imag_part, out)` — `CTRL_BOTH` body + basis tail for `Re / Im <psi_a|P|psi_b>`.
- Copy-based tests:
  - `hyq_prim_swap_test_new(U_a, U_b, out)` (`2n + 1` qubits, `<Z_{2n}> = Tr(rho sigma)`).
  - `hyq_prim_destructive_swap_new(U_a, U_b, out)` (`2n` qubits, `n <= 31`, Bell-basis parity) + `hyq_prim_destructive_swap_parity(n, nkeys, keys, counts, mean, var_mean)`.
  - `hyq_prim_multicopy_swap_new(U_a, U_b, n_copies, out)` (`2 n_copies n + 1 <= 62` qubits, `Tr(rho sigma)^n_copies`).
  - `hyq_prim_helstrom_classifier_new(U_plus, U_minus, U_test, n_copies, weight_plus, out)` (`2 n_copies n + 2 <= 62` qubits, `0 <= weight_plus <= 1`).
- One-request evaluators (`hyq_prim_eval_options`: `shots = 0`, `fold = 1`, `use_averages = 1`, `request_id = 0`; output `hyq_prim_value`: `re`, `im`, `var_re`, `var_im`, `flags`, `cost`):
  - `hyq_prim_eval_options_init`, `hyq_prim_eval_hadamard_unitary`, `hyq_prim_eval_overlap`, `hyq_prim_eval_matrix_element` (QWC groups of `O`), `hyq_prim_eval_swap_test`, `hyq_prim_eval_destructive_swap` (diagonal `HYQ_AVERAGES` when `(shots == 0 or use_averages == 1) and n <= 6`, else `HYQ_COUNTS` parity; `shots == 0` with `n > 6` returns `HYQ_E_ARG`), `hyq_prim_eval_multicopy_swap`, `hyq_prim_eval_helstrom`.

### Ansatz, Feature-Map & Extended Kernel Library (`ansatz.h`, additive on `HYQ_ABI = 3`)

Source: [ansatz.h](../include/hyq/ansatz.h) (`r022b`). Includes `core.h`, `alg.h`, `shadows.h`, and `primitives.h` only; pure C99, no mutable global state. All circuit builders return a `hyq_owned_circuit`.

- **VQE ansaetze:**
  - `HEA`: `HYQ_ROT_RY = 1`, `HYQ_ROT_RY_RZ = 2`, `HYQ_ROT_RX_RZ = 3`, `HYQ_ROT_U3 = 4`; topologies `HYQ_TOPO_LINEAR = 1`, `HYQ_TOPO_RING = 2`, `HYQ_TOPO_BRICK = 3`, `HYQ_TOPO_FULL = 4`, `HYQ_TOPO_CUSTOM = 5`. `hyq_hea_options_init`, `hyq_ansatz_hea_nparams`, `hyq_ansatz_hea_new` (defaults: `layers = 1`, `rot_kind = HYQ_ROT_RY_RZ`, `entangler_gate = HYQ_CX`, `topology = HYQ_TOPO_LINEAR`, `final_rot_layer = 1`).
  - Trap `#1` single-bond `RY-CZ`: `hyq_ansatz_ry_cz_default_bonds`, `hyq_ansatz_ry_cz_new(nqubits, nbonds, init_bitstring, out)`.
  - Number-preserving fabrics (`arXiv:2104.05695`): `HYQ_NP_QUBIT_GIVENS = 1`, `HYQ_NP_SPIN_ADAPTED_QNP = 2` (interleaved, even `n >= 4`); `hyq_ansatz_np_fabric_nparams`, `hyq_ansatz_np_fabric_new`.
  - Jordan-Wigner `UCCSD`: `HYQ_SPIN_INTERLEAVED = 1`, `HYQ_SPIN_BLOCKED = 2`; `HYQ_UCCSD_SPIN_CONSERVING = 1`, `HYQ_UCCSD_SINGLET = 2`; `hyq_uccsd_options_init` (defaults: `spin_order = INTERLEAVED`, `variant = SPIN_CONSERVING`, `trotter_steps = 1`, `trotter_order = 1`, `hf_override = 0`), `hyq_ansatz_uccsd_nparams`, `hyq_ansatz_uccsd_new`.
- **Feature maps:** `HYQ_FMAP_ANGLE = 1`, `HYQ_FMAP_REUPLOAD = 2`, `HYQ_FMAP_ZZ = 3`, `HYQ_FMAP_IQP = 4`, `HYQ_FMAP_PAULI = 5`. `hyq_fmap_spec_init`, `hyq_fmap_npairs`, `hyq_fmap_nfeatures_expanded`, `hyq_fmap_nparams`, `hyq_fmap_expand_features` (required for bilinear pair features in `ZZ`, `IQP`, and 2-letter `PAULI`), `hyq_fmap_new`.
- **Extended kernel runner (`hyq_qkernel_ext_new`):** modes `HYQ_QKERNEL_EXT_ADJOINT = 1`, `HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP = 2`, `HYQ_QKERNEL_EXT_SWAP_TEST = 3`, `HYQ_QKERNEL_EXT_PQK_EXACT = 4`, `HYQ_QKERNEL_EXT_PQK_SHADOW = 5`, `HYQ_QKERNEL_EXT_HELSTROM = 6`. Defaults (`hyq_qkernel_ext_options_init`): `clip_psd = 1`, `fidelity_copies = 1`, `rdm_order = 1`, `mom_k = 1`, `rbf_gamma = 1.0`, `reg_lambda = 1e-3`, `n_snapshots = 1000`, `shadow_reps = 1`, `seed = 1`.
- **Helpers & QAOA / VQLS ansatz:**
  - `hyq_prep_bitstring_new(nqubits, mask, out)`.
  - `hyq_prep_amplitudes_new(nqubits, vec, is_complex, out)` (Mottonen Gray-code tree, `1 <= nqubits <= 16`).
  - `hyq_trotter_circuit_new(nqubits, H, dt, steps, order, out)` (order `1` or symmetric Strang order `2`).
  - `hyq_qaoa_ansatz_options_init`, `hyq_ansatz_qaoa_new` (mixers `HYQ_QAOA_ANSATZ_MIXER_X = 1`, `XY_RING = 2`, `XY_CUSTOM = 3`, `WARM_START = 4`).
  - `hyq_vqls_ansatz_new(A, b, custom_ansatz, opts)` (caller real-valued ansatz using `H, X, Z, CX, CZ, SWAP, RY`, each param once with `scale +-1`).

### Excited-State Algorithms & GEVP (`excited.h`, additive on `HYQ_ABI = 3`)

Source: [excited.h](../include/hyq/excited.h) (`r023b`). Includes `core.h`, `opt.h`, and `primitives.h` only; pure C99, no mutable global state.

- **Overlap modes:** `HYQ_EXCITED_OVERLAP_ADJOINT = 1` ($n$ qubits), `HYQ_EXCITED_OVERLAP_DESTRUCTIVE_SWAP = 2` ($2n$ qubits), `HYQ_EXCITED_OVERLAP_SWAP_TEST = 3` ($2n+1$ qubits).
- **`GEVP` (`hyq_gevp_solve_hermitian`):** solves $H c = E S c$ after Hermitizing and scaling `S` (`smax`) and `H` (`hmax`). Threshold $\tau = \max(\text{sv\_tol}, 10^{-12}) \cdot \text{sigmax}$ (`sigmax = max |sigma_a|`); any $\sigma_a < -\tau$ or zero kept rank returns `HYQ_E_NUMERIC`. Residual accumulated in units of $q_s = \max(h_{\max}, s_{\max} |E|)$.
- **`QSE` (`hyq_qse_new`, `hyq_qse_options`):** subspace `span{E_i |psi>}` in one request over distinct non-identity product Paulis (`QWC` cliques when `group_commuting = 1`; `fold = 1` default, Trap `#9`). Report `values = [E_0..E_{k-1}, sigma_0..sigma_{k-1}]`; `sigma_m` is a scaled 2-norm first-order shot std-error.
- **`NO-QKD` (`hyq_noqkd_new`, `hyq_noqkd_options`):** subspace `span{U_i(theta_i)|0>}` ($n \le 61$). Diagonal $H_{ii}$ on $n$ qubits; off-diagonal $S_{ij}, H_{ij}$ ($i < j$) via one $(n+1)$-qubit `HYQ_OVERLAP_CTRL_BOTH` Hadamard body per pair with ancilla `X`/`Y` tails. Shares `hyq_qse_diagnostics(alg, &kept_rank, &cond_s)`.
- **`VQD` (`hyq_vqd_new`, `hyq_vqd_options`):** minimizes $\langle H \rangle + \sum_{j<k} \beta_j |\langle \psi(\theta)|\psi(\theta_j^*)\rangle|^2$ using borrowed `optimizers_optional` or internal `default_opt_kind` (`1=COBYLA`, `2=SPSA`, `3=CMAES`), extended by `grad.h` (`5..8`). Report `values = [E_0..E_{K-1}, theta_0*..]` with **unpenalized** re-measured $E_k$; `hyq_vqd_max_overlap(alg, &out)` reports final max off-diagonal fidelity.
- **`SSVQE` (`hyq_ssvqe_new`, `hyq_ssvqe_options`):** single borrowed optimizer minimizes $\sum_k w_k \langle x_k | U^\dagger H U | x_k \rangle$ with strictly decreasing $w_k > 0$. Report `values = [E_0..E_{K-1}, theta*]`.

### QNG, VarQITE & Shadow-Pool ADAPT-VQE (`adaptive.h`, additive on `HYQ_ABI = 3`)

Source: [adaptive.h](../include/hyq/adaptive.h) (`r023c`). Includes `core.h`, `opt.h`, `shadows.h`, and `primitives.h` only; pure C99, no mutable global state.

- **Metric modes (`hyq_qng_options`):** `HYQ_METRIC_DIAG = 1` ($O(P)$, 1-shift diagonal), `HYQ_METRIC_BLOCK_DIAG = 2` ($O(\text{layers})$, qubit-disjoint ASAP layer covariance; `QNG` default), `HYQ_METRIC_FULL = 3` ($O(P^2)$, 4-shift overlap Hessian; `VarQITE` default).
- **Untied lowering & update (`hyq_qng_new`, `hyq_varqite_new`):** lowers active parameterized occurrences (`RX`, `RY`, `RZ`, `RZZ`, `PAULI_ROT`, `PRX -> RZ(-a1); RX(a0); RZ(+a1)`, `U3 -> RZ(a2); RY(a0); RZ(a1)`) to single Pauli rotations. Measures $E_k$, parameter-shift $\nabla E_k$, and $g_k$ in one request, then solves $(g_{\text{PSD}} + \lambda I)\Delta\theta = -\alpha \nabla E$ with $\alpha = \eta$ (`QNG`) or $\alpha = \Delta\tau / 2$ (McLachlan `VarQITE`). Report `values = [E_final, theta_final...]`; `hyq_qng_trajectory(alg, &nsteps, &energies)`.
- **`ShadowAdapt` (`hyq_shadow_adapt_new`, `hyq_shadow_adapt_options`):** grows from a parameter-free `ref_circuit` over a pool of pairwise-commuting Hermitian Pauli sums $A_k$. Precomputes $C_k = (i/2)[A_k, H]$ via exact mod-4 Pauli algebra; screens all $M$ gradients per macro-step in one `HYQ_COUNTS` classical-shadow batch (keyed on `seed ^ m`, Trap `#8`, `mom_k` MoM, optional `ro_u`/`ro_d`) or one exact `HYQ_AVERAGES` item (`use_exact_gradients = 1`). Inner optimizers: `HYQ_ADAPT_INNER_{COBYLA,SPSA,CMAES,QNG}` (`1..4`), extended by `grad.h` (`5..9`). Accessors: `hyq_shadow_adapt_circuit`, `hyq_shadow_adapt_history`.

### Circuit-Aware Gradients, Rotosolve, `QN-SPSA` & `GradVQE` (`grad.h`, additive on `HYQ_ABI = 3`)

Source: [grad.h](../include/hyq/grad.h) (`r025b`). Includes `core.h`, `opt.h`, `opt_ext.h`, and `primitives.h` only; pure C99, no mutable global state.

- Constants & enums: `HYQ_GRAD_MAX_DEGREE = 64`; `HYQ_GRAD_METRIC_{NONE,DIAG,BLOCK_DIAG,FULL}` (`0..3`); `HYQ_GRAD_OVERLAP_{ADJOINT,DESTRUCTIVE_SWAP,SWAP_TEST}` (`1..3`); `HYQ_PSR_{STRICT,FALLBACK_FD}` (`0`, `1`).
- Spectrum inspection: `hyq_inspect_param_spectrum(c, out)` fills `hyq_param_spectrum` (`32` B LP64: `n_occurrences`, `fourier_degree`, `is_commensurate`, `base_scale`, `max_abs_scale`).
- One-request evaluators (`hyq_grad_eval_options_init`, `hyq_grad_eval_info` `64` B LP64):
  - `hyq_eval_psr_gradient(ansatz, H, theta, backend, opts, info, grad, grad_var)` — exact untied Pauli-rotation PSR (`1 + 2U` items).
  - `hyq_eval_fubini_study(ansatz, theta, backend, opts, info, metric)` — `DIAG`/`BLOCK_DIAG`/`FULL` metric (`1/4 Cov`).
- Bridges & runners:
  - `hyq_psr_opt_new(c, inner, opts)` (`hyq_psr_opt_options`: Wierichs `2R_p`-shift bridge; `HYQ_PSR_STRICT` rejects incommensurate parameters with `NULL`, Trap `#52`).
  - `hyq_rotosolve_opt_new(c, x0, opts)` (`hyq_rotosolve_options`: 3-point cosine at `R_p = 1`, degree-`R_p` DFT with `64R` cell scan + Newton/bisection at `R_p >= 2`; sticky noise & fatal-error flags).
  - `hyq_qnspsa_new(ansatz, H, theta0, opts)` + `hyq_qnspsa_trajectory` (`hyq_qnspsa_options`: Gacon et al. 2021 `O(1)` 2-energy + 4-overlap request/step, fixed `metric_c = 0.01`, `reg_lambda = 1e-3`, optional `blocking`).
  - `hyq_grad_vqe_new(ansatz, H, grad_opt, opts)` + `hyq_grad_vqe_trajectory` (`hyq_grad_vqe_options`: exact untied PSR + optional Fubini-Study preconditioning `metric_kind`).
- Extended enum codes (zero struct layout change): `HYQ_ADAPT_INNER_{LBFGS_PSR,ADAM_PSR,ROTOSOLVE,SPSA2,QNSPSA}` (`5..9`), `HYQ_VQD_OPT_{LBFGS_PSR,ADAM_PSR,ROTOSOLVE,SPSA2}` (`5..8`).

### Dissipative Quantum Eigensolver (`dqe.h`, additive on `HYQ_ABI = 3`)

Source: [dqe.h](../include/hyq/dqe.h) (`r026a`). Full symbol/offset reference: [dissipative-quantum-eigensolver.md](dissipative-quantum-eigensolver.md). Includes `core.h` and `primitives.h` only; pure C99, zero mutable global state.

- **Mode A (`hyq_dqe_lindblad_new`, `hyq_dqe_lindblad_circuit_new`, `hyq_dqe_lindblad_options` `128 B` LP64):** Ding–Chen–Lin (2024) quadrature-filtered single-ancilla Lindblad cooling (`HYQ_DQE_FILTER_{ERF,GAUSSIAN}`, `HYQ_DQE_SPLIT_{FIRST,STRANG}`, dimensionless `dq_wval`, `eta = sqrt(tau)/m_G`, auto ERF `a = max(2*||H_nid||_1, 1.5*Delta)`).
- **Mode B (`hyq_dqe_local_new`, `hyq_dqe_local_circuit_new`, `hyq_dqe_local_options` `88 B` LP64):** Cubitt (2023) zero-Trotter-error `3`-op weak-measurement local-projector cooling (`HYQ_DQE_KICK_{CYCLE_SUPPORT,FIRST_QUBIT}`, `strength`, `cooling_decay`).
- **Evaluation & accessors:** `hyq_dqe_eval_round` (checks `backend->abi == HYQ_ABI`, `cooled_circuit`, finite `cost.seconds >= 0.0`), `hyq_dqe_history`, `hyq_dqe_circuit` (`-1` => lowest-energy evaluated checkpoint). `measure_ancilla_jumps` defaults to `0` (`1` is refused by `ReadoutFix(n_sys)` because wire `N - 1 >= n_sys` lies outside the `n_sys` corrected qubits).

### Circuit Cutting & Entanglement Forging (`cut.h`, additive on `HYQ_ABI = 3`)

Source: [cut.h](../include/hyq/cut.h) (`r027a`). Full symbol/offset reference: [circuit-cutting-and-forging.md](circuit-cutting-and-forging.md). Includes `core.h`, `opt.h`, and `primitives.h` only; pure C99, zero mutable global state; `22` exports, `7` zero-pad LP64 structs (`72/80/48/80/88/104/72 B`).

- **Track (a) IBM Entanglement Forging (`alg/src/forge.c`):** `hyq_forge_hop_ansatz_nparams`, `hyq_forge_hop_ansatz_new`, `hyq_forge_prep_phi_circuit_new`, `hyq_forge_solve_lambdas_jacobi`, `hyq_forge_eval_energy`, `hyq_forge_vqe_new`, `hyq_forge_vqe_lambdas`. Supports `SCHRODINGER` (`ENTANGLING` & `4^d` `PRODUCT`) and stratified `HEISENBERG` Born transitions (`H7`, `SM.6` per-step `copysamples`), asymmetric `bitstrings_B_optional` (`H3`), distinctness checks (`H8`), and `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS`.
- **Track (b) Leiden Multi-Block Gate Cutting (`alg/src/cut.c`):** `hyq_cut_auto_partition`, `hyq_cut_plan_{new,destroy,inspect,subcircuit_new}`, `hyq_cut_eval_observable` (`App. A` `0`-Toffoli Hadamard tests), `hyq_cut_eval_matrix_element` (`CTRL_BOTH`, `H6`), `hyq_cut_check_trace_psd` (`104 B` `hyq_cut_psd_report`, `H4`), `hyq_cut_vqe_new`, `hyq_cut_block_vqe_new`, `hyq_cut_block_vqe_trajectory` (`SUB`/`SIGN`/`HOMOTOPY`; `INNER_OPT_COBYLA` is a batched compass TR search).
- **Multi-backend mux:** `hyq_cut_mux_backend_new` (`H1`/`H2`) routes whole contiguous `(circuit, theta, fold)` body groups into `mux_t` deep-copy arenas with checked summed `quote()` and `HYQ_E_UNSUPPORTED` on over-width items.
