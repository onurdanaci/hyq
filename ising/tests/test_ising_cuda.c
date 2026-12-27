/* r024c kill gates for the qising CUDA backends (laptop-01 RTX 3050 Ti, sm_86)
 * and the clean CPU stub (Air, laptop-02). Linked statically against the
 * library objects so the internal trajectory hook (qisingi_*) is reachable.
 *
 *   1 factored W^T M (W phi(X)) vs explicit hollow J trajectory parity
 *   2 strong-field homogenized-h gauge invariance (|h|_inf > 5 |J|_2)
 *   3 CUDA_PT SAMPLE_DIST TVD vs exact 2^12 Boltzmann + bitwise determinism
 *   4 synthetic vram limit -> clean E_MEMORY, full recovery on the next call
 *   6 G1-like 800-node Max-Cut (quality + wall time)
 *   7 stub: every CUDA entry point is E_UNSUPPORTED without CUDA
 *   + factored / explicit CUDA linear solves, caller stream, determinism   */
#define _POSIX_C_SOURCE 200809L
#include "qising/core.h"
#include "qising/solvers.h"
#include "qising_gpu_iface.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef QISING_TEST_CUDA
/* the five CUDA runtime calls used here (cudart's own headers are not -pedantic C99);
 * cudaError_t is an int enum and cudaStream_t a pointer, so these match the ABI */
typedef void *cudaStream_t;
int cudaStreamCreateWithFlags(cudaStream_t *stream, unsigned int flags);
int cudaStreamDestroy(cudaStream_t stream);
int cudaStreamQuery(cudaStream_t stream);
int cudaSetDevice(int device);
int cudaGetDevice(int *device);
#define cudaStreamNonBlocking 0x01u
#define cudaSuccess 0
#endif

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (cond) {                                         \
            ++g_pass;                                       \
        } else {                                            \
            ++g_fail;                                       \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);     \
            printf(__VA_ARGS__);                            \
            printf("\n");                                   \
        }                                                   \
    } while (0)

static uint64_t t_state = 0x2545F4914F6CDD1DULL;
static uint64_t t_next(void) {
    t_state ^= t_state << 13;
    t_state ^= t_state >> 7;
    t_state ^= t_state << 17;
    return t_state;
}
static double t_unif(double a, double b) { return a + (b - a) * ((double)(t_next() >> 11) * 0x1.0p-53); }

