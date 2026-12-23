/* opt/src/hyq_opt.c - libhyq_opt: ask/tell SPSA and damped Gauss-Newton step (pure C99, no BLAS).
   CMA-ES and COBYLA are clean stubs (options_init implemented, *_new returns NULL) deferred to r004b. */
#include "hyq/opt.h"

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
    for (j = 0; j < s->n; ++j) {
        s->delta[j] = rademacher(s->o.seed, (uint64_t)s->k, (uint64_t)j);
        s->pts[j] = s->theta[j] + ck * s->delta[j];
        s->pts[s->n + j] = s->theta[j] - ck * s->delta[j];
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
    scale = (values[0] - values[1]) / (2.0 * ck);
    for (j = 0; j < s->n; ++j) {
        const double g = scale * s->delta[j];
        s->next[j] = s->theta[j] - ak * g;
        if (!isfinite(s->next[j])) return s_fail(s, HYQ_E_NUMERIC, "tell: non-finite updated theta (state unchanged)");
    }
    memcpy(s->theta, s->next, s->n * sizeof(double));
    s->best_val = 0.5 * (values[0] + values[1]);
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
/* error-free transformations (FMA) for compensated dot products (Ogita-Rump-Oishi Dot2) */
static void two_sum(double a, double b, double *s, double *e) { double z; *s = a + b; z = *s - a; *e = (a - (*s - z)) + (b - z); }

/* accurate e = J s + r (m) and g = J^T e + damping * s (n) */
static void normal_residual(size_t m, size_t n, const double *J, const double *r, double damping, const double *x, double *e, double *g) {
    size_t i, k;
    for (i = 0; i < m; ++i) {
        double s = r[i], c = 0.0;
        for (k = 0; k < n; ++k) {
            const double p = J[i * n + k] * x[k], pe = fma(J[i * n + k], x[k], -p);
            double t, te;
            two_sum(s, p, &t, &te);
            s = t; c += te + pe;
        }
        e[i] = s + c;
    }
    for (k = 0; k < n; ++k) {
        double s = 0.0, c = 0.0, t, te, p, pe;
        for (i = 0; i < m; ++i) {
            p = J[i * n + k] * e[i]; pe = fma(J[i * n + k], e[i], -p);
            two_sum(s, p, &t, &te);
            s = t; c += te + pe;
        }
        p = damping * x[k]; pe = fma(damping, x[k], -p);
        two_sum(s, p, &t, &te);
        s = t; c += te + pe;
        g[k] = s + c;
    }
}

int hyq_gauss_newton_step(size_t m, size_t n, const double *J, const double *r, double damping, double *step_out) {
    size_t rows, i, j, k, it;
    double *A, *b, *x, *e, *g, *y, rmax = 0.0, sd;
    int status = HYQ_OK;
    if (!J || !r || !step_out || m == 0 || n == 0) return HYQ_E_ARG;
    if (!isfinite(damping) || damping < 0.0) return HYQ_E_NUMERIC;
    if (damping == 0.0 && m < n) return HYQ_E_NUMERIC;
    if (m > SIZE_MAX / n) return HYQ_E_NUMERIC;
    for (i = 0; i < m * n; ++i) if (!isfinite(J[i])) return HYQ_E_NUMERIC;
    for (i = 0; i < m; ++i) if (!isfinite(r[i])) return HYQ_E_NUMERIC;
    for (i = 0; i < m * n && J[i] == 0.0; ++i) {}
    if (i == m * n) { /* J == 0: the damped step is exactly 0, the undamped system is singular */
        if (damping == 0.0) return HYQ_E_NUMERIC;
        for (k = 0; k < n; ++k) step_out[k] = 0.0;
        return HYQ_OK;
    }
    rows = damping > 0.0 ? m + n : m;
    if (rows < m || rows > SIZE_MAX / n || rows * n > SIZE_MAX / sizeof(double)) return HYQ_E_NUMERIC;
    A = (double *)malloc(rows * n * sizeof(double));
    b = (double *)malloc(rows * sizeof(double));
    x = (double *)malloc(n * sizeof(double));
    e = (double *)malloc(m * sizeof(double));
    g = (double *)malloc(n * sizeof(double));
    y = (double *)malloc(n * sizeof(double));
    if (!A || !b || !x || !e || !g || !y) { status = HYQ_E_MEMORY; goto out; }
    /* augmented least squares [J; sqrt(d) I] x ~= [-r; 0] (row-major) */
    memcpy(A, J, m * n * sizeof(double));
    for (i = 0; i < m; ++i) b[i] = -r[i];
    sd = sqrt(damping);
    for (i = m; i < rows; ++i) { for (j = 0; j < n; ++j) A[i * n + j] = 0.0; A[i * n + (i - m)] = sd; b[i] = 0.0; }
    /* Householder QR: R in the upper triangle of A, Q^T applied to b */
    for (k = 0; k < n; ++k) {
        double nrm = 0.0, scale = 0.0, alpha, v0, vtv, dot;
        for (i = k; i < rows; ++i) scale = fmax(scale, fabs(A[i * n + k]));
        if (scale == 0.0) continue; /* zero column: R[k][k] = 0, caught by the rank check */
        for (i = k; i < rows; ++i) { const double t = A[i * n + k] / scale; nrm += t * t; }
        nrm = scale * sqrt(nrm);
        alpha = A[k * n + k] > 0 ? -nrm : nrm;
        v0 = A[k * n + k] - alpha;
        A[k * n + k] = v0; /* v = (v0, A[k+1..][k]) stored in column k */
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
        A[k * n + k] = alpha; /* R[k][k] (the reflector body below the diagonal is no longer needed) */
    }
    for (k = 0; k < n; ++k) rmax = fmax(rmax, fabs(A[k * n + k]));
    if (!(rmax > 0.0) || !isfinite(rmax)) { status = HYQ_E_NUMERIC; goto out; }
    for (k = 0; k < n; ++k) if (fabs(A[k * n + k]) <= 1e-14 * rmax) { status = HYQ_E_NUMERIC; goto out; }
    /* back substitution R x = (Q^T b)[0..n) */
    for (k = n; k-- > 0;) {
        double s = b[k];
        for (j = k + 1; j < n; ++j) s -= A[k * n + j] * x[j];
        x[k] = s / A[k * n + k];
    }
    /* corrected semi-normal equations: R^T R dx = -g with g = J^T (J x + r) + d x evaluated with Dot2 */
    for (it = 0; it < 3; ++it) {
        normal_residual(m, n, J, r, damping, x, e, g);
        for (k = 0; k < n; ++k) { /* R^T y = -g (forward) */
            double s = -g[k];
            for (j = 0; j < k; ++j) s -= A[j * n + k] * y[j];
            y[k] = s / A[k * n + k];
        }
        for (k = n; k-- > 0;) { /* R dx = y (backward), dx stored in y */
            double s = y[k];
            for (j = k + 1; j < n; ++j) s -= A[k * n + j] * y[j];
            y[k] = s / A[k * n + k];
        }
        for (k = 0; k < n; ++k) x[k] += y[k];
    }
    for (k = 0; k < n; ++k) if (!isfinite(x[k])) { status = HYQ_E_NUMERIC; goto out; }
    memcpy(step_out, x, n * sizeof(double));
out:
    free(A); free(b); free(x); free(e); free(g); free(y);
    return status;
}
