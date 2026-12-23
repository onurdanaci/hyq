# r006 `01_brief` — `hyq_vqe` (QWC Tails + ZNE/Readout) & `hyq_skqd` (Trotter `PAULI_ROT` + Sparse Lanczos)

- **Owner / Striker:** `claude-opus-hitman` · **Auditor (`03_polemos`):** `carbon` · **ABI:** `HYQ_ABI = 3` (frozen!)
- **Writable paths ONLY:** `alg/src/vqe.c`, `alg/src/skqd.c`, `alg/tests/test_vqe_skqd.c`, `02_strike/output/{strike-report.md, check.md}`, and `runs/` via `_tools/dispatch.py`.
- **Pre-wired (DO NOT edit):** `alg/CMakeLists.txt`, `alg/Makefile`, `alg/src/alg_stubs.c`, `alg/src/vqls.c`, `include/hyq/*.h`, root `CMakeLists.txt`, root `Makefile`, `core/`, `compile/`, `sim/`, `opt/`, `py/`, and other rounds.
- **BANNED DOMAIN NOUNS (`_tools/check_boundaries.py`):** Never write `epanet`, `wntr`, `pump`, `molecule`, or `orbital` anywhere in `alg/` — **not even in C comments**. Use `"chemical system"`, `"H4"`, `"LiH"`, `"spin-mode"`, `"site"`, or `"determinant"` instead.
- **Dual sync:** Follow `_shared/git-sync.md`; commit only owned files as `r006(strike): <summary> [claude-opus]`; push to `origin/main`.