static double now_wall(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

/* ---- small dense spin models ---------------------------------------------------- */
typedef struct {
    int n, m;
    int32_t r[512], c[512];
    double j[512], h[64];
} Model;

static double model_energy(const Model *M, const int8_t *s) {
    double e = 0.0;
    int i;
    for (i = 0; i < M->n; ++i) e += M->h[i] * s[i];
    for (i = 0; i < M->m; ++i) e += M->j[i] * s[M->r[i]] * s[M->c[i]];
    return e;
}

static double brute_ground(const Model *M) {
    int8_t s[64];
    double best = HUGE_VAL;
    uint32_t mask, i;
    for (mask = 0; mask < (1u << M->n); ++mask) {
        double e;
        for (i = 0; i < (uint32_t)M->n; ++i) s[i] = (mask >> i) & 1u ? 1 : -1;
        e = model_energy(M, s);
        if (e < best) best = e;
    }
    return best;
}

static qising_bqm_t *make_bqm(qising_context_t *ctx, const Model *M) {
    qising_bqm_t *b = NULL;
    if (qising_bqm_create_ising_coo(ctx, M->n, M->h, M->m, M->r, M->c, M->j, 0.0, &b) != QISING_OK) return NULL;
    return b;
}

static int run_sampler_p(qising_context_t *ctx, const qising_bqm_t *b, int backend, int mode, int reads, int sweeps, uint64_t seed,
                         int polish, qising_sampleset_t **out) {
    qising_sample_options_t o;
    qising_sample_options_init(&o);
    o.backend = backend;
    o.mode = mode;
    o.num_reads = reads;
    o.num_sweeps = sweeps;
    o.seed = seed;
    if (polish >= 0) o.greedy_polish = polish;
    return qising_sample_bqm(ctx, b, &o, out);
}

static int run_sampler(qising_context_t *ctx, const qising_bqm_t *b, int backend, int mode, int reads, int sweeps, uint64_t seed,
                       qising_sampleset_t **out) {
    return run_sampler_p(ctx, b, backend, mode, reads, sweeps, seed, -1, out);
}

/* ---- 7. stub ----------------------------------------------------------------------------- */
static void test_stub(qising_context_t *ctx) {
    Model M;
    qising_bqm_t *b;
    int be;
    char err[256] = {0};
    double x[8];
    memset(&M, 0, sizeof M);
    M.n = 3;
    M.m = 2;
    M.r[0] = 0, M.c[0] = 1, M.j[0] = -1.0;
    M.r[1] = 1, M.c[1] = 2, M.j[1] = 0.5;
    b = make_bqm(ctx, &M);
    for (be = QISING_BACKEND_CUDA_BSB; be <= QISING_BACKEND_CUDA_PT; ++be) {
        qising_sampleset_t *ss = NULL;
        CHECK(run_sampler(ctx, b, be, QISING_MODE_OPTIMIZE, 4, 10, 1, &ss) == QISING_E_UNSUPPORTED && ss == NULL &&
                  strstr(qising_context_last_error(ctx), "USE_CUDA=0") != NULL,
              "stub: backend %d -> E_UNSUPPORTED (%s)", be, qising_context_last_error(ctx));
    }
    {
        qisingi_model_view v;
        int64_t rp[2] = {0, 0};
        double h[1] = {0.0};
        memset(&v, 0, sizeof v);
        v.n = 1;
        v.row_ptr = rp;
        v.h = h;
        CHECK(qisingi_gpu_sb_trajectory(&v, NULL, 1, 0, 1, 1, 0, x, err, sizeof err) == QISING_E_UNSUPPORTED,
              "stub: trajectory hook -> E_UNSUPPORTED");
    }
    {
        qising_linsolve_options_t o;
        qising_linsolver_t *s = NULL;
        qising_linsolve_stats_t st;
        int64_t rp[3] = {0, 1, 2};
        int32_t ci[2] = {0, 1};
        double v[2] = {2.0, 2.0}, rhs[2] = {1.0, 1.0}, xx[2] = {0.0, 0.0};
        qising_linsolve_options_init(&o);
        o.matrix_type = QISING_MATRIX_SPD;
        o.factored_cuda_sb = 1;
        o.inner_sample_opts.backend = QISING_BACKEND_CUDA_DSB;
        qising_linsolver_create(ctx, &o, &s);
        qising_linsolver_analyze_csr(s, 2, 2, rp, ci);
        qising_linsolve_stats_init(&st);
        CHECK(qising_linsolver_solve_csr(s, v, rhs, xx, 0, &st) == QISING_E_UNSUPPORTED, "stub: factored linear solve -> E_UNSUPPORTED");
        qising_linsolver_destroy(s);
    }
    qising_bqm_destroy(b);
}

#ifdef QISING_TEST_CUDA
/* ---- 1. factored vs explicit trajectory parity ------------------------------------------- */
typedef struct {
    int n, B;
    int64_t rp[33];
    int32_t ci[1024];
    double v[1024], w[8], h[256];
} Fact;

/* dense symmetric M (n x n) -> Fact; balanced weights for B bits */
static void fact_from_dense(Fact *F, int n, int B, const double *Md) {
    int p, q, a, k = 0;
    F->n = n;
    F->B = B;
    for (p = 0; p < n; ++p) {
        F->rp[p] = k;
        for (q = 0; q < n; ++q)
            if (Md[p * n + q] != 0.0) {
                F->ci[k] = q;
                F->v[k] = Md[p * n + q];
                ++k;
            }
    }
    F->rp[n] = k;
    F->w[0] = -0.5;
    for (a = 1; a < B; ++a) F->w[a] = ldexp(1.0, -(a + 1));
    for (p = 0; p < n * B; ++p) F->h[p] = t_unif(-0.3, 0.3);
}

/* explicit hollow J_{pa,qb} = M_pq w_a w_b, symmetric full CSR over N = n B */
static void explicit_from_fact(const Fact *F, int64_t *rp, int32_t *ci, double *v) {
    int p, a, k, b, nn = 0, B = F->B;
    for (p = 0; p < F->n; ++p)
        for (a = 0; a < B; ++a) {
            rp[p * B + a] = nn;
            for (k = (int)F->rp[p]; k < (int)F->rp[p + 1]; ++k)
                for (b = 0; b < B; ++b) {
                    const int q = F->ci[k];
                    if (q == p && b == a) continue;
                    ci[nn] = q * B + b;
                    v[nn] = F->v[k] * F->w[a] * F->w[b];
                    ++nn;
                }
        }
    rp[F->n * B] = nn;
}

static void parity_case(const char *name, const Fact *F) {
    static int64_t rp[257];
    static int32_t ci[65536];
    static double v[65536], xe[8 * 257], xf[8 * 257];
    char err[256];
    qisingi_model_view ev;
    qisingi_factored_view fv;
    int dsb, fp64, R = 8, steps = 64, N = F->n * F->B;
    explicit_from_fact(F, rp, ci, v);
    memset(&ev, 0, sizeof ev);
    ev.n = N;
    ev.row_ptr = rp;
    ev.col_ind = ci;
    ev.values = v;
    ev.h = F->h;
    memset(&fv, 0, sizeof fv);
    fv.n = F->n;
    fv.bits_per_var = F->B;
    fv.row_ptr = F->rp;
    fv.col_ind = F->ci;
    fv.values = F->v;
    fv.w = F->w;
    fv.h = F->h;
    for (dsb = 0; dsb <= 1; ++dsb)
        for (fp64 = 0; fp64 <= 1; ++fp64) {
            int k, rc1, rc2;
            double md = 0.0, mx = 0.0;
            rc1 = qisingi_gpu_sb_trajectory(&ev, NULL, dsb, fp64, R, steps, 99, xe, err, sizeof err);
            rc2 = qisingi_gpu_sb_trajectory(NULL, &fv, dsb, fp64, R, steps, 99, xf, err, sizeof err);
            for (k = 0; k < (N + 1) * R; ++k) {
                md = fmax(md, fabs(xe[k] - xf[k]));
                mx = fmax(mx, fabs(xe[k]));
            }
            CHECK(rc1 == QISING_OK && rc2 == QISING_OK && mx > 1e-3 && md < (fp64 ? 1e-12 : 1e-5),
                  "parity %s %s %s: max |x_explicit - x_factored| = %.3e over %d steps x %d replicas (|x| max %.3f) (%s)", name,
                  dsb ? "dSB" : "bSB", fp64 ? "FP64" : "FP32", md, steps, R, mx, err);
            printf("  parity %-8s %s %s: max |dx| = %.3e (%d steps, %d replicas, N = %d)\n", name, dsb ? "dSB" : "bSB",
                   fp64 ? "FP64" : "FP32", md, steps, R, N);
        }
}

static void test_parity(void) {
    double Md[64];
    Fact F;
    int p, q, i;
    /* SPD: 1D Poisson n = 8 (tridiagonal 2, -1) */
    memset(Md, 0, sizeof Md);
    for (p = 0; p < 8; ++p) {
        Md[p * 8 + p] = 2.0;
        if (p > 0) Md[p * 8 + p - 1] = -1.0;
        if (p < 7) Md[p * 8 + p + 1] = -1.0;
    }
    fact_from_dense(&F, 8, 4, Md);
    parity_case("SPD", &F);
    /* general: M = A^T A for a random 10 x 6 A */
    {
        double A[60];
        for (i = 0; i < 60; ++i) A[i] = t_unif(-1.0, 1.0);
        memset(Md, 0, sizeof Md);
        for (p = 0; p < 6; ++p)
            for (q = 0; q < 6; ++q) {
                double s = 0.0;
                for (i = 0; i < 10; ++i) s += A[i * 6 + p] * A[i * 6 + q];
                Md[p * 6 + q] = s;
            }
        for (p = 0; p < 6; ++p)
            for (q = 0; q < p; ++q) Md[q * 6 + p] = Md[p * 6 + q]; /* exact symmetry */
        {
            double M6[64];
            memset(M6, 0, sizeof M6);
            for (p = 0; p < 6; ++p)
                for (q = 0; q < 6; ++q) M6[p * 6 + q] = Md[p * 6 + q];
            fact_from_dense(&F, 6, 5, M6);
        }
        parity_case("A^T A", &F);
    }
}

/* ---- 2. gauge invariance with a strong homogenized field --------------------------------- */
static double op_norm2(const Model *M) { /* ||J||_2 by 200 power steps on the dense J */
    double J[64 * 64], v[64], w[64], nv = 0.0;
    int i, k, it, n = M->n;
    memset(J, 0, sizeof J);
    for (k = 0; k < M->m; ++k) {
        J[M->r[k] * n + M->c[k]] += M->j[k];
        J[M->c[k] * n + M->r[k]] += M->j[k];
    }
    for (i = 0; i < n; ++i) v[i] = 1.0 + 0.01 * i;
    for (it = 0; it < 200; ++it) {
        nv = 0.0;
        for (i = 0; i < n; ++i) {
            double s = 0.0;
            for (k = 0; k < n; ++k) s += J[i * n + k] * v[k];
            w[i] = s;
            nv += s * s;
        }
        nv = sqrt(nv);
        for (i = 0; i < n; ++i) v[i] = w[i] / nv;
    }
    return nv;
}

static void test_gauge(qising_context_t *ctx) {
    Model M, G;
    int i, k, be, trial;
    for (trial = 0; trial < 3; ++trial) {
        double jn, e_exact;
        uint32_t gauge = (uint32_t)t_next();
        memset(&M, 0, sizeof M);
        M.n = 16;
        for (i = 0; i < 16; ++i) /* frustrated ring + chords, +-1 */
            for (k = i + 1; k < 16; ++k)
                if (k == i + 1 || (k == (i + 5) % 16) || (i == 0 && k == 15) || (t_next() % 7 == 0)) {
                    M.r[M.m] = i;
                    M.c[M.m] = k;
                    M.j[M.m] = (t_next() & 1) ? 1.0 : -1.0;
                    ++M.m;
                }
        jn = op_norm2(&M);
        for (i = 0; i < 16; ++i) M.h[i] = (i % 4 == 0) ? (6.0 + t_unif(0.0, 1.0)) * jn * ((t_next() & 1) ? 1.0 : -1.0) : t_unif(-0.2, 0.2);
        G = M; /* gauge transform s_i -> -s_i on the set `gauge` */
        for (i = 0; i < 16; ++i)
            if ((gauge >> i) & 1u) G.h[i] = -M.h[i];
        for (k = 0; k < M.m; ++k)
            if ((((gauge >> M.r[k]) ^ (gauge >> M.c[k])) & 1u) != 0) G.j[k] = -M.j[k];
        e_exact = brute_ground(&M);
        {   /* Carbon r024c RA-C7: equal-read infinite-temperature control misses the ground state */
            qising_bqm_t *b0 = make_bqm(ctx, &M);
            qising_sampleset_t *s0 = NULL;
            qising_sample_options_t o;
            qising_sample_options_init(&o);
            o.backend = QISING_BACKEND_CPU_SA;
            o.num_reads = 64;
            o.num_sweeps = 1;
            o.beta_min = o.beta_max = 1e-300;
            o.greedy_polish = 0;
            o.seed = 5 + trial;
            CHECK(qising_sample_bqm(ctx, b0, &o, &s0) == QISING_OK && s0 && s0->min_energy > e_exact + 1e-6,
                  "gauge trial %d: 64 random spin reads stay above the ground state (%.6f > %.6f)", trial,
                  s0 ? s0->min_energy : NAN, e_exact);
            qising_sampleset_free(s0);
            qising_bqm_destroy(b0);
        }
        for (be = QISING_BACKEND_CUDA_BSB; be <= QISING_BACKEND_CUDA_DSB; ++be) {
            qising_bqm_t *b1 = make_bqm(ctx, &M), *b2 = make_bqm(ctx, &G);
            qising_sampleset_t *s1 = NULL, *s2 = NULL;
            /* pure GPU dynamics: no host greedy polish (Carbon r024c RA-C7) */
            int rc1 = run_sampler_p(ctx, b1, be, QISING_MODE_OPTIMIZE, 64, 1000, 5 + trial, 0, &s1);
            int rc2 = run_sampler_p(ctx, b2, be, QISING_MODE_OPTIMIZE, 64, 1000, 5 + trial, 0, &s2);
            CHECK(rc1 == QISING_OK && rc2 == QISING_OK && s1 && s2 && fabs(s1->min_energy - s2->min_energy) <= 1e-9 &&
                      fabs(s1->min_energy - e_exact) <= 1e-9 && (s1->flags & QISING_FLAG_FP32_DYNAMICS),
                  "gauge trial %d %s: |h|_inf / |J|_2 = %.1f, E = %.6f vs gauge %.6f vs exact %.6f", trial,
                  be == QISING_BACKEND_CUDA_BSB ? "BSB" : "DSB", 6.0, s1 ? s1->min_energy : NAN, s2 ? s2->min_energy : NAN, e_exact);
            qising_sampleset_free(s1);
            qising_sampleset_free(s2);
            qising_bqm_destroy(b1);
            qising_bqm_destroy(b2);
        }
    }
}

/* ---- 3. CUDA_PT Boltzmann TVD + determinism ---------------------------------------------- */
static void test_pt(qising_context_t *ctx) {
    Model M;
    int i, k;
    static double p[4096];
    static uint32_t cnt[4096];
    double Z = 0.0, emin = HUGE_VAL, tvd = 0.0, t0;
    const int quick = getenv("QISING_CUDA_QUICK") != NULL; /* compute-sanitizer: shorter chains */
    const int reads = quick ? 3000 : 300000;
    qising_bqm_t *b;
    qising_sample_options_t o;
    qising_sampleset_t *s = NULL, *s2 = NULL, *s3 = NULL;
    memset(&M, 0, sizeof M);
    M.n = 12;
    for (i = 0; i < 12; ++i) {
        M.h[i] = t_unif(-0.3, 0.3);
        for (k = i + 1; k < 12; ++k)
            if (k == i + 1 || k == (i + 4) % 12 || t_next() % 5 == 0) {
                M.r[M.m] = i;
                M.c[M.m] = k;
                M.j[M.m] = t_unif(-1.0, 1.0);
                ++M.m;
            }
    }
    for (k = 0; k < 4096; ++k) {
        int8_t sp[12];
        for (i = 0; i < 12; ++i) sp[i] = (k >> i) & 1 ? 1 : -1;
        p[k] = model_energy(&M, sp);
        if (p[k] < emin) emin = p[k];
    }
    for (k = 0; k < 4096; ++k) Z += (p[k] = exp(-(p[k] - emin))); /* beta = 1 */
    for (k = 0; k < 4096; ++k) p[k] /= Z;
    b = make_bqm(ctx, &M);
    qising_sample_options_init(&o);
    o.backend = QISING_BACKEND_CUDA_PT;
    o.mode = QISING_MODE_SAMPLE_DIST;
    o.num_reads = reads;
    o.num_chains = 64;
    o.seed = 11;
    t0 = now_wall();
    CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_OK && s, "PT SAMPLE_DIST run (%s)", qising_context_last_error(ctx));
    t0 = now_wall() - t0;
    if (s) {
        memset(cnt, 0, sizeof cnt);
        for (k = 0; k < reads; ++k) {
            int idx = 0;
            for (i = 0; i < 12; ++i) idx |= (s->samples[(size_t)k * 12 + i] > 0) << i;
            ++cnt[idx];
        }
        for (k = 0; k < 4096; ++k) tvd += 0.5 * fabs((double)cnt[k] / reads - p[k]);
        CHECK((quick || tvd < 0.02) && s->vars_fixed_presolve == 0 && !(s->flags & QISING_FLAG_PRESOLVED),
              "PT TVD %.4f vs exact 2^12 Boltzmann (beta 1, %d samples)", tvd, reads);
        printf("  PT N=12 SAMPLE_DIST: TVD %.4f over %d samples, %.2f s, flip acceptance %.3f\n", tvd, reads, t0,
               s->mean_accept_rate);
    }
    o.num_reads = 4000;
    CHECK(qising_sample_bqm(ctx, b, &o, &s2) == QISING_OK && qising_sample_bqm(ctx, b, &o, &s3) == QISING_OK && s2 && s3 &&
              memcmp(s2->samples, s3->samples, (size_t)4000 * 12) == 0 &&
              memcmp(s2->energies, s3->energies, sizeof(double) * 4000) == 0,
          "PT bitwise determinism at equal seed");
    qising_sampleset_free(s);
    qising_sampleset_free(s2);
    qising_sampleset_free(s3);
    /* OPTIMIZE: ground state on a frustrated 16-spin instance */
    {
        Model G;
        double e_exact;
        qising_bqm_t *bg;
        memset(&G, 0, sizeof G);
        G.n = 16;
        for (i = 0; i < 16; ++i)
            for (k = i + 1; k < 16; ++k)
                if (t_next() % 3 == 0) {
                    G.r[G.m] = i;
                    G.c[G.m] = k;
                    G.j[G.m] = t_unif(-1.0, 1.0);
                    ++G.m;
                }
        e_exact = brute_ground(&G);
        bg = make_bqm(ctx, &G);
        s = NULL;
        CHECK(run_sampler(ctx, bg, QISING_BACKEND_CUDA_PT, QISING_MODE_OPTIMIZE, 16, 500, 3, &s) == QISING_OK && s &&
                  fabs(s->min_energy - e_exact) <= 1e-9,
              "PT OPTIMIZE ground %.6f vs exact %.6f", s ? s->min_energy : NAN, e_exact);
        qising_sampleset_free(s);
        qising_bqm_destroy(bg);
    }
    qising_bqm_destroy(b);
}

