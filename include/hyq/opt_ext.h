/* hyq/opt_ext.h - additive classical optimizers (r025a): gradient ask/tell (Adam / AMSGrad / AdamW,
 * SGD / Nesterov, L-BFGS / L-BFGS-B), a finite-difference bridge from hyq_grad_opt to hyq_opt, and
 * derivative-free hyq_opt optimizers (2-SPSA, Powell, Gao-Han adaptive Nelder-Mead).
 *
 * Additive to HYQ_ABI = 3: core.h and opt.h are unchanged; this header includes nothing else.
 *
 * Conventions shared by every constructor below:
 *   - opts may be NULL (defaults from the matching *_options_init()). A non-NULL opts must have
 *     struct_size == 0 or sizeof(T); anything else returns NULL. Invalid fields return NULL.
 *   - x0 must be non-NULL with nparams finite entries; nparams == 0 returns NULL.
 *   - Optimizers hold no global state; distinct handles may be used from distinct threads.
 *   - ask() hands out a pointer into the optimizer, valid until the next ask() or destroy().
 *   - ask() returns HYQ_NEED_DATA with a request, or HYQ_DONE (== 0) with no request once finished;
 *     a second ask() before tell() and a tell() without an outstanding ask() return HYQ_E_ARG.
 *   - Non-finite values / gradients and negative or non-finite variances make tell() return
 *     HYQ_E_NUMERIC with the optimizer state unchanged (the request stays outstanding).
 *   - error(self) describes the last failure, or the stop reason ("done: ...") once finished;
 *     error(NULL) returns "null optimizer".
 */
#ifndef HYQ_OPT_EXT_H
#define HYQ_OPT_EXT_H

#include "core.h"
#include "opt.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ gradient ask/tell vtable */
/* ask: *x_out = point to evaluate (nparams doubles); *need_value_out / *need_grad_out say which of
 *      f(x) and grad f(x) the next tell() must carry (at least one is 1).
 * tell: value / value_var are read only when a value was requested; grad (nparams) must be non-NULL
 *       when a gradient was requested; grad_var may be NULL (unknown). Variances are of the estimates.
 * best: the lowest-value evaluated point when values are tracked; otherwise the current iterate with
 *       *value_out = NaN (gradient-only mode never sees f). */
typedef struct hyq_grad_opt {
    uint32_t abi;
    void    *self;
    int        (*ask)(void *self, const double **x_out, int32_t *need_value_out, int32_t *need_grad_out);
    int        (*tell)(void *self, double value, double value_var, const double *grad, const double *grad_var);
    int        (*best)(void *self, double *x_out, double *value_out);
    const char *(*error)(void *self);
    void       (*destroy)(void *self);
} hyq_grad_opt;

/* learning-rate schedules, t = number of completed steps (0-based):
 *   CONSTANT: lr
 *   COSINE:   lr_min + 0.5 (lr - lr_min) (1 + cos(pi min(t, T) / T)), T = schedule_steps (0 => max_iters)
 *   INV_SQRT: lr / sqrt(1 + t) */
typedef enum { HYQ_LR_CONSTANT = 0, HYQ_LR_COSINE = 1, HYQ_LR_INV_SQRT = 2 } hyq_lr_schedule;

/* Adam (Kingma-Ba, bias-corrected), AMSGrad (running max of the second moment, PyTorch convention:
 * denominator sqrt(max_v / (1 - beta2^t)) + eps) and decoupled AdamW weight decay
 * x <- x - lr_t (m_hat / (sqrt(v_hat) + eps) + weight_decay x).
 * max_grad_norm > 0 rescales g to that L2 norm first (grad_var by the same factor squared).
 * snr_damping > 0 with grad_var != NULL multiplies the gradient part of coordinate j's update by
 * g_j^2 / (g_j^2 + snr_damping grad_var[j]) (factor 1 when both are 0); g_j is the clipped gradient.
 * Any moment or iterate overflow makes tell() return HYQ_E_NUMERIC with the state unchanged.
 * track_value = 1 asks (value, grad) every step; 0 asks gradients only. */
