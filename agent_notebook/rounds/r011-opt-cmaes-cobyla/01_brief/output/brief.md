# r011 Brief — `hyq_cmaes_new` & `hyq_cobyla_new` (`opt/src/cmaes_cobyla.c`)

**Target:** `opt/src/cmaes_cobyla.c`, `opt/tests/test_cmaes_cobyla.c` · **ABI:** frozen `include/hyq/{core,opt}.h` (`HYQ_ABI = 3`).
**Parallel safety:** touch ONLY `opt/src/cmaes_cobyla.c` and `opt/tests/test_cmaes_cobyla.c` (do NOT edit `opt/src/hyq_opt.c`, `opt/tests/test_opt.c`, `opt/CMakeLists.txt`, `opt/Makefile`, `py/`, or `include/hyq/*.h`). Pure C99 (`-std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes`), zero mutable global state, zero banned nouns (`epanet`, `wntr`, `pump`, `molecule`, `orbital`).

## 1. `hyq_cmaes_new` — `(mu/mu_w, lambda)`-CMA-ES

- **Validation (`NULL` on error):** `!x0 || !opts || opts->struct_size != sizeof(*opts)`, `nparams == 0 || nparams > 1024`, `opts->max_evals < 2`, `opts->pop_size == 1` (`0` = auto; explicit `> 0` must be `>= 2` and `<= SIZE_MAX / (nparams * sizeof(double))`), `!isfinite(sigma0) || !(sigma0 > 0.0)`, `!isfinite(tol) || tol < 0.0`, or any `!isfinite(x0[j])`.
- **Strategy constants (safe for `n = 1`, `lambda = 2`):**
  - $\lambda = \text{pop\_size} ? \text{pop\_size} : (4 + \lfloor 3 \ln n \rfloor)$, $\mu = \lambda / 2 \ge 1$.
  - $\tilde{w}_r = \ln(\mu + 0.5) - \ln(r + 1)$ normalized to $\sum_{r=0}^{\mu-1} w_r = 1$, $\mu_{\text{eff}} = 1 / \sum w_r^2$.
  - $c_\sigma = \frac{\mu_{\text{eff}} + 2}{n + \mu_{\text{eff}} + 5}$, $d_\sigma = 1 + 2\max(0, \sqrt{(\mu_{\text{eff}}-1)/(n+1)} - 1) + c_\sigma$, $c_c = \frac{4 + \mu_{\text{eff}}/n}{n + 4 + 2\mu_{\text{eff}}/n}$, $c_1 = \frac{2}{(n+1.3)^2 + \mu_{\text{eff}}}$, $c_\mu = \min\!\big(1 - c_1,\; \max(0, 2\frac{\mu_{\text{eff}} - 2 + 1/\mu_{\text{eff}}}{(n+2)^2 + \mu_{\text{eff}}})\big)$.
  - $\chi_n = \sqrt{2/\pi}$ ($n=1$), $\sqrt{\pi/2}$ ($n=2$), $\sqrt{n}(1 - \frac{1}{4n} + \frac{1}{21n^2})$ ($n \ge 3$).
- **Ask (`batch_len = min(lambda, max_evals - evals)`):**
  - If `state == S_DONE || evals >= max_evals`: `*npoints = 0, *points = NULL`, return `HYQ_DONE`.
  - Stateless SplitMix64 Box-Muller $z^{(i)}_j \sim \mathcal{N}(0, 1)$ keyed on `(opts->seed, gen, i, j)` with $u_1 = (\text{u53} + 0.5)\cdot 2^{-53} \in (0, 1)$. Compute $y^{(i)} = B(D \odot z^{(i)})$, $x^{(i)} = m + \sigma y^{(i)}$ (return `HYQ_E_NUMERIC` without mutating state if any `!isfinite`). Output `*npoints = batch_len`, return `HYQ_NEED_DATA`.
