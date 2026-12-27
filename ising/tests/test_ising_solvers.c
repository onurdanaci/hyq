/* r024b kill gates for the qising solvers (C99): Ising linear solver with
 * invariant J, FP64 Krylov reference, binary / L0 least squares and LNS.
 * Reference values (energies, residuals, brute-force optima) are computed
 * here from the caller-side data, independently of the library. */
#include "qising/solvers.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...)                                \
    do {                                                \
        if (cond) {                                     \
            ++g_pass;                                   \
        } else {                                        \
            ++g_fail;                                   \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                        \
            printf("\n");                               \
        }                                               \
    } while (0)

static uint64_t t_state = 0x5eed0b5eULL;
static uint64_t t_next(void) {
    uint64_t z = (t_state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static double t_unif(double a, double b) { return a + (b - a) * ((double)(t_next() >> 11) * 0x1.0p-53); }
static int t_int(int m) { return (int)(t_next() % (uint64_t)m); }
static double t_gauss(void) {
    double u = t_unif(1e-12, 1.0), v = t_unif(0.0, 1.0);
    return sqrt(-2.0 * log(u)) * cos(6.283185307179586 * v);
}

/* ---- caller-side CSR ------------------------------------------------------ */
typedef struct {
    int nr, nc;
    int64_t *rp;
    int32_t *ci;
    double *v;
} Csr;

static Csr csr_from_dense(int nr, int nc, const double *d) {
    Csr A;
    int64_t nnz = 0;
    int i, j;
    A.nr = nr;
    A.nc = nc;
    for (i = 0; i < nr * nc; ++i) nnz += d[i] != 0.0;
    A.rp = (int64_t *)malloc(sizeof(int64_t) * (size_t)(nr + 1));
    A.ci = (int32_t *)malloc(sizeof(int32_t) * (size_t)(nnz ? nnz : 1));
    A.v = (double *)malloc(sizeof(double) * (size_t)(nnz ? nnz : 1));
    nnz = 0;
    A.rp[0] = 0;
    for (i = 0; i < nr; ++i) {
        for (j = 0; j < nc; ++j)
            if (d[i * nc + j] != 0.0) {
                A.ci[nnz] = j;
                A.v[nnz++] = d[i * nc + j];
            }
        A.rp[i + 1] = nnz;
    }
    return A;
}
static void csr_free(Csr *A) {
    free(A->rp);
    free(A->ci);
    free(A->v);
}
static void matvec(const Csr *A, const double *x, double *y) {
    int i;
    int64_t k;
    for (i = 0; i < A->nr; ++i) {
        double s = 0.0;
        for (k = A->rp[i]; k < A->rp[i + 1]; ++k) s += A->v[k] * x[A->ci[k]];
        y[i] = s;
    }
}
static double vnorm(const double *x, int n) {
    double s = 0.0;
    int i;
    for (i = 0; i < n; ++i) s += x[i] * x[i];
    return sqrt(s);
}
static double rel_res(const Csr *A, const double *x, const double *b) {
    double *r = (double *)malloc(sizeof(double) * (size_t)A->nr);
    double out;
    int i;
    matvec(A, x, r);
    for (i = 0; i < A->nr; ++i) r[i] = b[i] - r[i];
    out = vnorm(r, A->nr) / vnorm(b, A->nr);
    free(r);
    return out;
}

/* 2D 5-point operator -ex d_xx - ey d_yy on a g x g grid (Dirichlet). */
static double *poisson_dense(int g, double ex, double ey) {
    int n = g * g, i, j;
    double *d = (double *)calloc((size_t)n * (size_t)n, sizeof(double));
    for (i = 0; i < g; ++i)
        for (j = 0; j < g; ++j) {
            int p = i * g + j;
            d[p * n + p] = 2.0 * ex + 2.0 * ey;
            if (j > 0) d[p * n + p - 1] = -ex;
            if (j < g - 1) d[p * n + p + 1] = -ex;
            if (i > 0) d[p * n + p - g] = -ey;
            if (i < g - 1) d[p * n + p + g] = -ey;
        }
    return d;
}

static double now_sec(void) { return (double)clock() / (double)CLOCKS_PER_SEC; }

/* Ising solver options shared by the gates. */
static void ising_opts(qising_linsolve_options_t *o, int matrix_type, int bits, int iters) {
    qising_linsolve_options_init(o);
    o->matrix_type = matrix_type;
    o->precond = QISING_PRECOND_JACOBI;
    o->bits_per_var = bits;
    o->max_outer_iters = iters;
    o->rel_tol = 1e-9;
    o->inner_sample_opts.num_reads = 8;
    o->inner_sample_opts.num_sweeps = 200;
    o->inner_sample_opts.seed = 7;
}

/* Equal-budget random-spin control (Trap #2): the same outer loop, but every
 * inner read is one infinite-temperature sweep from a uniform state with no
 * polish, and there are num_reads * num_sweeps of them (equal flip budget,
 * num_sweeps times more exactly evaluated candidates). */
static void random_control(qising_linsolve_options_t *o) {
    int R = o->inner_sample_opts.num_reads * o->inner_sample_opts.num_sweeps;
    o->inner_sample_opts.num_reads = R;
    o->inner_sample_opts.num_sweeps = 1;
    o->inner_sample_opts.beta_min = 1e-300;
    o->inner_sample_opts.beta_max = 1e-300;
    o->inner_sample_opts.greedy_polish = 0;
}

static int solve(qising_context_t *ctx, const qising_linsolve_options_t *o, const Csr *A, const double *b,
                 double *x, int use_x0, qising_linsolve_stats_t *st) {
    qising_linsolver_t *s = NULL;
    int rc = qising_linsolver_create(ctx, o, &s);
    if (rc != QISING_OK) return rc;
    rc = qising_linsolver_analyze_csr(s, A->nr, A->nc, A->rp, A->ci);
    if (rc == QISING_OK) {
        qising_linsolve_stats_init(st);
        rc = qising_linsolver_solve_csr(s, A->v, b, x, use_x0, st);
    }
    qising_linsolver_destroy(s);
    return rc;
}

/* ---- 0. ABI surface ----------------------------------------------------------- */
static void test_abi(qising_context_t *ctx) {
    qising_linsolve_options_t o;
    qising_linsolve_stats_t st;
    qising_linsolver_t *s = NULL;
    double d[4] = {2.0, -1.0, -1.0, 2.0}, b[2] = {1.0, 0.0}, x[2] = {0.0, 0.0};
    Csr A = csr_from_dense(2, 2, d);
    int64_t bad_rp[3] = {1, 2, 4};
    int32_t dup_ci[4] = {0, 0, 0, 1}, oor_ci[4] = {0, 2, 0, 1};
    int8_t spins[4] = {1, -1, 2, 1};
    double u[2];
    CHECK(sizeof(qising_linsolve_options_t) == 208, "options size %zu", sizeof(qising_linsolve_options_t));
    CHECK(sizeof(qising_linsolve_stats_t) == 72, "stats size %zu", sizeof(qising_linsolve_stats_t));
    qising_linsolve_options_init(&o);
    CHECK(o.struct_size == sizeof o && o.matrix_type == QISING_MATRIX_GENERAL && o.precond == QISING_PRECOND_JACOBI &&
              o.encoding == QISING_ENC_BALANCED_BINARY && o.bits_per_var == 8 && o.max_outer_iters == 20 &&
              o.use_line_search == 0 && o.factored_cuda_sb == 0 && o.rel_tol == 1e-10 && o.atol == 0.0 &&
              o.inner_sample_opts.struct_size == sizeof(qising_sample_options_t),
          "linsolve defaults");
    CHECK(qising_linsolver_create(NULL, &o, &s) == QISING_E_ARG, "NULL ctx");
    o.bits_per_var = 1;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_E_ARG && s == NULL, "BALANCED B=1 rejected");
    o.bits_per_var = 54;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_E_ARG, "BALANCED B=54 rejected");
    o.bits_per_var = 53;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_OK, "BALANCED B=53 accepted");
    qising_linsolver_destroy(s);
    s = NULL;
    o.encoding = QISING_ENC_EQUAL_WEIGHT;
    o.bits_per_var = 0;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_E_ARG, "EQUAL B=0 rejected");
    o.bits_per_var = 1;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_OK, "EQUAL B=1 accepted");
    qising_linsolver_destroy(s);
    s = NULL;
    qising_linsolve_options_init(&o);
    o.struct_size = 7;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_E_ARG, "struct_size");
    qising_linsolve_options_init(&o);
    o.reserved = 1;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_E_ARG, "reserved");
    qising_linsolve_options_init(&o);
    o.max_outer_iters = 0;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_E_ARG, "max_outer_iters 0");
    qising_linsolve_options_init(&o);
    o.rel_tol = NAN;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_E_ARG, "NaN rel_tol");
    qising_linsolve_options_init(&o);
    o.inner_sample_opts.reserved = 3;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_E_ARG, "inner reserved");
    qising_linsolve_options_init(&o);
    o.matrix_type = 2;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_E_ARG, "matrix_type");
    /* solve before analyze, bad CSR, SPD shape / symmetry */
    qising_linsolve_options_init(&o);
    CHECK(qising_linsolver_create(ctx, NULL, &s) == QISING_OK, "default create");
    CHECK(qising_linsolver_solve_csr(s, A.v, b, x, 0, NULL) == QISING_E_ARG, "solve before analyze");
    CHECK(qising_linsolver_analyze_csr(s, 2, 2, bad_rp, A.ci) == QISING_E_ARG, "row_ptr[0] != 0");
    CHECK(qising_linsolver_analyze_csr(s, 2, 2, A.rp, dup_ci) == QISING_E_ARG, "duplicate column");
    CHECK(qising_linsolver_analyze_csr(s, 2, 2, A.rp, oor_ci) == QISING_E_ARG, "column out of range");
    CHECK(qising_linsolver_analyze_csr(s, 2, 2, A.rp, A.ci) == QISING_OK, "analyze");
    st.struct_size = 3;
    CHECK(qising_linsolver_solve_csr(s, A.v, b, x, 0, &st) == QISING_E_ARG, "stats struct_size");
    qising_linsolver_destroy(s);
    s = NULL;
    o.matrix_type = QISING_MATRIX_SPD;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_OK, "SPD create");
    CHECK(qising_linsolver_analyze_csr(s, 2, 3, A.rp, A.ci) == QISING_E_ARG, "SPD non-square");
    CHECK(qising_linsolver_analyze_csr(s, 2, 2, A.rp, A.ci) == QISING_OK, "SPD analyze");
    {
        double vn[4] = {2.0, -1.0, -0.5, 2.0}, vnan[4] = {2.0, NAN, -1.0, 2.0};
        CHECK(qising_linsolver_solve_csr(s, vn, b, x, 0, NULL) == QISING_E_ARG, "SPD with nonsymmetric A");
        CHECK(qising_linsolver_solve_csr(s, vnan, b, x, 0, NULL) == QISING_E_ARG, "NaN value");
        b[0] = INFINITY;
        CHECK(qising_linsolver_solve_csr(s, A.v, b, x, 0, NULL) == QISING_E_ARG, "Inf b");
        b[0] = 1.0;
        x[0] = NAN;
        CHECK(qising_linsolver_solve_csr(s, A.v, b, x, 1, NULL) == QISING_E_ARG, "NaN initial guess");
        x[0] = 0.0;
        CHECK(qising_linsolver_solve_csr(s, A.v, b, x, 2, NULL) == QISING_E_ARG, "use_initial_guess 2");
    }
    qising_linsolver_destroy(s);
    s = NULL;
    o.factored_cuda_sb = 1;
    CHECK(qising_linsolver_create(ctx, &o, &s) == QISING_OK, "factored create");
    qising_linsolver_analyze_csr(s, 2, 2, A.rp, A.ci);
    qising_linsolve_stats_init(&st);
    CHECK(qising_linsolver_solve_csr(s, A.v, b, x, 0, &st) == QISING_E_UNSUPPORTED && st.status == QISING_E_UNSUPPORTED,
          "factored_cuda_sb is r024c");
    qising_linsolver_destroy(s);
    s = NULL;
    /* EXT_PHYSICAL_QPU: the analyse-time embedding hook reports the r024d stub */
    qising_linsolve_options_init(&o);
    o.inner_sample_opts.backend = QISING_BACKEND_EXT_PHYSICAL_QPU;
    qising_linsolver_create(ctx, &o, &s);
    CHECK(qising_linsolver_analyze_csr(s, 2, 2, A.rp, A.ci) == QISING_E_UNSUPPORTED, "embedding hook");
    qising_linsolver_destroy(s);
    CHECK(qising_linsolve_decode(QISING_ENC_BALANCED_BINARY, 2, 2, spins, u) == QISING_E_ARG, "decode non-spin");
    CHECK(qising_linsolve_decode(QISING_ENC_BALANCED_BINARY, 1, 2, spins, u) == QISING_E_ARG, "decode B=1");
    csr_free(&A);
}

