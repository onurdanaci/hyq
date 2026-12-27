/* opt/src/dfree_opt.c - r025a derivative-free hyq_opt optimizers (pure C99, no BLAS): Spall 2-SPSA,
 * Powell conjugate directions with Brent line minimization, Gao-Han adaptive Nelder-Mead.
 * See include/hyq/opt_ext.h for the contracts. */
#include "hyq/opt_ext.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ST_READY = 0, ST_ASKED = 1, ST_DONE = 2 };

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

static int var_ok(const double *v, size_t n) {
    size_t i;
    if (!v) return 1;
    for (i = 0; i < n; ++i) if (!isfinite(v[i]) || v[i] < 0.0) return 0;
    return 1;
}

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

/* keyed SplitMix64 (same construction as hyq_spsa: stateless draws keyed on (seed, stream, k, j)) */
static uint64_t smix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
static double rademacher(uint64_t seed, uint64_t stream, uint64_t k, uint64_t j) {
    const uint64_t h = smix(smix(smix(smix(seed) ^ stream) ^ k) ^ smix(j ^ 0x5bd1e995ULL));
    return (h >> 63) ? 1.0 : -1.0;
}

/* cyclic Jacobi eigendecomposition of symmetric A (n x n, destroyed); V gets eigenvectors (columns) */
static void jacobi_eig(double *A, size_t n, double *V, double *lam) {
    size_t i, j, p, q, sweep;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) V[i * n + j] = (i == j) ? 1.0 : 0.0;
    for (sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0, tot = 0.0;
        for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) {
            tot += A[i * n + j] * A[i * n + j];
            if (i != j) off += A[i * n + j] * A[i * n + j];
        }
        if (!(off > 1e-30 * tot)) break;
        for (p = 0; p + 1 < n; ++p) {
            for (q = p + 1; q < n; ++q) {
                const double apq = A[p * n + q];
                double theta, t, c, s;
                size_t r;
                if (apq == 0.0) continue;
                theta = (A[q * n + q] - A[p * n + p]) / (2.0 * apq);
                /* |theta| > 1e150: theta^2 would overflow (t -> 0 instead of ~ 1/(2 theta)) */
                t = fabs(theta) > 1e150 ? 0.5 / theta
                                        : (theta >= 0.0 ? 1.0 : -1.0) / (fabs(theta) + sqrt(theta * theta + 1.0));
                c = 1.0 / sqrt(t * t + 1.0);
                s = t * c;
                for (r = 0; r < n; ++r) {
                    const double arp = A[r * n + p], arq = A[r * n + q];
                    A[r * n + p] = c * arp - s * arq;
                    A[r * n + q] = s * arp + c * arq;
                }
                for (r = 0; r < n; ++r) {
                    const double apr = A[p * n + r], aqr = A[q * n + r];
                    A[p * n + r] = c * apr - s * aqr;
                    A[q * n + r] = s * apr + c * aqr;
                }
                for (r = 0; r < n; ++r) {
                    const double vrp = V[r * n + p], vrq = V[r * n + q];
                    V[r * n + p] = c * vrp - s * vrq;
                    V[r * n + q] = s * vrp + c * vrq;
                }
            }
        }
    }
    for (i = 0; i < n; ++i) lam[i] = A[i * n + i];
}

/* ================================================================== 2-SPSA */
typedef struct {
    hyq_opt           base; /* MUST stay first */
    hyq_spsa2_options o;
    size_t            n, k, evals;
    int               state, has_best;
    double            best_val, ck, ctk;
    double           *theta, *pts, *D, *Dt, *H, *Hn, *B, *V, *lam, *g, *w, *step, *next;
    char              err[192];
} sp2_t;

static int sp2_fail(sp2_t *s, int code, const char *msg) { snprintf(s->err, sizeof(s->err), "%s", msg); return code; }

static int sp2_ask(void *self, size_t *npoints, const double **points) {
    sp2_t *s = (sp2_t *)self;
    const size_t n = s ? s->n : 0;
    size_t j;
    if (!s) return HYQ_E_ARG;
    if (!npoints || !points) return sp2_fail(s, HYQ_E_ARG, "ask: NULL out pointer");
    if (s->state == ST_ASKED) return sp2_fail(s, HYQ_E_ARG, "ask: previous batch not told yet (double ask)");
    if (s->state == ST_DONE || s->evals + 4 > s->o.max_evals) {
        if (s->state != ST_DONE) sp2_fail(s, HYQ_OK, "done: max_evals reached");
        s->state = ST_DONE;
        *npoints = 0; *points = NULL;
        return HYQ_DONE;
    }
    s->ck = s->o.c / pow((double)s->k + 1.0, s->o.gamma);
    s->ctk = s->o.c_tilde / pow((double)s->k + 1.0, s->o.gamma);
    if (!(s->ck > 0.0) || !isfinite(s->ck) || !(s->ctk > 0.0) || !isfinite(s->ctk))
        return sp2_fail(s, HYQ_E_NUMERIC, "ask: perturbation c_k underflowed to 0 or is non-finite (state unchanged)");
    for (j = 0; j < n; ++j) {
        s->D[j] = rademacher(s->o.seed, 1, (uint64_t)s->k, (uint64_t)j);
        s->Dt[j] = rademacher(s->o.seed, 2, (uint64_t)s->k, (uint64_t)j);
        s->pts[j] = s->theta[j] + s->ck * s->D[j];
        s->pts[n + j] = s->theta[j] - s->ck * s->D[j];
        s->pts[2 * n + j] = s->pts[j] + s->ctk * s->Dt[j];
        s->pts[3 * n + j] = s->pts[n + j] + s->ctk * s->Dt[j];
    }
    if (!all_finite(s->pts, 4 * n)) return sp2_fail(s, HYQ_E_NUMERIC, "ask: perturbed point overflows (state unchanged)");
    s->state = ST_ASKED;
    *npoints = 4; *points = s->pts;
    return HYQ_NEED_DATA;
}

