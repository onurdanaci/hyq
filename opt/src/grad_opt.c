/* opt/src/grad_opt.c - r025a gradient optimizers in ask/tell form (pure C99, no BLAS):
 * Adam / AMSGrad / AdamW, SGD / Nesterov, L-BFGS / L-BFGS-B, and the finite-difference bridge
 * hyq_grad_opt -> hyq_opt. See include/hyq/opt_ext.h for the contracts. */
#include "hyq/opt_ext.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ST_READY = 0, ST_ASKED = 1, ST_DONE = 2 };

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ------------------------------------------------------------------ shared helpers */
static void *xcalloc(size_t count, size_t size) {
    if (count == 0) count = 1;
    if (size != 0 && count > SIZE_MAX / size) return NULL;
    return calloc(count, size);
}

/* count = a * b elements, with the product checked too (a 32-bit size_t wraps n * n at n = 65536) */
static void *xcalloc2(size_t a, size_t b, size_t size) {
    if (b != 0 && a > SIZE_MAX / b) return NULL;
    return xcalloc(a * b, size);
}

static int all_finite(const double *x, size_t n) {
    size_t i;
    for (i = 0; i < n; ++i) if (!isfinite(x[i])) return 0;
    return 1;
}

/* variances: NULL allowed; otherwise finite and >= 0 */
static int var_ok(const double *v, size_t n) {
    size_t i;
    if (!v) return 1;
    for (i = 0; i < n; ++i) if (!isfinite(v[i]) || v[i] < 0.0) return 0;
    return 1;
}

/* overflow-free 2-norm; NaN propagates (Trap #37: never let fmax swallow a NaN) */
static double nrm2(const double *x, size_t n) {
    double sc = 0.0, ss = 0.0;
    size_t i;
    for (i = 0; i < n; ++i) {
        if (isnan(x[i])) return NAN;
        if (fabs(x[i]) > sc) sc = fabs(x[i]);
    }
    if (sc == 0.0 || !isfinite(sc)) return sc;
    for (i = 0; i < n; ++i) { const double t = x[i] / sc; ss += t * t; }
    return sc * sqrt(ss);
}

static double dot(const double *a, const double *b, size_t n) {
    double s = 0.0;
    size_t i;
    for (i = 0; i < n; ++i) s += a[i] * b[i];
    return s;
}

static double lr_at(double lr, int32_t sched, size_t T, double lr_min, size_t t) {
    if (sched == HYQ_LR_COSINE) {
        const double tt = (double)(t < T ? t : T);
        return lr_min + 0.5 * (lr - lr_min) * (1.0 + cos(M_PI * tt / (double)T));
    }
    if (sched == HYQ_LR_INV_SQRT) return lr / sqrt(1.0 + (double)t);
    return lr;
}

/* options: NULL => defaults; struct_size must be 0 or sizeof(T) */
#define OPTS_OR_DEFAULT(T, init, src, dst)                                   \
    do {                                                                     \
        if (!(src)) { init(&(dst)); }                                        \
        else {                                                               \
            if ((src)->struct_size != 0 && (src)->struct_size != sizeof(T))  \
                return NULL;                                                 \
            (dst) = *(src);                                                  \
            (dst).struct_size = sizeof(T);                                   \
        }                                                                    \
    } while (0)

/* ================================================================== Adam / SGD */
enum { FO_ADAM = 0, FO_SGD = 1 };

typedef struct {
    hyq_grad_opt base; /* MUST stay first */
    int     kind;
    size_t  n, k;      /* k = completed steps */
    int     state;
    /* common parameters */
    size_t  max_iters, T;
    double  lr, lr_min, clip, snr, gtol;
    int32_t sched, track;
    /* Adam */
    double  b1, b2, eps, wd;
    int32_t ams;
    /* SGD */
    double  mu;
    int32_t nesterov;
    /* state + staging */
    double *x, *m, *v, *vmax;
    double *xn, *mn, *vn, *vmaxn, *gc;
    double *best_x, best_f;
    int     has_best;
    char    err[192];
} fo_t;

static int fo_fail(fo_t *s, int code, const char *msg) { snprintf(s->err, sizeof(s->err), "%s", msg); return code; }

static int fo_ask(void *self, const double **x_out, int32_t *nv, int32_t *ng) {
    fo_t *s = (fo_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!x_out || !nv || !ng) return fo_fail(s, HYQ_E_ARG, "ask: NULL out pointer");
    if (s->state == ST_ASKED) return fo_fail(s, HYQ_E_ARG, "ask: previous request not told yet (double ask)");
    if (s->state != ST_DONE && s->k >= s->max_iters) {
        s->state = ST_DONE;
        fo_fail(s, HYQ_OK, "done: max_iters reached");
    }
    if (s->state == ST_DONE) { *x_out = NULL; *nv = 0; *ng = 0; return HYQ_DONE; }
    s->state = ST_ASKED;
    *x_out = s->x; *nv = s->track; *ng = 1;
    return HYQ_NEED_DATA;
}

/* L2 clip without forming ||v||_2 (which overflows to +Inf for finite v with ||v||_2 > DBL_MAX and would flush the
   clipped vector to zero): with vmax = max|v_j| and u = ||v / vmax||_2 in [1, sqrt(n)], v <- (v_j / vmax) (clip / u)
   whenever vmax u > clip.  Unclipped vectors are left bit-identical.  Returns 1 if v was rescaled. */
static int clip_l2(double *v, size_t n, double clip) {
    double vmax = 0.0, u = 0.0;
    size_t j;
    for (j = 0; j < n; ++j) if (fabs(v[j]) > vmax) vmax = fabs(v[j]);
    if (!(vmax > 0.0)) return 0;
    for (j = 0; j < n; ++j) { const double t = v[j] / vmax; u += t * t; }
    u = sqrt(u);
    if (!(u > clip / vmax)) return 0; /* vmax u <= clip, compared without overflow */
    for (j = 0; j < n; ++j) v[j] = (v[j] / vmax) * (clip / u);
    return 1;
}

/* SNR damping f = g^2 / (g^2 + snr var), scale-invariant (the same under any common rescaling of g and sqrt(var),
   e.g. clipping), written as 1 / (1 + snr (sigma/|g|)^2) so neither g^2 nor var overflows or underflows. */
static double snr_factor(double g, double var, double snr) {
    double r;
    if (g == 0.0) return var > 0.0 ? 0.0 : 1.0;
    r = sqrt(var) / fabs(g);
    return 1.0 / (1.0 + snr * (r * r));
}

static void fo_commit_best(fo_t *s, double value) {
    if (s->track && (!s->has_best || value < s->best_f)) {
        memcpy(s->best_x, s->x, s->n * sizeof(double));
        s->best_f = value;
        s->has_best = 1;
    }
}

