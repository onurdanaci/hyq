/* alg/src/qnspsa_rotosolve.c - r025b: (generalized) Rotosolve as a hyq_opt and quantum-natural SPSA as a hyq_alg.
   Pure C99; no mutable global state. */
#include "hyq/grad.h"
#include "grad_internal.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================== Rotosolve */
typedef struct {
    hyq_opt base;
    hyq_owned_circuit *c;
    int32_t P;
    size_t nused, idx;
    int32_t *order, *R;      /* used parameters in index order; R [P] */
    double *b;               /* base scale [P] */
    double *x, *pts, *bx;
    double E0, bf, sweep_E;
    int E0_known, have_best, ever_noisy, failed_rc; /* M2: sticky noise flag and sticky fatal error */
    size_t npts, evals, max_evals, sweeps, max_sweeps;
    double ftol, dead_tol;
    int awaiting, done, reuse;
    char err[160];
} rs_t;

static void rs_done(rs_t *s, const char *why) {
    s->done = 1;
    snprintf(s->err, sizeof(s->err), "done: %s (sweeps %lu, evals %lu)", why, (unsigned long)s->sweeps, (unsigned long)s->evals);
}

static int rs_ask(void *self, size_t *npoints, const double **points) {
    rs_t *s = (rs_t *)self;
    size_t P, n = 0, N;
    int32_t p, R, k, k0;
    if (!s || !npoints || !points) return HYQ_E_ARG; /* N2 */
    P = (size_t)s->P;
    if (s->failed_rc) return s->failed_rc; /* M2: a fatal HYQ_E_NUMERIC stays an error, never turns into HYQ_DONE */
    *npoints = 0; *points = NULL;
    if (s->awaiting) return HYQ_E_ARG;
    if (s->done) return HYQ_DONE;
    p = s->order[s->idx]; R = s->R[p];
    N = (R == 1) ? 3 : (size_t)(2 * R + 1);
    s->reuse = s->E0_known;
    if (s->evals + (N - (size_t)s->reuse) > s->max_evals) { rs_done(s, "max_evals"); return HYQ_DONE; }
    if (R == 1) {
        const double d = 0.5 * HYQ__GR_PI / s->b[p];
        if (!s->reuse) { memcpy(s->pts, s->x, P * sizeof(double)); n = 1; }
        memcpy(s->pts + n * P, s->x, P * sizeof(double)); s->pts[n * P + (size_t)p] += d; ++n;
        memcpy(s->pts + n * P, s->x, P * sizeof(double)); s->pts[n * P + (size_t)p] -= d; ++n;
    } else {
        k0 = s->reuse ? 1 : 0;
        for (k = k0; k <= 2 * R; ++k, ++n) {
            memcpy(s->pts + n * P, s->x, P * sizeof(double));
            s->pts[n * P + (size_t)p] += 2.0 * HYQ__GR_PI * (double)k / ((double)N * s->b[p]);
        }
    }
    for (k = 0; (size_t)k < n; ++k)
        if (!isfinite(s->pts[(size_t)k * P + (size_t)p]) || !hyq__ex_angles_finite(hyq_owned_circuit_get(s->c), s->pts + (size_t)k * P)) {
            rs_done(s, "non-finite point or bound angle (Trap #48)"); s->failed_rc = HYQ_E_NUMERIC; return HYQ_E_NUMERIC;
        }
    s->npts = n; s->awaiting = 1;
    *npoints = n; *points = s->pts;
    return HYQ_NEED_DATA;
}

/* degree-R reconstruction f(d) = c0 + sum_j (ca_j cos jd + cb_j sin jd) */
static double rs_f(int32_t R, double c0, const double *ca, const double *cb, double d) {
    double f = c0;
    int32_t j;
    for (j = 1; j <= R; ++j) f += ca[j] * cos(j * d) + cb[j] * sin(j * d);
    return f;
}
static double rs_df(int32_t R, const double *ca, const double *cb, double d, double *d2) {
    double f1 = 0.0, f2 = 0.0;
    int32_t j;
    for (j = 1; j <= R; ++j) {
        const double c = cos(j * d), sn = sin(j * d);
        f1 += j * (-ca[j] * sn + cb[j] * c);
        f2 += -(double)j * j * (ca[j] * c + cb[j] * sn);
    }
    *d2 = f2;
    return f1;
}

