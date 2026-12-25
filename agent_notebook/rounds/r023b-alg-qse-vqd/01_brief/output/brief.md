# `r023b-alg-qse-vqd` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute immediately after pushing `r023a` (while Carbon audits `r023a`), commit & push when `r023b/02_strike/output/check.md` starts with `pass:`, then proceed directly to `r023c`.
- **Design Authority:** Carbon-High (`864ff0b4`). **Zero edits** to frozen `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa,gpu,shadows,primitives,ansatz}.h` or `py/hyq/_abi.py`. `HYQ_ABI` stays `3`.
- **Owned Deliverables:**
  - `include/hyq/excited.h` (`#include "core.h"`, `"opt.h"`, `"primitives.h"` ONLY; add to `Makefile` `build/header_check.stamp`)
  - `alg/src/qse.c`, `alg/src/vqd.c` (**IMPORTANT:** register in ALL FOUR build files: root `Makefile` `UNIFIED_C_SRCS`, `alg/Makefile`, `alg/CMakeLists.txt` `hyq_alg`, AND root `CMakeLists.txt` `hyq_shared`!)
  - `py/hyq/excited.py` (mirroring `py/hyq/{shadows,primitives,ansatz}.py`: `_SIGS` table, `HAVE_*_SYMBOLS`, import-time `struct_size == ctypes.sizeof(...)`, Trap `#47` strict `bool` guards, Trap `#38` `Handle` borrow counting) + re-exports in `py/hyq/__init__.py`
  - `alg/tests/test_excited.c`, `py/tests/test_excited.py`
- **Inputs (<= 6):** `include/hyq/core.h`, `include/hyq/opt.h`, `include/hyq/primitives.h`, `py/hyq/ansatz.py`, `_shared/abi-rules.md`, `_shared/traps.md`.
- **Do NOT load:** `sim/src/`, `compile/src/`, `_shared/blueprint.md`, or prior unrelated rounds.
- **Domain-Word Firewall (`_tools/check_boundaries.py`):** ZERO occurrences of `epanet|wntr|pump|molecule|orbital` anywhere in `.h/.c/.cpp/.py` (use `n_modes`, `n_spatial`, `spin_mode`). Never stage the 6 dirty `.gitkeep`s; never touch `snellius`.

