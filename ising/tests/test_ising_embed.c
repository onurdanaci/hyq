/* r024d gates: Cai-Macready-Roy minor embedding, the per-context embedding
 * cache, and the EXT_PHYSICAL_QPU pipeline (embed -> chain strength ->
 * asymmetric autoscale -> callback -> majority / energy-tie unembed) driven by
 * an offline mock annealer (physical CPU_SA on a second context). */
#define _POSIX_C_SOURCE 200809L
#include "qising/core.h"
#include "qising/solvers.h"

#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

static uint64_t mix64(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

/* ---- hardware graphs --------------------------------------------------- */
typedef struct {
    int32_t n, m;
    int32_t *e; /* 2 * m */
    uint8_t *act;
} Hw;

static void hw_free(Hw *h) {
    free(h->e);
    free(h->act);
    memset(h, 0, sizeof *h);
}

static void hw_edge(Hw *h, int32_t cap, int32_t u, int32_t v) {
    if (h->m < cap) {
        h->e[2 * h->m] = u;
        h->e[2 * h->m + 1] = v;
        ++h->m;
    }
}

/* Zephyr(m, t) in the dwave-networkx coordinate convention
 * (u, w, k, j, z) -> (((u M + w) t + k) 2 + j) m + z, M = 2m + 1. */
static int32_t zid(int m, int t, int u, int w, int k, int j, int z) {
    return (((u * (2 * m + 1) + w) * t + k) * 2 + j) * m + z;
}

static Hw zephyr(int m, int t, int defect_pct, uint64_t seed) {
    Hw h;
    const int M = 2 * m + 1;
    int32_t cap = 16 * m * m * t * t + 4 * M * t * m + 8;
    int u, w, k, j, z, a, b, i, hh;
    h.n = 4 * t * m * M;
    h.m = 0;
    h.e = (int32_t *)malloc(sizeof(int32_t) * 2 * (size_t)cap);
    h.act = (uint8_t *)malloc((size_t)h.n);
    for (u = 0; u < 2; ++u)
        for (w = 0; w < M; ++w)
            for (k = 0; k < t; ++k)
                for (j = 0; j < 2; ++j)
                    for (z = 0; z + 1 < m; ++z) hw_edge(&h, cap, zid(m, t, u, w, k, j, z), zid(m, t, u, w, k, j, z + 1));
    for (u = 0; u < 2; ++u)
        for (w = 0; w < M; ++w)
            for (k = 0; k < t; ++k)
                for (a = 0; a < 2; ++a)
                    for (z = a; z < m; ++z) hw_edge(&h, cap, zid(m, t, u, w, k, 0, z), zid(m, t, u, w, k, 1, z - a));
    for (w = 0; w < m; ++w)
        for (z = 0; z < m; ++z)
            for (i = 0; i < 2; ++i)
                for (j = 0; j < 2; ++j)
                    for (a = 0; a < 2; ++a)
                        for (b = 0; b < 2; ++b)
                            for (k = 0; k < t; ++k)
                                for (hh = 0; hh < t; ++hh)
                                    hw_edge(&h, cap, zid(m, t, 0, 2 * w + 1 + a * (2 * i - 1), k, j, z),
                                            zid(m, t, 1, 2 * z + 1 + b * (2 * j - 1), hh, i, w));
    for (i = 0; i < h.n; ++i) h.act[i] = (uint8_t)((mix64(seed ^ (uint64_t)i) % 100) >= (uint64_t)defect_pct);
    return h;
}

static void graph_of(const Hw *h, qising_hardware_graph_t *g, double jlo, double jhi) {
    qising_hardware_graph_init(g);
    g->num_qubits = h->n;
    g->num_edges = h->m;
    g->edges = h->e;
    g->qubit_active = h->act;
    g->j_range[0] = jlo;
    g->j_range[1] = jhi;
    g->topology_family = 3;
}

/* ---- logical models ---------------------------------------------------- */
static qising_bqm_t *make_bqm(qising_context_t *ctx, int n, int m, const int32_t *r, const int32_t *c, const double *j,
                              const double *h) {
    qising_bqm_t *b = NULL;
    if (qising_bqm_create_ising_coo(ctx, n, h, m, r, c, j, 0.0, &b) != QISING_OK) return NULL;
    return b;
}

static qising_bqm_t *clique(qising_context_t *ctx, int n, uint64_t seed, int with_h) {
    int32_t *r = (int32_t *)malloc(sizeof(int32_t) * (size_t)(n * n)), *c = (int32_t *)malloc(sizeof(int32_t) * (size_t)(n * n));
    double *j = (double *)malloc(sizeof(double) * (size_t)(n * n)), *h = (double *)malloc(sizeof(double) * (size_t)n);
    int a, b, m = 0;
    qising_bqm_t *q;
    for (a = 0; a < n; ++a) {
        h[a] = with_h ? ((double)(int)(mix64(seed ^ (uint64_t)(1000 + a)) % 5) - 2.0) * 0.25 : 0.0;
        for (b = a + 1; b < n; ++b) {
            r[m] = a;
            c[m] = b;
            j[m++] = (mix64(seed ^ (uint64_t)(a * 977 + b)) & 1u) ? 1.0 : -1.0;
        }
    }
    q = make_bqm(ctx, n, m, r, c, j, h);
    free(r);
    free(c);
    free(j);
    free(h);
    return q;
}

/* simple 3-regular graph: configuration-model pairing, retried until simple */
static qising_bqm_t *three_regular(qising_context_t *ctx, int n, uint64_t seed) {
    int32_t st[96], r[48], c[48];
    double j[48];
    int tries, i, m;
    for (tries = 0; tries < 10000; ++tries) {
        int ok = 1;
        for (i = 0; i < 3 * n; ++i) st[i] = i / 3;
        for (i = 3 * n - 1; i > 0; --i) {
            int k = (int)(mix64(seed ^ ((uint64_t)tries << 20) ^ (uint64_t)i) % (uint64_t)(i + 1)), t = st[i];
            st[i] = st[k];
            st[k] = t;
        }
        m = 0;
        for (i = 0; i < 3 * n && ok; i += 2) {
            int a = st[i] < st[i + 1] ? st[i] : st[i + 1], b = st[i] < st[i + 1] ? st[i + 1] : st[i], k;
            if (a == b) ok = 0;
            for (k = 0; k < m && ok; ++k)
                if (r[k] == a && c[k] == b) ok = 0;
            r[m] = a;
            c[m] = b;
            j[m++] = 1.0;
        }
        if (ok) return make_bqm(ctx, n, m, r, c, j, NULL);
    }
    return NULL;
}

/* embedding validity against the hardware graph: chains non-empty, on active
 * qubits, disjoint, connected; one physical coupler per logical coupler */
static int check_embedding(const qising_embedding_t *e, const qising_bqm_t *b, const Hw *h, int *maxc, int *used) {
    int32_t n = 0, i, k, q;
    int64_t nc = 0;
    int32_t *owner = (int32_t *)malloc(sizeof(int32_t) * (size_t)h->n), *row, *col;
    int ok = 1;
    qising_bqm_get_info(b, &n, &nc, NULL, NULL, NULL);
    qising_embedding_get_info(e, NULL, used, maxc);
    for (q = 0; q < h->n; ++q) owner[q] = -1;
    for (i = 0; i < n && ok; ++i) {
        int32_t len = 0;
        const int32_t *qs = NULL;
        if (qising_embedding_get_chain(e, i, &len, &qs) != QISING_OK || len < 1) ok = 0;
        for (k = 0; k < len && ok; ++k) {
            if (qs[k] < 0 || qs[k] >= h->n || !h->act[qs[k]] || owner[qs[k]] >= 0) ok = 0;
            else owner[qs[k]] = i;
        }
    }
    /* connectivity: union-find over intra-chain hardware edges */
    if (ok && n > 0 && h->n > 0) {
        int32_t *par = (int32_t *)malloc(sizeof(int32_t) * (size_t)h->n);
        int32_t *roots = (int32_t *)calloc((size_t)n, sizeof(int32_t));
        for (q = 0; q < h->n; ++q) par[q] = q;
        for (k = 0; k < h->m; ++k) {
            int32_t u = h->e[2 * k], v = h->e[2 * k + 1];
            if (owner[u] >= 0 && owner[u] == owner[v]) {
                while (par[u] != u) u = par[u];
                while (par[v] != v) v = par[v];
                if (u != v) par[u] = v;
            }
        }
        for (q = 0; q < h->n; ++q)
            if (owner[q] >= 0) {
                int32_t x = q;
                while (par[x] != x) x = par[x];
                if (roots[owner[q]] == 0) roots[owner[q]] = x + 1;
                else if (roots[owner[q]] != x + 1) ok = 0;
            }
        free(par);
        free(roots);
    }
    row = (int32_t *)malloc(sizeof(int32_t) * (size_t)(nc + 1));
    col = (int32_t *)malloc(sizeof(int32_t) * (size_t)(nc + 1));
    qising_bqm_export_ising(b, NULL, row, col, NULL, NULL);
    for (k = 0; k < nc && ok; ++k) {
        int hit = 0, z;
        for (z = 0; z < h->m && !hit; ++z) {
            int32_t u = owner[h->e[2 * z]], v = owner[h->e[2 * z + 1]];
            hit = (u == row[k] && v == col[k]) || (u == col[k] && v == row[k]);
        }
        if (!hit) ok = 0;
    }
    free(row);
    free(col);
    free(owner);
    return ok;
}

/* ---- mock annealer ----------------------------------------------------- */
typedef struct {
    qising_context_t *ctx2;
    int mode;   /* 0: physical CPU_SA; 1: uniform random spins; 2: scripted */
    int sweeps;
    int32_t rc; /* forced return code (mode 3) */
    int calls;
    pthread_t caller;
    int wrong_thread;
    double hmin, hmax, jmin, jmax;
    const int8_t *script; /* mode 2: n_phys spins, repeated per read */
    /* last physical problem (for exact distribution checks) */
    int32_t n_phys, n_coup;
    double hp[64];
    int32_t uv[256];
    double jp[128];
} Mock;

static int32_t mock_qpu(void *user, int32_t n_phys, const double *h, int32_t nc, const int32_t *uv, const double *j,
                        const qising_hw_schedule_t *sch, int32_t reads, uint64_t seed, int8_t *out) {
    Mock *M = (Mock *)user;
    int32_t q, k, r;
    (void)sch;
    ++M->calls;
    if (!pthread_equal(pthread_self(), M->caller)) M->wrong_thread = 1;
    for (q = 0; q < n_phys; ++q) {
        if (h[q] < M->hmin) M->hmin = h[q];
        if (h[q] > M->hmax) M->hmax = h[q];
    }
    for (k = 0; k < nc; ++k) {
        if (j[k] < M->jmin) M->jmin = j[k];
        if (j[k] > M->jmax) M->jmax = j[k];
    }
    if (n_phys <= 64 && nc <= 128) {
        M->n_phys = n_phys;
        M->n_coup = nc;
        memcpy(M->hp, h, sizeof(double) * (size_t)n_phys);
        memcpy(M->uv, uv, sizeof(int32_t) * 2 * (size_t)nc);
        memcpy(M->jp, j, sizeof(double) * (size_t)nc);
    }
    if (M->mode == 3) return M->rc;
    if (M->mode == 4) { /* invalid spin values */
        memset(out, 0, (size_t)reads * (size_t)n_phys);
        return QISING_OK;
    }
    if (M->mode == 2) {
        for (r = 0; r < reads; ++r) memcpy(out + (size_t)r * (size_t)n_phys, M->script, (size_t)n_phys);
        return QISING_OK;
    }
    if (M->mode == 1) {
        for (k = 0; k < reads * n_phys; ++k) out[k] = (mix64(seed ^ (uint64_t)k) & 1u) ? 1 : -1;
        return QISING_OK;
    }
    {
        int32_t *row = (int32_t *)malloc(sizeof(int32_t) * (size_t)(nc + 1)), *col = (int32_t *)malloc(sizeof(int32_t) * (size_t)(nc + 1));
        qising_bqm_t *pb = NULL;
        qising_sample_options_t o;
        qising_sampleset_t *s = NULL;
        int32_t st;
        for (k = 0; k < nc; ++k) {
            row[k] = uv[2 * k];
            col[k] = uv[2 * k + 1];
        }
        st = qising_bqm_create_ising_coo(M->ctx2, n_phys, h, nc, row, col, j, 0.0, &pb);
        free(row);
        free(col);
        if (st != QISING_OK) return st;
        qising_sample_options_init(&o);
        o.num_reads = reads;
        o.num_sweeps = M->sweeps;
        o.seed = seed;
        o.greedy_polish = 0; /* a raw annealer: no classical polish */
        st = qising_sample_bqm(M->ctx2, pb, &o, &s);
        if (st == QISING_OK) memcpy(out, s->samples, (size_t)reads * (size_t)n_phys);
        qising_sampleset_free(s);
        qising_bqm_destroy(pb);
        return st;
    }
}

static void mock_init(Mock *M, qising_context_t *ctx2, int mode) {
    memset(M, 0, sizeof *M);
    M->ctx2 = ctx2;
    M->mode = mode;
    M->sweeps = 400;
    M->caller = pthread_self();
    M->hmin = M->jmin = INFINITY;
    M->hmax = M->jmax = -INFINITY;
}

static double brute_ground(const qising_bqm_t *b, int n) {
    int8_t s[24];
    double best = INFINITY, e;
    uint32_t x, i;
    for (x = 0; x < (1u << n); ++x) {
        for (i = 0; i < (uint32_t)n; ++i) s[i] = (int8_t)((x >> i) & 1u ? 1 : -1);
        qising_bqm_eval_energy(b, QISING_VARTYPE_SPIN, s, &e);
        if (e < best) best = e;
    }
    return best;
}

/* ---- 1. CMR on Zephyr(3), 2% defects; determinism ---------------------- */
static void test_cmr(void) {
    Hw z = zephyr(3, 4, 2, 0x5eedULL);
    qising_hardware_graph_t g;
    qising_context_t *c1 = NULL, *c2 = NULL;
    const qising_embedding_t *e1 = NULL, *e2 = NULL, *e3 = NULL;
    qising_bqm_t *k12, *r3, *k12b;
    int maxc = 0, used = 0, i, dmax = 0, same = 1, nact = 0;
    uint64_t calls = 0, hits = 0;
    double t0;
    int32_t *deg = (int32_t *)calloc((size_t)z.n, sizeof(int32_t));
    for (i = 0; i < z.m; ++i) {
        ++deg[z.e[2 * i]];
        ++deg[z.e[2 * i + 1]];
    }
    for (i = 0; i < z.n; ++i) {
        if (deg[i] > dmax) dmax = deg[i];
        nact += z.act[i];
    }
    free(deg);
    CHECK(z.n == 336 && dmax == 20, "Zephyr(3): %d qubits (336), max degree %d (20)", z.n, dmax);
    printf("  Zephyr(3,4): %d qubits, %d couplers, %d active (2%% yield defects)\n", z.n, z.m, nact);
    graph_of(&z, &g, -2.0, 1.0);
    qising_context_create(&c1);
    qising_context_create(&c2);
    k12 = clique(c1, 12, 1, 1);
    r3 = three_regular(c1, 24, 7);
    CHECK(k12 && r3, "logical models built");
    t0 = now_sec();
    CHECK(qising_embedding_find_or_cache(c1, k12, &g, &e1) == QISING_OK && e1, "K12 embeds on Zephyr(3) (%s)",
          qising_context_last_error(c1));
    if (e1) {
        CHECK(check_embedding(e1, k12, &z, &maxc, &used), "K12 embedding valid (disjoint, connected, covers couplers)");
        printf("  CMR K12 -> Zephyr(3): %d qubits, max chain %d, %.1f ms\n", used, maxc, 1e3 * (now_sec() - t0));
    }
    t0 = now_sec();
    CHECK(qising_embedding_find_or_cache(c1, r3, &g, &e2) == QISING_OK && e2, "3-regular N=24 embeds (%s)",
          qising_context_last_error(c1));
    if (e2) {
        CHECK(check_embedding(e2, r3, &z, &maxc, &used), "3-regular embedding valid");
        printf("  CMR 3-regular N=24 -> Zephyr(3): %d qubits, max chain %d, %.1f ms\n", used, maxc, 1e3 * (now_sec() - t0));
    }
    /* same topology, other values: O(1) cache hit returning the same object */
    k12b = clique(c1, 12, 99, 0);
    qising_embedding_stats(c1, &calls, &hits);
    CHECK(calls == 2 && hits == 0, "two embeddings computed (%llu, %llu hits)", (unsigned long long)calls, (unsigned long long)hits);
    CHECK(qising_embedding_find_or_cache(c1, k12b, &g, &e3) == QISING_OK && e3 == e1, "same topology, new values -> cache hit");
    qising_embedding_stats(c1, &calls, &hits);
    CHECK(calls == 2 && hits == 1, "cache counters (%llu calls, %llu hits)", (unsigned long long)calls, (unsigned long long)hits);
    /* determinism: a fresh context embeds identically */
    {
        qising_bqm_t *k12c = clique(c2, 12, 1, 1);
        const qising_embedding_t *e4 = NULL;
        CHECK(qising_embedding_find_or_cache(c2, k12c, &g, &e4) == QISING_OK && e4, "fresh context embeds");
        for (i = 0; i < 12 && e4 && e1; ++i) {
            int32_t l1, l2;
            const int32_t *q1, *q2;
            qising_embedding_get_chain(e1, i, &l1, &q1);
            qising_embedding_get_chain(e4, i, &l2, &q2);
            if (l1 != l2 || memcmp(q1, q2, sizeof(int32_t) * (size_t)l1) != 0) same = 0;
        }
        CHECK(same, "CMR deterministic across contexts");
        qising_bqm_destroy(k12c);
    }
    CHECK(qising_embedding_get_chain(e1, 12, NULL, NULL) == QISING_E_ARG && qising_embedding_get_info(NULL, NULL, NULL, NULL) == QISING_E_ARG,
          "accessor argument checks");
    qising_bqm_destroy(k12);
    qising_bqm_destroy(k12b);
    qising_bqm_destroy(r3);
    qising_context_destroy(c1);
    qising_context_destroy(c2);
    hw_free(&z);
}

/* ---- 1b. impossible embeddings fail cleanly ------------------------------ */
static void test_embed_fail(void) {
    qising_context_t *ctx = NULL;
    Hw p;
    qising_hardware_graph_t g;
    const qising_embedding_t *e = NULL;
    qising_bqm_t *k3, *k80;
    int i;
    double t0;
    qising_context_create(&ctx);
    /* path P4: a tree has no K3 minor */
    p.n = 4;
    p.m = 0;
    p.e = (int32_t *)malloc(sizeof(int32_t) * 8);
    p.act = (uint8_t *)malloc(4);
    memset(p.act, 1, 4);
    for (i = 0; i < 3; ++i) hw_edge(&p, 4, i, i + 1);
    graph_of(&p, &g, -1.0, 1.0);
    k3 = clique(ctx, 3, 3, 0);
    CHECK(qising_embedding_find_or_cache(ctx, k3, &g, &e) == QISING_E_EMBED && e == NULL, "K3 on a path -> E_EMBED");
    hw_free(&p);
    /* star with 100 leaves: K80 forces ~79 chains through the centre, so the
       overlap weight 101^k saturates at 1e150; must end in E_EMBED, never NaN */
    p.n = 101;
    p.m = 0;
    p.e = (int32_t *)malloc(sizeof(int32_t) * 200);
    p.act = (uint8_t *)malloc(101);
    memset(p.act, 1, 101);
    for (i = 1; i <= 100; ++i) hw_edge(&p, 100, 0, i);
    graph_of(&p, &g, -1.0, 1.0);
    k80 = clique(ctx, 80, 4, 0);
    t0 = now_sec();
    CHECK(qising_embedding_find_or_cache(ctx, k80, &g, &e) == QISING_E_EMBED && e == NULL,
          "K80 on a 100-leaf star -> E_EMBED with saturated weights (%s)", qising_context_last_error(ctx));
    printf("  K80 on star(100): E_EMBED after %.2f s (weights saturated at 1e150)\n", now_sec() - t0);
    hw_free(&p);
    qising_bqm_destroy(k3);
    qising_bqm_destroy(k80);
    qising_context_destroy(ctx);
}

/* ---- 2. end-to-end mock pipeline on Zephyr(3) [-2, 1] -------------------- */
static void test_pipeline(void) {
    Hw z = zephyr(3, 4, 2, 0x5eedULL);
    qising_hardware_graph_t g;
    qising_context_t *ctx = NULL, *ctx2 = NULL;
    qising_bqm_t *b;
    qising_sample_options_t o;
    qising_sampleset_t *s = NULL;
    Mock M;
    double ground, e;
    int r, exact = 1;
    graph_of(&z, &g, -2.0, 1.0);
    qising_context_create(&ctx);
    qising_context_create(&ctx2);
    mock_init(&M, ctx2, 0);
    CHECK(qising_context_set_physical_qpu_callback(ctx, mock_qpu, &M, &g, NULL) == QISING_OK, "register mock QPU");
    b = clique(ctx, 12, 5, 1);
    ground = brute_ground(b, 12);
    qising_sample_options_init(&o);
    o.backend = QISING_BACKEND_EXT_PHYSICAL_QPU;
    o.num_reads = 32;
    o.seed = 11;
    CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_OK && s, "EXT sample (%s)", qising_context_last_error(ctx));
    if (s) {
        for (r = 0; r < s->num_reads; ++r) {
            qising_bqm_eval_energy(b, QISING_VARTYPE_SPIN, s->samples + (size_t)r * 12, &e);
            if (e != s->energies[r]) exact = 0;
        }
        CHECK(exact, "reported energies are the exact logical energies (bitwise)");
        CHECK(fabs(s->min_energy - ground) <= 1e-12, "mock pipeline reaches the exact ground %.4f (got %.4f)", ground, s->min_energy);
        CHECK((s->flags & QISING_FLAG_EMBEDDED) && (s->flags & QISING_FLAG_AUTOSCALED), "flags EMBEDDED | AUTOSCALED (0x%x)", s->flags);
        CHECK(s->backend == QISING_BACKEND_EXT_PHYSICAL_QPU && s->chain_break_fraction >= 0.0 && s->chain_break_fraction <= 1.0,
              "backend and chain_break_fraction %.3f", s->chain_break_fraction);
        printf("  EXT mock SA K12 on Zephyr(3) [-2,1]: min E %.4f (exact %.4f), chain breaks %.4f, J in [%.4f, %.4f], h in [%.4f, %.4f]\n",
               s->min_energy, ground, s->chain_break_fraction, M.jmin, M.jmax, M.hmin, M.hmax);
    }
    CHECK(M.jmin >= -2.0 - 1e-15 && M.jmax <= 1.0 + 1e-15 && M.hmin >= -4.0 && M.hmax <= 4.0, "physical coefficients inside [-2,1] / [-4,4]");
    CHECK(fabs(M.jmin + 2.0) <= 1e-12 || fabs(M.jmax - 1.0) <= 1e-12 || fabs(fabs(M.hmin) - 4.0) <= 1e-12 || fabs(M.hmax - 4.0) <= 1e-12,
          "autoscale uses the asymmetric range fully (J [%.6f, %.6f])", M.jmin, M.jmax);
    CHECK(!M.wrong_thread && M.calls == 1, "callback once, on the caller thread");
    qising_sampleset_free(s);
    s = NULL;
    /* forced chain breaks: uniform random physical spins */
    M.mode = 1;
    CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_OK && s, "EXT random-spin mock");
    if (s) {
        exact = 1;
        for (r = 0; r < s->num_reads; ++r) {
            qising_bqm_eval_energy(b, QISING_VARTYPE_SPIN, s->samples + (size_t)r * 12, &e);
            if (e != s->energies[r]) exact = 0;
        }
        CHECK(s->chain_break_fraction > 0.2 && exact, "forced breaks: chain_break_fraction %.3f > 0.2, energies exact",
              s->chain_break_fraction);
    }
    qising_sampleset_free(s);
    s = NULL;
    /* binary model: samples in {0,1}, energies on the QUBO */
    {
        qising_bqm_t *qb = NULL;
        double ql[3] = {1.0, -2.0, 0.5}, qq[3] = {-1.5, 2.0, 1.0};
        int32_t rr[3] = {0, 0, 1}, cc[3] = {1, 2, 2};
        M.mode = 0;
        qising_bqm_create_qubo_coo(ctx, 3, ql, 3, rr, cc, qq, 0.25, &qb);
        CHECK(qising_sample_bqm(ctx, qb, &o, &s) == QISING_OK && s && s->vartype == QISING_VARTYPE_BINARY &&
                  (s->samples[0] == 0 || s->samples[0] == 1),
              "QUBO through EXT keeps the binary domain");
        if (s) {
            qising_bqm_eval_energy(qb, QISING_VARTYPE_BINARY, s->samples, &e);
            CHECK(e == s->energies[0], "QUBO energy exact");
        }
        qising_sampleset_free(s);
        s = NULL;
        qising_bqm_destroy(qb);
    }
    /* errors from the callback propagate; QISING_OK never leaks */
    M.mode = 3;
    M.rc = QISING_E_BACKEND;
    CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_E_BACKEND && !s, "callback E_BACKEND propagates");
    M.rc = 7;
    CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_E_BACKEND && !s, "positive callback status -> E_BACKEND");
    M.mode = 4;
    CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_E_BACKEND && !s, "non +-1 physical spins -> E_BACKEND");
    /* HUBO: OPTIMIZE only */
    o.mode = QISING_MODE_SAMPLE_DIST;
    {
        qising_hubo_t *hb = NULL;
        int64_t tp[2] = {0, 3};
        int32_t tv[3] = {0, 1, 2};
        double cf[1] = {1.0};
        qising_hubo_create(ctx, 3, QISING_VARTYPE_SPIN, 1, tp, tv, cf, 0.0, &hb);
        CHECK(qising_sample_hubo(ctx, hb, &o, &s) == QISING_E_UNSUPPORTED, "EXT HUBO SAMPLE_DIST -> E_UNSUPPORTED");
        qising_hubo_destroy(hb);
    }
    qising_context_set_physical_qpu_callback(ctx, NULL, NULL, NULL, NULL);
    o.mode = QISING_MODE_OPTIMIZE;
    CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_E_UNSUPPORTED, "no callback -> E_UNSUPPORTED");
    qising_bqm_destroy(b);
    qising_context_destroy(ctx);
    qising_context_destroy(ctx2);
    hw_free(&z);
}

