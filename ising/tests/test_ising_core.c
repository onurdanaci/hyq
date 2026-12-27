/* r024a kill gates for libqising (C99). Energies used as ground truth are
 * computed here from the raw caller-side term lists, independently of the
 * library's canonical model.
 *
 * Usage: test_ising_core [--digest]
 *   --digest  print only a digest of thread-default runs (for the
 *             OMP_NUM_THREADS = 1 / 4 / 16 invariance harness). */
#include "qising/core.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...)                                  \
    do {                                                  \
        if (cond) {                                       \
            ++g_pass;                                     \
        } else {                                          \
            ++g_fail;                                     \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);   \
            printf(__VA_ARGS__);                          \
            printf("\n");                                 \
        }                                                 \
    } while (0)

/* ---- deterministic test RNG ------------------------------------------------ */
static uint64_t t_state = 0x1234567ULL;
static uint64_t t_next(void) {
    uint64_t z = (t_state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static double t_unif(double a, double b) { return a + (b - a) * ((double)(t_next() >> 11) * 0x1.0p-53); }
static int t_int(int m) { return (int)(t_next() % (uint64_t)m); }

/* ---- raw (caller-side) quadratic model ------------------------------------- */
typedef struct {
    int n, m;
    double h[64];
    int r[512], c[512];
    double v[512];
    double off;
    int binary; /* 1: QUBO data, 0: Ising data */
} Raw;

static double raw_energy(const Raw *q, const int8_t *s) { /* s: spins */
    double e = q->off;
    int i, k;
    for (i = 0; i < q->n; ++i) e += q->h[i] * (q->binary ? (double)((s[i] + 1) / 2) : (double)s[i]);
    for (k = 0; k < q->m; ++k) {
        int a = q->r[k], b = q->c[k];
        if (q->binary) e += q->v[k] * (double)(((s[a] + 1) / 2) * ((s[b] + 1) / 2));
        else e += q->v[k] * (double)(s[a] * s[b]);
    }
    return e;
}

static void idx_to_spins(int n, uint32_t x, int8_t *s) {
    int i;
    for (i = 0; i < n; ++i) s[i] = (int8_t)(((x >> i) & 1u) ? 1 : -1);
}
static uint32_t spins_to_idx(int n, const int8_t *s, int binary) {
    uint32_t x = 0;
    int i;
    for (i = 0; i < n; ++i)
        if (binary ? s[i] == 1 : s[i] == 1) x |= 1u << i;
    return x;
}

static double raw_brute_min(const Raw *q) {
    int8_t s[64];
    double best = INFINITY;
    uint32_t x;
    for (x = 0; x < (1u << q->n); ++x) {
        double e;
        idx_to_spins(q->n, x, s);
        e = raw_energy(q, s);
        if (e < best) best = e;
    }
    return best;
}

static qising_bqm_t *raw_make(qising_context_t *ctx, const Raw *q) {
    qising_bqm_t *b = NULL;
    int32_t st = q->binary ? qising_bqm_create_qubo_coo(ctx, q->n, q->h, q->m, q->r, q->c, q->v, q->off, &b)
                           : qising_bqm_create_ising_coo(ctx, q->n, q->h, q->m, q->r, q->c, q->v, q->off, &b);
    if (st != QISING_OK) printf("raw_make failed: %d %s\n", (int)st, qising_context_last_error(ctx));
    return b;
}

/* random frustrated model on n spins with ~deg*n/2 couplers incl. duplicates
 * and both orientations */
static void raw_random(Raw *q, int n, int m, int binary, double scale) {
    int k;
    memset(q, 0, sizeof *q);
    q->n = n;
    q->m = m;
    q->binary = binary;
    q->off = t_unif(-2, 2) * scale;
    for (k = 0; k < n; ++k) q->h[k] = t_unif(-1, 1) * scale;
    for (k = 0; k < m; ++k) {
        int a = t_int(n), b = t_int(n);
        if (a == b) b = (a + 1) % n;
        q->r[k] = a;
        q->c[k] = b;
        q->v[k] = t_unif(-1.5, 1.5) * scale;
    }
}

static double rel_close(double a, double b, double tol) { return fabs(a - b) <= tol * (1.0 + fabs(a) + fabs(b)); }

/* ---- T0: ABI surface ----------------------------------------------------------------- */
static int32_t dummy_qpu(void *u, int32_t n, const double *h, int32_t m, const int32_t *uv, const double *j,
                         const qising_hw_schedule_t *sc, int32_t reads, uint64_t seed, int8_t *out) {
    (void)u; (void)n; (void)h; (void)m; (void)uv; (void)j; (void)sc; (void)reads; (void)seed; (void)out;
    return QISING_OK;
}

static void test_abi(qising_context_t *ctx) {
    qising_sample_options_t o;
    qising_gpu_info_t gi;
    qising_hardware_graph_t hg;
    qising_hw_schedule_t hs;
    qising_sampleset_t *ss = NULL;
    qising_bqm_t *b = NULL;
    const qising_embedding_t *emb = NULL;
    double h[3] = {0.5, -0.25, 1.0};
    int32_t r[2] = {0, 1}, c[2] = {1, 2};
    double j[2] = {1.0, -1.0};
    int32_t edges[4] = {0, 1, 1, 2};
    int be;

    CHECK(qising_abi_version() == QISING_ABI && QISING_ABI == 1, "abi version");
    CHECK(sizeof(qising_sample_options_t) == 152 && sizeof(qising_hw_schedule_t) == 56 &&
              sizeof(qising_hardware_graph_t) == 80 && sizeof(qising_gpu_info_t) == 304 &&
              sizeof(qising_sampleset_t) == 80,
          "LP64 struct sizes");
    qising_sample_options_init(&o);
    CHECK(o.struct_size == sizeof o && o.num_reads == 10 && o.num_sweeps == 1000 && o.trotter_slices == 16 &&
              o.penalty_safety == 1.25 && o.greedy_polish == 1 && o.use_presolve == 0 && o.reserved == 0,
          "sample options defaults");
    CHECK(qising_context_last_error(NULL) != NULL && strlen(qising_context_last_error(NULL)) > 0, "last_error(NULL)");

    qising_gpu_info_init(&gi);
    gi.available = 7;
    CHECK(qising_gpu_probe(&gi) == QISING_OK && gi.available == 0 && gi.device_count == 0 && gi.total_vram_bytes == 0 &&
              gi.name[0] == '\0',
          "gpu probe stub zeroed");
    gi.struct_size = 3;
    CHECK(qising_gpu_probe(&gi) == QISING_E_ARG, "gpu probe bad struct_size");
    CHECK(qising_gpu_probe(NULL) == QISING_E_ARG, "gpu probe NULL");

    CHECK(qising_bqm_create_ising_coo(ctx, 3, h, 2, r, c, j, 0.0, &b) == QISING_OK, "create");
    for (be = QISING_BACKEND_CUDA_BSB; be <= QISING_BACKEND_CUDA_PT; ++be) {
        qising_sample_options_init(&o);
        o.backend = be;
        CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_UNSUPPORTED && ss == NULL, "CUDA backend %d stub", be);
    }
    o.backend = QISING_BACKEND_EXT_PHYSICAL_QPU;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_UNSUPPORTED, "EXT_PHYSICAL_QPU unsupported");
    o.backend = QISING_BACKEND_REF_KRYLOV_FP64;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_UNSUPPORTED, "REF_KRYLOV not a sampler");
    o.backend = 8;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_ARG, "unknown backend");
    qising_sample_options_init(&o);
    o.struct_size = sizeof o + 8;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_ARG, "struct_size mismatch");
    o.struct_size = 0; /* accepted */
    o.num_reads = 2;
    o.num_sweeps = 10;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_OK && ss, "struct_size 0 accepted");
    qising_sampleset_free(ss);
    ss = NULL;
    qising_sample_options_init(&o);
    o.reserved = 1;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_ARG, "reserved != 0");
    qising_sample_options_init(&o);
    o.beta = NAN;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_ARG, "NaN beta");
    qising_sample_options_init(&o);
    o.num_reads = 0;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_ARG, "num_reads 0");
    qising_sample_options_init(&o);
    o.greedy_polish = 2;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_ARG, "greedy_polish 2");
    qising_sample_options_init(&o);
    o.backend = QISING_BACKEND_CPU_TABU;
    o.mode = QISING_MODE_SAMPLE_DIST;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_E_UNSUPPORTED, "TABU SAMPLE_DIST unsupported");
    CHECK(qising_sample_bqm(NULL, b, &o, &ss) == QISING_E_ARG, "NULL ctx");
    CHECK(qising_sample_bqm(ctx, NULL, &o, &ss) == QISING_E_ARG, "NULL bqm");
    CHECK(qising_embedding_find_or_cache(ctx, b, NULL, &emb) == QISING_E_UNSUPPORTED && emb == NULL, "embedding stub");

    qising_hardware_graph_init(&hg);
    qising_hw_schedule_init(&hs);
    hg.num_qubits = 3;
    hg.num_edges = 2;
    hg.edges = edges;
    CHECK(qising_context_set_physical_qpu_callback(ctx, dummy_qpu, NULL, &hg, &hs) == QISING_OK, "register qpu cb");
    edges[3] = 5;
    CHECK(qising_context_set_physical_qpu_callback(ctx, dummy_qpu, NULL, &hg, &hs) == QISING_E_ARG, "bad edge");
    edges[3] = 2;
    hg.j_range[0] = 1.0;
    CHECK(qising_context_set_physical_qpu_callback(ctx, dummy_qpu, NULL, &hg, &hs) == QISING_E_ARG, "bad j_range");
    CHECK(qising_context_set_physical_qpu_callback(ctx, NULL, NULL, NULL, NULL) == QISING_OK, "unregister cb");
    CHECK(qising_context_set_vram_limit(ctx, 1u << 20) == QISING_OK && qising_context_set_vram_limit(NULL, 1) == QISING_E_ARG,
          "vram limit");
    qising_bqm_destroy(b);
}

