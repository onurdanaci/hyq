/* test_polemos_cmaes_cobyla.c - 03_polemos adversarial C99 probe for r011 (cmaes_cobyla.c). */
#include "hyq/opt.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_hold = 0;
static int g_broken = 0;

#define PROBE(cond, ...)                                                       \
    do {                                                                       \
        if (cond) {                                                            \
            ++g_hold;                                                          \
        } else {                                                               \
            ++g_broken;                                                        \
            printf("BROKEN [%s:%d] ", __FILE__, __LINE__);                     \
            printf(__VA_ARGS__);                                               \
            printf("\n");                                                      \
        }                                                                      \
    } while (0)

static uint64_t pmix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static uint64_t hash_buf(uint64_t h, const double *x, size_t cnt) {
    size_t i;
    for (i = 0; i < cnt; ++i) {
        uint64_t u = 0;
        double v = (x[i] == 0.0) ? 0.0 : x[i];
        memcpy(&u, &v, sizeof(u));
        h = pmix(h ^ u);
    }
    return h;
}

static double safe_norm(const double *x, const double *xs, size_t n) {
    double mx = 0.0, acc = 0.0;
    size_t i;
    for (i = 0; i < n; ++i) {
        double d = fabs(x[i] - xs[i]);
        if (isnan(d)) return d;
        if (d > mx) mx = d;
    }
    if (!(mx > 0.0) || !isfinite(mx)) return mx;
    for (i = 0; i < n; ++i) {
        double t = (x[i] - xs[i]) / mx;
        acc += t * t;
    }
    return mx * sqrt(acc);
}

/* 1. CMA-ES constructor validation, boundary sizes, and x0 deep copy */
static void probe_cmaes_validation(void) {
    hyq_cmaes_options c;
    hyq_opt *o;
    double x0[4] = {0.25, -0.5, 0.75, -0.25};
    double xbig[1024];
    double xmut[3] = {0.1, -0.2, 0.3};
    const double xorig[3] = {0.1, -0.2, 0.3};
    uint64_t h1 = 0x11ULL, h2 = 0x11ULL;
    size_t i, np;
    const double *pts;
    double vals[16];

    hyq_cmaes_options_init(NULL);
    hyq_cmaes_options_init(&c);
    PROBE(c.struct_size == sizeof(c) && c.max_evals == 1000 && c.pop_size == 0 &&
          c.sigma0 == 0.3 && c.tol == 1e-8 && c.seed == 1,
          "cmaes options_init defaults");

    PROBE(hyq_cmaes_new(4, NULL, &c) == NULL, "cmaes NULL x0");
    PROBE(hyq_cmaes_new(4, x0, NULL) == NULL, "cmaes NULL opts");

    c.struct_size = 0;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes struct_size 0");
    c.struct_size = sizeof(c) - 1;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes struct_size - 1");
    c.struct_size = sizeof(c) + 1;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes struct_size + 1");
    hyq_cmaes_options_init(&c);

    PROBE(hyq_cmaes_new(0, x0, &c) == NULL, "cmaes nparams 0");
    PROBE(hyq_cmaes_new(1025, xbig, &c) == NULL, "cmaes nparams 1025");
    PROBE(hyq_cmaes_new(SIZE_MAX, x0, &c) == NULL, "cmaes nparams SIZE_MAX");

    c.max_evals = 0;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes max_evals 0");
    c.max_evals = 1;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes max_evals 1");
    hyq_cmaes_options_init(&c);

    c.pop_size = 1;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes pop_size 1");
    c.pop_size = SIZE_MAX / (4 * sizeof(double)) + 1;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes pop_size overflow");
    hyq_cmaes_options_init(&c);

    c.sigma0 = 0.0;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes sigma0 0");
    c.sigma0 = -0.0;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes sigma0 -0.0");
    c.sigma0 = -0.5;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes sigma0 < 0");
    c.sigma0 = NAN;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes sigma0 NaN");
    c.sigma0 = INFINITY;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes sigma0 +Inf");
    c.sigma0 = -INFINITY;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes sigma0 -Inf");
    hyq_cmaes_options_init(&c);

    c.tol = -1e-12;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes tol < 0");
    c.tol = NAN;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes tol NaN");
    c.tol = INFINITY;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes tol +Inf");
    c.tol = -INFINITY;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes tol -Inf");
    hyq_cmaes_options_init(&c);

    x0[3] = NAN;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes x0[3] NaN");
    x0[3] = INFINITY;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes x0[3] +Inf");
    x0[3] = -INFINITY;
    PROBE(hyq_cmaes_new(4, x0, &c) == NULL, "cmaes x0[3] -Inf");
    x0[3] = -0.25;

    for (i = 0; i < 1024; ++i) xbig[i] = 0.0;
    c.max_evals = 24;
    o = hyq_cmaes_new(1024, xbig, &c);
    PROBE(o != NULL, "cmaes nparams 1024 accepted");
    if (o) o->destroy(o->self);

    /* Deep copy of x0: mutating caller x0 to NaN after construction must not affect trajectory */
    hyq_cmaes_options_init(&c);
    c.max_evals = 35;
    c.tol = 0.0;
    o = hyq_cmaes_new(3, xmut, &c);
    xmut[0] = NAN;
    xmut[1] = INFINITY;
    xmut[2] = -INFINITY;
    while (o && o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
        h1 = hash_buf(h1, pts, np * 3);
        for (i = 0; i < np; ++i) vals[i] = pts[i * 3] * pts[i * 3];
        if (o->tell(o->self, vals, NULL) != HYQ_OK) break;
    }
    if (o) o->destroy(o->self);

    o = hyq_cmaes_new(3, xorig, &c);
    while (o && o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
        h2 = hash_buf(h2, pts, np * 3);
        for (i = 0; i < np; ++i) vals[i] = pts[i * 3] * pts[i * 3];
        if (o->tell(o->self, vals, NULL) != HYQ_OK) break;
    }
    if (o) o->destroy(o->self);
    PROBE(h1 == h2 && h1 != 0x11ULL, "cmaes deep-copies x0");
}

