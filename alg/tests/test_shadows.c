/* alg/tests/test_shadows.c - r022a kill gate for hyq/shadows.h.

   Shots come from the reference statevector backend through the collector (hyq_run); truth is computed here from
   the backend's HYQ_EXACT_STATE oracle: Pauli expectations by direct Pauli action, reduced density matrices by an
   explicit partial trace, overlaps by inner products. Statistical gates use the estimator's own var_mean
   (|est - exact| < 5 sd) at fixed seeds; algebraic gates (dense reconstruction vs explicit Kronecker sums,
   projection) are exact to 1e-13. A mock backend drives the collector's Trap #20 / #31 reply checks. */
#include "hyq/core.h"
#include "hyq/shadows.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static long g_checks = 0;
static int g_fail = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define PI 3.14159265358979323846

static uint64_t g_rng = 0x5EEDA022ULL;
static uint64_t rnd(void) { uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static double srand_(double a) { return a * (2.0 * urand() - 1.0); }
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

static hyq_backend *g_be;
static uint64_t g_req = 1;

static hyq_op mk(int32_t g, int32_t q0, int32_t q1) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) o.a[a].param = -1;
    return o;
}
typedef struct { hyq_op ops[256]; hyq_circuit c; } circ_t;
static void cinit(circ_t *k, int32_t n, uint64_t id) { memset(k, 0, sizeof(*k)); k->c.id = id; k->c.nqubits = n; k->c.ops = k->ops; }
static void cput(circ_t *k, hyq_op o) { k->ops[k->c.nops++] = o; }
static void bell(circ_t *k, int32_t a, int32_t b) { cput(k, mk(HYQ_H, a, -1)); cput(k, mk(HYQ_CX, a, b)); }
static void rand_prep(circ_t *k, int32_t n, int layers, uint64_t id) {
    int l; int32_t q;
    cinit(k, n, id);
    for (l = 0; l < layers; ++l) {
        for (q = 0; q < n; ++q) { hyq_op o = mk(HYQ_U3, q, -1); o.a[0].shift = srand_(PI); o.a[1].shift = srand_(PI); o.a[2].shift = srand_(PI); cput(k, o); }
        for (q = 0; q + 1 < n; ++q) cput(k, mk(HYQ_CX, q, q + 1));
    }
}

#define DMAX 1024
static double g_re[DMAX], g_im[DMAX];

static void state_of(const hyq_circuit *c, double *re, double *im) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL;
    size_t i, dim = (size_t)1 << c->nqubits;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    rq.id = g_req++; rq.nitems = 1; rq.items = &it;
    if (g_be->run(g_be->self, &rq, &rp) < 0 || rp->results[0].status < 0) { printf("oracle failed\n"); exit(2); }
    for (i = 0; i < dim; ++i) { re[i] = rp->results[0].state[2 * i]; im[i] = rp->results[0].state[2 * i + 1]; }
}
/* Re <psi|P|psi> */
static double exact_pauli(const double *re, const double *im, int32_t n, uint64_t x, uint64_t z) {
    size_t i, dim = (size_t)1 << n;
    const int ny = popc(x & z) & 3;
    double acc = 0.0;
    for (i = 0; i < dim; ++i) {
        double r = re[i], m = im[i], t; int k;
        const size_t j = i ^ (size_t)x;
        if (popc((uint64_t)i & z) & 1) { r = -r; m = -m; }
        for (k = 0; k < ny; ++k) { t = r; r = -m; m = t; }
        acc += re[j] * r + im[j] * m;
    }
    return acc;
}
/* rho_A (qubit qs[k] <-> bit k), 2 d d doubles */
static void partial_trace(const double *re, const double *im, int32_t n, const int32_t *qs, int k, double *rho) {
    const size_t dim = (size_t)1 << n, d = (size_t)1 << k;
    size_t idx, j;
    uint64_t qm = 0; int a;
    for (a = 0; a < k; ++a) qm |= 1ULL << qs[a];
    memset(rho, 0, 2 * d * d * sizeof(double));
    for (idx = 0; idx < dim; ++idx) {
        size_t i = 0;
        const size_t rest = idx & ~(size_t)qm;
        for (a = 0; a < k; ++a) i |= ((idx >> qs[a]) & 1u) << a;
        for (j = 0; j < d; ++j) {
            size_t i2 = rest;
            for (a = 0; a < k; ++a) i2 |= ((j >> a) & 1u) << qs[a];
            rho[2 * (i * d + j)] += re[idx] * re[i2] + im[idx] * im[i2];
            rho[2 * (i * d + j) + 1] += im[idx] * re[i2] - re[idx] * im[i2];
        }
    }
}

static hyq_shadow_data *collect(const hyq_circuit *c, size_t S, uint64_t reps, uint64_t seed, const uint8_t *bases, size_t mpr) {
    hyq_shadow_collect_options o;
    hyq_shadow_data *d = NULL;
    hyq_cost tot;
    int rc;
    hyq_shadow_collect_options_init(&o);
    o.n_snapshots = S; o.reps = reps; o.seed = seed; o.max_items_per_request = mpr;
    rc = hyq_shadow_collect(c, NULL, bases, &o, g_be, NULL, &tot, &d);
    CHECK(rc == HYQ_OK && d, "collect rc %d", rc);
    CHECK(tot.circuits == S && tot.shots == S * reps, "collect cost circuits %llu shots %llu", (unsigned long long)tot.circuits, (unsigned long long)tot.shots);
    return d;
}

static int within(const hyq_shadow_estimate *e, double exact, double k) { return fabs(e->mean - exact) <= k * sqrt(e->var_mean) + 1e-12; }

/* --------------------------------------------------------------- 1. basis sampling */
static void test_sampling(void) {
    const int32_t n = 10; const size_t S = 3000;
    uint8_t *b = (uint8_t *)malloc(S * n), *b2 = (uint8_t *)malloc(S * n);
    size_t c[4] = {0, 0, 0, 0}, i;
    double chi2 = 0.0;
    hyq_shadow_data *d = NULL;
    uint64_t bits[2] = {0, 0};
    uint8_t bad[2];
    int rc;
    rc = hyq_shadow_sample_bases(n, S, 42, b);
    CHECK(rc == HYQ_OK, "sample_bases rc %d", rc);
    for (i = 0; i < S * n; ++i) { CHECK(b[i] >= 1 && b[i] <= 3, "basis value %d", b[i]); if (b[i] <= 3) c[b[i]]++; }
    for (i = 1; i <= 3; ++i) chi2 += ((double)c[i] - 10000.0) * ((double)c[i] - 10000.0) / 10000.0;
    printf("  bases: X %lu Y %lu Z %lu, chi2 = %.3f (p > 1e-3 <=> chi2 < 13.816)\n", (unsigned long)c[1], (unsigned long)c[2], (unsigned long)c[3], chi2);
    CHECK(chi2 < 13.8155, "mod-3 basis chi2 %.3f", chi2);
    hyq_shadow_sample_bases(n, S, 42, b2);
    CHECK(memcmp(b, b2, S * n) == 0, "sample_bases not deterministic");
    hyq_shadow_sample_bases(n, S, 43, b2);
    CHECK(memcmp(b, b2, S * n) != 0, "seed does not key the draw");
    CHECK(hyq_shadow_sample_bases(0, S, 1, b) == HYQ_E_ARG && hyq_shadow_sample_bases(63, S, 1, b) == HYQ_E_ARG, "nqubits range");
    CHECK(hyq_shadow_sample_bases(2, 0, 1, b) == HYQ_E_ARG && hyq_shadow_sample_bases(2, 1, 1, NULL) == HYQ_E_ARG, "S / NULL");
    /* invalid basis values {0, 4} are rejected, never mapped */
    bad[0] = 0; bad[1] = 3;
    CHECK(hyq_shadow_from_bitstrings(2, 1, 1, bad, bits, 0, &d) == HYQ_E_ARG && !d, "basis 0 must be HYQ_E_ARG");
    bad[0] = 4;
    CHECK(hyq_shadow_from_bitstrings(2, 1, 1, bad, bits, 0, &d) == HYQ_E_ARG && !d, "basis 4 must be HYQ_E_ARG");
    {
        circ_t k; hyq_alg *a;
        cinit(&k, 2, 5); bell(&k, 0, 1);
        { hyq_shadow_collect_options o; hyq_shadow_collect_options_init(&o); o.n_snapshots = 1;
          a = hyq_shadow_collector_new(&k.c, NULL, bad, &o); }
        CHECK(a == NULL, "collector must refuse basis 4");
    }
    free(b); free(b2);
}