static int sp2_tell(void *self, const double *y, const double *variances) {
    sp2_t *s = (sp2_t *)self;
    const size_t n = s ? s->n : 0;
    double ak, gs, dy, hc, wk, hm = 0.0, lmax = 0.0;
    size_t i, j;
    if (!s) return HYQ_E_ARG;
    if (s->state == ST_DONE) return sp2_fail(s, HYQ_E_ARG, "tell: optimizer is done");
    if (s->state != ST_ASKED) return sp2_fail(s, HYQ_E_ARG, "tell: no outstanding ask (tell before ask or double tell)");
    if (!y) return sp2_fail(s, HYQ_E_ARG, "tell: NULL values");
    if (!all_finite(y, 4)) return sp2_fail(s, HYQ_E_NUMERIC, "tell: non-finite value (state unchanged)");
    if (!var_ok(variances, 4)) return sp2_fail(s, HYQ_E_NUMERIC, "tell: invalid variance (state unchanged)");
    ak = s->o.a / pow((double)s->k + 1.0 + s->o.A, s->o.alpha);
    gs = (0.5 * y[0] - 0.5 * y[1]) / s->ck;                 /* (y+ - y-) / (2 c_k), overflow-free */
    dy = (0.5 * y[2] - 0.5 * y[0]) - (0.5 * y[3] - 0.5 * y[1]); /* half the second difference */
    hc = dy / (s->ck * s->ctk);                              /* = dy_full / (2 c_k ct_k) */
    wk = 1.0 / ((double)s->k + 1.0);
    for (j = 0; j < n; ++j) s->g[j] = gs * s->D[j];
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) {
        const double hij = hc * 0.5 * (s->Dt[i] * s->D[j] + s->D[i] * s->Dt[j]);
        s->Hn[i * n + j] = (1.0 - wk) * s->H[i * n + j] + wk * hij;
        if (!isfinite(s->Hn[i * n + j])) return sp2_fail(s, HYQ_E_NUMERIC, "tell: Hessian estimate overflows (state unchanged)");
        if (fabs(s->Hn[i * n + j]) > hm) hm = fabs(s->Hn[i * n + j]);
    }
    if (s->k < s->o.warmup_iters || !(hm > 0.0)) {
        for (j = 0; j < n; ++j) s->step[j] = ak * s->g[j];
    } else {
        /* pre-normalized Jacobi: B = Hbar / hm (entries in [-1, 1]); H^-1 g = V diag(1/lam~) V^T g / hm */
        for (i = 0; i < n * n; ++i) s->B[i] = s->Hn[i] / hm;
        jacobi_eig(s->B, n, s->V, s->lam);
        for (i = 0; i < n; ++i) if (fabs(s->lam[i]) > lmax) lmax = fabs(s->lam[i]);
        if (!(lmax > 0.0) || !isfinite(lmax)) {
            for (j = 0; j < n; ++j) s->step[j] = ak * s->g[j];
        } else {
            for (i = 0; i < n; ++i) {   /* w = diag(1/lam~) V^T g */
                double t = 0.0, l = fabs(s->lam[i]);
                for (j = 0; j < n; ++j) t += s->V[j * n + i] * s->g[j];
                if (l < s->o.hessian_floor * lmax) l = s->o.hessian_floor * lmax;
                s->w[i] = t / l;
            }
            for (j = 0; j < n; ++j) {
                double t = 0.0;
                for (i = 0; i < n; ++i) t += s->V[j * n + i] * s->w[i];
                s->step[j] = ak * (t / hm);
            }
        }
    }
    if (!all_finite(s->step, n)) return sp2_fail(s, HYQ_E_NUMERIC, "tell: non-finite step (state unchanged)");
    if (s->o.max_step_norm > 0.0) { /* overflow-free L2 cap: ||step||_2 may exceed DBL_MAX for finite entries */
        double vmax = 0.0, u = 0.0;
        for (j = 0; j < n; ++j) if (fabs(s->step[j]) > vmax) vmax = fabs(s->step[j]);
        if (vmax > 0.0) {
            for (j = 0; j < n; ++j) { const double t = s->step[j] / vmax; u += t * t; }
            u = sqrt(u);
            if (u > s->o.max_step_norm / vmax)
                for (j = 0; j < n; ++j) s->step[j] = (s->step[j] / vmax) * (s->o.max_step_norm / u);
        }
    }
    for (j = 0; j < n; ++j) {
        s->next[j] = s->theta[j] - s->step[j];
        if (!isfinite(s->next[j])) return sp2_fail(s, HYQ_E_NUMERIC, "tell: non-finite updated theta (state unchanged)");
    }
    memcpy(s->theta, s->next, n * sizeof(double));
    memcpy(s->H, s->Hn, n * n * sizeof(double));
    s->best_val = 0.5 * y[0] + 0.5 * y[1];
    s->has_best = 1;
    s->evals += 4;
    s->k += 1;
    s->state = ST_READY;
    return HYQ_OK;
}