/* ---- 1. exact algebraic identity E_Ising(s) == f~(u(s)) ------------------------- */
static double ftilde(int n, const double *M, const double *u, const double *rho, double delta) {
    double q = 0.0, l = 0.0;
    int p, r;
    for (p = 0; p < n; ++p)
        for (r = 0; r < n; ++r) q += M[p * n + r] * u[p] * u[r];
    for (p = 0; p < n; ++p) l += u[p] * rho[p] / delta;
    return 0.5 * q - l;
}

static void identity_case(qising_context_t *ctx, int enc, int B, int symmetric) {
    enum { N = 6 };
    double M[N * N], rho[N], rho2[N], u[N];
    int8_t s[N * 53];
    int p, r, t, ok = 1, ok2 = 1;
    double worst = 0.0, worst2 = 0.0;
    qising_bqm_t *bqm = NULL;
    uint64_t h1 = 0, h2 = 0;
    Csr Mc;
    memset(M, 0, sizeof M);
    for (p = 0; p < N; ++p) {
        M[p * N + p] = t_unif(0.5, 2.0);
        for (r = p + 1; r < N; ++r)
            if (t_unif(0, 1) < 0.6) {
                double v = t_unif(-1, 1);
                M[p * N + r] = v;
                M[r * N + p] = symmetric ? v : t_unif(-1, 1); /* nonsymmetric: quadratic form of sym part */
            }
    }
    for (p = 0; p < N; ++p) {
        rho[p] = t_unif(-2, 2);
        rho2[p] = t_unif(-3, 3);
    }
    Mc = csr_from_dense(N, N, M);
    CHECK(qising_linsolve_encode_bqm(ctx, N, Mc.rp, Mc.ci, Mc.v, rho, 0.37, enc, B, &bqm) == QISING_OK,
          "encode enc=%d B=%d", enc, B);
    if (!bqm) {
        csr_free(&Mc);
        return;
    }
    qising_bqm_get_info(bqm, NULL, NULL, NULL, &h1, NULL);
    for (t = 0; t < 300; ++t) {
        double e = 0.0, f;
        for (p = 0; p < N * B; ++p) s[p] = (t_next() >> 63) ? 1 : -1;
        if (t == 0)
            for (p = 0; p < N * B; ++p) s[p] = -1;
        qising_bqm_eval_energy(bqm, QISING_VARTYPE_SPIN, s, &e);
        qising_linsolve_decode(enc, B, N, s, u);
        f = ftilde(N, M, u, rho, 0.37);
        if (fabs(e - f) > worst) worst = fabs(e - f);
        if (!(fabs(e - f) < 1e-12)) ok = 0;
        if (t == 0 && enc == QISING_ENC_BALANCED_BINARY)
            for (p = 0; p < N; ++p) CHECK(u[p] == 0.0, "all -1 decodes to exact 0.0");
    }
    CHECK(ok, "identity enc=%d B=%d sym=%d worst %.3e", enc, B, symmetric, worst);
    /* invariant J: new (rho, delta) through h / E_0 only */
    CHECK(qising_linsolve_reencode_rhs(ctx, bqm, N, Mc.rp, Mc.ci, Mc.v, rho2, 1.9e-3, enc, B) == QISING_OK, "reencode");
    qising_bqm_get_info(bqm, NULL, NULL, NULL, &h2, NULL);
    CHECK(h1 == h2, "topology hash unchanged by the h / E_0 update");
    for (t = 0; t < 300; ++t) {
        double e = 0.0, f;
        for (p = 0; p < N * B; ++p) s[p] = (t_next() >> 63) ? 1 : -1;
        qising_bqm_eval_energy(bqm, QISING_VARTYPE_SPIN, s, &e);
        qising_linsolve_decode(enc, B, N, s, u);
        f = ftilde(N, M, u, rho2, 1.9e-3);
        if (fabs(e - f) > worst2) worst2 = fabs(e - f);
        if (!(fabs(e - f) <= 1e-12 * (1.0 + fabs(f)))) ok2 = 0;
    }
    CHECK(ok2, "identity after reencode enc=%d B=%d worst %.3e", enc, B, worst2);
    CHECK(qising_linsolve_reencode_rhs(ctx, bqm, N - 1, Mc.rp, Mc.ci, Mc.v, rho2, 1.0, enc, B) == QISING_E_ARG,
          "reencode size mismatch");
    printf("  identity enc=%s B=%d sym=%d: max |E - f~| = %.2e (reencoded %.2e)\n",
           enc == QISING_ENC_BALANCED_BINARY ? "BALANCED" : "EQUAL", B, symmetric, worst, worst2);
    qising_bqm_destroy(bqm);
    csr_free(&Mc);
}

