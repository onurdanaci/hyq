/* hyq/grad.h - circuit-aware gradients and optimizers (r025b): parameter-spectrum inspection, one-request exact
   parameter-shift gradients and Fubini-Study metrics, the Wierichs general shift rule as a hyq_opt bridge,
   (generalized) Rotosolve, quantum-natural SPSA (QN-SPSA), and a gradient-driven VQE runner for any hyq_grad_opt.
   Additive to HYQ_ABI = 3: includes core.h, opt.h, opt_ext.h and primitives.h only; pure C99, no mutable global
   state. Every circuit this module builds is an owned, content-hashed hyq_circuit (Trap #35 / #49).

   Conventions
   - Lowering (same as adaptive.h). Every active angle occurrence u (param >= 0, scale != 0) becomes one Pauli
     rotation exp(-i theta~_u / 2 P_u), theta~_u = s_u theta_{p(u)} + b_u.
     - PRX(a0, a1) becomes, in time order, RZ(-a1); RX(a0); RZ(+a1).
     - U3(a0, a1, a2) becomes RZ(a2); RY(a0); RZ(a1).
   - Spectrum. Parameter p with occurrences u (scales s_u) gives E(theta_p), a trigonometric polynomial with
     frequencies sum_u k_u s_u, k_u in {-1, 0, 1}.
     - p is commensurate when a base b_p > 0 exists such that every |s_u| / b_p is an integer m_u (relative
       tolerance 1e-12) and R_p = sum_u m_u <= the degree limit.
     - E is then a degree-R_p trigonometric polynomial of x = b_p theta_p.
     - A parameter with no occurrence is "unused": R_p = 0, commensurate, gradient exactly 0, never shifted.
     - Irrational scale ratios (e.g. QAOA with weights 1 and sqrt 2 on one gamma) are incommensurate (Trap #52).
   - Exact gradient of the untied lowered circuit (hyq_eval_psr_gradient, hyq_grad_vqe):
     dE/dtheta_p = sum_{u: p(u) = p} s_u (E(theta~ + pi/2 e_u) - E(theta~ - pi/2 e_u)) / 2.
     This is exact for every circuit, including irrational scales. Shifted energies are independent items, so
     Var(dE/dtheta_p) = sum_u s_u^2 / 4 (Var_u+ + Var_u-).
   - Wierichs general shift rule on the tied parameter (hyq_psr_opt):
     dE/dtheta_p = b_p sum_{mu=1..R} w_mu (E(x + d_mu) - E(x - d_mu)), with
       d_mu = (2 mu - 1) pi / (2R),
       w_mu = (-1)^(mu-1) / (4 R sin^2(d_mu / 2)),
       and the theta shift d_mu / b_p.
     Var = b_p^2 sum_mu w_mu^2 (Var_mu+ + Var_mu-).
   - Fubini-Study metric (generator P/2, the adaptive.h "1/4 Cov" convention): DIAG, BLOCK_DIAG and FULL exactly as
     in adaptive.h, mapped back to theta by g_pq = sum_{u in p, v in q} s_u s_v g~_uv.
   - Every theta, every lowered angle theta~_u, and every scale * theta[param] + shift of a request is checked
     finite before it is issued (HYQ_E_NUMERIC, Trap #48).
   - Constructors return NULL on invalid arguments. Options: NULL => defaults; struct_size must be
     sizeof(the struct).
   - shots == 0 asks for direct expectation values (HYQ_FLAG_EXACT on simulators). Otherwise <H> uses QWC tails
     and overlaps use the overlap_mode circuits:
     - ADJOINT: COUNTS key 0;
     - DESTRUCTIVE_SWAP: COUNTS parity;
     - SWAP_TEST: <Z_anc>. */
#ifndef HYQ_GRAD_H
#define HYQ_GRAD_H

#include "core.h"
#include "opt.h"
#include "opt_ext.h"
#include "primitives.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { HYQ_GRAD_MAX_DEGREE = 64 }; /* hard limit on R_p for inspection, the shift rule and Rotosolve */

/* metric kinds (DIAG / BLOCK_DIAG / FULL have the same values as adaptive.h's HYQ_METRIC_*) */
enum {
    HYQ_GRAD_METRIC_NONE       = 0,
    HYQ_GRAD_METRIC_DIAG       = 1,
    HYQ_GRAD_METRIC_BLOCK_DIAG = 2,
    HYQ_GRAD_METRIC_FULL       = 3
};

/* overlap circuits for metrics and QN-SPSA */
enum { HYQ_GRAD_OVERLAP_ADJOINT = 1, HYQ_GRAD_OVERLAP_DESTRUCTIVE_SWAP = 2, HYQ_GRAD_OVERLAP_SWAP_TEST = 3 };

