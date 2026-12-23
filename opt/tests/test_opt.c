/* opt/tests/test_opt.c - r004 kill gate for libhyq_opt (SPSA ask/tell + damped Gauss-Newton). */
#include "hyq/opt.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++g_fail; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static uint64_t smix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
static double u01(uint64_t a, uint64_t b) { return ((double)(smix(smix(a) ^ b) >> 11) + 0.5) * (1.0 / 9007199254740992.0); }
static double gauss(uint64_t a, uint64_t b) { /* keyed Box-Muller */
    const double u = u01(a, 2 * b), v = u01(a, 2 * b + 1);
    return sqrt(-2.0 * log(u)) * cos(6.283185307179586 * v);
}

/* ------------------------------------------------------------------ accurate residual check (independent Dot2) */
static void two_sum(double a, double b, double *s, double *e) { double z; *s = a + b; z = *s - a; *e = (a - (*s - z)) + (b - z); }
typedef struct { double s, c; } acc_t;
static void acc_add_prod(acc_t *a, double x, double y) {
    const double p = x * y, pe = fma(x, y, -p);
    double t, te;
    two_sum(a->s, p, &t, &te);
    a->s = t; a->c += te + pe;
}
static double acc_val(const acc_t *a) { return a->s + a->c; }

/* returns ||(J^T J + lam I) s + J^T r|| / (||J^T r|| + 1e-15) */
static double ne_rel(size_t m, size_t n, const double *J, const double *r, double lam, const double *s) {
    double *e = (double *)malloc(m * sizeof(double)), num = 0.0, den = 0.0;
    size_t i, k;
    for (i = 0; i < m; ++i) { /* e = J s + r, kept in double-double then rounded */
        acc_t a = { 0.0, 0.0 };
        acc_add_prod(&a, r[i], 1.0);
        for (k = 0; k < n; ++k) acc_add_prod(&a, J[i * n + k], s[k]);
        e[i] = acc_val(&a);
    }
    for (k = 0; k < n; ++k) {
        acc_t g = { 0.0, 0.0 }, h = { 0.0, 0.0 };
        double gv, hv;
        for (i = 0; i < m; ++i) { acc_add_prod(&g, J[i * n + k], e[i]); acc_add_prod(&h, J[i * n + k], r[i]); }
        acc_add_prod(&g, lam, s[k]);
        gv = acc_val(&g); hv = acc_val(&h);
        num += gv * gv; den += hv * hv;
    }
    free(e);
    return sqrt(num) / (sqrt(den) + 1e-15);
}

/* J = U diag(sv) V^T with random Householder-orthogonal U (m x m) and V (n x n) */
static void apply_householder(double *M, size_t rows, size_t cols, int left, uint64_t key) {
    size_t d = left ? rows : cols, i, j, t;
    double *v = (double *)malloc(d * sizeof(double));
    for (t = 0; t < 3; ++t) {
        double nv = 0.0;
        for (i = 0; i < d; ++i) { v[i] = gauss(key, t * 1000 + i); nv += v[i] * v[i]; }
        nv = sqrt(nv);
        for (i = 0; i < d; ++i) v[i] /= nv;
        if (left) {
            for (j = 0; j < cols; ++j) { double dt = 0; for (i = 0; i < rows; ++i) dt += v[i] * M[i * cols + j]; for (i = 0; i < rows; ++i) M[i * cols + j] -= 2 * dt * v[i]; }
        } else {
            for (i = 0; i < rows; ++i) { double dt = 0; for (j = 0; j < cols; ++j) dt += M[i * cols + j] * v[j]; for (j = 0; j < cols; ++j) M[i * cols + j] -= 2 * dt * v[j]; }
        }
    }
    free(v);
}
static double *make_J(size_t m, size_t n, double kappa, uint64_t key) {
    double *J = (double *)calloc(m * n, sizeof(double));
    size_t k, p = m < n ? m : n;
    for (k = 0; k < p; ++k) J[k * n + k] = p > 1 ? pow(kappa, -(double)k / (double)(p - 1)) : 1.0;
    apply_householder(J, m, n, 1, key * 7 + 1);
    apply_householder(J, m, n, 0, key * 7 + 2);
    return J;
}