/* ---- T1: IR, conversion, hash ------------------------------------------------------- */
static void test_ir(qising_context_t *ctx) {
    qising_bqm_t *a = NULL, *b = NULL, *c = NULL;
    int32_t n;
    int64_t m;
    double off;
    uint64_t ha, hb, hc;
    int32_t vt;
    /* duplicates, both orientations, diagonal -> offset */
    {
        double h[3] = {1, 2, 3};
        int32_t r[5] = {0, 1, 2, 2, 1};
        int32_t cc[5] = {1, 0, 1, 2, 2};
        double j[5] = {0.5, 0.25, -1.0, 4.0, 0.125};
        double hx[3], jx[3], ox;
        int32_t rx[3], cx[3];
        CHECK(qising_bqm_create_ising_coo(ctx, 3, h, 5, r, cc, j, 1.0, &a) == QISING_OK, "dup create");
        qising_bqm_get_info(a, &n, &m, &off, &ha, &vt);
        CHECK(n == 3 && m == 2 && off == 5.0 && vt == QISING_VARTYPE_SPIN, "dup merge n=%d m=%lld off=%g", n, (long long)m, off);
        qising_bqm_export_ising(a, hx, rx, cx, jx, &ox);
        CHECK(rx[0] == 0 && cx[0] == 1 && jx[0] == 0.75 && rx[1] == 1 && cx[1] == 2 && jx[1] == -0.875, "canonical COO");
    }
    /* hash: structure only */
    {
        double h[3] = {9, 9, 9};
        int32_t r[2] = {1, 2}, cc[2] = {0, 1};
        double j[2] = {-7.0, 3.0};
        CHECK(qising_bqm_create_ising_coo(ctx, 3, h, 2, r, cc, j, -3.0, &b) == QISING_OK, "hash create");
        qising_bqm_get_info(b, NULL, NULL, NULL, &hb, NULL);
        CHECK(ha == hb, "topology hash ignores magnitudes");
        CHECK(qising_bqm_update_linear_and_offset(b, NULL, 2.5) == QISING_OK, "update");
        qising_bqm_get_info(b, NULL, NULL, &off, &hc, NULL);
        CHECK(hc == hb && off == 2.5, "update keeps hash");
        {
            double hn[3] = {INFINITY, 0, 0};
            CHECK(qising_bqm_update_linear_and_offset(b, hn, 0.0) == QISING_E_ARG, "update rejects inf");
        }
        r[1] = 0;
        cc[1] = 2;
        CHECK(qising_bqm_create_ising_coo(ctx, 3, h, 2, r, cc, j, 0.0, &c) == QISING_OK, "hash create 2");
        qising_bqm_get_info(c, NULL, NULL, NULL, &hc, NULL);
        CHECK(hc != hb, "topology hash sees structure");
        qising_bqm_destroy(b);
        qising_bqm_destroy(c);
        b = c = NULL;
    }
    /* same degree sequence (identical row_ptr), different adjacency */
    {
        int32_t r1[2] = {0, 2}, c1[2] = {1, 3}, r2[2] = {0, 1}, c2[2] = {2, 3};
        double j[2] = {1.0, 1.0};
        CHECK(qising_bqm_create_ising_coo(ctx, 4, NULL, 2, r1, c1, j, 0.0, &b) == QISING_OK &&
                  qising_bqm_create_ising_coo(ctx, 4, NULL, 2, r2, c2, j, 0.0, &c) == QISING_OK,
              "hash pair create");
        qising_bqm_get_info(b, NULL, NULL, NULL, &hb, NULL);
        qising_bqm_get_info(c, NULL, NULL, NULL, &hc, NULL);
        CHECK(hb != hc, "topology hash sees col_ind, not only row_ptr");
        qising_bqm_destroy(b);
        qising_bqm_destroy(c);
        b = c = NULL;
    }
    qising_bqm_destroy(a);
    /* argument guards */
    {
        double h[2] = {0, 0}, j[1] = {1};
        int32_t r[1] = {0}, cc[1] = {2};
        double big[2] = {1e308, 1e308};
        int32_t r2[2] = {0, 0}, c2[2] = {1, 1};
        CHECK(qising_bqm_create_ising_coo(ctx, 2, h, 1, r, cc, j, 0.0, &a) == QISING_E_ARG && a == NULL, "index range");
        cc[0] = 1;
        j[0] = NAN;
        CHECK(qising_bqm_create_ising_coo(ctx, 2, h, 1, r, cc, j, 0.0, &a) == QISING_E_ARG, "NaN coupler");
        CHECK(qising_bqm_create_ising_coo(ctx, (INT32_MAX - 2) / 2 + 1, NULL, 0, NULL, NULL, NULL, 0.0, &a) == QISING_E_ARG,
              "n_vars cap");
        CHECK(qising_bqm_create_ising_coo(ctx, 2, h, 2, r2, c2, big, 0.0, &a) == QISING_E_NUMERIC, "merge overflow");
        CHECK(strlen(qising_context_last_error(ctx)) > 0, "error message set");
        CHECK(qising_bqm_create_ising_coo(ctx, 0, NULL, 0, NULL, NULL, NULL, 4.0, &a) == QISING_OK, "empty model");
        {
            double e = 0;
            CHECK(qising_bqm_eval_energy(a, QISING_VARTYPE_SPIN, NULL, &e) == QISING_OK && e == 4.0, "empty energy");
        }
        qising_bqm_destroy(a);
        a = NULL;
    }
    /* QUBO <-> Ising: every assignment, both directions */
    {
        int trial;
        for (trial = 0; trial < 6; ++trial) {
            Raw q;
            int8_t s[64], xb[64];
            uint32_t x;
            int ok = 1, ok2 = 1, i;
            double ql[12], qq[64], qo;
            int32_t qr[64], qc[64];
            int64_t mm;
            qising_bqm_t *back = NULL;
            raw_random(&q, 10, 24, 1, 1.0);
            a = raw_make(ctx, &q);
            qising_bqm_get_info(a, NULL, &mm, NULL, NULL, &vt);
            CHECK(vt == QISING_VARTYPE_BINARY, "qubo vartype");
            qising_bqm_export_qubo(a, ql, qr, qc, qq, &qo);
            CHECK(qising_bqm_create_qubo_coo(ctx, 10, ql, mm, qr, qc, qq, qo, &back) == QISING_OK, "re-import");
            for (x = 0; x < (1u << 10); ++x) {
                double e0, e1, e2, e3;
                idx_to_spins(10, x, s);
                for (i = 0; i < 10; ++i) xb[i] = (int8_t)((s[i] + 1) / 2);
                e0 = raw_energy(&q, s);
                qising_bqm_eval_energy(a, QISING_VARTYPE_SPIN, s, &e1);
                qising_bqm_eval_energy(a, QISING_VARTYPE_BINARY, xb, &e2);
                qising_bqm_eval_energy(back, QISING_VARTYPE_BINARY, xb, &e3);
                if (!rel_close(e0, e1, 1e-13) || e1 != e2) ok = 0;
                if (!rel_close(e0, e3, 1e-13)) ok2 = 0;
            }
            CHECK(ok, "QUBO->Ising energies identical on all 2^10 states (trial %d)", trial);
            CHECK(ok2, "Ising->QUBO->Ising round trip (trial %d)", trial);
            qising_bqm_destroy(a);
            qising_bqm_destroy(back);
        }
        /* integer data -> exact offset arithmetic */
        {
            double ql[2] = {3, -5}, qv[1] = {8};
            int32_t qr[1] = {0}, qc[1] = {1};
            double e;
            int8_t x11[2] = {1, 1}, x00[2] = {0, 0};
            CHECK(qising_bqm_create_qubo_coo(ctx, 2, ql, 1, qr, qc, qv, 0.5, &a) == QISING_OK, "int qubo");
            qising_bqm_eval_energy(a, QISING_VARTYPE_BINARY, x11, &e);
            CHECK(e == 6.5, "exact E(1,1) = %g", e);
            qising_bqm_eval_energy(a, QISING_VARTYPE_BINARY, x00, &e);
            CHECK(e == 0.5, "exact E(0,0) offset = %g", e);
            x00[0] = 2;
            CHECK(qising_bqm_eval_energy(a, QISING_VARTYPE_BINARY, x00, &e) == QISING_E_ARG, "bad bit value");
            qising_bqm_destroy(a);
        }
    }
}