typedef struct {
    size_t  struct_size;
    size_t  max_iters;      /* gradient steps (tells); default 1000 */
    double  lr;             /* > 0; default 1e-2 */
    double  beta1;          /* [0, 1); default 0.9 */
    double  beta2;          /* [0, 1); default 0.999 */
    double  eps;            /* > 0; default 1e-8 */
    int32_t amsgrad;        /* 0 / 1 */
    double  weight_decay;   /* >= 0, decoupled (AdamW); default 0 */
    double  max_grad_norm;  /* >= 0, 0 = no clipping */
    int32_t lr_schedule;    /* hyq_lr_schedule */
    size_t  schedule_steps; /* COSINE period T; 0 => max_iters */
    double  lr_min;         /* COSINE floor, in [0, lr]; default 0 */
    double  snr_damping;    /* >= 0, 0 = off */
    int32_t track_value;    /* 0 / 1; default 1 */
    double  grad_tol;       /* stop when ||g||_inf <= grad_tol (after clipping); 0 = off */
} hyq_adam_options;

/* SGD with classical (v <- mu v + g; x <- x - lr_t v) or Nesterov (x <- x - lr_t (g + mu v)) momentum,
 * PyTorch convention; clipping, schedule, SNR damping, track_value and grad_tol as for Adam. */
typedef struct {
    size_t  struct_size;
    size_t  max_iters;      /* default 1000 */
    double  lr;             /* > 0; default 1e-2 */
    double  momentum;       /* [0, 1); default 0 */
    int32_t nesterov;       /* 0 / 1 (requires momentum > 0) */
    double  max_grad_norm;
    int32_t lr_schedule;
    size_t  schedule_steps;
    double  lr_min;
    double  snr_damping;
    int32_t track_value;    /* default 1 */
    double  grad_tol;
} hyq_sgd_options;

typedef enum { HYQ_LS_STRONG_WOLFE = 0, HYQ_LS_ARMIJO = 1 } hyq_line_search;

/* L-BFGS (two-loop recursion) or, when any bound is finite, L-BFGS-B (Byrd-Lu-Nocedal-Zhu generalized
 * Cauchy point on the compact limited-memory matrix, then a direct primal subspace step over the free
 * variables, projected onto the box with a truncation fallback). Pairs are kept only when
 * s^T y > curvature_eps ||s||_2 ||y||_2 (cautious Li-Fukushima filter). Line search:
 *   STRONG_WOLFE: every trial asks (value, grad); the accepted trial's evaluation becomes the iterate.
 *   ARMIJO: the first trial asks (value, grad), backtracks ask the value only, and an accepted
 *           backtrack asks the gradient only.
 * lower / upper (nparams each, may be NULL = unbounded, entries may be -/+INFINITY) are copied at
 * creation; x0 is projected onto the box. Stops (HYQ_DONE) when the projected gradient satisfies
 * ||P(x - g) - x||_inf <= grad_tol, when (f_old - f) <= ftol max(|f_old|, |f|, 1), on max_iters /
 * max_evals, or when no descent can be found (precision limit). Once phi is flat to rounding
 * (|phi - phi0| <= 1e-12 |phi0|) a trial is accepted on the Hager-Zhang approximate Wolfe conditions.
 * Scale invariance (Trap #30): gradients are held internally times sig = 2^-e, an exact power of two
 * fixed from max|g0| at the first tell, and each line search runs on (f(x + a d) - f(x)) sig, so dot
 * products, theta and the Cauchy / subspace solves neither underflow nor overflow at any objective
 * scale (1e-200 and 1e+200 both converge). Without memory (first or reset step) the unbounded mode
 * tries a unit-length step along -g; the bounded mode takes B0 = I, i.e. the longer of the classic raw
 * step -g and the unit-scale step -g sig (so with bounds the path is scale-independent only while
 * max|g0| < 1). Both are floored at 8 ulp(max|x|). A trial point that would not be finite stops the run (HYQ_DONE,
 * "done: trial point not finite (Trap #48)") instead of being asked.
 * best() returns the current (accepted) iterate and its raw told value. error() after HYQ_DONE reads
 * "done: <reason> (iters N, evals M)". */
