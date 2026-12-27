/*
 * qising/solvers.h - linear systems, binary least squares and large
 * neighbourhood search on top of the qising samplers (QISING_ABI = 1).
 *
 * Pure C99. Includes "qising/core.h" only. Every struct carries struct_size
 * (0 or sizeof accepted) and keeps the LP64 layout noted beside it.
 */
#ifndef QISING_SOLVERS_H
#define QISING_SOLVERS_H

#include "qising/core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum qising_matrix_type_e {
    QISING_MATRIX_GENERAL = 0, /* min 1/2 ||A x - b||^2 (square or rectangular) */
    QISING_MATRIX_SPD     = 1  /* min 1/2 x^T A x - b^T x (A symmetric > 0)     */
} qising_matrix_type_e;

typedef enum qising_precond_e {
    QISING_PRECOND_NONE   = 0,
    QISING_PRECOND_JACOBI = 1, /* diagonal equilibration                         */
    QISING_PRECOND_IC0    = 2  /* REF_KRYLOV_FP64: zero fill incomplete Cholesky.
                                  The Ising path never forms the dense
                                  L^-1 A L^-T and uses the Jacobi
                                  equilibration instead.                       */
} qising_precond_e;

typedef enum qising_encoding_e {
    /* u = c + sum_a w_a s_a, c = -2^-B, w_0 = -1/2, w_a = 2^-(a+1) (a >= 1):
       the two's complement grid {-1, -1 + 2^(1-B), ..., 1 - 2^(1-B)},
       exactly 0.0 at all spins -1. 2 <= B <= 53.                             */
    QISING_ENC_BALANCED_BINARY = 0,
    /* u = (1/B) sum_a s_a: unit coupler ratio, {-1, 0, +1} at B = 2. B >= 1. */
    QISING_ENC_EQUAL_WEIGHT    = 1
} qising_encoding_e;

typedef struct qising_linsolver qising_linsolver_t;

/* LP64: 208 bytes. */
typedef struct qising_linsolve_options_t {
    size_t   struct_size;          /* sizeof(qising_linsolve_options_t) or 0     */
    qising_sample_options_t inner_sample_opts;
                                   /* sampler of every outer step; backend
                                      QISING_BACKEND_REF_KRYLOV_FP64 runs FP64
                                      PCG (SPD) / CGLS (GENERAL) instead        */
    int32_t  matrix_type;          /* qising_matrix_type_e     (default GENERAL) */
    int32_t  precond;              /* qising_precond_e         (default JACOBI)  */
    int32_t  encoding;             /* qising_encoding_e (default BALANCED_BINARY)*/
    int32_t  bits_per_var;         /* B: BALANCED 2..53, EQUAL >= 1 (default 8)  */
    int32_t  max_outer_iters;      /* outer steps (Krylov iterations for
                                      REF_KRYLOV_FP64), >= 1     (default 20)    */
    int32_t  use_line_search;      /* 0: discrete trust-region acceptance;
                                      1: exact line search along the sampled
                                      step, stamps QISING_FLAG_LINE_SEARCH
                                                                 (default 0)     */
    int32_t  factored_cuda_sb;     /* 1: factored CUDA bifurcation (r024c);
                                      E_UNSUPPORTED until then   (default 0)     */
    int32_t  reserved;             /* must be 0                                  */
    double   rel_tol;              /* converged when ||r|| <= atol + rel_tol ||b||
                                                                 (default 1e-10) */
    double   atol;                 /* absolute residual tolerance (default 0.0)  */
} qising_linsolve_options_t;

void qising_linsolve_options_init(qising_linsolve_options_t *opts);

/* LP64: 72 bytes. status: 0 converged, 1 iteration budget or step collapse,
 * < 0 error code. rel_residual = ||b - A x|| / ||b|| (b = 0: relative to
 * ||b - A x_0||, and 0.0 when x_0 = 0). */
typedef struct qising_linsolve_stats_t {
    size_t   struct_size;          /* sizeof(qising_linsolve_stats_t) or 0       */
    int32_t  status;
    int32_t  outer_iters;          /* outer steps run (accepted + rejected)      */
    uint32_t flags;                /* QISING_FLAG_* (inner sampler flags OR-ed)  */
    int32_t  num_logical_spins;    /* n_cols * B (0 for REF_KRYLOV_FP64)         */
    int64_t  num_couplers;         /* couplers of the encoded model              */
    double   rel_residual;
    double   final_box_delta;      /* trust box half width at exit (scaled)      */
    double   min_ising_energy;     /* lowest inner energy of the last step       */
    double   mean_accept_rate;     /* accepted outer steps / outer steps         */
    double   wall_time_sec;
} qising_linsolve_stats_t;

void qising_linsolve_stats_init(qising_linsolve_stats_t *stats);

/* ---- two phase linear solver --------------------------------------------- */
/* opts == NULL uses qising_linsolve_options_init() defaults; the options are
 * copied. The solver keeps ctx for error reporting and sampling. */
int32_t qising_linsolver_create(qising_context_t *ctx,
                                const qising_linsolve_options_t *opts,
                                qising_linsolver_t **out);
void    qising_linsolver_destroy(qising_linsolver_t *solver);