/* ---- T2: brute-force ground-state parity -------------------------------------------- */
static double sample_min(qising_context_t *ctx, const qising_bqm_t *b, int backend, int reads, int sweeps, int presolve,
                         uint64_t seed, int32_t *fixed_out, uint32_t *flags_out) {
    qising_sample_options_t o;
    qising_sampleset_t *ss = NULL;
    double mn;
    qising_sample_options_init(&o);
    o.backend = backend;
    o.num_reads = reads;
    o.num_sweeps = sweeps;
    o.use_presolve = presolve;
    o.seed = seed;
    o.trotter_slices = 8;
    if (qising_sample_bqm(ctx, b, &o, &ss) != QISING_OK) {
        printf("sample failed: %s\n", qising_context_last_error(ctx));
        return NAN;
    }
    mn = ss->min_energy;
    if (fixed_out) *fixed_out = ss->vars_fixed_presolve;
    if (flags_out) *flags_out = ss->flags;
    qising_sampleset_free(ss);
    return mn;
}

/* HUBO raw data */
typedef struct {
    int n, nt, vartype;
    int64_t tp[80];
    int32_t tv[400];
    double c[80];
    double off;
} RawH;

static double rawh_energy(const RawH *q, const int8_t *s) {
    double e = q->off;
    int t;
    int64_t k;
    for (t = 0; t < q->nt; ++t) {
        double p = 1.0;
        for (k = q->tp[t]; k < q->tp[t + 1]; ++k) {
            int8_t v = s[q->tv[k]];
            p *= q->vartype == QISING_VARTYPE_BINARY ? (double)((v + 1) / 2) : (double)v;
        }
        e += q->c[t] * p;
    }
    return e;
}

