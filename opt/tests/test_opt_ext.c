/* opt/tests/test_opt_ext.c - r025a kill gates for include/hyq/opt_ext.h (pure C99).
 * 1 L-BFGS / L-BFGS-B, 2 Adam / AMSGrad / AdamW / SGD / Nesterov + FD bridge, 3 2-SPSA / Powell / Nelder-Mead,
 * plus API hygiene. Every gate prints its measured value. */
#include "hyq/opt_ext.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...)                                                    \
    do {                                                                    \
        if (cond) { ++g_pass; printf("  ok   "); }                          \
        else { ++g_fail; printf("  FAIL "); }                               \
        printf(__VA_ARGS__);                                                \
        printf("\n");                                                       \
    } while (0)

/* ------------------------------------------------------------------ deterministic noise */
typedef struct { uint64_t s; } rng_t;
static uint64_t rng_u64(rng_t *r) {
    uint64_t z = (r->s += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static double rng_unif(rng_t *r) { return ((double)(rng_u64(r) >> 11) + 0.5) * (1.0 / 9007199254740992.0); }
static double rng_gauss(rng_t *r) {
    const double u1 = rng_unif(r), u2 = rng_unif(r);
    return sqrt(-2.0 * log(u1)) * cos(6.283185307179586 * u2);
}

static double max_abs_diff(const double *a, const double *b, size_t n) {
    double m = 0.0;
    size_t i;
    for (i = 0; i < n; ++i) if (fabs(a[i] - b[i]) > m) m = fabs(a[i] - b[i]);
    return m;
}
static double dist2(const double *a, const double *b, size_t n) {
    double s = 0.0;
    size_t i;
    for (i = 0; i < n; ++i) s += (a[i] - b[i]) * (a[i] - b[i]);
    return sqrt(s);
}

/* ------------------------------------------------------------------ test functions */
/* extended (chained) Rosenbrock; fma keeps x_i^2 - x_{i+1} accurate near the optimum */
static double rosen(const double *x, size_t n, double *g) {
    double f = 0.0;
    size_t i;
    if (g) for (i = 0; i < n; ++i) g[i] = 0.0;
    for (i = 0; i + 1 < n; ++i) {
        const double t = fma(x[i], x[i], -x[i + 1]), u = 1.0 - x[i];
        f += 100.0 * t * t + u * u;
        if (g) {
            g[i] += 400.0 * x[i] * t - 2.0 * u;
            g[i + 1] -= 200.0 * t;
        }
    }
    return f;
}

/* rotated quadratic 0.5 (x - c)^T Q diag(lam) Q^T (x - c); Q = product of 3 Householder reflectors */
typedef struct { size_t n; double Q[16 * 16], lam[16], c[16]; } quad_t;
static void quad_init(quad_t *q, size_t n, double kappa, uint64_t seed) {
    rng_t r;
    size_t i, j, k, h;
    r.s = seed;
    q->n = n;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) q->Q[i * n + j] = (i == j) ? 1.0 : 0.0;
    for (h = 0; h < 3; ++h) {
        double v[16], nv = 0.0;
        for (i = 0; i < n; ++i) { v[i] = rng_gauss(&r); nv += v[i] * v[i]; }
        for (k = 0; k < n; ++k) { /* Q <- Q (I - 2 v v^T / v^T v) */
            double t = 0.0;
            for (i = 0; i < n; ++i) t += q->Q[k * n + i] * v[i];
            for (i = 0; i < n; ++i) q->Q[k * n + i] -= 2.0 * t * v[i] / nv;
        }
    }
    for (i = 0; i < n; ++i) {
        q->lam[i] = pow(kappa, (double)i / (double)(n - 1));
        q->c[i] = 0.5 + 0.25 * (double)i;
    }
}
static double quad_f(const quad_t *q, const double *x, double *g) {
    const size_t n = q->n;
    double z[16], f = 0.0;
    size_t i, j;
    for (j = 0; j < n; ++j) { /* z = Q^T (x - c) */
        double t = 0.0;
        for (i = 0; i < n; ++i) t += q->Q[i * n + j] * (x[i] - q->c[i]);
        z[j] = t;
        f += 0.5 * q->lam[j] * t * t;
    }
    if (g) for (i = 0; i < n; ++i) {
        double t = 0.0;
        for (j = 0; j < n; ++j) t += q->Q[i * n + j] * q->lam[j] * z[j];
        g[i] = t;
    }
    return f;
}

/* ------------------------------------------------------------------ drivers */
typedef double (*fg_fn)(void *ctx, const double *x, size_t n, double *g);

static double fg_rosen(void *ctx, const double *x, size_t n, double *g) { (void)ctx; return rosen(x, n, g); }
static double fg_quad(void *ctx, const double *x, size_t n, double *g) { (void)n; return quad_f((const quad_t *)ctx, x, g); }

typedef struct { size_t asks, value_only, grad_only, both; } req_stats;

static int run_grad(hyq_grad_opt *o, size_t n, fg_fn fn, void *ctx, size_t cap, req_stats *st) {
    double g[64];
    size_t it;
    for (it = 0; it < cap; ++it) {
        const double *x = NULL;
        int32_t nv = 0, ng = 0;
        double f;
        int rc = o->ask(o->self, &x, &nv, &ng);
        if (rc == HYQ_DONE) return HYQ_DONE;
        if (rc != HYQ_NEED_DATA) return rc;
        f = fn(ctx, x, n, g);
        if (st) { st->asks++; if (nv && ng) st->both++; else if (nv) st->value_only++; else st->grad_only++; }
        rc = o->tell(o->self, nv ? f : NAN, 0.0, ng ? g : NULL, NULL);
        if (rc != HYQ_OK) return rc;
    }
    return HYQ_E_BUDGET;
}

static size_t lb_iters(hyq_grad_opt *o) {
    unsigned long it = 0, ev = 0;
    const char *e = o->error(o->self), *p = strstr(e, "(iters ");
    if (p && sscanf(p, "(iters %lu, evals %lu)", &it, &ev) == 2) return (size_t)it;
    return (size_t)-1;
}

typedef double (*f_fn)(void *ctx, const double *x, size_t n);
typedef struct { size_t batches, ones, evals; } batch_stats;

static int run_opt(hyq_opt *o, size_t n, f_fn fn, void *ctx, size_t cap, batch_stats *st) {
    double vals[256];
    size_t it, i;
    for (it = 0; it < cap; ++it) {
        size_t np = 0;
        const double *pts = NULL;
        int rc = o->ask(o->self, &np, &pts);
        if (rc == HYQ_DONE) return HYQ_DONE;
        if (rc != HYQ_NEED_DATA) return rc;
        if (np > 256) return HYQ_E_ARG;
        for (i = 0; i < np; ++i) vals[i] = fn(ctx, pts + i * n, n);
        if (st) { st->batches++; st->evals += np; if (np == 1) st->ones++; }
        rc = o->tell(o->self, vals, NULL);
        if (rc != HYQ_OK) return rc;
    }
    return HYQ_E_BUDGET;
}

static double f_rosen(void *ctx, const double *x, size_t n) { (void)ctx; return rosen(x, n, NULL); }

/* ================================================================== gate 1: L-BFGS / L-BFGS-B */
static void gate1(void) {
    hyq_lbfgs_options o;
    hyq_grad_opt *op;
    double x0[10], xb[10], fb, one[10];
    size_t i, it;
    int rc;
    printf("[gate 1] L-BFGS / L-BFGS-B\n");
    for (i = 0; i < 10; ++i) { x0[i] = (i % 2 == 0) ? -1.2 : 1.0; one[i] = 1.0; }
    hyq_lbfgs_options_init(&o);
    o.grad_tol = 1e-13;
    o.max_iters = 80;
    o.memory = 20;
    op = hyq_lbfgs_new(10, x0, &o);
    rc = run_grad(op, 10, fg_rosen, NULL, 100000, NULL);
    op->best(op->self, xb, &fb);
    it = lb_iters(op);
    CHECK(rc == HYQ_DONE && dist2(xb, one, 10) < 1e-11 && it <= 80,
          "10D Rosenbrock (x0 = -1.2, 1, ..., memory 20, max_iters 80): ||x - 1||_2 = %.3e in %lu iters (%s)",
          dist2(xb, one, 10), (unsigned long)it, op->error(op->self));
    op->destroy(op->self);
    o.memory = 10; o.max_iters = 1000; /* disclosure: default memory */
    op = hyq_lbfgs_new(10, x0, &o);
    run_grad(op, 10, fg_rosen, NULL, 100000, NULL);
    op->best(op->self, xb, &fb);
    printf("    (memory 10, default: ||x - 1||_2 = %.3e, %s)\n", dist2(xb, one, 10), op->error(op->self));
    op->destroy(op->self);

    {   /* box-constrained: x_8 <= 1.0 (upper) and x_9 >= 1.3 (lower) active, all others in [-3, 3].
           Analytic optimum: f >= 100 (1.3 - x_8^2)^2 >= 9 for |x_8| <= 1, equality only at
           x* = (1, ..., 1, 1.0, 1.3) (x_8 < -1 costs >= 100 (x_8 - x_7^2)^2 >= 130). KKT: dF/dx_8 = -120 <= 0,
           dF/dx_9 = +60 >= 0. */
        double lo[10], hi[10], g[10], xs[10], z0[10];
        hyq_lbfgs_options ob;
        for (i = 0; i < 10; ++i) { lo[i] = -3.0; hi[i] = 3.0; xs[i] = 1.0; z0[i] = 0.0; }
        hi[8] = 1.0; lo[9] = 1.3; xs[9] = 1.3;
        hyq_lbfgs_options_init(&ob);
        ob.grad_tol = 1e-13; ob.max_iters = 500; ob.lower = lo; ob.upper = hi;
        op = hyq_lbfgs_new(10, z0, &ob);
        rc = run_grad(op, 10, fg_rosen, NULL, 100000, NULL);
        op->best(op->self, xb, &fb);
        rosen(xb, 10, g);
        CHECK(rc == HYQ_DONE && dist2(xb, xs, 10) < 1e-10 && xb[8] == 1.0 && xb[9] == 1.3 && g[8] <= 0.0 && g[9] >= 0.0 &&
              fabs(fb - 9.0) < 1e-12,
              "10D box Rosenbrock from 0: ||x - x*||_2 = %.3e, f - 9 = %.2e, x8 = %.17g (upper, dF %.4g), x9 = %.17g (lower, dF %.4g) (%s)",
              dist2(xb, xs, 10), fb - 9.0, xb[8], g[8], xb[9], g[9], op->error(op->self));
        op->destroy(op->self);
        op = hyq_lbfgs_new(10, x0, &ob); /* disclosure: the alternating start reaches another KKT point */
        run_grad(op, 10, fg_rosen, NULL, 100000, NULL);
        op->best(op->self, xb, &fb);
        printf("    (from (-1.2, 1, ...): local KKT point f = %.6f, x8 = %.4f; %s)\n", fb, xb[8], op->error(op->self));
        op->destroy(op->self);
    }
    {   /* rotated ellipsoid kappa = 1e4 */
        quad_t q;
        double z[10];
        quad_init(&q, 10, 1e4, 11);
        hyq_lbfgs_options_init(&o);
        o.grad_tol = 1e-12; o.max_iters = 1000;
        for (i = 0; i < 10; ++i) z[i] = 0.0;
        op = hyq_lbfgs_new(10, z, &o);
        rc = run_grad(op, 10, fg_quad, &q, 100000, NULL);
        op->best(op->self, xb, &fb);
        CHECK(rc == HYQ_DONE && dist2(xb, q.c, 10) < 1e-10, "rotated ellipsoid kappa = 1e4: ||x - x*||_2 = %.3e (%s)",
              dist2(xb, q.c, 10), op->error(op->self));
        op->destroy(op->self);
    }
    {   /* Armijo mode: (value, grad) first trial, value-only backtracks, gradient-only acceptance */
        req_stats st;
        memset(&st, 0, sizeof(st));
        hyq_lbfgs_options_init(&o);
        o.line_search = HYQ_LS_ARMIJO; o.grad_tol = 1e-10; o.max_iters = 2000;
        op = hyq_lbfgs_new(10, x0, &o);
        rc = run_grad(op, 10, fg_rosen, NULL, 100000, &st);
        op->best(op->self, xb, &fb);
        CHECK(rc == HYQ_DONE && dist2(xb, one, 10) < 1e-8 && st.value_only > 0 && st.grad_only > 0,
              "Armijo L-BFGS 10D Rosenbrock: ||x - 1|| = %.3e; requests (1,1) %lu, (1,0) %lu, (0,1) %lu",
              dist2(xb, one, 10), (unsigned long)st.both, (unsigned long)st.value_only, (unsigned long)st.grad_only);
        op->destroy(op->self);
    }
}

/* ================================================================== gate 2: first-order + FD bridge */
static void grad_test(const double *x, size_t n, double *g) { /* smooth non-quadratic */
    size_t j;
    for (j = 0; j < n; ++j) g[j] = (1.0 + 0.5 * (double)j) * (x[j] - 0.3 * (double)j) + 0.2 * sin(3.0 * x[j]);
}
static double fg_test(void *ctx, const double *x, size_t n, double *g) {
    size_t j;
    double f = 0.0;
    (void)ctx;
    grad_test(x, n, g);
    for (j = 0; j < n; ++j) f += 0.5 * (1.0 + 0.5 * (double)j) * (x[j] - 0.3 * (double)j) * (x[j] - 0.3 * (double)j) - (0.2 / 3.0) * cos(3.0 * x[j]);
    return f;
}

/* independent reference implementations of the documented update rules */
typedef struct { int adam, ams, nest, sched; double lr, b1, b2, eps, wd, clip, mu, lr_min; size_t T; } ref_cfg;

static double ref_lr(const ref_cfg *c, size_t t) {
    if (c->sched == HYQ_LR_COSINE) return c->lr_min + 0.5 * (c->lr - c->lr_min) * (1.0 + cos(3.14159265358979323846 * (double)(t < c->T ? t : c->T) / (double)c->T));
    if (c->sched == HYQ_LR_INV_SQRT) return c->lr / sqrt(1.0 + (double)t);
    return c->lr;
}

static void ref_run(const ref_cfg *c, size_t n, const double *x0, size_t steps, double *x) {
    double m[8] = {0}, v[8] = {0}, vm[8] = {0}, g[8];
    size_t t, j;
    memcpy(x, x0, n * sizeof(double));
    for (t = 0; t < steps; ++t) {
        double nrm = 0.0, sc = 1.0;
        const double lr = ref_lr(c, t);
        grad_test(x, n, g);
        for (j = 0; j < n; ++j) nrm += g[j] * g[j];
        nrm = sqrt(nrm);
        if (c->clip > 0.0 && nrm > c->clip) sc = c->clip / nrm;
        for (j = 0; j < n; ++j) g[j] *= sc;
        for (j = 0; j < n; ++j) {
            if (c->adam) {
                double vh;
                m[j] = c->b1 * m[j] + (1.0 - c->b1) * g[j];
                v[j] = c->b2 * v[j] + (1.0 - c->b2) * g[j] * g[j];
                vm[j] = vm[j] > v[j] ? vm[j] : v[j];
                vh = (c->ams ? vm[j] : v[j]) / (1.0 - pow(c->b2, (double)(t + 1)));
                x[j] = x[j] - lr * ((m[j] / (1.0 - pow(c->b1, (double)(t + 1)))) / (sqrt(vh) + c->eps) + c->wd * x[j]);
            } else {
                m[j] = c->mu * m[j] + g[j];
                x[j] = x[j] - lr * (c->nest ? g[j] + c->mu * m[j] : m[j]);
            }
        }
    }
}

/* spy inner optimizer: scripted requests, records what it is told */
typedef struct {
    hyq_grad_opt base;
    size_t n, step, nsteps;
    int32_t script[8][2];
    double x[8], told_v, told_vv, g[8], gv[8];
    int told_grad_null, told_gvar_null;
} spy_t;
static int spy_ask(void *self, const double **x, int32_t *nv, int32_t *ng) {
    spy_t *s = (spy_t *)self;
    if (s->step >= s->nsteps) { *x = NULL; *nv = *ng = 0; return HYQ_DONE; }
    *x = s->x; *nv = s->script[s->step][0]; *ng = s->script[s->step][1];
    return HYQ_NEED_DATA;
}
static int spy_tell(void *self, double v, double vv, const double *g, const double *gv) {
    spy_t *s = (spy_t *)self;
    s->told_v = v; s->told_vv = vv;
    s->told_grad_null = g == NULL; s->told_gvar_null = gv == NULL;
    if (g) memcpy(s->g, g, s->n * sizeof(double));
    if (gv) memcpy(s->gv, gv, s->n * sizeof(double));
    s->step++;
    return HYQ_OK;
}
static int spy_best(void *self, double *x, double *v) { spy_t *s = (spy_t *)self; memcpy(x, s->x, s->n * sizeof(double)); *v = 0.0; return HYQ_OK; }
static const char *spy_error(void *self) { (void)self; return "spy"; }
static void spy_destroy(void *self) { (void)self; }
static void spy_init(spy_t *s, size_t n) {
    size_t j;
    memset(s, 0, sizeof(*s));
    s->n = n;
    for (j = 0; j < n; ++j) s->x[j] = 0.25 * (double)j - 0.5; /* dyadic */
    s->base.abi = HYQ_ABI; s->base.self = s; s->base.ask = spy_ask; s->base.tell = spy_tell;
    s->base.best = spy_best; s->base.error = spy_error; s->base.destroy = spy_destroy;
}

static void gate2(void) {
    const size_t n = 5, steps = 300;
    double x0[5] = {1.0, -0.7, 2.0, 0.4, -1.5}, xr[5], xo[8], fb;
    hyq_adam_options ao;
    hyq_sgd_options so;
    hyq_grad_opt *op;
    ref_cfg c;
    size_t i;
    struct { const char *name; int adam, ams, nest, sched; double wd, clip, mu; } cases[] = {
        {"Adam", 1, 0, 0, HYQ_LR_CONSTANT, 0.0, 0.0, 0.0},
        {"AMSGrad", 1, 1, 0, HYQ_LR_CONSTANT, 0.0, 0.0, 0.0},
        {"AdamW + cosine + clip", 1, 0, 0, HYQ_LR_COSINE, 0.01, 0.5, 0.0},
        {"AMSGrad + inv_sqrt", 1, 1, 0, HYQ_LR_INV_SQRT, 0.0, 0.0, 0.0},
        {"SGD momentum 0.9", 0, 0, 0, HYQ_LR_CONSTANT, 0.0, 0.0, 0.9},
        {"SGD Nesterov 0.9 + clip", 0, 0, 1, HYQ_LR_CONSTANT, 0.0, 1.0, 0.9},
        {"SGD plain + cosine", 0, 0, 0, HYQ_LR_COSINE, 0.0, 0.0, 0.0},
    };
    printf("[gate 2] first-order optimizers + FD bridge\n");
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        double rel;
        memset(&c, 0, sizeof(c));
        c.adam = cases[i].adam; c.ams = cases[i].ams; c.nest = cases[i].nest; c.sched = cases[i].sched;
        c.wd = cases[i].wd; c.clip = cases[i].clip; c.mu = cases[i].mu;
        c.lr = c.adam ? 0.05 : 0.02; c.b1 = 0.9; c.b2 = 0.999; c.eps = 1e-8; c.lr_min = 0.001; c.T = 200;
        if (c.adam) {
            hyq_adam_options_init(&ao);
            ao.max_iters = steps; ao.lr = c.lr; ao.amsgrad = c.ams; ao.weight_decay = c.wd; ao.max_grad_norm = c.clip;
            ao.lr_schedule = c.sched; ao.schedule_steps = c.T; ao.lr_min = c.lr_min; ao.track_value = 0;
            op = hyq_adam_new(n, x0, &ao);
        } else {
            hyq_sgd_options_init(&so);
            so.max_iters = steps; so.lr = c.lr; so.momentum = c.mu; so.nesterov = c.nest; so.max_grad_norm = c.clip;
            so.lr_schedule = c.sched; so.schedule_steps = c.T; so.lr_min = c.lr_min; so.track_value = 0;
            op = hyq_sgd_new(n, x0, &so);
        }
        run_grad(op, n, fg_test, NULL, steps + 10, NULL);
        op->best(op->self, xo, &fb);
        ref_run(&c, n, x0, steps, xr);
        rel = max_abs_diff(xo, xr, n);
        CHECK(op && rel < 1e-14 && isnan(fb), "%-24s vs reference after %lu steps: max |dx| = %.3e", cases[i].name,
              (unsigned long)steps, rel);
        op->destroy(op->self);
    }
    {   /* noisy quadratic, sigma = 0.05: SNR damping vs undamped SGD (same noise stream) */
        double var[3];
        const double snrs[3] = {0.0, 1.0, 4.0};
        int pass;
        for (pass = 0; pass < 3; ++pass) {
            const size_t nn = 4, T = 6000, burn = 1000;
            double x[4] = {1.0, 1.0, 1.0, 1.0}, acc = 0.0, gvv[4];
            rng_t r;
            size_t t, j;
            hyq_sgd_options_init(&so);
            so.max_iters = T; so.lr = 0.1; so.track_value = 0; so.snr_damping = snrs[pass];
            op = hyq_sgd_new(nn, x, &so);
            r.s = 777;
            for (j = 0; j < nn; ++j) gvv[j] = 0.05 * 0.05;
            for (t = 0; t < T; ++t) {
                const double *xp; int32_t nv, ng; double g[4];
                op->ask(op->self, &xp, &nv, &ng);
                for (j = 0; j < nn; ++j) g[j] = xp[j] + 0.05 * rng_gauss(&r);
                if (t >= burn) for (j = 0; j < nn; ++j) acc += xp[j] * xp[j];
                op->tell(op->self, NAN, 0.0, g, gvv);
            }
            var[pass] = acc / (double)((T - burn) * nn);
            op->destroy(op->self);
        }
        CHECK(var[0] >= 2.0 * var[2], "noisy quadratic sigma 0.05, SGD lr 0.1: stationary E[x^2] undamped %.3e vs snr_damping 4 %.3e (%.2fx; snr_damping 1: %.3e, %.2fx)",
              var[0], var[2], var[0] / var[2], var[1], var[0] / var[1]);
    }
    {   /* FD bridge: batch shapes and variance propagation */
        spy_t sp;
        hyq_fd_options fo;
        hyq_opt *fd;
        size_t np, j, k;
        const double *pts;
        double vals[32], vv[32];
        const double h = 1.0 / 1024.0;
        int ok_shape = 1, ok_var = 1, ok_grad = 1;
        double worst_var = 0.0;
        spy_init(&sp, 5);
        sp.nsteps = 3;
        sp.script[0][0] = 1; sp.script[0][1] = 1;
        sp.script[1][0] = 0; sp.script[1][1] = 1;
        sp.script[2][0] = 1; sp.script[2][1] = 0;
        hyq_fd_options_init(&fo);
        fo.step = h;
        fd = hyq_fd_grad_opt_new(5, &sp.base, &fo);
        for (k = 0; k < 3; ++k) {
            const size_t want = k == 0 ? 11 : k == 1 ? 10 : 1;
            fd->ask(fd->self, &np, &pts);
            if (np != want) ok_shape = 0;
            for (j = 0; j < np; ++j) {
                vals[j] = fg_test(NULL, pts + j * 5, 5, xr) + 0.0 * (double)j; /* xr: scratch gradient */
                vv[j] = 1e-3 * (double)(j + 1);
            }
            fd->tell(fd->self, vals, vv);
            if (k < 2) {
                const size_t off = k == 0 ? 1 : 0;
                for (j = 0; j < 5; ++j) {
                    const double expv = (vv[off + 2 * j] + vv[off + 2 * j + 1]) / (4.0 * h * h);
                    const double rel = fabs(sp.gv[j] - expv) / expv;
                    if (rel > worst_var) worst_var = rel;
                    if (!(rel < 1e-14)) ok_var = 0;
                    if (!(fabs(sp.g[j] - (vals[off + 2 * j] - vals[off + 2 * j + 1]) / (2.0 * h)) <= 1e-12)) ok_grad = 0;
                }
                if (k == 0 && !(sp.told_v == vals[0] && sp.told_vv == vv[0])) ok_shape = 0;
            } else if (!(sp.told_grad_null && sp.told_v == vals[0])) {
                ok_shape = 0;
            }
        }
        CHECK(ok_shape, "FD central: (1,1) -> 2n+1 = 11 points, (0,1) -> 2n = 10, need_grad == 0 -> exactly 1 point");
        CHECK(ok_var && ok_grad, "FD central variance (Var+ + Var-)/(4h^2): worst rel err %.3e (h = 2^-10)", worst_var);
        fd->destroy(fd->self);
        /* forward mode */
        spy_init(&sp, 5);
        sp.nsteps = 1; sp.script[0][0] = 0; sp.script[0][1] = 1;
        fo.mode = HYQ_FD_FORWARD;
        fd = hyq_fd_grad_opt_new(5, &sp.base, &fo);
        fd->ask(fd->self, &np, &pts);
        for (j = 0; j < np; ++j) { vals[j] = fg_test(NULL, pts + j * 5, 5, xr); vv[j] = 2e-3 * (double)(j + 1); }
        fd->tell(fd->self, vals, vv);
        worst_var = 0.0;
        for (j = 0; j < 5; ++j) {
            const double expv = (vv[1 + j] + vv[0]) / (h * h), rel = fabs(sp.gv[j] - expv) / expv;
            if (rel > worst_var) worst_var = rel;
        }
        CHECK(np == 6 && worst_var < 1e-14, "FD forward: n+1 = %lu points, variance (Var+ + Var0)/h^2 worst rel err %.3e",
              (unsigned long)np, worst_var);
        fd->destroy(fd->self);
    }
    {   /* FD bridge driving Armijo L-BFGS: value-only backtracks become 1-point batches */
        hyq_lbfgs_options lo;
        hyq_fd_options fo;
        hyq_grad_opt *in;
        hyq_opt *fd;
        batch_stats bs;
        double z[4] = {-1.2, 1.0, -1.2, 1.0}, one[4] = {1, 1, 1, 1};
        int rc;
        hyq_lbfgs_options_init(&lo);
        lo.line_search = HYQ_LS_ARMIJO; lo.grad_tol = 1e-6;
        in = hyq_lbfgs_new(4, z, &lo);
        hyq_fd_options_init(&fo);
        fo.step = 1e-6; fo.owns_inner = 1;
        fd = hyq_fd_grad_opt_new(4, in, &fo);
        memset(&bs, 0, sizeof(bs));
        rc = run_opt(fd, 4, f_rosen, NULL, 100000, &bs);
        fd->best(fd->self, xo, &fb);
        CHECK(rc == HYQ_DONE && bs.ones > 0 && dist2(xo, one, 4) < 1e-5,
              "FD(central) + Armijo L-BFGS 4D Rosenbrock: ||x - 1|| = %.3e, %lu batches, %lu single-point (value-only) batches",
              dist2(xo, one, 4), (unsigned long)bs.batches, (unsigned long)bs.ones);
        fd->destroy(fd->self); /* owns_inner: frees the L-BFGS too (LSan checks) */
    }
}