/* 2. CMA-ES protocol guards, tie-breaking (-0.0/+0.0), partial max_evals=2, extreme scales, ABI error() */
static void probe_cmaes_protocol_and_scales(void) {
    hyq_cmaes_options c;
    hyq_opt *o;
    const double x0[2] = {0.5, -0.5};
    const double xs_hi[2] = {1.5e160, -2.0e160};
    const double xs_lo[2] = {1.5e-200, -2.0e-200};
    const double xzero[2] = {0.0, 0.0};
    const double xhuge[2] = {DBL_MAX, 0.0};
    size_t np = 0, np2 = 0, i;
    const double *pts = NULL, *pts2 = NULL;
    double xb[2], vb = 0.0;
    double vals[16], vars[16];
    int rc;

    /* ABI Rule #6: error(self) after ask() fails with HYQ_E_ARG (< 0) must explain the failure, not "no error" */
    hyq_cmaes_options_init(&c);
    o = hyq_cmaes_new(2, x0, &c);
    PROBE(o != NULL, "cmaes construct 2D");
    if (o) {
        rc = o->ask(o->self, NULL, &pts);
        PROBE(rc == HYQ_E_ARG, "cmaes ask(NULL npoints) -> HYQ_E_ARG");
        PROBE(o->error(o->self) != NULL && strstr(o->error(o->self), "no error") == NULL,
              "Finding F6 (cmaes): ask() returned %d (< 0) but error() says '%s'",
              rc, o->error(o->self) ? o->error(o->self) : "(null)");
        PROBE(o->ask(NULL, &np, &pts) == HYQ_E_ARG, "cmaes ask(NULL self) -> HYQ_E_ARG");
        PROBE(o->tell(NULL, vals, NULL) == HYQ_E_ARG, "cmaes tell(NULL self) -> HYQ_E_ARG");
        PROBE(o->best(NULL, xb, &vb) == HYQ_E_ARG, "cmaes best(NULL self) -> HYQ_E_ARG");
        PROBE(o->error(NULL) != NULL && strlen(o->error(NULL)) > 0, "cmaes error(NULL)");
        o->destroy(NULL);

        rc = o->ask(o->self, &np, &pts);
        PROBE(rc == HYQ_NEED_DATA && np == 6, "cmaes 2D lambda == 6");
        PROBE(o->tell(o->self, NULL, NULL) == HYQ_E_ARG, "cmaes tell(NULL values) -> HYQ_E_ARG");
        rc = o->ask(o->self, &np2, &pts2);
        PROBE(rc == HYQ_NEED_DATA && np2 == np && pts2 == pts, "cmaes ask re-issue after tell(NULL)");

        /* Deterministic tie-break on -0.0 vs +0.0 and equal values: index 1 (-0.0) must beat index 3 (+0.0) */
        vals[0] = 2.0;
        vals[1] = -0.0;
        vals[2] = 1.0;
        vals[3] = +0.0;
        vals[4] = 0.0;
        vals[5] = 5.0;
        for (i = 0; i < np; ++i) vars[i] = 0.0;
        PROBE(o->tell(o->self, vals, vars) == HYQ_OK, "cmaes tell with valid zero variances");
        PROBE(o->best(o->self, xb, &vb) == HYQ_OK && memcmp(xb, pts + 1 * 2, 2 * sizeof(double)) == 0,
              "cmaes tie-break (-0.0 vs +0.0) picks lowest index 1");
        PROBE(o->best(o->self, NULL, NULL) == HYQ_OK, "cmaes best(self, NULL, NULL) -> HYQ_OK");
        o->destroy(o->self);
    }

    /* max_evals == 2 < lambda (7 in 3D): partial initial batch must not read past batch=2 into mu=3 */
    hyq_cmaes_options_init(&c);
    c.max_evals = 2;
    {
        const double x3[3] = {0.1, 0.2, 0.3};
        o = hyq_cmaes_new(3, x3, &c);
        PROBE(o != NULL, "cmaes max_evals=2 accepted");
        if (o) {
            rc = o->ask(o->self, &np, &pts);
            PROBE(rc == HYQ_NEED_DATA && np == 2, "cmaes max_evals=2 asks 2 points");
            vals[0] = +DBL_MAX;
            vals[1] = -DBL_MAX;
            PROBE(o->tell(o->self, vals, NULL) == HYQ_OK, "cmaes +-DBL_MAX partial batch tell");
            PROBE(o->ask(o->self, &np, &pts) == HYQ_DONE && np == 0 && pts == NULL, "cmaes DONE at 2 evals");
            PROBE(o->tell(o->self, vals, NULL) == HYQ_E_ARG, "cmaes tell after DONE -> HYQ_E_ARG");
            o->destroy(o->self);
        }
    }

    /* +-DBL_MAX objective spread on a full generation with tol > 0 must not overflow range check to true/NaN */
    hyq_cmaes_options_init(&c);
    c.max_evals = 20;
    c.pop_size = 4;
    c.tol = 1.0;
    o = hyq_cmaes_new(2, x0, &c);
    if (o) {
        rc = o->ask(o->self, &np, &pts);
        vals[0] = -DBL_MAX;
        vals[1] = 0.0;
        vals[2] = 0.0;
        vals[3] = +DBL_MAX;
        PROBE(rc == HYQ_NEED_DATA && o->tell(o->self, vals, NULL) == HYQ_OK, "cmaes full gen +-DBL_MAX tell");
        PROBE(o->ask(o->self, &np, &pts) == HYQ_NEED_DATA, "cmaes +-DBL_MAX spread (+Inf > tol) does not stop early");
        o->destroy(o->self);
    }

    /* Sample point overflow in ask() returns HYQ_E_NUMERIC without mutating state */
    hyq_cmaes_options_init(&c);
    c.sigma0 = DBL_MAX;
    o = hyq_cmaes_new(2, xhuge, &c);
    if (o) {
        np = 99;
        pts = xhuge;
        rc = o->ask(o->self, &np, &pts);
        PROBE(rc == HYQ_E_NUMERIC && np == 0 && pts == NULL, "cmaes overflowing sample -> HYQ_E_NUMERIC");
        PROBE(o->best(o->self, xb, &vb) == HYQ_E_ARG && o->tell(o->self, vals, NULL) == HYQ_E_ARG,
              "cmaes failed ask leaves state unchanged (CC_ASK, no incumbent)");
        o->destroy(o->self);
    }

    /* Extreme step scales sigma0 = 1e160 and sigma0 = 1e-200 on scale-safe norm objective */
    hyq_cmaes_options_init(&c);
    c.max_evals = 1200;
    c.sigma0 = 1.0e160;
    c.tol = 0.0;
    c.seed = 9;
    o = hyq_cmaes_new(2, xzero, &c);
    while (o && o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
        for (i = 0; i < np; ++i) vals[i] = safe_norm(pts + i * 2, xs_hi, 2);
        if (o->tell(o->self, vals, NULL) != HYQ_OK) break;
    }
    PROBE(o && o->best(o->self, xb, &vb) == HYQ_OK && vb <= 1.0e152,
          "cmaes sigma0=1e160 converges cleanly (vb=%.3e)", vb);
    if (o) o->destroy(o->self);

    c.sigma0 = 1.0e-200;
    o = hyq_cmaes_new(2, xzero, &c);
    while (o && o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
        for (i = 0; i < np; ++i) vals[i] = safe_norm(pts + i * 2, xs_lo, 2);
        if (o->tell(o->self, vals, NULL) != HYQ_OK) break;
    }
    PROBE(o && o->best(o->self, xb, &vb) == HYQ_OK && vb <= 1.0e-208,
          "cmaes sigma0=1e-200 converges cleanly (vb=%.3e)", vb);
    if (o) o->destroy(o->self);
}