static void rawh_random(RawH *q, int n, int nt, int maxdeg, int vartype) {
    int t, a;
    memset(q, 0, sizeof *q);
    q->n = n;
    q->nt = nt;
    q->vartype = vartype;
    q->off = t_unif(-1, 1);
    q->tp[0] = 0;
    for (t = 0; t < nt; ++t) {
        int d = 1 + t_int(maxdeg);
        if (t < 4) d = maxdeg; /* guarantee high-order terms */
        for (a = 0; a < d; ++a) q->tv[q->tp[t] + a] = t_int(n); /* repeats allowed: x^2 = x, s^2 = 1 */
        q->tp[t + 1] = q->tp[t] + d;
        q->c[t] = t_unif(-1, 1);
    }
}

static void test_ground_states(qising_context_t *ctx) {
    int trial, be;
    const int backends[3] = {QISING_BACKEND_CPU_SA, QISING_BACKEND_CPU_TABU, QISING_BACKEND_CPU_SQA_PIMC};
    for (trial = 0; trial < 4; ++trial) {
        Raw q;
        qising_bqm_t *b;
        double emin;
        int n = trial < 2 ? 18 : 14;
        raw_random(&q, n, trial < 2 ? 3 * n : 2 * n, trial & 1, 1.0);
        emin = raw_brute_min(&q);
        b = raw_make(ctx, &q);
        for (be = 0; be < 3; ++be) {
            double got = sample_min(ctx, b, backends[be], 16, backends[be] == QISING_BACKEND_CPU_SQA_PIMC ? 600 : 1500, 0,
                                    77 + (uint64_t)trial, NULL, NULL);
            CHECK(rel_close(got, emin, 1e-12), "%s n=%d backend %d: min %.15g vs brute %.15g",
                  q.binary ? "QUBO" : "Ising", n, backends[be], got, emin);
        }
        qising_bqm_destroy(b);
    }
    /* Rosenberg penalty is never zero, even for an all-zero cubic monomial */
    {
        int64_t tp[3] = {0, 3, 4};
        int32_t tv[4] = {0, 1, 2, 0};
        double cf[2] = {0.0, 0.5};
        qising_hubo_t *hb = NULL;
        qising_bqm_t *qb = NULL;
        int32_t n_aux = 0, nq = 0;
        double ql[8], qo;
        CHECK(qising_hubo_create(ctx, 3, QISING_VARTYPE_BINARY, 2, tp, tv, cf, 0.0, &hb) == QISING_OK &&
                  qising_hubo_to_bqm_rosenberg(ctx, hb, 1.25, &qb, &n_aux) == QISING_OK && n_aux == 1,
              "zero-coefficient cubic quadratized");
        qising_bqm_get_info(qb, &nq, NULL, NULL, NULL, NULL);
        qising_bqm_export_qubo(qb, ql, NULL, NULL, NULL, &qo);
        CHECK(nq == 4 && ql[3] > 0.0, "aux penalty 3*L = %g > 0 (never strength 0)", nq == 4 ? ql[3] : -1.0);
        qising_bqm_destroy(qb);
        qising_hubo_destroy(hb);
    }
    /* HUBO d in {3, 4}: native energy, Rosenberg exactness, sampled optimum */
    for (trial = 0; trial < 4; ++trial) {
        RawH q;
        qising_hubo_t *hb = NULL;
        qising_bqm_t *qb = NULL;
        int32_t n_aux = -1, nq = 0;
        int d = 3 + (trial & 1), vt = (trial >> 1) ? QISING_VARTYPE_SPIN : QISING_VARTYPE_BINARY;
        int8_t s[64], xs[64];
        uint32_t x, y;
        double hmin = INFINITY;
        int ok_native = 1, ok_ros = 1, i;
        rawh_random(&q, 8, 10, d, vt);
        CHECK(qising_hubo_create(ctx, q.n, vt, q.nt, q.tp, q.tv, q.c, q.off, &hb) == QISING_OK, "hubo create");
        CHECK(qising_hubo_to_bqm_rosenberg(ctx, hb, 0.0, &qb, &n_aux) == QISING_E_ARG && qb == NULL, "penalty 0 rejected");
        CHECK(qising_hubo_to_bqm_rosenberg(ctx, hb, -1.0, &qb, &n_aux) == QISING_E_ARG, "penalty < 0 rejected");
        CHECK(qising_hubo_to_bqm_rosenberg(ctx, hb, 1.25, &qb, &n_aux) == QISING_OK && n_aux > 0, "rosenberg aux=%d", n_aux);
        qising_bqm_get_info(qb, &nq, NULL, NULL, NULL, NULL);
        CHECK(nq == q.n + n_aux && nq <= 20, "quadratized size %d", nq);
        for (x = 0; nq <= 20 && x < (1u << q.n); ++x) {
            double eh, el, best = INFINITY;
            idx_to_spins(q.n, x, s);
            eh = rawh_energy(&q, s);
            if (eh < hmin) hmin = eh;
            if (vt == QISING_VARTYPE_SPIN) qising_hubo_eval_energy(hb, QISING_VARTYPE_SPIN, s, &el);
            else {
                for (i = 0; i < q.n; ++i) xs[i] = (int8_t)((s[i] + 1) / 2);
                qising_hubo_eval_energy(hb, QISING_VARTYPE_BINARY, xs, &el);
            }
            if (!rel_close(eh, el, 1e-13)) ok_native = 0;
            for (y = 0; y < (1u << n_aux); ++y) {
                double e;
                for (i = 0; i < q.n; ++i) xs[i] = (int8_t)((s[i] + 1) / 2);
                for (i = 0; i < n_aux; ++i) xs[q.n + i] = (int8_t)((y >> i) & 1u);
                qising_bqm_eval_energy(qb, QISING_VARTYPE_BINARY, xs, &e);
                if (e < best) best = e;
            }
            if (!rel_close(best, eh, 1e-12)) ok_ros = 0;
        }
        CHECK(ok_native, "native HUBO energy (d=%d, vt=%d)", d, vt);
        CHECK(ok_ros, "min_y E_rosenberg(x, y) == E_hubo(x) on all x (d=%d, vt=%d)", d, vt);
        for (be = 0; be < 3; ++be) {
            qising_sample_options_t o;
            qising_sampleset_t *ss = NULL;
            qising_sample_options_init(&o);
            o.backend = backends[be];
            o.num_reads = 16;
            o.num_sweeps = 800;
            o.trotter_slices = 8;
            o.seed = 5;
            CHECK(qising_sample_hubo(ctx, hb, &o, &ss) == QISING_OK, "sample_hubo");
            if (ss) {
                CHECK(rel_close(ss->min_energy, hmin, 1e-12) && (ss->flags & QISING_FLAG_QUADRATIZED) && ss->vartype == vt,
                      "HUBO d=%d backend %d min %.15g vs %.15g", d, backends[be], ss->min_energy, hmin);
                qising_sampleset_free(ss);
            }
        }
        qising_bqm_destroy(qb);
        qising_hubo_destroy(hb);
    }
}

