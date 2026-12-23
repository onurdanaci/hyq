/* opt/src/hyq_opt.c - libhyq_opt: ask/tell SPSA and damped Gauss-Newton step (pure C99, no BLAS).
   CMA-ES and COBYLA are clean stubs (options_init implemented, *_new returns NULL) deferred to r004b. */
#include "hyq/opt.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ keyed SplitMix64 */
static uint64_t smix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
/* stateless Rademacher draw keyed on (seed, k, j) */
static double rademacher(uint64_t seed, uint64_t k, uint64_t j) {
    const uint64_t h = smix(smix(smix(seed) ^ k) ^ smix(j ^ 0x5bd1e995ULL));
    return (h >> 63) ? 1.0 : -1.0;
}

/* ------------------------------------------------------------------ SPSA */
enum { S_READY = 0, S_ASKED = 1, S_DONE = 2 };

typedef struct {
    hyq_opt          base;   /* MUST stay first: (hyq_opt *)self == &base */
    hyq_spsa_options o;
    size_t           n, evals, k;
    int              state, has_best;
    double           best_val;
    double          *theta, *pts, *delta, *next;
    char             err[192];
} spsa_t;

static int s_fail(spsa_t *s, int code, const char *msg) { snprintf(s->err, sizeof(s->err), "%s", msg); return code; }

static int spsa_ask(void *self, size_t *npoints, const double **points) {
    spsa_t *s = (spsa_t *)self;
    double ck;
    size_t j;
    if (!s) return HYQ_E_ARG;
    if (!npoints || !points) return s_fail(s, HYQ_E_ARG, "ask: NULL out pointer");
    if (s->state == S_ASKED) return s_fail(s, HYQ_E_ARG, "ask: previous batch not told yet (double ask)");
    if (s->state == S_DONE || s->evals + 2 > s->o.max_evals || s->evals + 2 < s->evals) {
        s->state = S_DONE;
        *npoints = 0; *points = NULL;
        return HYQ_DONE;
    }
    ck = s->o.c / pow((double)s->k + 1.0, s->o.gamma);
    if (!(ck > 0.0) || !isfinite(ck))
        return s_fail(s, HYQ_E_NUMERIC, "ask: perturbation c_k underflowed to 0 or is non-finite (state unchanged)");
    for (j = 0; j < s->n; ++j) {
        s->delta[j] = rademacher(s->o.seed, (uint64_t)s->k, (uint64_t)j);
        s->pts[j] = s->theta[j] + ck * s->delta[j];
        s->pts[s->n + j] = s->theta[j] - ck * s->delta[j];
        if (!isfinite(s->pts[j]) || !isfinite(s->pts[s->n + j]))
            return s_fail(s, HYQ_E_NUMERIC, "ask: theta +- c_k*delta overflows (state unchanged)");
    }
    s->state = S_ASKED;
    *npoints = 2; *points = s->pts;
    return HYQ_NEED_DATA;
}

static int spsa_tell(void *self, const double *values, const double *variances) {
    spsa_t *s = (spsa_t *)self;
    double ak, ck, scale;
    size_t j;
    if (!s) return HYQ_E_ARG;
    if (s->state == S_DONE) return s_fail(s, HYQ_E_ARG, "tell: optimizer is done");
    if (s->state != S_ASKED) return s_fail(s, HYQ_E_ARG, "tell: no outstanding ask (tell before ask or double tell)");
    if (!values) return s_fail(s, HYQ_E_ARG, "tell: NULL values");
    if (!isfinite(values[0]) || !isfinite(values[1])) return s_fail(s, HYQ_E_NUMERIC, "tell: non-finite value");
    if (variances && (!isfinite(variances[0]) || !isfinite(variances[1]) || variances[0] < 0.0 || variances[1] < 0.0))
        return s_fail(s, HYQ_E_NUMERIC, "tell: invalid variance");
    ak = s->o.a / pow((double)s->k + 1.0 + s->o.A, s->o.alpha);
    ck = s->o.c / pow((double)s->k + 1.0, s->o.gamma);
    scale = (0.5 * values[0] - 0.5 * values[1]) / ck; /* == (y+ - y-)/(2 c_k), overflow-free for finite inputs */
    for (j = 0; j < s->n; ++j) {
        const double g = scale * s->delta[j];
        s->next[j] = s->theta[j] - ak * g;
        if (!isfinite(s->next[j])) return s_fail(s, HYQ_E_NUMERIC, "tell: non-finite updated theta (state unchanged)");
    }
    memcpy(s->theta, s->next, s->n * sizeof(double));
    s->best_val = 0.5 * values[0] + 0.5 * values[1]; /* never overflows for finite inputs */
    s->has_best = 1;
    s->evals += 2;
    s->k += 1;
    s->state = S_READY;
    return HYQ_OK;
}