/* ---- 4. vram limit ------------------------------------------------------------------------ */
static void test_vram(qising_context_t *ctx) {
    Model M;
    int i, be;
    qising_gpu_info_t g0, g1;
    qising_bqm_t *b;
    memset(&M, 0, sizeof M);
    M.n = 40;
    for (i = 0; i < 39; ++i) {
        M.r[M.m] = i;
        M.c[M.m] = i + 1;
        M.j[M.m] = -1.0;
        ++M.m;
    }
    b = make_bqm(ctx, &M);
    qising_gpu_info_init(&g0);
    qising_gpu_probe(&g0);
    for (be = QISING_BACKEND_CUDA_BSB; be <= QISING_BACKEND_CUDA_PT; ++be) {
        qising_sampleset_t *s = NULL;
        int rc;
        qising_context_set_vram_limit(ctx, 4096);
        rc = run_sampler(ctx, b, be, QISING_MODE_OPTIMIZE, 32, 200, 1, &s);
        CHECK(rc == QISING_E_MEMORY && s == NULL && strstr(qising_context_last_error(ctx), "vram limit") != NULL,
              "vram limit 4 KiB, backend %d -> E_MEMORY (rc %d: %s)", be, rc, qising_context_last_error(ctx));
        qising_context_set_vram_limit(ctx, 0);
        rc = run_sampler(ctx, b, be, QISING_MODE_OPTIMIZE, 32, 200, 1, &s);
        CHECK(rc == QISING_OK && s && fabs(s->min_energy + 39.0) <= 1e-9, "recovery after E_MEMORY, backend %d (E %.3f)", be,
              s ? s->min_energy : NAN);
        qising_sampleset_free(s);
    }
    qising_bqm_destroy(b);
    qising_gpu_info_init(&g1);
    qising_gpu_probe(&g1);
    printf("  free VRAM before %.1f MiB, after %.1f MiB\n", g0.free_vram_bytes / 1048576.0, g1.free_vram_bytes / 1048576.0);
    CHECK(g1.free_vram_bytes + (16u << 20) >= g0.free_vram_bytes, "no device memory leak across E_MEMORY / recovery");
}