static void test_identity(qising_context_t *ctx) {
    double one = 1.0, rho = 0.0;
    int64_t rp[2] = {0, 1};
    int32_t ci[1] = {0};
    qising_bqm_t *b = NULL;
    int8_t s2[2];
    double u;
    int i, j;
    identity_case(ctx, QISING_ENC_BALANCED_BINARY, 2, 1);
    identity_case(ctx, QISING_ENC_BALANCED_BINARY, 4, 1);
    identity_case(ctx, QISING_ENC_BALANCED_BINARY, 6, 1);
    identity_case(ctx, QISING_ENC_BALANCED_BINARY, 6, 0);
    identity_case(ctx, QISING_ENC_EQUAL_WEIGHT, 1, 1);
    identity_case(ctx, QISING_ENC_EQUAL_WEIGHT, 2, 1);
    identity_case(ctx, QISING_ENC_EQUAL_WEIGHT, 4, 1);
    identity_case(ctx, QISING_ENC_EQUAL_WEIGHT, 4, 0);
    CHECK(qising_linsolve_encode_bqm(ctx, 1, rp, ci, &one, &rho, 1.0, QISING_ENC_BALANCED_BINARY, 1, &b) == QISING_E_ARG &&
              b == NULL,
          "encode BALANCED B=1 -> E_ARG");
    CHECK(qising_linsolve_encode_bqm(ctx, 1, rp, ci, &one, &rho, 0.0, QISING_ENC_BALANCED_BINARY, 2, &b) == QISING_E_ARG,
          "delta 0 rejected");
    /* grids: BALANCED B=2 -> {-1, -1/2, 0, 1/2}; EQUAL B=2 -> {-1, 0, 1} */
    for (i = 0; i < 2; ++i)
        for (j = 0; j < 2; ++j) {
            s2[0] = (int8_t)(i ? 1 : -1);
            s2[1] = (int8_t)(j ? 1 : -1);
            qising_linsolve_decode(QISING_ENC_BALANCED_BINARY, 2, 1, s2, &u);
            CHECK(u == (i ? (j ? -0.5 : -1.0) : (j ? 0.5 : 0.0)), "BALANCED B=2 grid (%d,%d) -> %g", i, j, u);
            qising_linsolve_decode(QISING_ENC_EQUAL_WEIGHT, 2, 1, s2, &u);
            CHECK(u == (double)(s2[0] + s2[1]) / 2.0, "EQUAL B=2 grid");
        }
}