/* ---- spectrum inspection ---- */
typedef struct {
    size_t  n_occurrences;   /* active occurrences after lowering                                          */
    int32_t fourier_degree;  /* R_p when commensurate (0 if unused); 0 when incommensurate                   */
    int32_t is_commensurate; /* 1 / 0 (degree limit HYQ_GRAD_MAX_DEGREE)                                     */
    double  base_scale;      /* b_p (0 if unused or incommensurate)                                          */
    double  max_abs_scale;   /* max_u |s_u| (0 if unused)                                                    */
} hyq_param_spectrum;

/* out [c->nparams]. HYQ_E_ARG on an invalid circuit or non-finite scale / shift. */
int hyq_inspect_param_spectrum(const hyq_circuit *c, hyq_param_spectrum *out);

/* ---- one-request evaluators ---- */
typedef struct {
    size_t   struct_size;
    uint64_t shots_per_group; /* 0 => exact (default 0)                                                     */
    uint64_t metric_shots;    /* 0 => follows shots_per_group                                               */
    int32_t  group_commuting; /* 1 => QWC cliques for <H> (default 1)                                       */
    int32_t  fold;            /* odd >= 1 (default 1)                                                       */
    int32_t  metric_kind;     /* hyq_eval_fubini_study: DIAG / BLOCK_DIAG (default) / FULL                  */
    int32_t  overlap_mode;    /* HYQ_GRAD_OVERLAP_* (default ADJOINT)                                       */
    uint64_t request_id;      /* 0 => 1                                                                     */
} hyq_grad_eval_options;

typedef struct {
    double   value;     /* hyq_eval_psr_gradient: E(theta); hyq_eval_fubini_study: 0                       */
    double   value_var; /* Var of E (0 when exact)                                                          */
    uint32_t flags;     /* OR of the item flags                                                             */
    uint32_t reserved;
    size_t   nitems;    /* items in the one request                                                         */
    hyq_cost cost;      /* the backend's cost for the one request                                           */
} hyq_grad_eval_info;

void hyq_grad_eval_options_init(hyq_grad_eval_options *opts);

/* E, Var E and grad [nparams] (grad_var [nparams] optional) in ONE request of (1 + 2U) <H> evaluations. */
int hyq_eval_psr_gradient(const hyq_circuit *ansatz, const hyq_observable *H, const double *theta,
                          hyq_backend *backend, const hyq_grad_eval_options *opts, hyq_grad_eval_info *info,
                          double *grad, double *grad_var);
/* metric [nparams * nparams] (row-major, symmetric) in ONE request (opts->metric_kind). */
int hyq_eval_fubini_study(const hyq_circuit *ansatz, const double *theta, hyq_backend *backend,
                          const hyq_grad_eval_options *opts, hyq_grad_eval_info *info, double *metric);

/* ---- Wierichs shift-rule bridge: hyq_grad_opt -> hyq_opt ---- */
enum { HYQ_PSR_STRICT = 0, HYQ_PSR_FALLBACK_FD = 1 };

typedef struct {
    size_t  struct_size;
    int32_t policy;             /* STRICT (default): NULL if any used parameter is incommensurate;
                                   FALLBACK_FD: central differences for incommensurate parameters             */
    int32_t max_fourier_degree; /* 1 .. HYQ_GRAD_MAX_DEGREE (default 16): R_p above it counts as incommensurate */
    int32_t owns_inner;         /* 1 => destroy() also destroys inner; a NULL return never destroys it       */
    int32_t reserved;
    double  fd_step;            /* FALLBACK_FD central step h > 0 (default 1e-4)                             */
} hyq_psr_opt_options;

void hyq_psr_opt_options_init(hyq_psr_opt_options *opts);
/* inner must optimize c->nparams parameters. Each inner request becomes ONE batch:
   - [x] if a value is needed, then
   - 2 R_p shifted points per used parameter (2 per FD parameter) if a gradient is needed.
   tell(values, variances) carries the batch's energies (variances may be NULL => exact; then inner is told
   grad_var = NULL). best() and error() delegate to inner (error() reports the bridge's own rejections first).
   NULL if no parameter of c is used (every n_occurrences == 0), inner->abi != HYQ_ABI, or the options are
   invalid; a NULL return never destroys inner, whatever owns_inner says. */
hyq_opt *hyq_psr_opt_new(const hyq_circuit *c, hyq_grad_opt *inner, const hyq_psr_opt_options *opts);

/* ---- Rotosolve (R_p = 1) and generalized Fourier Rotosolve (R_p >= 2) ---- */
typedef struct {
    size_t  struct_size;
    size_t  max_evals;          /* total energy evaluations >= 1 (default 10000)                            */
    size_t  max_sweeps;         /* >= 1 (default 100)                                                       */
    double  ftol;               /* stop when a whole sweep lowers E by <= ftol (1 + |E|) (default 1e-12)    */
    double  dead_tol;           /* coordinate is flat (delta = 0) when its reconstructed amplitude
                                   <= dead_tol (1 + |E0|) (default 1e-12)                                    */
    int32_t max_fourier_degree; /* 1 .. HYQ_GRAD_MAX_DEGREE (default 8)                                     */
    int32_t reserved;
} hyq_rotosolve_options;