/* 3. Finding F4: CMA-ES lazy eigen-schedule off-by-lambda bug freezes (B, D) = I */
static void probe_cmaes_lazy_schedule_anisotropy(void) {
    hyq_cmaes_options c;
    hyq_opt *o;
    const double x0[4] = {0.0, 0.0, 0.0, 0.0};
    double vals[400];
    double ratio = 1.0;
    size_t gen = 0, np = 0, i;
    const double *pts = NULL;

    hyq_cmaes_options_init(&c);
    c.pop_size = 400;
    c.max_evals = 4000;
    c.sigma0 = 1.0;
    c.tol = 0.0;
    c.seed = 42;
    o = hyq_cmaes_new(4, x0, &c);
    PROBE(o != NULL, "cmaes construct n=4 pop_size=400");
    if (!o) return;

    while (o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
        if (gen == 9 && np == 400) {
            double m0 = 0.0, m3 = 0.0, v0 = 0.0, v3 = 0.0;
            for (i = 0; i < np; ++i) {
                m0 += pts[i * 4 + 0];
                m3 += pts[i * 4 + 3];
            }
            m0 /= (double)np;
            m3 /= (double)np;
            for (i = 0; i < np; ++i) {
                double d0 = pts[i * 4 + 0] - m0;
                double d3 = pts[i * 4 + 3] - m3;
                v0 += d0 * d0;
                v3 += d3 * d3;
            }
            ratio = (v3 > 0.0) ? (v0 / v3) : 1.0;
        }
        for (i = 0; i < np; ++i) {
            const double *x = pts + i * 4;
            vals[i] = 1.0e6 * x[0] * x[0] + x[1] * x[1] + x[2] * x[2] + x[3] * x[3];
        }
        if (o->tell(o->self, vals, NULL) != HYQ_OK) break;
        ++gen;
    }
    o->destroy(o->self);

    PROBE(ratio < 0.05,
          "Finding F4 (cmaes): lazy eig_gap off by lambda froze (B,D)=I for 3600 evals (gen-9 Var(x0)/Var(x3) = %.3f, expected < 0.05)",
          ratio);
}