- **Tell:** Validate `values[0..batch_len-1]` finite and `variances` (if non-NULL) finite `>= 0.0` (else `HYQ_E_NUMERIC`, state unchanged).
  - **Deterministic cross-OS tie-break (mandatory):** sort indices `0..batch_len-1` with `(val_a != val_b) ? (val_a < val_b) : (idx_a < idx_b)` so BSD/glibc `qsort` produce identical trajectories on flat plateaus.
  - Update incumbent `(best_x, best_val)` from `pi[0]`. If `batch_len < lambda`, `evals += batch_len`, `state = S_DONE`, return `HYQ_OK`.
  - Otherwise: update $\bar{z}, \bar{y} = B(D \odot \bar{z}), m \leftarrow m + \sigma \bar{y}$, isotropic $p_\sigma$ using $C^{-1/2}\bar{y} \equiv B\bar{z}$, $\sigma \leftarrow \sigma \exp(\mathrm{clamp}(\frac{c_\sigma}{d_\sigma}(\|p_\sigma\|_2/\chi_n - 1), -1, 1))$, `h_sigma`, $p_c$, and rank-1 + rank-$\mu$ $C$ update.
  - **Scale-safe symmetric Jacobi eigendecomposition of $C$ (Traps #30/#33):** symmetrize $C$, normalize by `cmax = max|C|`, skip pivots `!(fabs(g) > 1e-30)`, check `isfinite` on all entries first, clamp `eig_k = fmax(cmax * diag_k, 1e-20 * max_eig)`, set $D_k = \sqrt{\text{eig}_k}$.
  - Stop (`S_DONE`) when `evals >= max_evals` OR (`tol > 0` && $\sigma \max_k D_k \le \text{tol}$ && $f_{\pi_{\lambda-1}} - f_{\pi_0} \le \text{tol}$).

## 2. `hyq_cobyla_new` — Unconstrained Powell Two-Radius Simplex Trust-Region

- **Validation (`NULL` on error):** `!x0 || !opts || opts->struct_size != sizeof(*opts)`, `nparams == 0 || nparams > 1024`, `opts->max_evals < 2`, `!isfinite(rhobeg) || !isfinite(rhoend) || !(rhobeg > 0) || !(rhoend > 0) || rhoend > rhobeg`, or any `!isfinite(x0[j])` / `!isfinite(x0[j] + rhobeg)`.
- **State machine (1 point per `ask`/`tell`, simplex $X_0..X_n$ with $F_0 \le F_k$, $\rho = \Delta = \text{rhobeg}$):**
  - **Init (`evals = 0..n`):** eval `0` at $x_0$; eval $k = 1..n$ at $x_0 + \text{rhobeg}\, e_{k-1}$ (swap into $(X_0, F_0)$ if $F_k < F_0$). Update `(best_x, best_val)` on every `tell()`.
  - **Model & dual normals:** form $S_{k,:} = (X_k - X_0)^T$; invert $S$ via scaled Gaussian elimination with partial pivoting to obtain dual normals $v_k = (S^{-1})_{:,k}$ (altitude $h_k = \|v_k\|_2^{-1}$) and linear gradient $g = S^{-1}(F_{1..n} - F_0)$.
  - **Step selection:**
    - If $S$ singular or $\min_k h_k < 0.1\rho$: **Geometry step** $X_0 \pm \rho \hat{v}_{k_{\text{bad}}}$ (sign with $\mp \langle g, \hat{v}\rangle \ge 0$), replacing $X_{k_{\text{bad}}}$.
    - Else if $\|g\|_2 > 0$ and $\Delta \ge \rho$: **Trust-region step** $d = -\Delta g / \|g\|_2$, $x_{\text{trial}} = X_0 + d$; on `tell(f)`, ratio $r = (F_0 - f) / (\Delta \|g\|_2)$, update $\Delta \leftarrow (r \le 0.1) ? 0.5\Delta : ((r \ge 0.7) ? \max(\Delta, 1.5\|d\|_2) : \Delta)$; replace $k^* = \arg\max_{k \ge 1} |\langle v_k, d\rangle|$ when $|\langle v_{k^*}, d\rangle| \ge 0.1$ (or farthest vertex if $f < F_0$), swapping into $X_0$ if $f < F_0$.
    - When $\Delta < \rho$ or $\|g\|_2 == 0$: if any $\|X_k - X_0\|_2 > 2\rho$ or $h_k < 0.25\rho$, issue **Geometry step** and reset $\Delta \leftarrow \rho$; else if $\rho \le \rho_{\text{end}}$, transition to `S_DONE`, otherwise halve $\rho \leftarrow (\rho \le 3\rho_{\text{end}}) ? \rho_{\text{end}} : 0.5\rho$, $\Delta \leftarrow \rho$.
- Guard `error(NULL)` returning static non-NULL string and `destroy(NULL)` no-op across both optimizers. Guard `tell` before `ask`, `ask` after `S_DONE`, `best` before first `tell`, and non-finite `values`/`variances` without mutating state.

## 3. Kill-Gate (`opt/tests/test_cmaes_cobyla.c`)

- **CMA-ES:** rotated 6D/8D $\kappa = 10^4$ ellipsoid `<= 1e-8` in `4,000` evals (`>= 100x` vs SPSA & random); 4D/6D Rosenbrock `<= 1e-5` in `6,000` evals; bitwise seed repeatability (incl. flat constant plateau); partial final batch `max_evals % lambda != 0` & `n = 1`.
- **COBYLA:** 4D–6D rotated quadratic `||x - x*|| <= 10 * rhoend` (`<= 1e-5` at `rhoend = 1e-6`) in `800` evals; 4D Rosenbrock `<= 1e-4` in `12,000` evals (`>= 100x` vs random at both `2,500` and `12,000` evals; amended from `2,500` after SciPy 1.10.1 Powell reference crosses `1e-4` at `18,360`); bitwise repeatability.
- All existing `r004` `test_opt` checks + new `test_cmaes_cobyla` pass under `make -C opt test` and `test-asan` on Air (UBSan), `laptop-01` (GCC ASan+UBSan), `laptop-02` (Clang ASan+UBSan); `check_boundaries.py` clean.