/* ---- T3: QPBO -------------------------------------------------------------------------------- */
static void test_qpbo(qising_context_t *ctx) {
    int trial, total_fixed = 0, i;
    /* planted strong autarky: |h_i| > sum_j |J_ij| forces s_i = -sgn(h_i) */
    {
        Raw q;
        qising_bqm_t *b;
        int8_t fx[64];
        int32_t nf = 0;
        raw_random(&q, 12, 20, 0, 1.0);
        q.h[3] = 40.0;
        q.h[7] = -40.0;
        b = raw_make(ctx, &q);
        CHECK(qising_bqm_presolve_qpbo(ctx, b, fx, &nf, NULL, NULL) == QISING_OK, "presolve");
        CHECK(fx[3] == -1 && fx[7] == 1 && nf >= 2, "planted autarky fixed (fx3=%d fx7=%d nf=%d)", fx[3], fx[7], nf);
        qising_bqm_destroy(b);
    }
    /* persistency + exact fold-back on random instances */
    for (trial = 0; trial < 60; ++trial) {
        Raw q;
        qising_bqm_t *b, *red = NULL;
        int8_t fx[64], s[64], sr[64];
        int32_t fi[64], nf = 0, nr = 0;
        double emin, cmin = INFINITY;
        uint32_t x;
        int ok = 1;
        int n = 8 + (trial % 7);
        raw_random(&q, n, trial % 3 == 0 ? n / 2 : n + trial % 5, trial & 1, 1.0);
        if (trial % 4 == 0)
            for (i = 0; i < n; i += 3) q.h[i] *= 6.0; /* make some variables fixable */
        emin = raw_brute_min(&q);
        b = raw_make(ctx, &q);
        CHECK(qising_bqm_presolve_qpbo(ctx, b, fx, &nf, &red, fi) == QISING_OK, "presolve %d", trial);
        qising_bqm_get_info(red, &nr, NULL, NULL, NULL, NULL);
        CHECK(nr == n - nf, "reduced size");
        total_fixed += nf;
        for (x = 0; x < (1u << n); ++x) {
            double ef, er;
            int consistent = 1;
            idx_to_spins(n, x, s);
            for (i = 0; i < n; ++i)
                if (fx[i] && s[i] != fx[i]) consistent = 0;
            if (!consistent) continue;
            ef = raw_energy(&q, s);
            if (ef < cmin) cmin = ef;
            for (i = 0; i < n; ++i)
                if (fi[i] >= 0) sr[fi[i]] = s[i];
            qising_bqm_eval_energy(red, QISING_VARTYPE_SPIN, sr, &er);
            if (!rel_close(ef, er, 1e-12)) ok = 0;
        }
        CHECK(rel_close(cmin, emin, 1e-12), "persistency trial %d: min with fixings %.15g vs %.15g (nf=%d)", trial, cmin, emin, nf);
        CHECK(ok, "fold-back exact (E_full == E_reduced) trial %d", trial);
        CHECK(rel_close(sample_min(ctx, b, QISING_BACKEND_CPU_SA, 8, 400, 1, 3, NULL, NULL), emin, 1e-12),
              "presolved SA optimum trial %d", trial);
        qising_bqm_destroy(red);
        qising_bqm_destroy(b);
    }
    CHECK(total_fixed > 60, "presolve fixes variables in aggregate (%d)", total_fixed);
    /* degenerate integer / zero-field instances exercise the weak (SCC) fixings */
    {
        int bad = 0, weak_total = 0;
        for (trial = 0; trial < 2500; ++trial) {
            Raw q;
            qising_bqm_t *b, *red = NULL;
            int8_t fx[64], s[64], sr[64];
            int32_t fi[64], nf = 0;
            double emin, cmin = INFINITY;
            uint32_t x;
            int n = 2 + t_int(9), k, fold_ok = 1;
            int zero_fields = t_int(3) == 0;
            memset(&q, 0, sizeof q);
            q.n = n;
            q.m = t_int(2 * n + 1);
            for (k = 0; k < n; ++k) q.h[k] = (zero_fields && t_int(2)) ? 0.0 : (double)(t_int(7) - 3);
            for (k = 0; k < q.m; ++k) {
                q.r[k] = t_int(n);
                q.c[k] = (q.r[k] + 1 + t_int(n - 1)) % n;
                q.v[k] = (double)(t_int(7) - 3);
            }
            emin = raw_brute_min(&q);
            b = raw_make(ctx, &q);
            qising_bqm_presolve_qpbo(ctx, b, fx, &nf, &red, fi);
            weak_total += nf;
            for (x = 0; x < (1u << n); ++x) {
                double ef, er;
                int consistent = 1;
                idx_to_spins(n, x, s);
                for (i = 0; i < n; ++i)
                    if (fx[i] && s[i] != fx[i]) consistent = 0;
                if (!consistent) continue;
                ef = raw_energy(&q, s);
                if (ef < cmin) cmin = ef;
                for (i = 0; i < n; ++i)
                    if (fi[i] >= 0) sr[fi[i]] = s[i];
                qising_bqm_eval_energy(red, QISING_VARTYPE_SPIN, sr, &er);
                if (ef != er) fold_ok = 0; /* integer data: exact */
            }
            if (cmin != emin || !fold_ok) {
                if (bad < 3) printf("  degenerate persistency violation: trial %d n=%d nf=%d %g vs %g\n", trial, n, nf, cmin, emin);
                ++bad;
            }
            qising_bqm_destroy(red);
            qising_bqm_destroy(b);
        }
        CHECK(bad == 0 && weak_total > 2500, "degenerate persistency (2500 instances): %d violations, %d fixed", bad, weak_total);
    }
    /* n_rem == 0: everything fixed; M == 0 */
    {
        double h[5] = {3, -3, 3, -3, 3};
        int32_t r[4] = {0, 1, 2, 3}, c[4] = {1, 2, 3, 4};
        double j[4] = {0.5, -0.5, 0.5, -0.5};
        qising_bqm_t *b = NULL;
        int32_t nf = -1;
        uint32_t fl = 0;
        double e;
        qising_sample_options_t o;
        qising_sampleset_t *ss = NULL;
        CHECK(qising_bqm_create_ising_coo(ctx, 5, h, 4, r, c, j, 1.0, &b) == QISING_OK, "all-fixed create");
        e = sample_min(ctx, b, QISING_BACKEND_CPU_SQA_PIMC, 4, 50, 1, 1, &nf, &fl);
        CHECK(nf == 5 && (fl & QISING_FLAG_PRESOLVED) && e == 1.0 - 15.0, "n_rem == 0 (nf=%d, e=%g)", nf, e);
        /* SAMPLE_DIST strictly bypasses presolve */
        qising_sample_options_init(&o);
        o.mode = QISING_MODE_SAMPLE_DIST;
        o.use_presolve = 1;
        o.num_reads = 64;
        CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_OK && ss->vars_fixed_presolve == 0 &&
                  !(ss->flags & QISING_FLAG_PRESOLVED),
              "SAMPLE_DIST bypass");
        qising_sampleset_free(ss);
        qising_bqm_destroy(b);
    }
    {
        double h[4] = {0, 0, 0, 0};
        int32_t r[2] = {0, 2}, c[2] = {1, 3};
        double j[2] = {0, 0};
        qising_bqm_t *b = NULL;
        int8_t fx[4];
        int32_t nf = -1;
        CHECK(qising_bqm_create_ising_coo(ctx, 4, h, 2, r, c, j, 2.0, &b) == QISING_OK, "M=0 create");
        CHECK(qising_bqm_presolve_qpbo(ctx, b, fx, &nf, NULL, NULL) == QISING_OK && nf == 0, "M == 0 fixes nothing");
        CHECK(sample_min(ctx, b, QISING_BACKEND_CPU_SA, 3, 10, 1, 1, NULL, NULL) == 2.0, "M == 0 energy");
        qising_bqm_destroy(b);
    }
}

