/* opt/tests/test_polemos_opt.c - r004 03_polemos adversarial probes (Carbon + Neon).
   One probe per process: ./test_polemos_opt <probe> (no arg lists probes).
   Exit 0 = HOLDS, exit 1 = BUG, signal/UB/ASan abort = BUG (CRASH).
   Driver: opt/tests/run_polemos_opt.sh. */
#include "hyq/core.h"
#include "hyq/opt.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HOLDS(...) do { printf("HOLDS: " __VA_ARGS__); printf("\n"); return 0; } while (0)
#define BUG(...)   do { printf("BUG: "   __VA_ARGS__); printf("\n"); return 1; } while (0)

static double vec_norm2(size_t n, const double *v) {
    double scale = 0.0, ssq = 1.0;
    size_t i;
    for (i = 0; i < n; ++i) {
        double a = fabs(v[i]);
        if (a > 0.0) {
            if (scale < a) {
                double r = scale / a;
                ssq = 1.0 + ssq * r * r;
                scale = a;
            } else {
                double r = a / scale;
                ssq += r * r;
            }
        }
    }
    return scale * sqrt(ssq);
}

static double normal_eq_rel(size_t m, size_t n, const double *J, const double *r, double lam, const double *s) {
    double *e = (double *)calloc(m, sizeof(double));
    double *g = (double *)calloc(n, sizeof(double));
    double *rhs = (double *)calloc(n, sizeof(double));
    size_t i, k;
    double ng, nr;
    for (i = 0; i < m; ++i) {
        double acc = r[i];
        for (k = 0; k < n; ++k) acc += J[i * n + k] * s[k];
        e[i] = acc;
    }
    for (k = 0; k < n; ++k) {
        double acc_g = lam * s[k];
        double acc_rhs = 0.0;
        for (i = 0; i < m; ++i) {
            acc_g += J[i * n + k] * e[i];
            acc_rhs -= J[i * n + k] * r[i];
        }
        g[k] = acc_g;
        rhs[k] = acc_rhs;
    }
    ng = vec_norm2(n, g);
    nr = vec_norm2(n, rhs);
    free(e);
    free(g);
    free(rhs);
    return ng / (nr + 1e-15);
}

/* P01: Unscaled Householder vtv overflows to +Inf -> dropped reflection -> silent garbage with HYQ_OK. */
static int p01_gn_reflector_overflow(void) {
    const double J[4] = {1e154, 0.0, 1e154, 1e153};
    const double r[2] = {1.0, 0.0};
    double s[2] = {0.0, 0.0};
    int rc = hyq_gauss_newton_step(2, 2, J, r, 0.0, s);
    double ex0 = -1e-154, ex1 = 1e-153;
    double e0, e1, ner;
    if (rc != HYQ_OK) BUG("rc=%d on well-conditioned (kappa=20.1) J~1e154", rc);
    if (!isfinite(s[0]) || !isfinite(s[1])) BUG("non-finite step (%g, %g) with HYQ_OK", s[0], s[1]);
    e0 = fabs(s[0] - ex0) / fabs(ex0);
    e1 = fabs(s[1] - ex1) / fabs(ex1);
    ner = fabs(J[0] * s[0] + J[1] * s[1] + r[0]) + fabs(J[2] * s[0] + J[3] * s[1] + r[1]);
    if (e0 > 1e-12 || e1 > 1e-12) {
        BUG("HYQ_OK with bogus step (%.3e, %.3e) vs exact (%.3e, %.3e), rel=(%.2e, %.2e), |Js+r|=%.3e",
            s[0], s[1], ex0, ex1, e0, e1, ner);
    }
    HOLDS("exact step at J~1e154 (rel %.1e, %.1e)", e0, e1);
}