/* f' goes from - to + across [lo, hi] (a tie at one end counts, RA1-N1) */
#define RS_BRACKET(gl, gh) ((gl) <= 0.0 && (gh) >= 0.0 && ((gl) < 0.0 || (gh) > 0.0))
/* safeguarded Newton / bisection on f' in a - to + bracket [lo, hi]; keeps the lower of the result and *bestf (B2) */
static void rs_polish(int32_t R, double c0, const double *ca, const double *cb, double lo, double hi, double *bestd, double *bestf) {
    double d = 0.5 * (lo + hi), d2, fd;
    int it;
    for (it = 0; it < 200; ++it) {
        const double g1 = rs_df(R, ca, cb, d, &d2);
        double dn;
        if (g1 < 0.0) lo = d;
        else if (g1 > 0.0) hi = d;
        else if (d2 > 0.0) break; /* exact stationary minimum */
        else lo = d;              /* exact zero that is not a minimum: keep bisecting */
        dn = (d2 > 0.0) ? d - g1 / d2 : 0.5 * (lo + hi);
        if (!(dn > lo && dn < hi)) dn = 0.5 * (lo + hi);
        if (fabs(dn - d) <= 1e-15 * (1.0 + fabs(d)) || !(hi > lo)) { d = dn; break; }
        d = dn;
    }
    fd = rs_f(R, c0, ca, cb, d);
    if (fd < *bestf) { *bestf = fd; *bestd = d; }
}

static void rs_note_best(rs_t *s, const double *x, double f) {
    if (!s->have_best || f < s->bf) { memcpy(s->bx, x, (size_t)s->P * sizeof(double)); s->bf = f; s->have_best = 1; }
}