void hyq_rotosolve_options_init(hyq_rotosolve_options *opts);
/* Cyclic coordinate minimization over the used parameters of c (x0 [c->nparams] finite). Each coordinate step
   is ONE batch on x = b_p theta_p.
   - R_p = 1: points x0 + pi/2 and x0 - pi/2, plus x0 itself unless E(x0) is known exactly. E(x0) is known
     exactly only while no tell so far carried a positive variance: once any variances[i] > 0, every later step
     re-measures x0 (3 fresh points, never a stale E0), even after a batch whose sample variances are all 0.
     E = a + alpha cos(x - x0) + beta sin(x - x0), delta* = hypot(alpha, beta) <= tol ? 0 : atan2(-beta, -alpha).
   - 2 <= R_p <= max_fourier_degree: points x0 + 2 pi k / (2R + 1), k = 0..2R (k = 0 reused when exact). The
     coefficients come from the exact DFT reconstruction. The global minimum on [-pi, pi): the sign of f' is
     scanned on 64 R cells, every cell where f' goes from - to + is polished by a safeguarded Newton /
     bisection on f', and the lowest of all polished minima and grid points is taken; it is accepted only if it
     beats the reconstruction at delta = 0.
   NULL if any used parameter is incommensurate or has R_p > max_fourier_degree, or if no parameter is used
   (every n_occurrences == 0).
   best() is the lowest energy seen: a measured point or, while every tell is exact (no positive variance), the
   reconstructed minimum the coordinate step moved to (not itself measured). A fatal HYQ_E_NUMERIC (Trap #48)
   is sticky: later asks return it again, never HYQ_DONE. */
hyq_opt *hyq_rotosolve_opt_new(const hyq_circuit *c, const double *x0, const hyq_rotosolve_options *opts);

/* ---- Quantum-natural SPSA (Gacon, Zoufal, Carleo, Woerner 2021) ---- */
typedef struct {
    size_t   struct_size;
    size_t   max_steps;       /* >= 1 (default 300)                                                         */
    double   a;               /* step gain a_k = a / (k + 1 + A)^alpha (default 0.1)                        */
    double   c;               /* gradient perturbation c_k = c / (k + 1)^gamma (default 0.1)                */
    double   alpha;           /* default 0.602                                                              */
    double   gamma;           /* default 0.101                                                              */
    double   A;               /* default 0 (>= 0)                                                           */
    double   metric_c;        /* fixed metric perturbation eps > 0 (default 0.01)                           */
    double   reg_lambda;      /* Tikhonov damping >= 1e-12 (default 1e-3)                                   */
    double   max_step_norm;   /* 0 => none; > 0 caps ||dtheta||_2 (default 0)                               */
    int32_t  overlap_mode;    /* HYQ_GRAD_OVERLAP_* (default ADJOINT)                                       */
    int32_t  group_commuting; /* default 1                                                                  */
    int32_t  blocking;        /* 1 => measure E(theta') in an extra request; reject if
                                 E' > E + blocking_tol + 2 sqrt(Var E + Var E') (default 0)                 */
    int32_t  reserved;
    double   blocking_tol;    /* >= 0 (default 0)                                                           */
    uint64_t shots_per_group; /* 0 => exact (default 0)                                                     */
    uint64_t overlap_shots;   /* 0 => follows shots_per_group                                               */
    uint64_t seed;            /* Rademacher draws keyed on (seed, step, stream, index) by SplitMix64         */
} hyq_qnspsa_options;

void hyq_qnspsa_options_init(hyq_qnspsa_options *opts);
/* Step k, ONE request:
   - E(theta +- c_k D0): 2 points with QWC <H>;
   - F(theta, theta + e D1 + e D2), F(theta, theta + e D1), F(theta, theta - e D1 + e D2), F(theta, theta - e D1):
     4 overlap circuits; d F = F1 - F2 - F3 + F4.
   Then:
     g^_k  = -d F / (8 e^2) (D1 D2^T + D2 D1^T)
     gbar_k = k/(k+1) gbar_{k-1} + g^_k/(k+1), gbar_0 = I
     grad = (E+ - E-) / (2 c_k) D0
   The step solves (|gbar|_PSD + lambda I) d = -a_k grad, where |.|_PSD replaces every eigenvalue mu of the
   max-abs-normalized Jacobi decomposition by |mu|; ||d|| is capped at max_step_norm.
   After max_steps one final request measures E(theta_final).
   Report values = [E_final, theta_final[0..P-1]], error = sqrt(Var E_final), problem_size = quantum_size = 2^n. */