/* --------------------------------------------------------------- 2. path (a) estimators */
static void test_bell_ghz(void) {
    circ_t k;
    hyq_shadow_data *d;
    hyq_shadow_estimate e;
    hyq_shadow_est_options eo;
    struct { uint64_t x, z; } P[5] = {{0, 3}, {3, 0}, {3, 3}, {1, 2}, {2, 2}}; /* ZZ XX YY X0Z1 Z1... */
    int i;
    cinit(&k, 2, 11); bell(&k, 0, 1);
    state_of(&k.c, g_re, g_im);
    d = collect(&k.c, 6000, 1, 5, NULL, 700);
    if (!d) return;
    hyq_shadow_est_options_init(&eo);
    for (i = 0; i < 5; ++i) {
        const double ex = exact_pauli(g_re, g_im, 2, P[i].x, P[i].z);
        int K;
        for (K = 1; K <= 10; K += 9) {
            eo.mom_k = K;
            CHECK(hyq_shadow_estimate_pauli(d, P[i].x, P[i].z, &eo, &e) == HYQ_OK, "estimate_pauli");
            CHECK(within(&e, ex, 5.0), "Bell P(%llx,%llx) K=%d: %.4f vs %.4f (sd %.4f)", (unsigned long long)P[i].x, (unsigned long long)P[i].z, K, e.mean, ex, sqrt(e.var_mean));
            CHECK(e.ci_low < e.mean && e.mean < e.ci_high && (e.flags & HYQ_FLAG_NOISELESS) && !(e.flags & HYQ_FLAG_MITIGATED), "CI / flags");
        }
    }
    hyq_shadow_data_destroy(d);

    /* GHZ 3Q, weight-3 multi-term observable: MoM over the per-snapshot sum (never term-wise medians) */
    cinit(&k, 3, 12); bell(&k, 0, 1); cput(&k, mk(HYQ_CX, 1, 2));
    state_of(&k.c, g_re, g_im);
    d = collect(&k.c, 9000, 1, 6, NULL, 0);
    if (!d) return;
    {
        hyq_pauli t[4]; hyq_observable O; double ex = 0.0; int j;
        t[0].x = 7; t[0].z = 0; t[0].coeff = 1.0;    /* XXX = +1 */
        t[1].x = 7; t[1].z = 3; t[1].coeff = -0.5;   /* YYX = -1 */
        t[2].x = 0; t[2].z = 3; t[2].coeff = 0.25;   /* ZZI = +1 */
        t[3].x = 0; t[3].z = 0; t[3].coeff = 0.3;    /* identity */
        O.nterms = 4; O.terms = t;
        for (j = 0; j < 4; ++j) ex += t[j].coeff * exact_pauli(g_re, g_im, 3, t[j].x, t[j].z);
        eo.mom_k = 9;
        CHECK(hyq_shadow_estimate_observable(d, &O, &eo, &e) == HYQ_OK, "estimate_observable");
        printf("  GHZ weight-3 observable (MoM K=9): %.4f vs exact %.4f (sd %.4f, hits %llu)\n", e.mean, ex, sqrt(e.var_mean), (unsigned long long)e.hits);
        CHECK(fabs(ex - 2.05) < 1e-12, "GHZ exact value %.6f", ex);
        CHECK(within(&e, ex, 5.0) && e.mean > 1.5, "GHZ MoM collapsed or biased: %.4f vs %.4f", e.mean, ex);
    }
    hyq_shadow_data_destroy(d);
}

static double frob2(const double *a, const double *b, size_t n) { size_t i; double s = 0.0; for (i = 0; i < n; ++i) s += (a[i] - b[i]) * (a[i] - b[i]); return s; }

/* complex Cholesky of rho + eps I: success <=> PSD (to eps) */
static int is_psd(const double *rho, size_t d, double eps) {
    double L[2 * 16 * 16];
    size_t i, j, k;
    memset(L, 0, sizeof(L));
    for (j = 0; j < d; ++j) {
        double s = rho[2 * (j * d + j)] + eps;
        for (k = 0; k < j; ++k) s -= L[2 * (j * d + k)] * L[2 * (j * d + k)] + L[2 * (j * d + k) + 1] * L[2 * (j * d + k) + 1];
        if (s <= 0.0) return 0;
        L[2 * (j * d + j)] = sqrt(s);
        for (i = j + 1; i < d; ++i) {
            double r = rho[2 * (i * d + j)], m = rho[2 * (i * d + j) + 1];
            for (k = 0; k < j; ++k) { /* - L_ik conj(L_jk) */
                const double ar = L[2 * (i * d + k)], ai = L[2 * (i * d + k) + 1], br = L[2 * (j * d + k)], bi = L[2 * (j * d + k) + 1];
                r -= ar * br + ai * bi; m -= ai * br - ar * bi;
            }
            L[2 * (i * d + j)] = r / L[2 * (j * d + j)]; L[2 * (i * d + j) + 1] = m / L[2 * (j * d + j)];
        }
    }
    return 1;
}