/* ---- 2. SPD Poisson / anisotropic: Ising vs random control vs Krylov ------------ */
static void spd_case(qising_context_t *ctx, const char *name, int g, double ex, double ey, int bits, int iters) {
    int n = g * g, i, k, mono = 1;
    double *d = poisson_dense(g, ex, ey);
    Csr A = csr_from_dense(n, n, d);
    double *b = (double *)malloc(sizeof(double) * (size_t)n), *x = (double *)calloc((size_t)n, sizeof(double));
    qising_linsolve_options_t o, oc, ok;
    qising_linsolve_stats_t st, sc, sk, sk2, sp;
    double t0, t_is, t_ctl, t_kr, t_ic, prev = INFINITY;
    int rc;
    for (i = 0; i < n; ++i) b[i] = t_unif(-1, 1);
    ising_opts(&o, QISING_MATRIX_SPD, bits, iters);
    t0 = now_sec();
    rc = solve(ctx, &o, &A, b, x, 0, &st);
    t_is = now_sec() - t0;
    CHECK(rc == QISING_OK && st.status == 0 && st.rel_residual <= 1e-8, "%s: Ising rc %d status %d rel %.3e", name, rc,
          st.status, st.rel_residual);
    CHECK(fabs(rel_res(&A, x, b) - st.rel_residual) <= 1e-3 * st.rel_residual + 1e-15, "%s: reported residual is real",
          name);
    CHECK(st.num_logical_spins == n * bits && st.num_couplers > 0 && st.flags == 0, "%s: topology/flags", name);
    /* monotonic: the outer loop is deterministic, so the first k steps of a
       max_outer_iters = k solve are the first k steps of the full solve */
    for (k = 1; k <= st.outer_iters; ++k) {
        qising_linsolve_options_t ot = o;
        double *xt = (double *)calloc((size_t)n, sizeof(double));
        ot.max_outer_iters = k;
        solve(ctx, &ot, &A, b, xt, 0, &sp);
        if (sp.rel_residual > prev) mono = 0;
        prev = sp.rel_residual;
        free(xt);
    }
    CHECK(mono, "%s: residual non-increasing over all %d outer steps", name, st.outer_iters);
    /* equal-budget random-spin control, same outer loop and iteration budget */
    oc = o;
    random_control(&oc);
    memset(x, 0, sizeof(double) * (size_t)n);
    t0 = now_sec();
    rc = solve(ctx, &oc, &A, b, x, 0, &sc);
    t_ctl = now_sec() - t0;
    CHECK(rc == QISING_OK && sc.rel_residual > 1e3 * st.rel_residual && sc.rel_residual > 1e-6,
          "%s: Ising must beat the equal-budget random control (%.3e vs %.3e)", name, st.rel_residual, sc.rel_residual);
    CHECK(st.outer_iters <= 40, "%s: Ising outer steps %d <= 40", name, st.outer_iters);
    /* the acceptance rule keeps even random candidates from raising the residual */
    prev = INFINITY;
    mono = 1;
    for (k = 1; k <= 12; ++k) {
        qising_linsolve_options_t ot = oc;
        double *xt = (double *)calloc((size_t)n, sizeof(double));
        ot.max_outer_iters = k;
        solve(ctx, &ot, &A, b, xt, 0, &sp);
        if (sp.rel_residual > prev) mono = 0;
        prev = sp.rel_residual;
        free(xt);
    }
    CHECK(mono, "%s: random control residual non-increasing too", name);
    /* REF_KRYLOV_FP64 on the identical Jacobi preconditioner, and IC(0) */
    ok = o;
    ok.inner_sample_opts.backend = QISING_BACKEND_REF_KRYLOV_FP64;
    ok.max_outer_iters = 10 * n;
    memset(x, 0, sizeof(double) * (size_t)n);
    t0 = now_sec();
    rc = solve(ctx, &ok, &A, b, x, 0, &sk);
    t_kr = now_sec() - t0;
    CHECK(rc == QISING_OK && sk.status == 0 && (sk.flags & QISING_FLAG_EXACT_REF) && rel_res(&A, x, b) <= 1e-9,
          "%s: PCG Jacobi", name);
    ok.precond = QISING_PRECOND_IC0;
    memset(x, 0, sizeof(double) * (size_t)n);
    t0 = now_sec();
    rc = solve(ctx, &ok, &A, b, x, 0, &sk2);
    t_ic = now_sec() - t0;
    CHECK(rc == QISING_OK && sk2.status == 0 && sk2.outer_iters <= sk.outer_iters && rel_res(&A, x, b) <= 1e-9,
          "%s: PCG IC(0) (%d vs %d its)", name, sk2.outer_iters, sk.outer_iters);
    printf("  %-22s n=%3d | %-26s %5s %10s %8s\n", name, n, "method", "iters", "rel_res", "time_s");
    printf("  %-28s | %-26s %5d %10.2e %8.3f\n", "", "Ising SA (B bits, Jacobi)", st.outer_iters, st.rel_residual, t_is);
    printf("  %-28s | %-26s %5d %10.2e %8.3f\n", "", "random control (=budget)", sc.outer_iters, sc.rel_residual, t_ctl);
    printf("  %-28s | %-26s %5d %10.2e %8.3f\n", "", "REF_KRYLOV PCG Jacobi", sk.outer_iters, sk.rel_residual, t_kr);
    printf("  %-28s | %-26s %5d %10.2e %8.3f\n", "", "REF_KRYLOV PCG IC(0)", sk2.outer_iters, sk2.rel_residual, t_ic);
    printf("  %-28s   B=%d spins=%d couplers=%lld accept=%.2f box=%.2e\n", "", bits, st.num_logical_spins,
           (long long)st.num_couplers, st.mean_accept_rate, st.final_box_delta);
    free(d);
    free(b);
    free(x);
    csr_free(&A);
}

static void test_spd(qising_context_t *ctx) {
    spd_case(ctx, "2D Poisson 5x5", 5, 1.0, 1.0, 6, 80);
    spd_case(ctx, "anisotropic 5x5 (0.1:1)", 5, 0.1, 1.0, 6, 120);
}