static int fo_tell(void *self, double value, double value_var, const double *grad, const double *grad_var) {
    fo_t *s = (fo_t *)self;
    const size_t n = s ? s->n : 0;
    double lrt, gmax = 0.0;
    size_t j;
    if (!s) return HYQ_E_ARG;
    if (s->state == ST_DONE) return fo_fail(s, HYQ_E_ARG, "tell: optimizer is done");
    if (s->state != ST_ASKED) return fo_fail(s, HYQ_E_ARG, "tell: no outstanding ask (tell before ask or double tell)");
    if (!grad) return fo_fail(s, HYQ_E_ARG, "tell: NULL grad (a gradient was requested)");
    if (s->track && (!isfinite(value) || !isfinite(value_var) || value_var < 0.0))
        return fo_fail(s, HYQ_E_NUMERIC, "tell: non-finite value or invalid value variance (state unchanged)");
    if (!all_finite(grad, n)) return fo_fail(s, HYQ_E_NUMERIC, "tell: non-finite gradient (state unchanged)");
    if (!var_ok(grad_var, n)) return fo_fail(s, HYQ_E_NUMERIC, "tell: invalid gradient variance (state unchanged)");
    for (j = 0; j < n; ++j) s->gc[j] = grad[j];
    if (s->clip > 0.0) clip_l2(s->gc, n, s->clip); /* overflow-free: ||g||_2 may exceed DBL_MAX */
    for (j = 0; j < n; ++j)
        if (fabs(s->gc[j]) > gmax) gmax = fabs(s->gc[j]);
    if (s->gtol > 0.0 && gmax <= s->gtol) { /* stationary: stop at the told point */
        fo_commit_best(s, value);
        s->state = ST_DONE;
        fo_fail(s, HYQ_OK, "done: ||g||_inf <= grad_tol");
        return HYQ_OK;
    }
    lrt = lr_at(s->lr, s->sched, s->T, s->lr_min, s->k);
    if (s->kind == FO_ADAM) {
        const double t = (double)(s->k + 1);
        const double bc1 = 1.0 - pow(s->b1, t), bc2 = 1.0 - pow(s->b2, t);
        for (j = 0; j < n; ++j) {
            const double g = s->gc[j];
            double den, u, f = 1.0;
            s->mn[j] = s->b1 * s->m[j] + (1.0 - s->b1) * g;
            s->vn[j] = s->b2 * s->v[j] + (1.0 - s->b2) * (g * g);
            s->vmaxn[j] = s->ams ? fmax(s->vmax[j], s->vn[j]) : s->vn[j];
            den = sqrt((s->ams ? s->vmaxn[j] : s->vn[j]) / bc2) + s->eps;
            u = (s->mn[j] / bc1) / den;
            if (s->snr > 0.0 && grad_var) f = snr_factor(grad[j], grad_var[j], s->snr);
            s->xn[j] = s->x[j] - lrt * (f * u + s->wd * s->x[j]);
            if (!isfinite(s->mn[j]) || !isfinite(s->vn[j]) || !isfinite(s->xn[j]) || !isfinite(f))
                return fo_fail(s, HYQ_E_NUMERIC, "tell: moment or iterate overflow (state unchanged)");
        }
        memcpy(s->m, s->mn, n * sizeof(double));
        memcpy(s->v, s->vn, n * sizeof(double));
        if (s->ams) memcpy(s->vmax, s->vmaxn, n * sizeof(double));
    } else {
        for (j = 0; j < n; ++j) {
            const double g = s->gc[j];
            double d, f = 1.0;
            s->mn[j] = s->mu * s->m[j] + g;
            d = s->nesterov ? g + s->mu * s->mn[j] : s->mn[j];
            if (s->snr > 0.0 && grad_var) f = snr_factor(grad[j], grad_var[j], s->snr);
            s->xn[j] = s->x[j] - lrt * (f * d);
            if (!isfinite(s->mn[j]) || !isfinite(s->xn[j]) || !isfinite(f))
                return fo_fail(s, HYQ_E_NUMERIC, "tell: momentum or iterate overflow (state unchanged)");
        }
        memcpy(s->m, s->mn, n * sizeof(double));
    }
    fo_commit_best(s, value); /* only after every staged quantity validated ("state unchanged" on failure) */
    memcpy(s->x, s->xn, n * sizeof(double));
    s->k += 1;
    s->state = ST_READY;
    return HYQ_OK;
}

static int fo_best(void *self, double *x_out, double *value_out) {
    fo_t *s = (fo_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!x_out || !value_out) return fo_fail(s, HYQ_E_ARG, "best: NULL out pointer");
    if (s->track) {
        if (!s->has_best) return fo_fail(s, HYQ_E_ARG, "best: no tell yet");
        memcpy(x_out, s->best_x, s->n * sizeof(double));
        *value_out = s->best_f;
    } else {
        memcpy(x_out, s->x, s->n * sizeof(double));
        *value_out = NAN;
    }
    return HYQ_OK;
}

static const char *fo_error(void *self) { return self ? ((fo_t *)self)->err : "null optimizer"; }

static void fo_destroy(void *self) {
    fo_t *s = (fo_t *)self;
    if (!s) return;
    free(s->x); free(s->m); free(s->v); free(s->vmax);
    free(s->xn); free(s->mn); free(s->vn); free(s->vmaxn); free(s->gc); free(s->best_x);
    free(s);
}