/* 4. Finding F3: CMA-ES commits +Inf/NaN s->Cn with HYQ_OK when ++eig_age < eig_gap */
static void probe_cmaes_lazy_cn_overflow(void) {
    const double x0[2] = {0.0, 0.0};
    double vals[40];
    uint64_t sd;
    int leaked_inf_commit = 0;
    int silent_done_on_inf = 0;
    uint64_t hit_seed = 0;
    size_t hit_gen = 0;

    for (sd = 1; sd <= 8; ++sd) {
        hyq_cmaes_options c;
        hyq_opt *o;
        size_t np = 0, g = 0, fail_gen = 0, i;
        const double *pts = NULL;
        int found_fail = 0;

        hyq_cmaes_options_init(&c);
        c.pop_size = 40; /* n=2, pop_size=40 => eig_gap = 2 in eff96dc */
        c.max_evals = 120000;
        c.sigma0 = 1.0e-250;
        c.tol = 0.0;
        c.seed = sd;
        o = hyq_cmaes_new(2, x0, &c);
        if (!o) continue;

        while (o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
            for (i = 0; i < np; ++i) vals[i] = -fabs(pts[i * 2 + 0]);
            if (o->tell(o->self, vals, NULL) == HYQ_E_NUMERIC) {
                fail_gen = g;
                found_fail = 1;
                break;
            }
            ++g;
        }
        o->destroy(o->self);

        if (found_fail && fail_gen >= 1) {
            /* Replay through fail_gen - 1 (where tell returned HYQ_OK), then shrink C by >2.5x on fail_gen */
            int rc_shrink = HYQ_OK;
            o = hyq_cmaes_new(2, x0, &c);
            if (!o) continue;
            for (g = 0; g <= fail_gen; ++g) {
                if (o->ask(o->self, &np, &pts) != HYQ_NEED_DATA) break;
                for (i = 0; i < np; ++i) {
                    vals[i] = (g < fail_gen) ? -fabs(pts[i * 2 + 0]) : +fabs(pts[i * 2 + 0]);
                }
                rc_shrink = o->tell(o->self, vals, NULL);
            }
            o->destroy(o->self);

            if (rc_shrink == HYQ_E_NUMERIC) {
                /* Also confirm stopping budget right at fail_gen * 40 finishes with HYQ_DONE / zero error */
                c.max_evals = fail_gen * 40;
                o = hyq_cmaes_new(2, x0, &c);
                if (o) {
                    int all_ok = 1;
                    while (o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
                        for (i = 0; i < np; ++i) vals[i] = -fabs(pts[i * 2 + 0]);
                        if (o->tell(o->self, vals, NULL) != HYQ_OK) {
                            all_ok = 0;
                            break;
                        }
                    }
                    if (all_ok && o->ask(o->self, &np, &pts) == HYQ_DONE) silent_done_on_inf = 1;
                    o->destroy(o->self);
                }
                leaked_inf_commit = 1;
                hit_seed = sd;
                hit_gen = fail_gen - 1;
                break;
            }
        }
    }

    PROBE(!leaked_inf_commit,
          "Finding F3 (cmaes): tell() returned HYQ_OK after committing non-finite Cn on seed=%lu gen=%lu (silent_done=%d)",
          (unsigned long)hit_seed, (unsigned long)hit_gen, silent_done_on_inf);
}