/* ---- 2b. exact chain strength, distribution and tie rule: K3 on C4 ------- */
static void test_k3_on_c4(void) {
    qising_context_t *ctx = NULL, *ctx2 = NULL;
    Hw c;
    qising_hardware_graph_t g;
    const qising_embedding_t *e = NULL;
    qising_sample_options_t o;
    qising_sampleset_t *s = NULL;
    Mock M;
    int32_t r3[3] = {0, 0, 1}, c3[3] = {1, 2, 2};
    double j3[3] = {0.5, -0.25, 0.75}, h3[3] = {0.1, -0.2, 0.3};
    qising_bqm_t *b;
    int v2 = -1, i, k, ok = 1;
    int8_t script[4];
    qising_context_create(&ctx);
    qising_context_create(&ctx2);
    c.n = 4;
    c.m = 0;
    c.e = (int32_t *)malloc(sizeof(int32_t) * 8);
    c.act = (uint8_t *)malloc(4);
    memset(c.act, 1, 4);
    for (i = 0; i < 4; ++i) hw_edge(&c, 4, i, (i + 1) % 4);
    graph_of(&c, &g, -2.0, 1.0); /* Zephyr-like asymmetric range */
    mock_init(&M, ctx2, 2);
    M.script = script;
    qising_context_set_physical_qpu_callback(ctx, mock_qpu, &M, &g, NULL);
    b = make_bqm(ctx, 3, 3, r3, c3, j3, h3);
    CHECK(qising_embedding_find_or_cache(ctx, b, NULL, &e) == QISING_OK && e && check_embedding(e, b, &c, &i, &k),
          "K3 on C4 (registered graph)");
    for (i = 0; i < 3 && e; ++i) {
        int32_t len;
        qising_embedding_get_chain(e, i, &len, NULL);
        if (len == 2) v2 = i;
    }
    CHECK(v2 >= 0, "one chain of length 2");
    if (v2 < 0) goto done;
    qising_sample_options_init(&o);
    o.backend = QISING_BACKEND_EXT_PHYSICAL_QPU;
    o.num_reads = 1;
    o.auto_scale = 0;
    o.greedy_polish = 0;
    o.chain_kappa = 1.25;
    for (k = 0; k < 4; ++k) script[k] = 1;
    CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_OK && s && !(s->flags & QISING_FLAG_AUTOSCALED), "auto_scale = 0 in range");
    qising_sampleset_free(s);
    s = NULL;
    {
        /* chain strength of v2: max(kappa sqrt(sum_j J_vj^2), 0.5 |h_v|) */
        double sq = 0.0, want, hs = 0.0, jsum[3] = {0, 0, 0};
        int32_t own[4];
        const int32_t *qs;
        int32_t len, a;
        for (k = 0; k < 3; ++k)
            if (r3[k] == v2 || c3[k] == v2) sq += j3[k] * j3[k];
        want = fmax(1.25 * sqrt(sq), 0.5 * fabs(h3[v2]));
        for (a = 0; a < 3; ++a) {
            qising_embedding_get_chain(e, a, &len, &qs);
            for (k = 0; k < len; ++k) own[qs[k]] = a;
        }
        for (k = 0; k < M.n_coup; ++k) {
            int32_t u = own[M.uv[2 * k]], v = own[M.uv[2 * k + 1]];
            if (u == v) ok = ok && u == v2 && M.jp[k] == -want;
            else {
                int32_t lo = u < v ? u : v, hi = u < v ? v : u, t;
                for (t = 0; t < 3; ++t)
                    if (r3[t] == lo && c3[t] == hi) jsum[t] += M.jp[k];
            }
        }
        for (k = 0; k < 4; ++k)
            if (own[k] == v2) hs += M.hp[k];
        CHECK(ok, "intra-chain coupler = -max(kappa sqrt(sum J^2), 0.5|h|) = %.6f", -want);
        CHECK(jsum[0] == j3[0] && jsum[1] == j3[1] && jsum[2] == j3[2], "inter-chain couplers sum to J_ij exactly");
        CHECK(hs == h3[v2], "chain biases sum to h_i exactly");
    }
    /* tie rule: v2's chain split 50/50, others fixed; s_v2 = -sgn(field) */
    {
        const int32_t *qs;
        int32_t len, a, o1, o2;
        double f;
        int8_t want_s;
        qising_embedding_get_chain(e, v2, &len, &qs);
        o1 = (v2 + 1) % 3;
        o2 = (v2 + 2) % 3;
        for (k = 0; k < 4; ++k) script[k] = 1;
        script[qs[0]] = 1;
        script[qs[1]] = -1;
        for (a = 0; a < 2; ++a) {
            int32_t other = a ? o2 : o1, ln;
            const int32_t *oq;
            qising_embedding_get_chain(e, other, &ln, &oq);
            script[oq[0]] = (int8_t)(a ? 1 : -1);
        }
        f = h3[v2];
        for (k = 0; k < 3; ++k) {
            if (r3[k] == v2) f += j3[k] * (c3[k] == o1 ? -1.0 : 1.0);
            if (c3[k] == v2) f += j3[k] * (r3[k] == o1 ? -1.0 : 1.0);
        }
        want_s = (int8_t)(f > 0.0 ? -1 : 1);
        CHECK(qising_sample_bqm(ctx, b, &o, &s) == QISING_OK && s && s->samples[v2] == want_s && s->chain_break_fraction > 0.0,
              "50/50 chain resolved by the logical energy (field %.3f -> %d)", f, (int)want_s);
        qising_sampleset_free(s);
        s = NULL;
    }
    /* exact 0.0 field: keyed RNG, deterministic per seed, both outcomes occur */
    {
        double hz[3] = {0.0, 0.0, 0.0}, jz[3] = {0.0, 0.0, 0.0};
        qising_bqm_t *bz = make_bqm(ctx, 3, 3, r3, c3, jz, hz);
        const int32_t *qs;
        int32_t len, seen[2] = {0, 0}, det = 1;
        uint64_t sd;
        qising_embedding_get_chain(e, v2, &len, &qs);
        for (k = 0; k < 4; ++k) script[k] = 1;
        script[qs[1]] = -1;
        for (sd = 0; sd < 64; ++sd) {
            int8_t x1, x2;
            o.seed = sd;
            qising_sample_bqm(ctx, bz, &o, &s);
            x1 = s ? s->samples[v2] : 0;
            qising_sampleset_free(s);
            qising_sample_bqm(ctx, bz, &o, &s);
            x2 = s ? s->samples[v2] : 0;
            qising_sampleset_free(s);
            s = NULL;
            if (x1 != x2) det = 0;
            if (x1 == 1) seen[1] = 1;
            if (x1 == -1) seen[0] = 1;
        }
        CHECK(det && seen[0] && seen[1], "exact-zero field tie: keyed RNG, deterministic, both outcomes");
        /* chain strength floor 1.0 when J and h vanish */
        ok = 1;
        for (k = 0; k < M.n_coup; ++k) {
            int32_t a, ln, u = -1, v = -1, t;
            const int32_t *qq;
            for (a = 0; a < 3; ++a) {
                qising_embedding_get_chain(e, a, &ln, &qq);
                for (t = 0; t < ln; ++t) {
                    if (qq[t] == M.uv[2 * k]) u = a;
                    if (qq[t] == M.uv[2 * k + 1]) v = a;
                }
            }
            if (u == v && M.jp[k] != -1.0) ok = 0;
            if (u != v) ok = 0; /* zero logical couplers are not emitted */
        }
        CHECK(ok && M.n_coup >= 1, "zero model: chain coupler floor -1.0, zero couplers omitted");
        qising_bqm_destroy(bz);
    }
    /* auto_scale = 0 with an out-of-range coupler -> E_ARG */
    {
        double jb[3] = {3.0, 0.0, 0.0}; /* J = 3 > j_range[1] = 1 */
        qising_bqm_t *bb = make_bqm(ctx, 3, 3, r3, c3, jb, NULL);
        CHECK(qising_sample_bqm(ctx, bb, &o, &s) == QISING_E_ARG && !s, "auto_scale = 0, |J| > range -> E_ARG");
        o.auto_scale = 1;
        CHECK(qising_sample_bqm(ctx, bb, &o, &s) == QISING_OK && s && (s->flags & QISING_FLAG_AUTOSCALED), "auto_scale = 1 rescales");
        qising_sampleset_free(s);
        s = NULL;
        qising_bqm_destroy(bb);
    }