/* P02: Underflow (1e-165), overflow (1e155), and large damping (1e308). */
static int p02_gn_extreme_scale(void) {
    const double Ja[4] = {1e-165, 0.0, 0.0, 1e-165}, ra[2] = {1e-165, 1e-165};
    const double Jb[4] = {0.6e155, 0.8e155, 0.8e155, -0.6e155}, rb[2] = {1e155, 1e155};
    const double Jc[4] = {1.0, 2.0, 3.0, 4.0}, rc_v[2] = {1e160, 1e160};
    double s[2];
    int r1, r2, r3;

    r1 = hyq_gauss_newton_step(2, 2, Ja, ra, 0.0, s);
    if (r1 != HYQ_OK || fabs(s[0] + 1.0) > 1e-12 || fabs(s[1] + 1.0) > 1e-12)
        BUG("underflow J~1e-165: rc=%d s=(%.3e, %.3e)", r1, s[0], s[1]);

    r2 = hyq_gauss_newton_step(2, 2, Jb, rb, 0.0, s);
    if (r2 != HYQ_OK || fabs(s[0] + 1.4) > 1e-12 || fabs(s[1] + 0.2) > 1e-12)
        BUG("overflow J~1e155 (kappa=1): rc=%d s=(%.3e, %.3e)", r2, s[0], s[1]);

    r3 = hyq_gauss_newton_step(2, 2, Jc, rc_v, 1e308, s);
    if (r3 != HYQ_OK || fabs(s[0] + 4e-148) > 1e-159 || fabs(s[1] + 6e-148) > 1e-159)
        BUG("large damping 1e308: rc=%d s=(%.3e, %.3e)", r3, s[0], s[1]);

    HOLDS("underflow/overflow/large-damping all accurate");
}

/* P03: Undamped rank check wrongly rejects strictly SPD damped systems when sqrt(lam) <= 1e-14 * ||J||. */
static int p03_gn_tiny_damping(void) {
    const double Ja[2] = {0.3, 0.7}, ra[1] = {1.1};
    const double Jb[6] = {1e8, 0.0, 0.0, 0.0, 1e8, 0.0}, rb[2] = {1e8, -2e8};
    const double Jc[6] = {1.0, 2.0, 2.0, 4.0, 3.0, 6.0}, rc_v[3] = {1.0, 1.0, 1.0};
    double s3[3] = {0}, s2[2] = {0};
    int r1, r2, r3, r0;

    r1 = hyq_gauss_newton_step(1, 2, Ja, ra, 1e-30, s2);
    if (r1 != HYQ_OK) BUG("underdetermined 1x2 lam=1e-30 rejected with rc=%d", r1);
    if (normal_eq_rel(1, 2, Ja, ra, 1e-30, s2) > 1e-11)
        BUG("1x2 lam=1e-30 bad residual %.3e", normal_eq_rel(1, 2, Ja, ra, 1e-30, s2));

    r2 = hyq_gauss_newton_step(2, 3, Jb, rb, 1e-12, s3);
    if (r2 != HYQ_OK) BUG("2x3 J~1e8 lam=1e-12 rejected with rc=%d", r2);

    r3 = hyq_gauss_newton_step(3, 2, Jc, rc_v, 1e-30, s2);
    if (r3 != HYQ_OK) BUG("rank-1 3x2 lam=1e-30 rejected with rc=%d", r3);

    r0 = hyq_gauss_newton_step(3, 2, Jc, rc_v, 0.0, s2);
    if (r0 != HYQ_E_NUMERIC) BUG("rank-1 3x2 lam=0.0 returned %d instead of HYQ_E_NUMERIC", r0);

    HOLDS("tiny damping accepted and lam=0 rejected");
}