## 1. Exact C99 Signatures & Struct Layouts (`include/hyq/excited.h`)
```c
enum {
    HYQ_EXCITED_OVERLAP_ADJOINT          = 1,
    HYQ_EXCITED_OVERLAP_DESTRUCTIVE_SWAP = 2,
    HYQ_EXCITED_OVERLAP_SWAP_TEST        = 3
};

typedef struct {
    size_t   struct_size;
    int32_t  n_states;        /* eigenvalues to report >= 1 (default 2; clamped to kept rank r) */
    int32_t  group_commuting; /* 1 => QWC clique grouping on unique product Paulis (default 1)  */
    int32_t  fold;            /* odd >= 1 (default 1; Trap #9: keep ZNE off by default!)        */
    int32_t  reserved;
    uint64_t shots_per_group; /* 0 => direct <Q_u> (HYQ_FLAG_EXACT); > 0 => QWC basis tails     */
    double   sv_tol;          /* relative S cutoff sigma > sv_tol * sigma_max (default 1e-8)    */
    uint64_t seed;
} hyq_qse_options;

typedef struct {
    size_t   struct_size;
    int32_t  n_states;         /* eigenvalues to report >= 1 (default 2)                         */
    int32_t  group_commuting;  /* 1 => QWC cliques for <psi_i|H|psi_j> (default 1)               */
    int32_t  measure_diagonal; /* 0 => S_ii = 1.0 exact; 1 => measure S_ii via Hadamard overlap  */
    int32_t  fold;             /* odd >= 1 (default 1; Trap #9)                                  */
    uint64_t shots_per_group;  /* 0 => exact; > 0 => Hadamard test + QWC tails                   */
    double   sv_tol;           /* relative S cutoff (default 1e-8)                               */
    uint64_t seed;
} hyq_noqkd_options;

typedef struct {
    size_t        struct_size;
    int32_t       n_states;            /* K >= 1 excited states 0..K-1 (default 2)               */
    int32_t       overlap_mode;        /* HYQ_EXCITED_OVERLAP_* (default ADJOINT)                */
    int32_t       group_commuting;     /* 1 => QWC cliques for <H> (default 1)                   */
    int32_t       default_opt_kind;    /* optimizers==NULL: 1=COBYLA (def), 2=SPSA, 3=CMAES      */
    size_t        max_evals_per_state; /* used when optimizers == NULL (default 300)             */
    uint64_t      shots_per_group;     /* <H> shots per QWC group (0 => exact)                   */
    uint64_t      overlap_shots;       /* 0 => follows shots_per_group                           */
    double        beta_default;        /* >0 fallback; 0.0 => 2.5*||H_non_id||_1 + 1.0           */
    const double *betas;               /* optional [n_states - 1] penalties > 0                  */
    const double *init_thetas;         /* optional [n_states * nparams] when optimizers == NULL  */
    uint64_t      seed;
} hyq_vqd_options;

typedef struct {
    size_t          struct_size;
    int32_t         n_states;        /* K >= 1 orthogonal inputs (default 2)                    */
    int32_t         group_commuting; /* 1 => QWC cliques (default 1)                            */
    uint64_t        shots_per_group; /* 0 => exact                                              */
    const uint64_t *basis_states;    /* optional [K] distinct bitstrings < 2^n (NULL => 0..K-1) */
    const double   *weights;         /* optional [K] strictly decreasing > 0 (NULL => K..1)     */
    uint64_t        seed;
} hyq_ssvqe_options;

void hyq_qse_options_init  (hyq_qse_options *opts);
void hyq_noqkd_options_init(hyq_noqkd_options *opts);
void hyq_vqd_options_init  (hyq_vqd_options *opts);
void hyq_ssvqe_options_init(hyq_ssvqe_options *opts);

int hyq_gevp_solve_hermitian(size_t dim, const double *Hr, const double *Hi, const double *Sr, const double *Si,
                             double sv_tol, size_t *rank_out, double *eigvals_out,
                             double *eigvecs_re_out, double *eigvecs_im_out, double *cond_s_out);

hyq_alg *hyq_qse_new  (const hyq_circuit *ref_state, const double *ref_theta, const hyq_observable *H,
                       const hyq_observable *excit_ops, size_t n_ops, const hyq_qse_options *opts);
hyq_alg *hyq_noqkd_new(const hyq_circuit *const *states, const double *const *state_thetas, size_t n_states,
                       const hyq_observable *H, const hyq_noqkd_options *opts);
hyq_alg *hyq_vqd_new  (const hyq_circuit *ansatz, const hyq_observable *H,
                       hyq_opt *const *optimizers_optional, const hyq_vqd_options *opts);
hyq_alg *hyq_ssvqe_new(const hyq_circuit *ansatz, const hyq_observable *H, hyq_opt *opt,
                       const hyq_ssvqe_options *opts);

int hyq_qse_diagnostics(const hyq_alg *alg, size_t *kept_rank_out, double *cond_s_out);
int hyq_vqd_max_overlap(const hyq_alg *alg, double *max_offdiag_fidelity_out);
```