typedef struct {
    size_t        struct_size;
    size_t        max_iters;       /* accepted steps; default 1000 */
    size_t        max_evals;       /* tells; default 100000 */
    size_t        memory;          /* m in [1, 64]; default 10 */
    double        grad_tol;        /* default 1e-8 */
    double        ftol;            /* >= 0; default 0 (off) */
    int32_t       line_search;     /* hyq_line_search; default STRONG_WOLFE */
    double        c1;              /* Armijo constant in (0, 1/2); default 1e-4 */
    double        c2;              /* curvature constant in (c1, 1); default 0.9 */
    size_t        max_line_evals;  /* trials per line search; default 30 */
    double        curvature_eps;   /* >= 0; default 1e-10 */
    const double *lower;           /* NULL or nparams entries */
    const double *upper;           /* NULL or nparams entries; lower[i] <= upper[i] */
} hyq_lbfgs_options;

void hyq_adam_options_init(hyq_adam_options *opts);
void hyq_sgd_options_init(hyq_sgd_options *opts);
void hyq_lbfgs_options_init(hyq_lbfgs_options *opts);

hyq_grad_opt *hyq_adam_new(size_t nparams, const double *x0, const hyq_adam_options *opts);
hyq_grad_opt *hyq_sgd_new(size_t nparams, const double *x0, const hyq_sgd_options *opts);
hyq_grad_opt *hyq_lbfgs_new(size_t nparams, const double *x0, const hyq_lbfgs_options *opts);

/* ------------------------------------------------------------------ finite-difference bridge */
/* Wraps a hyq_grad_opt as a hyq_opt: each inner request becomes ONE batch of points:
 *   gradient, CENTRAL: x + h_j e_j, x - h_j e_j for j = 0..n-1 (2n points), preceded by x when the
 *                      value is requested too (2n + 1);
 *   gradient, FORWARD: x, then x + h_j e_j (n + 1 points);
 *   value only:        x (1 point).
 * h_j = step (relative_step: step max(1, |x_j|)), then replaced by the exactly representable
 * (x_j + h_j) - x_j. Variances propagate as Var(g_j) = (Var_+ + Var_-) / (h_+ + h_-)^2 (central;
 * = (Var_+ + Var_-)/(4 h^2) for symmetric steps) and (Var_+ + Var_0) / h^2 (forward).
 * nparams must equal the inner optimizer's dimension. owns_inner = 1 makes destroy() destroy inner
 * too; with 0 (default) the caller keeps ownership and must outlive the bridge. best() is inner's.
 * A NULL return (invalid options, NULL or incomplete inner, allocation failure) NEVER
 * destroys inner, whatever owns_inner says: the caller still owns it and must destroy it.
 * An ask() error after inner handed over its request (non-finite x, a step that vanishes or overflows,
 * an invalid request) is sticky: inner still holds that request, so later asks repeat the same error. */
typedef enum { HYQ_FD_CENTRAL = 0, HYQ_FD_FORWARD = 1 } hyq_fd_mode;

typedef struct {
    size_t  struct_size;
    int32_t mode;           /* hyq_fd_mode; default CENTRAL */
    double  step;           /* > 0; default 1e-6 */
    int32_t relative_step;  /* 0 / 1; default 0 */
    int32_t owns_inner;     /* 0 / 1; default 0 */
} hyq_fd_options;

void     hyq_fd_options_init(hyq_fd_options *opts);
hyq_opt *hyq_fd_grad_opt_new(size_t nparams, hyq_grad_opt *inner, const hyq_fd_options *opts);