done:
    qising_bqm_destroy(b);
    qising_context_destroy(ctx);
    qising_context_destroy(ctx2);
    hw_free(&c);
}

/* ---- 1c. cache across a 15-step Ax=b solve and a 20-step LNS ------------- */
static void test_cache_solvers(void) {
    Hw z = zephyr(3, 4, 2, 0x5eedULL);
    qising_hardware_graph_t g;
    qising_context_t *ctx = NULL, *ctx2 = NULL;
    Mock M;
    uint64_t calls = 0, hits = 0;
    graph_of(&z, &g, -2.0, 1.0);
    qising_context_create(&ctx2);
    /* Ax=b: 3x3 SPD, B = 4 -> 12 encoded spins */
    {
        int64_t rp[5] = {0, 2, 5, 8, 10};
        int32_t ci[10] = {0, 1, 0, 1, 2, 1, 2, 3, 2, 3};
        double v[10] = {2, -1, -1, 2, -1, -1, 2, -1, -1, 2}, bb[4] = {0.3, -0.7, 1.1, 0.1}, x[4] = {0, 0, 0, 0};
        qising_linsolve_options_t lo;
        qising_linsolve_stats_t st;
        qising_linsolver_t *s = NULL;
        int rc;
        qising_context_create(&ctx);
        mock_init(&M, ctx2, 0);
        M.sweeps = 200;
        qising_context_set_physical_qpu_callback(ctx, mock_qpu, &M, &g, NULL);
        qising_linsolve_options_init(&lo);
        lo.matrix_type = QISING_MATRIX_SPD;
        lo.bits_per_var = 3;
        lo.max_outer_iters = 15;
        lo.rel_tol = 0.0; /* run the whole budget */
        lo.inner_sample_opts.backend = QISING_BACKEND_EXT_PHYSICAL_QPU;
        lo.inner_sample_opts.num_reads = 8;
        qising_linsolve_stats_init(&st);
        rc = qising_linsolver_create(ctx, &lo, &s);
        rc = rc ? rc : qising_linsolver_analyze_csr(s, 4, 4, rp, ci);
        rc = rc ? rc : qising_linsolver_solve_csr(s, v, bb, x, 0, &st);
        qising_embedding_stats(ctx, &calls, &hits);
        CHECK(rc == QISING_OK && st.outer_iters == 15 && calls == 1 && hits == (uint64_t)M.calls && M.calls == 15,
              "Ax=b over EXT: 15 outer steps, embed_calls %llu (1), cache hits %llu == QPU calls %d (%s)",
              (unsigned long long)calls, (unsigned long long)hits, M.calls, qising_context_last_error(ctx));
        CHECK(st.flags & QISING_FLAG_EMBEDDED, "linsolve stats carry EMBEDDED");
        printf("  Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: %d steps, rel %.2e, embed_calls %llu, hits %llu\n", st.outer_iters,
               st.rel_residual, (unsigned long long)calls, (unsigned long long)hits);
        qising_linsolver_destroy(s);
        qising_context_destroy(ctx);
    }
    /* LNS: N = 40 sparse spin glass, k = 10, 20 rounds */
    {
        enum { N = 40, MM = 80 };
        int32_t r[MM], c[MM], i, m = 0;
        double jv[MM], e;
        qising_bqm_t *b = NULL;
        qising_sample_options_t so;
        qising_sampleset_t *out = NULL;
        int rc;
        qising_context_create(&ctx);
        mock_init(&M, ctx2, 0);
        M.sweeps = 200;
        qising_context_set_physical_qpu_callback(ctx, mock_qpu, &M, &g, NULL);
        for (i = 0; i < N; ++i) {
            r[m] = i;
            c[m] = (i + 1) % N;
            jv[m++] = (mix64((uint64_t)i) & 1u) ? 1.0 : -1.0;
            r[m] = i;
            c[m] = (i + 7) % N;
            jv[m++] = (mix64((uint64_t)i + 99) & 1u) ? 1.0 : -1.0;
        }
        qising_bqm_create_ising_coo(ctx, N, NULL, m, r, c, jv, 0.0, &b);
        qising_sample_options_init(&so);
        so.backend = QISING_BACKEND_EXT_PHYSICAL_QPU;
        so.num_reads = 8;
        so.seed = 3;
        rc = qising_solve_bqm_lns(ctx, b, 10, 20, &so, &out);
        qising_embedding_stats(ctx, &calls, &hits);
        CHECK(rc == QISING_OK && out && calls == 1 && M.calls == 20 && hits == 19,
              "LNS k=10 x 20 rounds over EXT: embed_calls %llu (1), hits %llu (19), QPU calls %d (%s)", (unsigned long long)calls,
              (unsigned long long)hits, M.calls, qising_context_last_error(ctx));
        if (out) {
            qising_bqm_eval_energy(b, QISING_VARTYPE_SPIN, out->samples, &e);
            CHECK(e == out->energies[0] && (out->flags & QISING_FLAG_EMBEDDED), "LNS energy exact, EMBEDDED stamped");
            printf("  LNS N=40 k=10 x20 over mock QPU (K10 padded): E %.1f, embed_calls %llu, hits %llu\n", out->energies[0],
                   (unsigned long long)calls, (unsigned long long)hits);
        }
        qising_sampleset_free(out);
        qising_bqm_destroy(b);
        qising_context_destroy(ctx);
    }
    qising_context_destroy(ctx2);
    hw_free(&z);
}