/* 5. COBYLA constructor validation, max_evals < n+1, rhobeg == rhoend, and x0 deep copy */
static void probe_cobyla_validation(void) {
    hyq_cobyla_options b;
    hyq_opt *o;
    double x0[5] = {0.1, -0.2, 0.3, -0.4, 0.5};
    double xbig[1024];
    double xmut[3] = {0.2, -0.1, 0.4};
    const double xorig[3] = {0.2, -0.1, 0.4};
    uint64_t h1 = 0x22ULL, h2 = 0x22ULL;
    size_t i, np = 0, ev = 0;
    const double *pts = NULL;
    double xb[5], vb = 0.0, fval;

    hyq_cobyla_options_init(NULL);
    hyq_cobyla_options_init(&b);
    PROBE(b.struct_size == sizeof(b) && b.max_evals == 1000 && b.rhobeg == 0.5 && b.rhoend == 1e-6,
          "cobyla options_init defaults");

    PROBE(hyq_cobyla_new(5, NULL, &b) == NULL, "cobyla NULL x0");
    PROBE(hyq_cobyla_new(5, x0, NULL) == NULL, "cobyla NULL opts");

    b.struct_size = 0;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla struct_size 0");
    b.struct_size = sizeof(b) - 1;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla struct_size - 1");
    b.struct_size = sizeof(b) + 1;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla struct_size + 1");
    hyq_cobyla_options_init(&b);

    PROBE(hyq_cobyla_new(0, x0, &b) == NULL, "cobyla nparams 0");
    PROBE(hyq_cobyla_new(1025, xbig, &b) == NULL, "cobyla nparams 1025");
    PROBE(hyq_cobyla_new(SIZE_MAX, x0, &b) == NULL, "cobyla nparams SIZE_MAX");

    b.max_evals = 0;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla max_evals 0");
    b.max_evals = 1;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla max_evals 1");
    hyq_cobyla_options_init(&b);

    b.rhobeg = 0.0;
    b.rhoend = 0.0;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla rhobeg 0");
    hyq_cobyla_options_init(&b);
    b.rhoend = -1e-6;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla rhoend < 0");
    b.rhoend = NAN;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla rhoend NaN");
    b.rhoend = INFINITY;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla rhoend +Inf");
    hyq_cobyla_options_init(&b);
    b.rhobeg = INFINITY;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla rhobeg +Inf");
    b.rhobeg = 0.1;
    b.rhoend = 0.2;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla rhoend > rhobeg");
    hyq_cobyla_options_init(&b);

    x0[4] = NAN;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla x0 NaN");
    x0[4] = -INFINITY;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla x0 -Inf");
    x0[4] = DBL_MAX;
    b.rhobeg = DBL_MAX;
    b.rhoend = 1.0;
    PROBE(hyq_cobyla_new(5, x0, &b) == NULL, "cobyla x0 + rhobeg overflow");
    x0[4] = 0.5;
    hyq_cobyla_options_init(&b);

    /* n = 1024 and max_evals = 3 < n + 1 budget termination during CB_INIT */
    for (i = 0; i < 1024; ++i) xbig[i] = 0.0;
    b.max_evals = 3;
    o = hyq_cobyla_new(1024, xbig, &b);
    PROBE(o != NULL, "cobyla n=1024 with max_evals=3 (< n+1) accepted");
    if (o) {
        ev = 0;
        while (o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
            fval = 10.0 - (double)ev;
            if (o->tell(o->self, &fval, NULL) != HYQ_OK) break;
            ++ev;
        }
        PROBE(ev == 3 && o->ask(o->self, &np, &pts) == HYQ_DONE &&
              o->best(o->self, NULL, &vb) == HYQ_OK && vb == 8.0,
              "cobyla max_evals < n+1 terminates cleanly during init (ev=%lu, vb=%g)",
              (unsigned long)ev, vb);
        o->destroy(o->self);
    }

    /* rhobeg == rhoend */
    hyq_cobyla_options_init(&b);
    b.rhobeg = 0.25;
    b.rhoend = 0.25;
    b.max_evals = 200;
    o = hyq_cobyla_new(3, xorig, &b);
    PROBE(o != NULL, "cobyla rhobeg == rhoend accepted");
    if (o) {
        ev = 0;
        while (o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
            fval = pts[0] * pts[0] + pts[1] * pts[1] + pts[2] * pts[2];
            if (o->tell(o->self, &fval, NULL) != HYQ_OK) break;
            ++ev;
        }
        PROBE(ev > 3 && ev < 200 && o->best(o->self, xb, &vb) == HYQ_OK,
              "cobyla rhobeg == rhoend converges and stops cleanly in %lu evals", (unsigned long)ev);
        o->destroy(o->self);
    }

    /* Deep copy of x0 */
    hyq_cobyla_options_init(&b);
    b.max_evals = 40;
    o = hyq_cobyla_new(3, xmut, &b);
    xmut[0] = NAN;
    xmut[1] = INFINITY;
    xmut[2] = -INFINITY;
    while (o && o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
        h1 = hash_buf(h1, pts, 3);
        fval = (pts[0] - 0.5) * (pts[0] - 0.5) + pts[1] * pts[1] + pts[2] * pts[2];
        if (o->tell(o->self, &fval, NULL) != HYQ_OK) break;
    }
    if (o) o->destroy(o->self);

    o = hyq_cobyla_new(3, xorig, &b);
    while (o && o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
        h2 = hash_buf(h2, pts, 3);
        fval = (pts[0] - 0.5) * (pts[0] - 0.5) + pts[1] * pts[1] + pts[2] * pts[2];
        if (o->tell(o->self, &fval, NULL) != HYQ_OK) break;
    }
    if (o) o->destroy(o->self);
    PROBE(h1 == h2 && h1 != 0x22ULL, "cobyla deep-copies x0");
}