static void test_rdms(void) {
    int32_t n;
    for (n = 4; n <= 6; n += 2) {
        circ_t k;
        hyq_shadow_data *d;
        hyq_shadow_est_options eo;
        double bloch[18], rho1[48];
        int32_t q;
        rand_prep(&k, n, 3, 20 + (uint64_t)n);
        state_of(&k.c, g_re, g_im);
        d = collect(&k.c, 20000, 1, 7 + (uint64_t)n, NULL, 4096);
        if (!d) continue;
        hyq_shadow_est_options_init(&eo);
        eo.mom_k = 5;
        CHECK(hyq_shadow_1rdm(d, &eo, bloch, rho1) == HYQ_OK, "1rdm");
        for (q = 0; q < n; ++q) {
            int c;
            for (c = 0; c < 3; ++c) {
                const uint64_t x = (c == 0 || c == 1) ? 1ULL << q : 0, z = (c == 1 || c == 2) ? 1ULL << q : 0;
                hyq_shadow_estimate e;
                const double ex = exact_pauli(g_re, g_im, n, x, z);
                hyq_shadow_estimate_pauli(d, x, z, &eo, &e);
                CHECK(fabs(bloch[3 * q + c] - e.mean) < 1e-12, "1rdm component != estimate_pauli (q %d c %d)", (int)q, c);
                CHECK(within(&e, ex, 5.0), "%dQ Bloch q%d c%d: %.4f vs %.4f", (int)n, (int)q, c, e.mean, ex);
            }
            CHECK(fabs(rho1[8 * q] + rho1[8 * q + 6] - 1.0) < 1e-12 && rho1[8 * q + 2] == rho1[8 * q + 4] && rho1[8 * q + 3] == -rho1[8 * q + 5], "rho1 structure q %d", (int)q);
        }
        { /* k-RDM, k = 2 and 3, on permuted qubit lists vs the explicit partial trace */
            int32_t qs[3] = {n - 1, 1, 0};
            int kk;
            for (kk = 2; kk <= 3; ++kk) {
                const size_t dd = (size_t)1 << kk;
                double rho[2 * 64], proj[2 * 64], ex[2 * 64], sumvar = 0.0, f_raw, f_proj, tr;
                size_t P;
                int a;
                CHECK(hyq_shadow_krdm(d, qs, kk, 0, &eo, rho) == HYQ_OK, "krdm raw");
                CHECK(hyq_shadow_krdm(d, qs, kk, 1, &eo, proj) == HYQ_OK, "krdm proj");
                partial_trace(g_re, g_im, n, qs, kk, ex);
                for (P = 1; P < dd * dd; ++P) {
                    hyq_shadow_estimate e; uint64_t x = 0, z = 0;
                    for (a = 0; a < kk; ++a) { const size_t g = (P >> (2 * a)) & 3u; if (g == 1 || g == 2) x |= 1ULL << qs[a]; if (g >= 2) z |= 1ULL << qs[a]; }
                    hyq_shadow_estimate_pauli(d, x, z, &eo, &e);
                    sumvar += e.var_mean;
                }
                f_raw = frob2(rho, ex, 2 * dd * dd);
                f_proj = frob2(proj, ex, 2 * dd * dd);
                /* E ||rho - rho_ex||_F^2 = 2^-k sum_P var_P */
                printf("  %dQ %d-RDM: ||raw - exact||_F^2 = %.2e (expected %.2e), projected %.2e\n", (int)n, kk, f_raw, ldexp(sumvar, -kk), f_proj);
                CHECK(f_raw < 9.0 * ldexp(sumvar, -kk), "%dQ %d-RDM error %.3e vs expected %.3e", (int)n, kk, f_raw, ldexp(sumvar, -kk));
                CHECK(f_proj <= f_raw + 1e-12, "projection moved away from the state (%.3e > %.3e)", f_proj, f_raw);
                tr = 0.0;
                for (P = 0; P < dd; ++P) tr += proj[2 * (P * dd + P)];
                CHECK(fabs(tr - 1.0) < 1e-12 && is_psd(proj, dd, 1e-12), "projected %d-RDM: trace %.15f / not PSD", kk, tr);
            }
        }
        hyq_shadow_data_destroy(d);
    }
}

/* readout inverse on synthetic flips */
static void test_readout(void) {
    const size_t S = 20000;
    const double ro_u[4] = {0.02, 0.05, 0.03, 0.08}, ro_d[4] = {0.04, 0.10, 0.06, 0.03};
    circ_t k;
    hyq_shadow_data *d, *dn = NULL;
    uint64_t *bits;
    size_t s;
    hyq_shadow_est_options eo;
    hyq_pauli t[3]; hyq_observable O;
    hyq_shadow_estimate em, eu;
    double ex = 0.0;
    int j;
    cinit(&k, 4, 31); bell(&k, 0, 1); cput(&k, mk(HYQ_H, 2, -1));
    state_of(&k.c, g_re, g_im);
    d = collect(&k.c, S, 1, 77, NULL, 0);
    if (!d) return;
    bits = (uint64_t *)malloc(S * sizeof(uint64_t));
    for (s = 0; s < S; ++s) {
        size_t nk; const uint64_t *ky, *ct; int32_t q;
        hyq_shadow_data_row(d, s, &nk, &ky, &ct);
        bits[s] = ky[0];
        for (q = 0; q < 4; ++q) { /* flip 0 -> 1 with ro_u, 1 -> 0 with ro_d */
            const int b = (int)((bits[s] >> q) & 1ULL);
            if (urand() < (b ? ro_d[q] : ro_u[q])) bits[s] ^= 1ULL << q;
        }
    }
    CHECK(hyq_shadow_from_bitstrings(4, S, 1, hyq_shadow_data_bases(d), bits, HYQ_FLAG_NOISELESS, &dn) == HYQ_OK, "from_bitstrings");
    t[0].x = 0; t[0].z = 3; t[0].coeff = 1.0;  /* Z0 Z1 = 1 */
    t[1].x = 4; t[1].z = 0; t[1].coeff = 0.7;  /* X2 = 1 */
    t[2].x = 0; t[2].z = 8; t[2].coeff = -0.5; /* Z3 = 1 */
    O.nterms = 3; O.terms = t;
    for (j = 0; j < 3; ++j) ex += t[j].coeff * exact_pauli(g_re, g_im, 4, t[j].x, t[j].z);
    hyq_shadow_est_options_init(&eo);
    hyq_shadow_estimate_observable(dn, &O, &eo, &eu);
    eo.ro_u = ro_u; eo.ro_d = ro_d;
    CHECK(hyq_shadow_estimate_observable(dn, &O, &eo, &em) == HYQ_OK, "mitigated estimate");
    printf("  readout: exact %.4f, unmitigated %.4f, mitigated %.4f (sd %.4f)\n", ex, eu.mean, em.mean, sqrt(em.var_mean));
    CHECK(within(&em, ex, 5.0) && (em.flags & HYQ_FLAG_MITIGATED), "mitigated %.4f vs %.4f", em.mean, ex);
    CHECK(!within(&eu, ex, 5.0) && !(eu.flags & HYQ_FLAG_MITIGATED), "synthetic readout bias not visible: %.4f vs %.4f", eu.mean, ex);
    eo.ro_d = NULL;
    CHECK(hyq_shadow_estimate_observable(dn, &O, &eo, &em) == HYQ_E_ARG, "ro_u without ro_d");
    { double bu[4] = {0.5, 0.5, 0.0, 0.0}; eo.ro_u = bu; eo.ro_d = bu; CHECK(hyq_shadow_estimate_observable(dn, &O, &eo, &em) == HYQ_E_ARG, "ro_u + ro_d >= 1"); }
    free(bits);
    hyq_shadow_data_destroy(d); hyq_shadow_data_destroy(dn);
}