/* ---- Carbon r024d AUDIT #1 regressions (RA-2, RA-5a..c) ------------------------------- */
typedef struct {
    qising_context_t *ctx, *ctx2;
    Hw c;
    qising_hardware_graph_t g;
    qising_bqm_t *b;
    Mock M;
    int8_t script[4];
} K3c4;

static void k3c4_open(K3c4 *T, const double *j3, const double *h3, double hlo, double hhi, double jlo, double jhi, int mode) {
    int32_t r3[3] = {0, 0, 1}, c3[3] = {1, 2, 2}, i;
    memset(T, 0, sizeof *T);
    qising_context_create(&T->ctx);
    qising_context_create(&T->ctx2);
    T->c.n = 4;
    T->c.e = (int32_t *)malloc(sizeof(int32_t) * 8);
    T->c.act = (uint8_t *)malloc(4);
    memset(T->c.act, 1, 4);
    for (i = 0; i < 4; ++i) hw_edge(&T->c, 4, i, (i + 1) % 4);
    graph_of(&T->c, &T->g, jlo, jhi);
    T->g.h_range[0] = hlo;
    T->g.h_range[1] = hhi;
    mock_init(&T->M, T->ctx2, mode);
    T->M.script = T->script;
    for (i = 0; i < 4; ++i) T->script[i] = 1;
    qising_context_set_physical_qpu_callback(T->ctx, mock_qpu, &T->M, &T->g, NULL);
    T->b = make_bqm(T->ctx, 3, 3, r3, c3, j3, h3);
}