/* ---- linear solves on the GPU (explicit and factored) ---------------------------------------- */
static void test_linsolve(qising_context_t *ctx) {
    enum { G = 4, N = G * G };
    int64_t rp[N + 1];
    int32_t ci[5 * N];
    double v[5 * N], bvec[N], x[N];
    int i, j, nn = 0, fact, be;
    for (i = 0; i < N; ++i) {
        int gi = i / G, gj = i % G;
        rp[i] = nn;
        if (gi > 0) ci[nn] = i - G, v[nn++] = -1.0;
        if (gj > 0) ci[nn] = i - 1, v[nn++] = -1.0;
        ci[nn] = i, v[nn++] = 4.0;
        if (gj < G - 1) ci[nn] = i + 1, v[nn++] = -1.0;
        if (gi < G - 1) ci[nn] = i + G, v[nn++] = -1.0;
        bvec[i] = (double)(i % 5) - 1.5;
    }
    rp[N] = nn;
    for (fact = 0; fact <= 1; ++fact)
        for (be = QISING_BACKEND_CUDA_BSB; be <= QISING_BACKEND_CUDA_DSB; ++be) {
            qising_linsolve_options_t o;
            qising_linsolver_t *s = NULL;
            qising_linsolve_stats_t st;
            double rn = 0.0, bn = 0.0, t0;
            int rc;
            qising_linsolve_options_init(&o);
            o.matrix_type = QISING_MATRIX_SPD;
            o.bits_per_var = 6;
            o.max_outer_iters = 60;
            o.rel_tol = 1e-8;
            o.factored_cuda_sb = fact;
            o.inner_sample_opts.backend = be;
            o.inner_sample_opts.num_reads = 16;
            o.inner_sample_opts.num_sweeps = 300;
            o.inner_sample_opts.seed = 21;
            memset(x, 0, sizeof x);
            qising_linsolver_create(ctx, &o, &s);
            qising_linsolver_analyze_csr(s, N, N, rp, ci);
            qising_linsolve_stats_init(&st);
            t0 = now_wall();
            rc = qising_linsolver_solve_csr(s, v, bvec, x, 0, &st);
            t0 = now_wall() - t0;
            qising_linsolver_destroy(s);
            for (i = 0; i < N; ++i) {
                double t = bvec[i];
                for (j = (int)rp[i]; j < (int)rp[i + 1]; ++j) t -= v[j] * x[ci[j]];
                rn += t * t;
                bn += bvec[i] * bvec[i];
            }
            CHECK(rc == QISING_OK && st.status == 0 && sqrt(rn / bn) <= 1e-8 && (st.flags & QISING_FLAG_FP32_DYNAMICS),
                  "%s CUDA %s linear solve 2D Poisson 4x4: rc %d status %d rel %.2e in %d steps (%s)", fact ? "factored" : "explicit",
                  be == QISING_BACKEND_CUDA_BSB ? "BSB" : "DSB", rc, st.status, sqrt(rn / bn), st.outer_iters,
                  qising_context_last_error(ctx));
            printf("  linsolve %-8s %s: rel %.2e in %d outer steps, %.2f s\n", fact ? "factored" : "explicit",
                   be == QISING_BACKEND_CUDA_BSB ? "BSB" : "DSB", sqrt(rn / bn), st.outer_iters, t0);
        }
}

