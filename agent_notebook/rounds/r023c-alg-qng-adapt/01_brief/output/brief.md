# `r023c-alg-qng-adapt` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute immediately after pushing `r023b` (while Carbon audits `r023b`), commit & push when `r023c/02_strike/output/check.md` starts with `pass:`.
- **Design Authority:** Carbon-High (`864ff0b4`). **Zero edits** to frozen `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa,gpu,shadows,primitives,ansatz}.h` or `py/hyq/_abi.py`. `HYQ_ABI` stays `3`.
- **Owned Deliverables:**
  - `include/hyq/adaptive.h` (`#include "core.h"`, `"opt.h"`, `"shadows.h"`, `"primitives.h"` ONLY; add to `Makefile` `build/header_check.stamp`)
  - `alg/src/qng_varqite.c`, `alg/src/shadow_adapt.c` (**IMPORTANT:** register in ALL FOUR build files: root `Makefile` `UNIFIED_C_SRCS`, `alg/Makefile`, `alg/CMakeLists.txt` `hyq_alg`, AND root `CMakeLists.txt` `hyq_shared`!)
  - `py/hyq/adaptive.py` (mirroring `py/hyq/{shadows,primitives,ansatz}.py`: `_SIGS`, `HAVE_*_SYMBOLS`, import-time `struct_size == ctypes.sizeof(...)`, Trap `#47` strict `bool` guards, Trap `#38` `Handle` borrow counting) + re-exports in `py/hyq/__init__.py`
  - `alg/tests/test_adaptive.c`, `py/tests/test_adaptive.py`
- **Inputs (<= 6):** `include/hyq/core.h`, `include/hyq/opt.h`, `include/hyq/shadows.h`, `include/hyq/primitives.h`, `_shared/abi-rules.md`, `_shared/traps.md`.
- **Do NOT load:** `sim/src/`, `compile/src/`, `_shared/blueprint.md`, or prior unrelated rounds.
- **Domain-Word Firewall (`_tools/check_boundaries.py`):** ZERO occurrences of `epanet|wntr|pump|molecule|orbital` anywhere in `.h/.c/.cpp/.py` (use `n_modes`, `n_spatial`, `spin_mode`). Never stage the 6 dirty `.gitkeep`s; never touch `snellius`.