static void k3c4_close(K3c4 *T) {
    qising_bqm_destroy(T->b);
    qising_context_destroy(T->ctx);
    qising_context_destroy(T->ctx2);
    hw_free(&T->c);
}

static int32_t k3c4_sample(K3c4 *T, int auto_scale, qising_sampleset_t **s) {
    qising_sample_options_t o;
    qising_sample_options_init(&o);
    o.backend = QISING_BACKEND_EXT_PHYSICAL_QPU;
    o.num_reads = 8;
    o.auto_scale = auto_scale;
    o.greedy_polish = 0;
    o.seed = 3;
    return qising_sample_bqm(T->ctx, T->b, &o, s);
}

static void test_audit1_embed(void) {
    K3c4 T;
    qising_sampleset_t *s = NULL;
    int32_t rc;
    {   /* RA-5a: find_or_cache validates a caller graph exactly like the callback registration */
        double j3[3] = {1, 1, 1};
        qising_hardware_graph_t g2;
        const qising_embedding_t *e = NULL;
        k3c4_open(&T, j3, NULL, -2, 2, -1, 1, 0);
        g2 = T.g;
        g2.reserved = 99;
        CHECK(qising_embedding_find_or_cache(T.ctx, T.b, &g2, &e) == QISING_E_ARG, "RA-5a: find_or_cache rejects reserved != 0");
        g2 = T.g;
        g2.j_range[0] = 0.0;
        CHECK(qising_embedding_find_or_cache(T.ctx, T.b, &g2, &e) == QISING_E_ARG, "RA-5a: find_or_cache rejects j_range [0, 1]");
        k3c4_close(&T);
    }
    {   /* RA-2a: |J| = 1e200 autoscales without overflowing the chain-strength norm; exact logical ground */
        double j3[3] = {0.5e200, -0.25e200, 0.75e200}, h3[3] = {0.1e200, -0.2e200, 0.3e200};
        k3c4_open(&T, j3, h3, -4, 4, -2, 1, 0);
        rc = k3c4_sample(&T, 1, &s);
        CHECK(rc == QISING_OK && s && s->min_energy == brute_ground(T.b, 3) && T.M.jmax <= 1.0 && T.M.jmin >= -2.0 &&
                  T.M.hmax <= 4.0 && T.M.hmin >= -4.0,
              "RA-2a: |J| = 1e200 autoscales into [-2, 1] and reaches the exact ground (rc %d, E %.6e)", rc, s ? s->min_energy : NAN);
        qising_sampleset_free(s);
        s = NULL;
        k3c4_close(&T);
    }
    {   /* RA-2a: |J| = 1e-200, h = 0, auto_scale = 0 in [-0.5, 0.5]: no underflowed norm, no bogus 1.0 floor */
        double j3[3] = {0.5e-200, -0.25e-200, 0.75e-200};
        k3c4_open(&T, j3, NULL, -0.5, 0.5, -0.5, 0.5, 0);
        rc = k3c4_sample(&T, 0, &s);
        CHECK(rc == QISING_OK && s && !(s->flags & QISING_FLAG_AUTOSCALED) && T.M.jmin < 0.0 && T.M.jmin > -1e-199,
              "RA-2a: |J| = 1e-200 with auto_scale = 0 keeps a chain strength of its own scale (rc %d, min J %.3e)", rc, T.M.jmin);
        qising_sampleset_free(s);
        s = NULL;
        k3c4_close(&T);
    }
    {   /* RA-2b: coefficients near 1e-308 autoscale up to a range edge (s was +Inf, a silent no-op) */
        double j3[3] = {0.5e-308, -0.25e-308, 0.75e-308}, h3[3] = {1e-308, 0.0, 0.0};
        k3c4_open(&T, j3, h3, -4, 4, -2, 1, 0);
        rc = k3c4_sample(&T, 1, &s);
        CHECK(rc == QISING_OK && s && (s->flags & QISING_FLAG_AUTOSCALED) &&
                  (T.M.hmax == 4.0 || T.M.hmin == -4.0 || T.M.jmax == 1.0 || T.M.jmin == -2.0),
              "RA-2b: 1e-308-scale model autoscales onto a range edge (rc %d, h [%.3g, %.3g], J [%.3g, %.3g])", rc, T.M.hmin, T.M.hmax,
              T.M.jmin, T.M.jmax);
        qising_sampleset_free(s);
        s = NULL;
        k3c4_close(&T);
    }
    {   /* RA-2c: J = 49 into [-1.8, 0.9]: 49 (0.9 / 49) rounds past 0.9; clamped into the range */
        double j3[3] = {49.0, -3.0, 7.0};
        k3c4_open(&T, j3, NULL, -4, 4, -1.8, 0.9, 0);
        rc = k3c4_sample(&T, 1, &s);
        CHECK(rc == QISING_OK && s && T.M.jmax <= 0.9 && T.M.jmin >= -1.8 && (T.M.jmax == 0.9 || T.M.jmin == -1.8),
              "RA-2c: autoscaled couplers stay inside [-1.8, 0.9] with an edge attained (J [%.17g, %.17g])", T.M.jmin, T.M.jmax);
        qising_sampleset_free(s);
        s = NULL;
        k3c4_close(&T);
    }
    {   /* RA-2d: 50/50 tie on a 1e308-scale model: the local field cancels instead of overflowing */
        double j3[3] = {0.5e308, -0.25e308, 0.75e308};
        int32_t r3[3] = {0, 0, 1}, c3[3] = {1, 2, 2};
        const qising_embedding_t *e = NULL;
        int32_t v2 = -1, i, len, k;
        const int32_t *qs;
        k3c4_open(&T, j3, NULL, -4, 4, -2, 1, 2);
        if (qising_embedding_find_or_cache(T.ctx, T.b, NULL, &e) == QISING_OK)
            for (i = 0; i < 3; ++i) {
                qising_embedding_get_chain(e, i, &len, NULL);
                if (len == 2) v2 = i;
            }
        if (v2 >= 0) {
            double f = 0.0;
            qising_embedding_get_chain(e, v2, &len, &qs);
            T.script[qs[0]] = 1, T.script[qs[1]] = -1; /* v2 split 50/50, every other qubit +1 */
            for (k = 0; k < 3; ++k)
                if (r3[k] == v2 || c3[k] == v2) f += ldexp(j3[k], -1000); /* neighbours at +1 */
            rc = k3c4_sample(&T, 1, &s);
            CHECK(rc == QISING_OK && s && s->samples[v2] == (f > 0.0 ? -1 : 1),
                  "RA-2d: 1e308 tie resolved by the sign of the cancelling field (rc %d, s_v2 %d)", rc, s ? s->samples[v2] : 0);
            qising_sampleset_free(s);
            s = NULL;
        } else {
            CHECK(0, "RA-2d: K3 on C4 has a chain of length 2");
        }
        k3c4_close(&T);
    }
    {   /* RA-5b: presolve that fixes everything still needs a registered QPU; RA-5c: LNS validates up front */
        int32_t r[3] = {0, 1, 2}, c[3] = {1, 2, 3};
        double j[3] = {-1, -1, -1}, h[4] = {-0.5, 0, 0, 0};
        qising_context_t *ctx = NULL;
        qising_bqm_t *b;
        qising_sample_options_t o;
        qising_context_create(&ctx);
        b = make_bqm(ctx, 4, 3, r, c, j, h);
        qising_sample_options_init(&o);
        o.backend = QISING_BACKEND_EXT_PHYSICAL_QPU;
        o.use_presolve = 1;
        rc = qising_sample_bqm(ctx, b, &o, &s);
        CHECK(rc == QISING_E_UNSUPPORTED && !s, "RA-5b: presolve-emptied EXT_PHYSICAL_QPU without a callback -> E_UNSUPPORTED (rc %d)", rc);
        qising_sampleset_free(s);
        s = NULL;
        qising_sample_options_init(&o);
        o.backend = 999;
        rc = qising_solve_bqm_lns(ctx, b, 2, 0, &o, &s);
        CHECK(rc == QISING_E_ARG && !s, "RA-5c: LNS with max_lns_iters = 0 rejects backend 999 (rc %d)", rc);
        qising_sampleset_free(s);
        qising_bqm_destroy(b);
        qising_context_destroy(ctx);
    }
}