static double g_worst_ulp = 0.0;
static double gn_case(const char *name, size_t m, size_t n, double kappa, double lam, int zeroJ, int trials) {
    double worst = 0.0;
    int t;
    for (t = 0; t < trials; ++t) {
        const uint64_t key = smix((uint64_t)(m * 131 + n * 17 + (size_t)t) ^ (uint64_t)(kappa));
        double *J = zeroJ ? (double *)calloc(m * n, sizeof(double)) : make_J(m, n, kappa, key);
        double *r = (double *)malloc(m * sizeof(double)), *s = (double *)malloc(n * sizeof(double));
        size_t i;
        int rc;
        for (i = 0; i < m; ++i) r[i] = gauss(key ^ 0xabcdULL, i);
        rc = hyq_gauss_newton_step(m, n, J, r, lam, s);
        CHECK(rc == HYQ_OK, "%s trial %d rc=%d", name, t, rc);
        if (rc == HYQ_OK) {
            const double rel = ne_rel(m, n, J, r, lam, s);
            for (i = 0; i < n; ++i) CHECK(isfinite(s[i]), "%s non-finite step", name);
            if (zeroJ) for (i = 0; i < n; ++i) CHECK(s[i] == 0.0, "%s zero-J step not zero", name);
            if (rel > worst) worst = rel;
            if (lam == 0.0 && !zeroJ && m == n) { /* square only; distance of s to the exact solution, in ulps: dx solves J dx ~= -(J s + r) */
                double *e = (double *)malloc(m * sizeof(double)), *dx = (double *)malloc(n * sizeof(double));
                size_t k2;
                for (i = 0; i < m; ++i) {
                    acc_t a = { 0.0, 0.0 };
                    acc_add_prod(&a, r[i], 1.0);
                    for (k2 = 0; k2 < n; ++k2) {
                        acc_add_prod(&a, J[i * n + k2], s[k2]);
                    }
                    e[i] = acc_val(&a);
                }
                if (hyq_gauss_newton_step(m, n, J, e, 0.0, dx) == HYQ_OK) {
                    for (k2 = 0; k2 < n; ++k2) {
                        const double ul = fabs(dx[k2]) / (nextafter(fabs(s[k2]), INFINITY) - fabs(s[k2]));
                        if (ul > g_worst_ulp) g_worst_ulp = ul;
                    }
                }
                free(e); free(dx);
            }
        }
        free(J); free(r); free(s);
    }
    CHECK(worst <= 1e-11, "%s normal-equation residual %.3e > 1e-11", name, worst);
    printf("gn %-28s m=%-3zu n=%-3zu kappa=%-7.0e lam=%-7.1e worst_rel=%.3e worst_ulp_to_exact=%.2f\n", name, m, n, kappa, lam, worst, g_worst_ulp);
    g_worst_ulp = 0.0;
    return worst;
}