/* Phase 1: cache the symbolic structure (CSR pattern, its transpose, the
 * pattern of A^T A for GENERAL, the encoded spin topology and its hash). With
 * an EXT_PHYSICAL_QPU inner backend the embedding hook runs here. row_ptr has
 * n_rows + 1 entries starting at 0; column indices lie in [0, n_cols) and are
 * unique within a row. SPD requires n_rows == n_cols. */
int32_t qising_linsolver_analyze_csr(qising_linsolver_t *solver, int32_t n_rows,
                                     int32_t n_cols, const int64_t *row_ptr,
                                     const int32_t *col_ind);

/* Encoded topology of the analysed pattern; any pointer may be NULL. */
int32_t qising_linsolver_get_topology(const qising_linsolver_t *solver,
                                      int32_t *num_logical_spins,
                                      int64_t *num_couplers,
                                      uint64_t *topology_hash);

/* Phase 2: values (nnz entries on the analysed pattern), b (n_rows) and
 * x_inout (n_cols; read as the initial guess when use_initial_guess == 1,
 * otherwise zeros) are never modified except x_inout, which receives the
 * solution. stats_out may be NULL. Returns QISING_OK when the solve ran
 * (stats.status 0 or 1), or an error code (E_NUMERIC on non-positive
 * curvature p^T A p <= 0, p != 0, or a non-positive diagonal).
 *
 * Outer step k: sample the encoded model of 1/2 u^T M u - u^T rho / delta,
 * judge every read by the exact FP64 change of the objective (residual
 * recomputed as b - A x) and accept the best one iff that change is < 0 and,
 * for SPD, the Jacobi weighted residual ||S r|| does not grow (S = diag(A)^-1/2,
 * so this is ||r|| when diag(A) is constant). A rejected step halves delta; a
 * step with ||u||_inf >= 3/4 doubles it; otherwise delta shrinks towards the
 * Cauchy step length, by at most 2^(B-2). delta_0 is the Cauchy step. */
int32_t qising_linsolver_solve_csr(qising_linsolver_t *solver, const double *values,
                                   const double *b, double *x_inout,
                                   int32_t use_initial_guess,
                                   qising_linsolve_stats_t *stats_out);

/* ---- the encoding itself (also used by the solver) ------------------------ */
/* Spin model with E(s) == 1/2 u^T M u - u^T rho / delta for u = decode(s),
 * where M is n x n in CSR (any storage; the quadratic form of its symmetric
 * part is encoded) and spin alpha(p, a) = p * B + a. */
int32_t qising_linsolve_encode_bqm(qising_context_t *ctx, int32_t n,
                                   const int64_t *row_ptr, const int32_t *col_ind,
                                   const double *values, const double *rho,
                                   double delta, int32_t encoding,
                                   int32_t bits_per_var, qising_bqm_t **out);
/* Replace only h and E_0 of a model made by qising_linsolve_encode_bqm with
 * the same M for a new (rho, delta); J and topology_hash stay untouched. */
int32_t qising_linsolve_reencode_rhs(qising_context_t *ctx, qising_bqm_t *bqm,
                                     int32_t n, const int64_t *row_ptr,
                                     const int32_t *col_ind, const double *values,
                                     const double *rho, double delta,
                                     int32_t encoding, int32_t bits_per_var);
/* u_out[p] = c + sum_a w_a spins[p * B + a] (spins +-1). */
int32_t qising_linsolve_decode(int32_t encoding, int32_t bits_per_var, int32_t n,
                               const int8_t *spins, double *u_out);

/* ---- binary / L0 least squares ------------------------------------------ */
/* min over x in {0,1}^n_cols of 1/2 ||A x - b||^2 + l0_penalty * ||x||_0,
 * assembled exactly as a QUBO. In OPTIMIZE mode the QPBO roof-duality
 * presolve always runs (use_presolve is forced to 1). opts == NULL uses the
 * sampler defaults. x_binary_out (n_cols) receives the best sample;
 * residual_norm_out (may be NULL) its ||A x - b||_2; samples_out (may be
 * NULL) all samples in the binary domain, freed with qising_sampleset_free. */
int32_t qising_solve_binary_least_squares_csr(qising_context_t *ctx, int32_t n_rows,
                                              int32_t n_cols, const int64_t *row_ptr,
                                              const int32_t *col_ind,
                                              const double *values, const double *b,
                                              double l0_penalty,
                                              const qising_sample_options_t *opts,
                                              int8_t *x_binary_out,
                                              double *residual_norm_out,
                                              qising_sampleset_t **samples_out);

/* ---- large neighbourhood search ------------------------------------------ */
/* Greedy local incumbent, then max_lns_iters rounds: grow a neighbourhood of
 * at most subproblem_size spins from a frustrated / high gain seed, fold the
 * complement into h and E_0, solve it with sub_opts and splice the result
 * back when it does not raise the energy. One final 1-flip polish runs in
 * OPTIMIZE mode with greedy_polish == 1. *best_out holds one read in the
 * model's vartype; mean_accept_rate = accepted splices / rounds. */
int32_t qising_solve_bqm_lns(qising_context_t *ctx, const qising_bqm_t *full_bqm,
                             int32_t subproblem_size, int32_t max_lns_iters,
                             const qising_sample_options_t *sub_opts,
                             qising_sampleset_t **best_out);

#ifdef __cplusplus
}
#endif

#endif /* QISING_SOLVERS_H */