hyq_alg *hyq_qnspsa_new(const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0,
                        const hyq_qnspsa_options *opts);
/* (E+ + E-) / 2 at every step (borrowed; valid until the next feed or destroy). HYQ_E_ARG if not a QN-SPSA
   object. */
int hyq_qnspsa_trajectory(const hyq_alg *alg, size_t *nsteps_out, const double **energies_out);

/* ---- gradient VQE runner: any hyq_grad_opt on the exact untied parameter-shift gradient ---- */
typedef struct {
    size_t   struct_size;
    uint64_t shots_per_group; /* 0 => exact (default 0)                                                     */
    uint64_t metric_shots;    /* 0 => follows shots_per_group                                               */
    int32_t  group_commuting; /* default 1                                                                  */
    int32_t  fold;            /* odd >= 1 (default 1)                                                       */
    int32_t  metric_kind;     /* NONE (default) / DIAG / BLOCK_DIAG / FULL: the optimizer receives
                                 (g_PSD + lambda I)^-1 grad instead of grad (natural Adam / momentum)       */
    int32_t  overlap_mode;    /* HYQ_GRAD_OVERLAP_* for DIAG / FULL (default ADJOINT)                       */
    double   reg_lambda;      /* metric Tikhonov damping >= 1e-12 (default 1e-3)                            */
    int32_t  owns_grad_opt;   /* 1 => destroy() also destroys grad_opt; a NULL return never destroys it     */
    int32_t  reserved;
} hyq_grad_vqe_options;

void hyq_grad_vqe_options_init(hyq_grad_vqe_options *opts);
/* Each grad_opt request (x, need_value, need_grad) is ONE backend request:
   - <H>(x) if need_value;
   - 2U shifted <H> evaluations if need_grad, plus the metric items when metric_kind != NONE.
   When grad_opt->ask returns HYQ_DONE, theta_best = grad_opt->best(): a best() failure or non-finite theta_best
   fails the run (Trap #31 / #48). E_best = <H>(theta_best) is reused when theta_best is the point measured last,
   otherwise ONE final value-only request measures it (as hyq_vqe). Report values = [E_best, theta_best[0..P-1]];
   error = sqrt(Var E_best) (0 when exact); converged = 1 after that measurement; problem_size = quantum_size = 2^n.
   A report before then is interim: grad_opt->best() so far, with the energy and error only of a point actually
   measured (else NaN). NULL if grad_opt->abi != HYQ_ABI or the options are invalid; a NULL return never destroys
   grad_opt, whatever owns_grad_opt says. */
hyq_alg *hyq_grad_vqe_new(const hyq_circuit *ansatz, const hyq_observable *H, hyq_grad_opt *grad_opt,
                          const hyq_grad_vqe_options *opts);
/* E at every value-bearing request (borrowed; valid until the next feed or destroy). HYQ_E_ARG otherwise. */
int hyq_grad_vqe_trajectory(const hyq_alg *alg, size_t *nsteps_out, const double **energies_out);

/* ---- inner-optimizer kinds added to existing option fields (no struct layout change) ---- */
/* hyq_shadow_adapt_options.inner_opt_kind (adaptive.h 1..4) */
enum {
    HYQ_ADAPT_INNER_LBFGS_PSR = 5, /* hyq_grad_vqe + L-BFGS, max_evals = inner_max_evals                 */
    HYQ_ADAPT_INNER_ADAM_PSR  = 6, /* hyq_grad_vqe + Adam, max_iters = inner_max_evals, lr = inner_rhobeg */
    HYQ_ADAPT_INNER_ROTOSOLVE = 7, /* hyq_vqe + Rotosolve, max_evals = inner_max_evals                    */
    HYQ_ADAPT_INNER_SPSA2     = 8, /* hyq_vqe + 2-SPSA, max_evals = inner_max_evals, a = inner_rhobeg     */
    HYQ_ADAPT_INNER_QNSPSA    = 9  /* hyq_qnspsa, max_steps = inner_max_evals, a = inner_rhobeg           */
};
/* hyq_vqd_options.default_opt_kind (excited.h 1..3); max_evals = max_evals_per_state */
enum {
    HYQ_VQD_OPT_LBFGS_PSR = 5, /* hyq_psr_opt (STRICT) over L-BFGS: NULL for incommensurate ansatze */
    HYQ_VQD_OPT_ADAM_PSR  = 6, /* hyq_psr_opt (STRICT) over Adam                                    */
    HYQ_VQD_OPT_ROTOSOLVE = 7,
    HYQ_VQD_OPT_SPSA2     = 8
};

#ifdef __cplusplus
}
#endif
#endif /* HYQ_GRAD_H */