/* --------------------------------------------------------------- 3. U-statistics with reps > 1 */
static void test_ustats(void) {
    circ_t k;
    hyq_shadow_data *d, *da, *db;
    hyq_shadow_estimate e;
    hyq_shadow_renyi2_result r2;
    int K;
    /* Bell: full purity 1, reduced 1Q purity 1/2 (S2 = 1 bit) */
    cinit(&k, 2, 41); bell(&k, 0, 1);
    d = collect(&k.c, 600, 10, 3, NULL, 0);
    if (!d) return;
    for (K = 1; K <= 3; K += 2) {
        CHECK(hyq_shadow_purity(d, 0x3, K, &e) == HYQ_OK, "purity");
        CHECK(within(&e, 1.0, 5.0), "Bell purity K=%d: %.4f (sd %.4f)", K, e.mean, sqrt(e.var_mean));
        CHECK(hyq_shadow_purity(d, 0x1, K, &e) == HYQ_OK && within(&e, 0.5, 5.0), "Bell reduced purity K=%d: %.4f (sd %.4f)", K, e.mean, sqrt(e.var_mean));
    }
    CHECK(e.hits == 3ULL * (200 * 199 / 2), "pairs used %llu", (unsigned long long)e.hits);
    CHECK(hyq_shadow_renyi2(d, 0x1, 1, 1, &r2) == HYQ_OK, "renyi2");
    printf("  Bell (reps = 10): S2(1Q) = %.4f bits (purity %.4f, sd %.4f)\n", r2.s2_bits, r2.purity_raw, sqrt(r2.purity.var_mean));
    CHECK(fabs(r2.s2_bits - 1.0) < 5.0 * sqrt(r2.purity.var_mean) / (0.5 * log(2.0)) + 1e-12, "S2 of the Bell reduced state %.4f", r2.s2_bits);
    CHECK(hyq_shadow_purity(d, 0x3, 301, &e) == HYQ_E_ARG, "S < 2 K must be refused");
    CHECK(hyq_shadow_purity(d, 0x4, 1, &e) == HYQ_E_ARG && hyq_shadow_purity(d, 0, 1, &e) == HYQ_E_ARG, "mask range");
    hyq_shadow_data_destroy(d);
    /* pure 1Q |0>: the U-statistic is unbiased; pairing two shots of one setting would give 2.0 */
    cinit(&k, 1, 42); cput(&k, mk(HYQ_Z, 0, -1));
    d = collect(&k.c, 900, 8, 4, NULL, 0);
    if (d) {
        size_t s, i, j; double acc = 0.0, np = 0.0;
        hyq_shadow_purity(d, 0x1, 1, &e);
        for (s = 0; s < 900; ++s) { /* the forbidden estimator: r != r' inside setting s */
            double f[8 * 8];
            uint64_t r;
            for (r = 0; r < 8; ++r) hyq_shadow_snapshot_factors(d, s, r, f + 8 * r);
            for (i = 0; i < 8; ++i) for (j = 0; j < 8; ++j) if (i != j) {
                const double *a = f + 8 * i, *b = f + 8 * j; /* Tr(A B), 2x2 complex */
                acc += a[0] * b[0] - a[1] * b[1] + a[2] * b[4] - a[3] * b[5] + a[4] * b[2] - a[5] * b[3] + a[6] * b[6] - a[7] * b[7];
                np += 1.0;
            }
        }
        printf("  |0> purity: U-statistic %.4f (sd %.4f); same-setting pairing would give %.4f\n", e.mean, sqrt(e.var_mean), acc / np);
        CHECK(within(&e, 1.0, 5.0), "|0> purity %.4f", e.mean);
        CHECK(fabs(acc / np - 2.0) < 0.2, "same-setting pairing expectation %.4f (should be ~2)", acc / np);
        hyq_shadow_data_destroy(d);
    }
    /* maximally mixed 2Q (two Bell pairs) and 4Q (four Bell pairs) subsystems: 1/4, 1/16 */
    cinit(&k, 4, 43); bell(&k, 0, 2); bell(&k, 1, 3);
    d = collect(&k.c, 2000, 4, 8, NULL, 0);
    if (d) {
        hyq_shadow_purity(d, 0x3, 1, &e);
        printf("  maximally mixed 2Q purity %.5f (exact 0.25, sd %.5f)\n", e.mean, sqrt(e.var_mean));
        CHECK(within(&e, 0.25, 5.0), "mixed 2Q purity %.5f", e.mean);
        hyq_shadow_data_destroy(d);
    }
    cinit(&k, 8, 44); bell(&k, 0, 4); bell(&k, 1, 5); bell(&k, 2, 6); bell(&k, 3, 7);
    d = collect(&k.c, 4000, 4, 9, NULL, 0);
    if (d) {
        hyq_shadow_purity(d, 0xF, 1, &e);
        printf("  maximally mixed 4Q purity %.5f (exact 0.0625, sd %.5f)\n", e.mean, sqrt(e.var_mean));
        CHECK(within(&e, 0.0625, 5.0), "mixed 4Q purity %.5f", e.mean);
        hyq_shadow_renyi2(d, 0xF, 1, 1, &r2);
        CHECK(r2.s2_bits <= 4.0 + 1e-12 && r2.purity_used >= 0.0625, "clamped S2 %.4f", r2.s2_bits);
        hyq_shadow_data_destroy(d);
    }
    /* overlap: shared bases (AUTO-detected, diagonal omitted) and independent bases vs |<a|b>|^2 */
    {
        circ_t A, B;
        const size_t S = 1500;
        uint8_t *bs = (uint8_t *)malloc(S * 3);
        double ar[8], ai[8], br[8], bi[8], ov_r = 0.0, ov_i = 0.0, F;
        size_t i;
        rand_prep(&A, 3, 2, 51); rand_prep(&B, 3, 2, 52);
        B.ops[0].a[0].shift = A.ops[0].a[0].shift + 0.3; /* correlated pair: overlap well away from 0 */
        for (i = 1; i < B.c.nops; ++i) B.ops[i] = A.ops[i];
        state_of(&A.c, ar, ai); state_of(&B.c, br, bi);
        for (i = 0; i < 8; ++i) { ov_r += ar[i] * br[i] + ai[i] * bi[i]; ov_i += ar[i] * bi[i] - ai[i] * br[i]; }
        F = ov_r * ov_r + ov_i * ov_i;
        hyq_shadow_sample_bases(3, S, 99, bs);
        da = collect(&A.c, S, 4, 99, bs, 0);
        db = collect(&B.c, S, 4, 99, bs, 0);
        if (da && db) {
            CHECK(hyq_shadow_overlap(da, db, 0x7, 1, HYQ_SHADOW_BASES_AUTO, &e) == HYQ_OK, "overlap shared");
            printf("  overlap (shared bases): %.4f vs exact %.4f (sd %.4f, pairs %llu)\n", e.mean, F, sqrt(e.var_mean), (unsigned long long)e.hits);
            CHECK(within(&e, F, 5.0) && e.hits == (uint64_t)S * (S - 1), "shared-basis overlap %.4f vs %.4f, pairs %llu", e.mean, F, (unsigned long long)e.hits);
            CHECK(hyq_shadow_overlap(da, da, 0x7, 3, HYQ_SHADOW_BASES_AUTO, &e) == HYQ_OK && within(&e, 1.0, 5.0), "self-overlap = purity 1: %.4f", e.mean);
        }
        hyq_shadow_data_destroy(db);
        db = collect(&B.c, S, 4, 1234, NULL, 0);
        if (da && db) {
            CHECK(hyq_shadow_overlap(da, db, 0x7, 2, HYQ_SHADOW_BASES_AUTO, &e) == HYQ_OK, "overlap independent");
            printf("  overlap (independent bases): %.4f vs exact %.4f (sd %.4f)\n", e.mean, F, sqrt(e.var_mean));
            CHECK(within(&e, F, 5.0) && e.hits == (uint64_t)S * S / 2, "independent overlap %.4f vs %.4f, pairs %llu", e.mean, F, (unsigned long long)e.hits);
            CHECK(hyq_shadow_overlap(da, db, 0x7, 1, 9, &e) == HYQ_E_ARG, "bad policy");
        }
        hyq_shadow_data_destroy(da); hyq_shadow_data_destroy(db);
        free(bs);
    }
}

