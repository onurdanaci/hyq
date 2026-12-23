# r009 Brief — `hyq_qkernel` (Fidelity, Projected & Swap-Test Helstrom Kernels)

**Target:** `alg/src/qkernel.c`, `alg/tests/test_qkernel.c` · **ABI:** frozen `include/hyq/{core,opt,alg}.h` (`HYQ_ABI = 3`).
**Parallel safety:** touch ONLY `alg/src/qkernel.c` and `alg/tests/test_qkernel.c` (do NOT edit `alg/CMakeLists.txt`, `alg/Makefile`, `vqls.c`, `vqe.c`, `skqd.c`, `rtqkls.c`, `hhl.c`, or `include/hyq/*.h`). Zero `device.h`/`compile.h`/`sim.h` includes (even in tests). Zero banned nouns (`epanet`, `wntr`, `pump`, `molecule`, `orbital`), even in comments.

## 1. Exact Circuits for All Three Kernel Families (`fold = 1`)

- **`HYQ_KERNEL_FIDELITY (1)`:** bound $U(x_j)$ followed by reverse-order adjoint $U^\dagger(x_i)$:
  - Self-adjoint (`H, X, Y, Z, CX, CZ, SWAP, ECR`): unchanged; `S <-> SDG`.
  - **`HYQ_SX` (NOT Hermitian!):** emit `[HYQ_X(q), HYQ_SX(q)]`.
  - `RX, RY, RZ, RZZ, PAULI_ROT`: negate `shift = -angle`.
  - **`HYQ_PRX(theta, phi)`:** negate `a[0]` ONLY (`PRX(-theta, +phi)`).
  - **`HYQ_U3(theta, phi, lam)`:** negate all 3 & swap `a[1] <-> a[2]` (`U3(-theta, -lam, -phi)`).
  - Measure $|0\dots 0\rangle\langle 0\dots 0| = 2^{-n_q} \sum_S Z_S$ via `HYQ_AVERAGES` (all `.x = 0`, `n_q <= 10`; `HYQ_COUNTS` `key == 0` fallback only if `n_q > 10 && shots > 0`). Set $K_{ij} = \mathrm{clamp}(\hat{p}_0, 0, 1)^{\text{fidelity\_copies}}$, $K_{ii} = 1.0$. For `KRR`/`SVM` with `n_train < N`, skip test-vs-test pairs.
- **`HYQ_KERNEL_PROJECTED (2)`:** per sample $i$, 3 adjacent `HYQ_AVERAGES` items sharing `(feature_map, &X[i*nfeatures])` (`tail`s: `X -> H`, `Y -> SDG; H`, `Z -> NULL`, measuring $n_q$ diagonal `Z_q` observables). Set $K_{ij} = \exp(-\text{rbf\_gamma} \cdot \|v_i - v_j\|_2^2)$.
- **`HYQ_KERNEL_SWAP_CLASSIFIER (3)` + `HYQ_KERNEL_TASK_HELSTROM (3)` (Blank et al. `arXiv:1909.02611`):**
  - Qubits ($n_c = \text{fidelity\_copies} \ge 1$, $M = n_{\text{train}}$, $k_{\text{idx}} = \max(1, \lceil \log_2 M \rceil)$): `anc = 0`, `idx[0..k_idx-1]`, `data[n_c * n_q]`, `test[n_c * n_q]`, `label` ($M=2, n_c=1, n_q=1 \implies$ exact 5 qubits).
  - Tree-multiplexed $\mathrm{UCR}_Y$ prepares $\sum_{m=0}^{M-1}\sqrt{w_m}|m\rangle_{\text{idx}}$ (pad $w_m = 0$ for $m \ge M$). Run fixed gates in `feature_map` uncontrolled once on `data`, and parametric gates as $k_{\text{idx}}$-controlled Gray-code $\mathrm{UCR}$s across $m = 0 \dots 2^{k_{\text{idx}}}-1$. Encode $y_m \in \{+1, -1\} \mapsto l_m \in \{0, 1\}$ (`CX(idx_0, label)` for $M=2$ with $l_0=0,l_1=1$; general $M$: `H(label) -> UCR_Z(pi * l_m) -> H(label)`). Prepare $U(\tilde{x}_t)^{\otimes n_c}$ on `test`.
  - Apply `HYQ_H(anc)`, `CSWAP(anc, data_r, test_r)` = `CX(test, data) -> CCX(anc, data, test) -> CX(test, data)` (6-`CX` Toffoli with **`T = RZ(+M_PI/4), Tdg = RZ(-M_PI/4)`**, NOT `pi/2`!), then `HYQ_H(anc)`.
  - Measure 1 `HYQ_AVERAGES` item with single diagonal observable **$Z_{\text{anc}} Z_{\text{label}}$** (`x = 0, z = (1ULL<<anc) | (1ULL<<label), coeff = 1.0`). Identity: $\langle Z_{\text{anc}} Z_{\text{label}} \rangle \equiv \sum_{m=0}^{M-1} w_m y_m |\langle \phi(x_m)|\phi(\tilde{x}_t)\rangle|^{2 n_c}$ (exact contrast $a = 1.0$, zero post-selection).