/* ---- exact TFIM diagonal via Jacobi eigendecomposition ------------------------------- */
static void jacobi_eig(int N, double *A, double *V) {
    int i, j, k, sweep;
    for (i = 0; i < N * N; ++i) V[i] = 0.0;
    for (i = 0; i < N; ++i) V[i * N + i] = 1.0;
    for (sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0, tot = 0.0;
        for (i = 0; i < N; ++i)
            for (j = 0; j < N; ++j) {
                tot += A[i * N + j] * A[i * N + j];
                if (i != j) off += A[i * N + j] * A[i * N + j];
            }
        if (off <= 1e-30 * tot) break;
        for (i = 0; i < N; ++i)
            for (j = i + 1; j < N; ++j) {
                double aij = A[i * N + j], th, t, cs, sn;
                if (fabs(aij) < 1e-300) continue;
                th = (A[j * N + j] - A[i * N + i]) / (2.0 * aij);
                t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
                cs = 1.0 / sqrt(t * t + 1.0);
                sn = t * cs;
                for (k = 0; k < N; ++k) {
                    double akj = A[k * N + i], akk = A[k * N + j];
                    A[k * N + i] = cs * akj - sn * akk;
                    A[k * N + j] = sn * akj + cs * akk;
                }
                for (k = 0; k < N; ++k) {
                    double aik = A[i * N + k], ajk = A[j * N + k];
                    A[i * N + k] = cs * aik - sn * ajk;
                    A[j * N + k] = sn * aik + cs * ajk;
                }
                for (k = 0; k < N; ++k) {
                    double vki = V[k * N + i], vkj = V[k * N + j];
                    V[k * N + i] = cs * vki - sn * vkj;
                    V[k * N + j] = sn * vki + cs * vkj;
                }
            }
    }
}

/* p(s) = <s| exp(-beta H) |s> / Z,  H = diag(E_cl) - gamma sum_i X_i */
static void tfim_diag(const Raw *q, double beta, double gamma, double *p) {
    const int n = q->n, N = 1 << n;
    double *A = (double *)calloc((size_t)N * N, sizeof(double));
    double *V = (double *)calloc((size_t)N * N, sizeof(double));
    int8_t s[16];
    int x, i, k;
    double lmin = INFINITY, Z = 0.0;
    for (x = 0; x < N; ++x) {
        idx_to_spins(n, (uint32_t)x, s);
        A[x * N + x] = raw_energy(q, s);
        for (i = 0; i < n; ++i) A[x * N + (x ^ (1 << i))] -= gamma;
    }
    jacobi_eig(N, A, V);
    for (k = 0; k < N; ++k)
        if (A[k * N + k] < lmin) lmin = A[k * N + k];
    for (x = 0; x < N; ++x) {
        double v = 0.0;
        for (k = 0; k < N; ++k) v += V[x * N + k] * V[x * N + k] * exp(-beta * (A[k * N + k] - lmin));
        p[x] = v;
        Z += v;
    }
    for (x = 0; x < N; ++x) p[x] /= Z;
    free(A);
    free(V);
}

static double tvd_of(const qising_sampleset_t *ss, const double *p, int n, int *nan_seen) {
    int N = 1 << n, r, x;
    double *h = (double *)calloc((size_t)N, sizeof(double)), t = 0.0;
    for (r = 0; r < ss->num_reads; ++r) {
        h[spins_to_idx(n, ss->samples + (size_t)r * n, 0)] += 1.0;
        if (!isfinite(ss->energies[r])) *nan_seen = 1;
    }
    for (x = 0; x < N; ++x) t += fabs(h[x] / ss->num_reads - p[x]);
    free(h);
    return 0.5 * t;
}