/* Carbon r024d RE-AUDIT #1 RA1-2: the autoscale factor is an exact (mantissa, exponent) pair, so a range as
 * wide as 1e308 cannot overflow it, and an overall factor of exactly 1 leaves the biases untouched + unflagged */
static double g_ra12[2];
static int32_t ra12_cb(void *user, int32_t n_phys, const double *h_phys, int32_t nc, const int32_t *uv,
                       const double *jp, const qising_hw_schedule_t *sch, int32_t reads, uint64_t seed, int8_t *out) {
    int32_t k;
    (void)user; (void)nc; (void)uv; (void)jp; (void)sch; (void)seed;
    if (n_phys >= 2) g_ra12[0] = h_phys[0], g_ra12[1] = h_phys[1];
    for (k = 0; k < reads * n_phys; ++k) out[k] = -1;
    return QISING_OK;
}

static int32_t ra12_run(double h0, double h1, double lo, double hi, int auto_scale, uint32_t *flags) {
    qising_context_t *ctx = NULL;
    qising_hardware_graph_t g;
    qising_bqm_t *b = NULL;
    qising_sample_options_t o;
    qising_sampleset_t *ss = NULL;
    double h[2];
    int32_t rc;
    h[0] = h0, h[1] = h1;
    g_ra12[0] = g_ra12[1] = 0.0;
    qising_context_create(&ctx);
    qising_hardware_graph_init(&g);
    g.num_qubits = 2;
    g.h_range[0] = lo;
    g.h_range[1] = hi;
    qising_context_set_physical_qpu_callback(ctx, ra12_cb, NULL, &g, NULL);
    qising_bqm_create_ising_coo(ctx, 2, h, 0, NULL, NULL, NULL, 0.0, &b);
    qising_sample_options_init(&o);
    o.backend = QISING_BACKEND_EXT_PHYSICAL_QPU;
    o.num_reads = 1;
    o.auto_scale = auto_scale;
    o.greedy_polish = 0;
    rc = qising_sample_bqm(ctx, b, &o, &ss);
    *flags = ss ? ss->flags : 0u;
    qising_sampleset_free(ss);
    qising_bqm_destroy(b);
    qising_context_destroy(ctx);
    return rc;
}