## 1. Exact C99 Signatures & Struct Layouts (`include/hyq/adaptive.h`)
```c
enum {
    HYQ_METRIC_DIAG       = 1, /* O(P): exact 1-shift diagonal g_uu = (1 - F(theta + pi e_u)) / 4     */
    HYQ_METRIC_BLOCK_DIAG = 2, /* O(layers): commuting qubit-disjoint layer covariance Cov(P_a,P_b)/4 */
    HYQ_METRIC_FULL       = 3  /* O(P^2): exact 4-shift Mari-Bromley-Killoran overlap Hessian         */
};

typedef struct {
    size_t   struct_size;
    int32_t  metric_kind;       /* default BLOCK_DIAG for QNG, FULL for VarQITE                        */
    int32_t  overlap_mode;      /* 1=ADJOINT (default), 2=DESTRUCTIVE_SWAP, 3=SWAP_TEST                */
    int32_t  group_commuting;   /* 1 => QWC cliques on <H> (default 1)                                 */
    int32_t  clip_psd;          /* 1 => clip negative noisy metric eigenvalues before +lambda I (def 1)*/
    int32_t  enforce_monotonic; /* 1 => halve step up to max_backtracks if E rises (default 0)         */
    int32_t  max_backtracks;    /* >= 0 (default 4 when enforce_monotonic == 1)                        */
    size_t   max_steps;         /* >= 1 (default 100)                                                  */
    double   step_size;         /* QNG: eta > 0 (def 0.1); VarQITE: dtau > 0 (def 0.05)                */
    double   reg_lambda;        /* Tikhonov damping lambda >= 1e-12 (default 1e-3)                     */
    double   grad_tol;          /* stop when ||grad E||_inf <= grad_tol (default 1e-6)                 */
    uint64_t shots_per_group;   /* 0 => exact; > 0 => sampled QWC + overlap shots                      */
    uint64_t metric_shots;      /* 0 => follows shots_per_group                                        */
    uint64_t seed;
} hyq_qng_options;

typedef struct {
    size_t   struct_size;
    size_t   max_ops;               /* max appended pool operators >= 1 (default 12)                   */
    int32_t  use_exact_gradients;   /* 0 => 1 shadow batch/step (def); 1 => shots=0 exact <i[A_k,H]/2> */
    int32_t  allow_repeat_adjacent; /* 0 => forbid k* == k_prev when pool_size > 1 (default 0)         */
    int32_t  mom_k;                 /* shadow median-of-means blocks >= 1 (default 5)                  */
    int32_t  inner_opt_kind;        /* 1=COBYLA (def), 2=SPSA, 3=CMAES, 4=QNG_BLOCK_DIAG               */
    size_t   inner_max_evals;       /* optimizer budget per macro-step (default 250)                   */
    size_t   n_snapshots;           /* shadow settings S per macro-step (default 1024)                 */
    uint64_t shadow_reps;           /* shots per shadow setting >= 1 (default 1)                       */
    uint64_t inner_shots_per_group; /* inner VQE shots per QWC group (0 => exact)                      */
    int32_t  group_commuting;       /* inner VQE QWC grouping (default 1)                              */
    int32_t  fold;                  /* odd >= 1 (default 1)                                            */
    double   grad_tol;              /* stop when max_k |g_k| < grad_tol (default 1e-3)                 */
    double   inner_rhobeg;          /* COBYLA rhobeg / SPSA a / CMAES sigma0 / QNG lr (0 => default)   */
    const double *ro_u;             /* optional [nqubits] shadow readout inverse                       */
    const double *ro_d;             /* optional [nqubits] shadow readout inverse                       */
    uint64_t seed;
} hyq_shadow_adapt_options;

void hyq_qng_options_init         (hyq_qng_options *opts);
void hyq_varqite_options_init     (hyq_qng_options *opts);
void hyq_shadow_adapt_options_init(hyq_shadow_adapt_options *opts);

hyq_alg *hyq_qng_new         (const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0,
                              const hyq_qng_options *opts);
hyq_alg *hyq_varqite_new     (const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0,
                              const hyq_qng_options *opts);
hyq_alg *hyq_shadow_adapt_new(const hyq_circuit *ref_circuit, const hyq_observable *H,
                              const hyq_observable *pool, size_t pool_size,
                              const hyq_shadow_adapt_options *opts);

int hyq_qng_trajectory(const hyq_alg *alg, size_t *nsteps_out, const double **energies_out);
int hyq_shadow_adapt_circuit(const hyq_alg *alg, hyq_owned_circuit **out);
int hyq_shadow_adapt_history(const hyq_alg *alg, size_t *nsteps_out, const int32_t **pool_indices_out,
                             const double **max_grads_out, const double **energies_out);
```

## 2. Exact Math & Hardening
- **Untied Pauli-Rotation Occurrence Lowering (`qng_varqite.c`):** Lower `PRX(a0,a1) -> RZ(-a1); RX(a0); RZ(+a1)` and `U3(a0,a1,a2) -> RZ(a2); RY(a0); RZ(a1)` so every active parameterized occurrence $u$ (`scale != 0`, `param == p(u)`) is a single Pauli generator $\exp(-i\frac{\tilde{\theta}_u}{2} P_u)$ with $\tilde{\theta}_u = s_u \theta_{p(u)} + b_u$ (`scale=1, shift=0`, content-hashed `id`, unused `param=-1`, Traps `#35/#39/#49`).
- **Exact Parameter-Shift Gradient:** $\partial_{\tilde{\theta}_u} E = \frac{1}{2}[E(\tilde{\theta}+\frac{\pi}{2}e_u)-E(\tilde{\theta}-\frac{\pi}{2}e_u)]$, chain-rule $\partial_{\theta_p} E = \sum_{u:p(u)=p} s_u \partial_{\tilde{\theta}_u} E$.
- **Fubini-Study Metric Tensor $g_{pq} = \sum_{u,v} s_u s_v \tilde{g}_{uv}$:**
  - `DIAG`: $\tilde{g}_{uu} = (1 - F(\tilde{\theta}, \tilde{\theta}+\pi e_u))/4$.
  - `BLOCK_DIAG`: ASAP qubit-disjoint layers $L_b$, prefix item measures commuting $\{P_u \in L_b\}$ yielding $\tilde{g}_{uv} = \frac{1}{4}(\langle P_u P_v\rangle - \langle P_u\rangle\langle P_v\rangle) \succeq 0$.
  - `FULL`: diagonal above + exact 4-shift Hessian $\tilde{g}_{uv} = -\frac{1}{8}[F_{++} - F_{+-} - F_{-+} + F_{--}]$ at $(\pm\frac{\pi}{2}, \pm\frac{\pi}{2})$.