static int rs_tell(void *self, const double *values, const double *variances) {
    rs_t *s = (rs_t *)self;
    size_t P, i;
    int32_t p, R;
    double delta = 0.0, Enew, E0;
    int noisy = 0;
    if (!s || !s->awaiting) return HYQ_E_ARG; /* N2 */
    P = (size_t)s->P; p = s->order[s->idx]; R = s->R[p];
    if (!values) return HYQ_E_ARG;
    for (i = 0; i < s->npts; ++i) {
        if (!isfinite(values[i])) return HYQ_E_NUMERIC;
        if (variances) { if (!(isfinite(variances[i]) && variances[i] >= 0.0)) return HYQ_E_NUMERIC; if (variances[i] > 0.0) noisy = 1; }
    }
    s->awaiting = 0;
    s->evals += s->npts;
    for (i = 0; i < s->npts; ++i) rs_note_best(s, s->pts + i * P, values[i]);
    E0 = s->reuse ? s->E0 : values[0];
    if (s->idx == 0) s->sweep_E = E0;
    if (R == 1) {
        const double Ep = values[s->reuse ? 0 : 1], Em = values[s->reuse ? 1 : 2];
        const double a = 0.5 * (Ep + Em), al = E0 - a, be = 0.5 * (Ep - Em), amp = hypot(al, be);
        if (!(amp > s->dead_tol * (1.0 + fabs(E0)))) { delta = 0.0; Enew = E0; } /* Trap #52e: dead parameter */
        else { delta = atan2(-be, -al); Enew = a - amp; }
    } else {
        double ca[HYQ_GRAD_MAX_DEGREE + 1], cb[HYQ_GRAD_MAX_DEGREE + 1], fv[2 * HYQ_GRAD_MAX_DEGREE + 1];
        const int32_t N = 2 * R + 1;
        double c0 = 0.0, amp = 0.0, f0;
        int32_t j, k;
        fv[0] = E0;
        for (k = 1; k < N; ++k) fv[k] = values[s->reuse ? (size_t)(k - 1) : (size_t)k];
        for (k = 0; k < N; ++k) c0 += fv[k];
        c0 /= (double)N;
        for (j = 1; j <= R; ++j) {
            double sa = 0.0, sb = 0.0;
            for (k = 0; k < N; ++k) {
                const double t = 2.0 * HYQ__GR_PI * (double)((j * k) % N) / (double)N;
                sa += fv[k] * cos(t); sb += fv[k] * sin(t);
            }
            ca[j] = 2.0 * sa / (double)N; cb[j] = 2.0 * sb / (double)N;
            if (hypot(ca[j], cb[j]) > amp) amp = hypot(ca[j], cb[j]);
        }
        f0 = rs_f(R, c0, ca, cb, 0.0);
        if (!(amp > s->dead_tol * (1.0 + fabs(E0)))) { delta = 0.0; Enew = E0; }
        else { /* B2: global minimum of the degree-R trig polynomial. f' is scanned on G = 64 R cells (a degree-R
                  polynomial has at most 2R critical points); every cell where f' goes - to + is polished by a
                  safeguarded Newton / bisection on f', and the lowest of all polished minima and grid points wins */
            const int32_t G = 64 * R;
            const double h = 2.0 * HYQ__GR_PI / (double)G;
            double bestd = 0.0, bestf = f0, ga, gb, d2a, d2b;
            int32_t g;
            ga = rs_df(R, ca, cb, -HYQ__GR_PI, &d2a);
            for (g = 0; g < G; ++g) {
                const double a = -HYQ__GR_PI + h * (double)g, b = (g + 1 == G) ? HYQ__GR_PI : a + h, fa = rs_f(R, c0, ca, cb, a);
                if (fa < bestf) { bestf = fa; bestd = a; }
                gb = rs_df(R, ca, cb, b, &d2b);
                if (RS_BRACKET(ga, gb)) rs_polish(R, c0, ca, cb, a, b, &bestd, &bestf);
                else if ((d2a < 0.0 && d2b > 0.0) || (d2a > 0.0 && d2b < 0.0)) {
                    /* RA1-N1: f' keeps its sign at both ends but has an interior extremum (f'' changes sign): split there
                       so a double well narrower than one cell is still bracketed */
                    double lo = a, hi = b, m = 0.5 * (a + b), gm, d2m;
                    const int up = d2a < 0.0;
                    int it;
                    for (it = 0; it < 80 && hi > lo; ++it) {
                        m = 0.5 * (lo + hi);
                        (void)rs_df(R, ca, cb, m, &d2m);
                        if ((d2m < 0.0) == up) lo = m; else hi = m;
                    }
                    gm = rs_df(R, ca, cb, m, &d2m);
                    if (RS_BRACKET(ga, gm)) rs_polish(R, c0, ca, cb, a, m, &bestd, &bestf);
                    if (RS_BRACKET(gm, gb)) rs_polish(R, c0, ca, cb, m, b, &bestd, &bestf);
                }
                ga = gb; d2a = d2b;
            }
            if (bestf < f0) { delta = bestd; Enew = bestf; }
            else { delta = 0.0; Enew = E0; }
            while (delta >= HYQ__GR_PI) delta -= 2.0 * HYQ__GR_PI;
            while (delta < -HYQ__GR_PI) delta += 2.0 * HYQ__GR_PI;
        }
    }
    {   /* M2: validate before storing (x - (-Inf) used to leave NaN behind) */
        const double xn = s->x[p] + delta / s->b[p];
        if (!isfinite(xn)) { rs_done(s, "non-finite iterate (Trap #48)"); s->failed_rc = HYQ_E_NUMERIC; return HYQ_E_NUMERIC; }
        s->x[p] = xn;
    }
    s->ever_noisy |= noisy;
    noisy = s->ever_noisy; /* M2: one zero-sample-variance shot batch must not re-enable E0 reuse or the ftol stop */
    s->E0 = Enew;
    s->E0_known = !noisy; /* Trap #52d: a noisy reconstruction never stands in for a fresh E0 */
    if (!noisy) rs_note_best(s, s->x, Enew);
    if (++s->idx == s->nused) {
        s->idx = 0; s->sweeps++;
        if (!noisy && s->sweep_E - Enew <= s->ftol * (1.0 + fabs(Enew))) { rs_done(s, "sweep decrease <= ftol"); return HYQ_OK; }
        if (s->sweeps >= s->max_sweeps) { rs_done(s, "max_sweeps"); return HYQ_OK; }
    }
    return HYQ_OK;
}

static int rs_best(void *self, double *x, double *f) {
    rs_t *s = (rs_t *)self;
    if (!s || !x || !f) return HYQ_E_ARG;
    if (s->have_best) { memcpy(x, s->bx, (size_t)s->P * sizeof(double)); *f = s->bf; }
    else { memcpy(x, s->x, (size_t)s->P * sizeof(double)); *f = NAN; }
    return HYQ_OK;
}

static const char *rs_error(void *self) {
    const rs_t *s = (const rs_t *)self;
    return !s ? "hyq_rotosolve: null optimizer" : s->err[0] ? s->err : "hyq_rotosolve: no error";
}

