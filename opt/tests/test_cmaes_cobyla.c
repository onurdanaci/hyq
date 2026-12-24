/* opt/tests/test_cmaes_cobyla.c - r011 kill gate for hyq_cmaes_new / hyq_cobyla_new (pure C99). */
#include "hyq/opt.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_checks = 0;
static int g_fail = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t mix(uint64_t z) { z += 0x9e3779b97f4a7c15ULL; z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static uint64_t g_rng = 0x52303131ULL;
static double urand(void) { return (double)(mix(g_rng++) >> 11) / 9007199254740992.0; }
static double nrand(void) { const double u1 = (double)((mix(g_rng++) >> 11) + 1) / 9007199254740993.0, u2 = urand(); return sqrt(-2.0 * log(u1)) * cos(6.283185307179586 * u2); }

/* ------------------------------------------------------------------ test problems */
enum { P_ELLIPSOID, P_ROSEN, P_FLAT, P_SPHERE1 };
typedef struct { int kind; size_t n; double Q[64], xs[8], lam[8], scale; } prob;

static void make_rotation(double *Q, size_t n) { /* Gram-Schmidt of a Gaussian matrix */
    size_t i, j, k;
    for (i = 0; i < n * n; ++i) Q[i] = nrand();
    for (i = 0; i < n; ++i) {
        double nr = 0.0;
        for (k = 0; k < i; ++k) { double d = 0.0; for (j = 0; j < n; ++j) d += Q[i * n + j] * Q[k * n + j]; for (j = 0; j < n; ++j) Q[i * n + j] -= d * Q[k * n + j]; }
        for (j = 0; j < n; ++j) nr += Q[i * n + j] * Q[i * n + j];
        nr = sqrt(nr); for (j = 0; j < n; ++j) Q[i * n + j] /= nr;
    }
}
static prob ellipsoid(size_t n, double kappa) {
    prob p; size_t i; memset(&p, 0, sizeof(p)); p.kind = P_ELLIPSOID; p.n = n; p.scale = 1.0;
    make_rotation(p.Q, n);
    for (i = 0; i < n; ++i) { p.xs[i] = 2.0 * urand() - 1.0; p.lam[i] = pow(kappa, (double)i / (double)(n - 1)); }
    return p;
}
static double feval(const prob *p, const double *x) {
    size_t i, j; double f = 0.0;
    if (p->kind == P_ELLIPSOID) for (i = 0; i < p->n; ++i) { double y = 0.0; for (j = 0; j < p->n; ++j) y += p->Q[i * p->n + j] * (x[j] - p->xs[j]); f += p->lam[i] * y * y; }
    else if (p->kind == P_ROSEN) for (i = 0; i + 1 < p->n; ++i) { const double a = x[i + 1] - x[i] * x[i], b = 1.0 - x[i]; f += 100.0 * a * a + b * b; }
    else if (p->kind == P_FLAT) f = 3.0;
    else f = (x[0] - 0.3) * (x[0] - 0.3);
    return f * p->scale;
}

/* ------------------------------------------------------------------ generic ask/tell driver */
typedef struct { int rc; size_t evals, asks; double best, xbest[8]; uint64_t hash; size_t first_batch; } run_r;
static uint64_t hash_pts(uint64_t h, const double *x, size_t cnt) { size_t i; for (i = 0; i < cnt; ++i) { uint64_t u; memcpy(&u, &x[i], 8); h = mix(h ^ u); } return h; }
static run_r drive(hyq_opt *o, const prob *p) {
    run_r r; static double vals[4096]; size_t np, i; const double *pts;
    memset(&r, 0, sizeof(r)); r.hash = 0x1234ULL; r.rc = -99;
    if (!o) return r;
    for (;;) {
        int rc = o->ask(o->self, &np, &pts);
        if (rc == HYQ_DONE) { r.rc = HYQ_OK; break; }
        if (rc != HYQ_NEED_DATA || np == 0 || np > 4096) { r.rc = rc < 0 ? rc : -98; break; }
        if (r.asks++ == 0) r.first_batch = np;
        r.hash = hash_pts(r.hash, pts, np * p->n);
        for (i = 0; i < np; ++i) vals[i] = feval(p, pts + i * p->n);
        rc = o->tell(o->self, vals, NULL);
        if (rc != HYQ_OK) { r.rc = rc; break; }
        r.evals += np;
    }
    if (o->best(o->self, r.xbest, &r.best) != HYQ_OK) r.rc = -97;
    else r.best /= p->scale;
    o->destroy(o->self);
    return r;
}
static run_r run_cmaes(const prob *p, const double *x0, size_t maxe, double sigma0, double tol, uint64_t seed, size_t pop) {
    hyq_cmaes_options o; hyq_cmaes_options_init(&o); o.max_evals = maxe; o.sigma0 = sigma0; o.tol = tol; o.seed = seed; o.pop_size = pop;
    return drive(hyq_cmaes_new(p->n, x0, &o), p);
}
static run_r run_cobyla(const prob *p, const double *x0, size_t maxe, double rhobeg, double rhoend) {
    hyq_cobyla_options o; hyq_cobyla_options_init(&o); o.max_evals = maxe; o.rhobeg = rhobeg; o.rhoend = rhoend;
    return drive(hyq_cobyla_new(p->n, x0, &o), p);
}
static run_r run_spsa(const prob *p, const double *x0, size_t maxe, uint64_t seed, double a) {
    hyq_spsa_options o; hyq_spsa_options_init(&o); o.max_evals = maxe; o.seed = seed; if (a > 0.0) o.a = a;
    return drive(hyq_spsa_new(p->n, x0, &o), p);
}
/* equal-budget SPSA control: defaults plus a gain sweep a in {1e-1 .. 1e-6}; the best final value is the control
   (the defaults alone diverge on kappa = 1e4, which would make the comparison meaningless) */
static run_r best_spsa(const prob *p, const double *x0, size_t maxe, uint64_t seed, double *a_best) {
    static const double as[9] = {0.0, 1e-1, 1e-2, 1e-3, 3e-4, 1e-4, 3e-5, 1e-5, 1e-6}; run_r b; int t;
    memset(&b, 0, sizeof(b)); b.best = HUGE_VAL; b.rc = -99;
    for (t = 0; t < 9; ++t) { run_r r = run_spsa(p, x0, maxe, seed, as[t]); if (r.rc == HYQ_OK && r.best < b.best) { b = r; *a_best = as[t]; } }
    return b;
}
static double random_search(const prob *p, const double *x0, size_t maxe, double box) { /* equal-budget uniform control */
    double x[8], best = HUGE_VAL; size_t e, j;
    for (e = 0; e < maxe; ++e) { double f; for (j = 0; j < p->n; ++j) x[j] = x0[j] + box * (2.0 * urand() - 1.0); f = feval(p, x); if (f < best) best = f; }
    return best / p->scale;
}
static double dist(const double *a, const double *b, size_t n) { double s = 0.0; size_t i; for (i = 0; i < n; ++i) s += (a[i] - b[i]) * (a[i] - b[i]); return sqrt(s); }

/* ------------------------------------------------------------------ validation and state machine */
static void test_validation(void) {
    const double x0[3] = {0.1, 0.2, 0.3}, xn[3] = {0.1, NAN, 0.3};
    hyq_cmaes_options c; hyq_cobyla_options b; hyq_opt *o;
#define NEWC(n, x) hyq_cmaes_new((n), (x), &c)
#define NEWB(n, x) hyq_cobyla_new((n), (x), &b)
#define EXPECT_NULL(expr, what) do { o = (expr); CHECK(o == NULL, "%s -> NULL", what); if (o) o->destroy(o->self); } while (0)
    hyq_cmaes_options_init(&c); hyq_cobyla_options_init(&b);
    CHECK(c.struct_size == sizeof(c) && c.max_evals == 1000 && c.pop_size == 0 && c.sigma0 == 0.3 && c.tol == 1e-8 && c.seed == 1, "cmaes defaults");
    CHECK(b.struct_size == sizeof(b) && b.max_evals == 1000 && b.rhobeg == 0.5 && b.rhoend == 1e-6, "cobyla defaults");
    hyq_cmaes_options_init(NULL); hyq_cobyla_options_init(NULL);
    EXPECT_NULL(hyq_cmaes_new(3, NULL, &c), "cmaes x0 NULL"); EXPECT_NULL(hyq_cmaes_new(3, x0, NULL), "cmaes opts NULL");
    c.struct_size = 8; EXPECT_NULL(NEWC(3, x0), "cmaes struct_size"); hyq_cmaes_options_init(&c);
    EXPECT_NULL(NEWC(0, x0), "cmaes n = 0"); EXPECT_NULL(NEWC(1025, x0), "cmaes n = 1025");
    c.max_evals = 1; EXPECT_NULL(NEWC(3, x0), "cmaes max_evals 1"); hyq_cmaes_options_init(&c);
    c.pop_size = 1; EXPECT_NULL(NEWC(3, x0), "cmaes pop_size 1"); hyq_cmaes_options_init(&c);
    c.pop_size = SIZE_MAX / 8; EXPECT_NULL(NEWC(3, x0), "cmaes pop_size overflow"); hyq_cmaes_options_init(&c);
    c.sigma0 = 0.0; EXPECT_NULL(NEWC(3, x0), "cmaes sigma0 0"); c.sigma0 = NAN; EXPECT_NULL(NEWC(3, x0), "cmaes sigma0 NaN"); c.sigma0 = INFINITY; EXPECT_NULL(NEWC(3, x0), "cmaes sigma0 Inf"); hyq_cmaes_options_init(&c);
    c.tol = -1e-9; EXPECT_NULL(NEWC(3, x0), "cmaes tol < 0"); c.tol = NAN; EXPECT_NULL(NEWC(3, x0), "cmaes tol NaN"); hyq_cmaes_options_init(&c);
    EXPECT_NULL(NEWC(3, xn), "cmaes x0 NaN");
    c.pop_size = 2; o = NEWC(3, x0); CHECK(o != NULL, "cmaes pop_size 2 accepted"); if (o) o->destroy(o->self); hyq_cmaes_options_init(&c);
    EXPECT_NULL(hyq_cobyla_new(3, NULL, &b), "cobyla x0 NULL"); EXPECT_NULL(hyq_cobyla_new(3, x0, NULL), "cobyla opts NULL");
    b.struct_size = 8; EXPECT_NULL(NEWB(3, x0), "cobyla struct_size"); hyq_cobyla_options_init(&b);
    EXPECT_NULL(NEWB(0, x0), "cobyla n = 0"); EXPECT_NULL(NEWB(1025, x0), "cobyla n = 1025");
    b.max_evals = 1; EXPECT_NULL(NEWB(3, x0), "cobyla max_evals 1"); hyq_cobyla_options_init(&b);
    b.rhoend = 1.0; EXPECT_NULL(NEWB(3, x0), "cobyla rhoend > rhobeg"); b.rhoend = 0.0; EXPECT_NULL(NEWB(3, x0), "cobyla rhoend 0"); hyq_cobyla_options_init(&b);
    b.rhobeg = NAN; EXPECT_NULL(NEWB(3, x0), "cobyla rhobeg NaN"); b.rhobeg = -0.5; EXPECT_NULL(NEWB(3, x0), "cobyla rhobeg < 0"); hyq_cobyla_options_init(&b);
    b.rhobeg = DBL_MAX; b.rhoend = 1.0; { const double xb[1] = {DBL_MAX}; EXPECT_NULL(NEWB(1, xb), "cobyla x0 + rhobeg overflows"); } hyq_cobyla_options_init(&b);
    EXPECT_NULL(NEWB(3, xn), "cobyla x0 NaN");
#undef NEWC
#undef NEWB
#undef EXPECT_NULL
}

static void test_state_machine(int which) {
    const char *nm = which ? "cobyla" : "cmaes";
    const double x0[3] = {0.4, -0.2, 0.1};
    hyq_cmaes_options c; hyq_cobyla_options b; hyq_opt *o; size_t np, np2, i; const double *pts, *pts2; double xb[3], vb, vals[16], bad[16];
    hyq_cmaes_options_init(&c); hyq_cobyla_options_init(&b); c.max_evals = 50; b.max_evals = 50;
    o = which ? hyq_cobyla_new(3, x0, &b) : hyq_cmaes_new(3, x0, &c);
    if (!o) { CHECK(0, "%s construct", nm); return; }
    CHECK(o->abi == HYQ_ABI && o->self != NULL, "%s abi / self", nm);
    CHECK(o->best(o->self, xb, &vb) == HYQ_E_ARG, "%s best() before tell -> E_ARG", nm);
    CHECK(o->tell(o->self, vals, NULL) == HYQ_E_ARG, "%s tell() before ask -> E_ARG", nm);
    CHECK(o->ask(o->self, NULL, &pts) == HYQ_E_ARG && o->ask(o->self, &np, NULL) == HYQ_E_ARG, "%s ask NULL outputs -> E_ARG", nm);
    CHECK(o->ask(o->self, &np, &pts) == HYQ_NEED_DATA && np == (which ? 1u : 7u), "%s first ask: %lu points", nm, (unsigned long)np);
    CHECK(o->ask(o->self, &np2, &pts2) == HYQ_NEED_DATA && np2 == np && pts2 == pts, "%s repeated ask re-issues the pending batch", nm);
    for (i = 0; i < np; ++i) { vals[i] = 1.0 + (double)i; bad[i] = vals[i]; }
    bad[np - 1] = NAN;
    CHECK(o->tell(o->self, bad, NULL) == HYQ_E_NUMERIC, "%s NaN value -> E_NUMERIC", nm);
    bad[np - 1] = vals[np - 1]; { double var[16]; for (i = 0; i < np; ++i) var[i] = 0.1; var[0] = -1.0; CHECK(o->tell(o->self, vals, var) == HYQ_E_NUMERIC, "%s negative variance -> E_NUMERIC", nm); var[0] = INFINITY; CHECK(o->tell(o->self, vals, var) == HYQ_E_NUMERIC, "%s Inf variance -> E_NUMERIC", nm); }
    CHECK(strlen(o->error(o->self)) > 0, "%s error() message", nm);
    CHECK(o->best(o->self, xb, &vb) == HYQ_E_ARG, "%s rejected tells leave no incumbent", nm);
    CHECK(o->tell(o->self, vals, NULL) == HYQ_OK, "%s valid tell after rejected ones", nm);
    CHECK(o->best(o->self, xb, &vb) == HYQ_OK && vb == 1.0 && memcmp(xb, pts, sizeof(xb)) == 0, "%s best = first point (value 1)", nm);
    CHECK(o->best(o->self, NULL, &vb) == HYQ_OK && o->best(o->self, xb, NULL) == HYQ_OK, "%s best() accepts a NULL output", nm);
    CHECK(o->tell(o->self, vals, NULL) == HYQ_E_ARG, "%s second tell without ask -> E_ARG", nm);
    o->destroy(o->self);
    { hyq_opt *z = which ? hyq_cobyla_new(3, x0, &b) : hyq_cmaes_new(3, x0, &c); if (z) { CHECK(z->error(NULL) != NULL && strlen(z->error(NULL)) > 0, "%s error(NULL) non-NULL", nm); z->destroy(NULL); z->destroy(z->self); } }
}

/* NaN tell in the middle of a run must not perturb the trajectory */
static void test_rejected_tell_trajectory(int which) {
    prob p = ellipsoid(4, 100.0); const double x0[4] = {0.0, 0.0, 0.0, 0.0};
    hyq_cmaes_options c; hyq_cobyla_options b; uint64_t h[2]; int pass;
    hyq_cmaes_options_init(&c); hyq_cobyla_options_init(&b); c.max_evals = 300; c.tol = 0.0; b.max_evals = 120;
    for (pass = 0; pass < 2; ++pass) {
        hyq_opt *o = which ? hyq_cobyla_new(4, x0, &b) : hyq_cmaes_new(4, x0, &c); size_t np, i, it = 0; const double *pts; double v[32];
        h[pass] = 0;
        while (o && o->ask(o->self, &np, &pts) == HYQ_NEED_DATA) {
            h[pass] = hash_pts(h[pass], pts, np * 4);
            for (i = 0; i < np; ++i) v[i] = feval(&p, pts + i * 4);
            if (pass == 1 && it % 3 == 1) { const double keep = v[0]; v[0] = NAN; if (o->tell(o->self, v, NULL) != HYQ_E_NUMERIC) h[pass] ^= 1; v[0] = keep; }
            if (o->tell(o->self, v, NULL) != HYQ_OK) { h[pass] ^= 2; break; }
            ++it;
        }
        if (o) o->destroy(o->self);
    }
    CHECK(h[0] == h[1] && h[0] != 0, "%s: interleaved rejected NaN tells leave the trajectory bitwise unchanged", which ? "cobyla" : "cmaes");
}

/* ------------------------------------------------------------------ re-strike 1 (03_polemos F1-F6 regressions) */
enum { R_SHIFTED_SPHERE, R_AT_1E12, R_L1, R_LINEAR, R_AXIS_ELLIPSOID };
static double rfun(int kind, const double *x, size_t n) {
    size_t i; double f = 0.0;
    for (i = 0; i < n; ++i) {
        if (kind == R_SHIFTED_SPHERE) f += (x[i] + 0.05) * (x[i] + 0.05);
        else if (kind == R_AT_1E12) f += (x[i] - 1e12) * (x[i] - 1e12);
        else if (kind == R_L1) f += fabs(x[i]);
        else if (kind == R_LINEAR) f += x[i];
        else f += pow(100.0, (double)i) * x[i] * x[i];
    }
    return f;
}
typedef struct { int rc; size_t evals; double best; } rr;
static rr rdrive(hyq_opt *o, int kind, size_t n) {
    rr r; size_t np, i; const double *pts; static double v[512];
    r.rc = -99; r.evals = 0; r.best = HUGE_VAL;
    if (!o) return r;
    for (;;) {
        int rc = o->ask(o->self, &np, &pts);
        if (rc == HYQ_DONE) { r.rc = HYQ_OK; break; }
        if (rc != HYQ_NEED_DATA || np > 512) { r.rc = rc; break; }
        for (i = 0; i < np; ++i) v[i] = rfun(kind, pts + i * n, n);
        if ((rc = o->tell(o->self, v, NULL)) != HYQ_OK) { r.rc = rc; break; }
        r.evals += np;
    }
    if (o->best(o->self, NULL, &r.best) != HYQ_OK) r.rc = -97;
    o->destroy(o->self);
    return r;
}
static void test_restrike1(void) {
    static double x0[64]; hyq_cobyla_options b; hyq_cmaes_options c; size_t n, i, np; rr r; const double *pts; hyq_opt *o;
    const size_t dims[3] = {17, 25, 50};
    for (i = 0; i < 3; ++i) { /* F1: no TR <-> GEOM cycle for 17 <= n <= 100 */
        n = dims[i]; memset(x0, 0, sizeof(x0));
        hyq_cobyla_options_init(&b); b.rhobeg = 1.0; b.rhoend = 1e-5; b.max_evals = 2000;
        r = rdrive(hyq_cobyla_new(n, x0, &b), R_SHIFTED_SPHERE, n);
        printf("cobyla shifted sphere %luD: f = %.3e in %lu evals (f(x0) = %.4f)\n", (unsigned long)n, r.best, (unsigned long)r.evals, 0.0025 * (double)n);
        CHECK(r.rc == HYQ_OK && r.best <= 1e-4, "F1: cobyla %luD shifted sphere reaches 1e-4 in 2000 evals (%.3e)", (unsigned long)n, r.best);
    }
    { /* F2a: x0 + rho == x0 below the resolution of |x0| = 1e12 => clean HYQ_DONE */
        const double xl[2] = {1e12, 1e12};
        hyq_cobyla_options_init(&b); b.max_evals = 1000;
        r = rdrive(hyq_cobyla_new(2, xl, &b), R_AT_1E12, 2);
        CHECK(r.rc == HYQ_OK && r.evals < 500 && r.best == 0.0, "F2a: x0 = 1e12 (ulp > rhoend) ends with HYQ_DONE in %lu evals", (unsigned long)r.evals);
    }
    { /* F2b: subnormal rhobeg = rhoend = 1e-310 (M^ stays O(1)) */
        hyq_cobyla_options_init(&b); b.rhobeg = 1e-310; b.rhoend = 1e-310; b.max_evals = 200; memset(x0, 0, sizeof(x0));
        r = rdrive(hyq_cobyla_new(2, x0, &b), R_L1, 2);
        CHECK(r.rc == HYQ_OK && r.evals < 100, "F2b: subnormal rhobeg 1e-310 terminates in %lu evals", (unsigned long)r.evals);
    }
    { /* F5: rhobeg = 2.5e-308 on a linear function: the TR step is a real descent step */
        hyq_cobyla_options_init(&b); b.rhobeg = 2.5e-308; b.rhoend = 2.5e-308; b.max_evals = 200; memset(x0, 0, sizeof(x0));
        r = rdrive(hyq_cobyla_new(25, x0, &b), R_LINEAR, 25);
        CHECK(r.rc == HYQ_OK && r.best < -1e-308, "F5: rhobeg 2.5e-308, 25D linear: descent to %.3e", r.best);
    }
    { /* F6: ask with NULL outputs sets error() text */
        const double z[2] = {0.0, 0.0};
        hyq_cobyla_options_init(&b); hyq_cmaes_options_init(&c);
        o = hyq_cobyla_new(2, z, &b);
        CHECK(o && o->ask(o->self, NULL, &pts) == HYQ_E_ARG && strstr(o->error(o->self), "NULL") != NULL, "F6: cobyla ask(NULL) -> E_ARG with error text");
        if (o) o->destroy(o->self);
        o = hyq_cmaes_new(2, z, &c);
        CHECK(o && o->ask(o->self, &np, NULL) == HYQ_E_ARG && strstr(o->error(o->self), "NULL") != NULL, "F6: cmaes ask(NULL) -> E_ARG with error text");
        if (o) o->destroy(o->self);
    }
    { /* F4: lazy eigen schedule in evaluations: with lambda = 400, (B, D) adapt every generation */
        double m0 = 0.0, m3 = 0.0, v0 = 0.0, v3 = 0.0; size_t g; static double v[400];
        hyq_cmaes_options_init(&c); c.pop_size = 400; c.max_evals = 4000; c.sigma0 = 0.5; c.tol = 0.0;
        for (i = 0; i < 4; ++i) x0[i] = 1.0;
        o = hyq_cmaes_new(4, x0, &c);
        for (g = 0; o && g < 9; ++g) {
            if (o->ask(o->self, &np, &pts) != HYQ_NEED_DATA) break;
            for (i = 0; i < np; ++i) v[i] = rfun(R_AXIS_ELLIPSOID, pts + i * 4, 4);
            if (o->tell(o->self, v, NULL) != HYQ_OK) break;
        }
        if (o && g == 9 && o->ask(o->self, &np, &pts) == HYQ_NEED_DATA && np == 400) {
            for (i = 0; i < np; ++i) { m0 += pts[i * 4]; m3 += pts[i * 4 + 3]; }
            m0 /= 400.0; m3 /= 400.0;
            for (i = 0; i < np; ++i) { v0 += (pts[i * 4] - m0) * (pts[i * 4] - m0); v3 += (pts[i * 4 + 3] - m3) * (pts[i * 4 + 3] - m3); }
            printf("cmaes lambda=400 axis ellipsoid (1, 1e2, 1e4, 1e6): gen-10 Var(x3)/Var(x0) = %.3e\n", v3 / v0);
            CHECK(v3 / v0 < 0.05, "F4: covariance adapts within 9 generations of lambda = 400 (Var ratio %.3e)", v3 / v0);
        } else CHECK(0, "F4: cmaes lambda = 400 run");
        if (o) o->destroy(o->self);
    }
}

int main(void) {
    test_validation();
    test_state_machine(0);
    test_state_machine(1);
    test_rejected_tell_trajectory(0);
    test_rejected_tell_trajectory(1);

    { /* CMA-ES rotated kappa = 1e4 ellipsoid, 6D / 8D, 4000 evals; equal-budget SPSA and random controls */
        size_t n;
        for (n = 6; n <= 8; n += 2) {
            prob p = ellipsoid(n, 1e4); double x0[8] = {0}, abest = 0.0; run_r r = run_cmaes(&p, x0, 4000, 0.5, 0.0, 11, 0), sp = best_spsa(&p, x0, 4000, 11, &abest);
            const double rs = random_search(&p, x0, 4000, 2.0);
            printf("cmaes ellipsoid %luD kappa=1e4: f = %.3e in %lu evals | best-gain SPSA (a = %g%s) %.3e | random %.3e\n", (unsigned long)n, r.best, (unsigned long)r.evals, abest, abest == 0.0 ? ", default" : "", sp.best, rs);
            CHECK(r.rc == HYQ_OK && r.best <= 1e-8 && r.evals <= 4000, "cmaes ellipsoid %luD: f %.3e <= 1e-8 in <= 4000 evals", (unsigned long)n, r.best);
            CHECK(sp.rc == HYQ_OK && sp.best >= 100.0 * r.best && rs >= 100.0 * r.best, "cmaes ellipsoid %luD >= 100x better than SPSA / random", (unsigned long)n);
        }
    }
    { /* CMA-ES Rosenbrock 4D / 6D, 6000 evals */
        size_t n;
        for (n = 4; n <= 6; n += 2) {
            prob p; double x0[8] = {0}; run_r r; memset(&p, 0, sizeof(p)); p.kind = P_ROSEN; p.n = n; p.scale = 1.0;
            r = run_cmaes(&p, x0, 6000, 0.5, 0.0, 5, 0);
            printf("cmaes Rosenbrock %luD: f = %.3e in %lu evals\n", (unsigned long)n, r.best, (unsigned long)r.evals);
            CHECK(r.rc == HYQ_OK && r.best <= 1e-5 && r.evals <= 6000, "cmaes Rosenbrock %luD: f %.3e <= 1e-5", (unsigned long)n, r.best);
        }
    }
    { /* CMA-ES determinism, flat plateau, scale invariance (rank-based: bitwise), partial final batch, n = 1, tol stop */
        prob p = ellipsoid(5, 1e3), q; double x0[8] = {0.2, -0.1, 0.0, 0.3, 0.1}; run_r a, b, c, d, e;
        a = run_cmaes(&p, x0, 1200, 0.4, 0.0, 7, 0); b = run_cmaes(&p, x0, 1200, 0.4, 0.0, 7, 0); c = run_cmaes(&p, x0, 1200, 0.4, 0.0, 8, 0);
        CHECK(a.hash == b.hash && a.best == b.best && a.hash != c.hash, "cmaes: same seed bitwise-identical trajectory, different seed differs");
        p.scale = 0x1p900; d = run_cmaes(&p, x0, 1200, 0.4, 0.0, 7, 0); p.scale = 0x1p-900; e = run_cmaes(&p, x0, 1200, 0.4, 0.0, 7, 0);
        CHECK(d.hash == a.hash && e.hash == a.hash, "cmaes: f * 2^900 and f * 2^-900 give the bitwise-identical trajectory");
        memset(&q, 0, sizeof(q)); q.kind = P_FLAT; q.n = 4; q.scale = 1.0;
        a = run_cmaes(&q, x0, 300, 0.3, 0.0, 3, 0); b = run_cmaes(&q, x0, 300, 0.3, 0.0, 3, 0);
        CHECK(a.rc == HYQ_OK && a.hash == b.hash && a.evals == 300 && a.best == 3.0, "cmaes flat plateau: deterministic index tie-break, full budget");
        memset(&q, 0, sizeof(q)); q.kind = P_ELLIPSOID; q = ellipsoid(3, 10.0);
        a = run_cmaes(&q, x0, 25, 0.3, 0.0, 1, 0);
        CHECK(a.rc == HYQ_OK && a.evals == 25 && a.asks == 4 && a.first_batch == 7, "cmaes partial final batch: 7+7+7+4 = 25 evals (%lu asks)", (unsigned long)a.asks);
        { hyq_cmaes_options o; hyq_opt *op; size_t np; const double *pts; double v[8] = {1, 2, 3, 4, 5, 6, 7}; int rc;
          hyq_cmaes_options_init(&o); o.max_evals = 10; op = hyq_cmaes_new(3, x0, &o);
          rc = op ? op->ask(op->self, &np, &pts) : -1; if (rc == HYQ_NEED_DATA) op->tell(op->self, v, NULL);
          rc = op ? op->ask(op->self, &np, &pts) : -1; CHECK(rc == HYQ_NEED_DATA && np == 3, "cmaes max_evals 10, lambda 7: second batch has 3 points");
          if (rc == HYQ_NEED_DATA) op->tell(op->self, v, NULL);
          np = 99; pts = v; rc = op ? op->ask(op->self, &np, &pts) : -1;
          CHECK(rc == HYQ_DONE && np == 0 && pts == NULL, "cmaes ask after budget -> DONE, 0 points, NULL");
          rc = op ? op->ask(op->self, &np, &pts) : -1; CHECK(rc == HYQ_DONE, "cmaes ask stays DONE");
          if (op) op->destroy(op->self); }
        memset(&q, 0, sizeof(q)); q.kind = P_SPHERE1; q.n = 1; q.scale = 1.0;
        a = run_cmaes(&q, x0, 400, 0.5, 0.0, 2, 0); b = run_cmaes(&q, x0, 400, 0.5, 0.0, 2, 2);
        printf("cmaes n=1 (x - 0.3)^2: lambda=4 f = %.3e, lambda=2 f = %.3e (400 evals)\n", a.best, b.best);
        CHECK(a.rc == HYQ_OK && a.best <= 1e-12 && fabs(a.xbest[0] - 0.3) <= 1e-6 && b.rc == HYQ_OK && b.best <= 1e-10, "cmaes n = 1 (lambda 4 and 2) converges");
        q = ellipsoid(4, 1e2); a = run_cmaes(&q, x0, 100000, 0.5, 1e-10, 4, 0);
        CHECK(a.rc == HYQ_OK && a.evals < 100000 && a.best <= 1e-9, "cmaes tol = 1e-10 stops early (%lu evals, f %.3e)", (unsigned long)a.evals, a.best);
    }
    { /* COBYLA rotated quadratics 4D-6D, rhoend 1e-6, 800 evals */
        size_t n;
        for (n = 4; n <= 6; ++n) {
            prob p = ellipsoid(n, 10.0); double x0[8] = {0}; run_r r = run_cobyla(&p, x0, 800, 0.5, 1e-6);
            const double dd = dist(r.xbest, p.xs, n);
            printf("cobyla rotated quadratic %luD kappa=10: |x - x*| = %.3e, f = %.3e in %lu evals\n", (unsigned long)n, dd, r.best, (unsigned long)r.evals);
            CHECK(r.rc == HYQ_OK && dd <= 1e-5 && r.evals <= 800, "cobyla quadratic %luD: |x - x*| %.3e <= 10 rhoend", (unsigned long)n, dd);
        }
    }
    { /* COBYLA Rosenbrock 4D (brief amendment A1, approved 2026-12-23): f <= 1e-4 in 12000 evals and >= 100x vs random at
         both 2500 and 12000 evals. Powell's reference COBYLA (SciPy 1.10.1, same x0 = 0, rhobeg 0.5) reaches 6.5e-2 at
         2500 and first hits 1e-4 at eval 18360 (2D: 7876). */
        prob p; double x0[8] = {0}; run_r r, r12; double rs, rs12;
        memset(&p, 0, sizeof(p)); p.kind = P_ROSEN; p.n = 4; p.scale = 1.0;
        r = run_cobyla(&p, x0, 2500, 0.5, 1e-7); rs = random_search(&p, x0, 2500, 2.0);
        r12 = run_cobyla(&p, x0, 12000, 0.5, 1e-8); rs12 = random_search(&p, x0, 12000, 2.0);
        printf("cobyla Rosenbrock 4D: f = %.3e in %lu evals (Powell reference 6.5e-02) | random %.3e\n", r.best, (unsigned long)r.evals, rs);
        printf("cobyla Rosenbrock 4D: f = %.3e in %lu evals (gate: 1e-4 in 12000) | random %.3e\n", r12.best, (unsigned long)r12.evals, rs12);
        CHECK(r.rc == HYQ_OK && rs >= 100.0 * r.best, "cobyla Rosenbrock 4D @2500: >= 100x vs random (%.3e vs %.3e)", r.best, rs);
        CHECK(r12.rc == HYQ_OK && r12.best <= 1e-4 && rs12 >= 100.0 * r12.best, "cobyla Rosenbrock 4D @12000: f %.3e <= 1e-4, >= 100x vs random", r12.best);
    }
    { /* COBYLA determinism, scale invariance, n = 1, budget stop */
        prob p = ellipsoid(5, 30.0), q; double x0[8] = {0.1, 0.2, -0.3, 0.0, 0.4}; run_r a, b, d, e;
        a = run_cobyla(&p, x0, 400, 0.5, 1e-6); b = run_cobyla(&p, x0, 400, 0.5, 1e-6);
        CHECK(a.hash == b.hash && a.best == b.best && a.evals == b.evals, "cobyla: bitwise-identical repeat");
        p.scale = 0x1p900; d = run_cobyla(&p, x0, 400, 0.5, 1e-6); p.scale = 0x1p-900; e = run_cobyla(&p, x0, 400, 0.5, 1e-6);
        CHECK(d.hash == a.hash && e.hash == a.hash, "cobyla: f * 2^900 and f * 2^-900 give the bitwise-identical trajectory (Trap #30)");
        memset(&q, 0, sizeof(q)); q.kind = P_SPHERE1; q.n = 1; q.scale = 1.0;
        a = run_cobyla(&q, x0, 200, 0.5, 1e-8);
        CHECK(a.rc == HYQ_OK && fabs(a.xbest[0] - 0.3) <= 1e-7, "cobyla n = 1 converges (x %.10f, %lu evals)", a.xbest[0], (unsigned long)a.evals);
        q = ellipsoid(4, 10.0); a = run_cobyla(&q, x0, 37, 0.5, 1e-9);
        CHECK(a.rc == HYQ_OK && a.evals == 37, "cobyla stops exactly at max_evals 37");
        memset(&q, 0, sizeof(q)); q.kind = P_FLAT; q.n = 3; q.scale = 1.0;
        a = run_cobyla(&q, x0, 1000, 0.5, 1e-3);
        CHECK(a.rc == HYQ_OK && a.evals < 1000 && a.best == 3.0, "cobyla flat function terminates by rho reduction (%lu evals)", (unsigned long)a.evals);
    }
    test_restrike1();
    printf("cmaes_cobyla checks: %ld, failures: %d\n", g_checks, g_fail);
    printf("R011 KILL GATE: %s\n", g_fail ? "FAIL" : "PASS");
    return g_fail ? 1 : 0;
}