- **SPD Solve:** Symmetrize $g$, scaled Jacobi ($g/\max|g|$, Trap `#30`), clip $\mu_k \leftarrow \max(0, \mu_k)$ when `clip_psd == 1`, solve $(g_{\text{PSD}} + \lambda I)\Delta\theta = -\alpha \nabla E$ with **QNG** $\alpha = \eta$ and **McLachlan VarQITE** $\alpha = \frac{1}{2}\Delta\tau$. Validate `isfinite` on $\theta_{\text{next}}$ and `scale*theta_next+shift` (`HYQ_E_NUMERIC`, Trap `#48`). `report.values = [E_final, theta_final[0..P-1]]`.
- **Shadow-Pool ADAPT-VQE (`shadow_adapt.c`):** Precompute $C_k = \frac{i}{2}[A_k, H]$ via mod-4 Pauli anti-commutator algebra (merge duplicate `(x,z)`, validate `isfinite(2.0 * coeff)`, Trap `#48`). Each macro-step $m$: screen all $M$ gradients from **one** `HYQ_COUNTS` shadow batch (keyed on `ve_mix(seed ^ (uint64_t)m)`, Trap `#8`; `mom_k <= S`, degree-1 linear avoids Trap `#51`) or 1 exact `HYQ_AVERAGES` item (`use_exact_gradients=1`). Stop if $|g_{k^*}| < \text{grad\_tol}$; else append $\exp(-i\frac{\theta_m}{2} A_{k^*})$, rebuild content-hashed `hyq_owned_circuit`, re-optimize $\theta[0..m]$. Memory $O(M|H| + S n)$, zero $2^n \times 2^n$ allocations.

## 3. Kill Gates & 3-Host Verification
1. **Exact scale/tying gradient & metric identity gate:** parameter-shift gradient & `DIAG`/`BLOCK_DIAG`/`FULL` $g_{pq}$ match central complex-step / exact tangent statevectors to `< 1e-11` across circuits with `scale = -0.5, +2.3`, non-zero `shift`, `PRX`, `U3`, tied Givens/UCCSD params, and $g_{00}(R_Z(\theta)|0\rangle) == 0$.
2. **McLachlan VarQITE exact trajectory gate:** 2Q/3Q expressive ansatz, small-step `hyq_varqite_new` (`dtau=0.01`, `FULL`) tracks exact normalized $e^{-\tau H}|\psi(0)\rangle/\|e^{-\tau H}|\psi(0)\rangle\|$ within `< 1e-3` across $\tau \in [0, 1.5]$ monotonically; `QNG` (`BLOCK_DIAG`) reaches `< 1e-5` ground error in $\le 3\times$ fewer evaluations than gradient descent / SPSA.
3. **Shadow-Pool ADAPT-VQE screening & accuracy gate:** 4Q (`n_modes = 4`) JW Hamiltonian with 20-operator pool: `use_exact_gradients=1` reaches `< 1e-6` ground error in $\le 4$ operators; shadow mode (`n_snapshots=1500, mom_k=5`) issues **exactly 1 shadow `HYQ_COUNTS` request per macro-step** (`HYQ_FLAG_EXACT == 0`), picks true non-zero symmetry-sector operators, beats equal-depth random-pool control by `> 10×`.
4. **Build, sanitizers, GPU & firewall:** C + Py pass on Air (UBSan), `laptop-02` (ASan+UBSan), `laptop-01` (CUDA `sm_86` + ASan+UBSan+LSan + GPU smoke parity); `make test ctest` pass (confirming both `CMakeLists.txt` & `alg/CMakeLists.txt`); `_tools/check_boundaries.py` `pass`, `_tools/links.py` `0 broken`.