/* ---- 3. zero RHS, indefinite, nonsymmetric, least squares, IC(0) shift -------- */
static void test_edges(qising_context_t *ctx) {
    qising_linsolve_options_t o;
    qising_linsolve_stats_t st;
    int i, j, rc;
    double *d = poisson_dense(4, 1.0, 1.0);
    Csr A = csr_from_dense(16, 16, d);
    double b[64], x[64], x2[64], ref[64];
    /* zero RHS: no division, nothing sampled */
    for (i = 0; i < 16; ++i) b[i] = 0.0;
    ising_opts(&o, QISING_MATRIX_SPD, 6, 50);
    for (i = 0; i < 16; ++i) x[i] = 5.0;
    rc = solve(ctx, &o, &A, b, x, 0, &st);
    CHECK(rc == QISING_OK && st.status == 0 && st.outer_iters == 0 && st.rel_residual == 0.0, "zero RHS short-circuit");
    for (i = 0; i < 16; ++i) CHECK(x[i] == 0.0, "zero RHS -> x = 0");
    o.inner_sample_opts.backend = QISING_BACKEND_REF_KRYLOV_FP64;
    rc = solve(ctx, &o, &A, b, x, 0, &st);
    CHECK(rc == QISING_OK && st.outer_iters == 0 && st.rel_residual == 0.0, "zero RHS Krylov");
    /* exact initial guess: converged at outer_iters == 0 */
    for (i = 0; i < 16; ++i) x[i] = 1.0;
    matvec(&A, x, b);
    ising_opts(&o, QISING_MATRIX_SPD, 6, 50);
    rc = solve(ctx, &o, &A, b, x, 1, &st);
    CHECK(rc == QISING_OK && st.status == 0 && st.outer_iters == 0, "exact initial guess");
    csr_free(&A);
    free(d);
    /* indefinite: negative diagonal, then positive diagonal with negative curvature */
    {
        double dn[16] = {2, -1, 0, 0, -1, -1, 0, 0, 0, 0, 2, 1, 0, 0, 1, 2};
        double di[36];
        Csr N = csr_from_dense(4, 4, dn);
        for (i = 0; i < 4; ++i) b[i] = 1.0;
        ising_opts(&o, QISING_MATRIX_SPD, 6, 50);
        CHECK(solve(ctx, &o, &N, b, x, 0, &st) == QISING_E_NUMERIC && st.status == QISING_E_NUMERIC, "negative diagonal (Ising)");
        o.inner_sample_opts.backend = QISING_BACKEND_REF_KRYLOV_FP64;
        CHECK(solve(ctx, &o, &N, b, x, 0, &st) == QISING_E_NUMERIC, "negative diagonal (Krylov)");
        csr_free(&N);
        memset(di, 0, sizeof di);
        for (i = 0; i < 6; ++i) {
            di[i * 6 + i] = 1.0;
            if (i + 1 < 6) di[i * 6 + i + 1] = di[(i + 1) * 6 + i] = (i % 2 == 0) ? 1.5 : 0.2;
        }
        N = csr_from_dense(6, 6, di);
        for (i = 0; i < 6; ++i) b[i] = (i % 2) ? -1.0 : 1.0;
        ising_opts(&o, QISING_MATRIX_SPD, 6, 50);
        rc = solve(ctx, &o, &N, b, x, 0, &st);
        CHECK(rc == QISING_E_NUMERIC, "positive diagonal, indefinite (Ising) rc %d", rc);
        o.inner_sample_opts.backend = QISING_BACKEND_REF_KRYLOV_FP64;
        rc = solve(ctx, &o, &N, b, x, 0, &st);
        CHECK(rc == QISING_E_NUMERIC, "positive diagonal, indefinite (PCG p^T A p <= 0) rc %d", rc);
        csr_free(&N);
    }
    /* nonsymmetric general: upwind convection-diffusion 1D, n = 20 */
    {
        enum { NN = 20 };
        double dg[NN * NN];
        Csr G;
        memset(dg, 0, sizeof dg);
        for (i = 0; i < NN; ++i) {
            dg[i * NN + i] = 3.0;
            if (i > 0) dg[i * NN + i - 1] = -1.8;
            if (i + 1 < NN) dg[i * NN + i + 1] = -0.6;
        }
        G = csr_from_dense(NN, NN, dg);
        for (i = 0; i < NN; ++i) b[i] = t_unif(-1, 1);
        ising_opts(&o, QISING_MATRIX_GENERAL, 6, 120);
        memset(x, 0, sizeof x);
        rc = solve(ctx, &o, &G, b, x, 0, &st);
        CHECK(rc == QISING_OK && st.status == 0 && rel_res(&G, x, b) <= 1e-8, "nonsymmetric GENERAL (Ising) rel %.3e its %d",
              rel_res(&G, x, b), st.outer_iters);
        printf("  nonsymmetric 1D upwind n=20 GENERAL: Ising %d steps rel %.2e accept %.2f\n", st.outer_iters,
               st.rel_residual, st.mean_accept_rate);
        {
            qising_linsolve_options_t oc = o;
            double prev = INFINITY;
            int mono = 1, kk;
            random_control(&oc);
            for (kk = 1; kk <= 12; ++kk) {
                oc.max_outer_iters = kk;
                memset(x2, 0, sizeof x2);
                solve(ctx, &oc, &G, b, x2, 0, &st);
                if (st.rel_residual > prev) mono = 0;
                prev = st.rel_residual;
            }
            CHECK(mono, "GENERAL random control: objective (residual) non-increasing");
        }
        o.inner_sample_opts.backend = QISING_BACKEND_REF_KRYLOV_FP64;
        o.max_outer_iters = 400;
        memset(x2, 0, sizeof x2);
        rc = solve(ctx, &o, &G, b, x2, 0, &st);
        CHECK(rc == QISING_OK && st.status == 0 && rel_res(&G, x2, b) <= 1e-9, "nonsymmetric CGLS");
        printf("  nonsymmetric 1D upwind n=20 GENERAL: CGLS %d its rel %.2e\n", st.outer_iters, st.rel_residual);
        /* line search opt-in stamps the flag (Trap #2 honesty) */
        ising_opts(&o, QISING_MATRIX_GENERAL, 6, 120);
        o.use_line_search = 1;
        memset(x, 0, sizeof x);
        rc = solve(ctx, &o, &G, b, x, 0, &st);
        CHECK(rc == QISING_OK && (st.flags & QISING_FLAG_LINE_SEARCH) && st.status == 0, "line search flagged rc %d status %d",
              rc, st.status);
        printf("  line search GENERAL: %d steps rel %.2e accept %.2f\n", st.outer_iters, st.rel_residual, st.mean_accept_rate);
        /* EQUAL_WEIGHT encoding also converges */
        ising_opts(&o, QISING_MATRIX_GENERAL, 4, 200);
        o.encoding = QISING_ENC_EQUAL_WEIGHT;
        memset(x, 0, sizeof x);
        rc = solve(ctx, &o, &G, b, x, 0, &st);
        CHECK(rc == QISING_OK && st.status == 0 && rel_res(&G, x, b) <= 1e-8, "EQUAL_WEIGHT B=4 GENERAL rel %.3e its %d",
              rel_res(&G, x, b), st.outer_iters);
        printf("  EQUAL_WEIGHT B=4 GENERAL: %d steps rel %.2e\n", st.outer_iters, st.rel_residual);
        csr_free(&G);
    }
    /* overdetermined least squares 30 x 10: Ising reaches the CGLS optimum */
    {
        enum { R = 30, C = 10 };
        double dr[R * C];
        Csr L;
        for (i = 0; i < R * C; ++i) dr[i] = (t_unif(0, 1) < 0.5) ? t_gauss() : 0.0;
        for (j = 0; j < C; ++j) dr[j * C + j] += 2.0; /* full column rank */
        L = csr_from_dense(R, C, dr);
        for (i = 0; i < R; ++i) b[i] = t_gauss();
        ising_opts(&o, QISING_MATRIX_GENERAL, 6, 120);
        o.inner_sample_opts.backend = QISING_BACKEND_REF_KRYLOV_FP64;
        o.max_outer_iters = 300;
        memset(ref, 0, sizeof ref);
        rc = solve(ctx, &o, &L, b, ref, 0, &st);
        CHECK(rc == QISING_OK && st.status == 0, "LS CGLS");
        ising_opts(&o, QISING_MATRIX_GENERAL, 6, 120);
        memset(x, 0, sizeof x);
        rc = solve(ctx, &o, &L, b, x, 0, &st);
        {
            double e = 0.0, m = 0.0;
            for (j = 0; j < C; ++j) {
                e = fmax(e, fabs(x[j] - ref[j]));
                m = fmax(m, fabs(ref[j]));
            }
            CHECK(rc == QISING_OK && st.status == 0 && e <= 1e-6 * m, "overdetermined LS: |x - x_cgls| %.2e", e / m);
            printf("  overdetermined LS 30x10: Ising %d steps, max|x - x_CGLS|/max|x| = %.2e\n", st.outer_iters, e / m);
        }
        csr_free(&L);
    }
    /* IC(0) breakdown on an SPD matrix (Kershaw): shifted factor, still converges */
    {
        double dk[16] = {3, -2, 0, 2, -2, 3, -2, 0, 0, -2, 3, -2, 2, 0, -2, 3};
        Csr K = csr_from_dense(4, 4, dk);
        for (i = 0; i < 4; ++i) b[i] = (double)(i + 1);
        ising_opts(&o, QISING_MATRIX_SPD, 6, 100);
        o.inner_sample_opts.backend = QISING_BACKEND_REF_KRYLOV_FP64;
        o.precond = QISING_PRECOND_IC0;
        memset(x, 0, sizeof x);
        rc = solve(ctx, &o, &K, b, x, 0, &st);
        CHECK(rc == QISING_OK && st.status == 0 && (st.flags & QISING_FLAG_IC0_SHIFTED) && rel_res(&K, x, b) <= 1e-9,
              "Kershaw IC(0) shift rc %d flags %x", rc, st.flags);
        csr_free(&K);
    }
    /* Cauchy underestimates the step 50x (kappa ~ 200): the box must grow */
    {
        double dc[4] = {1.0, 0.99, 0.99, 1.0}, bc[2] = {1.0, 0.0}, xc[2] = {0.0, 0.0};
        Csr Cc = csr_from_dense(2, 2, dc);
        ising_opts(&o, QISING_MATRIX_SPD, 6, 40);
        rc = solve(ctx, &o, &Cc, bc, xc, 0, &st);
        CHECK(rc == QISING_OK && st.status == 0 && rel_res(&Cc, xc, bc) <= 1e-8, "box growth kappa 200: rc %d rel %.3e its %d",
              rc, rel_res(&Cc, xc, bc), st.outer_iters);
        printf("  2x2 kappa=200, Cauchy 50x short: Ising %d steps rel %.2e\n", st.outer_iters, st.rel_residual);
        csr_free(&Cc);
    }
    /* indefinite with g^T A g > 0 at x0: caught on the sampled step d^T A d <= 0 */
    {
        double dd[4] = {1.0, 2.0, 2.0, 1.0}, bd[2] = {1.0, 0.2}, xd[2] = {0.0, 0.0};
        Csr D2 = csr_from_dense(2, 2, dd);
        ising_opts(&o, QISING_MATRIX_SPD, 6, 50);
        rc = solve(ctx, &o, &D2, bd, xd, 0, &st);
        CHECK(rc == QISING_E_NUMERIC && strstr(qising_context_last_error(ctx), "d^T A d") != NULL,
              "indefinite caught on the sampled step: rc %d (%s)", rc, qising_context_last_error(ctx));
        csr_free(&D2);
    }
    /* diagonal spanning 1e-3 .. 1e3: Jacobi equilibration carries the grid */
    {
        double *dp = poisson_dense(4, 1.0, 1.0), sc[16];
        Csr Pd;
        qising_linsolve_stats_t sn;
        for (i = 0; i < 16; ++i) sc[i] = pow(10.0, -1.5 + (double)(i % 4));
        for (i = 0; i < 16; ++i)
            for (j = 0; j < 16; ++j) dp[i * 16 + j] *= sc[i] * sc[j];
        Pd = csr_from_dense(16, 16, dp);
        for (i = 0; i < 16; ++i) b[i] = t_unif(-1, 1);
        ising_opts(&o, QISING_MATRIX_SPD, 6, 40);
        memset(x, 0, sizeof x);
        rc = solve(ctx, &o, &Pd, b, x, 0, &st);
        CHECK(rc == QISING_OK && st.status == 0 && rel_res(&Pd, x, b) <= 1e-8, "varying diagonal (Jacobi): rel %.3e its %d",
              rel_res(&Pd, x, b), st.outer_iters);
        o.precond = QISING_PRECOND_NONE;
        memset(x, 0, sizeof x);
        solve(ctx, &o, &Pd, b, x, 0, &sn);
        printf("  diagonal 1e-3..1e3 (n=16, 40 steps): Jacobi %d steps rel %.2e | no precond rel %.2e\n", st.outer_iters,
               st.rel_residual, sn.rel_residual);
        free(dp);
        csr_free(&Pd);
    }
    /* power-of-two scale invariance (Trap #30): A 2^300, b 2^-200 -> x 2^-500 */
    {
        double *dp = poisson_dense(4, 1.0, 0.5);
        Csr P = csr_from_dense(16, 16, dp), Q = csr_from_dense(16, 16, dp);
        int64_t kk;
        double bs[16];
        int back, same;
        for (kk = 0; kk < Q.rp[16]; ++kk) Q.v[kk] = ldexp(Q.v[kk], 300);
        for (i = 0; i < 16; ++i) {
            b[i] = t_unif(-1, 1);
            bs[i] = ldexp(b[i], -200);
        }
        for (back = 0; back < 2; ++back) {
            qising_linsolve_stats_t s1, s2;
            ising_opts(&o, QISING_MATRIX_SPD, 6, 40);
            if (back) o.inner_sample_opts.backend = QISING_BACKEND_REF_KRYLOV_FP64;
            memset(x, 0, sizeof x);
            memset(x2, 0, sizeof x2);
            solve(ctx, &o, &P, b, x, 0, &s1);
            solve(ctx, &o, &Q, bs, x2, 0, &s2);
            same = s1.outer_iters == s2.outer_iters && s1.rel_residual == s2.rel_residual;
            for (i = 0; i < 16; ++i) same = same && ldexp(x[i], -500) == x2[i];
            CHECK(same, "scale invariance %s", back ? "Krylov" : "Ising");
        }
        free(dp);
        csr_free(&P);
        csr_free(&Q);
    }
}