/* 6. COBYLA protocol guards, +-DBL_MAX / 2^+-900 scale safety, and ABI Rule #6 error() */
static void probe_cobyla_protocol_and_scales(void) {
    hyq_cobyla_options b;
    hyq_opt *o;
    const double x0[2] = {0.3, -0.4};
    size_t np = 0, ev = 0;
    const double *pts = NULL;
    double xb[2], vb = 0.0, fval = 0.0, vok = 0.01;
    uint64_t h_base = 0x33ULL, h_hi = 0x33ULL, h_lo = 0x33ULL;
    const double s_hi = ldexp(1.0, 900), s_lo = ldexp(1.0, -900);
    int rc, pass;

    hyq_cobyla_options_init(&b);
    o = hyq_cobyla_new(2, x0, &b);
    PROBE(o != NULL, "cobyla construct 2D");
    if (o) {
        rc = o->ask(o->self, &np, NULL);
        PROBE(rc == HYQ_E_ARG, "cobyla ask(NULL points) -> HYQ_E_ARG");
        PROBE(o->error(o->self) != NULL && strstr(o->error(o->self), "no error") == NULL,
              "Finding F6 (cobyla): ask() returned %d (< 0) but error() says '%s'",
              rc, o->error(o->self) ? o->error(o->self) : "(null)");
        PROBE(o->ask(NULL, &np, &pts) == HYQ_E_ARG, "cobyla ask(NULL self) -> HYQ_E_ARG");
        PROBE(o->tell(NULL, &fval, NULL) == HYQ_E_ARG, "cobyla tell(NULL self) -> HYQ_E_ARG");
        PROBE(o->best(NULL, xb, &vb) == HYQ_E_ARG, "cobyla best(NULL self) -> HYQ_E_ARG");
        PROBE(o->error(NULL) != NULL && strlen(o->error(NULL)) > 0, "cobyla error(NULL)");
        o->destroy(NULL);

        PROBE(o->ask(o->self, &np, &pts) == HYQ_NEED_DATA && np == 1, "cobyla ask 1 pt");
        PROBE(o->tell(o->self, NULL, NULL) == HYQ_E_ARG, "cobyla tell(NULL values) -> HYQ_E_ARG");
        fval = -DBL_MAX;
        PROBE(o->tell(o->self, &fval, &vok) == HYQ_OK, "cobyla tell(-DBL_MAX) valid");
        for (ev = 1; ev < 8; ++ev) {
            if (o->ask(o->self, &np, &pts) != HYQ_NEED_DATA) break;
            fval = (ev % 2 == 1) ? +DBL_MAX : -0.5 * DBL_MAX;
            if (o->tell(o->self, &fval, NULL) != HYQ_OK) break;
        }
        PROBE(ev == 8 && o->best(o->self, xb, &vb) == HYQ_OK && vb == -DBL_MAX,
              "cobyla survives +-DBL_MAX half-difference model & TR updates without NaN");
        o->destroy(o->self);
    }

    /* Power-of-two objective scale invariance at 2^900 and 2^-900 */
    hyq_cobyla_options_init(&b);
    b.max_evals = 80;
    for (pass = 0; pass < 3; ++pass) {
        double sc = (pass == 0) ? 1.0 : (pass == 1) ? s_hi : s_lo;
        uint64_t *hp = (pass == 0) ? &h_base : (pass == 1) ? &h_hi : &h_lo;
        o = hyq_cobyla_new(2, x0, &b);
        while (o && o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
            *hp = hash_buf(*hp, pts, 2);
            fval = sc * ((pts[0] - 0.1) * (pts[0] - 0.1) + 4.0 * (pts[1] + 0.2) * (pts[1] + 0.2));
            if (o->tell(o->self, &fval, NULL) != HYQ_OK) break;
        }
        if (o) o->destroy(o->self);
    }
    PROBE(h_base == h_hi && h_base == h_lo, "cobyla 2^900 and 2^-900 trajectory invariance");
}