static void rs_destroy(void *self) {
    rs_t *s = (rs_t *)self;
    if (!s) return;
    hyq_owned_circuit_destroy(s->c);
    free(s->order); free(s->R); free(s->b); free(s->x); free(s->pts); free(s->bx);
    free(s);
}

void hyq_rotosolve_options_init(hyq_rotosolve_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 10000; o->max_sweeps = 100; o->ftol = 1e-12; o->dead_tol = 1e-12; o->max_fourier_degree = 8;
}

hyq_opt *hyq_rotosolve_opt_new(const hyq_circuit *c, const double *x0, const hyq_rotosolve_options *opts) {
    hyq_rotosolve_options o;
    hyq_owned_circuit *own = NULL;
    hyq__gr_lowered L;
    hyq_param_spectrum *sp = NULL;
    rs_t *s = NULL;
    size_t P, maxN = 0;
    int32_t p;
    memset(&L, 0, sizeof(L));
    if (opts) { if (opts->struct_size != sizeof(*opts)) return NULL; o = *opts; } else hyq_rotosolve_options_init(&o);
    if (o.max_evals < 1 || o.max_sweeps < 1 || !(isfinite(o.ftol) && o.ftol >= 0.0) || !(isfinite(o.dead_tol) && o.dead_tol >= 0.0) ||
        o.max_fourier_degree < 1 || o.max_fourier_degree > HYQ_GRAD_MAX_DEGREE) return NULL;
    if (!c || !x0 || hyq_owned_circuit_new(c, &own) < 0 || !own) return NULL;
    if (c->nparams < 1) goto fail;
    P = (size_t)c->nparams;
    for (p = 0; p < c->nparams; ++p) if (!isfinite(x0[p])) goto fail;
    if (!hyq__ex_angles_finite(hyq_owned_circuit_get(own), x0)) goto fail;
    if (hyq__gr_lower(hyq_owned_circuit_get(own), &L) < 0) goto fail;
    sp = (hyq_param_spectrum *)calloc(P, sizeof(*sp));
    s = (rs_t *)calloc(1, sizeof(rs_t));
    if (!sp || !s) goto fail;
    hyq__gr_spectrum(&L, c->nparams, o.max_fourier_degree, sp);
    s->order = (int32_t *)calloc(P, sizeof(int32_t)); s->R = (int32_t *)calloc(P, sizeof(int32_t));
    s->b = (double *)calloc(P, sizeof(double));
    if (!s->order || !s->R || !s->b) goto fail;
    for (p = 0; p < c->nparams; ++p) {
        if (sp[p].n_occurrences == 0) continue;
        if (!sp[p].is_commensurate) goto fail; /* Trap #52: no exact reconstruction exists */
        s->R[p] = sp[p].fourier_degree; s->b[p] = sp[p].base_scale; s->order[s->nused++] = p;
        if ((size_t)(2 * s->R[p] + 1) > maxN) maxN = (size_t)(2 * s->R[p] + 1);
    }
    if (s->nused == 0) goto fail;
    if (maxN < 3) maxN = 3;
    s->x = (double *)malloc(P * sizeof(double)); s->bx = (double *)malloc(P * sizeof(double));
    s->pts = (double *)hyq__gr_calloc2(maxN, P, sizeof(double)); /* M3 */
    if (!s->x || !s->bx || !s->pts) goto fail;
    memcpy(s->x, x0, P * sizeof(double));
    s->P = c->nparams; s->max_evals = o.max_evals; s->max_sweeps = o.max_sweeps; s->ftol = o.ftol; s->dead_tol = o.dead_tol;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = rs_ask; s->base.tell = rs_tell; s->base.best = rs_best; s->base.error = rs_error; s->base.destroy = rs_destroy;
    s->c = own;
    free(sp); hyq__gr_lowered_free(&L);
    return &s->base;
fail:
    rs_destroy(s);
    free(sp); hyq__gr_lowered_free(&L); hyq_owned_circuit_destroy(own);
    return NULL;
}

/* ================================================================== QN-SPSA */
enum { QS_STEP, QS_CHECK, QS_FINAL, QS_DONE, QS_FAILED };

