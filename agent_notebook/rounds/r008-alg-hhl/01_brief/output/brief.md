# r008 Brief — `hyq_hhl` (HHL Quantum Linear Solver)

**Target:** `alg/src/hhl.c`, `alg/tests/test_hhl.c` · **ABI:** frozen `include/hyq/{core,opt,alg}.h` (`HYQ_ABI = 3`).
**Parallel safety:** touch ONLY `alg/src/hhl.c` and `alg/tests/test_hhl.c` (do NOT edit `alg/CMakeLists.txt`, `alg/Makefile`, `vqls.c`, `vqe.c`, `skqd.c`, `rtqkls.c`, `qkernel.c`, or `include/hyq/*.h`). Zero `device.h`/`compile.h`/`sim.h` includes (even in tests). Zero banned nouns (`epanet`, `wntr`, `pump`, `molecule`, `orbital`), even in comments.

## 1. Exact QPE + Signed Two's-Complement Gray-Code $\mathrm{UCR}_Y$ Circuit

- Qubits (`n_tot = n_sys + m + 1`): `0 .. n_sys-1` system (`1 <= n_sys <= 4`), `c_j = n_sys + j` ($j = 0 \dots m-1$) clock (`1 <= m <= 12`), `anc = n_sys + m` ancilla.
- Merge duplicate `(x, z)` terms in `A_pauli` into $A = c_0 I + \sum_{t=1}^{M'} c_t P_t$. Base slice $\tau = t_0 / \text{trotter\_steps}$.
- **Forward QPE ($e^{+i 2^j t_0 A}$ so $|\lambda\rangle$ gets phase $e^{+i \lambda t_0 y}$):**
  1. `b_prep` on `0 .. n_sys-1`; `HYQ_H(c_j)` for $j = 0 \dots m-1$.
  2. For each $j = 0 \dots m-1$, apply $\mathrm{Ctrl}_{c_j}(e^{+i 2^j t_0 A})$ using **$2^j \cdot \text{trotter\_steps}$ slices of uniform base step $\tau$** (so $U(2^j t_0) \equiv U(t_0)^{2^j}$ and $\mathrm{QPE}^\dagger$ uncomputes cleanly!):
     - Non-identity $P_t$: `HYQ_PAULI_ROT(-tau * c_t, P_t)` then `HYQ_PAULI_ROT(+tau * c_t, Z_{c_j} \otimes P_t)` *(signs opposite to $-i\tau A$)*.
     - Identity term $c_0 \ne 0$: `HYQ_RZ(+2^j * t0 * c_0, c_j)`. Reject any `!isfinite` angle with `NULL`.
  3. **Inverse $\mathrm{QFT}_m^\dagger$** (outputs natural binary $k = \sum_{j=0}^{m-1} b_j 2^j$ on `c_0 .. c_{m-1}`):
     - First `HYQ_SWAP(c_j, c_{m-1-j})` for $j = 0 \dots \lfloor m/2 \rfloor - 1$.
     - Then for $j = 0 \dots m-1$: for $l = 0 \dots j-1$, controlled-phase $\theta = -\pi / 2^{j-l}$ via `RZ(theta/2, c_l)`, `RZ(theta/2, c_j)`, `CX(c_l, c_j)`, `RZ(-theta/2, c_j)`, `CX(c_l, c_j)`; then `HYQ_H(c_j)`.
- **Signed Reciprocal & $2^m$-Gate Gray-Code $\mathrm{UCR}_Y$ (Zero Toffolis):**
  - Signed two's-complement: $k_{\text{signed}} = (k \le 2^{m-1}) ? k : (k - 2^m)$, $\tilde{\lambda}_k = \frac{2\pi k_{\text{signed}}}{2^m t_0}$, $\theta_0 = 0$, $\theta_k = 2 \arcsin(\mathrm{clamp}(C / \tilde{\lambda}_k, -1.0, +1.0))$ (handles both positive and negative eigenvalues!).
  - Gray-ordered Walsh transform ($g_r = r \oplus (r \gg 1)$): $\alpha_r = 2^{-m} \sum_{k=0}^{2^m-1} (-1)^{\mathrm{popcount}(k \wedge g_r)} \theta_k$.
  - For $r = 0 \dots 2^m-1$: emit `HYQ_RY(alpha_r, anc)`, then `HYQ_CX(n_sys + diff_bit, anc)` with `diff_bit = ctz(g_r ^ g_next)`, `g_next = (r + 1 < 2^m) ? ((r + 1) ^ ((r + 1) >> 1)) : 0`.
- **Uncompute $\mathrm{QPE}^\dagger$:** exact adjoint of $\mathrm{QFT}_m^\dagger$ (reverse order, $+\pi/2^{j-l}$), inverse controlled evolutions ($-i 2^j t_0 A$), and `HYQ_H(c_0 .. c_{m-1})`.

## 2. Honest Post-Selection & Full State Tomography

- Measure all $3^{n_{\text{sys}}}$ Pauli bases `{X, Y, Z}^{n_sys}` on `0 .. n_sys-1` conditioned on **`anc == 1`** (`fold = 1`):
  - `opts->shots > 0`: emit **$3^{n_{\text{sys}}}$ adjacent `HYQ_COUNTS` items** (`shots = opts->shots`) sharing the single HHL body + system Pauli `tail`s (`H` for `X`, `SDG; H` for `Y`; `anc` stays Z). Validate `HYQ_COUNTS` completely (Trap #31: `status < 0` first, `nkeys == 0`, `!keys`, `!counts`, `(keys[j] >> n_tot) != 0`, overflow-safe `counts[j] > shots - sum`, `sum != shots` -> `HYQ_E_BACKEND`). Post-select `(key >> anc) & 1 == 1`; if `0` survive in any setting, return `HYQ_E_NUMERIC`.
  - `opts->shots == 0`: emit **1 `HYQ_AVERAGES` item** (`tail = NULL`, `shots = 0` -> `HYQ_FLAG_EXACT`) measuring $\{P_S, P_S Z_{\text{anc}}\}$ over all $4^{n_{\text{sys}}}$ system Paulis: $p_{\text{succ}} = (1 - \langle Z_{\text{anc}}\rangle)/2$ (`<= 1e-15` -> `HYQ_E_NUMERIC`), $r_P = (\langle P\rangle - \langle P Z_{\text{anc}}\rangle)/(2 p_{\text{succ}})$.
- Reconstruct $\rho_{\text{sys}|\text{anc}=1} = 2^{-n_{\text{sys}}} \sum_P r_P P$; extract leading complex unit eigenvector $|x_{\text{HHL}}\rangle$ (scale-safe Hermitian Jacobi, Trap #30).

## 3. ABI Contract & Validation

- Deep-copy `A_pauli` and `b_prep`; thread-safe `hyq_circuit.id` via `splitmix64((uint64_t)(uintptr_t)self ^ tag ^ seed) + slot`; check `res->status >= 0` first (Trap #20); OR consumed `res->flags` into `report.flags`; guard `error(NULL)`.
- Reject (`NULL`): `!A_pauli || !b_prep || !opts`, `struct_size != sizeof(*opts)`, `n_sys < 1 || n_sys > 4`, `clock_qubits < 1 || clock_qubits > 12`, `trotter_steps < 1`, `!(evolution_time > 0) || !isfinite(...)`, `!(inv_scale_c > 0) || !isfinite(...)`, `b_prep->nparams != 0`, bad `A_pauli` (`nterms == 0`, out-of-range, NaN/Inf), or non-finite circuit angles.
- `hyq_report`: `nvalues = 1 + 2 * (1ULL << n_sys)`; **`values[0] = p_succ`** (Honesty Rule #2), **`values[1..]` = interleaved `(Re x[i], Im x[i])`**; `error = max(0.0, 1.0 - lambda_max(rho_post))`; `problem_size = quantum_size = 1ULL << n_sys`; `converged = 1`.

## 4. Kill-Gate & Strike Deliverables

- On 4–7Q (`n_sys = 1, 2`, `m = 2, 3, 4`) SPD and indefinite Hermitian systems (`c_0 != 0` included): noiseless state fidelity $|\langle x_{\text{exact}} | x_{\text{HHL}} \rangle|^2 \ge 0.96$ (`shots = 0` and `shots = 4000` `HYQ_COUNTS`).
- `values[0]` matches theoretical $C^2 \|A^{-1}|b\rangle\|_2^2$, and depolarizing-noise wrapper curve shows monotonic fidelity decay vs noise rate.
- Pure C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`), `make -C alg test-hhl` and `test-hhl-asan` pass on Air, `laptop-01` (GCC ASan+UBSan), `laptop-02` (Clang ASan+UBSan); `python3 _tools/check_boundaries.py` passes.
