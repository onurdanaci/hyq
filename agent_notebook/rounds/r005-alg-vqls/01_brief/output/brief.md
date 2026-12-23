# r005 `01_brief` — `hyq_vqls` (Single-Bond RY-CZ, `2^n` Tail Tomography, Purification & Residual Refinement)

- **Owner / Striker:** `claude-opus-hitman` · **Auditor (`03_polemos`):** `carbon` · **ABI:** `HYQ_ABI = 3` (frozen!)
- **Writable paths ONLY:** `alg/src/vqls.c`, `alg/tests/test_vqls.c`, `02_strike/output/{strike-report.md, check.md}`, and `runs/` via `_tools/dispatch.py`.
- **Pre-wired (DO NOT edit):** `alg/CMakeLists.txt`, `alg/Makefile`, `alg/src/alg_stubs.c`, `alg/src/vqe.c`, `alg/src/skqd.c`, `include/hyq/*.h`, root `CMakeLists.txt`, root `Makefile`, `core/`, `compile/`, `sim/`, `opt/`, `py/`, and other rounds.
- **BANNED DOMAIN NOUNS (`_tools/check_boundaries.py`):** Never write `epanet`, `wntr`, `pump`, `molecule`, or `orbital` anywhere in `alg/` — **not even in C comments**.
- **Dual sync:** Follow `_shared/git-sync.md`; commit only owned files as `r005(strike): <summary> [claude-opus]`; push to `origin/main`.

