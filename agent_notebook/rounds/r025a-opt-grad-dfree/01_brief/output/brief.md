# `r025a-opt-grad-dfree` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute **`r025a` FIRST**, commit & push as soon as `r025a/02_strike/output/check.md` starts with `pass:`, then proceed directly to `r025b` -> `r025c` while Carbon audits behind you.
- **Frozen ABI & Firewall (MANDATORY, enforced by `_tools/check_boundaries.py`):** **ZERO edits** to all 6 Phase-0 headers (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`; `HYQ_ABI = 3` untouched), `include/qising/`, `ising/`, `py/qising/`, or the 6 pre-existing dirty `.gitkeep`s. `include/hyq/opt_ext.h` must `#include` ONLY `"core.h"` and `"opt.h"` (zero circuit, simulator, device, or algorithm coupling). Pure C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`) and clean C++17 header compilation. ZERO banned words (`epanet|wntr|pump|molecule|orbital`). Never touch `snellius`.
- **Owned Deliverables:**
  - `include/hyq/opt_ext.h`
  - `opt/src/grad_opt.c`, `opt/src/dfree_opt.c`, `opt/tests/test_opt_ext.c`
  - `opt/Makefile`, `opt/CMakeLists.txt`
  - `alg/Makefile` (**`DEP_SRC` line 10 ONLY** — append `../opt/src/grad_opt.c ../opt/src/dfree_opt.c` so standalone `alg` tests link cleanly in `r025b`!)
  - Root `Makefile` (`UNIFIED_C_SRCS` + `build/header_check.stamp`) and root `CMakeLists.txt` (`hyq_shared`)
  - `_tools/check_boundaries.py`: add `"opt_ext.h"` and `"grad.h"` to `ISING_FORBIDDEN_HEADERS`; ban `"grad.h"`, `"qaoa.h"`, `"shadows.h"`, `"primitives.h"`, `"ansatz.h"`, `"excited.h"`, `"adaptive.h"`, `"cal.h"` in `FORBIDDEN_INCLUDES["opt"]`; ban `"opt_ext.h"` and `"grad.h"` in `"core"`, `"compile"`, `"sim"`, `"cal"`.
- **Inputs (<= 5):** `include/hyq/opt.h`, `opt/src/hyq_opt.c`, `opt/Makefile`, `_tools/check_boundaries.py`, `_shared/traps.md` (`#26/#36/#37/#38/#47/#52`).
- **Do NOT load:** `alg/src/`, `sim/src/`, `ising/`, `wiki/`, or old rounds.

## 1. Public API (`include/hyq/opt_ext.h`, Additive to `HYQ_ABI = 3`)

- **`hyq_grad_opt` callback-free gradient ask/tell vtable:**
  ```c
  typedef struct hyq_grad_opt {
      uint32_t abi;
      void    *self;
      int        (*ask)(void *self, const double **x_out, int32_t *need_value_out, int32_t *need_grad_out);
      int        (*tell)(void *self, double value, double value_var, const double *grad, const double *grad_var);
      int        (*best)(void *self, double *x_out, double *value_out);
      const char *(*error)(void *self);
      void       (*destroy)(void *self);
  } hyq_grad_opt;
  ```
  `need_value_out`/`need_grad_out` lets `Adam`/`SGD` run value-tracked `(1,1)` or shot-frugal gradient-only `(0,1)`, and lets `L-BFGS-B` request `(1,1)` on Strong Wolfe trials (reusing accepted `alpha=1` evals at zero extra cost!) or `(1,0)` on Armijo backtracks.
- **First-order gradient optimizers (`hyq_grad_opt *`):**
  1. `hyq_adam_new(size_t nparams, const double *x0, const hyq_adam_options *opts)`: Adam, **AMSGrad** (`amsgrad = 1`), decoupled **AdamW** `weight_decay`, L2 `max_grad_norm` clipping, LR schedule (`CONSTANT`, `COSINE`, `INV_SQRT`), and Rosalin/iCANS-style **SNR variance step-damping** (`snr_damping > 0`: multiply coordinate `j` update by `g_j^2 / (g_j^2 + snr_damping * grad_var[j])` when `grad_var != NULL`).
  2. `hyq_sgd_new(size_t nparams, const double *x0, const hyq_sgd_options *opts)`: classical & **Nesterov** momentum SGD with LR schedule, clipping, and SNR variance step-damping.
- **Quasi-Newton optimizer (`hyq_grad_opt *`):**
  3. `hyq_lbfgs_new(size_t nparams, const double *x0, const hyq_lbfgs_options *opts)`: **L-BFGS & L-BFGS-B** (optional `[lower_bounds, upper_bounds]` box constraints with projected-gradient convergence, generalized Cauchy point + active-set subspace step, cautious Li-Fukushima curvature filter `s^T y > 1e-10 * ||s||_2 * ||y||_2` for non-convex VQA landscapes, Strong Wolfe / Armijo backtracking state machine reusing accepted `alpha=1` evals).
- **Finite-difference bridge (`hyq_opt *`, takes ownership only if documented; prefer caller-managed or explicit `owns_inner` flag — document clearly!):**
  4. `hyq_fd_grad_opt_new(size_t nparams, hyq_grad_opt *inner, const hyq_fd_options *opts)`: batched **Central (`2n`/`2n+1`)** or **Forward (`n+1`)** finite differences emitting ONE `hyq_opt::ask` batch per gradient step (or `1` point when `need_grad == 0`), propagating shot variances (`Var(g_j) = (Var_+ + Var_-)/(4 h^2)` for central; `(Var_+ + Var_0)/h^2` for forward).
- **Derivative-free & 2nd-order stochastic optimizers (`hyq_opt *`):**
  5. `hyq_spsa2_new(size_t nparams, const double *x0, const hyq_spsa2_options *opts)`: Spall (2000) **2-SPSA** (`4` points/iter in 1 batch, stateless SplitMix64 Rademacher draws, moving-average symmetrized Hessian, pre-normalized Jacobi PSD floor, `max_step_norm` cap).
  6. `hyq_powell_new(size_t nparams, const double *x0, const hyq_powell_options *opts)`: Powell conjugate-direction optimizer with safeguarded Brent line search and maximum-decrease direction replacement.
  7. `hyq_nelder_mead_new(size_t nparams, const double *x0, const hyq_nelder_mead_options *opts)`: Gao-Han (2012) dimension-adaptive Nelder-Mead simplex (`n+1` initial simplex and `n`-point shrinks emitted as single batches).
- **Hygiene:** Every options struct has `size_t struct_size;` + `hyq_*_options_init()` defaults; reject `struct_size not in {0, sizeof(T)}` with `NULL`; reject non-finite `x0`/values/gradients/negative variances with `HYQ_E_NUMERIC` (or `HYQ_E_ARG`); guard `error(NULL)`; zero mutable global state; overflow-guard allocations.

## 2. Kill Gates (`opt/tests/test_opt_ext.c`)
1. **L-BFGS / L-BFGS-B:** 10D Rosenbrock `< 1e-11` error in `<= 80` iters; 10D box-constrained Rosenbrock active-bound optimum `< 1e-10`; rotated ellipsoid (`kappa = 1e4`) `< 1e-10`.
2. **Adam / AMSGrad / SGD + FD bridge:** Match analytical reference trajectories `< 1e-14`; noisy quadratic (`sigma = 0.05`) with `snr_damping` achieves `>= 2x` lower final variance vs undamped SGD; FD bridge variance propagation matches analytic `(Var_+ + Var_-)/(4h^2)` `< 1e-14`; `need_grad == 0` emits exactly `1` point.
3. **2-SPSA / Powell / Nelder-Mead:** 2-SPSA beats 1-SPSA (`hyq_spsa_new`) by `>= 3x` lower residual on `kappa = 100` noisy bowl at equal 1,000-eval budget; Powell & Gao-Han Nelder-Mead solve 8D Rosenbrock `< 1e-7`; SplitMix64 seed bitwise determinism across repeats.
4. **Build, Sanitizers & Boundaries (3-host):** Clean build + `test_opt_ext` on **Air** (UBSan), **`laptop-01`** (GCC 11.4 ASan/UBSan/LSan), and **`laptop-02`** (Apple Clang ASan/UBSan); root `make test`, CMake `ctest`, `python3 -B _tools/check_boundaries.py` `pass`, `python3 -B _tools/links.py` `0 broken`.