/* P04: Unguarded 3-sweep CSNE diverges exponentially on Kahan-style 61x60 matrix with HYQ_OK. */
static int p04_gn_csne_divergence(void) {
    const size_t m = 61, n = 60;
    double *J = (double *)calloc(m * n, sizeof(double));
    double *v = (double *)calloc(m, sizeof(double));
    double *r = (double *)calloc(m, sizeof(double));
    double *s = (double *)calloc(n, sizeof(double));
    double vtv = 0.0, ner;
    size_t i, k;
    int rc;

    for (i = 0; i < n; ++i) {
        J[i * n + i] = 1.0;
        if (i + 1 < n) J[i * n + (i + 1)] = -2.0;
    }
    for (i = 0; i < m; ++i) { v[i] = sin((double)(i + 1)); vtv += v[i] * v[i]; }
    for (k = 0; k < n; ++k) {
        double dot = 0.0;
        for (i = 0; i < m; ++i) dot += v[i] * J[i * n + k];
        for (i = 0; i < m; ++i) J[i * n + k] -= (2.0 * dot / vtv) * v[i];
    }
    for (i = 0; i < m; ++i) {
        double acc = 0.0;
        for (k = 0; k < n; ++k) acc += J[i * n + k];
        r[i] = -acc;
    }
    rc = hyq_gauss_newton_step(m, n, J, r, 0.0, s);
    ner = normal_eq_rel(m, n, J, r, 0.0, s);
    free(J); free(v); free(r); free(s);
    if (rc == HYQ_OK && ner > 1e-11)
        BUG("CSNE diverged: rc=HYQ_OK with ne_rel=%.3e (>> 1e-11)", ner);
    if (rc != HYQ_OK) BUG("rc=%d", rc);
    HOLDS("Kahan 61x60 ne_rel=%.3e", ner);
}

/* P05: Overflow in normal_residual J^T e destroys valid QR solution at scale 1e200. */
static int p05_gn_jte_overflow(void) {
    double J[6] = {1e200, 0.0, 0.0, 1e200, 0.0, 0.0};
    double r[3] = {-1e200, 2e200, 1e200};
    const double v[3] = {1.0, 2.0, 3.0};
    double vtv = 14.0, s[2] = {0}, err;
    size_t i, k;
    double dot;
    int rc;
    for (k = 0; k < 2; ++k) {
        dot = 0.0;
        for (i = 0; i < 3; ++i) dot += v[i] * J[i * 2 + k];
        for (i = 0; i < 3; ++i) J[i * 2 + k] -= (2.0 * dot / vtv) * v[i];
    }
    dot = 0.0;
    for (i = 0; i < 3; ++i) dot += v[i] * r[i];
    for (i = 0; i < 3; ++i) r[i] -= (2.0 * dot / vtv) * v[i];

    rc = hyq_gauss_newton_step(3, 2, J, r, 0.0, s);
    if (rc != HYQ_OK) BUG("J~1e200 inconsistent system failed with rc=%d (valid QR overwritten by J^T e overflow)", rc);
    err = sqrt((s[0] - 1.0) * (s[0] - 1.0) + (s[1] + 2.0) * (s[1] + 2.0));
    if (err > 1e-13) BUG("J~1e200 wrong step (%.6g, %.6g), err=%.3e", s[0], s[1], err);
    HOLDS("inconsistent J~1e200 preserved QR step (err %.1e)", err);
}