## 2. Exact Math & Numerical Hardening
- **Operator QSE (`qse.c`):** Expand $E_i^\dagger E_j = E_i E_j$ and $E_i^\dagger H E_j = E_i H E_j$ via exact mod-4 Pauli product $P(x_1,z_1)P(x_2,z_2) = i^e P(x_1\oplus x_2, z_1\oplus z_2)$ with $e = (\mathrm{popc}(x_1\wedge z_1)+\mathrm{popc}(x_2\wedge z_2)-\mathrm{popc}((x_1\oplus x_2)\wedge(z_1\oplus z_2))+2\,\mathrm{popc}(z_1\wedge x_2)) \bmod 4 \in \{0,1,2,3\}$ (preserve complex $S_{ij}, H_{ij}$ when $e \in \{1,3\}$). Deduplicate non-identity product Paulis, QWC-group, issue **one** request on `(ref_state, ref_theta)`.
- **Multi-State NO-QKD (`qse.c`):** Diagonal $H_{ii}$ via $n$-qubit QWC cliques. Off-diagonal $i < j$ via one $(n+1)$-qubit `hyq_prim_overlap_hadamard_new(U_i, U_j, HYQ_OVERLAP_CTRL_BOTH, HYQ_PRIM_BODY_ONLY)` body measuring $S_{ij}$ and $H_{ij}$ across $2C$ shared-body basis tails (never `CTRL_UDAG_U`).
- **Regularized Hermitian GEVP (`hyq_gevp_solve_hermitian`):** Validate `isfinite`, Hermitize $S, H$, scale $\tilde{S} = S / s_{\max}$ ($s_{\max} > 0$, else `HYQ_E_NUMERIC`), complex Hermitian Jacobi (`!(r > 1e-30)` Trap `#33`), keep $\tilde{\sigma}_a > \max(\text{sv\_tol}, 10^{-12})\tilde{\sigma}_{\max}$ (`r == 0 -> HYQ_E_NUMERIC`, Trap `#32`), form $W_{i,\alpha} = U_{i,a_\alpha}/\sqrt{\tilde{\sigma}_{a_\alpha} s_{\max}}$, scale $h_{\max} = \max|H|$ ($h_{\max}==0 \implies E_m=0$, Trap `#30`), diagonalize $W^\dagger (H/h_{\max}) W$, return ascending $E_m$, S-orthonormal eigenvectors, and residual `max ||H c - E S c||_2 / max(1, |E|)` (`isfinite` before `fmax`, Trap `#32`).
- **VQD (`vqd.c`):** Minimize $L_k(\theta) = E(\theta) + \sum_{j<k}\beta_j F(\theta, \theta_j^*)$ with selectable `ADJOINT`/`DESTRUCTIVE_SWAP`/`SWAP_TEST`. At `opt_k->best()`, run a final pure `<H>` evaluation so `report.values = [E_0..E_{K-1}, theta_0*.., theta_{K-1}*..]` reports **unpenalized** physical energies.
- **SSVQE (`vqd.c`):** Reject non-strictly-decreasing or non-positive `weights` and duplicate or out-of-range `basis_states`; prepend `X` on set bits of $x_k$ (content-hashed `id`, Traps `#35/#49`); feed $\sum_k w_k E_k(\theta)$ and $\sum_k w_k^2 \mathrm{Var}(E_k)$ to `opt->tell`; report `values = [E_0..E_{K-1}, theta*..]`.
- Validate all bound `scale * theta[k] + shift` finite (`HYQ_E_NUMERIC`, Trap `#48`).

## 3. Kill Gates & 3-Host Verification
1. **GEVP rank-deficiency & scale invariance:** duplicate/collinear operators ($\det S = 0$) and rescaled $10^{-150} H$, $10^{+150} H$ recover exact non-redundant spectrum to `< 1e-10` relative error, zero `NaN` / ghost eigenvalues.
2. **QSE & NO-QKD physics gate:** 4Q (`n_modes = 4`) transverse-field Heisenberg/fermionic Hamiltonian: Pauli-excitation QSE and 4-state NO-QKD recover $E_0, E_1, E_2$ within `< 1e-6` (exact) and `3.5 sigma` at `shots_per_group = 8192` (`HYQ_FLAG_EXACT == 0`), beating equal-budget random-subspace control (Trap `#2`).
3. **VQD 3-mode parity & SSVQE:** 3Q non-commuting Hamiltonian (`ry_cz`, Trap `#1`): `ADJOINT`, `DESTRUCTIVE_SWAP`, `SWAP_TEST` VQD plus SSVQE (`w=[3,2,1]`) converge to exact $E_0 < E_1 < E_2$ within `< 2e-3` with `< 5e-3` off-diagonal state overlap; `weights=[2,2]` rejected (`NULL` / `ValueError`).
4. **Build, sanitizers, GPU & firewall:** C + Py suites pass on Air (UBSan), `laptop-02` (ASan+UBSan), and `laptop-01` (CUDA `sm_86` + ASan+UBSan+LSan + GPU smoke parity); `make test ctest` pass (verifying `CMakeLists.txt` + `alg/CMakeLists.txt` shared-lib symbols!); `_tools/check_boundaries.py` `pass`, `_tools/links.py` `0 broken`.