static void test_gauss_newton(void) {
    double J[6] = { 1, 2, 3, 4, 5, 6 }, r[3] = { 1, 1, 1 }, s[3] = { 7, 7, 7 }, Jr[6];
    double worst = 0.0, v;
    /* argument errors */
    CHECK(hyq_gauss_newton_step(3, 2, NULL, r, 0, s) == HYQ_E_ARG, "NULL J");
    CHECK(hyq_gauss_newton_step(3, 2, J, NULL, 0, s) == HYQ_E_ARG, "NULL r");
    CHECK(hyq_gauss_newton_step(3, 2, J, r, 0, NULL) == HYQ_E_ARG, "NULL out");
    CHECK(hyq_gauss_newton_step(0, 2, J, r, 0, s) == HYQ_E_ARG, "m=0");
    CHECK(hyq_gauss_newton_step(3, 0, J, r, 0, s) == HYQ_E_ARG, "n=0");
    /* numeric errors (and step_out untouched) */
    CHECK(hyq_gauss_newton_step(3, 2, J, r, -1e-3, s) == HYQ_E_NUMERIC, "lam<0");
    CHECK(hyq_gauss_newton_step(3, 2, J, r, NAN, s) == HYQ_E_NUMERIC, "lam NaN");
    CHECK(hyq_gauss_newton_step(3, 2, J, r, INFINITY, s) == HYQ_E_NUMERIC, "lam Inf");
    CHECK(hyq_gauss_newton_step(2, 3, J, r, 0.0, s) == HYQ_E_NUMERIC, "m<n lam=0");
    memcpy(Jr, J, sizeof(J)); Jr[3] = NAN;
    CHECK(hyq_gauss_newton_step(3, 2, Jr, r, 0.1, s) == HYQ_E_NUMERIC, "J NaN");
    Jr[3] = INFINITY;
    CHECK(hyq_gauss_newton_step(3, 2, Jr, r, 0.1, s) == HYQ_E_NUMERIC, "J Inf");
    r[1] = NAN;
    CHECK(hyq_gauss_newton_step(3, 2, J, r, 0.1, s) == HYQ_E_NUMERIC, "r NaN");
    r[1] = 1.0;
    { double Jd[6] = { 1, 2, 2, 4, 3, 6 }; /* rank 1 */
      CHECK(hyq_gauss_newton_step(3, 2, Jd, r, 0.0, s) == HYQ_E_NUMERIC, "rank-deficient lam=0");
      double s2[2];
      CHECK(hyq_gauss_newton_step(3, 2, Jd, r, 1e-3, s2) == HYQ_OK, "rank-deficient lam>0 solvable"); }
    { double Z[6] = { 0 };
      CHECK(hyq_gauss_newton_step(3, 2, Z, r, 0.0, s) == HYQ_E_NUMERIC, "zero J lam=0"); }
    { double big[4] = { 1e300, 0, 0, 1e300 }, rb[2] = { 1e300, 1e300 }, sb[2] = { 5, 5 };
      const int rc = hyq_gauss_newton_step(2, 2, big, rb, 0.0, sb);
      CHECK(rc == HYQ_OK || rc == HYQ_E_NUMERIC, "huge entries rc=%d", rc);
      if (rc == HYQ_OK) CHECK(isfinite(sb[0]) && isfinite(sb[1]), "OK with non-finite step"); }
    CHECK(s[0] == 7 && s[1] == 7 && s[2] == 7, "step_out written on error");
    { size_t huge = (size_t)1 << (sizeof(size_t) * 4 + 2);
      CHECK(hyq_gauss_newton_step(huge, huge, J, r, 0.1, s) == HYQ_E_NUMERIC, "size overflow"); }

    /* kill-gate geometries */
    v = gn_case("overdetermined", 40, 12, 10.0, 0.0, 0, 20); if (v > worst) worst = v;
    v = gn_case("overdetermined damped", 40, 12, 10.0, 0.3, 0, 20); if (v > worst) worst = v;
    v = gn_case("square", 12, 12, 100.0, 0.0, 0, 20); if (v > worst) worst = v;
    v = gn_case("underdetermined damped", 6, 12, 10.0, 0.1, 0, 20); if (v > worst) worst = v;
    v = gn_case("underdetermined tiny damping", 6, 12, 10.0, 1e-12, 0, 20); if (v > worst) worst = v;
    v = gn_case("zero Jacobian damped", 9, 5, 1.0, 0.7, 1, 3); if (v > worst) worst = v;
    v = gn_case("ill-conditioned overdet", 60, 16, 1e5, 0.0, 0, 50); if (v > worst) worst = v;
    v = gn_case("ill-conditioned square", 16, 16, 1e5, 0.0, 0, 50); if (v > worst) worst = v;
    v = gn_case("ill-conditioned damped", 60, 16, 1e5, 1e-8, 0, 50); if (v > worst) worst = v;
    v = gn_case("ill-conditioned big", 200, 64, 1e5, 0.0, 0, 10); if (v > worst) worst = v;
    printf("gn kill-gate worst normal-equation residual %.3e (gate 1e-11)\n", worst);

    /* exact power-of-two equilibration: s(J 2^a, r 2^b, lam 4^a) == s(J, r, lam) 2^(b-a) bitwise */
    { const int sh[4][2] = { { 500, 400 }, { -540, -500 }, { 300, -600 }, { -400, 520 } };
      int q, t2;
      for (t2 = 0; t2 < 2; ++t2) {
          const size_t mm = t2 ? 6 : 30, nn = 12;
          const double lamq = t2 ? 0.05 : 0.0;
          double *Jq = make_J(mm, nn, 1e4, 77 + (uint64_t)t2), *rq = (double *)malloc(mm * sizeof(double));
          double *Jt = (double *)malloc(mm * nn * sizeof(double)), *rt = (double *)malloc(mm * sizeof(double));
          double s0[12], s1[12];
          size_t i2;
          for (i2 = 0; i2 < mm; ++i2) rq[i2] = gauss(99, i2);
          CHECK(hyq_gauss_newton_step(mm, nn, Jq, rq, lamq, s0) == HYQ_OK, "scaling base");
          for (q = 0; q < 4; ++q) {
              if (ldexp(ldexp(lamq, 2 * sh[q][0]), -2 * sh[q][0]) != lamq) continue; /* scaled lam not representable */
              for (i2 = 0; i2 < mm * nn; ++i2) Jt[i2] = ldexp(Jq[i2], sh[q][0]);
              for (i2 = 0; i2 < mm; ++i2) rt[i2] = ldexp(rq[i2], sh[q][1]);
              CHECK(hyq_gauss_newton_step(mm, nn, Jt, rt, ldexp(lamq, 2 * sh[q][0]), s1) == HYQ_OK, "scaled rc (shift %d,%d)", sh[q][0], sh[q][1]);
              for (i2 = 0; i2 < nn; ++i2)
                  CHECK(s1[i2] == ldexp(s0[i2], sh[q][1] - sh[q][0]), "scaled step not bitwise 2^(b-a) s (shift %d,%d)", sh[q][0], sh[q][1]);
          }
          free(Jq); free(rq); free(Jt); free(rt);
      }
      printf("gn equilibration: bitwise scale-equivariant over 2^-540..2^500 (incl. 1e154/1e-165 regimes)\n"); }
    /* undamped rank check on J's own R (r004 re-audit W3-1): diag(1, 1e-16) and a rank-deficient 3x2 are -3, untouched */
    { const double Jd[4] = { 1.0, 0.0, 0.0, 1e-16 }, rd[2] = { 1.0, 1.0 };
      const double Jk3[6] = { 1.0, 1.1e-15, 1.0, 2.3e-15, 1.0, 1.1e-15 }, rr3[3] = { 1.0, 0.3, -1.3 };
      double sd[2] = { 7.0, 8.0 };
      CHECK(hyq_gauss_newton_step(2, 2, Jd, rd, 0.0, sd) == HYQ_E_NUMERIC && sd[0] == 7.0 && sd[1] == 8.0, "undamped diag(1, 1e-16) rank-deficient");
      CHECK(hyq_gauss_newton_step(3, 2, Jk3, rr3, 0.0, sd) == HYQ_E_NUMERIC && sd[0] == 7.0 && sd[1] == 8.0, "undamped 3x2 rank-deficient"); }
    /* residual spanning 330 decades (r004 re-audit W3-2): J = diag(1e-300, 1e30), r = (1e300, 1e-30), lam = 1 -> (-1, -1e-60) */
    { const double Jw[4] = { 1e-300, 0.0, 0.0, 1e30 }, rw[2] = { 1e300, 1e-30 };
      double sw[2];
      CHECK(hyq_gauss_newton_step(2, 2, Jw, rw, 1.0, sw) == HYQ_OK && fabs(sw[0] + 1.0) < 1e-15 && fabs(sw[1] / -1e-60 - 1.0) < 1e-14,
            "wide-r damped step (%.17g, %.17g)", sw[0], sw[1]); }
    /* per-column damping (r004 re-audit W2-1/W2-2): diag(1e170, 1), r = (1, 1), lam = 1 -> s = (-1e-170 / (1 + 1e-340), -1/2) */
    { const double Jd[4] = { 1e170, 0.0, 0.0, 1.0 }, rd[2] = { 1.0, 1.0 };
      double sd[2];
      CHECK(hyq_gauss_newton_step(2, 2, Jd, rd, 1.0, sd) == HYQ_OK, "multi-scale damped rc");
      CHECK(fabs(sd[0] / -1e-170 - 1.0) < 1e-14 && fabs(sd[1] + 0.5) < 1e-15, "multi-scale damped step (%.17g, %.17g)", sd[0], sd[1]); }
    /* subnormal limit: J = r-free tmin, lam = tmin -> s = -tmin r / (tmin^2 + tmin) = -r (to full precision) */
    { const double tm = ldexp(1.0, -1074), Jt = tm, rt = 1e300;
      double st = 0.0, so[2] = { 77.0, 88.0 };
      const double Jo[4] = { 0.0, tm, 0.0, tm }, ro[2] = { 1.7e308, 1.7e308 };
      CHECK(hyq_gauss_newton_step(1, 1, &Jt, &rt, tm, &st) == HYQ_OK && fabs(st / -1e300 - 1.0) < 1e-14, "subnormal limit step %.17g", st);
      CHECK(hyq_gauss_newton_step(2, 2, Jo, ro, tm, so) != HYQ_OK || (isfinite(so[0]) && isfinite(so[1])), "never HYQ_OK with a non-finite step");
      CHECK((so[0] == 77.0 && so[1] == 88.0) || (isfinite(so[0]) && isfinite(so[1])), "step_out untouched on error"); }
    /* lam' overflow limit: s = -J^T r / lam */
    { const double Jl[2] = { 1e-100, 2e-100 }, rl[1] = { 3e100 }; /* lam * 2^-2ej overflows -> limit branch */
      double sl[2];
      CHECK(hyq_gauss_newton_step(1, 2, Jl, rl, 1e300, sl) == HYQ_OK, "huge relative damping rc");
      CHECK(fabs(sl[0] / -3e-300 - 1.0) < 1e-14 && fabs(sl[1] / -6e-300 - 1.0) < 1e-14,
            "huge relative damping step (%.17g, %.17g)", sl[0], sl[1]); }
}