## 1. Deliverables & Pure-C99 Boundary
Pure C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`, zero `device.h`/`compile.h`/`sim.h` includes, zero external deps; links `hyq_opt` + `hyq_core` + `m`). Replace `alg/src/vqls.c` implementing `hyq_vqls_options_init` and `hyq_vqls_new`. Keep zero mutable global/static state; derive non-zero `hyq_circuit.id` via `splitmix64((uint64_t)(uintptr_t)self ^ tag ^ seed) + slot`. Deep-copy `A` and `b` in `hyq_vqls_new`. In `feed(self, rep)`: validate `rep`, `rep->request_id`, `rep->nitems`, and **check `rep->results[i].status >= 0` before dereferencing any payload pointer**, OR-ing `rep->results[i].flags` into `self->flags`.

## 2. Single-Bond `RY-CZ` Ansatz (Trap #1 — Full `CZ` Layers Fail on 3Q & 4Q!)
- Qubits: `n = max(1, ceil(log2(N)))`, `D = 1 << n >= 2` (handles `N = 1` safely).
- Default bonds (`opts->ansatz_bonds == 0`): **`B(1) = 0`, `B(2) = 1`, `B(n >= 3) = (1 << (n - 1)) + n - 3`** (`3Q -> 4`, `4Q -> 9`, `5Q -> 18`, `6Q -> 35`). When `n == 1`, force `B = 0` (avoids infinite loop in bond placement).
- Ops: initial `HYQ_RY(theta[q])` on `q = 0..n-1`, then `B` alternating single bonds (`par = 0, 1, 0, ...`, `q = par, par+2, ... < n-1`): `HYQ_CZ(q, q+1)`, `HYQ_RY(theta[n + 2g])` on `q`, `HYQ_RY(theta[n + 2g + 1])` on `q+1`. Total `nparams = n + 2*B`, `nops = n + 3*B`.

## 3. `2^n` `tail` Tomography via `HYQ_AVERAGES` of All-`Z` Paulis
Both `hyq_zne_new` and `hyq_readout_fix_new` operate **exclusively on `HYQ_AVERAGES`**. Emit `nitems = D` adjacent `HYQ_AVERAGES` items sharing `(circuit = ansatz, theta)` with `shots = opts->shots_per_setting`, `fold = 1`:
- Setting `m = 0` (`tail = NULL`): `nobs = D - 1` single-term diagonal observables `Z_S` (`x = 0, z = S, coeff = 1.0`) for `S = 1..D-1`. Inverse FWHT of `(1, <Z_1>, ..., <Z_{D-1}>)` gives `R[i,i] = q_0(i)`.
- Setting `m = 1..D-1`: active bits `b_0 < b_1 < ... < b_{r-1}`, `piv = m & -m = 1ULL << b_0`. Parameter-free `tail[m]` applies `HYQ_CX(b_0, b_t)` for `t = 1..r-1`, then `HYQ_H(b_0)`. Measure the `D/2` diagonal observables `Z_{S' | piv}` (`(S' & piv) == 0`); `(D/2)`-point FWHT recovers:
  `R[i, i ^ m] = R[i ^ m, i] = (1 / D) * sum_{(S' & piv) == 0} (-1)^{popcount(i & S')} <Z_{S' | piv}>` for `(i & piv) == 0`.
- `shots_per_setting == 0` sets `HYQ_FLAG_EXACT`; `shots_per_setting > 0` triggers real Z-basis bitstring draws once per setting (`2^n * shots_per_setting` total shots, zero `HYQ_FLAG_SYNTHETIC_SHOTS`) and composes seamlessly with `hyq_zne_new` and `hyq_readout_fix_new`.
- **State extraction from `R`:** `purify_state == 1` -> cyclic symmetric Jacobi eigensolver (`<= 30` sweeps), unit eigenvector of largest algebraic eigenvalue; `purify_state == 0` -> `m = argmax_i R[i,i]`, `v[i] = (R[m,i] < 0 ? -1 : 1) * sqrt(max(R[i,i], 0))` normalized.

## 4. 1-Shift Sign-Aligned Jacobian & Damped Gauss-Newton
Because reconstructed eigenvectors carry an arbitrary `+-1` sign and `R_Y(theta) = exp(-i theta Y / 2)`:
- Evaluate **1** shifted state per parameter `mu = 0..nparams-1`: `p = measure(theta + (pi/2) * e_mu)`.
- Sign-align: if `<p, v> < 0`, set `p = -p`. Exact derivative: **`dv_mu = (1/sqrt(2)) * p - 0.5 * v`**.
- Inputs to `hyq_gauss_newton_step(D, nparams, J_row_major, r, lambda, step)`:
  With unit target `b_hat = b_pad / ||b_pad||_2`, `w = A_pad * v`, `w_mu = A_pad * dv_mu`, optimal scale `alpha = <b_hat, w> / ||w||_2^2`:
  - `r[i] = alpha * w[i] - b_hat[i]`
  - `J[i * nparams + mu] = alpha * (w_mu[i] - (<w, w_mu> / ||w||_2^2) * w[i])`
  - Trial step: `theta_trial = theta + clip(step, -1.5, 1.5)`.
- LM damping: init `lambda = opts->gn_damping`; up to 4 backtracking trials per GN step (accept if `||r_trial||^2 < ||r||^2` and `lambda = max(lambda/3, 1e-7)`; else `lambda = min(lambda*5, 1e6)`). On 4 consecutive `< 2%` steps while `||r||_2 > max(tol, 0.02)` and `iters` remain, keep single best `(theta_best, v_best)` and re-seed `theta` via SplitMix64 (zero vector mixing!).

## 5. Equilibration, Padding, Memoryless Refinement & Validation
- Sum duplicate CSR entries per row. Right-equilibrate columns `A_hat[:, j] = A[:, j] / c_j` (`c_j = ||A[:, j]||_2`; reject `c_j == 0` when `||b||_2 > 0`). Pad `j in [N, D)` with `A_pad[j, j] = 1.0`, `b_pad[j] = 0.0`. If `||b||_2 == 0`, return `x = 0` immediately (`HYQ_DONE`, `error = 0.0`).
- **Memoryless quantum residual refinement (`refine_passes`, zero Trap #2 history mixing):** Outer pass `p = 0..refine_passes` solves `A_hat y ~= r_outer / ||r_outer||_2` on the quantum backend (`r_outer = b - A x`), stops when `||r_outer||_2 <= tol * ||b||_2`, unscales `y[j] = v_best[j] / c_j`, `w = A y`, `alpha_p = <r_outer, w> / ||w||_2^2`, updates **`x += alpha_p * y`** (1D update from current pass only; never combine across past passes!).
- **Defaults (`hyq_vqls_options_init`):** `struct_size=sizeof(*)`, `shots_per_setting=0`, `ansatz_bonds=0`, `max_iters=40`, `refine_passes=0`, `purify_state=1`, `gn_damping=1e-2`, `tol=1e-6`, `seed=1`.
- **Validation (`NULL` on failure):** `!A || !b || !opts`, bad `struct_size`, `nrows == 0 || nrows != ncols || nrows > 1024`, bad CSR `row_ptr`/`col_ind`/`values`, non-finite entries, `ansatz_bonds < 0`, `max_iters < 0` (`max_iters == 0` allowed as built-in untrained random control!), `refine_passes < 0`, `purify_state` not `0/1`, `!(gn_damping > 0 && isfinite(gn_damping))`, `!(tol >= 0 && isfinite(tol))`.
- **`hyq_report`:** `nvalues = N`, `values = x[0..N-1]`, `error = (||b||_2 > 0 ? ||Ax - b||_2 / ||b||_2 : 0.0)`, `problem_size = N`, `quantum_size = N`, `converged = (error <= opts.tol ? 1 : 0)`, `flags = OR of consumed reply flags`.

## 6. Hard Numeric Kill-Gate (`alg/tests/test_vqls.c`)
- **40 random invertible non-symmetric `8x8` matrices (`kappa in [2, 10]`):** median/mean relative residual `<= 0.05` raw (`refine_passes = 0`) and `<= 1e-6` refined (`refine_passes = 8`).
- **Purification (Honesty + Noise):** at `shots_per_setting = 2000`, `purify_state = 1` reduces residual/state error by `>= 2x` vs `purify_state = 0`.
- **Equal-budget random control (Honesty Rule #2):** beats `max_iters = 0` untrained random control by `>= 10x` raw / `>= 1e4 x` refined.
- **Coverage & wrappers:** `N = 1, 2, 3, 5, 6` (incl. non-power-of-2 padding), `b = 0`, `hyq_readout_fix_new` composition, all constructor/CSR error cases, and `rep->results[i].status < 0` handling.
- **Gates:** `make -C alg test-vqls`, `make -C alg test-vqls-asan` (on `laptop-01` & `laptop-02`), root `ctest`, `python3 _tools/check_boundaries.py`, and `python3 -I _tools/links.py` exit `0`.