/* P06: SPSA best() midpoint overflow (+Inf with HYQ_OK) and 2*ck overflow (silent 0 grad). */
static int p06_spsa_midpoint_and_2ck_overflow(void) {
    hyq_spsa_options o;
    double x0 = 0.0, xb = 0.0, vb = 0.0, y[2];
    const double *pts = NULL;
    size_t np = 0;
    hyq_opt *opt;
    int rc;
    double d0;

    hyq_spsa_options_init(&o);
    opt = hyq_spsa_new(1, &x0, &o);
    opt->ask(opt->self, &np, &pts);
    y[0] = 1e308; y[1] = 1e308;
    rc = opt->tell(opt->self, y, NULL);
    if (rc == HYQ_OK) {
        rc = opt->best(opt->self, &xb, &vb);
        if (rc == HYQ_OK && !isfinite(vb)) {
            opt->destroy(opt->self);
            BUG("tell({1e308,1e308}) -> best() returned HYQ_OK with value_out=%g", vb);
        }
    }
    opt->destroy(opt->self);

    hyq_spsa_options_init(&o);
    o.c = 1e308; o.a = 1.0; o.A = 0.0; o.alpha = 0.0; o.gamma = 0.0;
    opt = hyq_spsa_new(1, &x0, &o);
    if (opt->ask(opt->self, &np, &pts) != HYQ_NEED_DATA) { opt->destroy(opt->self); BUG("ask failed"); }
    d0 = (pts[0] >= 0.0) ? 1.0 : -1.0;
    y[0] = 1e307 * d0; y[1] = 0.0;
    rc = opt->tell(opt->self, y, NULL);
    if (rc != HYQ_OK) { opt->destroy(opt->self); BUG("c=1e308 tell failed rc=%d", rc); }
    opt->best(opt->self, &xb, &vb);
    opt->destroy(opt->self);
    if (fabs(xb + 0.05) > 1e-14)
        BUG("c=1e308 2*ck overflowed to +Inf -> silent zero gradient: xb=%.15g (want -0.05)", xb);

    opt = hyq_spsa_new(1, &x0, &o);
    opt->ask(opt->self, &np, &pts);
    d0 = (pts[0] >= 0.0) ? 1.0 : -1.0;
    y[0] = 1e308 * d0; y[1] = -1e308 * d0;
    rc = opt->tell(opt->self, y, NULL);
    if (rc != HYQ_OK) { opt->destroy(opt->self); BUG("c=1e308, y=+-1e308 tell failed rc=%d (want HYQ_OK, xb=-1.0)", rc); }
    opt->best(opt->self, &xb, &vb);
    opt->destroy(opt->self);
    if (fabs(xb + 1.0) > 1e-14) BUG("c=1e308, y=+-1e308 xb=%.15g (want -1.0)", xb);
    HOLDS("midpoint and 2*ck scaling overflow-safe");
}

/* P07: spsa_ask emits +-Inf candidate points or zero-step ck==0 rows with HYQ_NEED_DATA. */
static int p07_spsa_ask_overflow_underflow(void) {
    hyq_spsa_options o;
    double x0 = 1e308, y[2] = {1.0, 2.0};
    const double *pts = NULL;
    size_t np = 0;
    hyq_opt *opt;
    int rc;

    hyq_spsa_options_init(&o);
    o.c = 1e308;
    opt = hyq_spsa_new(1, &x0, &o);
    rc = opt->ask(opt->self, &np, &pts);
    if (rc == HYQ_NEED_DATA && (!isfinite(pts[0]) || !isfinite(pts[1]))) {
        double p0 = pts[0], p1 = pts[1];
        opt->destroy(opt->self);
        BUG("ask() returned HYQ_NEED_DATA with non-finite points (%g, %g)", p0, p1);
    }
    opt->destroy(opt->self);

    hyq_spsa_options_init(&o);
    x0 = 1.0; o.c = 0.1; o.gamma = 1100.0;
    opt = hyq_spsa_new(1, &x0, &o);
    opt->ask(opt->self, &np, &pts);
    opt->tell(opt->self, y, NULL);
    rc = opt->ask(opt->self, &np, &pts);
    if (rc == HYQ_NEED_DATA && pts[0] == pts[1]) {
        double p0 = pts[0];
        opt->destroy(opt->self);
        BUG("k=1 ck underflowed to 0.0 -> ask() returned HYQ_NEED_DATA with identical rows (%g, %g)", p0, p0);
    }
    opt->destroy(opt->self);
    HOLDS("ask() rejects Inf points and underflowed ck==0");
}

/* P08: OOB read of J and r before (m+n)*n*sizeof(double) byte overflow check. */
static int p08_gn_byte_overflow_before_deref(void) {
    const double J2[2] = {1.0, 0.0};
    const double r2[2] = {0.0, 0.0};
    double s2[2] = {77.0, 88.0};
    size_t huge_m = (SIZE_MAX / sizeof(double)) / 2 + 2;
    int rc = hyq_gauss_newton_step(huge_m, 2, J2, r2, 0.1, s2);
    if (rc != HYQ_E_NUMERIC) BUG("huge m returned rc=%d instead of HYQ_E_NUMERIC", rc);
    if (s2[0] != 77.0 || s2[1] != 88.0) BUG("step_out modified on error");
    HOLDS("byte overflow caught before reading J/r");
}