typedef struct {
    hyq_alg base;
    int32_t nq, P;
    hyq_owned_circuit *A;
    hyq__ex_hplan hp; int have_hp;
    hyq__gr_ov ov; int have_ov;
    hyq_qnspsa_options o;
    int phase, status, awaiting;
    size_t k;                         /* completed steps */
    double *th, *thn, *d0, *d1, *d2, *gbar, *grad, *dl, *tp; /* N2: unused ghat removed */
    double E_cur, V_cur, E_fin, V_fin;
    int have_fin;
    double *traj; size_t ntraj, tcap;
    hyq_item *items; size_t nitems, icap;
    hyq_request req; uint64_t req_id;
    uint32_t flags;
    double *vals; hyq_report rep;
    char err[256];
} qs_t;

static int qs_fail(qs_t *s, int code, const char *msg) {
    s->status = code; s->phase = QS_FAILED; s->awaiting = 0;
    snprintf(s->err, sizeof(s->err), "hyq_qnspsa: %s", msg);
    return code;
}

static void qs_draw(const qs_t *s, uint64_t stream, double *d) {
    const uint64_t h = hyq__gr_mix(hyq__gr_mix(hyq__gr_mix(s->o.seed) ^ (uint64_t)s->k) + stream);
    int32_t i;
    for (i = 0; i < s->P; ++i) d[i] = (hyq__gr_mix(h + (uint64_t)i) & 1ULL) ? 1.0 : -1.0;
}

static int qs_point_ok(const qs_t *s, const double *th) {
    int32_t i;
    for (i = 0; i < s->P; ++i) if (!isfinite(th[i])) return 0;
    return hyq__ex_angles_finite(hyq_owned_circuit_get(s->A), th);
}

static int qs_build(qs_t *s) {
    const size_t P = (size_t)s->P, ne = hyq__ex_hplan_nitems(&s->hp);
    const hyq_circuit *A = hyq_owned_circuit_get(s->A);
    hyq_item *I = s->items;
    double *tp = s->tp;
    size_t i;
    if (s->phase == QS_STEP) {
        const double ck = s->o.c / pow((double)s->k + 1.0, s->o.gamma), e = s->o.metric_c;
        int c;
        qs_draw(s, 0, s->d0); qs_draw(s, 1, s->d1); qs_draw(s, 2, s->d2);
        for (c = 0; c < 2; ++c) { /* E(theta +- c_k D0) */
            for (i = 0; i < P; ++i) tp[i] = s->th[i] + (c ? -ck : ck) * s->d0[i];
            if (!qs_point_ok(s, tp)) return HYQ_E_NUMERIC;
            hyq__ex_hplan_fill(&s->hp, I, A, tp); I += ne; tp += P;
        }
        for (c = 0; c < 4; ++c) { /* F(theta, theta + e (+-D1) [+ e D2]) */
            const double s1 = (c < 2) ? 1.0 : -1.0, s2 = (c % 2 == 0) ? 1.0 : 0.0;
            memcpy(tp, s->th, P * sizeof(double));
            for (i = 0; i < P; ++i) tp[P + i] = s->th[i] + e * (s1 * s->d1[i] + s2 * s->d2[i]);
            if (!qs_point_ok(s, tp + P)) return HYQ_E_NUMERIC;
            hyq__gr_ov_item(&s->ov, I++, tp); tp += 2 * P;
        }
        if (s->o.blocking) {
            memcpy(tp, s->th, P * sizeof(double));
            if (!qs_point_ok(s, tp)) return HYQ_E_NUMERIC;
            hyq__ex_hplan_fill(&s->hp, I, A, tp); I += ne; tp += P;
        }
    } else {
        const double *src = (s->phase == QS_CHECK) ? s->thn : s->th;
        memcpy(tp, src, P * sizeof(double));
        if (!qs_point_ok(s, tp)) return HYQ_E_NUMERIC;
        hyq__ex_hplan_fill(&s->hp, I, A, tp); I += ne;
    }
    s->nitems = (size_t)(I - s->items);
    s->req.id = ++s->req_id; s->req.nitems = s->nitems; s->req.items = s->items;
    s->awaiting = 1;
    return HYQ_OK;
}

