/* hyq/excited.h - excited-state algorithms (r023b): regularized Hermitian GEVP, operator quantum subspace expansion
   (QSE), multi-state non-orthogonal quantum Krylov diagonalization (NO-QKD), variational quantum deflation (VQD)
   and subspace-search VQE (SSVQE). Additive to HYQ_ABI = 3: includes core.h, opt.h and primitives.h only; pure
   C99, no mutable global state.

   Conventions
   - Pauli strings use the core.h (x, z) masks (Y where both bits are set) with P(x, z) = i^popc(x & z) X^x Z^z, so
     P(x1, z1) P(x2, z2) = i^e P(x1 ^ x2, z1 ^ z2), e = popc(x1 & z1) + popc(x2 & z2) - popc((x1^x2) & (z1^z2))
     + 2 popc(z1 & x2) (mod 4).
   - Every circuit the algorithms build (basis tails, Hadamard-test bodies, adjoint / SWAP-test composites,
     SSVQE preparations) is a content-hashed hyq_owned_circuit (no heap address in any id, Trap #35 / #49).
   - shots_per_group == 0 asks the backend for direct expectation values (HYQ_FLAG_EXACT on simulators); > 0 uses
     qubit-wise-commuting basis tails with diagonal observables (QPU-equivalent). Items are HYQ_AVERAGES unless
     stated, so hyq_zne_new / hyq_readout_fix_new compose; fold defaults to 1 (Trap #9).
   - Every bound angle scale * theta[k] + shift is checked finite before a request is issued (HYQ_E_NUMERIC,
     Trap #48); constructors return NULL on invalid arguments (bad options, sizes, circuits, masks, weights).

   Reports
   - QSE / NO-QKD: values = [E_0 .. E_{k-1}, sigma_0 .. sigma_{k-1}], k = min(n_states, kept rank), eigenvalues
     ascending; sigma_m is the first-order propagated standard error sum_u (c_m^dag (dH/dq_u - E_m dS/dq_u) c_m)^2
     Var(q_u) over the measured scalars q_u (0 in exact mode; intra-group covariances are ignored). error = max
     sigma_m when sampled, else the GEVP residual max_m ||H c_m - E_m S c_m||_2 / max(1, |E_m|).
   - VQD: values = [E_0 .. E_{K-1}, theta_0* .., theta_{K-1}* ..] with E_k the UNPENALIZED <H> re-measured at
     theta_k*; error = max_k sqrt(Var E_k). SSVQE: values = [E_0 .. E_{K-1}, theta* ..], E_k = <x_k| U^dag H U |x_k>
     in input order; error = max_k sqrt(Var E_k). problem_size = quantum_size = 2^n. */
#ifndef HYQ_EXCITED_H
#define HYQ_EXCITED_H

#include "core.h"
#include "opt.h"
#include "primitives.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HYQ_EXCITED_OVERLAP_ADJOINT          = 1, /* U(theta_j*)^dag U(theta)|0>: P(0...0) (AVERAGES projector n <= 12, COUNTS key 0 when sampled) */
    HYQ_EXCITED_OVERLAP_DESTRUCTIVE_SWAP = 2, /* 2n qubits: 4^n diagonal observable (n <= 6) or COUNTS parity when sampled */
    HYQ_EXCITED_OVERLAP_SWAP_TEST        = 3  /* 2n + 1 qubits: <Z_anc> = |<psi|psi_j>|^2                      */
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

/* Regularized Hermitian generalized eigenproblem H c = E S c (row-major dim x dim; Hi / Si may be NULL = real).
   S and H are Hermitized, S is scaled by s_max = max |S_ij| (s_max == 0 => HYQ_E_NUMERIC), diagonalized by complex
   Jacobi with tau = max(sv_tol, 1e-12) * max_a |sigma_a|: any sigma < -tau (S not PSD) => HYQ_E_NUMERIC;
   eigen-directions with sigma > tau are kept (rank r, none => HYQ_E_NUMERIC);
   H is scaled by h_max = max |H_ij| (h_max == 0 => all E = 0). Outputs (dim-sized, only the first r entries /
   columns are meaningful, the rest are zero): eigvals_out ascending; eigvecs_*_out[i * dim + m] = component i of
   the S-orthonormal eigenvector m (optional, may be NULL); cond_s_out = sigma_max / sigma_min over the kept
   directions (optional). Non-finite input => HYQ_E_NUMERIC; dim == 0 or NULL required pointers => HYQ_E_ARG. */
int hyq_gevp_solve_hermitian(size_t dim, const double *Hr, const double *Hi, const double *Sr, const double *Si,
                             double sv_tol, size_t *rank_out, double *eigvals_out,
                             double *eigvecs_re_out, double *eigvecs_im_out, double *cond_s_out);

/* QSE in span{E_i |psi>}, psi = ref_state(ref_theta)|0>: S_ij = <E_i E_j>, H_ij = <E_i H E_j> (E_i Hermitian Pauli
   sums; include the identity operator to keep psi itself). One request measures every distinct non-identity
   product Pauli. */
hyq_alg *hyq_qse_new  (const hyq_circuit *ref_state, const double *ref_theta, const hyq_observable *H,
                       const hyq_observable *excit_ops, size_t n_ops, const hyq_qse_options *opts);
/* NO-QKD in span{U_i(theta_i)|0>} (n_states >= 1 circuits of equal width n <= 61): H_ii by n-qubit expectation /
   QWC cliques, S_ij and H_ij (i < j) by one (n + 1)-qubit CTRL_BOTH Hadamard body per pair with anc X / Y bases
   (2 C shared-body tails when sampled). state_thetas[i] may be NULL when U_i has no parameters. */
hyq_alg *hyq_noqkd_new(const hyq_circuit *const *states, const double *const *state_thetas, size_t n_states,
                       const hyq_observable *H, const hyq_noqkd_options *opts);
/* VQD: state k minimizes E(theta) + sum_{j<k} beta_j |<psi(theta)|psi(theta_j*)>|^2 (overlap_mode), optimizer k from
   optimizers_optional[k] (borrowed, distinct, complete vtable, nparams of the ansatz) or created internally (default_opt_kind,
   max_evals_per_state, x0 = init_thetas row k or a seeded uniform draw in [-1, 1]). nparams >= 1. */
hyq_alg *hyq_vqd_new  (const hyq_circuit *ansatz, const hyq_observable *H,
                       hyq_opt *const *optimizers_optional, const hyq_vqd_options *opts);
/* SSVQE: one optimizer (borrowed) minimizes sum_k w_k <x_k| U(theta)^dag H U(theta) |x_k>. */
hyq_alg *hyq_ssvqe_new(const hyq_circuit *ansatz, const hyq_observable *H, hyq_opt *opt,
                       const hyq_ssvqe_options *opts);

/* After the GEVP of a finished QSE / NO-QKD: kept rank and cond(S). HYQ_E_ARG if alg is not a finished QSE / NO-QKD. */
int hyq_qse_diagnostics(const hyq_alg *alg, size_t *kept_rank_out, double *cond_s_out);
/* Largest |<psi_k*|psi_j*>|^2 (j < k) measured at the final VQD points (0.0 for K == 1). HYQ_E_ARG if not a VQD
   or the run has not finished. */
int hyq_vqd_max_overlap(const hyq_alg *alg, double *max_offdiag_fidelity_out);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_EXCITED_H */