/* P09: Boundary geometries & untouched step_out on error. */
static int p09_gn_boundaries(void) {
    double J1 = 2.0, r1 = -6.0, s1 = -99.0;
    double J10[10], r1_v = 1.0, s10[10];
    double Jz[4] = {0, 0, 0, 0}, rz[2] = {1.0, 2.0}, sz[2] = {55.0, 66.0};
    int k, rc;
    rc = hyq_gauss_newton_step(1, 1, &J1, &r1, 0.0, &s1);
    if (rc != HYQ_OK || fabs(s1 - 3.0) > 1e-14) BUG("1x1 lam=0: rc=%d s=%g", rc, s1);
    rc = hyq_gauss_newton_step(1, 1, &J1, &r1, 0.5, &s1);
    if (rc != HYQ_OK || fabs(s1 - (12.0 / 4.5)) > 1e-14) BUG("1x1 lam=0.5: rc=%d s=%g", rc, s1);
    for (k = 0; k < 10; ++k) J10[k] = (double)(k + 1) * 0.1;
    rc = hyq_gauss_newton_step(1, 10, J10, &r1_v, 1e-6, s10);
    if (rc != HYQ_OK || normal_eq_rel(1, 10, J10, &r1_v, 1e-6, s10) > 1e-11)
        BUG("1x10 lam=1e-6: rc=%d ne=%.3e", rc, normal_eq_rel(1, 10, J10, &r1_v, 1e-6, s10));
    rc = hyq_gauss_newton_step(2, 2, Jz, rz, ldexp(1.0, -1074), sz);
    if (rc != HYQ_OK || sz[0] != 0.0 || sz[1] != 0.0) BUG("J=0 lam=DBL_TRUE_MIN: rc=%d s=(%g,%g)", rc, sz[0], sz[1]);
    sz[0] = 55.0; sz[1] = 66.0;
    rc = hyq_gauss_newton_step(2, 2, Jz, rz, -1.0, sz);
    if (rc != HYQ_E_NUMERIC || sz[0] != 55.0 || sz[1] != 66.0) BUG("lam<0 rc=%d or modified out", rc);
    HOLDS("boundary geometries and untouched step_out OK");
}

/* P10: options_init(NULL), partial NULLs in best(), error() text, Rademacher stats. */
static int p10_spsa_protocol_and_stats(void) {
    hyq_spsa_options o;
    double x0[2] = {0.5, -0.5}, xb[2] = {0}, vb = 0.0, y[2] = {1.0, 1.2};
    const double *pts = NULL;
    size_t np = 0, k;
    hyq_opt *opt;
    double sum0 = 0.0, sum1 = 0.0;

    hyq_spsa_options_init(NULL);
    hyq_cmaes_options_init(NULL);
    hyq_cobyla_options_init(NULL);
    hyq_spsa_options_init(&o);
    if (hyq_spsa_new(SIZE_MAX, x0, &o) != NULL) BUG("nparams=SIZE_MAX accepted");
    o.max_evals = 1;
    if (hyq_spsa_new(2, x0, &o) != NULL) BUG("max_evals=1 accepted");
    o.max_evals = 100000;
    o.a = 0.0; if (hyq_spsa_new(2, x0, &o) != NULL) BUG("a=0 accepted");
    o.a = 0.2; o.c = NAN; if (hyq_spsa_new(2, x0, &o) != NULL) BUG("c=NAN accepted");

    hyq_spsa_options_init(&o);
    o.max_evals = 200000;
    opt = hyq_spsa_new(2, x0, &o);
    if (!opt || opt->abi != HYQ_ABI) BUG("spsa_new failed or wrong ABI");
    opt->ask(opt->self, &np, &pts);
    opt->tell(opt->self, y, NULL);
    if (opt->best(opt->self, xb, NULL) != HYQ_E_ARG) { opt->destroy(opt->self); BUG("best(x,NULL) != HYQ_E_ARG"); }
    if (opt->best(opt->self, NULL, &vb) != HYQ_E_ARG) { opt->destroy(opt->self); BUG("best(NULL,&v) != HYQ_E_ARG"); }
    if (!opt->error(opt->self) || opt->error(opt->self)[0] == '\0') { opt->destroy(opt->self); BUG("empty error()"); }
    for (k = 0; k < 50000; ++k) {
        double d0, d1;
        if (opt->ask(opt->self, &np, &pts) != HYQ_NEED_DATA) break;
        d0 = (pts[0] >= pts[2]) ? 1.0 : -1.0;
        d1 = (pts[1] >= pts[3]) ? 1.0 : -1.0;
        sum0 += d0; sum1 += d1;
        opt->tell(opt->self, y, NULL);
    }
    opt->destroy(opt->self);
    if (fabs(sum0 / 50000.0) > 0.02 || fabs(sum1 / 50000.0) > 0.02)
        BUG("Rademacher bias sum0=%.3f sum1=%.3f", sum0 / 50000.0, sum1 / 50000.0);
    HOLDS("protocol, partial NULLs, error(), Rademacher stats OK");
}