/* ---- caller stream, device restore, SB determinism ------------------------------------------- */
static void test_stream(qising_context_t *ctx) {
    Model M;
    int i, dev = -1;
    cudaStream_t st;
    qising_bqm_t *b;
    qising_sample_options_t o;
    qising_sampleset_t *a = NULL, *c = NULL;
    memset(&M, 0, sizeof M);
    M.n = 30;
    for (i = 0; i < 30; ++i) {
        M.r[M.m] = i;
        M.c[M.m] = (i + 1) % 30;
        M.j[M.m] = (i % 3) ? 1.0 : -1.0;
        ++M.m;
        M.h[i] = 0.1 * (i % 4) - 0.15;
    }
    b = make_bqm(ctx, &M);
    qising_sample_options_init(&o);
    o.backend = QISING_BACKEND_CUDA_DSB;
    o.num_reads = 24;
    o.num_sweeps = 400;
    o.seed = 77;
    o.greedy_polish = 0;
    cudaStreamCreateWithFlags(&st, cudaStreamNonBlocking);
    cudaSetDevice(0);
    CHECK(qising_sample_bqm(ctx, b, &o, &a) == QISING_OK && a, "DSB on own stream");
    o.cuda_stream = (void *)st;
    CHECK(qising_sample_bqm(ctx, b, &o, &c) == QISING_OK && c, "DSB on caller stream");
    cudaGetDevice(&dev);
    CHECK(a && c && memcmp(a->samples, c->samples, (size_t)24 * 30) == 0, "SB bitwise determinism (own vs caller stream)");
    CHECK(cudaStreamQuery(st) == cudaSuccess && dev == 0, "caller stream intact and idle, device restored");
    cudaStreamDestroy(st);
    qising_sampleset_free(a);
    qising_sampleset_free(c);
    qising_bqm_destroy(b);
}