/* ------------------------------------------------------------------ SPSA */
static const double XSTAR[8] = { 0.3, -0.7, 1.1, 0.05, -0.4, 0.9, -1.2, 0.6 };
static double bowl(const double *x, uint64_t key, uint64_t idx, double sigma) {
    double f = 0.0;
    size_t j;
    for (j = 0; j < 8; ++j) f += (1.0 + 0.25 * (double)j) * (x[j] - XSTAR[j]) * (x[j] - XSTAR[j]);
    return f + sigma * gauss(key, idx);
}

/* runs SPSA to completion; records every asked point into trace (2*8*max_iters) if non-NULL */
static int run_spsa(const hyq_spsa_options *o, uint64_t noise_key, double *x_out, double *trace, size_t *evals_out) {
    double x0[8] = { 0 };
    hyq_opt *opt = hyq_spsa_new(8, x0, o);
    size_t np, evals = 0, it = 0;
    const double *pts;
    double y[2], bv;
    int rc;
    if (!opt) return -100;
    while ((rc = opt->ask(opt->self, &np, &pts)) == HYQ_NEED_DATA) {
        if (np != 2) { opt->destroy(opt->self); return -101; }
        if (trace) memcpy(trace + it * 16, pts, 16 * sizeof(double));
        y[0] = bowl(pts, noise_key, evals, 0.05);
        y[1] = bowl(pts + 8, noise_key, evals + 1, 0.05);
        evals += 2;
        if (opt->tell(opt->self, y, NULL) != HYQ_OK) { opt->destroy(opt->self); return -102; }
        ++it;
    }
    CHECK(rc == HYQ_DONE && np == 0 && pts == NULL, "terminal ask rc=%d np=%zu", rc, np);
    rc = opt->best(opt->self, x_out, &bv);
    opt->destroy(opt->self);
    *evals_out = evals;
    return rc;
}