static void test_reaudit1_embed(void) {
    uint32_t f = 0;
    int32_t rc = ra12_run(64.0, -16.0, -1e308, 1e308, 1, &f);
    CHECK(rc == QISING_OK && (f & QISING_FLAG_AUTOSCALED) && fabs(g_ra12[0] - 1e308) <= 1e295 &&
              fabs(g_ra12[1] + 0.25e308) <= 1e295,
          "RA1-2: h_range = +-1e308 scales (64, -16) to (%.6g, %.6g), AUTOSCALED (rc %d flags 0x%x)", g_ra12[0], g_ra12[1], rc, f);
    rc = ra12_run(64.0, -16.0, -64.0, 64.0, 1, &f);
    CHECK(rc == QISING_OK && !(f & QISING_FLAG_AUTOSCALED) && g_ra12[0] == 64.0 && g_ra12[1] == -16.0,
          "RA1-2: overall factor exactly 1 -> biases untouched (%.17g, %.17g), not flagged (flags 0x%x)", g_ra12[0], g_ra12[1], f);
    rc = ra12_run(3.0, -5.0, -2.0, 1e300, 1, &f);
    CHECK(rc == QISING_OK && (f & QISING_FLAG_AUTOSCALED) && g_ra12[1] >= -2.0 && fabs(g_ra12[1] + 2.0) <= 1e-15 &&
              fabs(g_ra12[0] - 1.2) <= 1e-15,
          "RA1-2: asymmetric range binds on the negative side: (%.17g, %.17g)", g_ra12[0], g_ra12[1]);
    rc = ra12_run(64.0, -16.0, -1e308, 1e308, 0, &f);
    CHECK(rc == QISING_OK && g_ra12[0] == 64.0 && g_ra12[1] == -16.0 && !(f & QISING_FLAG_AUTOSCALED),
          "RA1-2: auto_scale = 0 in a wide range passes the caller biases exactly (%.17g, %.17g)", g_ra12[0], g_ra12[1]);
    rc = ra12_run(4.0, -1.0, -2.0, 2.0, 0, &f);
    CHECK(rc == QISING_E_ARG, "RA1-2: auto_scale = 0 out of range -> E_ARG (rc %d)", rc);
}

int main(void) {
    printf("qising ABI %d\n", qising_abi_version());
    test_cmr();
    test_embed_fail();
    test_pipeline();
    test_k3_on_c4();
    test_cache_solvers();
    test_audit1_embed();
    test_reaudit1_embed();
    printf("test_ising_embed: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