/* ---- 6. G1-like Max-Cut ---------------------------------------------------------------------- */
static void test_maxcut(qising_context_t *ctx) {
    enum { N = 800 };
    const double p_edge = 19176.0 / (800.0 * 799.0 / 2.0); /* G1 density */
    int32_t *r = (int32_t *)malloc(sizeof(int32_t) * 40000), *c = (int32_t *)malloc(sizeof(int32_t) * 40000);
    double *j = (double *)malloc(sizeof(double) * 40000), h[N], t0, t1, t_sa;
    int i, k, m = 0, be;
    uint64_t saved = t_state;
    qising_bqm_t *b = NULL;
    double cut_sa = 0.0;
    t_state = 0x6131ULL; /* fixed graph, independent of earlier tests */
    for (i = 0; i < N; ++i) {
        h[i] = 0.0;
        for (k = i + 1; k < N; ++k)
            if (t_unif(0.0, 1.0) < p_edge) {
                r[m] = i;
                c[m] = k;
                j[m] = 1.0; /* antiferromagnetic: E = sum s_i s_j, cut = (m - E) / 2 */
                ++m;
            }
    }
    t_state = saved;
    qising_bqm_create_ising_coo(ctx, N, h, m, r, c, j, 0.0, &b);
    {
        qising_sampleset_t *s = NULL;
        qising_sample_options_t o;
        qising_sample_options_init(&o);
        o.backend = QISING_BACKEND_CPU_SA;
        o.num_reads = 16;
        o.num_sweeps = 1000;
        o.seed = 3;
        t_sa = now_wall();
        qising_sample_bqm(ctx, b, &o, &s);
        t_sa = now_wall() - t_sa;
        cut_sa = s ? 0.5 * (m - s->min_energy) : 0.0;
        qising_sampleset_free(s);
    }
    for (be = QISING_BACKEND_CUDA_BSB; be <= QISING_BACKEND_CUDA_DSB; ++be) {
        qising_sampleset_t *s = NULL, *w = NULL;
        qising_sample_options_t o;
        double cut;
        qising_sample_options_init(&o);
        o.backend = be;
        o.num_reads = 16;
        o.num_sweeps = 1000;
        o.seed = 3;
        o.greedy_polish = 1;
        qising_sample_bqm(ctx, b, &o, &w); /* warm-up (context, cuSPARSE plans) */
        qising_sampleset_free(w);
        t0 = now_wall();
        CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_OK && s, "Max-Cut run %d", be);
        t1 = now_wall() - t0;
        cut = s ? 0.5 * (m - s->min_energy) : 0.0;
        CHECK(cut >= 0.98 * cut_sa, "Max-Cut %s cut %.0f >= 0.98 x CPU_SA %.0f", be == QISING_BACKEND_CUDA_BSB ? "BSB" : "DSB", cut, cut_sa);
        printf("  Max-Cut G1-like N=800 |E|=%d: %s cut %.0f in %.1f ms (16 replicas x 1000 steps) | CPU_SA cut %.0f in %.1f ms\n",
               m, be == QISING_BACKEND_CUDA_BSB ? "CUDA_BSB" : "CUDA_DSB", cut, 1e3 * t1, cut_sa, 1e3 * t_sa);
        qising_sampleset_free(s);
    }
    qising_bqm_destroy(b);
    free(r);
    free(c);
    free(j);
}
#endif

/* ---- Carbon r024c AUDIT #1 regressions (RA-C1..C5, RA-C9) ------------------------------ */
static double tvd_uniform3(const qising_sampleset_t *ss, int reads) {
    int cnt[8] = {0}, k;
    double t = 0.0;
    for (k = 0; k < reads; ++k)
        ++cnt[(ss->samples[k * 3] > 0) | ((ss->samples[k * 3 + 1] > 0) << 1) | ((ss->samples[k * 3 + 2] > 0) << 2)];
    for (k = 0; k < 8; ++k) t += 0.5 * fabs((double)cnt[k] / (double)reads - 0.125);
    return t;
}