static void test_spsa(void) {
    hyq_spsa_options o, bad;
    hyq_opt *opt;
    double x0[3] = { 0.1, 0.2, 0.3 }, xb[8], y[2], v[2], bv, dist = 0.0;
    const double *pts, *pts2;
    size_t np, evals, j;
    double *t1 = (double *)malloc(500 * 16 * sizeof(double)), *t2 = (double *)malloc(500 * 16 * sizeof(double));

    /* defaults */
    hyq_spsa_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.max_evals == 1000 && o.a == 0.2 && o.c == 0.1 && o.alpha == 0.602
          && o.gamma == 0.101 && o.A == 50.0 && o.seed == 1, "spsa defaults");
    /* constructor validation */
    CHECK(hyq_spsa_new(3, NULL, &o) == NULL, "NULL x0");
    CHECK(hyq_spsa_new(3, x0, NULL) == NULL, "NULL opts");
    CHECK(hyq_spsa_new(0, x0, &o) == NULL, "n=0");
    CHECK(hyq_spsa_new(SIZE_MAX / 8, x0, &o) == NULL, "n overflow");
    bad = o; bad.struct_size = 8; CHECK(hyq_spsa_new(3, x0, &bad) == NULL, "struct_size");
    bad = o; bad.max_evals = 1; CHECK(hyq_spsa_new(3, x0, &bad) == NULL, "max_evals<2");
    bad = o; bad.a = 0; CHECK(hyq_spsa_new(3, x0, &bad) == NULL, "a=0");
    bad = o; bad.c = -1; CHECK(hyq_spsa_new(3, x0, &bad) == NULL, "c<0");
    bad = o; bad.alpha = -0.1; CHECK(hyq_spsa_new(3, x0, &bad) == NULL, "alpha<0");
    bad = o; bad.gamma = NAN; CHECK(hyq_spsa_new(3, x0, &bad) == NULL, "gamma NaN");
    bad = o; bad.A = INFINITY; CHECK(hyq_spsa_new(3, x0, &bad) == NULL, "A Inf");
    bad = o; bad.a = INFINITY; CHECK(hyq_spsa_new(3, x0, &bad) == NULL, "a Inf");
    { double xn[3] = { 0, NAN, 0 }; CHECK(hyq_spsa_new(3, xn, &o) == NULL, "x0 NaN"); }

    /* state machine + schedule against the brief's formulas */
    bad = o; bad.max_evals = 7;
    opt = hyq_spsa_new(3, x0, &bad);
    CHECK(opt && opt->abi == HYQ_ABI && opt->self == (void *)opt, "abi/self");
    if (opt) {
        double theta[3] = { 0.1, 0.2, 0.3 };
        int k, nk = 0;
        CHECK(opt->best(opt->self, xb, &bv) == HYQ_E_ARG, "best before tell");
        CHECK(opt->tell(opt->self, y, NULL) == HYQ_E_ARG, "tell before ask");
        CHECK(opt->ask(opt->self, NULL, &pts) == HYQ_E_ARG, "ask NULL np");
        CHECK(opt->ask(opt->self, &np, NULL) == HYQ_E_ARG, "ask NULL pts");
        for (k = 0; k < 10; ++k) {
            const int rc = opt->ask(opt->self, &np, &pts);
            double ck, ak, g;
            if (rc != HYQ_NEED_DATA) { CHECK(rc == HYQ_DONE && np == 0 && pts == NULL, "done shape"); break; }
            ++nk;
            CHECK(np == 2, "np=2");
            CHECK(opt->ask(opt->self, &np, &pts2) == HYQ_E_ARG, "double ask");
            ck = 0.1 / pow(k + 1.0, 0.101);
            ak = 0.2 / pow(k + 1.0 + 50.0, 0.602);
            for (j = 0; j < 3; ++j) {
                const double d = (pts[j] - theta[j]) / ck;
                CHECK(fabs(fabs(d) - 1.0) < 1e-12, "rademacher magnitude k=%d j=%zu", k, j);
                CHECK(fabs(pts[3 + j] - (theta[j] - d * ck)) < 1e-15, "row1 = theta - c delta");
            }
            y[0] = 1.0 + k; y[1] = 0.25 * k;
            v[0] = -1.0; v[1] = 0.0;
            CHECK(opt->tell(opt->self, y, v) == HYQ_E_NUMERIC, "negative variance");
            v[0] = 0.1; v[1] = NAN;
            CHECK(opt->tell(opt->self, y, v) == HYQ_E_NUMERIC, "NaN variance");
            { double yb[2] = { INFINITY, 0 }; CHECK(opt->tell(opt->self, yb, NULL) == HYQ_E_NUMERIC, "Inf value"); }
            { double yo[2] = { 1.7e308, -1.7e308 }; CHECK(opt->tell(opt->self, yo, NULL) == HYQ_E_NUMERIC, "overflowing update"); }
            CHECK(opt->tell(opt->self, NULL, NULL) == HYQ_E_ARG, "NULL values");
            v[1] = 0.2;
            CHECK(opt->tell(opt->self, y, v) == HYQ_OK, "valid tell after numeric rejections");
            for (j = 0; j < 3; ++j) {
                const double d = (pts[j] - theta[j]) / ck;
                g = ((y[0] - y[1]) / (2.0 * ck)) * d;
                theta[j] -= ak * g;
            }
            CHECK(opt->tell(opt->self, y, NULL) == HYQ_E_ARG, "double tell");
            CHECK(opt->best(opt->self, xb, &bv) == HYQ_OK, "best");
            for (j = 0; j < 3; ++j) CHECK(fabs(xb[j] - theta[j]) < 1e-14, "best is current iterate");
            CHECK(bv == 0.5 * (y[0] + y[1]), "best value is latest midpoint");
            CHECK(opt->best(opt->self, NULL, &bv) == HYQ_E_ARG, "best NULL x");
        }
        CHECK(nk == 3, "odd max_evals=7 gives 3 iterations (got %d)", nk);
        CHECK(opt->tell(opt->self, y, NULL) == HYQ_E_ARG, "tell after DONE");
        CHECK(opt->ask(opt->self, &np, &pts) == HYQ_DONE && np == 0 && pts == NULL, "ask after DONE stays DONE");
        CHECK(opt->error(opt->self) && opt->error(opt->self)[0], "error string");
        opt->destroy(opt->self);
    }

    /* c_k underflow / overflowing points: ask() fails with HYQ_E_NUMERIC and stays askable */
    { hyq_spsa_options u = o;
      double xz = 1.0;
      hyq_opt *ou;
      u.c = 1e-300; u.gamma = 100.0;
      ou = hyq_spsa_new(1, &xz, &u);
      if (ou) {
          CHECK(ou->ask(ou->self, &np, &pts) == HYQ_NEED_DATA, "k=0 ask (c_0 = c)");
          y[0] = 1.0; y[1] = 1.0;
          CHECK(ou->tell(ou->self, y, NULL) == HYQ_OK, "k=0 tell");
          CHECK(ou->ask(ou->self, &np, &pts) == HYQ_E_NUMERIC, "c_1 underflow -> HYQ_E_NUMERIC");
          CHECK(ou->tell(ou->self, y, NULL) == HYQ_E_ARG, "no batch outstanding after failed ask");
          ou->destroy(ou->self);
      } }

    /* convergence: 8D noisy bowl, sigma = 0.05, keyed noise, <= 1000 evals (defaults except c, documented) */
    o.c = 0.3;
    CHECK(run_spsa(&o, 0x5eedULL, xb, t1, &evals) == HYQ_OK, "spsa run");
    for (j = 0; j < 8; ++j) dist += (xb[j] - XSTAR[j]) * (xb[j] - XSTAR[j]);
    dist = sqrt(dist);
    CHECK(evals <= 1000, "evals %zu", evals);
    CHECK(dist <= 5e-2, "spsa ||x-x*|| = %.3e > 5e-2", dist);
    printf("spsa 8D bowl sigma=0.05: evals=%zu ||x-x*||=%.3e (gate 5e-2)\n", evals, dist);
    { int s, nconv = 0; double wd = 0.0;
      for (s = 0; s < 20; ++s) {
          double d2 = 0.0;
          o.seed = 1000 + (uint64_t)s;
          if (run_spsa(&o, 0x9000ULL + (uint64_t)s, xb, NULL, &evals) != HYQ_OK) continue;
          for (j = 0; j < 8; ++j) d2 += (xb[j] - XSTAR[j]) * (xb[j] - XSTAR[j]);
          d2 = sqrt(d2); if (d2 > wd) wd = d2; if (d2 <= 5e-2) ++nconv;
      }
      CHECK(nconv == 20, "seed sweep: %d/20 converged", nconv);
      printf("spsa seed sweep: %d/20 within 5e-2, worst %.3e\n", nconv, wd); }
    /* bitwise determinism */
    o.seed = 1;
    run_spsa(&o, 0x5eedULL, xb, t2, &evals);
    CHECK(memcmp(t1, t2, 500 * 16 * sizeof(double)) == 0, "identical seed -> bitwise identical trajectory");
    o.seed = 2;
    run_spsa(&o, 0x5eedULL, xb, t2, &evals);
    CHECK(memcmp(t1, t2, 500 * 16 * sizeof(double)) != 0, "different seed -> different trajectory");
    printf("spsa determinism: identical seed bitwise-equal over 500 iterations\n");
    free(t1); free(t2);
}