/* ================================================================== gate 3: 2-SPSA / Powell / Nelder-Mead */
typedef struct { quad_t q; rng_t r; double sigma; } noisy_t;
static double f_noisy(void *ctx, const double *x, size_t n) {
    noisy_t *z = (noisy_t *)ctx;
    (void)n;
    return quad_f(&z->q, x, NULL) + z->sigma * rng_gauss(&z->r);
}

static int cmp_d(const void *a, const void *b) {
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

#define NSEED 11
static double bowl_run(int second, double a, uint64_t seed, size_t n, double *theta_out) {
    noisy_t z;
    hyq_opt *op;
    double x0[16], xb[16], fb;
    size_t i;
    quad_init(&z.q, n, 100.0, 5);
    for (i = 0; i < n; ++i) z.q.c[i] = 0.0;
    for (i = 0; i < n; ++i) x0[i] = 1.0;
    z.r.s = 1000 + seed;
    z.sigma = 0.01;
    if (second) {
        hyq_spsa2_options o;
        hyq_spsa2_options_init(&o);
        o.max_evals = 1000; o.a = a; o.seed = seed; o.A = 10.0; o.max_step_norm = 1.0;
        op = hyq_spsa2_new(n, x0, &o);
    } else {
        hyq_spsa_options o;
        hyq_spsa_options_init(&o);
        o.max_evals = 1000; o.a = a; o.seed = seed;
        op = hyq_spsa_new(n, x0, &o);
    }
    run_opt(op, n, f_noisy, &z, 100000, NULL);
    op->best(op->self, xb, &fb);
    if (theta_out) memcpy(theta_out, xb, n * sizeof(double));
    op->destroy(op->self);
    return quad_f(&z.q, xb, NULL);
}

static void gate3(void) {
    const size_t n = 6;
    const double grid1[] = {0.005, 0.01, 0.02, 0.04, 0.08, 0.16, 0.32}, grid2[] = {0.25, 0.5, 1.0, 2.0, 4.0};
    double best1 = INFINITY, best2 = INFINITY, a1 = 0.0, a2 = 0.0, r[NSEED];
    size_t gi, s;
    printf("[gate 3] 2-SPSA / Powell / Nelder-Mead\n");
    for (gi = 0; gi < sizeof(grid1) / sizeof(grid1[0]); ++gi) {
        for (s = 0; s < NSEED; ++s) r[s] = bowl_run(0, grid1[gi], s + 1, n, NULL);
        qsort(r, NSEED, sizeof(double), cmp_d);
        printf("    1-SPSA a = %.4g: median residual %.3e\n", grid1[gi], r[NSEED / 2]);
        if (r[NSEED / 2] < best1) { best1 = r[NSEED / 2]; a1 = grid1[gi]; }
    }
    for (gi = 0; gi < sizeof(grid2) / sizeof(grid2[0]); ++gi) {
        for (s = 0; s < NSEED; ++s) r[s] = bowl_run(1, grid2[gi], s + 1, n, NULL);
        qsort(r, NSEED, sizeof(double), cmp_d);
        printf("    2-SPSA a = %.4g: median residual %.3e\n", grid2[gi], r[NSEED / 2]);
        if (r[NSEED / 2] < best2) { best2 = r[NSEED / 2]; a2 = grid2[gi]; }
    }
    CHECK(best1 >= 3.0 * best2,
          "kappa = 100 noisy bowl (n = 6, sigma = 0.01, 1000 evals, %d seeds, both a grid-tuned): 1-SPSA (a = %.4g) median %.3e vs 2-SPSA (a = %.2g) %.3e: %.1fx",
          NSEED, a1, best1, a2, best2, best1 / best2);
    {   /* bitwise determinism */
        double t1[16], t2[16], t3[16];
        bowl_run(1, 0.5, 42, n, t1);
        bowl_run(1, 0.5, 42, n, t2);
        bowl_run(1, 0.5, 43, n, t3);
        CHECK(memcmp(t1, t2, n * sizeof(double)) == 0 && memcmp(t1, t3, n * sizeof(double)) != 0,
              "2-SPSA SplitMix64 seed determinism: seed 42 twice bitwise identical, seed 43 differs");
    }
    {
        double x0[8], one[8], xb[8], fb;
        hyq_powell_options po;
        hyq_nelder_mead_options no;
        hyq_opt *op;
        batch_stats bs;
        int rc;
        size_t i;
        for (i = 0; i < 8; ++i) { x0[i] = (i % 2 == 0) ? -1.2 : 1.0; one[i] = 1.0; }
        hyq_powell_options_init(&po);
        po.max_evals = 200000; po.ftol = 1e-15;
        op = hyq_powell_new(8, x0, &po);
        memset(&bs, 0, sizeof(bs));
        rc = run_opt(op, 8, f_rosen, NULL, 1000000, &bs);
        op->best(op->self, xb, &fb);
        CHECK(rc == HYQ_DONE && dist2(xb, one, 8) < 1e-7 && bs.evals < po.max_evals, "Powell 8D Rosenbrock: ||x - 1||_2 = %.3e, f = %.3e, %lu evals, converged before the budget (%s)",
              dist2(xb, one, 8), fb, (unsigned long)bs.evals, op->error(op->self));
        op->destroy(op->self);
        hyq_nelder_mead_options_init(&no);
        no.max_evals = 200000; no.ftol = 1e-16; no.xtol = 1e-11; no.initial_step = 0.5; no.restarts = 1;
        op = hyq_nelder_mead_new(8, x0, &no);
        memset(&bs, 0, sizeof(bs));
        rc = run_opt(op, 8, f_rosen, NULL, 1000000, &bs);
        op->best(op->self, xb, &fb);
        CHECK(rc == HYQ_DONE && dist2(xb, one, 8) < 1e-7, "Gao-Han Nelder-Mead 8D Rosenbrock (initial_step 0.5, 1 restart): ||x - 1||_2 = %.3e, f = %.3e, %lu evals in %lu batches (%s)",
              dist2(xb, one, 8), fb, (unsigned long)bs.evals, (unsigned long)bs.batches, op->error(op->self));
        op->destroy(op->self);
        hyq_nelder_mead_options_init(&no); /* disclosure: fminsearch-style 5% simplex from the same start */
        no.max_evals = 20000; no.ftol = 1e-16; no.xtol = 1e-11;
        op = hyq_nelder_mead_new(8, x0, &no);
        run_opt(op, 8, f_rosen, NULL, 1000000, NULL);
        op->best(op->self, xb, &fb);
        printf("    (5%% initial simplex: f = %.6f, ||x - 1||_2 = %.3f - the chained-Rosenbrock local minimum near (-1, 1, ..., 1))\n",
               fb, dist2(xb, one, 8));
        op->destroy(op->self);
    }
}

/* ================================================================== API hygiene */
static void hygiene(void) {
    double x0[3] = {0.5, -0.5, 1.0}, bad[3] = {0.5, NAN, 1.0}, xb[3], v;
    hyq_adam_options ao;
    hyq_sgd_options so;
    hyq_lbfgs_options lo;
    hyq_fd_options fo;
    hyq_spsa2_options s2;
    hyq_powell_options po;
    hyq_nelder_mead_options no;
    hyq_grad_opt *g;
    hyq_opt *o;
    const double *xp;
    int32_t nv, ng;
    size_t np;
    const double *pts;
    double gg[3] = {1, 2, 3}, vals[8];
    int rc;
    printf("[hygiene] API contracts\n");
    hyq_adam_options_init(&ao); ao.struct_size = sizeof(ao) + 1;
    hyq_sgd_options_init(&so); so.struct_size = 1;
    hyq_lbfgs_options_init(&lo); lo.struct_size = sizeof(lo) - 1;
    hyq_fd_options_init(&fo); fo.struct_size = 3;
    hyq_spsa2_options_init(&s2); s2.struct_size = 7;
    hyq_powell_options_init(&po); po.struct_size = 9;
    hyq_nelder_mead_options_init(&no); no.struct_size = 11;
    CHECK(!hyq_adam_new(3, x0, &ao) && !hyq_sgd_new(3, x0, &so) && !hyq_lbfgs_new(3, x0, &lo) &&
          !hyq_spsa2_new(3, x0, &s2) && !hyq_powell_new(3, x0, &po) && !hyq_nelder_mead_new(3, x0, &no),
          "struct_size not in {0, sizeof(T)} -> NULL for every constructor");
    {
        int ok = 1;
        hyq_adam_options_init(&ao); ao.struct_size = 0;
        g = hyq_adam_new(3, x0, &ao); ok &= g != NULL; if (g) g->destroy(g->self);
        g = hyq_adam_new(3, x0, NULL); ok &= g != NULL; if (g) g->destroy(g->self);
        g = hyq_lbfgs_new(3, x0, NULL); ok &= g != NULL; if (g) g->destroy(g->self);
        o = hyq_nelder_mead_new(3, x0, NULL); ok &= o != NULL; if (o) o->destroy(o->self);
        o = hyq_powell_new(3, x0, NULL); ok &= o != NULL; if (o) o->destroy(o->self);
        o = hyq_spsa2_new(3, x0, NULL); ok &= o != NULL; if (o) o->destroy(o->self);
        CHECK(ok, "struct_size == 0 and NULL opts (defaults) accepted");
    }
    CHECK(!hyq_adam_new(3, bad, NULL) && !hyq_lbfgs_new(0, x0, NULL) && !hyq_powell_new(3, NULL, NULL) &&
          !hyq_nelder_mead_new(3, bad, NULL) && !hyq_spsa2_new(3, bad, NULL) && !hyq_sgd_new(3, bad, NULL),
          "non-finite x0 / nparams 0 / NULL x0 -> NULL");
    {
        double l[3] = {0, 0, 0}, u[3] = {1, -1, 1}, un[3] = {1, NAN, 1};
        hyq_lbfgs_options_init(&lo); lo.lower = l; lo.upper = u;
        g = hyq_lbfgs_new(3, x0, &lo);
        CHECK(!g, "L-BFGS-B lower > upper -> NULL");
        lo.upper = un;
        g = hyq_lbfgs_new(3, x0, &lo);
        CHECK(!g, "L-BFGS-B NaN bound -> NULL");
        hyq_lbfgs_options_init(&lo); lo.c1 = 0.6;
        CHECK(!hyq_lbfgs_new(3, x0, &lo), "L-BFGS c1 >= 1/2 -> NULL");
        hyq_adam_options_init(&ao); ao.beta1 = 1.0;
        CHECK(!hyq_adam_new(3, x0, &ao), "Adam beta1 = 1 -> NULL");
        hyq_sgd_options_init(&so); so.nesterov = 1;
        CHECK(!hyq_sgd_new(3, x0, &so), "SGD Nesterov without momentum -> NULL");
    }
    g = hyq_adam_new(3, x0, NULL);
    rc = g->tell(g->self, 1.0, 0.0, gg, NULL);
    CHECK(rc == HYQ_E_ARG, "tell before ask -> HYQ_E_ARG (%s)", g->error(g->self));
    g->ask(g->self, &xp, &nv, &ng);
    rc = g->ask(g->self, &xp, &nv, &ng);
    CHECK(rc == HYQ_E_ARG, "double ask -> HYQ_E_ARG");
    gg[1] = INFINITY;
    rc = g->tell(g->self, 1.0, 0.0, gg, NULL);
    CHECK(rc == HYQ_E_NUMERIC, "non-finite gradient -> HYQ_E_NUMERIC (%s)", g->error(g->self));
    gg[1] = 2.0;
    rc = g->tell(g->self, 1.0, -1.0, gg, NULL);
    CHECK(rc == HYQ_E_NUMERIC, "negative value variance -> HYQ_E_NUMERIC");
    {
        double gvb[3] = {0, -1, 0};
        rc = g->tell(g->self, 1.0, 0.0, gg, gvb);
        CHECK(rc == HYQ_E_NUMERIC, "negative gradient variance -> HYQ_E_NUMERIC");
    }
    rc = g->tell(g->self, 1.0, 0.0, gg, NULL);
    CHECK(rc == HYQ_OK, "request stays outstanding after a rejected tell; a valid tell then succeeds");
    {
        double huge[3] = {1e200, 0, 0};
        g->ask(g->self, &xp, &nv, &ng);
        rc = g->tell(g->self, 1.0, 0.0, huge, NULL);
        g->best(g->self, xb, &v);
        CHECK(rc == HYQ_E_NUMERIC && isfinite(xb[0]), "Adam: g^2 overflow -> HYQ_E_NUMERIC, state unchanged (%s)", g->error(g->self));
    }
    CHECK(strcmp(g->error(NULL), "null optimizer") == 0, "error(NULL) guarded");
    {
        void (*destroy_fn)(void *) = g->destroy;
        destroy_fn(g->self);
        destroy_fn(NULL); /* no-op */
    }
    o = hyq_nelder_mead_new(3, x0, NULL);
    rc = o->ask(o->self, &np, &pts);
    CHECK(rc == HYQ_NEED_DATA && np == 4, "Nelder-Mead initial simplex is ONE batch of n + 1 = %lu points", (unsigned long)np);
    vals[0] = 1; vals[1] = NAN; vals[2] = 3; vals[3] = 4;
    rc = o->tell(o->self, vals, NULL);
    CHECK(rc == HYQ_E_NUMERIC, "Nelder-Mead non-finite value -> HYQ_E_NUMERIC");
    vals[1] = 2;
    rc = o->tell(o->self, vals, NULL);
    CHECK(rc == HYQ_OK, "Nelder-Mead accepts the corrected batch");
    o->destroy(o->self);
    o = hyq_spsa2_new(3, x0, NULL);
    rc = o->ask(o->self, &np, &pts);
    CHECK(rc == HYQ_NEED_DATA && np == 4, "2-SPSA asks one batch of 4 points");
    o->destroy(o->self);
    {   /* budgets end with HYQ_DONE */
        hyq_powell_options_init(&po); po.max_evals = 7;
        o = hyq_powell_new(3, x0, &po);
        rc = run_opt(o, 3, f_rosen, NULL, 1000, NULL);
        CHECK(rc == HYQ_DONE, "Powell stops with HYQ_DONE on max_evals (%s)", o->error(o->self));
        rc = o->ask(o->self, &np, &pts);
        CHECK(rc == HYQ_DONE && np == 0 && !pts, "ask after done -> HYQ_DONE, 0 points");
        o->destroy(o->self);
    }
    {   /* FD bridge: NULL / bad inner rejected; without owns_inner the caller keeps inner */
        hyq_grad_opt fake;
        memset(&fake, 0, sizeof(fake));
        CHECK(!hyq_fd_grad_opt_new(3, NULL, NULL) && !hyq_fd_grad_opt_new(3, &fake, NULL), "FD bridge rejects NULL / incomplete inner");
        g = hyq_adam_new(3, x0, NULL);
        o = hyq_fd_grad_opt_new(3, g, NULL);
        o->destroy(o->self);
        rc = g->ask(g->self, &xp, &nv, &ng);
        CHECK(rc == HYQ_NEED_DATA, "FD bridge without owns_inner leaves the inner optimizer alive");
        g->destroy(g->self);
    }
}

int main(void) {
    printf("hyq opt_ext (HYQ_ABI %d)\n", HYQ_ABI);
    gate1();
    gate2();
    gate3();
    hygiene();
    printf("test_opt_ext: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