/* P11: isinf(lam) fast-path must never return +-Inf with HYQ_OK or mutate step_out on overflow. */
static int p11_gn_isinf_lam_overflow(void) {
    const double tmin = ldexp(1.0, -1074);
    const double J_ov[4] = {0.0, tmin, 0.0, tmin};
    const double r_ov[2] = {1.7e308, 1.7e308};
    double s_ov[2] = {77.0, 88.0};
    const double J_ok = tmin, r_ok = 1e300;
    double s_ok = 0.0;
    int rc = hyq_gauss_newton_step(2, 2, J_ov, r_ov, tmin, s_ov);
    if (rc == HYQ_OK && (!isfinite(s_ov[0]) || !isfinite(s_ov[1])))
        BUG("isinf(lam) returned HYQ_OK with non-finite step (%g, %g)", s_ov[0], s_ov[1]);
    if (rc != HYQ_E_NUMERIC)
        BUG("isinf(lam) overflow returned rc=%d (want HYQ_E_NUMERIC)", rc);
    if (s_ov[0] != 77.0 || s_ov[1] != 88.0)
        BUG("step_out partially overwritten (%g, %g) before overflow check", s_ov[0], s_ov[1]);
    rc = hyq_gauss_newton_step(1, 1, &J_ok, &r_ok, tmin, &s_ok);
    if (rc != HYQ_OK || !isfinite(s_ok) || fabs(s_ok + 1e300) > 1e286)
        BUG("finite subnormal limit failed: rc=%d s=%.17g (want -1e300)", rc, s_ok);
    HOLDS("isinf(lam) rejects overflow cleanly and solves finite subnormal limit");
}

/* P12: Multi-scale damped GN must not silently inflate damping via global ej + lam=DBL_TRUE_MIN clamp. */
static int p12_gn_multiscale_damped_equilibration(void) {
    const double Ja[4] = {1e170, 0.0, 0.0, 1.0}, ra[2] = {0.0, 1.0};
    const double Jb[4] = {1e300, 1e300, 0.0, 1.0}, rb[2] = {0.0, 1.0};
    const double Jc[4] = {1e10, 0.0, 0.0, 1e-155}, rc_v[2] = {0.0, 1e-155};
    double s[2];
    int rc;

    rc = hyq_gauss_newton_step(2, 2, Ja, ra, 1.0, s);
    if (rc != HYQ_OK || fabs(s[0]) > 1e-15 || fabs(s[1] + 0.5) > 1e-12)
        BUG("diag(1e170,1) lam=1: rc=%d s=(%.3e, %.16g) want (0, -0.5)", rc, s[0], s[1]);

    rc = hyq_gauss_newton_step(2, 2, Jb, rb, 1.0, s);
    if (rc != HYQ_OK || fabs(s[0] - (1.0 / 3.0)) > 1e-12 || fabs(s[1] + (1.0 / 3.0)) > 1e-12)
        BUG("coupled [[1e300,1e300],[0,1]] lam=1: rc=%d s=(%.16g, %.16g) want (+1/3, -1/3)", rc, s[0], s[1]);

    rc = hyq_gauss_newton_step(2, 2, Jc, rc_v, 1e-310, s);
    if (rc != HYQ_OK || fabs(s[0]) > 1e-15 || fabs(s[1] + 0.5) > 1e-12)
        BUG("diag(1e10,1e-155) lam=1e-310: rc=%d s=(%.3e, %.16g) want (0, -0.5)", rc, s[0], s[1]);

    HOLDS("multi-scale damped equilibration accurate across 300-decade column spans");
}

