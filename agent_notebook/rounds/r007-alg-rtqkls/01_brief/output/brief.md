# r007 Brief — `hyq_rtqkls` (Real-Time Quantum Krylov Linear Solver)

**Target:** `alg/src/rtqkls.c`, `alg/tests/test_rtqkls.c` · **ABI:** frozen `include/hyq/{core,opt,alg}.h` (`HYQ_ABI = 3`).
**Parallel safety:** touch ONLY `alg/src/rtqkls.c` and `alg/tests/test_rtqkls.c` (do NOT edit `alg/CMakeLists.txt`, `alg/Makefile`, `vqls.c`, `vqe.c`, `skqd.c`, `hhl.c`, `qkernel.c`, or `include/hyq/*.h`). Zero `device.h`/`compile.h`/`sim.h` includes (even in tests). Zero banned nouns (`epanet`, `wntr`, `pump`, `molecule`, `orbital`), even in comments.

## 1. Krylov Basis & Exact Semigroup Hadamard-Test Circuits

- Basis: $|\psi_k\rangle = U_1^k |b\rangle \approx e^{-i k \Delta t A} |b\rangle$ for $k = 0, \dots, K - 1$ (`anc = n`, total qubits `n + 1 <= 63`). Because $|\psi_0\rangle = |b\rangle$ has zero Trotter error, $\langle \psi_j | b \rangle = S_{j,0}$ needs zero extra circuits.
- Merge duplicate `(x, z)` terms in `A_pauli` into $A = c_0 I + \sum_{t=1}^{M'} c_t P_t$. Let $\tau = \text{dt} / \text{trotter\_steps}$.
- For pair $(j, k)$ with $0 \le j \le k < K$, prepare $|\Phi_{jk}\rangle = \frac{1}{\sqrt{2}}(|0\rangle_{\text{anc}} |\psi_j\rangle + |1\rangle_{\text{anc}} |\psi_k\rangle)$:
  1. `b_prep` on `0 .. n-1`.
  2. Uncontrolled $U_1^j$ ($j \cdot \text{trotter\_steps}$ slices; each non-identity $P_t$ emits `HYQ_PAULI_ROT` with `a[0].shift = +2.0 * tau * c_t` on `(pt.x, pt.z)`). Reject `!isfinite(o->a[0].shift)` with `NULL`.
  3. `HYQ_H(anc)`.
  4. Controlled $\mathrm{Ctrl}_1(U_1^{k-j})$ ($(k - j) \cdot \text{trotter\_steps}$ slices):
     - For each non-identity $P_t$, emit 2 `HYQ_PAULI_ROT`s (`|1><1| = (I - Z)/2`, `exp(-i a/2 Q)`):
       - `(pt.x, pt.z)` with `a[0].shift = +tau * c_t`
       - `(pt.x, pt.z | (1ULL << anc))` with `a[0].shift = -tau * c_t`
     - **Identity term $c_0 \ne 0$:** controlled $e^{-i(k-j)\Delta t c_0 I}$ is a relative phase on $|1\rangle_{\text{anc}}$ — emit one `HYQ_RZ(-(k - j) * dt * c_0, anc)`. Reject `!isfinite`.
- `assume_toeplitz == 1`: evaluate ONLY the $K$ pairs $(0, d)$ ($d = 0 \dots K-1$), fill $O_{j,k} = O_{0, k-j}$ ($k \ge j$), $O_{k,j} = O_{j,k}^*$.
- `assume_toeplitz == 0`: evaluate all $K(K+1)/2$ upper-triangular pairs $(j, k)$ ($0 \le j \le k < K$). ($S_{jj} \equiv 1$.)

## 2. Measurements (QPU-Honest, ZNE Off)

- Verified signs ($Y = -i|0\rangle\langle 1| + i|1\rangle\langle 0|$):
  $$\mathrm{Re}\langle \psi_j | O | \psi_k \rangle = +\langle \Phi_{jk} | (X_{\text{anc}} \otimes O) | \Phi_{jk} \rangle, \qquad \mathrm{Im}\langle \psi_j | O | \psi_k \rangle = +\langle \Phi_{jk} | (Y_{\text{anc}} \otimes O) | \Phi_{jk} \rangle.$$
- Always set `fold = 1` (ZNE degrades noisy Krylov solvers, Trap #9).
- `shots_per_circuit == 0`: 1 `HYQ_AVERAGES` item per pair (`tail = NULL`, `shots = 0`), measuring `Re/Im` of $I$, $A$, and $A^2$.
- `shots_per_circuit > 0`: do **NOT** send unrotated `X_anc x P_t` with `tail = NULL` (triggers `HYQ_FLAG_SYNTHETIC_SHOTS`). Group system Pauli terms ($A$ and $A^2$) into $C$ QWC cliques and emit `2 * C` adjacent `HYQ_AVERAGES` items sharing body `Phi_{jk}` with basis-rotation `tail`s (`H(anc)` for `Re`, `SDG(anc); H(anc)` for `Im`, plus `H` / `SDG; H` on system `X`/`Y` qubits; `X_anc x I` rides in clique 0) and diagonal `.x = 0` observables.

## 3. $A^2$ Normal-Equations Solve & Exact Full-Space Residual

- Precompute Hermitian $A^2 = \sum_{[P_a, P_b]=0} c_a c_b \eta_{ab} P_{a \oplus b}$ ($\eta_{ab} \in \{\pm 1\}$; anti-commuting pairs cancel) and measure $M_{jk} = \langle \psi_j | A^2 | \psi_k \rangle$ alongside $S_{jk}$ and $H_{jk} = \langle \psi_j | A | \psi_k \rangle$ on the same `Phi_{jk}` circuits. *(Avoids indefinite-$A$ Galerkin singularity and fake-zero Galerkin residuals!)*
- Symmetrize $S \leftarrow \frac{1}{2}(S + S^\dagger)$, $M \leftarrow \frac{1}{2}(M + M^\dagger)$. Complex Hermitian eigendecompose $S = U \Sigma U^\dagger$ (scale by `max|S|` first — Trap #30); retain modes with $\sigma_\alpha > \max(\text{svd\_reg\_cutoff}, 10^{-12}) \cdot \sigma_{\max}$ to form $W_{:,\alpha} = \sigma_\alpha^{-1/2} u_\alpha$.
- Solve PSD normal equations $(W^\dagger M W) y = W^\dagger h_0$ ($h_{0,j} = H_{j,0}$, thresholding eigenvalues of $W^\dagger M W$ at `svd_reg_cutoff * max_eig`), set $c = W y \in \mathbb{C}^K$. Return `HYQ_E_NUMERIC` if no valid modes or non-finite values.
- Exact full-space relative residual (no classical $A^{-1}b$ peek):
  $$\text{report.error} = \sqrt{\max\!\big(0.0,\; \mathrm{Re}(c^\dagger M c) - 2\,\mathrm{Re}(c^\dagger h_0) + 1.0\big)}.$$

## 4. ABI Contract, Validation & Shared Hardening

- Deep-copy `A_pauli` and `b_prep` in `hyq_rtqkls_new()`. Use non-zero thread-safe `hyq_circuit.id` via `splitmix64((uint64_t)(uintptr_t)self ^ tag ^ seed) + slot` (no static counters).
- Validate (`NULL` on error): `!A_pauli || !b_prep || !opts`, `struct_size != sizeof(*opts)`, `n < 1 || n > 62`, `b_prep->nparams != 0`, `nterms == 0`, out-of-range/NaN/Inf terms or angles, `krylov_dim < 1`, `trotter_steps < 1`, `!(dt > 0) || !isfinite(dt)`, `!(svd_reg_cutoff >= 0) || !isfinite(svd_reg_cutoff)`, `assume_toeplitz` not `0/1`.
- In `feed()`: check `res->status >= 0` before reading payload pointers (Trap #20), reject `shots > 0 && !res->mean`, check finiteness before solve, OR consumed `res->flags` into `report.flags`. Guard `error(NULL)`.
- `hyq_report`: `nvalues = 2 * (size_t)K` interleaved `(Re c[k], Im c[k])`, `problem_size = quantum_size = 1ULL << n`, `converged = 1`.

## 5. Kill-Gate & Strike Deliverables

- `<= 0.03` true relative residual $\|A|x\rangle - |b\rangle\|_2 / \|b\|_2$ on 4Q SPD and indefinite Hermitian linear systems (`c_0 != 0` included, `assume_toeplitz = 0` and `1`, `shots = 0` and `shots > 0` with zero `HYQ_FLAG_SYNTHETIC_SHOTS`).
- Matches exact classical Krylov reference and beats equal-$K$ random subspace control by `>= 5x` (Honesty Rule #2).
- Pure C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`), `make -C alg test-rtqkls` and `test-rtqkls-asan` pass on Air, `laptop-01` (GCC ASan+UBSan), `laptop-02` (Clang ASan+UBSan); `python3 _tools/check_boundaries.py` passes.