static void test_audit1(qising_context_t *ctx, int gpu) {
    int32_t r[3] = {0, 1, 2}, c[3] = {1, 2, 3};
    double j[3] = {-1.0, -1.0, -1.0}, h[4] = {-0.5, 0.0, 0.0, 0.0};
    qising_bqm_t *b = NULL;
    qising_sample_options_t o;
    qising_sampleset_t *ss = NULL;
    int32_t rc;
    /* RA-C3: presolve fixes every variable; the CUDA backend still runs its checks */
    qising_bqm_create_ising_coo(ctx, 4, h, 3, r, c, j, 0.0, &b);
    qising_sample_options_init(&o);
    o.backend = QISING_BACKEND_CUDA_DSB;
    o.use_presolve = 1;
    o.num_reads = 4;
    o.num_sweeps = 50;
    if (!gpu) {
        int64_t rp[4] = {0, 1, 2, 3};
        int32_t ci[3] = {0, 1, 2};
        double v[3] = {1.0, 1.0, 1.0}, rhs[3] = {1.0, 0.0, 1.0};
        int8_t xb[3] = {0, 0, 0};
        rc = qising_sample_bqm(ctx, b, &o, &ss);
        CHECK(rc == QISING_E_UNSUPPORTED && ss == NULL, "RA-C3 stub: presolve-emptied CUDA_DSB -> E_UNSUPPORTED (rc %d)", rc);
        qising_sampleset_free(ss);
        ss = NULL;
        rc = qising_solve_binary_least_squares_csr(ctx, 3, 3, rp, ci, v, rhs, 0.0, &o, xb, NULL, &ss);
        CHECK(rc == QISING_E_UNSUPPORTED && ss == NULL, "RA-C3 stub: binary LS on CUDA_DSB -> E_UNSUPPORTED (rc %d)", rc);
        qising_sampleset_free(ss);
        ss = NULL;
    } else {
        qising_context_set_vram_limit(ctx, 64);
        rc = qising_sample_bqm(ctx, b, &o, &ss);
        qising_context_set_vram_limit(ctx, 0);
        CHECK(rc == QISING_E_MEMORY && ss == NULL, "RA-C3: presolve-emptied CUDA_DSB honours a 64-byte VRAM limit (rc %d)", rc);
        qising_sampleset_free(ss);
        ss = NULL;
        rc = qising_sample_bqm(ctx, b, &o, &ss);
        CHECK(rc == QISING_OK && ss && ss->backend == QISING_BACKEND_CUDA_DSB && (ss->flags & QISING_FLAG_PRESOLVED) &&
                  fabs(ss->min_energy + 3.5) <= 1e-12,
              "RA-C3: presolve-emptied CUDA_DSB solves exactly (rc %d, E %.3f)", rc, ss ? ss->min_energy : NAN);
        qising_sampleset_free(ss);
        ss = NULL;
    }
    qising_bqm_destroy(b);
    b = NULL;
    {   /* RA-C9: HUBO on CUDA in OPTIMIZE (quadratized); SAMPLE_DIST stays CPU-only */
        int64_t tp[4] = {0, 3, 5, 6};
        int32_t tv[6] = {0, 1, 2, 0, 3, 3};
        double cf[3] = {-1.0, 0.5, 0.25};
        qising_hubo_t *hb = NULL;
        qising_hubo_create(ctx, 4, QISING_VARTYPE_SPIN, 3, tp, tv, cf, 0.0, &hb);
        qising_sample_options_init(&o);
        o.backend = QISING_BACKEND_CUDA_DSB;
        o.num_reads = 8;
        o.num_sweeps = 200;
        rc = qising_sample_hubo(ctx, hb, &o, &ss);
        if (gpu)
            CHECK(rc == QISING_OK && ss && (ss->flags & QISING_FLAG_QUADRATIZED) && fabs(ss->min_energy + 1.75) <= 1e-12,
                  "RA-C9: cubic HUBO on CUDA_DSB (OPTIMIZE, quadratized) reaches the ground -1.75 (rc %d, E %.3f)", rc,
                  ss ? ss->min_energy : NAN);
        else
            CHECK(rc == QISING_E_UNSUPPORTED && ss == NULL, "RA-C9 stub: HUBO on CUDA_DSB -> E_UNSUPPORTED (rc %d)", rc);
        qising_sampleset_free(ss);
        ss = NULL;
        o.backend = QISING_BACKEND_CUDA_PT;
        o.mode = QISING_MODE_SAMPLE_DIST;
        rc = qising_sample_hubo(ctx, hb, &o, &ss);
        CHECK(rc == QISING_E_UNSUPPORTED && ss == NULL, "RA-C9: HUBO SAMPLE_DIST on CUDA_PT -> E_UNSUPPORTED (rc %d)", rc);
        qising_sampleset_free(ss);
        ss = NULL;
        qising_hubo_destroy(hb);
    }
    if (!gpu) return;
    {   /* RA-C1: beta dE underflows (uniform) and overflows (cold doublet), never E_NUMERIC */
        int32_t r2[2] = {0, 1}, c2[2] = {1, 2};
        double jw[2] = {1e-320, -1e-320}, js[2] = {-1e307, -1e307};
        int k, aligned = 0;
        qising_bqm_create_ising_coo(ctx, 3, NULL, 2, r2, c2, jw, 0.0, &b);
        qising_sample_options_init(&o);
        o.backend = QISING_BACKEND_CUDA_PT;
        o.mode = QISING_MODE_SAMPLE_DIST;
        o.beta = 1e-10;
        o.num_reads = 16000;
        o.seed = 7;
        rc = qising_sample_bqm(ctx, b, &o, &ss);
        CHECK(rc == QISING_OK && ss && tvd_uniform3(ss, 16000) < 0.03,
              "RA-C1: CUDA_PT J = 1e-320, beta = 1e-10 samples the uniform limit (rc %d, TVD %.4f)", rc,
              ss ? tvd_uniform3(ss, 16000) : 1.0);
        qising_sampleset_free(ss);
        ss = NULL;
        qising_bqm_destroy(b);
        qising_bqm_create_ising_coo(ctx, 3, NULL, 2, r2, c2, js, 0.0, &b);
        o.beta = 100.0;
        o.num_reads = 1000;
        rc = qising_sample_bqm(ctx, b, &o, &ss);
        for (k = 0; rc == QISING_OK && ss && k < 1000; ++k)
            aligned += ss->samples[k * 3] == ss->samples[k * 3 + 1] && ss->samples[k * 3 + 1] == ss->samples[k * 3 + 2];
        CHECK(rc == QISING_OK && aligned == 1000, "RA-C1: CUDA_PT J = -1e307, beta = 100 stays in the ground doublet (rc %d, %d/1000)",
              rc, aligned);
        qising_sampleset_free(ss);
        ss = NULL;
        qising_bqm_destroy(b);
        b = NULL;
    }
    {   /* RA-C2: n C Rt = 2^64 must not wrap past the 2^31 guard */
        static double hz[16384];
        qising_bqm_create_ising_coo(ctx, 16384, hz, 0, NULL, NULL, NULL, 0.0, &b);
        qising_sample_options_init(&o);
        o.backend = QISING_BACKEND_CUDA_PT;
        o.mode = QISING_MODE_SAMPLE_DIST;
        o.num_reads = 1;
        o.num_chains = 1 << 30;
        o.pt_num_replicas = 1 << 20;
        rc = qising_sample_bqm(ctx, b, &o, &ss);
        CHECK(rc == QISING_E_UNSUPPORTED && ss == NULL, "RA-C2: CUDA_PT n = 2^14, chains = 2^30, Rt = 2^20 -> E_UNSUPPORTED (rc %d)",
              rc);
        qising_sampleset_free(ss);
        ss = NULL;
        qising_bqm_destroy(b);
        b = NULL;
    }
    {   /* RA-C4: factored B = 1 identity: hollow J = 0, the 1e-48 field survives FP32 */
        int64_t rp[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
        int32_t ci[8] = {0, 1, 2, 3, 4, 5, 6, 7};
        double val[8] = {1, 1, 1, 1, 1, 1, 1, 1}, rhs[8] = {1e-48, -1e-48, 1e-48, -1e-48, 1e-48, -1e-48, 1e-48, -1e-48}, x[8];
        int fact, i;
        for (fact = 0; fact <= 1; ++fact) {
            qising_linsolve_options_t lo;
            qising_linsolver_t *slv = NULL;
            qising_linsolve_stats_t st;
            for (i = 0; i < 8; ++i) x[i] = -1.0;
            qising_linsolve_options_init(&lo);
            lo.matrix_type = QISING_MATRIX_SPD;
            lo.precond = QISING_PRECOND_NONE;
            lo.encoding = QISING_ENC_EQUAL_WEIGHT;
            lo.bits_per_var = 1;
            lo.use_line_search = 1;
            lo.max_outer_iters = 4;
            lo.rel_tol = 1e-12;
            lo.factored_cuda_sb = fact;
            lo.inner_sample_opts.backend = QISING_BACKEND_CUDA_DSB;
            lo.inner_sample_opts.greedy_polish = 0;
            lo.inner_sample_opts.num_reads = 4;
            lo.inner_sample_opts.num_sweeps = 200;
            lo.inner_sample_opts.seed = 17;
            qising_linsolve_stats_init(&st);
            qising_linsolver_create(ctx, &lo, &slv);
            qising_linsolver_analyze_csr(slv, 8, 8, rp, ci);
            rc = qising_linsolver_solve_csr(slv, val, rhs, x, 1, &st);
            qising_linsolver_destroy(slv);
            CHECK(rc == QISING_OK && st.status == 0 && st.rel_residual <= 1e-12,
                  "RA-C4: %s B = 1 identity with a 1e-48 field converges (rc %d, status %d, %d steps, rel %.2e)",
                  fact ? "factored" : "explicit", rc, st.status, st.outer_iters, st.rel_residual);
        }
    }
    {   /* RA-C5: offset 1e200, J = -1e200, h = 1e-130: FP64 PT and the host polish keep the small field */
        int32_t r1[1] = {0}, c1[1] = {1};
        double j1[1] = {-1e200}, h3[3] = {0.0, 0.0, 1e-130};
        int be;
        qising_bqm_create_ising_coo(ctx, 3, h3, 1, r1, c1, j1, 1e200, &b);
        for (be = 0; be < 2; ++be) {
            int k, hits = 0;
            qising_sample_options_init(&o);
            o.backend = be ? QISING_BACKEND_CUDA_DSB : QISING_BACKEND_CUDA_PT;
            o.num_reads = 16;
            o.num_sweeps = 200;
            o.greedy_polish = 1;  /* the auto ladder resolves the 1e200 scale; the FP64 polish must keep 1e-130 */
            o.seed = 3;
            rc = qising_sample_bqm(ctx, b, &o, &ss);
            for (k = 0; rc == QISING_OK && ss && k < 16; ++k) hits += ss->energies[k] == -1e-130;
            CHECK(rc == QISING_OK && hits == 16, "RA-C5: %s multi-scale 1e200 / 1e-130: %d/16 reads at the ground -1e-130 (rc %d)",
                  be ? "CUDA_DSB + polish" : "CUDA_PT + polish", hits, rc);
            qising_sampleset_free(ss);
            ss = NULL;
        }
        qising_bqm_destroy(b);
    }
}

int main(void) {
    qising_context_t *ctx = NULL;
    qising_gpu_info_t gi;
    qising_context_create(&ctx);
    qising_gpu_info_init(&gi);
    CHECK(qising_gpu_probe(&gi) == QISING_OK, "probe");
#ifdef QISING_TEST_CUDA
    printf("device: %s cc %d.%d, %.0f MiB total, %.0f MiB free\n", gi.name, gi.cc_major, gi.cc_minor,
           gi.total_vram_bytes / 1048576.0, gi.free_vram_bytes / 1048576.0);
    CHECK(gi.available == 1 && gi.device_count >= 1 && gi.cc_major >= 8, "CUDA device present (cc >= 8.0)");
    test_parity();
    test_gauge(ctx);
    test_pt(ctx);
    test_vram(ctx);
    test_linsolve(ctx);
    test_stream(ctx);
    test_audit1(ctx, 1);
    if (!getenv("QISING_CUDA_QUICK")) test_maxcut(ctx); /* benchmark: skipped under compute-sanitizer */
    (void)test_stub; /* stub-build gates */
#else
    CHECK(gi.available == 0 && gi.device_count == 0, "stub probe: no device");
    test_stub(ctx);
    test_audit1(ctx, 0);
    (void)t_unif; /* CUDA-only helpers */
    (void)now_wall;
    (void)brute_ground;
#endif
    qising_context_destroy(ctx);
    printf("test_ising_cuda: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