/* P13: Undamped column-graded rank deficiency must return HYQ_E_NUMERIC; 330-decade r with damping > 0 must not underflow rs. */
static int p13_gn_undamped_rank_and_wide_r(void) {
    const double Ja[4] = {1.0, 0.0, 0.0, 1e-16}, ra[2] = {1.0, 1.0};
    const double Jb[6] = {1.0, 1.1e-15, 1.0, 2.3e-15, 1.0, 1.1e-15}, rb[3] = {1.0, 0.3, -1.3};
    const double Jc[4] = {1e-300, 0.0, 0.0, 1e30}, rc_v[2] = {1e300, 1e-30};
    double s[2] = {42.0, 43.0};
    int rc;

    rc = hyq_gauss_newton_step(2, 2, Ja, ra, 0.0, s);
    if (rc != HYQ_E_NUMERIC || s[0] != 42.0 || s[1] != 43.0)
        BUG("undamped diag(1, 1e-16) returned rc=%d s=(%g,%g) (want HYQ_E_NUMERIC, untouched)", rc, s[0], s[1]);

    rc = hyq_gauss_newton_step(3, 2, Jb, rb, 0.0, s);
    if (rc != HYQ_E_NUMERIC)
        BUG("undamped rank-def 3x2 returned rc=%d s=(%.3e, %.3e) with ne_rel~0.12 (want HYQ_E_NUMERIC)", rc, s[0], s[1]);

    rc = hyq_gauss_newton_step(2, 2, Jc, rc_v, 1.0, s);
    if (rc != HYQ_OK || fabs(s[0] + 1.0) > 1e-14 || fabs(s[1] + 1e-60) > 1e-73)
        BUG("330-decade r with lam=1.0: rc=%d s=(%.16g, %.16g) want (-1.0, -1e-60)", rc, s[0], s[1]);

    HOLDS("undamped rank check and 330-decade r damped solve accurate");
}

typedef struct { const char *name; int (*fn)(void); } probe_t;
static const probe_t k_probes[] = {
    {"P01_gn_reflector_overflow", p01_gn_reflector_overflow},
    {"P02_gn_extreme_scale", p02_gn_extreme_scale},
    {"P03_gn_tiny_damping", p03_gn_tiny_damping},
    {"P04_gn_csne_divergence", p04_gn_csne_divergence},
    {"P05_gn_jte_overflow", p05_gn_jte_overflow},
    {"P06_spsa_midpoint_and_2ck_overflow", p06_spsa_midpoint_and_2ck_overflow},
    {"P07_spsa_ask_overflow_underflow", p07_spsa_ask_overflow_underflow},
    {"P08_gn_byte_overflow_before_deref", p08_gn_byte_overflow_before_deref},
    {"P09_gn_boundaries", p09_gn_boundaries},
    {"P10_spsa_protocol_and_stats", p10_spsa_protocol_and_stats},
    {"P11_gn_isinf_lam_overflow", p11_gn_isinf_lam_overflow},
    {"P12_gn_multiscale_damped_equilibration", p12_gn_multiscale_damped_equilibration},
    {"P13_gn_undamped_rank_and_wide_r", p13_gn_undamped_rank_and_wide_r}
};

int main(int argc, char **argv) {
    size_t i, n = sizeof(k_probes) / sizeof(k_probes[0]);
    if (argc < 2) {
        for (i = 0; i < n; ++i) printf("%s\n", k_probes[i].name);
        return 0;
    }
    for (i = 0; i < n; ++i) {
        if (strcmp(argv[1], k_probes[i].name) == 0) return k_probes[i].fn();
    }
    fprintf(stderr, "unknown probe %s\n", argv[1]);
    return 2;
}