/* ---- 4a. planted binary / L0 compressed sensing ------------------------------ */
/* Gray-code brute force of 1/2 ||A x - b||^2 + lam |x| over {0,1}^N. */
static double cs_brute(int M, int N, const double *dA, const double *b, double lam, uint32_t *best_mask, int *nbest) {
    double r[64], ebest = INFINITY;
    uint32_t g = 0, k;
    int i, pc = 0;
    for (i = 0; i < M; ++i) r[i] = -b[i];
    *nbest = 0;
    for (k = 0;; ++k) {
        double e = 0.0;
        for (i = 0; i < M; ++i) e += r[i] * r[i];
        e = 0.5 * e + lam * pc;
        if (e < ebest - 1e-12) {
            ebest = e;
            *best_mask = g;
            *nbest = 1;
        } else if (fabs(e - ebest) <= 1e-12) {
            ++*nbest;
        }
        if (k + 1 == (1u << N)) break;
        {
            int j = 0;
            uint32_t t = k + 1;
            while (!(t & 1u)) {
                t >>= 1;
                ++j;
            }
            g ^= 1u << j;
            if (g >> j & 1u) {
                ++pc;
                for (i = 0; i < M; ++i) r[i] += dA[i * N + j];
            } else {
                --pc;
                for (i = 0; i < M; ++i) r[i] -= dA[i * N + j];
            }
        }
    }
    return ebest;
}