static hyq_grad_opt *fo_make(int kind, size_t n, const double *x0) {
    fo_t *s;
    if (!x0 || n == 0 || n > SIZE_MAX / (4 * sizeof(double))) return NULL;
    if (!all_finite(x0, n)) return NULL;
    s = (fo_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->x = (double *)xcalloc(n, sizeof(double)); s->m = (double *)xcalloc(n, sizeof(double));
    s->v = (double *)xcalloc(n, sizeof(double)); s->vmax = (double *)xcalloc(n, sizeof(double));
    s->xn = (double *)xcalloc(n, sizeof(double)); s->mn = (double *)xcalloc(n, sizeof(double));
    s->vn = (double *)xcalloc(n, sizeof(double)); s->vmaxn = (double *)xcalloc(n, sizeof(double));
    s->gc = (double *)xcalloc(n, sizeof(double)); s->best_x = (double *)xcalloc(n, sizeof(double));
    if (!s->x || !s->m || !s->v || !s->vmax || !s->xn || !s->mn || !s->vn || !s->vmaxn || !s->gc || !s->best_x) {
        fo_destroy(s);
        return NULL;
    }
    memcpy(s->x, x0, n * sizeof(double));
    s->kind = kind; s->n = n; s->state = ST_READY;
    snprintf(s->err, sizeof(s->err), "ok");
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = fo_ask; s->base.tell = fo_tell; s->base.best = fo_best;
    s->base.error = fo_error; s->base.destroy = fo_destroy;
    return &s->base;
}

static int common_ok(size_t max_iters, double lr, double clip, int32_t sched, size_t T, double lr_min,
                     double snr, int32_t track, double gtol) {
    if (max_iters == 0) return 0;
    if (!isfinite(lr) || !(lr > 0.0)) return 0;
    if (!isfinite(clip) || clip < 0.0) return 0;
    if (sched != HYQ_LR_CONSTANT && sched != HYQ_LR_COSINE && sched != HYQ_LR_INV_SQRT) return 0;
    if (sched == HYQ_LR_COSINE && (T == 0 || !isfinite(lr_min) || lr_min < 0.0 || lr_min > lr)) return 0;
    if (!isfinite(snr) || snr < 0.0) return 0;
    if (track != 0 && track != 1) return 0;
    if (!isfinite(gtol) || gtol < 0.0) return 0;
    return 1;
}

void hyq_adam_options_init(hyq_adam_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_iters = 1000;
    o->lr = 1e-2;
    o->beta1 = 0.9;
    o->beta2 = 0.999;
    o->eps = 1e-8;
    o->lr_schedule = HYQ_LR_CONSTANT;
    o->track_value = 1;
}

void hyq_sgd_options_init(hyq_sgd_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_iters = 1000;
    o->lr = 1e-2;
    o->lr_schedule = HYQ_LR_CONSTANT;
    o->track_value = 1;
}

hyq_grad_opt *hyq_adam_new(size_t nparams, const double *x0, const hyq_adam_options *opts) {
    hyq_adam_options o;
    hyq_grad_opt *b;
    fo_t *s;
    OPTS_OR_DEFAULT(hyq_adam_options, hyq_adam_options_init, opts, o);
    if (o.lr_schedule == HYQ_LR_COSINE && o.schedule_steps == 0) o.schedule_steps = o.max_iters;
    if (!common_ok(o.max_iters, o.lr, o.max_grad_norm, o.lr_schedule, o.schedule_steps, o.lr_min, o.snr_damping,
                   o.track_value, o.grad_tol)) return NULL;
    if (!isfinite(o.beta1) || !(o.beta1 >= 0.0 && o.beta1 < 1.0)) return NULL;
    if (!isfinite(o.beta2) || !(o.beta2 >= 0.0 && o.beta2 < 1.0)) return NULL;
    if (!isfinite(o.eps) || !(o.eps > 0.0)) return NULL;
    if (o.amsgrad != 0 && o.amsgrad != 1) return NULL;
    if (!isfinite(o.weight_decay) || o.weight_decay < 0.0) return NULL;
    b = fo_make(FO_ADAM, nparams, x0);
    if (!b) return NULL;
    s = (fo_t *)b->self;
    s->max_iters = o.max_iters; s->T = o.schedule_steps; s->lr = o.lr; s->lr_min = o.lr_min;
    s->clip = o.max_grad_norm; s->snr = o.snr_damping; s->gtol = o.grad_tol;
    s->sched = o.lr_schedule; s->track = o.track_value;
    s->b1 = o.beta1; s->b2 = o.beta2; s->eps = o.eps; s->wd = o.weight_decay; s->ams = o.amsgrad;
    return b;
}

hyq_grad_opt *hyq_sgd_new(size_t nparams, const double *x0, const hyq_sgd_options *opts) {
    hyq_sgd_options o;
    hyq_grad_opt *b;
    fo_t *s;
    OPTS_OR_DEFAULT(hyq_sgd_options, hyq_sgd_options_init, opts, o);
    if (o.lr_schedule == HYQ_LR_COSINE && o.schedule_steps == 0) o.schedule_steps = o.max_iters;
    if (!common_ok(o.max_iters, o.lr, o.max_grad_norm, o.lr_schedule, o.schedule_steps, o.lr_min, o.snr_damping,
                   o.track_value, o.grad_tol)) return NULL;
    if (!isfinite(o.momentum) || !(o.momentum >= 0.0 && o.momentum < 1.0)) return NULL;
    if (o.nesterov != 0 && o.nesterov != 1) return NULL;
    if (o.nesterov && !(o.momentum > 0.0)) return NULL;
    b = fo_make(FO_SGD, nparams, x0);
    if (!b) return NULL;
    s = (fo_t *)b->self;
    s->max_iters = o.max_iters; s->T = o.schedule_steps; s->lr = o.lr; s->lr_min = o.lr_min;
    s->clip = o.max_grad_norm; s->snr = o.snr_damping; s->gtol = o.grad_tol;
    s->sched = o.lr_schedule; s->track = o.track_value;
    s->mu = o.momentum; s->nesterov = o.nesterov;
    return b;
}

/* ================================================================== small dense LU (2m x 2m) */
/* in-place LU with partial pivoting, row-major k x k; returns 0, or -1 when singular / non-finite */
static int lu_factor(double *A, size_t k, size_t *piv) {
    size_t i, j, r;
    double amax = 0.0;
    for (i = 0; i < k * k; ++i) {
        if (!isfinite(A[i])) return -1;
        if (fabs(A[i]) > amax) amax = fabs(A[i]);
    }
    if (amax == 0.0) return -1;
    for (j = 0; j < k; ++j) {
        size_t p = j;
        double best = fabs(A[j * k + j]);
        for (i = j + 1; i < k; ++i) if (fabs(A[i * k + j]) > best) { best = fabs(A[i * k + j]); p = i; }
        piv[j] = p;
        if (!(best > 1e-300 * amax) || best == 0.0) return -1;
        if (p != j) for (r = 0; r < k; ++r) { const double t = A[j * k + r]; A[j * k + r] = A[p * k + r]; A[p * k + r] = t; }
        for (i = j + 1; i < k; ++i) {
            const double l = A[i * k + j] / A[j * k + j];
            A[i * k + j] = l;
            for (r = j + 1; r < k; ++r) A[i * k + r] -= l * A[j * k + r];
        }
    }
    return 0;
}

static void lu_solve(const double *A, size_t k, const size_t *piv, double *b) {
    size_t i, j;
    for (j = 0; j < k; ++j) {
        if (piv[j] != j) { const double t = b[j]; b[j] = b[piv[j]]; b[piv[j]] = t; }
    }
    for (i = 0; i < k; ++i) for (j = 0; j < i; ++j) b[i] -= A[i * k + j] * b[j];
    for (i = k; i-- > 0;) {
        for (j = i + 1; j < k; ++j) b[i] -= A[i * k + j] * b[j];
        b[i] /= A[i * k + i];
    }
}

/* ================================================================== L-BFGS / L-BFGS-B */
#define LB_MAX_MEM 64

typedef struct { double t; size_t i; } brk_t;

typedef struct {
    hyq_grad_opt base; /* MUST stay first */
    hyq_lbfgs_options o;
    size_t  n, m, cnt, start;    /* ring of pairs: oldest at start */
    int     bounded, state, pc, reset_tried, have_lo, first, have_iter;
    int32_t req_nv, req_ng;
    size_t  iters, evals, ls_n;
    double *lo, *hi;
    double *x, *g, f;
    double *d, *xt, *gt, ft;
    double *xa, *ga, fa;
    double *S, *Y, *sy, theta;   /* S, Y: m x n */
    double *sv, *yv;             /* scratch pair */
    /* L-BFGS-B scratch */
    double *xcp, *dcp, *tb, *K, *Kf, *AA, *wb, *p, *c, *q, *v, *z, *alpha;
    size_t *piv, *piv2;
    brk_t  *brk;
    /* line search */
    double phi0, dphi0, a, amax, a_prev, phi_prev, dphi_prev, phi, dphi;
    double alo, philo, dphilo, ahi, phihi, dphihi, f_old;
    /* internal scaling (Trap #30): gradients are held as g sig, sig = 2^-e an exact power of two fixed from max|g0|
       at the first tell, so dot products, theta and the Cauchy/subspace solves neither underflow nor overflow; each
       line search runs on phi(a) = (f(x + a d) - f(x)) sig, phi(0) = 0, against dphi = sig g.d.  Raw values (suffix
       r) drive best(), ftol and the flatness test. */
    double sig, ftr, fr, far, phir, phi0r, f_oldr;
    int    have_scale;
    double *best_x, best_f;
    int     has_best;
    char    err[192];
} lb_t;

static int lb_fail(lb_t *s, int code, const char *msg) { snprintf(s->err, sizeof(s->err), "%s", msg); return code; }

static double *lb_S(lb_t *s, size_t i) { return s->S + ((s->start + i) % s->m) * s->n; } /* i-th oldest */
static double *lb_Y(lb_t *s, size_t i) { return s->Y + ((s->start + i) % s->m) * s->n; }

static double lb_pgnorm(lb_t *s) {
    double mx = 0.0;
    size_t i;
    for (i = 0; i < s->n; ++i) {
        double r;
        const double g = s->g[i] / s->sig; /* exact: the raw told gradient */
        if (s->bounded) { /* |P(x - g) - x| = min(|g|, distance to the bound g pushes toward), without forming
                             x - g (a gradient below ulp(x) would round away and fake stationarity) */
            if (g < 0.0) r = fmin(-g, s->hi[i] - s->x[i]);
            else if (g > 0.0) r = fmin(g, s->x[i] - s->lo[i]);
            else r = 0.0;
        } else {
            r = fabs(g);
        }
        if (isnan(r)) return NAN;
        if (r > mx) mx = r;
    }
    return mx;
}

/* unbounded: d = -H g by the two-loop recursion (H0 = I / theta) */
static void lb_dir_twoloop(lb_t *s) {
    const size_t n = s->n, k = s->cnt;
    size_t i, j;
    for (j = 0; j < n; ++j) s->d[j] = s->g[j];
    for (i = k; i-- > 0;) {
        const double *si = lb_S(s, i), *yi = lb_Y(s, i);
        const double a = dot(si, s->d, n) / s->sy[(s->start + i) % s->m];
        s->alpha[i] = a;
        for (j = 0; j < n; ++j) s->d[j] -= a * yi[j];
    }
    if (k > 0) for (j = 0; j < n; ++j) s->d[j] /= s->theta;
    for (i = 0; i < k; ++i) {
        const double *si = lb_S(s, i), *yi = lb_Y(s, i);
        const double b = dot(yi, s->d, n) / s->sy[(s->start + i) % s->m];
        for (j = 0; j < n; ++j) s->d[j] += si[j] * (s->alpha[i] - b);
    }
    for (j = 0; j < n; ++j) s->d[j] = -s->d[j];
}

/* row b of W = [Y, theta S] (2k), columns oldest -> newest */
static void lb_wrow(lb_t *s, size_t b, double *w) {
    const size_t k = s->cnt;
    size_t i;
    for (i = 0; i < k; ++i) { w[i] = lb_Y(s, i)[b]; w[k + i] = s->theta * lb_S(s, i)[b]; }
}

/* q = M v with M = K^-1 (2k) */
static void lb_M(lb_t *s, const double *vin, double *out) {
    const size_t kk = 2 * s->cnt;
    memcpy(out, vin, kk * sizeof(double));
    lu_solve(s->Kf, kk, s->piv, out);
}

static int brk_cmp(const void *pa, const void *pb) {
    const brk_t *a = (const brk_t *)pa, *b = (const brk_t *)pb;
    if (a->t < b->t) return -1;
    if (a->t > b->t) return 1;
    return a->i < b->i ? -1 : (a->i > b->i ? 1 : 0);
}

/* K = [[-D, L^T], [L, theta S^T S]] factored into Kf; returns 0 or -1 */
static int lb_build_K(lb_t *s) {
    const size_t k = s->cnt, kk = 2 * k, n = s->n;
    size_t a, b;
    for (a = 0; a < k; ++a) {
        for (b = 0; b < k; ++b) {
            const double sayb = dot(lb_S(s, a), lb_Y(s, b), n), sasb = dot(lb_S(s, a), lb_S(s, b), n);
            s->K[a * kk + b] = (a == b) ? -sayb : 0.0;                    /* -D */
            s->K[(k + a) * kk + b] = (a > b) ? sayb : 0.0;                /* L */
            s->K[(k + a) * kk + k + b] = s->theta * sasb;                 /* theta S^T S */
        }
    }
    for (a = 0; a < k; ++a) for (b = 0; b < k; ++b) s->K[a * kk + k + b] = s->K[(k + b) * kk + a]; /* L^T */
    memcpy(s->Kf, s->K, kk * kk * sizeof(double));
    return lu_factor(s->Kf, kk, s->piv);
}

/* bounded: generalized Cauchy point + direct primal subspace step; sets d = xbar - x */
static void lb_dir_bounded(lb_t *s) {
    const size_t n = s->n;
    size_t i, j, nb = 0, kk;
    double fp = 0.0, fpp, fpp0, dtmin, told = 0.0, th;
    if (s->cnt > 0 && lb_build_K(s) != 0) s->cnt = 0; /* degenerate memory: drop it */
    kk = 2 * s->cnt;
    if (s->cnt > 0) {
        th = s->theta;
    } else { /* RA1-B1, B0 = th I in the sig-scaled units of s->g (max|s->g| in [0.5, 1)): th = sig is the classic
                L-BFGS-B raw step -g (exact, sig is a power of two), th = 1 the scale-invariant unit step; take the
                longer of the two, then lengthen it to >= 8 ulp(max|x|) so x + d != x */
        double gn = 0.0, xm = 0.0;
        for (i = 0; i < n; ++i) { gn = fmax(gn, fabs(s->g[i])); xm = fmax(xm, fabs(s->x[i])); }
        th = fmin(s->sig, 1.0);
        if (gn > 0.0 && gn / th < 8.0 * DBL_EPSILON * xm) th = gn / (8.0 * DBL_EPSILON * xm);
    }
    /* breakpoints */
    for (i = 0; i < n; ++i) {
        const double gi = s->g[i];
        double t = INFINITY;
        if (gi < 0.0 && isfinite(s->hi[i])) t = (s->x[i] - s->hi[i]) / gi;
        else if (gi > 0.0 && isfinite(s->lo[i])) t = (s->x[i] - s->lo[i]) / gi;
        if (!(t > 0.0)) t = 0.0;
        s->tb[i] = t;
        s->dcp[i] = (t == 0.0) ? 0.0 : -gi;
        s->xcp[i] = s->x[i];
        fp -= s->dcp[i] * s->dcp[i];
        if (t > 0.0 && isfinite(t)) { s->brk[nb].t = t; s->brk[nb].i = i; ++nb; }
    }
    if (fp == 0.0) { for (i = 0; i < n; ++i) s->d[i] = 0.0; return; }
    for (j = 0; j < kk; ++j) { s->p[j] = 0.0; s->c[j] = 0.0; }
    for (i = 0; i < n && kk > 0; ++i) {
        if (s->dcp[i] == 0.0) continue;
        lb_wrow(s, i, s->wb);
        for (j = 0; j < kk; ++j) s->p[j] += s->wb[j] * s->dcp[i];
    }
    fpp0 = -th * fp;
    fpp = fpp0;
    if (kk > 0) { lb_M(s, s->p, s->q); fpp -= dot(s->p, s->q, kk); }
    if (!(fpp > DBL_EPSILON * fpp0)) fpp = DBL_EPSILON * fpp0;
    dtmin = -fp / fpp;
    qsort(s->brk, nb, sizeof(brk_t), brk_cmp);
    for (j = 0; j < nb; ++j) {
        const size_t b = s->brk[j].i;
        const double t = s->brk[j].t, dt = t - told, gb = s->g[b];
        double zb, wMc = 0.0, wMp = 0.0, wMw = 0.0;
        if (dtmin < dt) break;
        s->xcp[b] = s->dcp[b] > 0.0 ? s->hi[b] : s->lo[b];
        zb = s->xcp[b] - s->x[b];
        if (kk > 0) {
            size_t r;
            for (r = 0; r < kk; ++r) s->c[r] += dt * s->p[r];
            lb_wrow(s, b, s->wb);
            lb_M(s, s->wb, s->q);                   /* q = M w_b (M symmetric) */
            wMc = dot(s->q, s->c, kk); wMp = dot(s->q, s->p, kk); wMw = dot(s->q, s->wb, kk);
        }
        fp += dt * fpp + gb * gb + th * gb * zb - gb * wMc;
        fpp -= th * gb * gb + 2.0 * gb * wMp + gb * gb * wMw;
        if (!(fpp > DBL_EPSILON * fpp0)) fpp = DBL_EPSILON * fpp0;
        if (kk > 0) { size_t r; for (r = 0; r < kk; ++r) s->p[r] += gb * s->wb[r]; }
        s->dcp[b] = 0.0;
        told = t;
        dtmin = -fp / fpp;
    }
    if (!(dtmin > 0.0)) dtmin = 0.0;
    told += dtmin;
    for (i = 0; i < n; ++i) {
        if (s->dcp[i] == 0.0) continue;
        s->xcp[i] = s->x[i] + told * s->dcp[i];
        if (s->xcp[i] < s->lo[i]) s->xcp[i] = s->lo[i];
        if (s->xcp[i] > s->hi[i]) s->xcp[i] = s->hi[i];
    }
    if (kk > 0) { size_t r; for (r = 0; r < kk; ++r) s->c[r] += dtmin * s->p[r]; }
    /* subspace minimization over the free variables at xcp */
    {
        double *Mc = s->z;  /* reuse: M c */
        int ok = 1;
        size_t nf = 0;
        if (kk > 0) lb_M(s, s->c, Mc);
        for (j = 0; j < kk; ++j) s->v[j] = 0.0;
        for (j = 0; j < kk * kk; ++j) s->AA[j] = 0.0;
        for (i = 0; i < n; ++i) {
            double r = 0.0;
            if (!(s->xcp[i] > s->lo[i] && s->xcp[i] < s->hi[i])) { s->tb[i] = 0.0; continue; }
            ++nf;
            r = s->g[i] + th * (s->xcp[i] - s->x[i]);
            if (kk > 0) {
                size_t a, b2;
                lb_wrow(s, i, s->wb);
                r -= dot(s->wb, Mc, kk);
                for (a = 0; a < kk; ++a) {
                    s->v[a] += s->wb[a] * r;
                    for (b2 = 0; b2 < kk; ++b2) s->AA[a * kk + b2] += s->wb[a] * s->wb[b2];
                }
            }
            s->tb[i] = r;   /* reduced gradient r_i on free variables */
            s->dcp[i] = 1.0; /* free marker */
        }
        for (i = 0; i < n; ++i) if (!(s->xcp[i] > s->lo[i] && s->xcp[i] < s->hi[i])) s->dcp[i] = 0.0;
        if (nf > 0 && kk > 0) {
            size_t a, b2;
            /* v <- M v; N = I - (1/theta) M A; z = N^-1 v */
            lb_M(s, s->v, s->q);
            memcpy(s->v, s->q, kk * sizeof(double));
            for (b2 = 0; b2 < kk; ++b2) {
                for (a = 0; a < kk; ++a) s->wb[a] = s->AA[a * kk + b2];
                lb_M(s, s->wb, s->q);
                for (a = 0; a < kk; ++a) s->K[a * kk + b2] = (a == b2 ? 1.0 : 0.0) - s->q[a] / th;
            }
            if (lu_factor(s->K, kk, s->piv2) == 0) {
                memcpy(s->z, s->v, kk * sizeof(double));
                lu_solve(s->K, kk, s->piv2, s->z);
                if (!all_finite(s->z, kk)) ok = 0;
            } else {
                ok = 0;
            }
        }
        /* xbar = projection of xcp + dhat; dhat_i = -r_i / theta - (1/theta^2) w_i^T z */
        for (i = 0; i < n; ++i) {
            double xb = s->xcp[i];
            if (s->dcp[i] != 0.0) {
                double dh = -s->tb[i] / th;
                if (kk > 0 && ok) { lb_wrow(s, i, s->wb); dh -= (dot(s->wb, s->z, kk) / th) / th; }
                s->tb[i] = dh;
                xb = s->xcp[i] + dh;
                if (xb < s->lo[i]) xb = s->lo[i];
                if (xb > s->hi[i]) xb = s->hi[i];
            }
            s->d[i] = xb - s->x[i];
        }
        if (!(dot(s->d, s->g, n) < 0.0)) { /* projection lost descent: truncate instead (L-BFGS-B 3.0) */
            double amx = 1.0;
            for (i = 0; i < n; ++i) {
                const double dh = s->dcp[i] != 0.0 ? s->tb[i] : 0.0;
                if (dh > 0.0 && isfinite(s->hi[i])) amx = fmin(amx, (s->hi[i] - s->xcp[i]) / dh);
                if (dh < 0.0 && isfinite(s->lo[i])) amx = fmin(amx, (s->lo[i] - s->xcp[i]) / dh);
            }
            if (!(amx > 0.0)) amx = 0.0;
            for (i = 0; i < n; ++i) {
                const double dh = s->dcp[i] != 0.0 ? s->tb[i] : 0.0;
                double xb = s->xcp[i] + amx * dh;
                if (xb < s->lo[i]) xb = s->lo[i];
                if (xb > s->hi[i]) xb = s->hi[i];
                s->d[i] = xb - s->x[i];
            }
        }
    }
}

static void lb_direction(lb_t *s) {
    if (s->bounded) lb_dir_bounded(s);
    else lb_dir_twoloop(s);
}

static void lb_trial(lb_t *s, double a) {
    size_t i;
    for (i = 0; i < s->n; ++i) {
        double t = s->x[i] + a * s->d[i];
        if (s->bounded) {
            if (t < s->lo[i]) t = s->lo[i];
            if (t > s->hi[i]) t = s->hi[i];
        }
        s->xt[i] = t;
    }
}

/* Hager-Zhang (2005) approximate Wolfe: once phi is flat to rounding (|phi - phi0| <= 1e-12 |phi0|),
 * accept on derivative evidence alone, c2 phi'(0) <= phi'(a) <= (2 c1 - 1) phi'(0). Without it the strong
 * Wolfe search cannot certify a decrease at the f-precision floor and stops early. */
static int lb_approx_wolfe(const lb_t *s) {
    const double tol = 1e-12 * fabs(s->phi0r) + 1e-300; /* flatness judged on the raw values */
    return fabs(s->phir - s->phi0r) <= tol && s->dphi >= s->o.c2 * s->dphi0 && s->dphi <= (2.0 * s->o.c1 - 1.0) * s->dphi0;
}

static void lb_take_trial(lb_t *s) {
    memcpy(s->xa, s->xt, s->n * sizeof(double));
    memcpy(s->ga, s->gt, s->n * sizeof(double));
    s->fa = s->phi;
    s->far = s->phir;
}

static double lb_interp(double alo, double flo, double dlo, double ahi, double fhi, double dhi) {
    const double w = ahi - alo, lo = fmin(alo, ahi) + 0.1 * fabs(w), hi = fmax(alo, ahi) - 0.1 * fabs(w);
    const double d1 = dlo + dhi - 3.0 * (flo - fhi) / (alo - ahi);
    const double rad = d1 * d1 - dlo * dhi;
    double a = 0.5 * (alo + ahi);
    if (rad >= 0.0 && isfinite(rad)) {
        const double d2 = (w >= 0.0 ? 1.0 : -1.0) * sqrt(rad);
        const double t = ahi - w * (dhi + d2 - d1) / (dhi - dlo + 2.0 * d2);
        if (isfinite(t) && t >= lo && t <= hi) a = t;
    }
    return a;
}

/* push (s, y) if it passes the cautious curvature filter */
static void lb_push(lb_t *s) {
    const size_t n = s->n;
    const double sty = dot(s->sv, s->yv, n), ns = nrm2(s->sv, n), ny = nrm2(s->yv, n), yty = dot(s->yv, s->yv, n);
    size_t slot;
    double th;
    if (!isfinite(sty) || !isfinite(yty) || !(sty > s->o.curvature_eps * ns * ny) || !(sty > 0.0)) return;
    th = yty / sty; /* only after sty > 0: y = 0 must not evaluate 0 / 0 (FE_INVALID), RA1-N1 */
    if (!(th > 0.0) || !isfinite(th)) return; /* yty underflow: theta = 0 would divide the direction by zero */
    if (s->cnt < s->m) { slot = (s->start + s->cnt) % s->m; s->cnt += 1; }
    else { slot = s->start; s->start = (s->start + 1) % s->m; }
    memcpy(s->S + slot * n, s->sv, n * sizeof(double));
    memcpy(s->Y + slot * n, s->yv, n * sizeof(double));
    s->sy[slot] = sty;
    s->theta = th;
}

/* resumable body; every request goes through LB_REQUEST (Duff-device coroutine, state in s) */
#define LB_REQUEST(NV, NG)                                                         \
    do {                                                                           \
        if (s->evals >= s->o.max_evals) { lb_fail(s, HYQ_OK, "done: max_evals reached"); goto lb_done; } \
        if (!all_finite(s->xt, n)) { lb_fail(s, HYQ_OK, "done: trial point not finite (Trap #48)"); goto lb_done; } \
        s->req_nv = (NV); s->req_ng = (NG);                                        \
        s->pc = __LINE__; return HYQ_NEED_DATA;                                    \
        case __LINE__:;                                                            \
    } while (0)

static int lb_run(lb_t *s) {
    const size_t n = s->n;
    size_t i;
    switch (s->pc) {
    case 0:
        memcpy(s->xt, s->x, n * sizeof(double));
        LB_REQUEST(1, 1);
        s->f = s->ft;
        s->fr = s->ftr;
        memcpy(s->g, s->gt, n * sizeof(double));
        s->have_iter = 1;
        for (;;) {
            if (lb_pgnorm(s) <= s->o.grad_tol) { lb_fail(s, HYQ_OK, "done: projected gradient <= grad_tol"); goto lb_done; }
            if (s->iters >= s->o.max_iters) { lb_fail(s, HYQ_OK, "done: max_iters reached"); goto lb_done; }
            lb_direction(s);
            s->dphi0 = dot(s->g, s->d, n);
            if (!(s->dphi0 < 0.0) && s->cnt > 0) {
                s->cnt = 0;
                lb_direction(s);
                s->dphi0 = dot(s->g, s->d, n);
            }
            if (!(s->dphi0 < 0.0)) { lb_fail(s, HYQ_OK, "done: no descent direction (stationary to working precision)"); goto lb_done; }
            {
                double dn = 0.0, xn = 1.0;
                for (i = 0; i < n; ++i) { dn = fmax(dn, fabs(s->d[i])); xn = fmax(xn, fabs(s->x[i])); }
                s->amax = s->bounded ? 1.0 : 1e10 * xn / dn;
                s->a = (!s->bounded && s->cnt == 0) ? 1.0 / nrm2(s->d, n) : 1.0;
                if (s->cnt == 0) { /* ULP floor for the unscaled first / reset step: below ~8 ulp(max|x|) the
                                      trial cannot move x at all (x0 = 1e20, Trap #30); quasi-Newton steps keep a = 1 */
                    double xm = 0.0;
                    for (i = 0; i < n; ++i) xm = fmax(xm, fabs(s->x[i]));
                    if (dn > 0.0 && s->a < 8.0 * DBL_EPSILON * (xm / dn)) s->a = 8.0 * DBL_EPSILON * (xm / dn);
                }
                if (s->bounded && s->a > s->amax) s->amax = s->a; /* projected trials stay feasible */
                s->a = fmin(s->a, s->amax);
            }
            s->phi0 = 0.0;
            s->phi0r = s->fr;
            s->ls_n = 0;
            s->have_lo = 0;
            s->first = 1;
            if (s->o.line_search == HYQ_LS_ARMIJO) {
                for (;;) {
                    lb_trial(s, s->a);
                    if (s->first) {
                        LB_REQUEST(1, 1);
                    } else {
                        LB_REQUEST(1, 0);
                    }
                    s->ls_n += 1;
                    s->phi = (s->ftr - s->fr) * s->sig;
                    s->phir = s->ftr;
                    if (s->phi <= s->phi0 + s->o.c1 * s->a * s->dphi0) {
                        if (!s->first) {
                            LB_REQUEST(0, 1);
                        }
                        lb_take_trial(s);
                        goto lb_accept;
                    }
                    if (s->ls_n >= s->o.max_line_evals) goto lb_lsfail;
                    {   /* safeguarded quadratic backtrack in [0.1 a, 0.5 a] */
                        const double den = 2.0 * (s->phi - s->phi0 - s->dphi0 * s->a);
                        double an = den > 0.0 ? -s->dphi0 * s->a * s->a / den : 0.5 * s->a;
                        if (!isfinite(an) || an < 0.1 * s->a) an = 0.1 * s->a;
                        if (an > 0.5 * s->a) an = 0.5 * s->a;
                        s->a = an;
                    }
                    s->first = 0;
                }
            }
            /* strong Wolfe (Nocedal-Wright Algorithms 3.5 / 3.6) */
            s->a_prev = 0.0; s->phi_prev = s->phi0; s->dphi_prev = s->dphi0;
            for (;;) {
                lb_trial(s, s->a);
                LB_REQUEST(1, 1);
                s->ls_n += 1;
                s->phi = (s->ftr - s->fr) * s->sig;
                s->phir = s->ftr;
                s->dphi = dot(s->gt, s->d, n);
                if (lb_approx_wolfe(s)) { lb_take_trial(s); goto lb_accept; }
                if (s->phi > s->phi0 + s->o.c1 * s->a * s->dphi0 || (!s->first && s->phi >= s->phi_prev)) {
                    s->alo = s->a_prev; s->philo = s->phi_prev; s->dphilo = s->dphi_prev; /* lo data in xa/ga iff have_lo */
                    s->ahi = s->a; s->phihi = s->phi; s->dphihi = s->dphi;
                    goto lb_zoom;
                }
                if (fabs(s->dphi) <= -s->o.c2 * s->dphi0) { lb_take_trial(s); goto lb_accept; }
                if (s->dphi >= 0.0) {
                    s->ahi = s->a_prev; s->phihi = s->phi_prev; s->dphihi = s->dphi_prev;
                    s->alo = s->a; s->philo = s->phi; s->dphilo = s->dphi;
                    lb_take_trial(s); s->have_lo = 1;
                    goto lb_zoom;
                }
                if (s->a >= s->amax || s->ls_n >= s->o.max_line_evals) { lb_take_trial(s); goto lb_accept; }
                lb_take_trial(s); s->have_lo = 1;
                s->a_prev = s->a; s->phi_prev = s->phi; s->dphi_prev = s->dphi;
                s->first = 0;
                s->a = fmin(2.0 * s->a, s->amax);
            }
        lb_zoom:
            for (;;) {
                if (s->ls_n >= s->o.max_line_evals || fabs(s->ahi - s->alo) <= DBL_EPSILON * fmax(s->alo, s->ahi)) {
                    if (s->have_lo) goto lb_accept;
                    goto lb_lsfail;
                }
                s->a = lb_interp(s->alo, s->philo, s->dphilo, s->ahi, s->phihi, s->dphihi);
                lb_trial(s, s->a);
                LB_REQUEST(1, 1);
                s->ls_n += 1;
                s->phi = (s->ftr - s->fr) * s->sig;
                s->phir = s->ftr;
                s->dphi = dot(s->gt, s->d, n);
                if (lb_approx_wolfe(s)) { lb_take_trial(s); goto lb_accept; }
                if (s->phi > s->phi0 + s->o.c1 * s->a * s->dphi0 || s->phi >= s->philo) {
                    s->ahi = s->a; s->phihi = s->phi; s->dphihi = s->dphi;
                } else {
                    if (fabs(s->dphi) <= -s->o.c2 * s->dphi0) { lb_take_trial(s); goto lb_accept; }
                    if (s->dphi * (s->ahi - s->alo) >= 0.0) { s->ahi = s->alo; s->phihi = s->philo; s->dphihi = s->dphilo; }
                    s->alo = s->a; s->philo = s->phi; s->dphilo = s->dphi;
                    lb_take_trial(s); s->have_lo = 1;
                }
            }
        lb_lsfail:
            if (s->cnt > 0 && !s->reset_tried) { s->cnt = 0; s->reset_tried = 1; continue; }
            lb_fail(s, HYQ_OK, "done: line search found no decrease (precision limit)");
            goto lb_done;
        lb_accept:
            for (i = 0; i < n; ++i) { s->sv[i] = s->xa[i] - s->x[i]; s->yv[i] = s->ga[i] - s->g[i]; }
            s->f_old = s->f;
            s->f_oldr = s->fr;
            memcpy(s->x, s->xa, n * sizeof(double));
            memcpy(s->g, s->ga, n * sizeof(double));
            s->f = s->fa;
            s->fr = s->far;
            s->iters += 1;
            s->reset_tried = 0;
            lb_push(s);
            if (s->o.ftol > 0.0 &&
                s->f_oldr - s->fr <= s->o.ftol * fmax(fmax(fabs(s->f_oldr), fabs(s->fr)), 1.0)) {
                lb_fail(s, HYQ_OK, "done: relative reduction <= ftol");
                goto lb_done;
            }
        }
    }
lb_done:
    {   /* stop reason + counters, e.g. "done: projected gradient <= grad_tol (iters 41, evals 52)" */
        char why[sizeof(s->err)];
        memcpy(why, s->err, sizeof(why));
        why[sizeof(why) - 1] = '\0';
        snprintf(s->err, sizeof(s->err), "%.120s (iters %lu, evals %lu)", why, (unsigned long)s->iters, (unsigned long)s->evals);
    }
    s->pc = -1;
    return HYQ_DONE;
}

static int lb_ask(void *self, const double **x_out, int32_t *nv, int32_t *ng) {
    lb_t *s = (lb_t *)self;
    int rc;
    if (!s) return HYQ_E_ARG;
    if (!x_out || !nv || !ng) return lb_fail(s, HYQ_E_ARG, "ask: NULL out pointer");
    if (s->state == ST_ASKED) return lb_fail(s, HYQ_E_ARG, "ask: previous request not told yet (double ask)");
    if (s->state != ST_DONE) {
        rc = (s->pc == -1) ? HYQ_DONE : lb_run(s);
        if (rc == HYQ_NEED_DATA) {
            s->state = ST_ASKED;
            *x_out = s->xt; *nv = s->req_nv; *ng = s->req_ng;
            return HYQ_NEED_DATA;
        }
        s->state = ST_DONE;
    }
    *x_out = NULL; *nv = 0; *ng = 0;
    return HYQ_DONE;
}

static int lb_tell(void *self, double value, double value_var, const double *grad, const double *grad_var) {
    lb_t *s = (lb_t *)self;
    if (!s) return HYQ_E_ARG;
    if (s->state == ST_DONE) return lb_fail(s, HYQ_E_ARG, "tell: optimizer is done");
    if (s->state != ST_ASKED) return lb_fail(s, HYQ_E_ARG, "tell: no outstanding ask (tell before ask or double tell)");
    if (s->req_nv && (!isfinite(value) || !isfinite(value_var) || value_var < 0.0))
        return lb_fail(s, HYQ_E_NUMERIC, "tell: non-finite value or invalid value variance (state unchanged)");
    if (s->req_ng) {
        if (!grad) return lb_fail(s, HYQ_E_ARG, "tell: NULL grad (a gradient was requested)");
        if (!all_finite(grad, s->n)) return lb_fail(s, HYQ_E_NUMERIC, "tell: non-finite gradient (state unchanged)");
        if (!var_ok(grad_var, s->n)) return lb_fail(s, HYQ_E_NUMERIC, "tell: invalid gradient variance (state unchanged)");
    }
    if (!s->have_scale) { /* first tell is always value + gradient: fix sig = 2^-e, max|g0| = m 2^e, m in [1/2, 1) */
        double gm = 0.0;
        int e = 0;
        size_t i;
        for (i = 0; i < s->n; ++i) gm = fmax(gm, fabs(grad[i]));
        if (gm > 0.0) (void)frexp(gm, &e);
        if (e < -1000) e = -1000;
        if (e > 1000) e = 1000;
        s->sig = ldexp(1.0, -e);
    }
    {
        size_t i;
        if (s->req_ng)
            for (i = 0; i < s->n; ++i)
                if (!isfinite(grad[i] * s->sig))
                    return lb_fail(s, HYQ_E_NUMERIC, "tell: gradient overflows the internal scale (state unchanged)");
        s->have_scale = 1;
        if (s->req_ng) for (i = 0; i < s->n; ++i) s->gt[i] = grad[i] * s->sig;
        if (s->req_nv) { s->ft = value; s->ftr = value; }
    }
    if (s->req_nv) {
        if (!s->has_best || value < s->best_f) {
            memcpy(s->best_x, s->xt, s->n * sizeof(double));
            s->best_f = value;
            s->has_best = 1;
        }
    }
    s->evals += 1;
    s->state = ST_READY;
    return HYQ_OK;
}

static int lb_best(void *self, double *x_out, double *value_out) {
    lb_t *s = (lb_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!x_out || !value_out) return lb_fail(s, HYQ_E_ARG, "best: NULL out pointer");
    if (!s->has_best) return lb_fail(s, HYQ_E_ARG, "best: no tell yet");
    if (s->have_iter) { /* the accepted iterate: at the f-precision floor it beats the lowest-f trial */
        memcpy(x_out, s->x, s->n * sizeof(double));
        *value_out = s->fr; /* raw told value of the accepted iterate */
    } else {           /* only x0 told so far */
        memcpy(x_out, s->best_x, s->n * sizeof(double));
        *value_out = s->best_f;
    }
    return HYQ_OK;
}

static const char *lb_error(void *self) { return self ? ((lb_t *)self)->err : "null optimizer"; }

static void lb_destroy(void *self) {
    lb_t *s = (lb_t *)self;
    if (!s) return;
    free(s->lo); free(s->hi); free(s->x); free(s->g); free(s->d); free(s->xt); free(s->gt); free(s->xa); free(s->ga);
    free(s->S); free(s->Y); free(s->sy); free(s->sv); free(s->yv);
    free(s->xcp); free(s->dcp); free(s->tb); free(s->K); free(s->Kf); free(s->AA); free(s->wb); free(s->p); free(s->c);
    free(s->q); free(s->v); free(s->z); free(s->alpha); free(s->piv); free(s->piv2); free(s->brk); free(s->best_x);
    free(s);
}

void hyq_lbfgs_options_init(hyq_lbfgs_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_iters = 1000;
    o->max_evals = 100000;
    o->memory = 10;
    o->grad_tol = 1e-8;
    o->ftol = 0.0;
    o->line_search = HYQ_LS_STRONG_WOLFE;
    o->c1 = 1e-4;
    o->c2 = 0.9;
    o->max_line_evals = 30;
    o->curvature_eps = 1e-10;
}

hyq_grad_opt *hyq_lbfgs_new(size_t nparams, const double *x0, const hyq_lbfgs_options *opts) {
    hyq_lbfgs_options o;
    lb_t *s;
    size_t i, n = nparams, m, kk;
    OPTS_OR_DEFAULT(hyq_lbfgs_options, hyq_lbfgs_options_init, opts, o);
    if (!x0 || n == 0 || !all_finite(x0, n)) return NULL;
    if (o.max_iters == 0 || o.max_evals == 0 || o.memory == 0 || o.memory > LB_MAX_MEM || o.max_line_evals == 0) return NULL;
    if (!isfinite(o.grad_tol) || o.grad_tol < 0.0 || !isfinite(o.ftol) || o.ftol < 0.0) return NULL;
    if (o.line_search != HYQ_LS_STRONG_WOLFE && o.line_search != HYQ_LS_ARMIJO) return NULL;
    if (!isfinite(o.c1) || !isfinite(o.c2) || !(o.c1 > 0.0 && o.c1 < 0.5) || !(o.c2 > o.c1 && o.c2 < 1.0)) return NULL;
    if (!isfinite(o.curvature_eps) || o.curvature_eps < 0.0) return NULL;
    for (i = 0; i < n; ++i) {
        const double l = o.lower ? o.lower[i] : -INFINITY, u = o.upper ? o.upper[i] : INFINITY;
        if (isnan(l) || isnan(u) || !(l <= u) || l == INFINITY || u == -INFINITY) return NULL;
    }
    m = o.memory;
    kk = 2 * m;
    if (n > SIZE_MAX / (sizeof(double) * m) || n > SIZE_MAX / sizeof(brk_t)) return NULL;
    s = (lb_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->lo = (double *)xcalloc(n, sizeof(double)); s->hi = (double *)xcalloc(n, sizeof(double));
    s->x = (double *)xcalloc(n, sizeof(double)); s->g = (double *)xcalloc(n, sizeof(double));
    s->d = (double *)xcalloc(n, sizeof(double)); s->xt = (double *)xcalloc(n, sizeof(double));
    s->gt = (double *)xcalloc(n, sizeof(double)); s->xa = (double *)xcalloc(n, sizeof(double));
    s->ga = (double *)xcalloc(n, sizeof(double)); s->sv = (double *)xcalloc(n, sizeof(double));
    s->yv = (double *)xcalloc(n, sizeof(double)); s->best_x = (double *)xcalloc(n, sizeof(double));
    s->S = (double *)xcalloc2(n, m, sizeof(double)); s->Y = (double *)xcalloc2(n, m, sizeof(double));
    s->sy = (double *)xcalloc(m, sizeof(double)); s->alpha = (double *)xcalloc(m, sizeof(double));
    s->xcp = (double *)xcalloc(n, sizeof(double)); s->dcp = (double *)xcalloc(n, sizeof(double));
    s->tb = (double *)xcalloc(n, sizeof(double)); s->brk = (brk_t *)xcalloc(n, sizeof(brk_t));
    s->K = (double *)xcalloc2(kk, kk, sizeof(double)); s->Kf = (double *)xcalloc2(kk, kk, sizeof(double));
    s->AA = (double *)xcalloc2(kk, kk, sizeof(double)); s->wb = (double *)xcalloc(kk, sizeof(double));
    s->p = (double *)xcalloc(kk, sizeof(double)); s->c = (double *)xcalloc(kk, sizeof(double));
    s->q = (double *)xcalloc(kk, sizeof(double)); s->v = (double *)xcalloc(kk, sizeof(double));
    s->z = (double *)xcalloc(kk, sizeof(double));
    s->piv = (size_t *)xcalloc(kk, sizeof(size_t)); s->piv2 = (size_t *)xcalloc(kk, sizeof(size_t));
    if (!s->lo || !s->hi || !s->x || !s->g || !s->d || !s->xt || !s->gt || !s->xa || !s->ga || !s->sv || !s->yv ||
        !s->best_x || !s->S || !s->Y || !s->sy || !s->alpha || !s->xcp || !s->dcp || !s->tb || !s->brk || !s->K ||
        !s->Kf || !s->AA || !s->wb || !s->p || !s->c || !s->q || !s->v || !s->z || !s->piv || !s->piv2) {
        lb_destroy(s);
        return NULL;
    }
    for (i = 0; i < n; ++i) {
        s->lo[i] = o.lower ? o.lower[i] : -INFINITY;
        s->hi[i] = o.upper ? o.upper[i] : INFINITY;
        if (isfinite(s->lo[i]) || isfinite(s->hi[i])) s->bounded = 1;
        s->x[i] = fmin(fmax(x0[i], s->lo[i]), s->hi[i]);
    }
    o.lower = NULL; o.upper = NULL; /* never keep caller pointers */
    s->o = o; s->n = n; s->m = m; s->theta = 1.0; s->sig = 1.0; s->state = ST_READY;
    snprintf(s->err, sizeof(s->err), "ok");
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = lb_ask; s->base.tell = lb_tell; s->base.best = lb_best;
    s->base.error = lb_error; s->base.destroy = lb_destroy;
    return &s->base;
}

/* ================================================================== FD bridge */
typedef struct {
    hyq_opt       base; /* MUST stay first */
    hyq_fd_options o;
    hyq_grad_opt *inner;
    size_t        n, npts;
    int           state, own_err, stuck; /* stuck: the inner request is outstanding but cannot be expanded */
    int32_t       nv, ng;
    double       *x, *pts, *hp, *hm, *g, *gv;
    char          err[192];
} fd_t;

static int fd_fail(fd_t *s, int code, const char *msg) { snprintf(s->err, sizeof(s->err), "%s", msg); s->own_err = 1; return code; }

static int fd_ask(void *self, size_t *npoints, const double **points) {
    fd_t *s = (fd_t *)self;
    const double *xi = NULL;
    int32_t nv = 0, ng = 0;
    size_t j, n, off;
    int rc;
    if (!s) return HYQ_E_ARG;
    if (!npoints || !points) return fd_fail(s, HYQ_E_ARG, "ask: NULL out pointer");
    if (s->state == ST_ASKED) return fd_fail(s, HYQ_E_ARG, "ask: previous batch not told yet (double ask)");
    if (s->state == ST_DONE) { *npoints = 0; *points = NULL; return HYQ_DONE; }
    /* the inner optimizer already holds the request it handed us (it is in its "asked" state): asking it again
       would be a double ask, so a failed expansion is sticky and is reported again, consistently */
    if (s->stuck) { s->own_err = 1; return s->stuck; }
    rc = s->inner->ask(s->inner->self, &xi, &nv, &ng);
    if (rc == HYQ_DONE) { s->state = ST_DONE; s->own_err = 0; *npoints = 0; *points = NULL; return HYQ_DONE; }
    if (rc != HYQ_NEED_DATA) { s->own_err = 0; return rc; }
    if (!xi || (nv != 0 && nv != 1) || (ng != 0 && ng != 1) || (!nv && !ng))
        return s->stuck = fd_fail(s, HYQ_E_BACKEND, "ask: inner optimizer returned an invalid request");
    n = s->n;
    memcpy(s->x, xi, n * sizeof(double));
    if (!all_finite(s->x, n)) return s->stuck = fd_fail(s, HYQ_E_NUMERIC, "ask: inner optimizer requested a non-finite point");
    s->nv = nv; s->ng = ng;
    if (!ng) {
        memcpy(s->pts, s->x, n * sizeof(double));
        s->npts = 1;
    } else {
        const int central = s->o.mode == HYQ_FD_CENTRAL;
        const int center = central ? nv : 1;
        off = 0;
        if (center) { memcpy(s->pts, s->x, n * sizeof(double)); off = 1; }
        for (j = 0; j < n; ++j) {
            const double h = s->o.relative_step ? s->o.step * fmax(1.0, fabs(s->x[j])) : s->o.step;
            const double xp = s->x[j] + h, xm = s->x[j] - h;
            s->hp[j] = xp - s->x[j];
            s->hm[j] = s->x[j] - xm;
            if (!isfinite(xp) || !(s->hp[j] > 0.0) || (central && (!isfinite(xm) || !(s->hm[j] > 0.0)))) /* forward: x + h only */
                return s->stuck = fd_fail(s, HYQ_E_NUMERIC, "ask: finite-difference step vanishes or overflows at x");
            {
                double *row = s->pts + (off + (central ? 2 * j : j)) * n;
                memcpy(row, s->x, n * sizeof(double));
                row[j] = xp;
                if (central) {
                    row += n;
                    memcpy(row, s->x, n * sizeof(double));
                    row[j] = xm;
                }
            }
        }
        s->npts = off + (central ? 2 * n : n);
    }
    s->state = ST_ASKED;
    s->own_err = 0;
    *npoints = s->npts; *points = s->pts;
    return HYQ_NEED_DATA;
}

static int fd_tell(void *self, const double *values, const double *variances) {
    fd_t *s = (fd_t *)self;
    size_t j, n;
    double val = 0.0, vvar = 0.0;
    int rc;
    if (!s) return HYQ_E_ARG;
    if (s->state == ST_DONE) return fd_fail(s, HYQ_E_ARG, "tell: optimizer is done");
    if (s->state != ST_ASKED) return fd_fail(s, HYQ_E_ARG, "tell: no outstanding ask (tell before ask or double tell)");
    if (!values) return fd_fail(s, HYQ_E_ARG, "tell: NULL values");
    if (!all_finite(values, s->npts)) return fd_fail(s, HYQ_E_NUMERIC, "tell: non-finite value (state unchanged)");
    if (!var_ok(variances, s->npts)) return fd_fail(s, HYQ_E_NUMERIC, "tell: invalid variance (state unchanged)");
    n = s->n;
    if (!s->ng) {
        val = values[0]; vvar = variances ? variances[0] : 0.0;
        rc = s->inner->tell(s->inner->self, val, vvar, NULL, NULL);
    } else {
        const int central = s->o.mode == HYQ_FD_CENTRAL;
        const size_t off = central ? (size_t)s->nv : 1;
        if (off) { val = values[0]; vvar = variances ? variances[0] : 0.0; }
        for (j = 0; j < n; ++j) {
            if (central) {
                const double fp = values[off + 2 * j], fm = values[off + 2 * j + 1], h = s->hp[j] + s->hm[j];
                s->g[j] = (fp - fm) / h;
                if (variances) { /* (v / h) / h: h * h underflows for valid h ~ 1e-170 (0 / 0 = NaN) */
                    const double vs = variances[off + 2 * j] + variances[off + 2 * j + 1];
                    s->gv[j] = vs == 0.0 ? 0.0 : (vs / h) / h;
                }
            } else {
                const double fp = values[1 + j];
                s->g[j] = (fp - values[0]) / s->hp[j];
                if (variances) {
                    const double vs = variances[1 + j] + variances[0];
                    s->gv[j] = vs == 0.0 ? 0.0 : (vs / s->hp[j]) / s->hp[j];
                }
            }
            if (!isfinite(s->g[j]) || (variances && !isfinite(s->gv[j])))
                return fd_fail(s, HYQ_E_NUMERIC, "tell: finite-difference gradient overflows (state unchanged)");
        }
        rc = s->inner->tell(s->inner->self, val, vvar, s->g, variances ? s->gv : NULL);
    }
    if (rc != HYQ_OK) { s->own_err = 0; return rc; } /* inner kept its request outstanding: so do we */
    s->state = ST_READY;
    s->own_err = 0;
    return HYQ_OK;
}

static int fd_best(void *self, double *x_out, double *value_out) {
    fd_t *s = (fd_t *)self;
    int rc;
    if (!s) return HYQ_E_ARG;
    rc = s->inner->best(s->inner->self, x_out, value_out);
    s->own_err = 0;
    return rc;
}

static const char *fd_error(void *self) {
    fd_t *s = (fd_t *)self;
    if (!s) return "null optimizer";
    return s->own_err ? s->err : s->inner->error(s->inner->self);
}

static void fd_destroy(void *self) {
    fd_t *s = (fd_t *)self;
    if (!s) return;
    if (s->o.owns_inner && s->inner) s->inner->destroy(s->inner->self);
    free(s->x); free(s->pts); free(s->hp); free(s->hm); free(s->g); free(s->gv);
    free(s);
}

void hyq_fd_options_init(hyq_fd_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->mode = HYQ_FD_CENTRAL;
    o->step = 1e-6;
}

hyq_opt *hyq_fd_grad_opt_new(size_t nparams, hyq_grad_opt *inner, const hyq_fd_options *opts) {
    hyq_fd_options o;
    fd_t *s;
    const size_t n = nparams;
    OPTS_OR_DEFAULT(hyq_fd_options, hyq_fd_options_init, opts, o);
    if (!inner || inner->abi != HYQ_ABI || !inner->ask || !inner->tell || !inner->best || !inner->error || !inner->destroy)
        return NULL;
    if (n == 0 || n > SIZE_MAX / 4 || (2 * n + 1) > SIZE_MAX / sizeof(double) / n) return NULL;
    if (o.mode != HYQ_FD_CENTRAL && o.mode != HYQ_FD_FORWARD) return NULL;
    if (!isfinite(o.step) || !(o.step > 0.0)) return NULL;
    if ((o.relative_step != 0 && o.relative_step != 1) || (o.owns_inner != 0 && o.owns_inner != 1)) return NULL;
    s = (fd_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->x = (double *)xcalloc(n, sizeof(double));
    s->pts = (double *)xcalloc2(2 * n + 1, n, sizeof(double));
    s->hp = (double *)xcalloc(n, sizeof(double)); s->hm = (double *)xcalloc(n, sizeof(double));
    s->g = (double *)xcalloc(n, sizeof(double)); s->gv = (double *)xcalloc(n, sizeof(double));
    if (!s->x || !s->pts || !s->hp || !s->hm || !s->g || !s->gv) {
        o.owns_inner = 0; /* creation failed: the caller still owns inner */
        s->o = o;
        fd_destroy(s);
        return NULL;
    }
    s->o = o; s->inner = inner; s->n = n; s->state = ST_READY;
    snprintf(s->err, sizeof(s->err), "ok");
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = fd_ask; s->base.tell = fd_tell; s->base.best = fd_best;
    s->base.error = fd_error; s->base.destroy = fd_destroy;
    return &s->base;
}