static int spsa_best(void *self, double *x_out, double *value_out) {
    spsa_t *s = (spsa_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!x_out || !value_out) return s_fail(s, HYQ_E_ARG, "best: NULL out pointer");
    if (!s->has_best) return s_fail(s, HYQ_E_ARG, "best: no tell yet");
    memcpy(x_out, s->theta, s->n * sizeof(double));
    *value_out = s->best_val;
    return HYQ_OK;
}

static const char *spsa_error(void *self) { return self ? ((spsa_t *)self)->err : "null optimizer"; }

static void spsa_destroy(void *self) {
    spsa_t *s = (spsa_t *)self;
    if (!s) return;
    free(s->theta); free(s->pts); free(s->delta); free(s->next);
    free(s);
}

void hyq_spsa_options_init(hyq_spsa_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 1000;
    o->a = 0.2;
    o->c = 0.1;
    o->alpha = 0.602;
    o->gamma = 0.101;
    o->A = 50.0;
    o->seed = 1;
}

hyq_opt *hyq_spsa_new(size_t nparams, const double *x0, const hyq_spsa_options *o) {
    spsa_t *s;
    size_t j;
    if (!x0 || !o || o->struct_size != sizeof(hyq_spsa_options)) return NULL;
    if (nparams == 0 || nparams > SIZE_MAX / (2 * sizeof(double))) return NULL;
    if (o->max_evals < 2) return NULL;
    if (!isfinite(o->a) || !isfinite(o->c) || !isfinite(o->alpha) || !isfinite(o->gamma) || !isfinite(o->A)) return NULL;
    if (!(o->a > 0) || !(o->c > 0) || !(o->alpha >= 0) || !(o->gamma >= 0) || !(o->A >= 0)) return NULL;
    for (j = 0; j < nparams; ++j) if (!isfinite(x0[j])) return NULL;
    s = (spsa_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->theta = (double *)malloc(nparams * sizeof(double));
    s->pts = (double *)malloc(2 * nparams * sizeof(double));
    s->delta = (double *)malloc(nparams * sizeof(double));
    s->next = (double *)malloc(nparams * sizeof(double));
    if (!s->theta || !s->pts || !s->delta || !s->next) { spsa_destroy(s); return NULL; }
    memcpy(s->theta, x0, nparams * sizeof(double));
    s->o = *o; s->n = nparams; s->state = S_READY;
    snprintf(s->err, sizeof(s->err), "ok");
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = spsa_ask; s->base.tell = spsa_tell; s->base.best = spsa_best;
    s->base.error = spsa_error; s->base.destroy = spsa_destroy;
    return &s->base;
}

/* ------------------------------------------------------------------ CMA-ES / COBYLA stubs (r004b) */
void hyq_cmaes_options_init(hyq_cmaes_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 1000;
    o->pop_size = 0;
    o->sigma0 = 0.3;
    o->tol = 1e-8;
    o->seed = 1;
}
void hyq_cobyla_options_init(hyq_cobyla_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 1000;
    o->rhobeg = 0.5;
    o->rhoend = 1e-6;
}
hyq_opt *hyq_cmaes_new(size_t nparams, const double *x0, const hyq_cmaes_options *opts) {
    (void)nparams; (void)x0; (void)opts;
    return NULL; /* deferred to r004b: never fake an optimizer */
}
hyq_opt *hyq_cobyla_new(size_t nparams, const double *x0, const hyq_cobyla_options *opts) {
    (void)nparams; (void)x0; (void)opts;
    return NULL; /* deferred to r004b: never fake an optimizer */
}

/* ------------------------------------------------------------------ damped Gauss-Newton */
/* Error-free transformations (FMA) for compensated dot products (Ogita-Rump-Oishi Dot2). */
static void two_sum(double a, double b, double *s, double *e) { double z; *s = a + b; z = *s - a; *e = (a - (*s - z)) + (b - z); }
typedef struct { double s, c; } dot2_t;
static void dot2_add(dot2_t *d, double x, double y) {
    const double p = x * y, pe = fma(x, y, -p);
    double t, te;
    two_sum(d->s, p, &t, &te);
    d->s = t; d->c += te + pe;
}

/* Accurate e = J x + r (m) and g = J^T e + lam x (n); returns ||g||_2 (Inf/NaN if anything overflowed). */
static double normal_residual(size_t m, size_t n, const double *J, const double *r, double lam, const double *x, double *e, double *g) {
    size_t i, k;
    double gg = 0.0;
    for (i = 0; i < m; ++i) {
        dot2_t d = { 0.0, 0.0 };
        dot2_add(&d, r[i], 1.0);
        for (k = 0; k < n; ++k) dot2_add(&d, J[i * n + k], x[k]);
        e[i] = d.s + d.c;
    }
    for (k = 0; k < n; ++k) {
        dot2_t d = { 0.0, 0.0 };
        for (i = 0; i < m; ++i) dot2_add(&d, J[i * n + k], e[i]);
        dot2_add(&d, lam, x[k]);
        g[k] = d.s + d.c;
        gg += g[k] * g[k];
    }
    return sqrt(gg);
}

/* R^T R y = -g with R stored in the upper triangle of A (row-major, n columns). */
static void solve_rtr(size_t n, const double *A, const double *g, double *y) {
    size_t j, k;
    for (k = 0; k < n; ++k) {
        double s = -g[k];
        for (j = 0; j < k; ++j) s -= A[j * n + k] * y[j];
        y[k] = s / A[k * n + k];
    }
    for (k = n; k-- > 0;) {
        double s = y[k];
        for (j = k + 1; j < n; ++j) s -= A[k * n + j] * y[j];
        y[k] = s / A[k * n + k];
    }
}

/* Solves (J^T J + lam I) s = -J^T r.
   1. Exact power-of-two equilibration: J' = J 2^-ej, r' = r 2^-er, lam' = lam 2^-2ej, s = s' 2^(er-ej)
      (no rounding; removes overflow/underflow for |J|,|r| anywhere in the double range).
   2. Householder QR of [J'; sqrt(lam') I] (lam > 0) or J' (lam == 0), each column normalised before the reflector.
   3. Up to 3 sweeps of corrected semi-normal equations with Dot2 residuals; a sweep is kept only if the
      normal-equation residual strictly decreases (never worse than the backward-stable QR step). */
int hyq_gauss_newton_step(size_t m, size_t n, const double *J_row_major, const double *residual, double damping, double *step_out) {
    const double *J = J_row_major, *r = residual;
    size_t rows, mn, i, j, k, it;
    int ej = 0, er = 0, el = 0, status = HYQ_OK;
    double jmax = 0.0, rmx = 0.0, lam = 0.0, sd, lm, rdmax = 0.0, gn, jf = 0.0, rf = 0.0;
    double *A = NULL, *Js = NULL, *rs = NULL, *b = NULL, *x = NULL, *e = NULL, *g = NULL, *y = NULL, *xc = NULL, *gc = NULL;

    if (!J || !r || !step_out || m == 0 || n == 0) return HYQ_E_ARG;
    if (!isfinite(damping) || damping < 0.0) return HYQ_E_NUMERIC;
    if (damping == 0.0 && m < n) return HYQ_E_NUMERIC;
    /* every size check happens before J or r is dereferenced */
    rows = damping > 0.0 ? m + n : m;
    if (m > SIZE_MAX / n || m * n > SIZE_MAX / sizeof(double)) return HYQ_E_NUMERIC;
    if (rows < m || rows > SIZE_MAX / n || rows * n > SIZE_MAX / sizeof(double)) return HYQ_E_NUMERIC;
    mn = m * n;
    for (i = 0; i < mn; ++i) { if (!isfinite(J[i])) return HYQ_E_NUMERIC; if (fabs(J[i]) > jmax) jmax = fabs(J[i]); }
    for (i = 0; i < m; ++i) { if (!isfinite(r[i])) return HYQ_E_NUMERIC; if (fabs(r[i]) > rmx) rmx = fabs(r[i]); }
    if (jmax == 0.0) { /* J == 0: the damped step is exactly 0, the undamped system is singular */
        if (damping == 0.0) return HYQ_E_NUMERIC;
        for (k = 0; k < n; ++k) step_out[k] = 0.0;
        return HYQ_OK;
    }
    (void)frexp(jmax, &ej);
    if (rmx > 0.0) (void)frexp(rmx, &er);
    if (damping > 0.0) {
        lm = frexp(damping, &el);
        lam = ldexp(lm, el - 2 * ej);
        if (isinf(lam)) {
            /* lam' > DBL_MAX while ||J'^T J'|| <= rows: s = -J^T r / lam to full precision */
            for (k = 0; k < n; ++k) {
                dot2_t d = { 0.0, 0.0 };
                for (i = 0; i < m; ++i) dot2_add(&d, ldexp(J[i * n + k], -ej), ldexp(r[i], -er));
                step_out[k] = ldexp(-(d.s + d.c) / lm, ej + er - el);
            }
            return HYQ_OK;
        }
        if (lam == 0.0) lam = nextafter(0.0, 1.0); /* lam' below the subnormal range: keep the system SPD */
    }

    A = (double *)malloc(rows * n * sizeof(double));
    Js = (double *)malloc(mn * sizeof(double));
    rs = (double *)malloc(m * sizeof(double));
    b = (double *)malloc(rows * sizeof(double));
    x = (double *)malloc(n * sizeof(double));
    xc = (double *)malloc(n * sizeof(double));
    e = (double *)malloc(m * sizeof(double));
    g = (double *)malloc(n * sizeof(double));
    gc = (double *)malloc(n * sizeof(double));
    y = (double *)malloc(n * sizeof(double));
    if (!A || !Js || !rs || !b || !x || !xc || !e || !g || !gc || !y) { status = HYQ_E_MEMORY; goto out; }
    for (i = 0; i < mn; ++i) Js[i] = ldexp(J[i], -ej);
    for (i = 0; i < m; ++i) { rs[i] = ldexp(r[i], -er); b[i] = -rs[i]; }
    memcpy(A, Js, mn * sizeof(double));
    sd = sqrt(lam);
    for (i = m; i < rows; ++i) { for (j = 0; j < n; ++j) A[i * n + j] = 0.0; A[i * n + (i - m)] = sd; b[i] = 0.0; }

    /* Householder QR: R in the upper triangle of A, Q^T applied to b */
    for (k = 0; k < n; ++k) {
        double scale = 0.0, nrm = 0.0, alpha, v0, vtv, dot;
        int es;
        for (i = k; i < rows; ++i) scale = fmax(scale, fabs(A[i * n + k]));
        if (scale == 0.0) continue; /* zero column: R[k][k] = 0, caught by the rank check */
        (void)frexp(scale, &es);
        for (i = k; i < rows; ++i) { A[i * n + k] = ldexp(A[i * n + k], -es); nrm += A[i * n + k] * A[i * n + k]; }
        nrm = sqrt(nrm); /* column max now in [0.5, 1): nrm in [0.5, sqrt(rows)] */
        alpha = A[k * n + k] > 0.0 ? -nrm : nrm;
        v0 = A[k * n + k] - alpha;
        A[k * n + k] = v0; /* v = (v0, A[k+1..][k]); vtv >= nrm^2 >= 0.25 */
        vtv = v0 * v0;
        for (i = k + 1; i < rows; ++i) vtv += A[i * n + k] * A[i * n + k];
        for (j = k + 1; j < n; ++j) {
            dot = 0.0;
            for (i = k; i < rows; ++i) dot += A[i * n + k] * A[i * n + j];
            dot = 2.0 * dot / vtv;
            for (i = k; i < rows; ++i) A[i * n + j] -= dot * A[i * n + k];
        }
        dot = 0.0;
        for (i = k; i < rows; ++i) dot += A[i * n + k] * b[i];
        dot = 2.0 * dot / vtv;
        for (i = k; i < rows; ++i) b[i] -= dot * A[i * n + k];
        A[k * n + k] = ldexp(alpha, es); /* R[k][k] */
    }
    for (k = 0; k < n; ++k) {
        const double d = fabs(A[k * n + k]);
        if (!isfinite(d)) { status = HYQ_E_NUMERIC; goto out; }
        rdmax = fmax(rdmax, d);
    }
    if (!(rdmax > 0.0)) { status = HYQ_E_NUMERIC; goto out; }
    for (k = 0; k < n; ++k) {
        const double d = fabs(A[k * n + k]);
        /* undamped: numerical rank test; damped: the system is SPD, only an exact zero pivot is fatal */
        if (damping == 0.0 ? d <= 1e-14 * rdmax : !(d > 0.0)) { status = HYQ_E_NUMERIC; goto out; }
    }
    for (k = n; k-- > 0;) { /* back substitution R x = (Q^T b)[0..n) */
        double s = b[k];
        for (j = k + 1; j < n; ++j) s -= A[k * n + j] * x[j];
        x[k] = s / A[k * n + k];
    }
    for (k = 0; k < n; ++k) if (!isfinite(x[k])) { status = HYQ_E_NUMERIC; goto out; }

    /* guarded corrected semi-normal equation sweeps */
    for (i = 0; i < mn; ++i) jf += Js[i] * Js[i];
    for (i = 0; i < m; ++i) rf += rs[i] * rs[i];
    jf = sqrt(jf); rf = sqrt(rf);
    gn = normal_residual(m, n, Js, rs, lam, x, e, g);
    for (it = 0; it < 3 && isfinite(gn) && gn > 0.0; ++it) {
        double gnc, xn = 0.0;
        int ok = 1;
        solve_rtr(n, A, g, y);
        for (k = 0; k < n; ++k) { xc[k] = x[k] + y[k]; if (!isfinite(xc[k])) ok = 0; xn += x[k] * x[k]; }
        if (!ok) break;
        gnc = normal_residual(m, n, Js, rs, lam, xc, e, gc);
        /* keep the sweep if it lowers ||g||, or if ||g|| is already at the backward-error floor
           (measured at the accepted x: rounding x itself dominates and ||g|| cannot certify the improvement); a diverging
           CSNE (kappa^2 u > 1) leaves that floor at once and is rejected */
        if (!isfinite(gnc) || !(gnc < gn || gnc <= 8.0 * DBL_EPSILON * ((jf * jf + lam) * sqrt(xn) + jf * rf))) break;
        { double *t = x; x = xc; xc = t; t = g; g = gc; gc = t; }
        gn = gnc;
    }

    for (k = 0; k < n; ++k) { /* undo the equilibration */
        y[k] = ldexp(x[k], er - ej);
        if (!isfinite(y[k])) { status = HYQ_E_NUMERIC; goto out; }
    }
    memcpy(step_out, y, n * sizeof(double));
out:
    free(A); free(Js); free(rs); free(b); free(x); free(xc); free(e); free(g); free(gc); free(y);
    return status;
}