/* --------------------------------------------------------------- 4. dense reconstruction & projection */
static void test_dense(void) {
    circ_t k;
    hyq_shadow_data *d;
    const int32_t order[6] = {4, 1, 5, 0, 3, 2};
    int32_t m;
    double worst = 0.0;
    rand_prep(&k, 6, 2, 61);
    d = collect(&k.c, 300, 3, 10, NULL, 0);
    if (!d) return;
    for (m = 1; m <= 6; ++m) {
        const size_t dim = (size_t)1 << m;
        double *rho = (double *)malloc(2 * dim * dim * sizeof(double)), *ref = (double *)calloc(2 * dim * dim, sizeof(double));
        double f[6 * 8];
        size_t s, i, j;
        uint64_t r;
        CHECK(hyq_shadow_reconstruct_dense(d, order, m, 0, rho) == HYQ_OK, "reconstruct m %d", (int)m);
        for (s = 0; s < 300; ++s)
            for (r = 0; r < 3; ++r) {
                hyq_shadow_snapshot_factors(d, s, r, f);
                for (i = 0; i < dim; ++i)
                    for (j = 0; j < dim; ++j) {
                        double pr = 1.0, pi = 0.0;
                        int32_t a;
                        for (a = 0; a < m; ++a) {
                            const double *mu = f + 8 * order[a];
                            const size_t e = 2 * (((i >> a) & 1u) * 2 + ((j >> a) & 1u));
                            const double tr = pr * mu[e] - pi * mu[e + 1];
                            pi = pr * mu[e + 1] + pi * mu[e]; pr = tr;
                        }
                        ref[2 * (i * dim + j)] += pr / 900.0; ref[2 * (i * dim + j) + 1] += pi / 900.0;
                    }
            }
        for (i = 0; i < 2 * dim * dim; ++i) if (fabs(rho[i] - ref[i]) > worst) worst = fabs(rho[i] - ref[i]);
        free(rho); free(ref);
    }
    printf("  dense reconstruction m = 1..6: worst |fast - explicit Kronecker sum| = %.3e\n", worst);
    CHECK(worst < 1e-13, "dense reconstruction differs from the explicit sum by %.3e", worst);
    hyq_shadow_data_destroy(d);
    /* m = 10 speed check */
    {
        int32_t q10[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
        double *rho = (double *)malloc(2 * 1024 * 1024 * sizeof(double)), tr = 0.0, herm = 0.0;
        clock_t t0;
        size_t i, j;
        rand_prep(&k, 10, 2, 62);
        d = collect(&k.c, 2000, 1, 11, NULL, 0);
        t0 = clock();
        CHECK(d && hyq_shadow_reconstruct_dense(d, q10, 10, 0, rho) == HYQ_OK, "reconstruct m = 10");
        printf("  dense reconstruction m = 10, S = 2000: %.3f s\n", (double)(clock() - t0) / CLOCKS_PER_SEC);
        for (i = 0; i < 1024; ++i) {
            tr += rho[2 * (i * 1024 + i)];
            for (j = 0; j < i; ++j) {
                const double dr = fabs(rho[2 * (i * 1024 + j)] - rho[2 * (j * 1024 + i)]), di = fabs(rho[2 * (i * 1024 + j) + 1] + rho[2 * (j * 1024 + i) + 1]);
                if (dr > herm) herm = dr;
                if (di > herm) herm = di;
            }
        }
        CHECK(fabs(tr - 1.0) < 1e-12 && herm < 1e-13, "m = 10: trace %.15f, Hermiticity %.2e", tr, herm);
        free(rho);
        hyq_shadow_data_destroy(d);
    }
    /* Smolin-Gambetta-Smith on a single snapshot: mu = diag(2, -1) -> diag(1, 0) exactly */
    {
        const uint8_t bz = HYQ_SHADOW_Z;
        const size_t rp[2] = {0, 1};
        const uint64_t key = 0, cnt = 1;
        const int32_t q0 = 0;
        double rho[8];
        hyq_shadow_data *d1 = NULL;
        CHECK(hyq_shadow_from_counts(1, 1, 1, &bz, rp, &key, &cnt, 0, &d1) == HYQ_OK, "from_counts 1 snapshot");
        CHECK(hyq_shadow_reconstruct_dense(d1, &q0, 1, 0, rho) == HYQ_OK && fabs(rho[0] - 2.0) < 1e-15 && fabs(rho[6] + 1.0) < 1e-15, "raw snapshot");
        CHECK(hyq_shadow_reconstruct_dense(d1, &q0, 1, 1, rho) == HYQ_OK && fabs(rho[0] - 1.0) < 1e-13 && fabs(rho[6]) < 1e-13 && fabs(rho[2]) < 1e-13,
              "SGS projection of diag(2, -1): (%.3g, %.3g)", rho[0], rho[6]);
        hyq_shadow_data_destroy(d1);
    }
}

/* --------------------------------------------------------------- 5. data API, collector hygiene, traps */
typedef struct { int mode; uint64_t keys[4], counts[4]; hyq_result res[1024]; hyq_reply rep; uint64_t ck[1024][2]; char err[64]; } mock_t;
static int mock_run(void *self, const hyq_request *req, const hyq_reply **out) {
    mock_t *m = (mock_t *)self;
    size_t i;
    for (i = 0; i < req->nitems; ++i) {
        hyq_result *r = &m->res[i];
        memset(r, 0, sizeof(*r));
        m->ck[i][0] = 1; m->ck[i][1] = 2;
        r->status = 0; r->nkeys = 2; r->keys = m->ck[i]; r->counts = m->keys; /* counts {1, reps - 1} filled below */
        m->keys[0] = 1; m->keys[1] = req->items[i].shots - 1;
        switch (m->mode) {
        case 1: r->status = HYQ_E_BACKEND; r->keys = NULL; r->counts = NULL; r->nkeys = 0; break; /* Trap #20 */
        case 2: r->nkeys = 0; break;
        case 3: m->ck[i][1] = 1; break;                 /* not strictly ascending */
        case 4: m->ck[i][1] = 1ULL << 5; break;          /* bit >= nqubits (n = 3) */
        case 5: m->keys[1] = req->items[i].shots; break; /* sum != reps */
        case 6: m->keys[0] = UINT64_MAX; break;          /* overflow */
        case 7: r->keys = NULL; break;
        default: break;
        }
    }
    m->rep.request_id = m->mode == 8 ? req->id + 1 : req->id;
    m->rep.nitems = req->nitems; m->rep.results = m->res;
    memset(&m->rep.cost, 0, sizeof(m->rep.cost));
    m->rep.cost.circuits = req->nitems;
    *out = &m->rep;
    return HYQ_OK;
}
static const char *mock_err(void *self) { (void)self; return "mock"; }
static void mock_destroy(void *self) { (void)self; }

static void test_api_and_traps(void) {
    circ_t k;
    hyq_shadow_collect_options o;
    hyq_alg *a1, *a2;
    const hyq_request *r1 = NULL, *r2 = NULL;
    uint8_t bases[6] = {3, 3, 3, 1, 2, 3}; /* setting 0 all-Z (tail NULL), setting 1 X Y Z */
    size_t i;
    int rc;
    cinit(&k, 3, 71); bell(&k, 0, 1);
    hyq_shadow_collect_options_init(&o);
    o.n_snapshots = 2; o.reps = 16;
    a1 = hyq_shadow_collector_new(&k.c, NULL, bases, &o);
    a2 = hyq_shadow_collector_new(&k.c, NULL, bases, &o);
    CHECK(a1 && a2, "collector_new");
    if (a1 && a2) {
        CHECK(a1->next(a1->self, &r1) == HYQ_NEED_DATA && a2->next(a2->self, &r2) == HYQ_NEED_DATA, "next");
        CHECK(r1->id == r2->id, "Trap #49: request id depends on the handle");
        CHECK(r1->nitems == 2 && r1->items[0].tail == NULL && r1->items[1].tail != NULL, "all-Z setting must have tail NULL");
        CHECK(r1->items[1].tail->id == r2->items[1].tail->id && r1->items[1].tail->id >= 1 && r1->items[1].tail->id <= UINT64_MAX - 3,
              "Trap #35 / #49: tail id not a content hash");
        CHECK(r1->items[1].tail->nops == 3 && r1->items[1].tail->ops[0].gate == HYQ_H && r1->items[1].tail->ops[1].gate == HYQ_SDG &&
              r1->items[1].tail->ops[2].gate == HYQ_H, "tail ops X -> H, Y -> SDG;H");
        for (i = 0; i < 2; ++i) CHECK(r1->items[i].kind == HYQ_COUNTS && r1->items[i].shots == 16 && r1->items[i].circuit == r1->items[0].circuit, "items share (circuit, theta, fold)");
        CHECK(hyq_shadow_collector_data(a1) == NULL && hyq_shadow_collector_take(a1) == NULL, "data before done");
    }
    if (a1) a1->destroy(a1->self);
    if (a2) a2->destroy(a2->self);
    /* reply validation (Trap #20 / #31) */
    {
        static mock_t m;
        hyq_backend mb;
        int mode;
        mb.abi = HYQ_ABI; mb.self = &m; mb.run = mock_run; mb.error = mock_err; mb.destroy = mock_destroy; mb.quote = NULL;
        for (mode = 0; mode <= 8; ++mode) {
            hyq_alg *a;
            m.mode = mode;
            o.n_snapshots = 5; o.reps = 16;
            a = hyq_shadow_collector_new(&k.c, NULL, NULL, &o);
            rc = hyq_run(a, &mb, NULL, NULL);
            if (mode == 0) {
                const hyq_shadow_data *dv = hyq_shadow_collector_data(a);
                hyq_report rp;
                hyq_shadow_info inf;
                CHECK(rc == HYQ_OK && dv, "mock mode 0 rc %d", rc);
                CHECK(a->report(a->self, &rp) == HYQ_OK && rp.converged == 1 && rp.nvalues == 3 && rp.values[0] == 5.0 && rp.values[1] == 16.0 && rp.values[2] == 10.0, "report");
                CHECK(hyq_shadow_data_info(dv, &inf) == HYQ_OK && inf.n_snapshots == 5 && inf.reps == 16 && inf.nnz == 10 && inf.nqubits == 3, "info");
            } else {
                const char *t = a->error(a->self);
                CHECK(rc == HYQ_E_BACKEND && t && strstr(t, "hyq_shadow_collector"), "mock mode %d: rc %d (%s)", mode, rc, t ? t : "NULL");
                CHECK(hyq_shadow_collector_data(a) == NULL, "data after failure");
            }
            a->destroy(a->self);
        }
    }
    /* Trap #48: RX(2 theta) with theta = 1e308 overflows -> HYQ_E_NUMERIC before any request */
    {
        circ_t p; hyq_shadow_data *d = NULL; double th = 1e308;
        hyq_op q = mk(HYQ_RX, 0, -1);
        cinit(&p, 2, 72); p.c.nparams = 1;
        q.a[0].param = 0; q.a[0].scale = 2.0; cput(&p, q);
        o.n_snapshots = 3; o.reps = 1;
        rc = hyq_shadow_collect(&p.c, &th, NULL, &o, g_be, NULL, NULL, &d);
        CHECK(rc == HYQ_E_NUMERIC && d == NULL, "Trap #48: rc %d", rc);
        CHECK(hyq_shadow_collector_new(&p.c, NULL, NULL, &o) == NULL, "theta NULL with nparams > 0");
        o.fold = 2; CHECK(hyq_shadow_collector_new(&k.c, NULL, NULL, &o) == NULL, "even fold"); o.fold = 1;
        o.reps = 0; CHECK(hyq_shadow_collector_new(&k.c, NULL, NULL, &o) == NULL, "reps 0"); o.reps = 1;
    }
    /* from_counts / from_bitstrings validation */
    {
        uint8_t b2[4] = {1, 3, 2, 2};
        size_t rp[3] = {0, 2, 3};
        uint64_t keys[3] = {0, 3, 1}, cnts[3] = {2, 2, 4};
        uint64_t bits[8] = {0, 1, 1, 3, 2, 2, 0, 0};
        hyq_shadow_data *d = NULL;
        const uint64_t *kk, *cc; size_t nk;
        double f[16];
        CHECK(hyq_shadow_from_counts(2, 2, 4, b2, rp, keys, cnts, 0, &d) == HYQ_OK, "from_counts ok");
        CHECK(d && hyq_shadow_data_row(d, 1, &nk, &kk, &cc) == HYQ_OK && nk == 1 && kk[0] == 1 && cc[0] == 4, "row access");
        CHECK(hyq_shadow_data_row(d, 2, &nk, &kk, &cc) == HYQ_E_ARG, "row out of range");
        CHECK(hyq_shadow_snapshot_factors(d, 0, 3, f) == HYQ_OK && hyq_shadow_snapshot_factors(d, 0, 4, f) == HYQ_E_ARG, "rep_idx range");
        /* setting 0 = (X, Z), shot 3 has key 3: q0 X bit 1 -> (I - 3X)/2, q1 Z bit 1 -> diag(-1, 2) */
        CHECK(f[0] == 0.5 && f[2] == -1.5 && f[4] == -1.5 && f[6] == 0.5 && f[8] == -1.0 && f[14] == 2.0, "snapshot factors");
        hyq_shadow_data_destroy(d); d = NULL;
        keys[1] = 0; CHECK(hyq_shadow_from_counts(2, 2, 4, b2, rp, keys, cnts, 0, &d) == HYQ_E_ARG, "non-ascending keys"); keys[1] = 3;
        keys[1] = 4; CHECK(hyq_shadow_from_counts(2, 2, 4, b2, rp, keys, cnts, 0, &d) == HYQ_E_ARG, "key >= 2^n"); keys[1] = 3;
        cnts[0] = 3; CHECK(hyq_shadow_from_counts(2, 2, 4, b2, rp, keys, cnts, 0, &d) == HYQ_E_ARG, "sum != reps"); cnts[0] = 2;
        cnts[0] = UINT64_MAX; CHECK(hyq_shadow_from_counts(2, 2, 4, b2, rp, keys, cnts, 0, &d) == HYQ_E_ARG, "count overflow"); cnts[0] = 2;
        rp[1] = 0; CHECK(hyq_shadow_from_counts(2, 2, 4, b2, rp, keys, cnts, 0, &d) == HYQ_E_ARG, "empty row"); rp[1] = 2;
        CHECK(hyq_shadow_from_counts(2, 2, UINT64_MAX, b2, rp, keys, cnts, 0, &d) == HYQ_E_ARG, "reps > UINT64_MAX / S");
        CHECK(hyq_shadow_from_bitstrings(2, 2, 4, b2, bits, 0, &d) == HYQ_OK, "from_bitstrings ok");
        CHECK(d && hyq_shadow_data_row(d, 0, &nk, &kk, &cc) == HYQ_OK && nk == 3 && kk[0] == 0 && kk[1] == 1 && cc[1] == 2 && kk[2] == 3, "bitstring CSR");
        hyq_shadow_data_destroy(d); d = NULL;
        bits[0] = 4; CHECK(hyq_shadow_from_bitstrings(2, 2, 4, b2, bits, 0, &d) == HYQ_E_ARG && !d, "Trap #19: bit >= n");
    }
    CHECK(strcmp(hyq_shadow_status_text(HYQ_E_ARG), "ok") != 0 && hyq_shadow_status_text(-99) != NULL, "status text");
}


/* ------------------------------------------------------------ r022a Re-Strike #1 (BLOCKER-02): U-statistic variances.
   Truth by brute force through the public API: drop-one-setting U values (jackknife), per-block sub-data
   (between-block variance) and single-setting kernels h(s, t) (two-sample formula). Any data works: the variance
   formulas are identities of the estimator, not of the physics. */
#define VS 24
static uint8_t g_vb[VS * 2], g_vb2[VS * 2];
static uint64_t g_vbits[VS], g_vbits2[VS];
static hyq_shadow_data *sub_data(const uint8_t *bases, const uint64_t *bits, const size_t *idx, size_t m) {
    uint8_t b[VS * 2]; uint64_t x[VS]; size_t i; hyq_shadow_data *d = NULL;
    for (i = 0; i < m; ++i) { b[2 * i] = bases[2 * idx[i]]; b[2 * i + 1] = bases[2 * idx[i] + 1]; x[i] = bits[idx[i]]; }
    if (hyq_shadow_from_bitstrings(2, m, 1, b, x, 0, &d) < 0) return NULL;
    return d;
}
static hyq_shadow_data *range_data(const uint8_t *bases, const uint64_t *bits, size_t lo, size_t hi, size_t skip) {
    size_t idx[VS], m = 0, i;
    for (i = lo; i < hi; ++i) if (i != skip) idx[m++] = i;
    return sub_data(bases, bits, idx, m);
}
static double purity_of(hyq_shadow_data *d, int32_t K) { hyq_shadow_estimate e; double v = hyq_shadow_purity(d, 3, K, &e) == HYQ_OK ? e.mean : NAN; hyq_shadow_data_destroy(d); return v; }
static double overlap_of(hyq_shadow_data *a, hyq_shadow_data *b, int32_t pol) {
    hyq_shadow_estimate e; double v = hyq_shadow_overlap(a, b, 3, 1, pol, &e) == HYQ_OK ? e.mean : NAN;
    hyq_shadow_data_destroy(a); hyq_shadow_data_destroy(b); return v;
}
static double jack_purity(size_t lo, size_t hi) { /* V_J of one block from drop-one U values */
    double u[VS], m = 0.0, v = 0.0; size_t i, n = hi - lo;
    for (i = 0; i < n; ++i) { u[i] = purity_of(range_data(g_vb, g_vbits, lo, hi, lo + i), 1); m += u[i]; }
    m /= (double)n;
    for (i = 0; i < n; ++i) v += (u[i] - m) * (u[i] - m);
    return (double)(n - 1) / (double)n * v;
}
static double jack_shared(size_t lo, size_t hi) {
    double u[VS], m = 0.0, v = 0.0; size_t i, n = hi - lo;
    for (i = 0; i < n; ++i) { u[i] = overlap_of(range_data(g_vb, g_vbits, lo, hi, lo + i), range_data(g_vb, g_vbits2, lo, hi, lo + i), HYQ_SHADOW_BASES_SHARED); m += u[i]; }
    m /= (double)n;
    for (i = 0; i < n; ++i) v += (u[i] - m) * (u[i] - m);
    return (double)(n - 1) / (double)n * v;
}
static int rel_eq(double a, double b) { return fabs(a - b) <= 1e-12 * (fabs(a) + fabs(b)) + 1e-300; }

static void test_variance_restrike(void) {
    size_t i, S; int32_t K; hyq_shadow_estimate e; hyq_shadow_data *d, *d2;
    for (i = 0; i < VS * 2; ++i) { g_vb[i] = (uint8_t)(1 + rnd() % 3); g_vb2[i] = (uint8_t)(1 + rnd() % 3); }
    for (i = 0; i < VS; ++i) { g_vbits[i] = rnd() & 3; g_vbits2[i] = rnd() & 3; }
    /* purity, K = 1: S = 2 has no variance information; S >= 3 equals the brute-force jackknife */
    d = range_data(g_vb, g_vbits, 0, 2, VS);
    CHECK(hyq_shadow_purity(d, 3, 1, &e) == HYQ_OK && isinf(e.var_mean) && isinf(e.ci_low) && isinf(e.ci_high), "purity S = 2: var_mean = INFINITY, CI unbounded (was 0.0)");
    hyq_shadow_data_destroy(d);
    for (S = 3; S <= 8; ++S) {
        d = range_data(g_vb, g_vbits, 0, S, VS);
        CHECK(hyq_shadow_purity(d, 3, 1, &e) == HYQ_OK && rel_eq(e.var_mean, jack_purity(0, S)), "purity S = %lu K = 1: var_mean %.15g == brute-force jackknife %.15g", (unsigned long)S, e.var_mean, jack_purity(0, S));
        hyq_shadow_data_destroy(d);
    }
    /* purity, K blocks of n_b >= 3: sum_b V_b / K^2 */
    { const size_t SS = 11; K = 3; double v = 0.0; int32_t b;
      for (b = 0; b < K; ++b) { const size_t lo = SS * (size_t)b / (size_t)K, hi = SS * (size_t)(b + 1) / (size_t)K; v += jack_purity(lo, hi); }
      v /= (double)K * (double)K;
      d = range_data(g_vb, g_vbits, 0, SS, VS);
      CHECK(hyq_shadow_purity(d, 3, K, &e) == HYQ_OK && rel_eq(e.var_mean, v), "purity S = 11 K = 3: per-block jackknife / K^2 (%.15g vs %.15g)", e.var_mean, v);
      hyq_shadow_data_destroy(d); }
    /* purity, S = 2 K (n_b = 2, Carbon's reproducer shape): between-block variance, never 0 for varied data */
    { const size_t SS = 20; double u[10], m = 0.0, v = 0.0; K = 10;
      for (i = 0; i < 10; ++i) { u[i] = purity_of(range_data(g_vb, g_vbits, 2 * i, 2 * i + 2, VS), 1); m += u[i]; }
      m /= 10.0; for (i = 0; i < 10; ++i) v += (u[i] - m) * (u[i] - m); v /= 90.0;
      d = range_data(g_vb, g_vbits, 0, SS, VS);
      CHECK(hyq_shadow_purity(d, 3, K, &e) == HYQ_OK && rel_eq(e.var_mean, v) && e.var_mean > 0.0, "purity S = 2K: between-block variance %.15g == %.15g (> 0)", e.var_mean, v);
      hyq_shadow_data_destroy(d); }
    /* Bell physics reproducer: S = 20, mom_k = 10 no longer reports a zero-width CI */
    { circ_t k; cinit(&k, 2, 0xBE11); bell(&k, 0, 1);
      d = collect(&k.c, 20, 1, 77, NULL, 0);
      if (d) { CHECK(hyq_shadow_purity(d, 3, 10, &e) == HYQ_OK && e.var_mean > 0.0 && e.ci_high > e.ci_low, "Bell purity S = 20, mom_k = 10: var_mean %.3g > 0", e.var_mean); hyq_shadow_data_destroy(d); }
      else CHECK(0, "Bell collect"); }
    /* renyi2: never -0.0 */
    { hyq_shadow_renyi2_result r; uint8_t bz[6] = {3, 3, 3, 3, 3, 3}; uint64_t b0[3] = {0, 0, 0};
      if (hyq_shadow_from_bitstrings(2, 3, 1, bz, b0, 0, &d) == HYQ_OK) {
          CHECK(hyq_shadow_renyi2(d, 1, 1, 1, &r) == HYQ_OK && r.purity_used == 1.0 && r.s2_bits == 0.0 && !signbit(r.s2_bits), "renyi2 at purity 1: s2_bits = +0.0");
          hyq_shadow_data_destroy(d);
      } else CHECK(0, "renyi2 data"); }
    /* shared overlap: S = 2 -> INFINITY; S >= 3 -> drop-one-setting jackknife; S = 2K -> between-block */
    d = range_data(g_vb, g_vbits, 0, 2, VS); d2 = range_data(g_vb, g_vbits2, 0, 2, VS);
    CHECK(hyq_shadow_overlap(d, d2, 3, 1, HYQ_SHADOW_BASES_SHARED, &e) == HYQ_OK && isinf(e.var_mean), "shared overlap S = 2: INFINITY");
    hyq_shadow_data_destroy(d); hyq_shadow_data_destroy(d2);
    for (S = 3; S <= 7; ++S) {
        d = range_data(g_vb, g_vbits, 0, S, VS); d2 = range_data(g_vb, g_vbits2, 0, S, VS);
        CHECK(hyq_shadow_overlap(d, d2, 3, 1, HYQ_SHADOW_BASES_SHARED, &e) == HYQ_OK && rel_eq(e.var_mean, jack_shared(0, S)), "shared overlap S = %lu: var_mean %.15g == jackknife %.15g", (unsigned long)S, e.var_mean, jack_shared(0, S));
        hyq_shadow_data_destroy(d); hyq_shadow_data_destroy(d2);
    }
    { double u[3], m = 0.0, v = 0.0; K = 3;
      for (i = 0; i < 3; ++i) { u[i] = overlap_of(range_data(g_vb, g_vbits, 2 * i, 2 * i + 2, VS), range_data(g_vb, g_vbits2, 2 * i, 2 * i + 2, VS), HYQ_SHADOW_BASES_SHARED); m += u[i]; }
      m /= 3.0; for (i = 0; i < 3; ++i) v += (u[i] - m) * (u[i] - m); v /= 6.0;
      d = range_data(g_vb, g_vbits, 0, 6, VS); d2 = range_data(g_vb, g_vbits2, 0, 6, VS);
      CHECK(hyq_shadow_overlap(d, d2, 3, K, HYQ_SHADOW_BASES_SHARED, &e) == HYQ_OK && rel_eq(e.var_mean, v), "shared overlap S = 2K: between-block %.15g == %.15g", e.var_mean, v);
      hyq_shadow_data_destroy(d); hyq_shadow_data_destroy(d2); }
    /* independent overlap: two-sample formula from single-setting kernels h(s, t) */
    { const size_t R = 3, T = 4; double h[3][4], U = 0.0, a = 0.0, c = 0.0; size_t s, t;
      for (s = 0; s < R; ++s) for (t = 0; t < T; ++t) { h[s][t] = overlap_of(range_data(g_vb, g_vbits, s, s + 1, VS), range_data(g_vb2, g_vbits2, t, t + 1, VS), HYQ_SHADOW_BASES_INDEPENDENT); U += h[s][t]; }
      U /= (double)(R * T);
      for (s = 0; s < R; ++s) { double r = 0.0; for (t = 0; t < T; ++t) r += h[s][t]; r = r / (double)T - U; a += r * r; }
      for (t = 0; t < T; ++t) { double r = 0.0; for (s = 0; s < R; ++s) r += h[s][t]; r = r / (double)R - U; c += r * r; }
      d = range_data(g_vb, g_vbits, 0, R, VS); d2 = range_data(g_vb2, g_vbits2, 0, T, VS);
      CHECK(hyq_shadow_overlap(d, d2, 3, 1, HYQ_SHADOW_BASES_INDEPENDENT, &e) == HYQ_OK && rel_eq(e.mean, U) && rel_eq(e.var_mean, a / (double)(R * (R - 1)) + c / (double)(T * (T - 1))),
            "independent overlap 3 x 4: two-sample variance %.15g", e.var_mean);
      hyq_shadow_data_destroy(d); hyq_shadow_data_destroy(d2);
      /* S = K (1 x 1 blocks, Carbon's reproducer shape): between-block variance of h(b, b) */
      { double m = 0.0, v = 0.0; K = 4;
        for (s = 0; s < 4; ++s) m += overlap_of(range_data(g_vb, g_vbits, s, s + 1, VS), range_data(g_vb2, g_vbits2, s, s + 1, VS), HYQ_SHADOW_BASES_INDEPENDENT);
        m /= 4.0;
        for (s = 0; s < 4; ++s) { const double x = overlap_of(range_data(g_vb, g_vbits, s, s + 1, VS), range_data(g_vb2, g_vbits2, s, s + 1, VS), HYQ_SHADOW_BASES_INDEPENDENT) - m; v += x * x; }
        v /= 12.0;
        d = range_data(g_vb, g_vbits, 0, 4, VS); d2 = range_data(g_vb2, g_vbits2, 0, 4, VS);
        CHECK(hyq_shadow_overlap(d, d2, 3, K, HYQ_SHADOW_BASES_INDEPENDENT, &e) == HYQ_OK && rel_eq(e.var_mean, v) && e.var_mean > 0.0, "independent S = K: between-block %.15g == %.15g (was 0.0)", e.var_mean, v);
        hyq_shadow_data_destroy(d); hyq_shadow_data_destroy(d2); }
      d = range_data(g_vb, g_vbits, 0, 1, VS); d2 = range_data(g_vb2, g_vbits2, 0, 5, VS);
      CHECK(hyq_shadow_overlap(d, d2, 3, 1, HYQ_SHADOW_BASES_INDEPENDENT, &e) == HYQ_OK && isinf(e.var_mean), "independent overlap with a 1-setting side: INFINITY");
      hyq_shadow_data_destroy(d); hyq_shadow_data_destroy(d2); }
    /* MEDIUM-01: a non-finite UNUSED theta is refused (as by every backend); a constant angle's NaN scale is scrubbed */
    { circ_t k; double th[2] = {0.4, NAN}; hyq_shadow_collect_options o; hyq_shadow_data *dd = NULL; hyq_op op;
      cinit(&k, 1, 0xC0FFEE); k.c.nparams = 2; op = mk(HYQ_RY, 0, -1); op.a[0].param = 0; op.a[0].scale = 1.0; cput(&k, op);
      hyq_shadow_collect_options_init(&o); o.n_snapshots = 4;
      CHECK(hyq_shadow_collect(&k.c, th, NULL, &o, g_be, NULL, NULL, &dd) == HYQ_E_NUMERIC && !dd, "collector: NaN in an unused theta slot -> HYQ_E_NUMERIC");
      th[1] = 0.0; k.ops[0].a[0].param = -1; k.ops[0].a[0].scale = NAN; k.ops[0].a[0].shift = 0.7;
      CHECK(hyq_shadow_collect(&k.c, th, NULL, &o, g_be, NULL, NULL, &dd) == HYQ_OK && dd, "collector: constant angle with NaN scale is scrubbed (param -1, scale 0)");
      hyq_shadow_data_destroy(dd); }
    /* MEDIUM-01: struct_size must match exactly; info accepts 0 or exact */
    { hyq_shadow_est_options eo; hyq_shadow_info inf; double bl[6];
      d = range_data(g_vb, g_vbits, 0, 4, VS);
      hyq_shadow_est_options_init(&eo); eo.struct_size += 8;
      CHECK(hyq_shadow_1rdm(d, &eo, bl, NULL) == HYQ_E_ARG, "est options struct_size larger than sizeof refused");
      memset(&inf, 0, sizeof(inf)); CHECK(hyq_shadow_data_info(d, &inf) == HYQ_OK && inf.struct_size == sizeof(inf), "info with struct_size 0");
      inf.struct_size = 3; CHECK(hyq_shadow_data_info(d, &inf) == HYQ_E_ARG, "info with a wrong struct_size refused");
      hyq_shadow_data_destroy(d); }
}

int main(void) {
    g_be = hyq_ref_statevector_new(11);
    if (!g_be) { printf("no reference backend\n"); return 1; }
    test_sampling();
    test_bell_ghz();
    test_rdms();
    test_readout();
    test_ustats();
    test_dense();
    test_api_and_traps();
    test_variance_restrike();
    g_be->destroy(g_be->self);
    printf("test_shadows: %ld checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