static void test_sqa_tfim(qising_context_t *ctx) {
    Raw q;
    qising_bqm_t *b;
    double p[64];
    const double gammas[3] = {0.0, 0.5, 2.0};
    int g, nan_seen = 0;
    memset(&q, 0, sizeof q);
    q.n = 6;
    {
        int i;
        for (i = 0; i < 6; ++i) {
            q.h[i] = 0.3 * (double)((i % 3) - 1);
            q.r[i] = i;
            q.c[i] = (i + 1) % 6;
            q.v[i] = (i % 2) ? -0.8 : 0.6;
        }
        q.r[6] = 0;
        q.c[6] = 3;
        q.v[6] = 0.7;
        q.m = 7;
    }
    b = raw_make(ctx, &q);
    for (g = 0; g < 3; ++g) {
        qising_sample_options_t o;
        qising_sampleset_t *ss = NULL;
        double tv;
        tfim_diag(&q, 1.0, gammas[g], p);
        qising_sample_options_init(&o);
        o.backend = QISING_BACKEND_CPU_SQA_PIMC;
        o.mode = QISING_MODE_SAMPLE_DIST;
        o.beta = 1.0;
        o.gamma = gammas[g];
        o.trotter_slices = 32;
        o.num_reads = 160000;
        o.num_chains = 64;
        o.burn_in_sweeps = 200;
        o.thin_sweeps = 2;
        o.greedy_polish = 1; /* must be ignored */
        o.seed = 11;
        CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_OK, "sqa dist");
        tv = tvd_of(ss, p, 6, &nan_seen);
        printf("  SQA SAMPLE_DIST 6Q TFIM gamma=%.1f P=32: TVD = %.4f\n", gammas[g], tv);
        CHECK(tv < 0.02, "SQA TVD %.4f >= 0.02 at gamma %.1f", tv, gammas[g]);
        qising_sampleset_free(ss);
    }
    /* P = 1 (no imaginary-time coupling) and the gamma -> 0+ limit equal the classical Boltzmann law */
    {
        int k;
        const int Ps[2] = {1, 16};
        const double gs[2] = {0.0, 1e-300};
        tfim_diag(&q, 1.0, 0.0, p);
        for (k = 0; k < 2; ++k) {
            qising_sample_options_t o;
            qising_sampleset_t *ss = NULL;
            double tv;
            qising_sample_options_init(&o);
            o.backend = QISING_BACKEND_CPU_SQA_PIMC;
            o.mode = QISING_MODE_SAMPLE_DIST;
            o.trotter_slices = Ps[k];
            o.gamma = gs[k];
            o.num_reads = 160000;
            o.num_chains = 64;
            o.burn_in_sweeps = 200;
            o.thin_sweeps = 2;
            o.seed = 12;
            CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_OK, "sqa limit");
            tv = tvd_of(ss, p, 6, &nan_seen);
            printf("  SQA SAMPLE_DIST P=%d gamma=%g: TVD vs classical = %.4f\n", Ps[k], gs[k], tv);
            CHECK(tv < 0.02, "SQA limit P=%d TVD %.4f", Ps[k], tv);
            qising_sampleset_free(ss);
        }
    }
    CHECK(!nan_seen, "no NaN energies in SQA");
    qising_bqm_destroy(b);
}

/* ---- T5: SA SAMPLE_DIST Boltzmann KL at N = 12 ---------------------------------------- */
static void test_sa_kl(qising_context_t *ctx) {
    Raw q;
    qising_bqm_t *b;
    const int n = 12, N = 1 << 12;
    double *p = (double *)calloc((size_t)N, sizeof(double)), *h = (double *)calloc((size_t)N, sizeof(double));
    double Z = 0.0, emin = INFINITY, kl = 0.0;
    int8_t s[12];
    int x, r;
    qising_sample_options_t o;
    qising_sampleset_t *ss = NULL, *ss0 = NULL;
    const double beta = 0.7;
    raw_random(&q, n, 22, 0, 1.0);
    b = raw_make(ctx, &q);
    for (x = 0; x < N; ++x) {
        idx_to_spins(n, (uint32_t)x, s);
        p[x] = raw_energy(&q, s);
        if (p[x] < emin) emin = p[x];
    }
    for (x = 0; x < N; ++x) {
        p[x] = exp(-beta * (p[x] - emin));
        Z += p[x];
    }
    for (x = 0; x < N; ++x) p[x] /= Z;
    qising_sample_options_init(&o);
    o.mode = QISING_MODE_SAMPLE_DIST;
    o.beta = beta;
    o.num_reads = 400000;
    o.num_chains = 64;
    o.burn_in_sweeps = 200;
    o.thin_sweeps = 2;
    o.greedy_polish = 1;
    o.seed = 21;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss) == QISING_OK, "sa dist");
    for (r = 0; r < ss->num_reads; ++r) h[spins_to_idx(n, ss->samples + (size_t)r * n, 0)] += 1.0;
    for (x = 0; x < N; ++x)
        if (h[x] > 0) {
            double e = h[x] / ss->num_reads;
            kl += e * log(e / p[x]);
        }
    printf("  SA SAMPLE_DIST N=12 beta=%.2f: KL(emp||exact) = %.5f\n", beta, kl);
    CHECK(kl < 0.02, "SA KL %.5f >= 0.02", kl);
    o.greedy_polish = 0;
    CHECK(qising_sample_bqm(ctx, b, &o, &ss0) == QISING_OK, "sa dist (polish off)");
    CHECK(memcmp(ss->samples, ss0->samples, (size_t)ss->num_reads * n) == 0, "greedy_polish ignored in SAMPLE_DIST");
    qising_sampleset_free(ss);
    qising_sampleset_free(ss0);
    /* native HUBO sampling (no quadratization) in SAMPLE_DIST, both domains */
    int vti;
    for (vti = 0; vti < 2; ++vti) {
        RawH hq;
        qising_hubo_t *hb = NULL;
        double ph[256], Zh = 0.0, hm = INFINITY, tv = 0.0;
        double hh[256];
        int nn = 8;
        const int hvt = vti ? QISING_VARTYPE_BINARY : QISING_VARTYPE_SPIN;
        rawh_random(&hq, nn, 12, 3, hvt);
        qising_hubo_create(ctx, nn, hvt, hq.nt, hq.tp, hq.tv, hq.c, hq.off, &hb);
        for (x = 0; x < 256; ++x) {
            idx_to_spins(nn, (uint32_t)x, s);
            ph[x] = rawh_energy(&hq, s);
            if (ph[x] < hm) hm = ph[x];
            hh[x] = 0.0;
        }
        for (x = 0; x < 256; ++x) Zh += (ph[x] = exp(-1.0 * (ph[x] - hm)));
        qising_sample_options_init(&o);
        o.mode = QISING_MODE_SAMPLE_DIST;
        o.num_reads = 250000;
        o.num_chains = 32;
        o.seed = 4;
        CHECK(qising_sample_hubo(ctx, hb, &o, &ss) == QISING_OK && !(ss->flags & QISING_FLAG_QUADRATIZED), "hubo dist");
        for (r = 0; r < ss->num_reads; ++r) hh[spins_to_idx(nn, ss->samples + (size_t)r * nn, 0)] += 1.0; /* 1 = up / bit set */
        for (x = 0; x < 256; ++x) tv += fabs(hh[x] / ss->num_reads - ph[x] / Zh);
        tv *= 0.5;
        printf("  HUBO native SA SAMPLE_DIST d=3 N=8 vartype=%d: TVD = %.4f\n", hvt, tv);
        CHECK(tv < 0.02, "native HUBO TVD %.4f", tv);
        qising_sampleset_free(ss);
        qising_hubo_destroy(hb);
    }
    qising_bqm_destroy(b);
    free(p);
    free(h);
}