/* ------------------------------------------------------------------ derivative-free (hyq_opt) */
/* Spall (2000) second-order SPSA. Each iteration asks ONE batch of 4 points
 *   theta + c_k D, theta - c_k D, theta + c_k D + ct_k Dt, theta - c_k D + ct_k Dt
 * with stateless SplitMix64 Rademacher D, Dt keyed on (seed, k, j). The per-iteration Hessian estimate
 * (dy / (2 c_k ct_k)) (Dt D^T + D Dt^T) / 2 enters a running mean; its eigenvalues (cyclic Jacobi on
 * the max-abs-normalized mean) are replaced by max(|lambda|, hessian_floor max|lambda|), and
 * theta <- theta - a_k H^-1 g, the step capped at max_step_norm (L2) when > 0. The first
 * warmup_iters iterations use H = I. Gains a_k = a / (k + 1 + A)^alpha, c_k = c / (k + 1)^gamma,
 * ct_k = c_tilde / (k + 1)^gamma. best() returns theta with the mean of the two symmetric values. */
typedef struct {
    size_t   struct_size;
    size_t   max_evals;      /* default 1000 (multiple of 4 used) */
    double   a;              /* default 0.5 */
    double   c;              /* default 0.1 */
    double   c_tilde;        /* 0 => c */
    double   alpha;          /* default 0.602 */
    double   gamma;          /* default 0.101 */
    double   A;              /* default 10 */
    double   hessian_floor;  /* relative eigenvalue floor in (0, 1]; default 1e-2 */
    double   max_step_norm;  /* >= 0, 0 = uncapped; default 0 */
    size_t   warmup_iters;   /* default 0 */
    uint64_t seed;           /* default 1 */
} hyq_spsa2_options;

/* Powell (1964) conjugate directions with Brent line minimization (golden-section bracketing,
 * parabolic + golden steps) and maximum-decrease direction replacement under Powell's test.
 * One point per ask. Stops when a full sweep gives 2 (f_start - f) <= ftol (|f_start| + |f|), or moves
 * x by ||x - x_start||_inf <= xtol (1 + ||x||_inf) (needed where min f = 0: the relative decrease
 * test alone never fires as f -> 0), or on max_evals. Directions start as initial_step e_j. */
typedef struct {
    size_t struct_size;
    size_t max_evals;      /* default 10000 */
    double ftol;           /* >= 0; default 1e-12 */
    double xtol;           /* >= 0; default 1e-12 */
    double line_tol;       /* relative Brent tolerance in (0, 1); default 1e-8 */
    double initial_step;   /* > 0; default 1.0 */
} hyq_powell_options;

/* Gao-Han (2012) dimension-adaptive Nelder-Mead: reflection 1, expansion 1 + 2/n, contraction
 * 0.75 - 1/(2n), shrink 1 - 1/n (n >= 2; n = 1 uses 1, 2, 0.5, 0.5). The n + 1 initial vertices and
 * every n-point shrink are each ONE batch; reflection / expansion / contraction are single points.
 * Initial vertex j: x0 + s_j e_j with s_j = initial_step when > 0, else 0.05 x0_j (0.00025 when
 * x0_j == 0). Converged when max |f_i - f_best| <= ftol and max ||x_i - x_best||_inf <= xtol; then
 * up to `restarts` fresh simplexes are built around the best vertex (edge = the initial edges). */
typedef struct {
    size_t struct_size;
    size_t max_evals;      /* default 10000 */
    double ftol;           /* >= 0; default 1e-12 */
    double xtol;           /* >= 0; default 1e-10 */
    double initial_step;   /* >= 0; default 0 (fminsearch-style) */
    size_t restarts;       /* default 0 */
} hyq_nelder_mead_options;

void hyq_spsa2_options_init(hyq_spsa2_options *opts);
void hyq_powell_options_init(hyq_powell_options *opts);
void hyq_nelder_mead_options_init(hyq_nelder_mead_options *opts);

hyq_opt *hyq_spsa2_new(size_t nparams, const double *x0, const hyq_spsa2_options *opts);
hyq_opt *hyq_powell_new(size_t nparams, const double *x0, const hyq_powell_options *opts);
hyq_opt *hyq_nelder_mead_new(size_t nparams, const double *x0, const hyq_nelder_mead_options *opts);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_OPT_EXT_H */