## 1. Shared Pure-C99 & `hyq_alg` ABI Rules
Pure C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`, zero `device.h`/`compile.h`/`sim.h` includes, zero external deps; links `hyq_opt` + `hyq_core` + `m`). Zero mutable global/static state; derive non-zero `hyq_circuit.id` via `splitmix64((uint64_t)(uintptr_t)self ^ tag ^ seed) + slot`. Deep-copy caller inputs (`ansatz`, `H`, `ref_prep`, `symmetries`) in `*_new()`. In `feed(self, rep)`: validate `rep`, `rep->request_id`, `rep->nitems`, and **check `rep->results[i].status >= 0` before dereferencing any payload pointer**, OR-ing `rep->results[i].flags` into `self->flags`.

## 2. `hyq_vqe` (`alg/src/vqe.c`)
- **`hyq_opt` ownership:** **Borrows `opt`** (never calls `opt->destroy`). Validate `opt && opt->abi == HYQ_ABI && opt->ask && opt->tell && opt->best && opt->error`.
- **Defaults (`hyq_vqe_options_init`):** `struct_size=sizeof(*)`, `shots_per_group=0`, `group_commuting=1`, `seed=0`.
- **Validation (`NULL` on failure):** `!ansatz || !H || !opt || !opts`, bad `struct_size`, `opt->abi != HYQ_ABI`, `nqubits < 1 || nqubits > 63 || nparams < 0`, `H->nterms == 0 || !H->terms`, any qubit index or `(x | z)` bit `>= nqubits`, non-finite `coeff`/`scale`/`shift`, or `group_commuting` not `0/1`.
- **Identity stripping & basis-rotation `tail`:**
  - Merge duplicate `(x, z)` terms; separate identity `(x | z) == 0` into classical `E_const` (prevents double counting across cliques and keeps `HYQ_ZNE_EXPONENTIAL` unbiased!).
  - Verified `tail` ops per qubit `q`: `X` (`x=1,z=0`) -> `[HYQ_H(q)]`; **`Y` (`x=1,z=1`) -> `[HYQ_SDG(q), HYQ_H(q)]`** (`SDG` first, `H` second!); `Z` (`x=0,z=1`) -> none (`tail = NULL` for all-`Z` clique).
  - Rotated clique observable terms are purely diagonal `{ .x = 0ULL, .z = pt->x | pt->z, .coeff = pt->coeff }`.
- **Request modes (ALL use `HYQ_AVERAGES`, `fold = 1` for `hyq_zne_new` & `hyq_readout_fix_new` composability):**
  - `shots_per_group == 0`: 1 item/candidate point (`tail = NULL`, `shots = 0`, `obs = &H_non_id`, sets `HYQ_FLAG_EXACT`).
  - `shots_per_group > 0, group_commuting == 1`: greedy qubit-wise commuting (QWC) clique partition into `C` cliques; emit `npoints * C` items with the `C` cliques of each point **contiguous** (enables simulator body-sharing), `shots = shots_per_group`.
  - `shots_per_group > 0, group_commuting == 0`: 1 rotated `tail` per unique non-identity term with `shots = shots_per_group` (real Z-basis shots, zero `HYQ_FLAG_SYNTHETIC_SHOTS`).
  - Handle edge case where all terms in `H` are identity (`H_non_id.nterms == 0`): return `E = E_const` cleanly without sending an empty observable.
  - Feed `E[p] = E_const + sum_c mean[p*C + c]`, `V[p] = sum_c var[p*C + c]` to `opt->tell(opt->self, E, V)`.
- **`hyq_report`:** `nvalues = 1 + (size_t)nparams`, `values[0] = E_best`, `values[1..nparams] = theta_best[0..nparams-1]`, `error = sqrt(max(0.0, best_var))` (`0.0` when `shots_per_group == 0`), `problem_size = quantum_size = 1ULL << nqubits`, `converged = (opt_done ? 1 : 0)`, `flags = OR of consumed reply flags`.

## 3. `hyq_skqd` (`alg/src/skqd.c`)
- **Defaults (`hyq_skqd_options_init`):** `struct_size=sizeof(*)`, `krylov_dim=6`, `trotter_steps=2`, `dt=0.25`, `shots_per_step=1000`, `nsymmetries=0`, `symmetries=NULL`, `seed=0`.
- **Validation (`NULL` on failure):** `!H || !ref_prep || !opts`, bad `struct_size`, `nqubits < 1 || nqubits > 63`, `ref_prep->nparams != 0` (or parametric/out-of-range ops), `H->nterms == 0 || !H->terms` (or NaN/Inf / bits `>= nqubits`), `krylov_dim < 1`, `trotter_steps < 1`, `!(dt > 0 && isfinite(dt))`, **`shots_per_step == 0`** (`HYQ_COUNTS` requires `shots > 0`), `nsymmetries > 0 && !symmetries`, or invalid symmetry rule (`(mask & ~qmask) != 0` or `popcount < 0 || popcount > popcount64(mask)`).
- **Krylov Trotter batch (`K = krylov_dim` `HYQ_COUNTS` items, `shots = shots_per_step`, `fold = 1`):**
  - `k = 0`: runs `ref_prep`.
  - `k >= 1`: runs `ref_prep` followed by `k * trotter_steps` Trotter slices of `tau = dt / trotter_steps`.
  - **`HYQ_PAULI_ROT` angle factor-of-2:** `HYQ_PAULI_ROT` implements `exp(-i * a[0] / 2 * P)`. Set **`a[0].shift = 2.0 * tau * c_t`** (`param = -1`), skipping identity terms `(x | z) == 0`.
- **Symmetry filtering & complex-Hermitian projected `H_S`:**
  - Keep observed bitstrings `b` satisfying `popcount64(b & rule.mask) == rule.popcount` for all rules; also deterministically seed `b_ref` if `ref_prep` is a pure computational-basis `X`/`Z`/`RZ` determinant passing all rules. Sort & deduplicate into `S = {b_0 < ... < b_{|S|-1}}`.
  - **Empty-`S` guard:** if `|S| == 0`, `feed()` returns `HYQ_E_NUMERIC` (`-3`) with explanatory `error()`.
  - Exact bitwise Pauli element: `P_{(x,z)} |b> = i^{n_Y} (-1)^{popcount(z & b)} |b ^ x>`, `n_Y = popcount(x & z)`. Look up `a = b ^ x` in `S` (binary search or hash table). Support **both real even-`Y` AND complex Hermitian odd-`Y` Hamiltonians** (`H_S = A + i B`):
    - `|S| <= 64`: cyclic Jacobi (real symmetric fast path when `B == 0`; `2|S| x 2|S|` real block `[[A, -B], [B, A]]` when `B != 0`).
    - `|S| > 64`: SplitMix64-seeded Lanczos (`opts->seed`) with **2-pass full Gram-Schmidt reorthogonalization** (`m_lan = min(|S|, 80)`), solving tridiagonal Ritz matrix via cyclic Jacobi (complex Hermitian Lanczos when `B != 0`).
- **`hyq_report`:** `nvalues = 2`, `values[0] = E_skqd`, `values[1] = (double)|S|`, **`error = ||(H - E_skqd I)|Psi_S>||_2`** (exact sparse full-space eigenstate residual norm in `O(|S| * M)` without allocating `2^n` RAM), `problem_size = quantum_size = 1ULL << nqubits`, `converged = 1`, `flags = OR of consumed reply flags`.

## 4. Hard Numeric Kill-Gate (`alg/tests/test_vqe_skqd.c` — Self-Contained C99 Jordan-Wigner)
- **VQE:** 4Q chemical-system / dimerized spin-mode benchmark with `shots=0` (`HYQ_FLAG_EXACT`), QWC `shots>0` (`group_commuting=1` uses strictly fewer circuits/shots than `group_commuting=0`), `hyq_zne_new` + `hyq_readout_fix_new` composition (`HYQ_FLAG_MITIGATED`), identity-only `H` edge case, `opt` borrow check (caller destroys `opt` after `vqe`), and beats equal-budget untrained random control.
- **SKQD:**
  - 8Q Jordan-Wigner dimerized spinful fermion chain (`H4`-like, 4 particles): `<= 0.1 mHa` (`1e-4 Ha`) vs exact diagonalization.
  - 12Q correlated particle-conserving fermion benchmark (225–924 sector states via `(mask, popcount)` rules): `<= 1.0 mHa` (`1e-3 Ha`) AND **`>= 10x` lower error than an equal-`|S|` symmetry-matched random-bitstring control** (Honesty Rule #2 & Trap #17!).
  - Odd-`Y` chiral check: `H = X0 Y1 - Y0 X1` returns `-2.0` (`<= 1e-12`).
  - Empty-`S` returns `HYQ_E_NUMERIC`; `shots_per_step == 0` returns `NULL`; `rep->results[i].status < 0` handled safely.
- **Gates:** `make -C alg test-vqe-skqd`, `make -C alg test-vqe-skqd-asan` (on `laptop-01` & `laptop-02`), root `ctest`, `python3 _tools/check_boundaries.py`, and `python3 -I _tools/links.py` exit `0`.