static int sp2_best(void *self, double *x_out, double *value_out) {
    sp2_t *s = (sp2_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!x_out || !value_out) return sp2_fail(s, HYQ_E_ARG, "best: NULL out pointer");
    if (!s->has_best) return sp2_fail(s, HYQ_E_ARG, "best: no tell yet");
    memcpy(x_out, s->theta, s->n * sizeof(double));
    *value_out = s->best_val;
    return HYQ_OK;
}

static const char *sp2_error(void *self) { return self ? ((sp2_t *)self)->err : "null optimizer"; }

static void sp2_destroy(void *self) {
    sp2_t *s = (sp2_t *)self;
    if (!s) return;
    free(s->theta); free(s->pts); free(s->D); free(s->Dt); free(s->H); free(s->Hn); free(s->B); free(s->V);
    free(s->lam); free(s->g); free(s->w); free(s->step); free(s->next);
    free(s);
}

void hyq_spsa2_options_init(hyq_spsa2_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 1000;
    o->a = 0.5;
    o->c = 0.1;
    o->c_tilde = 0.0;
    o->alpha = 0.602;
    o->gamma = 0.101;
    o->A = 10.0;
    o->hessian_floor = 1e-2;
    o->seed = 1;
}

hyq_opt *hyq_spsa2_new(size_t nparams, const double *x0, const hyq_spsa2_options *opts) {
    hyq_spsa2_options o;
    sp2_t *s;
    const size_t n = nparams;
    OPTS_OR_DEFAULT(hyq_spsa2_options, hyq_spsa2_options_init, opts, o);
    if (!x0 || n == 0 || !all_finite(x0, n)) return NULL;
    if (n > 4096 || o.max_evals < 4) return NULL; /* dense n x n Hessian: keep n bounded */
    if (o.c_tilde == 0.0) o.c_tilde = o.c;
    if (!isfinite(o.a) || !isfinite(o.c) || !isfinite(o.c_tilde) || !isfinite(o.alpha) || !isfinite(o.gamma) ||
        !isfinite(o.A) || !isfinite(o.hessian_floor) || !isfinite(o.max_step_norm)) return NULL;
    if (!(o.a > 0.0) || !(o.c > 0.0) || !(o.c_tilde > 0.0) || o.alpha < 0.0 || o.gamma < 0.0 || o.A < 0.0) return NULL;
    if (!(o.hessian_floor > 0.0 && o.hessian_floor <= 1.0) || o.max_step_norm < 0.0) return NULL;
    s = (sp2_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->theta = (double *)xcalloc(n, sizeof(double)); s->pts = (double *)xcalloc(4 * n, sizeof(double));
    s->D = (double *)xcalloc(n, sizeof(double)); s->Dt = (double *)xcalloc(n, sizeof(double));
    s->H = (double *)xcalloc2(n, n, sizeof(double)); s->Hn = (double *)xcalloc2(n, n, sizeof(double));
    s->B = (double *)xcalloc2(n, n, sizeof(double)); s->V = (double *)xcalloc2(n, n, sizeof(double));
    s->lam = (double *)xcalloc(n, sizeof(double)); s->g = (double *)xcalloc(n, sizeof(double));
    s->w = (double *)xcalloc(n, sizeof(double)); s->step = (double *)xcalloc(n, sizeof(double));
    s->next = (double *)xcalloc(n, sizeof(double));
    if (!s->theta || !s->pts || !s->D || !s->Dt || !s->H || !s->Hn || !s->B || !s->V || !s->lam || !s->g || !s->w ||
        !s->step || !s->next) {
        sp2_destroy(s);
        return NULL;
    }
    memcpy(s->theta, x0, n * sizeof(double));
    s->o = o; s->n = n; s->state = ST_READY;
    snprintf(s->err, sizeof(s->err), "ok");
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = sp2_ask; s->base.tell = sp2_tell; s->base.best = sp2_best;
    s->base.error = sp2_error; s->base.destroy = sp2_destroy;
    return &s->base;
}

/* ================================================================== Powell */
#define PW_GOLD 1.618033988749895
#define PW_CGOLD 0.3819660112501051
#define PW_GLIMIT 100.0

typedef struct {
    hyq_opt            base; /* MUST stay first */
    hyq_powell_options o;
    size_t             n, evals, i, ibig, nbr, it;
    int                state, pc, lpc, has_best;
    double            *x, *U, *xs, *ld, *pt, *nd;
    double             fx, fs, fbefore, big, fext, fval, tt, lt, lf, zeps;
    int                moved;  /* the last PW_LINE moved x (a strict decrease was found) */
    /* bracket */
    double             ax, bx, cx, fa, fb, fc, u, fu, ulim;
    /* Brent */
    double             ba, bb, bxx, bw, bv, bfx, bfw, bfv, be, bd;
    double            *best_x, best_f;
    char               err[192];
} pw_t;

static int pw_fail(pw_t *s, int code, const char *msg) { snprintf(s->err, sizeof(s->err), "%s", msg); return code; }

/* pt = x + t ld; returns 0, or -1 when non-finite */
static int pw_point(pw_t *s, double t) {
    size_t j;
    for (j = 0; j < s->n; ++j) {
        s->pt[j] = s->x[j] + t * s->ld[j];
        if (!isfinite(s->pt[j])) return -1;
    }
    return 0;
}

#define PW_LEVAL(T, OUT)                                                     \
    do {                                                                     \
        s->tt = (T);                                                         \
        if (pw_point(s, s->tt) != 0) { (OUT) = INFINITY; break; }            \
        s->lpc = __LINE__; return 1;                                         \
        case __LINE__:;                                                      \
        (OUT) = s->fval;                                                     \
    } while (0)

/* line minimization of phi(t) = f(x + t ld) with phi(0) = fx known: returns 1 while it needs pt
 * evaluated (resume after the tell), 0 when done with (lt, lf). NR mnbrak + Brent. */
static int pw_line(pw_t *s) {
    double r, q, den, p, etemp, xm, tol1, tol2;
    switch (s->lpc) {
    case 0:
        if (!(nrm2(s->ld, s->n) > 0.0)) { s->lt = 0.0; s->lf = s->fx; break; }
        s->ax = 0.0; s->fa = s->fx; s->bx = 1.0;
        PW_LEVAL(s->bx, s->fb);
        if (s->fb > s->fa) {
            double t = s->ax; s->ax = s->bx; s->bx = t;
            t = s->fa; s->fa = s->fb; s->fb = t;
        }
        s->cx = s->bx + PW_GOLD * (s->bx - s->ax);
        PW_LEVAL(s->cx, s->fc);
        for (s->nbr = 0; s->fb > s->fc && s->nbr < 64; ++s->nbr) {
            r = (s->bx - s->ax) * (s->fb - s->fc);
            q = (s->bx - s->cx) * (s->fb - s->fa);
            den = q - r;
            if (fabs(den) < 1e-20) den = den < 0.0 ? -1e-20 : 1e-20;
            s->u = s->bx - ((s->bx - s->cx) * q - (s->bx - s->ax) * r) / (2.0 * den);
            s->ulim = s->bx + PW_GLIMIT * (s->cx - s->bx);
            if (!isfinite(s->u)) s->u = s->cx + PW_GOLD * (s->cx - s->bx);
            if ((s->bx - s->u) * (s->u - s->cx) > 0.0) {
                PW_LEVAL(s->u, s->fu);
                if (s->fu < s->fc) { s->ax = s->bx; s->bx = s->u; s->fa = s->fb; s->fb = s->fu; break; }
                if (s->fu > s->fb) { s->cx = s->u; s->fc = s->fu; break; }
                s->u = s->cx + PW_GOLD * (s->cx - s->bx);
                PW_LEVAL(s->u, s->fu);
            } else if ((s->cx - s->u) * (s->u - s->ulim) > 0.0) {
                PW_LEVAL(s->u, s->fu);
                if (s->fu < s->fc) {
                    s->bx = s->cx; s->cx = s->u; s->u = s->cx + PW_GOLD * (s->cx - s->bx);
                    s->fb = s->fc; s->fc = s->fu;
                    PW_LEVAL(s->u, s->fu);
                }
            } else if ((s->u - s->ulim) * (s->ulim - s->cx) >= 0.0) {
                s->u = s->ulim;
                PW_LEVAL(s->u, s->fu);
            } else {
                s->u = s->cx + PW_GOLD * (s->cx - s->bx);
                PW_LEVAL(s->u, s->fu);
            }
            s->ax = s->bx; s->bx = s->cx; s->cx = s->u;
            s->fa = s->fb; s->fb = s->fc; s->fc = s->fu;
        }
        /* Brent on the bracket (ax, bx, cx) with f(bx) = fb minimal so far */
        s->ba = fmin(s->ax, s->cx); s->bb = fmax(s->ax, s->cx);
        s->bxx = s->bw = s->bv = s->bx;
        s->bfx = s->bfw = s->bfv = s->fb;
        s->be = 0.0; s->bd = 0.0;
        for (s->it = 0; s->it < 200; ++s->it) {
            xm = 0.5 * (s->ba + s->bb);
            tol1 = s->o.line_tol * fabs(s->bxx) + s->zeps;
            tol2 = 2.0 * tol1;
            if (fabs(s->bxx - xm) <= tol2 - 0.5 * (s->bb - s->ba)) break;
            if (fabs(s->be) > tol1) {
                r = (s->bxx - s->bw) * (s->bfx - s->bfv);
                q = (s->bxx - s->bv) * (s->bfx - s->bfw);
                p = (s->bxx - s->bv) * q - (s->bxx - s->bw) * r;
                q = 2.0 * (q - r);
                if (q > 0.0) p = -p;
                q = fabs(q);
                etemp = s->be;
                s->be = s->bd;
                if (fabs(p) >= fabs(0.5 * q * etemp) || p <= q * (s->ba - s->bxx) || p >= q * (s->bb - s->bxx)) {
                    s->be = (s->bxx >= xm) ? s->ba - s->bxx : s->bb - s->bxx;
                    s->bd = PW_CGOLD * s->be;
                } else {
                    s->bd = p / q;
                    s->u = s->bxx + s->bd;
                    if (s->u - s->ba < tol2 || s->bb - s->u < tol2) s->bd = (xm - s->bxx >= 0.0) ? tol1 : -tol1;
                }
            } else {
                s->be = (s->bxx >= xm) ? s->ba - s->bxx : s->bb - s->bxx;
                s->bd = PW_CGOLD * s->be;
            }
            s->u = (fabs(s->bd) >= tol1) ? s->bxx + s->bd : s->bxx + (s->bd >= 0.0 ? tol1 : -tol1);
            PW_LEVAL(s->u, s->fu);
            if (s->fu <= s->bfx) {
                if (s->u >= s->bxx) s->ba = s->bxx; else s->bb = s->bxx;
                s->bv = s->bw; s->bfv = s->bfw;
                s->bw = s->bxx; s->bfw = s->bfx;
                s->bxx = s->u; s->bfx = s->fu;
            } else {
                if (s->u < s->bxx) s->ba = s->u; else s->bb = s->u;
                if (s->fu <= s->bfw || s->bw == s->bxx) {
                    s->bv = s->bw; s->bfv = s->bfw;
                    s->bw = s->u; s->bfw = s->fu;
                } else if (s->fu <= s->bfv || s->bv == s->bxx || s->bv == s->bw) {
                    s->bv = s->u; s->bfv = s->fu;
                }
            }
        }
        s->lt = s->bxx; s->lf = s->bfx;
    }
    s->lpc = -1;
    return 0;
}

#define PW_REQ()                                                                    \
    do {                                                                            \
        if (s->evals >= s->o.max_evals) { pw_fail(s, HYQ_OK, "done: max_evals reached"); goto pw_done; } \
        if (!all_finite(s->pt, s->n)) { pw_fail(s, HYQ_OK, "done: requested point not finite (Trap #48)"); goto pw_done; } \
        s->pc = __LINE__; return HYQ_NEED_DATA;                                     \
        case __LINE__:;                                                             \
    } while (0)

/* minimize along ld from x; moves x / fx to the line minimum */
#define PW_LINE()                                                                   \
    do {                                                                            \
        s->lpc = 0;                                                                 \
        while (pw_line(s)) PW_REQ();                                                \
        s->moved = s->lt != 0.0 && s->lf < s->fx;                                   \
        if (s->moved) {                                                             \
            size_t jj_;                                                             \
            for (jj_ = 0; jj_ < s->n; ++jj_) s->x[jj_] += s->lt * s->ld[jj_];       \
            s->fx = s->lf;                                                          \
        }                                                                           \
    } while (0)

static int pw_run(pw_t *s) {
    const size_t n = s->n;
    size_t j;
    switch (s->pc) {
    case 0:
        memcpy(s->pt, s->x, n * sizeof(double));
        PW_REQ();
        s->fx = s->fval;
        for (;;) {
            memcpy(s->xs, s->x, n * sizeof(double));
            s->fs = s->fx;
            s->big = 0.0;
            s->ibig = 0;
            for (s->i = 0; s->i < n; ++s->i) {
                s->fbefore = s->fx;
                memcpy(s->ld, s->U + s->i * n, n * sizeof(double));
                PW_LINE();
                if (s->fbefore - s->fx > s->big) { s->big = s->fbefore - s->fx; s->ibig = s->i; }
            }
            if (2.0 * (s->fs - s->fx) <= s->o.ftol * (fabs(s->fs) + fabs(s->fx)) + 1e-300) {
                pw_fail(s, HYQ_OK, "done: sweep decrease <= ftol");
                goto pw_done;
            }
            {
                double dx = 0.0, xm = 0.0;
                for (j = 0; j < n; ++j) { dx = fmax(dx, fabs(s->x[j] - s->xs[j])); xm = fmax(xm, fabs(s->x[j])); }
                if (dx <= s->o.xtol * (1.0 + xm)) {
                    pw_fail(s, HYQ_OK, "done: sweep displacement <= xtol");
                    goto pw_done;
                }
            }
            for (j = 0; j < n; ++j) { s->pt[j] = 2.0 * s->x[j] - s->xs[j]; s->nd[j] = s->x[j] - s->xs[j]; }
            if (!all_finite(s->pt, n)) continue;
            PW_REQ();
            s->fext = s->fval;
            if (s->fext < s->fs) {
                const double a1 = s->fs - s->fx - s->big, a2 = s->fs - s->fext;
                const double t = 2.0 * (s->fs - 2.0 * s->fx + s->fext) * a1 * a1 - s->big * a2 * a2;
                if (t < 0.0) {
                    memcpy(s->ld, s->nd, n * sizeof(double));
                    PW_LINE();
                    /* replace the direction of largest decrease only when the line search moved x: a flat
                       Brent tie-break returns a tiny lt without moving, and lt * nd would degenerate the set */
                    if (s->moved) for (j = 0; j < n; ++j) s->nd[j] *= s->lt;
                    if (s->moved && nrm2(s->nd, n) > 0.0) {
                        if (s->ibig != n - 1) /* memcpy with dst == src is UB (C99 7.21.2.1) */
                            memcpy(s->U + s->ibig * n, s->U + (n - 1) * n, n * sizeof(double));
                        memcpy(s->U + (n - 1) * n, s->nd, n * sizeof(double));
                    }
                }
            }
        }
    }
pw_done:
    s->pc = -1;
    return HYQ_DONE;
}

static int pw_ask(void *self, size_t *npoints, const double **points) {
    pw_t *s = (pw_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!npoints || !points) return pw_fail(s, HYQ_E_ARG, "ask: NULL out pointer");
    if (s->state == ST_ASKED) return pw_fail(s, HYQ_E_ARG, "ask: previous batch not told yet (double ask)");
    if (s->state != ST_DONE) {
        const int rc = (s->pc == -1) ? HYQ_DONE : pw_run(s);
        if (rc == HYQ_NEED_DATA) {
            s->state = ST_ASKED;
            *npoints = 1; *points = s->pt;
            return HYQ_NEED_DATA;
        }
        s->state = ST_DONE;
    }
    *npoints = 0; *points = NULL;
    return HYQ_DONE;
}

static int pw_tell(void *self, const double *values, const double *variances) {
    pw_t *s = (pw_t *)self;
    if (!s) return HYQ_E_ARG;
    if (s->state == ST_DONE) return pw_fail(s, HYQ_E_ARG, "tell: optimizer is done");
    if (s->state != ST_ASKED) return pw_fail(s, HYQ_E_ARG, "tell: no outstanding ask (tell before ask or double tell)");
    if (!values) return pw_fail(s, HYQ_E_ARG, "tell: NULL values");
    if (!isfinite(values[0])) return pw_fail(s, HYQ_E_NUMERIC, "tell: non-finite value (state unchanged)");
    if (!var_ok(variances, 1)) return pw_fail(s, HYQ_E_NUMERIC, "tell: invalid variance (state unchanged)");
    s->fval = values[0];
    if (!s->has_best || values[0] < s->best_f) {
        memcpy(s->best_x, s->pt, s->n * sizeof(double));
        s->best_f = values[0];
        s->has_best = 1;
    }
    s->evals += 1;
    s->state = ST_READY;
    return HYQ_OK;
}

static int pw_best(void *self, double *x_out, double *value_out) {
    pw_t *s = (pw_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!x_out || !value_out) return pw_fail(s, HYQ_E_ARG, "best: NULL out pointer");
    if (!s->has_best) return pw_fail(s, HYQ_E_ARG, "best: no tell yet");
    memcpy(x_out, s->best_x, s->n * sizeof(double));
    *value_out = s->best_f;
    return HYQ_OK;
}

static const char *pw_error(void *self) { return self ? ((pw_t *)self)->err : "null optimizer"; }

static void pw_destroy(void *self) {
    pw_t *s = (pw_t *)self;
    if (!s) return;
    free(s->x); free(s->U); free(s->xs); free(s->ld); free(s->pt); free(s->nd); free(s->best_x);
    free(s);
}

void hyq_powell_options_init(hyq_powell_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 10000;
    o->ftol = 1e-12;
    o->xtol = 1e-12;
    o->line_tol = 1e-8;
    o->initial_step = 1.0;
}

hyq_opt *hyq_powell_new(size_t nparams, const double *x0, const hyq_powell_options *opts) {
    hyq_powell_options o;
    pw_t *s;
    const size_t n = nparams;
    size_t j;
    OPTS_OR_DEFAULT(hyq_powell_options, hyq_powell_options_init, opts, o);
    if (!x0 || n == 0 || !all_finite(x0, n) || n > 65536) return NULL;
    if (o.max_evals == 0 || !isfinite(o.ftol) || o.ftol < 0.0 || !isfinite(o.xtol) || o.xtol < 0.0) return NULL;
    if (!isfinite(o.line_tol) || !(o.line_tol > 0.0 && o.line_tol < 1.0)) return NULL;
    if (!isfinite(o.initial_step) || !(o.initial_step > 0.0)) return NULL;
    s = (pw_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->x = (double *)xcalloc(n, sizeof(double)); s->U = (double *)xcalloc2(n, n, sizeof(double));
    s->xs = (double *)xcalloc(n, sizeof(double)); s->ld = (double *)xcalloc(n, sizeof(double));
    s->pt = (double *)xcalloc(n, sizeof(double)); s->nd = (double *)xcalloc(n, sizeof(double));
    s->best_x = (double *)xcalloc(n, sizeof(double));
    if (!s->x || !s->U || !s->xs || !s->ld || !s->pt || !s->nd || !s->best_x) { pw_destroy(s); return NULL; }
    memcpy(s->x, x0, n * sizeof(double));
    for (j = 0; j < n; ++j) s->U[j * n + j] = o.initial_step;
    s->o = o; s->n = n; s->state = ST_READY;
    s->zeps = 1e-2 * o.line_tol; /* absolute Brent floor in t units (NR ZEPS) */
    snprintf(s->err, sizeof(s->err), "ok");
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = pw_ask; s->base.tell = pw_tell; s->base.best = pw_best;
    s->base.error = pw_error; s->base.destroy = pw_destroy;
    return &s->base;
}

/* ================================================================== Gao-Han Nelder-Mead */
typedef struct {
    hyq_opt                 base; /* MUST stay first */
    hyq_nelder_mead_options o;
    size_t                  n, evals, npts, restarts_left;
    int                     state, pc, has_best;
    double                  ra, rb, rg, rd; /* reflection, expansion, contraction, shrink */
    double                 *X, *F, *xc, *xr, *xe, *pts, *edge, *tmp;
    double                  fr, fe, fk;
    double                 *best_x, best_f;
    const double           *vals; /* the told batch, valid inside nm_run only */
    char                    err[192];
} nm_t;

static int nm_fail(nm_t *s, int code, const char *msg) { snprintf(s->err, sizeof(s->err), "%s", msg); return code; }

static void nm_sort(nm_t *s) { /* insertion sort of the n + 1 vertices by F (stable) */
    const size_t n = s->n;
    size_t i, j;
    for (i = 1; i <= n; ++i) {
        const double fi = s->F[i];
        memcpy(s->tmp, s->X + i * n, n * sizeof(double));
        for (j = i; j > 0 && s->F[j - 1] > fi; --j) {
            s->F[j] = s->F[j - 1];
            memcpy(s->X + j * n, s->X + (j - 1) * n, n * sizeof(double));
        }
        s->F[j] = fi;
        memcpy(s->X + j * n, s->tmp, n * sizeof(double));
    }
}

#define NM_REQ(NP)                                                                  \
    do {                                                                            \
        if (s->evals + (NP) > s->o.max_evals) { nm_fail(s, HYQ_OK, "done: max_evals reached"); goto nm_done; } \
        if (!all_finite(s->pts, (size_t)(NP) * n)) { nm_fail(s, HYQ_OK, "done: requested vertex not finite (Trap #48)"); goto nm_done; } \
        s->npts = (NP); s->pc = __LINE__; return HYQ_NEED_DATA;                     \
        case __LINE__:;                                                             \
    } while (0)

static int nm_run(nm_t *s) {
    const size_t n = s->n;
    size_t i, j;
    switch (s->pc) {
    case 0:
        memcpy(s->tmp, s->X, n * sizeof(double)); /* X row 0 holds x0 at creation */
        for (i = 0; i <= n; ++i) {
            memcpy(s->pts + i * n, s->tmp, n * sizeof(double));
            if (i > 0) s->pts[i * n + (i - 1)] += s->edge[i - 1];
        }
        NM_REQ(n + 1);
        memcpy(s->X, s->pts, (n + 1) * n * sizeof(double));
        for (i = 0; i <= n; ++i) s->F[i] = s->vals[i];
        for (;;) {
            nm_sort(s);
            {
                double df = 0.0, dx = 0.0;
                for (i = 1; i <= n; ++i) {
                    df = fmax(df, fabs(s->F[i] - s->F[0]));
                    for (j = 0; j < n; ++j) dx = fmax(dx, fabs(s->X[i * n + j] - s->X[j]));
                }
                if (df <= s->o.ftol && dx <= s->o.xtol) {
                    if (s->restarts_left == 0) { nm_fail(s, HYQ_OK, "done: simplex converged (ftol and xtol)"); goto nm_done; }
                    s->restarts_left -= 1;
                    for (i = 0; i < n; ++i) {   /* fresh simplex around the best vertex: n new points */
                        memcpy(s->pts + i * n, s->X, n * sizeof(double));
                        s->pts[i * n + i] += s->edge[i];
                    }
                    NM_REQ(n);
                    memcpy(s->X + n, s->pts, n * n * sizeof(double));
                    for (i = 0; i < n; ++i) s->F[i + 1] = s->vals[i];
                    continue;
                }
            }
            for (j = 0; j < n; ++j) {
                double c = 0.0;
                for (i = 0; i < n; ++i) c += s->X[i * n + j];
                if (!isfinite(c)) for (c = 0.0, i = 0; i < n; ++i) c += s->X[i * n + j] / (double)n; /* sum overflowed */
                else c /= (double)n;
                s->xc[j] = c;
                s->xr[j] = s->xc[j] + s->ra * (s->xc[j] - s->X[n * n + j]);
            }
            memcpy(s->pts, s->xr, n * sizeof(double));
            if (!all_finite(s->pts, n)) { nm_fail(s, HYQ_OK, "done: reflected vertex overflows"); goto nm_done; }
            NM_REQ(1);
            s->fr = s->vals[0];
            if (s->fr < s->F[0]) {
                for (j = 0; j < n; ++j) s->xe[j] = s->xc[j] + s->rb * (s->xr[j] - s->xc[j]);
                memcpy(s->pts, s->xe, n * sizeof(double));
                if (all_finite(s->pts, n)) {
                    NM_REQ(1);
                    s->fe = s->vals[0];
                } else {
                    s->fe = INFINITY;
                }
                if (s->fe < s->fr) { memcpy(s->X + n * n, s->xe, n * sizeof(double)); s->F[n] = s->fe; }
                else { memcpy(s->X + n * n, s->xr, n * sizeof(double)); s->F[n] = s->fr; }
                continue;
            }
            if (s->fr < s->F[n - 1]) { memcpy(s->X + n * n, s->xr, n * sizeof(double)); s->F[n] = s->fr; continue; }
            if (s->fr < s->F[n]) { /* outside contraction */
                for (j = 0; j < n; ++j) s->pts[j] = (1.0 - s->rg) * s->xc[j] + s->rg * s->xr[j]; /* convex: no overflow */
                NM_REQ(1);
                s->fk = s->vals[0];
                if (s->fk <= s->fr) { memcpy(s->X + n * n, s->pts, n * sizeof(double)); s->F[n] = s->fk; continue; }
            } else {               /* inside contraction */
                for (j = 0; j < n; ++j) s->pts[j] = (1.0 - s->rg) * s->xc[j] + s->rg * s->X[n * n + j];
                NM_REQ(1);
                s->fk = s->vals[0];
                if (s->fk < s->F[n]) { memcpy(s->X + n * n, s->pts, n * sizeof(double)); s->F[n] = s->fk; continue; }
            }
            /* shrink toward the best vertex: one batch of n points */
            for (i = 1; i <= n; ++i)
                for (j = 0; j < n; ++j) s->pts[(i - 1) * n + j] = (1.0 - s->rd) * s->X[j] + s->rd * s->X[i * n + j];
            NM_REQ(n);
            memcpy(s->X + n, s->pts, n * n * sizeof(double));
            for (i = 0; i < n; ++i) s->F[i + 1] = s->vals[i];
        }
    }
nm_done:
    s->pc = -1;
    return HYQ_DONE;
}

static int nm_ask(void *self, size_t *npoints, const double **points) {
    nm_t *s = (nm_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!npoints || !points) return nm_fail(s, HYQ_E_ARG, "ask: NULL out pointer");
    if (s->state == ST_ASKED) return nm_fail(s, HYQ_E_ARG, "ask: previous batch not told yet (double ask)");
    if (s->state != ST_DONE) {
        const int rc = (s->pc == -1) ? HYQ_DONE : nm_run(s);
        s->vals = NULL;
        if (rc == HYQ_NEED_DATA) {
            s->state = ST_ASKED;
            *npoints = s->npts; *points = s->pts;
            return HYQ_NEED_DATA;
        }
        s->state = ST_DONE;
    }
    *npoints = 0; *points = NULL;
    return HYQ_DONE;
}

static int nm_tell(void *self, const double *values, const double *variances) {
    nm_t *s = (nm_t *)self;
    size_t i;
    if (!s) return HYQ_E_ARG;
    if (s->state == ST_DONE) return nm_fail(s, HYQ_E_ARG, "tell: optimizer is done");
    if (s->state != ST_ASKED) return nm_fail(s, HYQ_E_ARG, "tell: no outstanding ask (tell before ask or double tell)");
    if (!values) return nm_fail(s, HYQ_E_ARG, "tell: NULL values");
    if (!all_finite(values, s->npts)) return nm_fail(s, HYQ_E_NUMERIC, "tell: non-finite value (state unchanged)");
    if (!var_ok(variances, s->npts)) return nm_fail(s, HYQ_E_NUMERIC, "tell: invalid variance (state unchanged)");
    memcpy(s->tmp + s->n, values, s->npts * sizeof(double)); /* stash: tmp has n + (n + 1) slots */
    for (i = 0; i < s->npts; ++i) {
        if (!s->has_best || values[i] < s->best_f) {
            memcpy(s->best_x, s->pts + i * s->n, s->n * sizeof(double));
            s->best_f = values[i];
            s->has_best = 1;
        }
    }
    s->vals = s->tmp + s->n;
    s->evals += s->npts;
    s->state = ST_READY;
    return HYQ_OK;
}

static int nm_best(void *self, double *x_out, double *value_out) {
    nm_t *s = (nm_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!x_out || !value_out) return nm_fail(s, HYQ_E_ARG, "best: NULL out pointer");
    if (!s->has_best) return nm_fail(s, HYQ_E_ARG, "best: no tell yet");
    memcpy(x_out, s->best_x, s->n * sizeof(double));
    *value_out = s->best_f;
    return HYQ_OK;
}

static const char *nm_error(void *self) { return self ? ((nm_t *)self)->err : "null optimizer"; }

static void nm_destroy(void *self) {
    nm_t *s = (nm_t *)self;
    if (!s) return;
    free(s->X); free(s->F); free(s->xc); free(s->xr); free(s->xe); free(s->pts); free(s->edge); free(s->tmp);
    free(s->best_x);
    free(s);
}

void hyq_nelder_mead_options_init(hyq_nelder_mead_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 10000;
    o->ftol = 1e-12;
    o->xtol = 1e-10;
    o->initial_step = 0.0;
    o->restarts = 0;
}

hyq_opt *hyq_nelder_mead_new(size_t nparams, const double *x0, const hyq_nelder_mead_options *opts) {
    hyq_nelder_mead_options o;
    nm_t *s;
    const size_t n = nparams;
    size_t j;
    OPTS_OR_DEFAULT(hyq_nelder_mead_options, hyq_nelder_mead_options_init, opts, o);
    if (!x0 || n == 0 || !all_finite(x0, n) || n > 65536) return NULL;
    if (o.max_evals == 0 || !isfinite(o.ftol) || o.ftol < 0.0 || !isfinite(o.xtol) || o.xtol < 0.0) return NULL;
    if (!isfinite(o.initial_step) || o.initial_step < 0.0) return NULL;
    s = (nm_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->X = (double *)xcalloc2(n + 1, n, sizeof(double)); s->F = (double *)xcalloc(n + 1, sizeof(double));
    s->xc = (double *)xcalloc(n, sizeof(double)); s->xr = (double *)xcalloc(n, sizeof(double));
    s->xe = (double *)xcalloc(n, sizeof(double)); s->pts = (double *)xcalloc2(n + 1, n, sizeof(double));
    s->edge = (double *)xcalloc(n, sizeof(double)); s->tmp = (double *)xcalloc(2 * n + 1, sizeof(double));
    s->best_x = (double *)xcalloc(n, sizeof(double));
    if (!s->X || !s->F || !s->xc || !s->xr || !s->xe || !s->pts || !s->edge || !s->tmp || !s->best_x) {
        nm_destroy(s);
        return NULL;
    }
    memcpy(s->X, x0, n * sizeof(double));
    for (j = 0; j < n; ++j) {
        s->edge[j] = o.initial_step > 0.0 ? o.initial_step : (x0[j] != 0.0 ? 0.05 * x0[j] : 0.00025);
        /* default step: a tiny or subnormal x0_j (0.05 x0_j lost to rounding) takes the zero-coordinate step */
        if (o.initial_step == 0.0 && fabs(x0[j]) < 1.0 && x0[j] + s->edge[j] == x0[j]) s->edge[j] = 0.00025;
        if (!isfinite(x0[j] + s->edge[j]) || x0[j] + s->edge[j] == x0[j]) { nm_destroy(s); return NULL; }
    }
    if (n == 1) { s->ra = 1.0; s->rb = 2.0; s->rg = 0.5; s->rd = 0.5; }
    else {
        const double dn = (double)n;
        s->ra = 1.0; s->rb = 1.0 + 2.0 / dn; s->rg = 0.75 - 1.0 / (2.0 * dn); s->rd = 1.0 - 1.0 / dn;
    }
    s->o = o; s->n = n; s->restarts_left = o.restarts; s->state = ST_READY;
    snprintf(s->err, sizeof(s->err), "ok");
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = nm_ask; s->base.tell = nm_tell; s->base.best = nm_best;
    s->base.error = nm_error; s->base.destroy = nm_destroy;
    return &s->base;
}