static void test_stubs(void) {
    hyq_cmaes_options c;
    hyq_cobyla_options b;
    double x0[2] = { 0, 0 };
    hyq_cmaes_options_init(&c);
    hyq_cobyla_options_init(&b);
    CHECK(c.struct_size == sizeof(c) && c.max_evals == 1000 && c.pop_size == 0 && c.sigma0 == 0.3 && c.tol == 1e-8 && c.seed == 1, "cmaes defaults");
    CHECK(b.struct_size == sizeof(b) && b.max_evals == 1000 && b.rhobeg == 0.5 && b.rhoend == 1e-6, "cobyla defaults");
    {
        hyq_opt *oc = hyq_cmaes_new(2, x0, &c);
        hyq_opt *ob = hyq_cobyla_new(2, x0, &b);
        CHECK(oc != NULL && oc->abi == HYQ_ABI, "cmaes non-NULL");
        CHECK(ob != NULL && ob->abi == HYQ_ABI, "cobyla non-NULL");
        if (oc) oc->destroy(oc->self);
        if (ob) ob->destroy(ob->self);
    }
    hyq_spsa_options_init(NULL); hyq_cmaes_options_init(NULL); hyq_cobyla_options_init(NULL);
}

int main(void) {
    test_stubs();
    test_gauss_newton();
    test_spsa();
    if (g_fail) { printf("test_opt: %d FAILURES\n", g_fail); return 1; }
    printf("test_opt: all checks passed\n");
    return 0;
}