## 2. Classical Solvers, Memory Safety & Validation

- **Memory safety:** **NEVER read `y_optional[m]` for `m >= n_train`!** Callers predicting unlabeled test rows may allocate only `n_train` labels.
- **Validation (`NULL` on error):** `!feature_map || !X_row_major || !opts`, `struct_size != sizeof(*opts)`, `nsamples == 0 || nfeatures == 0`, `(size_t)feature_map->nparams != nfeatures`, `nqubits < 1 || nqubits > 62`, invalid `(kernel_kind, task_kind)` (`SWAP_CLASSIFIER` valid **iff** `TASK_HELSTROM`; `{FIDELITY, PROJECTED}` valid with `{GRAM_ONLY, KRR, SVM}`), `fidelity_copies < 1`, `clip_psd` not `0/1`, `PROJECTED && !(rbf_gamma > 0)`, `KRR/SVM && !(reg_lambda > 0)`, `task_kind != GRAM_ONLY && (!y_optional || n_train == 0 || n_train > nsamples)`, `sample_weights != NULL` with negative/NaN or `|sum - 1.0| > 1e-6`, `SVM/HELSTROM` with `fabs(fabs(y_optional[m]) - 1.0) > 1e-9` on `m < n_train`, or total `SWAP_CLASSIFIER` qubits `> 16`.
- **PSD clip (`clip_psd == 1`):** scale-safe symmetric Jacobi eigendecomposition of train Gram $K_{\text{tr}}$ (full $K$ in `GRAM_ONLY`), clamping $\lambda_i \leftarrow \max(\lambda_i, 0.0)$.
- **KRR:** solve $(K_{\text{tr}} + \text{reg\_lambda}\, I)\alpha = y_{\text{tr}}$ via Cholesky / Householder QR.
- **Dual SMO SVM:** 2-variable Platt/Keerthi SMO on $0 \le \alpha_m \le C_{\text{svm}} = 1/(2 \cdot \text{reg\_lambda})$, $\sum_m \alpha_m y_m = 0$; output continuous margins $f(x) = \sum_m \alpha_m y_m K(x, x_m) + b$.
- Deep-copy caller data in `hyq_qkernel_new()`; thread-safe `splitmix64` circuit IDs; Trap #20 `status < 0` check before payload reads; OR flags into `report.flags`; guard `error(NULL)`.

## 3. Exact `hyq_report` Layout (`n_out = (n_train < nsamples) ? (nsamples - n_train) : n_train`)

- `GRAM_ONLY (0)`: `nvalues = nsamples * nsamples` (row-major $K$), `error = max(0.0, -lambda_min_raw)`.
- `KRR (1)`: `nvalues = n_out` ($\hat{y}$ on test slice `[n_train..nsamples-1]`, or train if `n_train == nsamples`), `error` = train RMSE.
- `SVM (2)`: `nvalues = n_out` (margins $f(\tilde{x})$), `error` = train misclassification rate.
- `HELSTROM (3)`: `nvalues = n_out` ($\langle Z_{\text{anc}} Z_{\text{label}} \rangle(\tilde{x})$), `error` = max shot std-error (`0.0` at `shots == 0`).
- All tasks: `problem_size = quantum_size = nsamples`, `converged = 1`.

## 4. Kill-Gate & Strike Deliverables

- Blank et al. 5Q `SWAP_CLASSIFIER` matches exact analytical $\sum_m w_m y_m |\langle \phi(x_m)|\phi(\tilde{x})\rangle|^{2 n_c}$ to `<= 1e-12` (`a = 1.0`, `n_c = 1, 2`, uniform & non-uniform `sample_weights`).
- `FIDELITY` (exercising `SX`, `PRX`, `U3`, `ECR` adjoints!) and `PROJECTED` KRR + SMO-SVM reach `>= 95%` test acc / `<= 0.05` test RMSE on non-linear datasets vs classical RBF/linear baselines (Honesty Rule #2).
- Pure C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`), `make -C alg test-qkernel` and `test-qkernel-asan` pass on Air, `laptop-01` (GCC ASan+UBSan), `laptop-02` (Clang ASan+UBSan); `python3 _tools/check_boundaries.py` passes.