static void test_binary_ls(qising_context_t *ctx) {
    enum { M = 16, N = 20, TRIALS = 4 };
    double dA[M * N], b[M], lam = 0.1, res = -1.0;
    int8_t xs[N], xo[N];
    int i, j, k, tr, ok, nbest = 0, fixed_total = 0, all_exact = 1;
    qising_sample_options_t so;
    for (tr = 0; tr < TRIALS; ++tr) {
        Csr A;
        qising_sampleset_t *set = NULL;
        uint32_t best_mask = 0;
        double ebest;
        for (i = 0; i < M * N; ++i) dA[i] = (t_unif(0, 1) < 0.25) ? t_gauss() : 0.0;
        for (j = 0; j < N; ++j) { /* unit columns */
            double c = 0.0;
            for (i = 0; i < M; ++i) c += dA[i * N + j] * dA[i * N + j];
            c = c > 0.0 ? 1.0 / sqrt(c) : 0.0;
            for (i = 0; i < M; ++i) dA[i * N + j] *= c;
        }
        memset(xs, 0, sizeof xs);
        for (k = 0; k < 4;) {
            j = t_int(N);
            if (!xs[j]) {
                xs[j] = 1;
                ++k;
            }
        }
        A = csr_from_dense(M, N, dA);
        {
            double xd[N];
            for (j = 0; j < N; ++j) xd[j] = xs[j];
            matvec(&A, xd, b);
        }
        ebest = cs_brute(M, N, dA, b, lam, &best_mask, &nbest);
        ok = nbest == 1;
        for (j = 0; j < N; ++j) ok = ok && ((best_mask >> j & 1u) == (uint32_t)xs[j]);
        CHECK(ok, "trial %d: planted support is the unique brute-force optimum", tr);
        qising_sample_options_init(&so);
        so.num_reads = 16;
        so.num_sweeps = 500;
        so.seed = 11 + (uint64_t)tr;
        CHECK(qising_solve_binary_least_squares_csr(ctx, M, N, A.rp, A.ci, A.v, b, lam, &so, xo, &res, &set) == QISING_OK &&
                  set,
              "binary LS solve");
        if (!set) {
            csr_free(&A);
            continue;
        }
        ok = 1;
        for (j = 0; j < N; ++j) ok = ok && xo[j] == xs[j];
        all_exact = all_exact && ok;
        CHECK(ok, "trial %d: exact support recovery", tr);
        CHECK(set->vartype == QISING_VARTYPE_BINARY && (set->flags & QISING_FLAG_PRESOLVED), "trial %d: presolve ran", tr);
        CHECK(fabs(set->min_energy - ebest) <= 1e-12, "trial %d: QUBO energy = brute-force optimum (%.15g vs %.15g)", tr,
              set->min_energy, ebest);
        CHECK(res >= 0.0 && res <= 1e-12, "trial %d: residual %.3e", tr, res);
        printf("  binary LS M=%d N=%d k=4 trial %d: support %s, QPBO fixed %2d / %d vars, E = %.6f\n", M, N, tr,
               ok ? "exact" : "WRONG", set->vars_fixed_presolve, N, set->min_energy);
        fixed_total += set->vars_fixed_presolve;
        qising_sampleset_free(set);
        if (tr == TRIALS - 1)
            CHECK(qising_solve_binary_least_squares_csr(ctx, M, N, A.rp, A.ci, A.v, b, -1.0, &so, xo, NULL, NULL) ==
                      QISING_E_ARG,
                  "negative l0 penalty");
        csr_free(&A);
    }
    CHECK(all_exact && fixed_total > 0, "QPBO fixed %d vars over %d planted trials", fixed_total, TRIALS);
    /* QPBO-friendly planted instance: near-orthogonal dyadic columns (A = I + 1/4 band),
       so the QUBO is nearly separable and roof duality must fix most variables */
    {
        enum { P = 12 };
        double dB[P * P], bb[P], xd[P];
        int8_t xt[P], xr[P];
        Csr B;
        qising_sampleset_t *set = NULL;
        memset(dB, 0, sizeof dB);
        for (i = 0; i < P; ++i) {
            dB[i * P + i] = 1.0;
            if (i + 1 < P) dB[i * P + i + 1] = (i & 1) ? -0.25 : 0.25;
            xt[i] = (int8_t)(i % 3 == 0);
            xd[i] = xt[i];
        }
        B = csr_from_dense(P, P, dB);
        matvec(&B, xd, bb);
        qising_sample_options_init(&so);
        so.num_reads = 8;
        so.num_sweeps = 200;
        so.seed = 5;
        CHECK(qising_solve_binary_least_squares_csr(ctx, P, P, B.rp, B.ci, B.v, bb, 0.125, &so, xr, &res, &set) == QISING_OK &&
                  set,
              "QPBO-friendly binary LS solve");
        ok = set != NULL;
        for (j = 0; j < P; ++j) ok = ok && xr[j] == xt[j];
        CHECK(ok && set->vars_fixed_presolve >= P / 2, "QPBO-friendly instance: support exact, %d / %d vars fixed by QPBO",
              set ? set->vars_fixed_presolve : -1, P);
        printf("  binary LS QPBO-friendly P=%d (A = I + 1/4 band): support %s, QPBO fixed %d / %d vars\n", P,
               ok ? "exact" : "WRONG", set ? set->vars_fixed_presolve : -1, P);
        qising_sampleset_free(set);
        csr_free(&B);
    }
}

/* ---- 4b. LNS on N = 200 sparse Ising ---------------------------------------- */
static double raw_ising(int n, const double *h, int m, const int *r, const int *c, const double *v, const int8_t *s) {
    double e = 0.0;
    int i;
    for (i = 0; i < n; ++i) e += h[i] * s[i];
    for (i = 0; i < m; ++i) e += v[i] * s[r[i]] * s[c[i]];
    return e;
}