static int qs_next(void *self, const hyq_request **out) {
    qs_t *s = (qs_t *)self;
    int rc;
    if (!s || !out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == QS_FAILED) return s->status;
    if (s->phase == QS_DONE) return HYQ_DONE;
    if (!s->awaiting && (rc = qs_build(s)) < 0) return qs_fail(s, rc, "non-finite parameter or bound angle (Trap #48)");
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static int qs_push_traj(qs_t *s, double E) {
    if (s->ntraj == s->tcap) {
        const size_t nc = s->tcap ? 2 * s->tcap : 64;
        double *p = (double *)realloc(s->traj, nc * sizeof(double));
        if (!p) return HYQ_E_MEMORY;
        s->traj = p; s->tcap = nc;
    }
    s->traj[s->ntraj++] = E;
    return HYQ_OK;
}

static void qs_advance(qs_t *s) {
    s->k++;
    s->phase = (s->k >= s->o.max_steps) ? QS_FINAL : QS_STEP;
}

static int qs_feed(void *self, const hyq_reply *rep) {
    qs_t *s = (qs_t *)self;
    static const hyq_result none;
    size_t P, ne, i, j;
    const hyq_result *R;
    int rc;
    if (!s) return HYQ_E_ARG;
    P = (size_t)s->P; ne = hyq__ex_hplan_nitems(&s->hp);
    if (s->phase == QS_FAILED) return s->status;
    if (!s->awaiting) return qs_fail(s, HYQ_E_ARG, "feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->nitems || (rep->nitems && !rep->results))
        return qs_fail(s, HYQ_E_ARG, "reply does not match the outstanding request");
    for (i = 0; i < rep->nitems; ++i)
        if (rep->results[i].status < 0) return qs_fail(s, rep->results[i].status, "backend item failed");
    s->awaiting = 0;
    R = rep->nitems ? rep->results : &none;
    if (s->phase == QS_STEP) {
        const double ck = s->o.c / pow((double)s->k + 1.0, s->o.gamma), e = s->o.metric_c;
        const double ak = s->o.a / pow((double)s->k + 1.0 + s->o.A, s->o.alpha);
        const double kk = (double)s->k + 1.0; /* 1-based step index */
        double Ep, Em, Vp, Vm, F[4], FV, dF, cf, nrm = 0.0, vmax = 0.0;
        int c;
        if ((rc = hyq__ex_hplan_sum(&s->hp, R, &Ep, &Vp, &s->flags)) < 0) return qs_fail(s, rc, "non-finite energy");
        R += ne;
        if ((rc = hyq__ex_hplan_sum(&s->hp, R, &Em, &Vm, &s->flags)) < 0) return qs_fail(s, rc, "non-finite energy");
        R += ne;
        for (c = 0; c < 4; ++c, ++R) {
            if ((rc = hyq__gr_ov_value(&s->ov, R, &F[c], &FV)) < 0) return qs_fail(s, rc, "invalid overlap estimate");
            s->flags |= R->flags;
        }
        if (s->o.blocking) {
            if ((rc = hyq__ex_hplan_sum(&s->hp, R, &s->E_cur, &s->V_cur, &s->flags)) < 0) return qs_fail(s, rc, "non-finite energy");
            R += ne;
        }
        dF = F[0] - F[1] - F[2] + F[3];
        /* B3: -dF / (8 e^2) as ((-dF / 8) / e) / e, and exactly 0 when dF = 0, so metric_c = 1e-170 forms neither
           e * e = 0 nor 0 / 0 */
        cf = dF == 0.0 ? 0.0 : ((-0.125 * dF) / e) / e;
        for (i = 0; i < P; ++i) {
            s->grad[i] = (Ep - Em) / (2.0 * ck) * s->d0[i];
            for (j = 0; j < P; ++j) {
                const double gh = cf * (s->d1[i] * s->d2[j] + s->d2[i] * s->d1[j]);
                s->gbar[i * P + j] = kk / (kk + 1.0) * s->gbar[i * P + j] + gh / (kk + 1.0); /* gbar_0 = I keeps weight 1/(k+1) */
            }
        }
        if ((rc = hyq__gr_psd_solve(P, s->gbar, s->grad, ak, s->o.reg_lambda, 1, s->dl)) < 0) return qs_fail(s, rc, "metric solve failed");
        /* B3: overflow-free L2 cap (as r025a clip_l2): vmax = max|dl|, u = ||dl / vmax||_2 in [1, sqrt(P)]; a finite step
           with ||dl||_2 > DBL_MAX is capped, not failed, and an uncapped step is left bit-identical */
        for (i = 0; i < P; ++i) vmax = fmax(vmax, fabs(s->dl[i]));
        if (!isfinite(vmax)) return qs_fail(s, HYQ_E_NUMERIC, "non-finite step");
        if (vmax > 0.0 && s->o.max_step_norm > 0.0) {
            for (i = 0; i < P; ++i) { const double t = s->dl[i] / vmax; nrm += t * t; }
            nrm = sqrt(nrm);
            if (nrm > s->o.max_step_norm / vmax) {
                const double f = s->o.max_step_norm / nrm;
                for (i = 0; i < P; ++i) s->dl[i] = (s->dl[i] / vmax) * f;
            }
        }
        for (i = 0; i < P; ++i) {
            s->thn[i] = s->th[i] + s->dl[i];
            if (!isfinite(s->thn[i])) return qs_fail(s, HYQ_E_NUMERIC, "non-finite parameters after the step (Trap #48)");
        }
        if ((rc = qs_push_traj(s, 0.5 * (Ep + Em))) < 0) return qs_fail(s, rc, "out of memory");
        if (s->o.blocking) { s->phase = QS_CHECK; return HYQ_OK; }
        memcpy(s->th, s->thn, P * sizeof(double));
        qs_advance(s);
        return HYQ_OK;
    }
    if (s->phase == QS_CHECK) {
        double En, Vn;
        if ((rc = hyq__ex_hplan_sum(&s->hp, R, &En, &Vn, &s->flags)) < 0) return qs_fail(s, rc, "non-finite energy");
        if (En <= s->E_cur + s->o.blocking_tol + 2.0 * sqrt(s->V_cur + Vn)) memcpy(s->th, s->thn, P * sizeof(double));
        qs_advance(s);
        return HYQ_OK;
    }
    /* QS_FINAL */
    if ((rc = hyq__ex_hplan_sum(&s->hp, R, &s->E_fin, &s->V_fin, &s->flags)) < 0) return qs_fail(s, rc, "non-finite final energy");
    s->have_fin = 1;
    s->phase = QS_DONE;
    return HYQ_OK;
}

static int qs_report(void *self, hyq_report *out) {
    qs_t *s = (qs_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    if (s->phase == QS_FAILED) return s->status;
    s->vals[0] = s->have_fin ? s->E_fin : NAN;
    memcpy(s->vals + 1, s->th, (size_t)s->P * sizeof(double));
    memset(&s->rep, 0, sizeof(s->rep));
    s->rep.converged = s->phase == QS_DONE;
    s->rep.flags = s->flags;
    s->rep.nvalues = 1 + (size_t)s->P; s->rep.values = s->vals;
    s->rep.error = s->have_fin ? sqrt(s->V_fin) : NAN;
    s->rep.problem_size = s->rep.quantum_size = 1ULL << s->nq;
    *out = s->rep;
    return HYQ_OK;
}

static const char *qs_error(void *self) {
    const qs_t *s = (const qs_t *)self;
    return !s ? "hyq_qnspsa: NULL handle" : s->err[0] ? s->err : "hyq_qnspsa: no error";
}

static void qs_destroy(void *self) {
    qs_t *s = (qs_t *)self;
    if (!s) return;
    if (s->have_hp) hyq__ex_hplan_free(&s->hp);
    if (s->have_ov) hyq__gr_ov_free(&s->ov);
    hyq_owned_circuit_destroy(s->A);
    free(s->th); free(s->thn); free(s->d0); free(s->d1); free(s->d2); free(s->gbar); free(s->grad); free(s->dl);
    free(s->tp); free(s->traj); free(s->items); free(s->vals);
    free(s);
}

void hyq_qnspsa_options_init(hyq_qnspsa_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_steps = 300; o->a = 0.1; o->c = 0.1; o->alpha = 0.602; o->gamma = 0.101; o->A = 0.0; o->metric_c = 0.01;
    o->reg_lambda = 1e-3; o->max_step_norm = 0.0; o->overlap_mode = HYQ_GRAD_OVERLAP_ADJOINT; o->group_commuting = 1;
    o->blocking = 0; o->blocking_tol = 0.0; o->shots_per_group = 0; o->overlap_shots = 0; o->seed = 1;
}

hyq_alg *hyq_qnspsa_new(const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0,
                        const hyq_qnspsa_options *opts) {
    hyq_qnspsa_options o;
    qs_t *s = NULL;
    const hyq_circuit *A;
    size_t P, i, ne, nth;
    if (opts) { if (opts->struct_size != sizeof(*opts)) return NULL; o = *opts; } else hyq_qnspsa_options_init(&o);
    if (o.max_steps < 1 || !(isfinite(o.a) && o.a > 0.0) || !(isfinite(o.c) && o.c > 0.0) || !(isfinite(o.alpha) && o.alpha >= 0.0) ||
        !(isfinite(o.gamma) && o.gamma >= 0.0) || !(isfinite(o.A) && o.A >= 0.0) || !(isfinite(o.metric_c) && o.metric_c > 0.0) ||
        !(isfinite(o.reg_lambda) && o.reg_lambda >= 1e-12) || !(isfinite(o.max_step_norm) && o.max_step_norm >= 0.0) ||
        o.overlap_mode < 1 || o.overlap_mode > 3 || (o.group_commuting != 0 && o.group_commuting != 1) ||
        (o.blocking != 0 && o.blocking != 1) || !(isfinite(o.blocking_tol) && o.blocking_tol >= 0.0)) return NULL;
    if (!ansatz || !H || !theta0) return NULL;
    s = (qs_t *)calloc(1, sizeof(qs_t));
    if (!s) return NULL;
    if (hyq_owned_circuit_new(ansatz, &s->A) < 0 || !s->A) goto fail;
    A = hyq_owned_circuit_get(s->A);
    if (A->nparams < 1 || A->nqubits < 1 || A->nqubits > HYQ_PRIM_MAX_QUBITS || !hyq__gr_obs_ok(H, A->nqubits)) goto fail;
    P = (size_t)A->nparams;
    for (i = 0; i < P; ++i) if (!isfinite(theta0[i])) goto fail;
    if (!hyq__ex_angles_finite(A, theta0)) goto fail;
    s->o = o; s->nq = A->nqubits; s->P = A->nparams;
    if (hyq__ex_hplan_init(&s->hp, H, s->nq, o.group_commuting, o.shots_per_group, 1) < 0) goto fail;
    s->have_hp = 1;
    if (hyq__gr_ov_init(&s->ov, A, o.overlap_mode, o.overlap_shots ? o.overlap_shots : o.shots_per_group) < 0) { hyq__gr_ov_free(&s->ov); goto fail; }
    s->have_ov = 1;
    ne = hyq__ex_hplan_nitems(&s->hp);
    s->icap = 3 * ne + 4;
    nth = 3 * P + 4 * 2 * P;
    s->th = (double *)malloc(P * sizeof(double)); s->thn = (double *)malloc(P * sizeof(double));
    s->d0 = (double *)malloc(P * sizeof(double)); s->d1 = (double *)malloc(P * sizeof(double)); s->d2 = (double *)malloc(P * sizeof(double));
    s->gbar = (double *)hyq__gr_calloc2(P, P, sizeof(double)); /* M3 */ s->grad = (double *)calloc(P, sizeof(double)); s->dl = (double *)calloc(P, sizeof(double));
    s->tp = (double *)calloc(nth, sizeof(double)); s->items = (hyq_item *)calloc(s->icap, sizeof(hyq_item));
    s->vals = (double *)calloc(P + 1, sizeof(double));
    if (!s->th || !s->thn || !s->d0 || !s->d1 || !s->d2 || !s->gbar || !s->grad || !s->dl || !s->tp || !s->items || !s->vals) goto fail;
    memcpy(s->th, theta0, P * sizeof(double));
    for (i = 0; i < P; ++i) s->gbar[i * P + i] = 1.0; /* gbar_0 = I */
    s->phase = QS_STEP;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = qs_next; s->base.feed = qs_feed; s->base.report = qs_report; s->base.error = qs_error; s->base.destroy = qs_destroy;
    return &s->base;
fail:
    qs_destroy(s);
    return NULL;
}

int hyq_qnspsa_trajectory(const hyq_alg *alg, size_t *nsteps_out, const double **energies_out) {
    const qs_t *s;
    if (!alg || !alg->self || alg->next != qs_next || !nsteps_out || !energies_out) return HYQ_E_ARG;
    s = (const qs_t *)alg->self;
    *nsteps_out = s->ntraj; *energies_out = s->traj;
    return HYQ_OK;
}

int hyq__qnspsa_metric(const hyq_alg *alg, size_t *nparams_out, const double **gbar_out) {
    const qs_t *s;
    if (!alg || !alg->self || alg->next != qs_next || !nparams_out || !gbar_out) return HYQ_E_ARG;
    s = (const qs_t *)alg->self;
    *nparams_out = (size_t)s->P; *gbar_out = s->gbar;
    return HYQ_OK;
}