/* ---- T6/T7: thread invariance, scale invariance, digest ------------------------------- */
static uint64_t digest_set(uint64_t d, const qising_sampleset_t *ss) {
    size_t k, cells = (size_t)ss->num_reads * (size_t)ss->num_vars;
    for (k = 0; k < cells; ++k) d = (d ^ (uint8_t)ss->samples[k]) * 0x100000001b3ULL;
    for (k = 0; k < (size_t)ss->num_reads; ++k) {
        uint64_t u;
        memcpy(&u, &ss->energies[k], 8);
        d = (d ^ u) * 0x100000001b3ULL;
    }
    return d;
}

static qising_sampleset_t *run_cfg(qising_context_t *ctx, const qising_bqm_t *b, int backend, int mode, int threads) {
    qising_sample_options_t o;
    qising_sampleset_t *ss = NULL;
    qising_sample_options_init(&o);
    o.backend = backend;
    o.mode = mode;
    o.num_reads = 37;
    o.num_sweeps = 120;
    o.num_threads = threads;
    o.num_chains = 9;
    o.burn_in_sweeps = 20;
    o.trotter_slices = 6;
    o.seed = 99;
    if (qising_sample_bqm(ctx, b, &o, &ss) != QISING_OK) return NULL;
    return ss;
}

static uint64_t thread_digest(qising_context_t *ctx, int threads) {
    Raw q;
    qising_bqm_t *b;
    uint64_t d = 0xcbf29ce484222325ULL;
    int be, mode;
    uint64_t saved = t_state;
    t_state = 0xabcdefULL;
    raw_random(&q, 40, 120, 0, 1.0);
    t_state = saved;
    b = raw_make(ctx, &q);
    for (be = 0; be < 3; ++be)
        for (mode = 0; mode < 2; ++mode) {
            qising_sampleset_t *ss;
            if (be == QISING_BACKEND_CPU_TABU && mode == QISING_MODE_SAMPLE_DIST) continue;
            ss = run_cfg(ctx, b, be, mode, threads);
            if (!ss) return 0;
            d = digest_set(d, ss);
            qising_sampleset_free(ss);
        }
    qising_bqm_destroy(b);
    return d;
}

static void test_invariance(qising_context_t *ctx) {
    uint64_t d1 = thread_digest(ctx, 1), d4 = thread_digest(ctx, 4), d16 = thread_digest(ctx, 16);
    CHECK(d1 != 0 && d1 == d4 && d1 == d16, "bitwise thread invariance (1/4/16): %016llx %016llx %016llx",
          (unsigned long long)d1, (unsigned long long)d4, (unsigned long long)d16);
    /* power-of-two rescaling leaves every decision identical (Trap #30/#32) */
    {
        Raw q, qs;
        int be, k, sc;
        const double scales[2] = {0x1p-600, 0x1p600};
        raw_random(&q, 24, 60, 0, 1.0);
        for (sc = 0; sc < 2; ++sc) {
            qising_bqm_t *b0, *b1;
            qs = q;
            qs.off *= scales[sc];
            for (k = 0; k < q.n; ++k) qs.h[k] *= scales[sc];
            for (k = 0; k < q.m; ++k) qs.v[k] *= scales[sc];
            b0 = raw_make(ctx, &q);
            b1 = raw_make(ctx, &qs);
            for (be = 0; be < 3; ++be) {
                qising_sampleset_t *s0 = run_cfg(ctx, b0, be, QISING_MODE_OPTIMIZE, 2);
                qising_sampleset_t *s1 = run_cfg(ctx, b1, be, QISING_MODE_OPTIMIZE, 2);
                CHECK(s0 && s1 && memcmp(s0->samples, s1->samples, (size_t)s0->num_reads * s0->num_vars) == 0 &&
                          s1->min_energy == s0->min_energy * scales[sc],
                      "scale invariance backend %d scale %g", be, scales[sc]);
                qising_sampleset_free(s0);
                qising_sampleset_free(s1);
            }
            {
                int8_t f0[64], f1[64];
                int32_t n0 = 0, n1 = 0;
                qising_bqm_presolve_qpbo(ctx, b0, f0, &n0, NULL, NULL);
                qising_bqm_presolve_qpbo(ctx, b1, f1, &n1, NULL, NULL);
                CHECK(n0 == n1 && memcmp(f0, f1, (size_t)q.n) == 0, "QPBO scale invariance");
            }
            qising_bqm_destroy(b0);
            qising_bqm_destroy(b1);
        }
    }
}

int main(int argc, char **argv) {
    qising_context_t *ctx = NULL;
    if (qising_context_create(&ctx) != QISING_OK) return 2;
    if (argc > 1 && strcmp(argv[1], "--digest") == 0) {
        uint64_t d = thread_digest(ctx, 0); /* runtime default: OMP_NUM_THREADS */
        printf("DIGEST %016llx\n", (unsigned long long)d);
        qising_context_destroy(ctx);
        return d ? 0 : 1;
    }
    test_abi(ctx);
    test_ir(ctx);
    test_ground_states(ctx);
    test_qpbo(ctx);
    test_sqa_tfim(ctx);
    test_sa_kl(ctx);
    test_invariance(ctx);
    qising_context_destroy(ctx);
    printf("test_ising_core: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