/* 7. Finding F1: COBYLA deterministic period-2 infinite loop (CB_TR <-> CB_GEOM) in n = 25 */
static void probe_cobyla_period2_stall_25d(void) {
    hyq_cobyla_options b;
    hyq_opt *o;
    double x0[25];
    double xb[25], vb = HUGE_VAL;
    size_t i, np = 0, ev = 0;
    const double *pts = NULL;

    for (i = 0; i < 25; ++i) x0[i] = 0.0;
    hyq_cobyla_options_init(&b);
    b.rhobeg = 1.0;
    b.rhoend = 1.0e-5;
    b.max_evals = 2000;
    o = hyq_cobyla_new(25, x0, &b);
    PROBE(o != NULL, "cobyla construct 25D");
    if (!o) return;

    while (o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
        double f = 0.0;
        for (i = 0; i < 25; ++i) {
            double d = pts[i] + 0.05;
            f += d * d;
        }
        if (o->tell(o->self, &f, NULL) != HYQ_OK) break;
        ++ev;
    }
    if (o->best(o->self, xb, &vb) != HYQ_OK) vb = HUGE_VAL;
    o->destroy(o->self);

    PROBE(vb <= 1.0e-4,
          "Finding F1 (cobyla): 25D sphere locked into period-2 CB_TR<->CB_GEOM infinite loop (evals=%lu, best_val=%.4f == f(x0)=0.0625)",
          (unsigned long)ev, vb);
}

