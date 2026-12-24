# Optimizers (`opt.h`)

Source: [opt.h](../include/hyq/opt.h). Companion chapter: [wiki/06 — Optimizers & Hybrid Algorithms](../wiki/06-optimizers-and-algorithms.md).

Classical optimizers exposed through a uniform ask/tell vtable (`hyq_opt`), plus a damped Gauss-Newton step helper.

| Optimizer | Best For |
|---|---|
| `SPSA` | Shot-noisy variational objectives (2 evals/step, independent of `nparams`) |
| `CMA-ES` | Exact or high-shot non-convex landscapes (`nparams` small–moderate) |
| `COBYLA` | Low-noise / exact smooth landscapes without gradients |
| `hyq_gauss_newton_step` | Residual least-squares (`VQLS`) via damped normal equations |

## 1. `hyq_opt` Vtable & Ask/Tell State Machine

Struct size (LP64): `56` bytes.

| Field | Signature / Type | Role |
|---|---|---|
| `abi` | `uint32_t` | Must equal `HYQ_ABI` (`3`) |
| `self` | `void *` | Opaque optimizer state |
| `ask` | `int (*ask)(void *self, size_t *npoints, const double **points_row_major)` | Returns `HYQ_NEED_DATA` (`1`) with `*npoints` row-major points of width `nparams`, `HYQ_DONE` (`0`) when finished, or `< 0` on error |
| `tell` | `int (*tell)(void *self, const double *values, const double *variances)` | Feeds evaluated objective values (`variances` may be `NULL`) matching the last `ask()` batch |
| `best` | `int (*best)(void *self, double *x_out, double *value_out)` | Writes best parameter vector and objective value seen so far |
| `error` | `const char *(*error)(void *self)` | Returns persistent error text |
| `destroy` | `void (*destroy)(void *self)` | Releases optimizer state |

```mermaid
stateDiagram-v2
    [*] --> Ready: hyq_*_new
    Ready --> Pending: ask() returns HYQ_NEED_DATA (1)
    Pending --> Ready: tell(values, variances) returns HYQ_OK (0)
    Ready --> Done: ask() returns HYQ_DONE (0)
    Pending --> Error: rc < 0
    Ready --> Error: rc < 0
    Done --> [*]: best() / destroy()
    Error --> [*]: error() / destroy()
```

## 2. Option Structs

### `hyq_spsa_options` (LP64: `64` bytes)

| Field | Type | Default (`hyq_spsa_options_init`) & Notes |
|---|---|---|
| `struct_size` | `size_t` | Initialized by `hyq_spsa_options_init` |
| `max_evals` | `size_t` | `1000` — Maximum objective evaluations |
| `a` | `double` | `0.2` — Step-size gain numerator |
| `c` | `double` | `0.1` — Perturbation magnitude |
| `alpha` | `double` | `0.602` — Step-size decay exponent |
| `gamma` | `double` | `0.101` — Perturbation decay exponent |
| `A` | `double` | `50.0` — Step-size stability constant |
| `seed` | `uint64_t` | `1` — RNG seed |

### `hyq_cmaes_options` (LP64: `48` bytes)

| Field | Type | Default (`hyq_cmaes_options_init`) & Notes |
|---|---|---|
| `struct_size` | `size_t` | Initialized by `hyq_cmaes_options_init` |
| `max_evals` | `size_t` | `1000` — Maximum objective evaluations |
| `pop_size` | `size_t` | `0` => `4 + floor(3 * ln(n))` |
| `sigma0` | `double` | `0.3` — Initial step size |
| `tol` | `double` | `1e-8` — Stopping tolerance |
| `seed` | `uint64_t` | `1` — RNG seed |

### `hyq_cobyla_options` (LP64: `32` bytes)

| Field | Type | Default (`hyq_cobyla_options_init`) & Notes |
|---|---|---|
| `struct_size` | `size_t` | Initialized by `hyq_cobyla_options_init` |
| `max_evals` | `size_t` | `1000` — Maximum objective evaluations |
| `rhobeg` | `double` | `0.5` — Initial trust-region radius |
| `rhoend` | `double` | `1e-6` — Final trust-region radius |

## 3. Constructors & Helper Functions

```c
void     hyq_spsa_options_init(hyq_spsa_options *opts);
void     hyq_cmaes_options_init(hyq_cmaes_options *opts);
void     hyq_cobyla_options_init(hyq_cobyla_options *opts);

hyq_opt *hyq_spsa_new(size_t nparams, const double *x0, const hyq_spsa_options *opts);
hyq_opt *hyq_cmaes_new(size_t nparams, const double *x0, const hyq_cmaes_options *opts);
hyq_opt *hyq_cobyla_new(size_t nparams, const double *x0, const hyq_cobyla_options *opts);

/* Solves (J^T J + damping * I) step = -J^T residual for m residuals and n parameters (J row-major m*n). */
int hyq_gauss_newton_step(size_t m, size_t n, const double *J_row_major,
                          const double *residual, double damping, double *step_out);
```