static void test_lns(qising_context_t *ctx) {
    enum { N = 200, MAXM = 600 };
    static double h[N], v[MAXM];
    static int r[MAXM], c[MAXM];
    static int32_t r32[MAXM], c32[MAXM];
    int m = 0, i, t, it = 40;
    qising_bqm_t *bqm = NULL;
    qising_sample_options_t so, sf;
    qising_sampleset_t *best = NULL, *one = NULL, *full = NULL;
    double e_lns, e_one, e_rand = INFINITY, e_full;
    int8_t s[N];
    for (i = 0; i < N; ++i) h[i] = 0.1 * t_unif(-1, 1);
    for (i = 0; i < N; ++i) { /* ring + random chords: sparse, frustrated */
        r[m] = i;
        c[m] = (i + 1) % N;
        v[m++] = (t_next() >> 63) ? 1.0 : -1.0;
    }
    while (m < 3 * N / 2 + N / 2) {
        int a = t_int(N), b2 = t_int(N);
        if (a == b2) continue;
        r[m] = a;
        c[m] = b2;
        v[m++] = (t_next() >> 63) ? 1.0 : -1.0;
    }
    for (i = 0; i < m; ++i) {
        r32[i] = r[i];
        c32[i] = c[i];
    }
    CHECK(qising_bqm_create_ising_coo(ctx, N, h, m, r32, c32, v, 0.0, &bqm) == QISING_OK, "LNS model");
    qising_sample_options_init(&so);
    so.num_reads = 4;
    so.num_sweeps = 100;
    so.seed = 3;
    CHECK(qising_solve_bqm_lns(ctx, bqm, 40, it, &so, &best) == QISING_OK && best, "LNS run");
    if (!best) return;
    e_lns = best->min_energy;
    CHECK(fabs(raw_ising(N, h, m, r, c, v, best->samples) - e_lns) <= 1e-9, "LNS energy is exact");
    CHECK(best->num_reads == 1 && best->num_vars == N && best->vartype == QISING_VARTYPE_SPIN, "LNS set shape");
    { /* final polish: the returned state is 1-flip optimal */
        int opt = 1;
        for (i = 0; i < N; ++i) {
            double e2;
            memcpy(s, best->samples, N);
            s[i] = (int8_t)-s[i];
            e2 = raw_ising(N, h, m, r, c, v, s);
            if (e2 < e_lns - 1e-12) opt = 0;
        }
        CHECK(opt, "LNS result is 1-flip optimal");
    }
    { /* splices never raise the energy, even with a random sub-solver */
        qising_sample_options_t sw = so;
        qising_sampleset_t *inc = NULL, *weak = NULL;
        sw.num_sweeps = 1;
        sw.beta_min = sw.beta_max = 1e-300;
        sw.greedy_polish = 0;
        qising_solve_bqm_lns(ctx, bqm, 40, 0, &sw, &inc);
        qising_solve_bqm_lns(ctx, bqm, 40, 30, &sw, &weak);
        CHECK(inc && weak && weak->min_energy <= inc->min_energy, "weak sub-solver: %.3f <= incumbent %.3f",
              weak ? weak->min_energy : 0.0, inc ? inc->min_energy : 0.0);
        qising_sampleset_free(inc);
        qising_sampleset_free(weak);
    }
    CHECK(qising_solve_bqm_lns(ctx, bqm, 40, 1, &so, &one) == QISING_OK, "single-shot run");
    e_one = one->min_energy;
    /* random baseline: as many uniform states as LNS sub-reads were drawn */
    for (t = 0; t < it * so.num_reads * 50; ++t) {
        double e;
        for (i = 0; i < N; ++i) s[i] = (t_next() >> 63) ? 1 : -1;
        e = raw_ising(N, h, m, r, c, v, s);
        if (e < e_rand) e_rand = e;
    }
    /* information: full-model SA with the same total sweep-spin budget */
    sf = so;
    sf.num_sweeps = so.num_sweeps * it * 40 / N;
    qising_sample_bqm(ctx, bqm, &sf, &full);
    e_full = full ? full->min_energy : NAN;
    CHECK(e_lns < e_rand, "LNS %.3f beats random %.3f", e_lns, e_rand);
    CHECK(e_lns < e_one, "LNS %.3f beats single-shot truncated %.3f", e_lns, e_one);
    /* exact fold: the incumbent sub-configuration is in every sub-search space,
       so a strong sub-solver makes (almost) every splice non-worsening */
    CHECK(best->mean_accept_rate >= 0.9, "LNS splice acceptance %.2f >= 0.9 (exact complement fold)", best->mean_accept_rate);
    CHECK(e_lns <= 0.95 * e_full, "LNS %.3f within 5%% of full-model SA %.3f", e_lns, e_full);
    printf("  LNS N=200 m=%d sub=40 iters=%d: E_lns = %.4f | single-shot = %.4f | random(%d) = %.4f | full SA "
           "(equal sweep-spins) = %.4f | accept = %.2f\n",
           m, it, e_lns, e_one, it * so.num_reads * 50, e_rand, e_full, best->mean_accept_rate);
    qising_sampleset_free(best);
    qising_sampleset_free(one);
    qising_sampleset_free(full);
    one = NULL;
    CHECK(qising_solve_bqm_lns(ctx, bqm, 0, 3, &so, &one) == QISING_E_ARG && one == NULL, "subproblem_size 0 rejected");
    CHECK(qising_solve_bqm_lns(ctx, bqm, 10, -1, &so, &one) == QISING_E_ARG, "negative iterations rejected");
    { /* 2-spin neighbourhoods, random sub-solver: only the final polish makes the result 1-flip optimal */
        qising_sample_options_t sw = so;
        int opt = 1, sd;
        sw.num_sweeps = 1;
        sw.beta_min = sw.beta_max = 1e-300;
        for (sd = 0; sd < 6; ++sd) {
            qising_sampleset_t *wp = NULL;
            sw.seed = 100 + (uint64_t)sd;
            qising_solve_bqm_lns(ctx, bqm, 2, 60, &sw, &wp);
            for (i = 0; wp && i < N; ++i) {
                memcpy(s, wp->samples, N);
                s[i] = (int8_t)-s[i];
                if (raw_ising(N, h, m, r, c, v, s) < wp->min_energy - 1e-12) opt = 0;
            }
            if (!wp) opt = 0;
            qising_sampleset_free(wp);
        }
        CHECK(opt, "LNS final polish leaves 1-flip optima (6 seeds)");
    }
    qising_bqm_destroy(bqm);
    { /* open chain, exact ground state by dynamic programming: LNS must reach it */
        enum { NC = 80 };
        double hc[NC], jc[NC - 1], V[2], W[2], edp;
        int32_t rr[NC - 1], cc[NC - 1];
        qising_bqm_t *ch = NULL;
        qising_sampleset_t *cs = NULL;
        int a2, b3;
        for (i = 0; i < NC; ++i) hc[i] = t_unif(-1.5, 1.5);
        for (i = 0; i + 1 < NC; ++i) {
            jc[i] = t_unif(-1, 1);
            rr[i] = i;
            cc[i] = i + 1;
        }
        V[0] = -hc[0]; /* index 0: s = -1, 1: s = +1 */
        V[1] = hc[0];
        for (i = 1; i < NC; ++i) {
            for (a2 = 0; a2 < 2; ++a2) {
                double sa = a2 ? 1.0 : -1.0, best2 = INFINITY;
                for (b3 = 0; b3 < 2; ++b3) {
                    double sb = b3 ? 1.0 : -1.0, e2 = V[b3] + jc[i - 1] * sa * sb;
                    if (e2 < best2) best2 = e2;
                }
                W[a2] = best2 + hc[i] * sa;
            }
            V[0] = W[0];
            V[1] = W[1];
        }
        edp = V[0] < V[1] ? V[0] : V[1];
        qising_bqm_create_ising_coo(ctx, NC, hc, NC - 1, rr, cc, jc, 0.0, &ch);
        CHECK(qising_solve_bqm_lns(ctx, ch, 16, 40, &so, &cs) == QISING_OK && cs, "chain LNS");
        CHECK(cs && fabs(cs->min_energy - edp) <= 1e-9, "chain LNS reaches the DP ground state (%.12f vs %.12f)",
              cs ? cs->min_energy : 0.0, edp);
        printf("  chain N=%d sub=16 iters=40: E_lns = %.9f, E_dp = %.9f\n", NC, cs ? cs->min_energy : 0.0, edp);
        qising_sampleset_free(cs);
        qising_bqm_destroy(ch);
    }
    /* binary model: bits out, exact energy */
    {
        double q[3] = {1.0, -2.0, 1.0}, qq[2] = {-1.5, 2.0};
        int32_t qr[2] = {0, 1}, qc[2] = {1, 2};
        qising_bqm_t *qb = NULL;
        double e = 0.0;
        qising_bqm_create_qubo_coo(ctx, 3, q, 2, qr, qc, qq, 0.25, &qb);
        CHECK(qising_solve_bqm_lns(ctx, qb, 2, 5, &so, &best) == QISING_OK && best->vartype == QISING_VARTYPE_BINARY,
              "LNS binary model");
        for (i = 0; i < 3; ++i) CHECK(best->samples[i] == 0 || best->samples[i] == 1, "bits out");
        qising_bqm_eval_energy(qb, QISING_VARTYPE_BINARY, best->samples, &e);
        CHECK(e == best->min_energy && e == 0.25 - 2.5, "binary LNS optimum %g", e);
        qising_sampleset_free(best);
        qising_bqm_destroy(qb);
    }
}

int main(void) {
    qising_context_t *ctx = NULL;
    if (qising_context_create(&ctx) != QISING_OK) return 2;
    test_abi(ctx);
    test_identity(ctx);
    test_spd(ctx);
    test_edges(ctx);
    test_binary_ls(ctx);
    test_lns(ctx);
    qising_context_destroy(ctx);
    printf("test_ising_solvers: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