/* 8. Finding F2: COBYLA infinite CB_REBUILD loop on x0 + rho == x0 (large |x0|) & subnormal rhobeg */
static void probe_cobyla_rebuild_loops(void) {
    hyq_cobyla_options b;
    hyq_opt *o;
    const double x_large[2] = {1.0e12, 1.0e12};
    const double x_zero[2] = {0.0, 0.0};
    size_t np = 0, ev_large = 0, ev_sub = 0;
    const double *pts = NULL;

    /* F2a: default options (rhobeg=0.5, rhoend=1e-6) at x0={1e12, 1e12} already at exact minimum */
    hyq_cobyla_options_init(&b);
    b.max_evals = 1000;
    o = hyq_cobyla_new(2, x_large, &b);
    PROBE(o != NULL, "cobyla construct x0={1e12, 1e12} with default options");
    if (o) {
        while (o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
            double d0 = pts[0] - 1.0e12, d1 = pts[1] - 1.0e12;
            double f = d0 * d0 + d1 * d1;
            if (o->tell(o->self, &f, NULL) != HYQ_OK) break;
            ++ev_large;
        }
        o->destroy(o->self);
    }
    PROBE(ev_large > 0 && ev_large < 500,
          "Finding F2a (cobyla): infinite CB_REBUILD loop when 1e12 + rho == 1e12 burned all %lu evals",
          (unsigned long)ev_large);

    /* F2b: subnormal rhobeg = rhoend = 1e-310 overflows 1/mx = +Inf in cob_model -> infinite CB_REBUILD */
    hyq_cobyla_options_init(&b);
    b.rhobeg = 1.0e-310;
    b.rhoend = 1.0e-310;
    b.max_evals = 200;
    o = hyq_cobyla_new(2, x_zero, &b);
    if (o) {
        while (o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
            double f = fabs(pts[0]) + fabs(pts[1]);
            if (o->tell(o->self, &f, NULL) != HYQ_OK) break;
            ++ev_sub;
        }
        o->destroy(o->self);
        PROBE(ev_sub < 100,
              "Finding F2b (cobyla): subnormal rhobeg=1e-310 overflowed M=S^-1 into infinite CB_REBUILD (%lu evals)",
              (unsigned long)ev_sub);
    } else {
        /* Rejecting subnormal rhobeg that cannot be inverted in binary64 is also acceptable */
        PROBE(1, "cobyla rejected non-invertible subnormal rhobeg");
    }
}

/* 9. Finding F5: COBYLA s->gn = +Inf on normal rhobeg = 2.5e-308 > DBL_MIN collapses TR step to d = 0 */
static void probe_cobyla_gn_overflow_zero_step(void) {
    hyq_cobyla_options b;
    hyq_opt *o;
    double x0[25];
    double vb = 0.0;
    size_t i, np = 0, ev = 0;
    const double *pts = NULL;

    for (i = 0; i < 25; ++i) x0[i] = 0.0;
    hyq_cobyla_options_init(&b);
    b.rhobeg = 2.5e-308; /* > DBL_MIN (2.225e-308): normal IEEE-754 binary64 */
    b.rhoend = 2.5e-308;
    b.max_evals = 200;
    o = hyq_cobyla_new(25, x0, &b);
    PROBE(o != NULL, "cobyla construct normal rhobeg=2.5e-308 > DBL_MIN");
    if (!o) return;

    while (o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
        double f = 0.0;
        for (i = 0; i < 25; ++i) f += pts[i];
        if (o->tell(o->self, &f, NULL) != HYQ_OK) break;
        ++ev;
    }
    if (o->best(o->self, NULL, &vb) != HYQ_OK) vb = 0.0;
    o->destroy(o->self);

    PROBE(vb < -1.0e-308,
          "Finding F5 (cobyla): gs finite (4e307) but gn=+Inf flushed gs/gn to d=0 zero step (evals=%lu, best_val=%.3e)",
          (unsigned long)ev, vb);
}

int main(void) {
    probe_cmaes_validation();
    probe_cmaes_protocol_and_scales();
    probe_cmaes_lazy_schedule_anisotropy();
    probe_cmaes_lazy_cn_overflow();
    probe_cobyla_validation();
    probe_cobyla_protocol_and_scales();
    probe_cobyla_period2_stall_25d();
    probe_cobyla_rebuild_loops();
    probe_cobyla_gn_overflow_zero_step();

    printf("polemos cmaes_cobyla: %d hold, %d broken\n", g_hold, g_broken);
    return g_broken == 0 ? 0 : 1;
}
