/* alg/tests/test_ansatz.c - r022b kill gate for hyq/ansatz.h (+ hyq_vqls_ansatz_new).

   Truth never comes from alg/src/ansatz.c: every builder's circuit is run on the reference statevector
   (HYQ_EXACT_STATE) and compared with an oracle written here from the header's stated formulas - a small
   statevector (H / RX / RY / RZ / CX / CZ / exp(-i a P)), a Jordan-Wigner fermion algebra acting on occupation
   bitstrings (sign = parity of the occupied modes below), and a Taylor-series exp(t A) psi for generators that do
   not commute. Exact gates are compared amplitude-wise after aligning the global phase (|err| < 1e-13).
   test_restrike1: Carbon's r022b FAIL (501490a) reproducers - bound-angle overflow, duplicate-row snap (and its
   absence on non-exact replies, via a fake backend), fmap_expand size / aliasing guards. */
#include "hyq/core.h"
#include "hyq/alg.h"
#include "hyq/ansatz.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_checks = 0;
static int g_fail = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define TOL 1e-13
#define PI 3.14159265358979323846

static uint64_t g_rng = 0x5EED022BULL;
static uint64_t rnd(void) { uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static double srnd(double a) { return a * (2.0 * urand() - 1.0); }
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

static hyq_backend *g_be;
static uint64_t g_req = 1;

/* ================================================================== oracle statevector */
typedef struct { int32_t n; size_t dim; double *re, *im; } sv;
static sv sv_new(int32_t n) { sv s; s.n = n; s.dim = (size_t)1 << n; s.re = (double *)calloc(s.dim, sizeof(double)); s.im = (double *)calloc(s.dim, sizeof(double)); s.re[0] = 1.0; return s; }
static void sv_free(sv *s) { free(s->re); free(s->im); s->re = s->im = NULL; }
static void sv_basis(sv *s, uint64_t k) { memset(s->re, 0, s->dim * sizeof(double)); memset(s->im, 0, s->dim * sizeof(double)); s->re[k] = 1.0; }
/* out = P in, P|i> = i^{popc(x & z)} (-1)^{popc(i & z)} |i ^ x> */
static void pauli_apply(uint64_t x, uint64_t z, const double *re, const double *im, double *ore, double *oim, size_t dim) {
    size_t i; const int ny = popc(x & z) & 3;
    for (i = 0; i < dim; ++i) {
        double r = re[i], m = im[i], t; int k;
        if (popc((uint64_t)i & z) & 1) { r = -r; m = -m; }
        for (k = 0; k < ny; ++k) { t = r; r = -m; m = t; }
        ore[i ^ x] = r; oim[i ^ x] = m;
    }
}
/* s = exp(-i a P) s = cos a s - i sin a P s */
static void sv_pexp(sv *s, uint64_t x, uint64_t z, double a) {
    double *pr = (double *)malloc(s->dim * sizeof(double)), *pi = (double *)malloc(s->dim * sizeof(double));
    const double c = cos(a), sn = sin(a); size_t i;
    pauli_apply(x, z, s->re, s->im, pr, pi, s->dim);
    for (i = 0; i < s->dim; ++i) { const double r = c * s->re[i] + sn * pi[i], m = c * s->im[i] - sn * pr[i]; s->re[i] = r; s->im[i] = m; }
    free(pr); free(pi);
}
static void sv_h(sv *s, int32_t q) {
    const size_t b = (size_t)1 << q; size_t i; const double h = 1.0 / sqrt(2.0);
    for (i = 0; i < s->dim; ++i) if (!(i & b)) {
        const double ar = s->re[i], ai = s->im[i], br = s->re[i | b], bi = s->im[i | b];
        s->re[i] = h * (ar + br); s->im[i] = h * (ai + bi); s->re[i | b] = h * (ar - br); s->im[i | b] = h * (ai - bi);
    }
}
static void sv_rot(sv *s, int32_t g, int32_t q, double th) {
    const uint64_t b = 1ULL << q;
    sv_pexp(s, g == HYQ_RZ ? 0 : b, g == HYQ_RX ? 0 : b, th / 2.0);
}
static void sv_cz(sv *s, int32_t a, int32_t b) { size_t i; for (i = 0; i < s->dim; ++i) if ((i >> a & 1) && (i >> b & 1)) { s->re[i] = -s->re[i]; s->im[i] = -s->im[i]; } }
static void sv_cx(sv *s, int32_t c, int32_t t) {
    size_t i; const size_t bc = (size_t)1 << c, bt = (size_t)1 << t;
    for (i = 0; i < s->dim; ++i) if ((i & bc) && !(i & bt)) { double r = s->re[i], m = s->im[i]; s->re[i] = s->re[i | bt]; s->im[i] = s->im[i | bt]; s->re[i | bt] = r; s->im[i | bt] = m; }
}

/* circuit state on the reference simulator */
static int state_of(const hyq_circuit *c, const double *theta, sv *out) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; size_t i; int rc;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.theta = theta; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    rq.id = g_req++; rq.nitems = 1; rq.items = &it;
    rc = g_be->run(g_be->self, &rq, &rp);
    if (rc < 0 || rp->results[0].status < 0) { printf("oracle error: %s\n", g_be->error(g_be->self)); return -1; }
    for (i = 0; i < out->dim; ++i) { out->re[i] = rp->results[0].state[2 * i]; out->im[i] = rp->results[0].state[2 * i + 1]; }
    return 0;
}
static sv run_oc(const hyq_owned_circuit *oc, const double *theta) {
    const hyq_circuit *c = hyq_owned_circuit_get(oc); sv s = sv_new(c->nqubits);
    if (state_of(c, theta, &s) < 0) { size_t i; for (i = 0; i < s.dim; ++i) s.re[i] = s.im[i] = NAN; }
    return s;
}
/* max |a_i - e^{i phi} b_i| after aligning the global phase by <b|a> */
static double aligned_err(const sv *a, const sv *b) {
    double r = 0.0, m = 0.0, nr, e = 0.0; size_t i;
    for (i = 0; i < a->dim; ++i) { r += b->re[i] * a->re[i] + b->im[i] * a->im[i]; m += b->re[i] * a->im[i] - b->im[i] * a->re[i]; }
    nr = hypot(r, m);
    if (!(nr > 0.0)) return HUGE_VAL;
    r /= nr; m /= nr;
    for (i = 0; i < a->dim; ++i) {
        const double br = r * b->re[i] - m * b->im[i], bi = r * b->im[i] + m * b->re[i];
        const double d = hypot(a->re[i] - br, a->im[i] - bi);
        if (!(d <= e)) e = d;
    }
    return e;
}
static double fid(const sv *a, const sv *b) {
    double r = 0.0, m = 0.0; size_t i;
    for (i = 0; i < a->dim; ++i) { r += a->re[i] * b->re[i] + a->im[i] * b->im[i]; m += a->re[i] * b->im[i] - a->im[i] * b->re[i]; }
    return r * r + m * m;
}

/* ================================================================== exp(t A) psi by Taylor series */
typedef void (*apply_fn)(const void *ctx, const double *re, const double *im, double *ore, double *oim, size_t dim);
static void expv(apply_fn A, const void *ctx, double t, double anorm, sv *s) {
    const int sub = 8 + (int)ceil(4.0 * fabs(t) * anorm);
    double *tr = (double *)malloc(s->dim * sizeof(double)), *ti = (double *)malloc(s->dim * sizeof(double));
    double *ur = (double *)malloc(s->dim * sizeof(double)), *ui = (double *)malloc(s->dim * sizeof(double));
    const double h = t / sub; int j, k; size_t i;
    for (j = 0; j < sub; ++j) {
        memcpy(tr, s->re, s->dim * sizeof(double)); memcpy(ti, s->im, s->dim * sizeof(double));
        for (k = 1; k <= 60; ++k) {
            double mx = 0.0;
            A(ctx, tr, ti, ur, ui, s->dim);
            for (i = 0; i < s->dim; ++i) { tr[i] = ur[i] * h / k; ti[i] = ui[i] * h / k; s->re[i] += tr[i]; s->im[i] += ti[i]; if (fabs(tr[i]) + fabs(ti[i]) > mx) mx = fabs(tr[i]) + fabs(ti[i]); }
            if (mx < 1e-20) break;
        }
    }
    free(tr); free(ti); free(ur); free(ui);
}
/* A = -i H for a Pauli sum */
static void apply_mih(const void *ctx, const double *re, const double *im, double *ore, double *oim, size_t dim) {
    const hyq_observable *H = (const hyq_observable *)ctx; size_t t, i;
    double *pr = (double *)malloc(dim * sizeof(double)), *pi = (double *)malloc(dim * sizeof(double));
    memset(ore, 0, dim * sizeof(double)); memset(oim, 0, dim * sizeof(double));
    for (t = 0; t < H->nterms; ++t) {
        pauli_apply(H->terms[t].x, H->terms[t].z, re, im, pr, pi, dim);
        for (i = 0; i < dim; ++i) { ore[i] += H->terms[t].coeff * pi[i]; oim[i] -= H->terms[t].coeff * pr[i]; }
    }
    free(pr); free(pi);
}

/* ================================================================== Jordan-Wigner fermion algebra */
typedef struct { int k; int m[4]; int dag[4]; double c; } fterm; /* c * (prod_t op_t) with op_0 leftmost */
typedef struct { fterm *t; size_t n, cap; } fsum;               /* generator G = sum c (T - T^dagger)    */
static void fs_push(fsum *s, int k, const int *m, const int *dag, double c) {
    int j;
    if (s->n == s->cap) { s->cap = s->cap ? 2 * s->cap : 64; s->t = (fterm *)realloc(s->t, s->cap * sizeof(fterm)); }
    s->t[s->n].k = k; s->t[s->n].c = c;
    for (j = 0; j < k; ++j) { s->t[s->n].m[j] = m[j]; s->t[s->n].dag[j] = dag[j]; }
    s->n++;
}
/* op string on a basis bitstring: returns the sign (0 if annihilated), *o the image */
static int fop_basis(const int *m, const int *dag, int k, int reverse_adjoint, uint64_t s, uint64_t *o) {
    int sign = 1, j;
    for (j = k - 1; j >= 0; --j) {
        const int t = reverse_adjoint ? k - 1 - j : j;
        const int mm = m[t], dd = reverse_adjoint ? !dag[t] : dag[t];
        const uint64_t b = 1ULL << mm;
        if (dd) { if (s & b) return 0; } else { if (!(s & b)) return 0; }
        if (popc(s & (b - 1)) & 1) sign = -sign;
        s ^= b;
    }
    *o = s;
    return sign;
}
static void apply_fgen(const void *ctx, const double *re, const double *im, double *ore, double *oim, size_t dim) {
    const fsum *G = (const fsum *)ctx; size_t t, i;
    memset(ore, 0, dim * sizeof(double)); memset(oim, 0, dim * sizeof(double));
    for (t = 0; t < G->n; ++t) for (i = 0; i < dim; ++i) {
        uint64_t o; int sg;
        if (re[i] == 0.0 && im[i] == 0.0) continue;
        sg = fop_basis(G->t[t].m, G->t[t].dag, G->t[t].k, 0, (uint64_t)i, &o);
        if (sg) { ore[o] += sg * G->t[t].c * re[i]; oim[o] += sg * G->t[t].c * im[i]; }
        sg = fop_basis(G->t[t].m, G->t[t].dag, G->t[t].k, 1, (uint64_t)i, &o);
        if (sg) { ore[o] -= sg * G->t[t].c * re[i]; oim[o] -= sg * G->t[t].c * im[i]; }
    }
}
static double fs_norm(const fsum *G) { double a = 0.0; size_t t; for (t = 0; t < G->n; ++t) a += 2.0 * fabs(G->t[t].c); return a; }
/* <S^2> and ||S^2 psi - <S^2> psi|| with S^2 = S_- S_+ + S_z (S_z + 1), interleaved spin order */
static void spin2(const sv *s, int nsp, double *mean, double *resid) {
    size_t i; int p, q;
    double *ar = (double *)calloc(s->dim, sizeof(double)), *ai = (double *)calloc(s->dim, sizeof(double));
    double *br = (double *)calloc(s->dim, sizeof(double)), *bi = (double *)calloc(s->dim, sizeof(double));
    double mr = 0.0, rr = 0.0;
    /* a = S_+ psi, S_+ = sum_p a+_{p alpha} a_{p beta} */
    for (i = 0; i < s->dim; ++i) for (p = 0; p < nsp; ++p) {
        int m[2], d[2]; uint64_t o; int sg;
        m[0] = 2 * p; d[0] = 1; m[1] = 2 * p + 1; d[1] = 0;
        sg = fop_basis(m, d, 2, 0, (uint64_t)i, &o);
        if (sg) { ar[o] += sg * s->re[i]; ai[o] += sg * s->im[i]; }
    }
    /* b = S_- a, S_- = sum_q a+_{q beta} a_{q alpha} */
    for (i = 0; i < s->dim; ++i) for (q = 0; q < nsp; ++q) {
        int m[2], d[2]; uint64_t o; int sg;
        m[0] = 2 * q + 1; d[0] = 1; m[1] = 2 * q; d[1] = 0;
        sg = fop_basis(m, d, 2, 0, (uint64_t)i, &o);
        if (sg) { br[o] += sg * ar[i]; bi[o] += sg * ai[i]; }
    }
    for (i = 0; i < s->dim; ++i) {
        uint64_t ev = 0, od = 0; int b; double sz;
        for (b = 0; b < s->n; ++b) if (i >> b & 1) { if (b & 1) ++od; else ++ev; }
        sz = 0.5 * ((double)ev - (double)od);
        br[i] += sz * (sz + 1.0) * s->re[i]; bi[i] += sz * (sz + 1.0) * s->im[i];
        mr += s->re[i] * br[i] + s->im[i] * bi[i];
    }
    for (i = 0; i < s->dim; ++i) { const double dr = br[i] - mr * s->re[i], di = bi[i] - mr * s->im[i]; rr += dr * dr + di * di; }
    *mean = mr; *resid = sqrt(rr);
    free(ar); free(ai); free(br); free(bi);
}
/* largest amplitude outside the sector (N_alpha, N_beta) under the given mode -> spin map */
static double sector_leak(const sv *s, uint64_t amask, int na, int nb) {
    size_t i; double w = 0.0;
    for (i = 0; i < s->dim; ++i) if (popc((uint64_t)i & amask) != na || popc((uint64_t)i & ~amask) != nb) { const double a = hypot(s->re[i], s->im[i]); if (a > w) w = a; }
    return w;
}

static void check_scrub(const hyq_circuit *c, const char *what) {
    size_t i; int ok = c->id > 0 && c->id <= UINT64_MAX - 3; int a;
    for (i = 0; i < c->nops && ok; ++i) for (a = 0; a < 3; ++a) {
        const hyq_angle g = c->ops[i].a[a];
        if (g.param < -1 || g.param >= c->nparams || !isfinite(g.shift) || !isfinite(g.scale)) ok = 0;
        if (g.param == -1 && g.scale != 0.0) ok = 0;
    }
    CHECK(ok, "%s: content id in range, unused slots param -1 / scale 0, finite angles", what);
}

/* ================================================================== gate 1: HEA / RY-CZ / NP fabrics */
static void test_hea(void) {
    hyq_hea_options o; hyq_owned_circuit *oc = NULL; int kinds[4] = {HYQ_ROT_RY, HYQ_ROT_RY_RZ, HYQ_ROT_RX_RZ, HYQ_ROT_U3}, ar[4] = {1, 2, 2, 3};
    int k, L, f, n, topo, ent; int32_t pr[6] = {0, 2, 3, 1, 2, 0};
    hyq_hea_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.layers == 1 && o.rot_kind == HYQ_ROT_RY_RZ && o.entangler_gate == HYQ_CX &&
          o.topology == HYQ_TOPO_LINEAR && o.final_rot_layer == 1 && o.npairs == 0 && !o.pairs, "hea defaults");
    for (k = 0; k < 4; ++k) for (L = 1; L <= 3; ++L) for (f = 0; f <= 1; ++f) for (n = 1; n <= 5; n += 2) {
        o.rot_kind = kinds[k]; o.layers = L; o.final_rot_layer = f;
        CHECK(hyq_ansatz_hea_nparams(n, &o) == (L + f) * n * ar[k], "hea nparams kind %d L %d f %d n %d", kinds[k], L, f, n);
        CHECK(hyq_ansatz_hea_new(n, &o, &oc) == HYQ_OK && hyq_owned_circuit_get(oc)->nparams == (L + f) * n * ar[k], "hea build");
        if (oc) check_scrub(hyq_owned_circuit_get(oc), "hea");
        hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    /* functional: RY_RZ / RX_RZ / RY with CX | CZ on every topology vs the oracle */
    for (k = 0; k < 3; ++k) for (topo = HYQ_TOPO_LINEAR; topo <= HYQ_TOPO_CUSTOM; ++topo) for (ent = 0; ent < 2; ++ent) {
        double th[64]; int32_t np, l, q, a, nq = 4; int64_t pi; sv ref, got; int32_t pairs[32]; int npp = 0;
        hyq_hea_options_init(&o); o.rot_kind = kinds[k]; o.layers = 2; o.topology = topo; o.entangler_gate = ent ? HYQ_CZ : HYQ_CX;
        if (topo == HYQ_TOPO_CUSTOM) { o.npairs = 3; o.pairs = pr; }
        np = hyq_ansatz_hea_nparams(nq, &o);
        for (a = 0; a < np; ++a) th[a] = srnd(PI);
        if (hyq_ansatz_hea_new(nq, &o, &oc) != HYQ_OK) { CHECK(0, "hea build topo %d", topo); continue; }
        switch (topo) {
        case HYQ_TOPO_LINEAR: for (q = 0; q + 1 < nq; ++q) { pairs[2 * npp] = q; pairs[2 * npp + 1] = q + 1; ++npp; } break;
        case HYQ_TOPO_RING: for (q = 0; q + 1 < nq; ++q) { pairs[2 * npp] = q; pairs[2 * npp + 1] = q + 1; ++npp; } pairs[2 * npp] = nq - 1; pairs[2 * npp + 1] = 0; ++npp; break;
        case HYQ_TOPO_BRICK: for (a = 0; a < 2; ++a) for (q = a; q + 1 < nq; q += 2) { pairs[2 * npp] = q; pairs[2 * npp + 1] = q + 1; ++npp; } break;
        case HYQ_TOPO_FULL: for (q = 0; q < nq; ++q) for (a = q + 1; a < nq; ++a) { pairs[2 * npp] = q; pairs[2 * npp + 1] = a; ++npp; } break;
        default: for (a = 0; a < 6; ++a) pairs[a] = pr[a]; npp = 3;
        }
        ref = sv_new(nq); pi = 0;
        for (l = 0; l <= o.layers; ++l) {
            for (q = 0; q < nq; ++q) {
                if (kinds[k] == HYQ_ROT_RY) sv_rot(&ref, HYQ_RY, q, th[pi++]);
                else { sv_rot(&ref, kinds[k] == HYQ_ROT_RY_RZ ? HYQ_RY : HYQ_RX, q, th[pi]); sv_rot(&ref, HYQ_RZ, q, th[pi + 1]); pi += 2; }
            }
            if (l < o.layers) for (a = 0; a < npp; ++a) { if (ent) sv_cz(&ref, pairs[2 * a], pairs[2 * a + 1]); else sv_cx(&ref, pairs[2 * a], pairs[2 * a + 1]); }
        }
        got = run_oc(oc, th);
        CHECK(pi == np && aligned_err(&got, &ref) < TOL, "hea state kind %d topo %d %s: err %.2e", kinds[k], topo, ent ? "CZ" : "CX", aligned_err(&got, &ref));
        sv_free(&ref); sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    /* argument errors */
    hyq_hea_options_init(&o);
    CHECK(hyq_ansatz_hea_new(4, &o, NULL) == HYQ_E_ARG, "hea NULL out");
    CHECK(hyq_ansatz_hea_new(0, &o, &oc) == HYQ_E_ARG && !oc, "hea n 0");
    CHECK(hyq_ansatz_hea_new(4, NULL, &oc) == HYQ_E_ARG, "hea NULL opts");
    o.rot_kind = 9; CHECK(hyq_ansatz_hea_new(4, &o, &oc) == HYQ_E_ARG, "hea bad rot"); hyq_hea_options_init(&o);
    o.entangler_gate = HYQ_H; CHECK(hyq_ansatz_hea_new(4, &o, &oc) == HYQ_E_ARG, "hea bad entangler"); hyq_hea_options_init(&o);
    o.layers = 0; CHECK(hyq_ansatz_hea_new(4, &o, &oc) == HYQ_E_ARG && hyq_ansatz_hea_nparams(4, &o) < 0, "hea layers 0"); hyq_hea_options_init(&o);
    o.topology = HYQ_TOPO_CUSTOM; CHECK(hyq_ansatz_hea_new(4, &o, &oc) == HYQ_E_ARG, "hea custom without pairs");
    { int32_t bad[2] = {1, 1}; o.npairs = 1; o.pairs = bad; CHECK(hyq_ansatz_hea_new(4, &o, &oc) == HYQ_E_ARG, "hea custom self pair"); }
    { int32_t bad[2] = {1, 4}; o.npairs = 1; o.pairs = bad; CHECK(hyq_ansatz_hea_new(4, &o, &oc) == HYQ_E_ARG, "hea custom out of range"); }
    hyq_hea_options_init(&o); o.struct_size = 8; CHECK(hyq_ansatz_hea_new(4, &o, &oc) == HYQ_E_ARG, "hea struct_size");
    /* ECR entangler builds (count only) and ids are content hashes */
    hyq_hea_options_init(&o); o.entangler_gate = HYQ_ECR;
    { hyq_owned_circuit *a = NULL, *b = NULL;
      CHECK(hyq_ansatz_hea_new(3, &o, &a) == HYQ_OK && hyq_ansatz_hea_new(3, &o, &b) == HYQ_OK && hyq_owned_circuit_get(a)->id == hyq_owned_circuit_get(b)->id, "hea ECR: equal content -> equal id");
      hyq_owned_circuit_destroy(b); b = NULL; o.layers = 2;
      CHECK(hyq_ansatz_hea_new(3, &o, &b) == HYQ_OK && hyq_owned_circuit_get(a)->id != hyq_owned_circuit_get(b)->id, "hea: different content -> different id");
      hyq_owned_circuit_destroy(a); hyq_owned_circuit_destroy(b); }
}

static void test_ry_cz(void) {
    int32_t n; hyq_owned_circuit *oc = NULL;
    CHECK(hyq_ansatz_ry_cz_default_bonds(1) == 0 && hyq_ansatz_ry_cz_default_bonds(2) == 1 && hyq_ansatz_ry_cz_default_bonds(3) == 4 &&
          hyq_ansatz_ry_cz_default_bonds(4) == 9 && hyq_ansatz_ry_cz_default_bonds(5) == 18, "ry_cz default bonds (vqls: 4 on 3Q, 9 on 4Q)");
    for (n = 1; n <= 5; ++n) {
        const int32_t B = hyq_ansatz_ry_cz_default_bonds(n); double th[64]; int32_t a, placed, par, q; sv ref, got;
        const uint64_t init = n >= 3 ? 5ULL : 1ULL;
        if (hyq_ansatz_ry_cz_new(n, 0, init, &oc) != HYQ_OK) { CHECK(0, "ry_cz build n %d", n); continue; }
        CHECK(hyq_owned_circuit_get(oc)->nparams == n + 2 * B, "ry_cz nparams n + 2B");
        for (a = 0; a < n + 2 * B; ++a) th[a] = srnd(PI);
        ref = sv_new(n); sv_basis(&ref, init);
        for (q = 0; q < n; ++q) sv_rot(&ref, HYQ_RY, q, th[q]);
        for (placed = 0, par = 0; placed < B; par ^= 1)
            for (q = par; q < n - 1 && placed < B; q += 2, ++placed) { sv_cz(&ref, q, q + 1); sv_rot(&ref, HYQ_RY, q, th[n + 2 * placed]); sv_rot(&ref, HYQ_RY, q + 1, th[n + 2 * placed + 1]); }
        got = run_oc(oc, th);
        CHECK(aligned_err(&got, &ref) < TOL, "ry_cz state n %d err %.2e", n, aligned_err(&got, &ref));
        check_scrub(hyq_owned_circuit_get(oc), "ry_cz");
        sv_free(&ref); sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    CHECK(hyq_ansatz_ry_cz_new(1, 1, 0, &oc) == HYQ_E_ARG, "ry_cz bonds on 1 qubit");
    CHECK(hyq_ansatz_ry_cz_new(3, -1, 0, &oc) == HYQ_E_ARG && !oc, "ry_cz nbonds < 0 refused (0 selects the default)");
    if (hyq_ansatz_ry_cz_new(3, 2, 0, &oc) == HYQ_OK) { CHECK(hyq_owned_circuit_get(oc)->nparams == 7, "ry_cz explicit nbonds 2: 3 + 4 params"); hyq_owned_circuit_destroy(oc); oc = NULL; }
    CHECK(hyq_ansatz_ry_cz_new(3, 2, 8, &oc) == HYQ_E_ARG, "ry_cz init out of range");
    CHECK(hyq_ansatz_ry_cz_new(0, 0, 0, &oc) == HYQ_E_ARG && !oc, "ry_cz n 0");
}

static void test_np_fabric(void) {
    hyq_owned_circuit *oc = NULL; int32_t n, L, a, rep;
    CHECK(hyq_ansatz_np_fabric_nparams(5, HYQ_NP_QUBIT_GIVENS, 2) == 8 && hyq_ansatz_np_fabric_nparams(8, HYQ_NP_SPIN_ADAPTED_QNP, 3) == 18, "np fabric nparams");
    CHECK(hyq_ansatz_np_fabric_nparams(1, HYQ_NP_QUBIT_GIVENS, 1) < 0 && hyq_ansatz_np_fabric_nparams(6 - 1, HYQ_NP_SPIN_ADAPTED_QNP, 1) < 0 &&
          hyq_ansatz_np_fabric_nparams(2, HYQ_NP_SPIN_ADAPTED_QNP, 1) < 0 && hyq_ansatz_np_fabric_nparams(4, 7, 1) < 0 && hyq_ansatz_np_fabric_nparams(4, 1, 0) < 0, "np fabric bad args");
    /* Givens: N conserved for random parameters on every weight; single-parameter gate == documented Pauli form */
    for (n = 2; n <= 6; ++n) for (L = 1; L <= 3; ++L) for (rep = 0; rep < 3; ++rep) {
        const int32_t np = hyq_ansatz_np_fabric_nparams(n, HYQ_NP_QUBIT_GIVENS, L); double th[64]; uint64_t init = rnd() & ((1ULL << n) - 1); sv got;
        for (a = 0; a < np; ++a) th[a] = srnd(PI);
        if (hyq_ansatz_np_fabric_new(n, HYQ_NP_QUBIT_GIVENS, L, init, &oc) != HYQ_OK) { CHECK(0, "givens build"); continue; }
        got = run_oc(oc, th);
        CHECK(sector_leak(&got, (1ULL << n) - 1, popc(init), 0) < TOL, "givens N conserved n %d L %d init %llx leak %.2e", n, L, (unsigned long long)init, sector_leak(&got, (1ULL << n) - 1, popc(init), 0));
        sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    n = 5;
    if (hyq_ansatz_np_fabric_new(n, HYQ_NP_QUBIT_GIVENS, 1, 0x5, &oc) == HYQ_OK) {
        int32_t bonds[8], nb = 0, par, q;
        for (par = 0; par < 2; ++par) for (q = par; q + 1 < n; q += 2) { bonds[nb++] = q; }
        for (a = 0; a < nb; ++a) {
            double th[8] = {0}; sv ref = sv_new(n), got; const int32_t qq = bonds[a]; const uint64_t bq = 1ULL << qq, bq1 = 1ULL << (qq + 1);
            th[a] = 0.83; sv_basis(&ref, 0x5);
            sv_pexp(&ref, bq | bq1, bq1, 0.83 / 4.0);  /* exp(-i (t/4) X_q Y_{q+1}) */
            sv_pexp(&ref, bq | bq1, bq, -0.83 / 4.0);  /* exp(+i (t/4) Y_q X_{q+1}) */
            got = run_oc(oc, th);
            CHECK(aligned_err(&got, &ref) < TOL && fid(&got, &ref) > 0.0, "givens param %d (bond %d) == documented Pauli form: err %.2e", a, qq, aligned_err(&got, &ref));
            sv_free(&ref); sv_free(&got);
        }
        hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    /* QNP: N_alpha, N_beta, S^2 conserved (singlet, high-spin, open-shell and occupied interior wires) */
    {
        const uint64_t inits[6] = {0x0C, 0x33, 0x05, 0x24, 0x3C, 0x81};
        int ii;
        for (n = 4; n <= 8; n += 2) for (ii = 0; ii < 6; ++ii) for (L = 1; L <= 3; L += 2) {
            const uint64_t init = inits[ii] & ((1ULL << n) - 1); const int32_t np = hyq_ansatz_np_fabric_nparams(n, HYQ_NP_SPIN_ADAPTED_QNP, L);
            double th[64], m0, r0, m1, r1; sv got, ref; uint64_t am = 0; int b;
            for (b = 0; b < n; b += 2) am |= 1ULL << b;
            for (a = 0; a < np; ++a) th[a] = srnd(PI);
            if (hyq_ansatz_np_fabric_new(n, HYQ_NP_SPIN_ADAPTED_QNP, L, init, &oc) != HYQ_OK) { CHECK(0, "qnp build"); continue; }
            got = run_oc(oc, th); ref = sv_new(n); sv_basis(&ref, init);
            spin2(&ref, n / 2, &m0, &r0); spin2(&got, n / 2, &m1, &r1);
            CHECK(sector_leak(&got, am, popc(init & am), popc(init & ~am)) < TOL, "qnp (Na, Nb) conserved n %d init %llx", n, (unsigned long long)init);
            CHECK(fabs(m1 - m0) < TOL, "qnp <S^2> conserved n %d init %llx: %.15g vs %.15g", n, (unsigned long long)init, m1, m0);
            if (r0 < 1e-15) CHECK(r1 < TOL, "qnp S^2 eigenstate stays an eigenstate n %d init %llx (resid %.2e)", n, (unsigned long long)init, r1);
            sv_free(&got); sv_free(&ref); hyq_owned_circuit_destroy(oc); oc = NULL;
        }
    }
    /* QNP single-parameter gates == the documented fermionic exponentials (JW signs from the occupation algebra) */
    n = 8;
    if (hyq_ansatz_np_fabric_new(n, HYQ_NP_SPIN_ADAPTED_QNP, 1, 0x0F, &oc) == HYQ_OK) {
        const int32_t ms[3] = {0, 2, 1}; int g, which; const uint64_t inits2[3] = {0x0F, 0x33, 0x3C};
        for (g = 0; g < 3; ++g) for (which = 0; which < 2; ++which) {
            int ii;
            for (ii = 0; ii < 3; ++ii) {
                double th[8] = {0}; fsum G = {NULL, 0, 0}; sv ref = sv_new(n), got; const int32_t w0 = 2 * ms[g];
                th[2 * g + which] = 0.91;
                if (which == 0) { int m[4] = {w0 + 2, w0 + 3, w0 + 1, w0}, d[4] = {1, 1, 0, 0}; fs_push(&G, 4, m, d, 0.5); }
                else { int m[2] = {w0 + 2, w0}, d[2] = {1, 0}, m2[2] = {w0 + 3, w0 + 1}; fs_push(&G, 2, m, d, 0.5); fs_push(&G, 2, m2, d, 0.5); }
                sv_basis(&ref, inits2[ii]); expv(apply_fgen, &G, 0.91, fs_norm(&G), &ref);
                /* the circuit starts from 0x0F; rebuild on the other references */
                if (ii > 0) { hyq_owned_circuit *o2 = NULL; if (hyq_ansatz_np_fabric_new(n, HYQ_NP_SPIN_ADAPTED_QNP, 1, inits2[ii], &o2) == HYQ_OK) { got = run_oc(o2, th); hyq_owned_circuit_destroy(o2); } else got = sv_new(n); }
                else got = run_oc(oc, th);
                CHECK(aligned_err(&got, &ref) < TOL, "qnp gate %d %s init %llx == fermionic exp: err %.2e", g, which ? "hopping" : "pair exchange", (unsigned long long)inits2[ii], aligned_err(&got, &ref));
                sv_free(&ref); sv_free(&got); free(G.t);
            }
        }
        hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    CHECK(hyq_ansatz_np_fabric_new(4, HYQ_NP_QUBIT_GIVENS, 1, 16, &oc) == HYQ_E_ARG, "np init out of range");
    CHECK(hyq_ansatz_np_fabric_new(4, HYQ_NP_QUBIT_GIVENS, 1, 0, NULL) == HYQ_E_ARG, "np NULL out");
}

/* ================================================================== gate 2: UCCSD */
typedef struct { int M, Oa, Ob, order, variant; } ucc_case;
static int amode(const ucc_case *u, int k) { return u->order == HYQ_SPIN_INTERLEAVED ? 2 * k : k; }
static int bmode(const ucc_case *u, int k) { return u->order == HYQ_SPIN_INTERLEAVED ? 2 * k + 1 : u->M + k; }
static long cnk2(long a) { return a * (a - 1) / 2; }
/* fermionic generator for parameter vector theta, built from the header's statement (G = sum theta_k (T_k - T_k^dag)) */
static int ucc_gen(const ucc_case *u, const double *th, fsum *G) {
    int p = 0, i, j, a, b, s;
    const int M = u->M;
    if (u->variant == HYQ_UCCSD_SPIN_CONSERVING) {
        for (s = 0; s < 2; ++s) { const int O = s ? u->Ob : u->Oa;
            for (i = 0; i < O; ++i) for (a = O; a < M; ++a) { int m[2], d[2] = {1, 0}; m[0] = s ? bmode(u, a) : amode(u, a); m[1] = s ? bmode(u, i) : amode(u, i); fs_push(G, 2, m, d, th[p++]); } }
        for (s = 0; s < 2; ++s) { const int O = s ? u->Ob : u->Oa;
            for (i = 0; i < O; ++i) for (j = i + 1; j < O; ++j) for (a = O; a < M; ++a) for (b = a + 1; b < M; ++b) {
                int m[4], d[4] = {1, 1, 0, 0};
                m[0] = s ? bmode(u, a) : amode(u, a); m[1] = s ? bmode(u, b) : amode(u, b); m[2] = s ? bmode(u, j) : amode(u, j); m[3] = s ? bmode(u, i) : amode(u, i);
                fs_push(G, 4, m, d, th[p++]);
            } }
        for (i = 0; i < u->Oa; ++i) for (a = u->Oa; a < M; ++a) for (j = 0; j < u->Ob; ++j) for (b = u->Ob; b < M; ++b) {
            int m[4], d[4] = {1, 1, 0, 0};
            m[0] = amode(u, a); m[1] = bmode(u, b); m[2] = bmode(u, j); m[3] = amode(u, i);
            fs_push(G, 4, m, d, th[p++]);
        }
    } else { /* OpenFermion uccsd_singlet_generator packing */
        const int O = u->Oa, V = M - O, OV = O * V; int k, l, sa, sb;
        for (k = 0; k < OV; ++k) { const int va = O + k / O, oi = k % O;
            for (s = 0; s < 2; ++s) { int m[2], d[2] = {1, 0}; m[0] = s ? bmode(u, va) : amode(u, va); m[1] = s ? bmode(u, oi) : amode(u, oi); fs_push(G, 2, m, d, th[k]); } }
        for (k = 0; k < OV; ++k) { const int va = O + k / O, oi = k % O;
            for (s = 0; s < 2; ++s) { int m[4], d[4] = {1, 0, 1, 0};
                m[0] = s ? bmode(u, va) : amode(u, va); m[1] = s ? bmode(u, oi) : amode(u, oi); m[2] = s ? amode(u, va) : bmode(u, va); m[3] = s ? amode(u, oi) : bmode(u, oi);
                fs_push(G, 4, m, d, th[OV + k]); } }
        p = 2 * OV;
        for (k = 0; k < OV; ++k) for (l = k + 1; l < OV; ++l) {
            const int v1 = O + k / O, o1 = k % O, v2 = O + l / O, o2 = l % O;
            for (sa = 0; sa < 2; ++sa) for (sb = 0; sb < 2; ++sb) {
                int m[4], d[4] = {1, 0, 1, 0};
                m[0] = sa ? bmode(u, v1) : amode(u, v1); m[1] = sa ? bmode(u, o1) : amode(u, o1); m[2] = sb ? bmode(u, v2) : amode(u, v2); m[3] = sb ? bmode(u, o2) : amode(u, o2);
                if (m[0] == m[2] || m[1] == m[3]) continue;
                fs_push(G, 4, m, d, th[p]);
            }
            ++p;
        }
    }
    return p;
}
static uint64_t ucc_ref(const ucc_case *u) { uint64_t r = 0; int k; for (k = 0; k < u->Oa; ++k) r |= 1ULL << amode(u, k); for (k = 0; k < u->Ob; ++k) r |= 1ULL << bmode(u, k); return r; }
static uint64_t ucc_amask(const ucc_case *u) { uint64_t r = 0; int k; for (k = 0; k < u->M; ++k) r |= 1ULL << amode(u, k); return r; }

static void test_uccsd(void) {
    const int sizes[4][3] = {{4, 1, 1}, {6, 1, 1}, {6, 2, 1}, {8, 2, 2}};
    int si, ord, var; hyq_uccsd_options o; hyq_owned_circuit *oc = NULL;
    hyq_uccsd_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.spin_order == HYQ_SPIN_INTERLEAVED && o.variant == HYQ_UCCSD_SPIN_CONSERVING && o.trotter_steps == 1 && o.trotter_order == 1 && o.hf_override == 0, "uccsd defaults");
    for (si = 0; si < 4; ++si) for (ord = 1; ord <= 2; ++ord) for (var = 1; var <= 2; ++var) {
        ucc_case u; long OaVa, ObVb, want; int32_t np, k; double th[256]; fsum G = {NULL, 0, 0}; sv ref, got;
        u.M = sizes[si][0] / 2; u.Oa = sizes[si][1]; u.Ob = sizes[si][2]; u.order = ord; u.variant = var;
        hyq_uccsd_options_init(&o); o.n_modes = sizes[si][0]; o.n_alpha = u.Oa; o.n_beta = u.Ob; o.spin_order = ord; o.variant = var;
        OaVa = (long)u.Oa * (u.M - u.Oa); ObVb = (long)u.Ob * (u.M - u.Ob);
        if (var == HYQ_UCCSD_SINGLET && u.Oa != u.Ob) { CHECK(hyq_ansatz_uccsd_nparams(&o) < 0 && hyq_ansatz_uccsd_new(&o, &oc) == HYQ_E_ARG, "singlet needs Oa == Ob"); continue; }
        want = var == HYQ_UCCSD_SPIN_CONSERVING ? OaVa + ObVb + cnk2(u.Oa) * cnk2(u.M - u.Oa) + cnk2(u.Ob) * cnk2(u.M - u.Ob) + OaVa * ObVb : 2 * OaVa + cnk2(OaVa);
        np = hyq_ansatz_uccsd_nparams(&o);
        CHECK(np == want, "uccsd nparams (%d,%d,%d) order %d variant %d: %d vs %ld", sizes[si][0], u.Oa, u.Ob, ord, var, np, want);
        if (np != want || hyq_ansatz_uccsd_new(&o, &oc) != HYQ_OK) { CHECK(0, "uccsd build"); continue; }
        CHECK(hyq_owned_circuit_get(oc)->nparams == np && hyq_owned_circuit_get(oc)->nqubits == o.n_modes, "uccsd circuit shape");
        check_scrub(hyq_owned_circuit_get(oc), "uccsd");
        /* each parameter alone: exp(theta (T_e - T_e^dag)) excitation by excitation in the documented order (one
           exponential per parameter except SINGLET t2_2, whose non-commuting spin combinations are split) */
        { int ok = 1; double worst = 0.0;
          for (k = 0; k < np; ++k) {
              memset(th, 0, sizeof(th)); th[k] = 0.77;
              G.n = 0; ucc_gen(&u, th, &G);
              ref = sv_new(o.n_modes); sv_basis(&ref, ucc_ref(&u));
              { size_t e; for (e = 0; e < G.n; ++e) if (G.t[e].c != 0.0) { fsum one; one.t = &G.t[e]; one.n = 1; one.cap = 1; expv(apply_fgen, &one, 1.0, fs_norm(&one), &ref); } }
              got = run_oc(oc, th);
              if (!(aligned_err(&got, &ref) < TOL)) { ok = 0; if (aligned_err(&got, &ref) > worst || worst != worst) worst = aligned_err(&got, &ref); printf("  uccsd (%d,%d,%d) o%d v%d param %d err %.2e\n", sizes[si][0], u.Oa, u.Ob, ord, var, k, aligned_err(&got, &ref)); }
              sv_free(&ref); sv_free(&got);
          }
          CHECK(ok, "uccsd (%d,%d,%d) order %d variant %d: every single-parameter exponential exact (worst %.2e)", sizes[si][0], u.Oa, u.Ob, ord, var, worst); }
        /* random parameters: (N_alpha, N_beta) conserved */
        for (k = 0; k < np; ++k) th[k] = srnd(1.0);
        got = run_oc(oc, th);
        CHECK(sector_leak(&got, ucc_amask(&u), u.Oa, u.Ob) < TOL, "uccsd (Na, Nb) conserved (%d,%d,%d) o%d v%d", sizes[si][0], u.Oa, u.Ob, ord, var);
        sv_free(&got);
        /* singlet: <S^2> -> 0 in the Trotter limit (order 2), spin contamination only from the t2_2 split */
        if (var == HYQ_UCCSD_SINGLET && ord == HYQ_SPIN_INTERLEAVED) {
            double m1 = HUGE_VAL, m2 = HUGE_VAL, r; hyq_owned_circuit *o2 = NULL; int st;
            for (st = 0; st < 2; ++st) {
                o.trotter_order = 2; o.trotter_steps = st ? 64 : 1;
                if (hyq_ansatz_uccsd_new(&o, &o2) == HYQ_OK) { got = run_oc(o2, th); spin2(&got, u.M, st ? &m2 : &m1, &r); sv_free(&got); hyq_owned_circuit_destroy(o2); o2 = NULL; }
            }
            o.trotter_order = 1; o.trotter_steps = 1;
            CHECK(fabs(m2) < 1e-4 && (fabs(m2) < 1e-15 || fabs(m2) < fabs(m1)), "singlet UCCSD <S^2> -> 0 with Trotter steps (%d,%d,%d): r=1 %.2e, r=64 %.2e", sizes[si][0], u.Oa, u.Ob, m1, m2);
        }
        hyq_owned_circuit_destroy(oc); oc = NULL; free(G.t);
    }
    /* Trotter convergence to expm(sum theta (T - T^dag)) at n_modes = 4 and 6: order 1 ~ 1/r, order 2 ~ 1/r^2 */
    for (si = 0; si < 2; ++si) for (var = 1; var <= 2; ++var) for (ord = 1; ord <= 2; ++ord) {
        ucc_case u; double th[64], e[4]; int32_t np, k, to, ri; fsum G = {NULL, 0, 0}; sv ref;
        u.M = sizes[si][0] / 2; u.Oa = 1; u.Ob = 1; u.order = HYQ_SPIN_INTERLEAVED; u.variant = var;
        hyq_uccsd_options_init(&o); o.n_modes = sizes[si][0]; o.n_alpha = 1; o.n_beta = 1; o.variant = var;
        np = hyq_ansatz_uccsd_nparams(&o);
        for (k = 0; k < np; ++k) th[k] = 0.25 + 0.2 * urand();
        ucc_gen(&u, th, &G);
        ref = sv_new(o.n_modes); sv_basis(&ref, ucc_ref(&u)); expv(apply_fgen, &G, 1.0, fs_norm(&G), &ref);
        to = ord;
        for (ri = 0; ri < 4; ++ri) {
            sv got;
            o.trotter_order = to; o.trotter_steps = 2 << ri;
            if (hyq_ansatz_uccsd_new(&o, &oc) != HYQ_OK) { e[ri] = NAN; continue; }
            got = run_oc(oc, th); e[ri] = aligned_err(&got, &ref);
            sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL;
        }
        if (to == 1) CHECK(e[3] < e[2] && e[2] < e[1] && e[1] / e[2] > 1.6 && e[1] / e[2] < 2.5 && e[2] / e[3] > 1.6 && e[2] / e[3] < 2.5,
                           "uccsd order 1 Trotter error ~1/r (n_modes %d variant %d): %.2e %.2e %.2e %.2e", o.n_modes, var, e[0], e[1], e[2], e[3]);
        else CHECK(e[3] < e[2] && e[1] / e[2] > 3.2 && e[1] / e[2] < 4.8 && e[2] / e[3] > 3.2 && e[2] / e[3] < 4.8,
                   "uccsd order 2 Trotter error ~1/r^2 (n_modes %d variant %d): %.2e %.2e %.2e %.2e", o.n_modes, var, e[0], e[1], e[2], e[3]);
        sv_free(&ref); free(G.t);
    }
    /* hf_override and argument errors */
    hyq_uccsd_options_init(&o); o.n_modes = 4; o.n_alpha = 1; o.n_beta = 1; o.hf_override = 0x6; /* alpha_1 (2) + beta_0 (1) */
    if (hyq_ansatz_uccsd_new(&o, &oc) == HYQ_OK) { double th[8] = {0}; sv got = run_oc(oc, th); CHECK(fabs(got.re[6]) > 1.0 - 1e-15 || fabs(got.im[6]) > 1.0 - 1e-15, "hf_override reference"); sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL; }
    else CHECK(0, "hf_override build");
    o.hf_override = 0x5; CHECK(hyq_ansatz_uccsd_new(&o, &oc) == HYQ_E_ARG, "hf_override with the wrong (Na, Nb) rejected (two alpha)");
    hyq_uccsd_options_init(&o); o.n_modes = 5; o.n_alpha = 1; o.n_beta = 1; CHECK(hyq_ansatz_uccsd_new(&o, &oc) == HYQ_E_ARG, "odd n_modes");
    o.n_modes = 4; o.n_alpha = 3; CHECK(hyq_ansatz_uccsd_new(&o, &oc) == HYQ_E_ARG, "n_alpha > n_spatial");
    o.n_alpha = 1; o.trotter_order = 3; CHECK(hyq_ansatz_uccsd_new(&o, &oc) == HYQ_E_ARG, "trotter_order 3");
    o.trotter_order = 1; o.trotter_steps = 0; CHECK(hyq_ansatz_uccsd_new(&o, &oc) == HYQ_E_ARG, "trotter_steps 0");
    o.trotter_steps = 1; o.spin_order = 3; CHECK(hyq_ansatz_uccsd_new(&o, &oc) == HYQ_E_ARG, "spin_order 3");
    o.spin_order = 1; CHECK(hyq_ansatz_uccsd_new(NULL, &oc) == HYQ_E_ARG && hyq_ansatz_uccsd_new(&o, NULL) == HYQ_E_ARG, "uccsd NULL");
    o.n_alpha = 2; o.n_beta = 2;
    CHECK(hyq_ansatz_uccsd_nparams(&o) == 0 && hyq_ansatz_uccsd_new(&o, &oc) == HYQ_OK && hyq_owned_circuit_get(oc)->nparams == 0, "uccsd with no excitations: valid 0-parameter reference circuit");
    hyq_owned_circuit_destroy(oc); oc = NULL;
}

/* ================================================================== gate 3: feature maps + kernels */
static void fm_oracle(const hyq_fmap_spec *s, const double *x, const double *tr, sv *out) {
    const int32_t n = s->nqubits, d = s->nfeatures; int32_t pairs[256], npr = 0, q, a, r, topo;
    topo = s->entanglement ? s->entanglement : (s->kind == HYQ_FMAP_REUPLOAD ? HYQ_TOPO_LINEAR : HYQ_TOPO_FULL);
    if (n >= 2) switch (topo) {
    case HYQ_TOPO_LINEAR: for (q = 0; q + 1 < n; ++q) { pairs[2 * npr] = q; pairs[2 * npr + 1] = q + 1; ++npr; } break;
    case HYQ_TOPO_RING: for (q = 0; q + 1 < n; ++q) { pairs[2 * npr] = q; pairs[2 * npr + 1] = q + 1; ++npr; } if (n >= 3) { pairs[2 * npr] = n - 1; pairs[2 * npr + 1] = 0; ++npr; } break;
    default: for (q = 0; q < n; ++q) for (a = q + 1; a < n; ++a) { pairs[2 * npr] = q; pairs[2 * npr + 1] = a; ++npr; }
    }
    sv_basis(out, 0);
    if (s->kind == HYQ_FMAP_ANGLE) { for (q = 0; q < n; ++q) sv_rot(out, s->rot_gate, q, x[q]); return; }
    if (s->kind == HYQ_FMAP_REUPLOAD) {
        for (r = 0; r < s->reps; ++r) {
            for (q = 0; q < n; ++q) {
                const double w = s->weights ? s->weights[r * n + q] : 1.0;
                sv_rot(out, HYQ_RY, q, w * x[(r * n + q) % d]);
                if (s->trainable) { sv_rot(out, HYQ_RY, q, tr[2 * (r * n + q)]); sv_rot(out, HYQ_RZ, q, tr[2 * (r * n + q) + 1]); }
            }
            if (n >= 2) for (a = 0; a < npr; ++a) sv_cz(out, pairs[2 * a], pairs[2 * a + 1]);
        }
        return;
    }
    for (r = 0; r < s->reps; ++r) {
        for (q = 0; q < n; ++q) sv_h(out, q);
        if (s->kind == HYQ_FMAP_PAULI) {
            const char *p = s->paulis ? s->paulis : "Z,ZZ";
            while (*p) {
                char t[3] = {0, 0, 0}; int len = 0;
                while (*p == ',' || *p == ' ') ++p;
                while (*p && *p != ',' && len < 2) t[len++] = *p++;
                while (*p && *p != ',') ++p;
                if (len == 1) for (q = 0; q < n; ++q) { const uint64_t b = 1ULL << q; sv_pexp(out, t[0] != 'Z' ? b : 0, t[0] != 'X' ? b : 0, x[q]); }
                else if (len == 2) for (a = 0; a < npr; ++a) {
                    const uint64_t b0 = 1ULL << pairs[2 * a], b1 = 1ULL << pairs[2 * a + 1];
                    const double ph = (PI - x[pairs[2 * a]]) * (PI - x[pairs[2 * a + 1]]);
                    sv_pexp(out, (t[0] != 'Z' ? b0 : 0) | (t[1] != 'Z' ? b1 : 0), (t[0] != 'X' ? b0 : 0) | (t[1] != 'X' ? b1 : 0), ph);
                }
            }
        } else {
            for (q = 0; q < n; ++q) sv_pexp(out, 0, 1ULL << q, x[q]);
            for (a = 0; a < npr; ++a) {
                const int32_t j = pairs[2 * a], k = pairs[2 * a + 1];
                const double ph = s->kind == HYQ_FMAP_ZZ ? (PI - x[j]) * (PI - x[k]) : x[j] * x[k];
                sv_pexp(out, 0, (1ULL << j) | (1ULL << k), ph);
            }
        }
    }
}

static void test_fmaps(void) {
    hyq_fmap_spec s; hyq_owned_circuit *oc = NULL; int kind, ent, rep, rg;
    const char *paulis[4] = {NULL, "Z,ZZ", "X,YZ", "Y, XX ,ZY"};
    hyq_fmap_spec_init(&s);
    CHECK(s.struct_size == sizeof(s) && s.reps == 1 && s.rot_gate == HYQ_RY && s.entanglement == 0 && s.trainable == 0 && !s.weights && !s.paulis, "fmap defaults");
    for (kind = HYQ_FMAP_ANGLE; kind <= HYQ_FMAP_PAULI; ++kind) for (ent = 0; ent <= 2; ++ent) for (rep = 0; rep < 4; ++rep) {
        double xr[8], xe[64], th[128], w[32]; int32_t d = 3, n = 3, npar, ne, q; sv ref, got; size_t k;
        hyq_fmap_spec_init(&s); s.kind = kind;
        if (kind == HYQ_FMAP_ANGLE) { if (ent) continue; rg = rep % 3; s.rot_gate = rg == 0 ? HYQ_RX : rg == 1 ? HYQ_RY : HYQ_RZ; if (rep == 3) continue; }
        if (kind == HYQ_FMAP_REUPLOAD) { n = 2 + rep % 2; d = 3; s.reps = 1 + rep; s.trainable = rep >= 2; if (rep & 1) { for (k = 0; k < 32; ++k) w[k] = srnd(2.0); s.weights = w; } }
        else if (kind != HYQ_FMAP_ANGLE) { s.reps = 1 + rep % 2; n = d = 3 + (rep >= 2); }
        if (kind == HYQ_FMAP_PAULI) s.paulis = paulis[rep];
        s.entanglement = ent == 0 ? 0 : ent == 1 ? HYQ_TOPO_LINEAR : HYQ_TOPO_RING;
        s.nqubits = n; s.nfeatures = d;
        for (q = 0; q < d; ++q) xr[q] = srnd(PI);
        ne = hyq_fmap_nfeatures_expanded(&s); npar = hyq_fmap_nparams(&s);
        CHECK(ne == d + hyq_fmap_npairs(&s) && npar == ne + (s.trainable ? 2 * s.reps * n : 0), "fmap widths kind %d", kind);
        if (ne < 0 || hyq_fmap_expand_features(&s, xr, 1, (size_t)d, xe) != HYQ_OK) { CHECK(0, "fmap expand kind %d", kind); continue; }
        for (q = 0; q < d; ++q) CHECK(xe[q] == xr[q], "expander copies the raw row");
        memcpy(th, xe, (size_t)ne * sizeof(double));
        for (q = ne; q < npar; ++q) th[q] = srnd(PI);
        if (hyq_fmap_new(&s, &oc) != HYQ_OK) { CHECK(0, "fmap build kind %d ent %d rep %d", kind, ent, rep); continue; }
        CHECK(hyq_owned_circuit_get(oc)->nparams == npar && hyq_owned_circuit_get(oc)->nqubits == n, "fmap circuit shape");
        check_scrub(hyq_owned_circuit_get(oc), "fmap");
        ref = sv_new(n); fm_oracle(&s, xr, th + ne, &ref); got = run_oc(oc, th);
        CHECK(aligned_err(&got, &ref) < TOL, "fmap kind %d ent %d rep %d (%s) == oracle: err %.2e", kind, ent, rep, kind == HYQ_FMAP_PAULI && s.paulis ? s.paulis : "-", aligned_err(&got, &ref));
        sv_free(&ref); sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    /* pair features: ZZ / PAULI (pi - a)(pi - b), IQP a b, in topology order, for several rows */
    { double X[6] = {0.1, -0.7, 1.3, 2.0, 0.4, -1.1}, Y[2 * 6]; int i;
      hyq_fmap_spec_init(&s); s.kind = HYQ_FMAP_IQP; s.nqubits = 3; s.nfeatures = 3;
      CHECK(hyq_fmap_npairs(&s) == 3 && hyq_fmap_expand_features(&s, X, 2, 3, Y) == HYQ_OK, "iqp expand");
      for (i = 0; i < 2; ++i) CHECK(Y[6 * i + 3] == X[3 * i] * X[3 * i + 1] && Y[6 * i + 4] == X[3 * i] * X[3 * i + 2] && Y[6 * i + 5] == X[3 * i + 1] * X[3 * i + 2], "iqp pair features row %d", i);
      s.kind = HYQ_FMAP_ZZ; s.entanglement = HYQ_TOPO_RING;
      CHECK(hyq_fmap_expand_features(&s, X, 2, 3, Y) == HYQ_OK && Y[5] == (PI - X[2]) * (PI - X[0]), "zz ring pair (2, 0)");
      s.kind = HYQ_FMAP_PAULI; s.paulis = "X,Y"; s.entanglement = 0; CHECK(hyq_fmap_npairs(&s) == 0 && hyq_fmap_nparams(&s) == 3, "pauli 1-letter only: no pairs");
      s.paulis = "Q"; CHECK(hyq_fmap_nparams(&s) < 0 && hyq_fmap_new(&s, &oc) == HYQ_E_ARG, "bad pauli template");
      s.paulis = "XYZ"; CHECK(hyq_fmap_new(&s, &oc) == HYQ_E_ARG, "3-letter template refused");
      s.paulis = ""; CHECK(hyq_fmap_new(&s, &oc) == HYQ_E_ARG, "empty template list refused");
      hyq_fmap_spec_init(&s); s.kind = HYQ_FMAP_ZZ; s.nqubits = 3; s.nfeatures = 2; CHECK(hyq_fmap_new(&s, &oc) == HYQ_E_ARG, "zz needs nqubits == nfeatures");
      s.nfeatures = 3; s.reps = 0; CHECK(hyq_fmap_new(&s, &oc) == HYQ_E_ARG, "reps 0");
      s.reps = 1; s.kind = 9; CHECK(hyq_fmap_new(&s, &oc) == HYQ_E_ARG, "bad kind");
      s.kind = HYQ_FMAP_ANGLE; s.rot_gate = HYQ_CX; CHECK(hyq_fmap_new(&s, &oc) == HYQ_E_ARG, "angle rot_gate CX refused");
      s.rot_gate = HYQ_RY; X[1] = NAN; CHECK(hyq_fmap_expand_features(&s, X, 2, 3, Y) == HYQ_E_NUMERIC || hyq_fmap_expand_features(&s, X, 2, 3, Y) == HYQ_E_ARG, "expander rejects NaN");
      X[1] = 0.0; CHECK(hyq_fmap_expand_features(&s, X, 2, 4, Y) == HYQ_E_ARG, "expander d mismatch"); }
}

/* exact kernels from oracle states */
typedef struct { int N, n; sv *st; } kset;
static kset kset_make(const hyq_fmap_spec *s, const double *Xraw, int N) {
    kset k; int i;
    k.N = N; k.n = s->nqubits; k.st = (sv *)malloc((size_t)N * sizeof(sv));
    for (i = 0; i < N; ++i) { k.st[i] = sv_new(s->nqubits); fm_oracle(s, Xraw + (size_t)i * s->nfeatures, NULL, &k.st[i]); }
    return k;
}
static void kset_free(kset *k) { int i; for (i = 0; i < k->N; ++i) sv_free(&k->st[i]); free(k->st); }
/* per-qubit Bloch vectors and per-pair 2-RDMs (Frobenius features) */
static void bloch(const sv *s, int q, double *r) {
    size_t i; const size_t b = (size_t)1 << q; double xr = 0, yr = 0, z = 0;
    for (i = 0; i < s->dim; ++i) {
        const double p = s->re[i] * s->re[i] + s->im[i] * s->im[i];
        z += (i & b) ? -p : p;
        if (!(i & b)) { /* <i|rho|i^b> contributions: rho_01 = sum psi_0 psi_1^* */
            const double ar = s->re[i], ai = s->im[i], cr = s->re[i | b], ci = s->im[i | b];
            xr += 2.0 * (ar * cr + ai * ci);           /* 2 Re(psi_0^* psi_1) */
            yr += 2.0 * (ar * ci - ai * cr);           /* 2 Im(psi_0^* psi_1) */
        }
    }
    r[0] = xr; r[1] = yr; r[2] = z;
}
static void rdm2(const sv *s, int q, int p, double *f32) {
    size_t i; int a, c;
    memset(f32, 0, 32 * sizeof(double));
    for (i = 0; i < s->dim; ++i) {
        const int ia = (int)((i >> q) & 1) | (int)(((i >> p) & 1) << 1);
        for (a = 0; a < 4; ++a) {
            size_t j = i & ~(((size_t)1 << q) | ((size_t)1 << p)); (void)c;
            j |= (size_t)(a & 1) << q; j |= (size_t)((a >> 1) & 1) << p;
            /* rho[ia][a] += psi_i psi_j^* */
            f32[2 * (ia * 4 + a)] += s->re[i] * s->re[j] + s->im[i] * s->im[j];
            f32[2 * (ia * 4 + a) + 1] += s->im[i] * s->re[j] - s->re[i] * s->im[j];
        }
    }
}
static double kexact(const kset *k, int mode, int i, int j, double gamma, int order) {
    if (mode <= HYQ_QKERNEL_EXT_SWAP_TEST) return fid(&k->st[i], &k->st[j]);
    {
        double d2 = 0.0; int q, p, f;
        if (order == 1) for (q = 0; q < k->n; ++q) { double a[3], b[3]; bloch(&k->st[i], q, a); bloch(&k->st[j], q, b); for (f = 0; f < 3; ++f) d2 += 0.5 * (a[f] - b[f]) * (a[f] - b[f]); }
        else for (q = 0; q < k->n; ++q) for (p = q + 1; p < k->n; ++p) { double a[32], b[32]; rdm2(&k->st[i], q, p, a); rdm2(&k->st[j], q, p, b); for (f = 0; f < 32; ++f) d2 += (a[f] - b[f]) * (a[f] - b[f]); }
        return exp(-gamma * d2);
    }
}
static int run_kernel(const hyq_circuit *fm, const double *Xe, int N, int nf, const double *y, const hyq_qkernel_ext_options *o, hyq_backend *be, double *vals, size_t *nv, double *err) {
    hyq_alg *a = hyq_qkernel_ext_new(fm, Xe, (size_t)N, (size_t)nf, y, o); hyq_report rep; int rc; size_t i;
    if (!a) return -99;
    rc = hyq_run(a, be, NULL, NULL);
    if (rc == HYQ_OK) rc = a->report(a->self, &rep);
    else printf("  kernel run rc %d: %s\n", rc, a->error(a->self));
    if (rc == HYQ_OK) { *nv = rep.nvalues; for (i = 0; i < rep.nvalues; ++i) vals[i] = rep.values[i]; if (err) *err = rep.error; }
    a->destroy(a->self);
    return rc;
}

static void test_qkernel_ext(void) {
    hyq_fmap_spec s; hyq_owned_circuit *oc = NULL; kset ks; int mode, N = 5, i, j, n = 3; double Xr[64], Xe[128], vals[1024]; size_t nv = 0; hyq_qkernel_ext_options o;
    hyq_qkernel_ext_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.task_kind == HYQ_KERNEL_TASK_GRAM_ONLY && o.clip_psd == 1 && o.fidelity_copies == 1 && o.rdm_order == 1 && o.mom_k == 1 &&
          o.rbf_gamma == 1.0 && o.reg_lambda == 1e-3 && o.n_snapshots == 1000 && o.shadow_reps == 1 && o.seed == 1 && o.shots_per_entry == 0, "qkernel_ext defaults");
    hyq_fmap_spec_init(&s); s.kind = HYQ_FMAP_ZZ; s.nqubits = n; s.nfeatures = n; s.entanglement = HYQ_TOPO_LINEAR;
    for (i = 0; i < N * n; ++i) Xr[i] = srnd(1.5);
    hyq_fmap_expand_features(&s, Xr, (size_t)N, (size_t)n, Xe);
    if (hyq_fmap_new(&s, &oc) != HYQ_OK) { CHECK(0, "fm build"); return; }
    ks = kset_make(&s, Xr, N);
    /* six modes vs the exact Gram (noiseless, exact items) */
    for (mode = HYQ_QKERNEL_EXT_ADJOINT; mode <= HYQ_QKERNEL_EXT_PQK_EXACT; ++mode) {
        int nd; double worst = 0.0;
        for (nd = 0; nd <= (mode == HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP); ++nd) {
            hyq_qkernel_ext_options_init(&o); o.mode = mode; o.clip_psd = 0; o.normalize_diagonal = nd; o.rbf_gamma = 0.7;
            if (run_kernel(hyq_owned_circuit_get(oc), Xe, N, hyq_fmap_nparams(&s), NULL, &o, g_be, vals, &nv, NULL) != HYQ_OK || nv != (size_t)(N * N)) { CHECK(0, "kernel mode %d run", mode); continue; }
            worst = 0.0;
            for (i = 0; i < N; ++i) for (j = 0; j < N; ++j) { const double d = fabs(vals[i * N + j] - kexact(&ks, mode, i, j, 0.7, 1)); if (!(d <= worst)) worst = d; }
            CHECK(worst < 1e-12, "qkernel_ext mode %d (normalize %d) == exact Gram: max err %.2e", mode, nd, worst);
        }
    }
    /* ADJOINT: fidelity_copies, shots, EXACT_STATE path on 11 qubits (product-state closed form) */
    hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_ADJOINT; o.clip_psd = 0; o.fidelity_copies = 3;
    if (run_kernel(hyq_owned_circuit_get(oc), Xe, N, hyq_fmap_nparams(&s), NULL, &o, g_be, vals, &nv, NULL) == HYQ_OK) {
        double worst = 0.0; for (i = 0; i < N; ++i) for (j = 0; j < N; ++j) { const double d = fabs(vals[i * N + j] - pow(kexact(&ks, 1, i, j, 0, 1), 3)); if (d > worst) worst = d; }
        CHECK(worst < 1e-12, "adjoint fidelity_copies 3 == F^3 (%.2e)", worst);
    } else CHECK(0, "adjoint copies run");
    o.fidelity_copies = 1; o.shots_per_entry = 20000;
    if (run_kernel(hyq_owned_circuit_get(oc), Xe, N, hyq_fmap_nparams(&s), NULL, &o, g_be, vals, &nv, NULL) == HYQ_OK) {
        int ok = 1; for (i = 0; i < N; ++i) for (j = 0; j < N; ++j) { const double F = kexact(&ks, 1, i, j, 0, 1), sd = sqrt(F * (1 - F) / 20000.0) + 1e-9; if (i != j && fabs(vals[i * N + j] - F) > 5 * sd) ok = 0; if (i == j && vals[i * N + j] != 1.0) ok = 0; }
        CHECK(ok, "adjoint COUNTS key-0 frequency within 5 sigma (diagonal exactly 1)");
    } else CHECK(0, "adjoint shots run");
    { hyq_fmap_spec s11; hyq_owned_circuit *o11 = NULL; double X11[3 * 11]; int q;
      hyq_fmap_spec_init(&s11); s11.kind = HYQ_FMAP_ANGLE; s11.nqubits = 11; s11.nfeatures = 11;
      for (i = 0; i < 33; ++i) X11[i] = srnd(PI);
      hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_ADJOINT; o.clip_psd = 0;
      if (hyq_fmap_new(&s11, &o11) == HYQ_OK && run_kernel(hyq_owned_circuit_get(o11), X11, 3, 11, NULL, &o, g_be, vals, &nv, NULL) == HYQ_OK) {
          double worst = 0.0;
          for (i = 0; i < 3; ++i) for (j = 0; j < 3; ++j) { double F = 1.0; for (q = 0; q < 11; ++q) { const double c = cos(0.5 * (X11[i * 11 + q] - X11[j * 11 + q])); F *= c * c; } if (fabs(vals[i * 3 + j] - F) > worst) worst = fabs(vals[i * 3 + j] - F); }
          CHECK(worst < 1e-12, "adjoint EXACT_STATE path (11 qubits) == prod cos^2 (%.2e)", worst);
      } else CHECK(0, "adjoint 11q run");
      hyq_owned_circuit_destroy(o11); }
    /* PQK_SHADOW converges to PQK_EXACT (rdm 1 and 2): error shrinks ~ 1/sqrt(S) */
    { int ord; for (ord = 1; ord <= 2; ++ord) { double e[2]; int si; size_t S[2] = {200, 6400};
        for (si = 0; si < 2; ++si) {
            hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_PQK_SHADOW; o.clip_psd = 0; o.rdm_order = ord; o.rbf_gamma = 0.3; o.n_snapshots = S[si]; o.seed = 11;
            e[si] = HUGE_VAL;
            if (run_kernel(hyq_owned_circuit_get(oc), Xe, N, hyq_fmap_nparams(&s), NULL, &o, g_be, vals, &nv, NULL) == HYQ_OK) {
                e[si] = 0.0; for (i = 0; i < N; ++i) for (j = 0; j < N; ++j) { const double d = fabs(vals[i * N + j] - kexact(&ks, 5, i, j, 0.3, ord)); if (d > e[si]) e[si] = d; }
            }
        }
        CHECK(e[1] < 0.6 * e[0] && e[1] < (ord == 1 ? 0.05 : 0.15), "pqk_shadow rdm %d converges to pqk_exact: max err S=200 %.3g, S=6400 %.3g", ord, e[0], e[1]);
        CHECK(vals[0] == 1.0, "pqk_shadow diagonal exactly 1"); } }
    /* HELSTROM decision values: f(x~) = sum_m w_m y_m F^nc */
    { double y[5] = {1, -1, 1, -1, 1}, w[3] = {0.5, 0.3, 0.2}; int nc;
      for (nc = 1; nc <= 2; ++nc) {
          hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_HELSTROM; o.task_kind = HYQ_KERNEL_TASK_HELSTROM; o.fidelity_copies = nc; o.n_train = 3; o.sample_weights = w;
          if (run_kernel(hyq_owned_circuit_get(oc), Xe, N, hyq_fmap_nparams(&s), y, &o, g_be, vals, &nv, NULL) == HYQ_OK && nv == 2) {
              double worst = 0.0; int t, m;
              for (t = 0; t < 2; ++t) { double f = 0.0; for (m = 0; m < 3; ++m) f += w[m] * y[m] * pow(kexact(&ks, 1, m, 3 + t, 0, 1), nc); if (fabs(vals[t] - f) > worst) worst = fabs(vals[t] - f); }
              CHECK(worst < 1e-12, "helstrom n_c %d decision values == sum w y F^nc (%.2e)", nc, worst);
          } else CHECK(0, "helstrom run n_c %d (nv %zu)", nc, nv);
      } }
    /* KRR on the ADJOINT Gram: predictions == K_tm (K_mm + lambda I)^-1 y (small dense solve here) */
    { double y[5] = {0.3, -0.2, 0.8, 0.0, 0.0}, A[9], rhs[3], al[3]; int M = 3, r, c, k2;
      hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_ADJOINT; o.task_kind = HYQ_KERNEL_TASK_KRR; o.n_train = 3; o.reg_lambda = 1e-2; o.clip_psd = 0;
      if (run_kernel(hyq_owned_circuit_get(oc), Xe, N, hyq_fmap_nparams(&s), y, &o, g_be, vals, &nv, NULL) == HYQ_OK && nv == 2) {
          for (r = 0; r < M; ++r) { for (c = 0; c < M; ++c) A[r * 3 + c] = kexact(&ks, 1, r, c, 0, 1) + (r == c ? 1e-2 : 0.0); rhs[r] = y[r]; }
          for (k2 = 0; k2 < M; ++k2) for (r = k2 + 1; r < M; ++r) { const double f = A[r * 3 + k2] / A[k2 * 3 + k2]; for (c = k2; c < M; ++c) A[r * 3 + c] -= f * A[k2 * 3 + c]; rhs[r] -= f * rhs[k2]; }
          for (r = M - 1; r >= 0; --r) { double t = rhs[r]; for (c = r + 1; c < M; ++c) t -= A[r * 3 + c] * al[c]; al[r] = t / A[r * 3 + r]; }
          { double worst = 0.0; int t; for (t = 0; t < 2; ++t) { double p = 0.0; for (c = 0; c < M; ++c) p += kexact(&ks, 1, 3 + t, c, 0, 1) * al[c]; if (fabs(p - vals[t]) > worst) worst = fabs(p - vals[t]); }
            CHECK(worst < 1e-9, "krr predictions == K_tm (K + lambda I)^-1 y (%.2e)", worst); }
      } else CHECK(0, "krr run"); }
    /* argument errors */
    hyq_qkernel_ext_options_init(&o);
    CHECK(hyq_qkernel_ext_new(NULL, Xe, (size_t)N, 6, NULL, &o) == NULL, "NULL fm");
    CHECK(hyq_qkernel_ext_new(hyq_owned_circuit_get(oc), Xe, (size_t)N, 4, NULL, &o) == NULL, "nf != nparams");
    o.mode = 0; CHECK(hyq_qkernel_ext_new(hyq_owned_circuit_get(oc), Xe, (size_t)N, 5, NULL, &o) == NULL, "mode 0");
    o.mode = HYQ_QKERNEL_EXT_ADJOINT; o.normalize_diagonal = 1; CHECK(hyq_qkernel_ext_new(hyq_owned_circuit_get(oc), Xe, (size_t)N, 5, NULL, &o) == NULL, "normalize on ADJOINT refused");
    o.normalize_diagonal = 0; o.task_kind = HYQ_KERNEL_TASK_HELSTROM; CHECK(hyq_qkernel_ext_new(hyq_owned_circuit_get(oc), Xe, (size_t)N, 5, NULL, &o) == NULL, "HELSTROM task on ADJOINT refused");
    o.task_kind = HYQ_KERNEL_TASK_SVM; o.n_train = 3; { double yb[5] = {1, 0.5, 1, 1, 1}; CHECK(hyq_qkernel_ext_new(hyq_owned_circuit_get(oc), Xe, (size_t)N, 5, yb, &o) == NULL, "SVM labels must be +-1"); }
    hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_PQK_EXACT; o.rdm_order = 2; CHECK(hyq_qkernel_ext_new(hyq_owned_circuit_get(oc), Xe, (size_t)N, 5, NULL, &o) == NULL, "PQK_EXACT rdm 2 refused");
    o.rdm_order = 1; o.rbf_gamma = -1.0; CHECK(hyq_qkernel_ext_new(hyq_owned_circuit_get(oc), Xe, (size_t)N, 5, NULL, &o) == NULL, "gamma < 0");
    hyq_qkernel_ext_options_init(&o); o.struct_size = 4; CHECK(hyq_qkernel_ext_new(hyq_owned_circuit_get(oc), Xe, (size_t)N, 5, NULL, &o) == NULL, "struct_size");
    hyq_qkernel_ext_options_init(&o); Xe[2] = NAN; CHECK(hyq_qkernel_ext_new(hyq_owned_circuit_get(oc), Xe, (size_t)N, 5, NULL, &o) == NULL, "NaN feature");
    kset_free(&ks); hyq_owned_circuit_destroy(oc);
}

/* ================================================================== gate 4: helpers, QAOA, VQLS */
static void test_prep(void) {
    int32_t n, rep, cx; hyq_owned_circuit *oc = NULL;
    for (n = 1; n <= 5; ++n) for (cx = 0; cx <= 1; ++cx) for (rep = 0; rep < 6; ++rep) {
        const size_t dim = (size_t)1 << n; double v[64], nrm = 0.0; size_t k; sv tgt = sv_new(n), got; double F;
        for (k = 0; k < dim; ++k) {
            double re = srnd(1.0), im = cx ? srnd(1.0) : 0.0;
            if (rep == 4 && k % 3) re = im = 0.0;            /* sparse: zero moduli in the tree */
            if (rep == 5) { re = (k == dim - 1) ? (cx ? 0.0 : -2.0) : 0.0; im = (k == dim - 1 && cx) ? -1.5 : 0.0; } /* single basis state with a phase */
            if (cx) { v[2 * k] = re; v[2 * k + 1] = im; } else v[k] = re;
            tgt.re[k] = re; tgt.im[k] = im; nrm += re * re + im * im;
        }
        for (k = 0; k < dim; ++k) { tgt.re[k] /= sqrt(nrm); tgt.im[k] /= sqrt(nrm); }
        if (hyq_prep_amplitudes_new(n, v, cx, &oc) != HYQ_OK) { CHECK(0, "prep build n %d", n); sv_free(&tgt); continue; }
        CHECK(hyq_owned_circuit_get(oc)->nparams == 0, "prep is constant");
        check_scrub(hyq_owned_circuit_get(oc), "prep");
        got = run_oc(oc, NULL); F = fid(&got, &tgt);
        CHECK(fabs(1.0 - F) < TOL && aligned_err(&got, &tgt) < 1e-12, "prep_amplitudes n %d %s rep %d: |1 - F| %.2e", n, cx ? "complex" : "real", rep, fabs(1.0 - F));
        sv_free(&tgt); sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    { double z[4] = {0, 0, 0, 0}, bad[4] = {1, NAN, 0, 0};
      CHECK(hyq_prep_amplitudes_new(2, z, 0, &oc) == HYQ_E_NUMERIC || hyq_prep_amplitudes_new(2, z, 0, &oc) == HYQ_E_ARG, "zero vector refused");
      CHECK(hyq_prep_amplitudes_new(2, bad, 0, &oc) != HYQ_OK, "NaN amplitude refused");
      CHECK(hyq_prep_amplitudes_new(17, z, 0, &oc) == HYQ_E_ARG && hyq_prep_amplitudes_new(0, z, 0, &oc) == HYQ_E_ARG, "prep n range");
      CHECK(hyq_prep_amplitudes_new(2, z, 2, &oc) == HYQ_E_ARG, "prep is_complex 2");
      CHECK(hyq_prep_amplitudes_new(2, NULL, 0, &oc) == HYQ_E_ARG && hyq_prep_amplitudes_new(2, bad, 0, NULL) == HYQ_E_ARG, "prep NULL"); }
    if (hyq_prep_bitstring_new(5, 0x13, &oc) == HYQ_OK) { sv got = run_oc(oc, NULL); CHECK(hypot(got.re[0x13], got.im[0x13]) > 1.0 - 1e-15, "prep_bitstring"); sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL; }
    else CHECK(0, "prep_bitstring build");
    CHECK(hyq_prep_bitstring_new(3, 8, &oc) == HYQ_E_ARG && hyq_prep_bitstring_new(0, 0, &oc) == HYQ_E_ARG, "prep_bitstring range");
}

static void test_trotter(void) {
    hyq_pauli t[6]; hyq_observable H; double e1[4], e2[4]; int r, ord; hyq_owned_circuit *oc = NULL; sv ref, init;
    t[0].x = 0x3; t[0].z = 0x0; t[0].coeff = 0.7;   /* X0 X1 */
    t[1].x = 0x0; t[1].z = 0x6; t[1].coeff = -0.4;  /* Z1 Z2 */
    t[2].x = 0x4; t[2].z = 0x4; t[2].coeff = 0.5;   /* Y2    */
    t[3].x = 0x1; t[3].z = 0x0; t[3].coeff = 0.3;   /* X0    */
    t[4].x = 0x0; t[4].z = 0x0; t[4].coeff = 1.9;   /* identity: global phase, skipped */
    t[5].x = 0x5; t[5].z = 0x1; t[5].coeff = -0.6; /* Y0 X2 */
    H.nterms = 6; H.terms = t;
    /* initial state: a fixed prep so the Trotter error is generic */
    init = sv_new(3); { int q; for (q = 0; q < 3; ++q) sv_rot(&init, HYQ_RY, q, 0.4 + 0.3 * q); }
    ref = sv_new(3); memcpy(ref.re, init.re, 8 * sizeof(double)); memcpy(ref.im, init.im, 8 * sizeof(double));
    expv(apply_mih, &H, 1.0, 4.4, &ref);
    for (ord = 1; ord <= 2; ++ord) for (r = 0; r < 4; ++r) {
        const int steps = 4 << r; hyq_owned_circuit *pre = NULL; double ang[3]; int q;
        (void)pre; (void)ang;
        if (hyq_trotter_circuit_new(3, &H, 1.0 / steps, steps, ord, &oc) != HYQ_OK) { CHECK(0, "trotter build"); continue; }
        {   /* run prep + trotter: state of the trotter circuit applied to init = apply it to |0> after RY by building a joined circuit */
            const hyq_circuit *c = hyq_owned_circuit_get(oc); hyq_op *ops = (hyq_op *)malloc((c->nops + 3) * sizeof(hyq_op)); hyq_circuit j; sv got = sv_new(3);
            for (q = 0; q < 3; ++q) { memset(&ops[q], 0, sizeof(hyq_op)); ops[q].gate = HYQ_RY; ops[q].q[0] = q; ops[q].a[0].param = -1; ops[q].a[1].param = -1; ops[q].a[2].param = -1; ops[q].a[0].shift = 0.4 + 0.3 * q; }
            memcpy(ops + 3, c->ops, c->nops * sizeof(hyq_op));
            j = *c; j.id = c->id ^ 0x77ULL; j.nops = c->nops + 3; j.ops = ops;
            state_of(&j, NULL, &got);
            if (ord == 1) e1[r] = aligned_err(&got, &ref); else e2[r] = aligned_err(&got, &ref);
            sv_free(&got); free(ops);
        }
        hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    CHECK(e1[1] / e1[2] > 1.7 && e1[1] / e1[2] < 2.3 && e1[2] / e1[3] > 1.7 && e1[2] / e1[3] < 2.3, "trotter order 1 error O(dt): %.2e %.2e %.2e %.2e", e1[0], e1[1], e1[2], e1[3]);
    CHECK(e2[1] / e2[2] > 3.5 && e2[1] / e2[2] < 4.5 && e2[2] / e2[3] > 3.5 && e2[2] / e2[3] < 4.5, "trotter order 2 error O(dt^2): %.2e %.2e %.2e %.2e", e2[0], e2[1], e2[2], e2[3]);
    /* commuting H: one step is exact */
    { hyq_pauli c2[2]; hyq_observable Hc; sv got, rf;
      c2[0].x = 0; c2[0].z = 0x3; c2[0].coeff = 0.9; c2[1].x = 0; c2[1].z = 0x4; c2[1].coeff = -0.35; Hc.nterms = 2; Hc.terms = c2;
      if (hyq_trotter_circuit_new(3, &Hc, 0.8, 1, 1, &oc) == HYQ_OK) {
          int q; rf = sv_new(3); for (q = 0; q < 3; ++q) sv_h(&rf, q);
          expv(apply_mih, &Hc, 0.8, 1.25, &rf);
          { hyq_op ops[64]; const hyq_circuit *c = hyq_owned_circuit_get(oc); hyq_circuit j; size_t k;
            for (q = 0; q < 3; ++q) { memset(&ops[q], 0, sizeof(hyq_op)); ops[q].gate = HYQ_H; ops[q].q[0] = q; ops[q].a[0].param = ops[q].a[1].param = ops[q].a[2].param = -1; }
            for (k = 0; k < c->nops && k < 60; ++k) ops[3 + k] = c->ops[k];
            j = *c; j.id = c->id ^ 0x99ULL; j.nops = c->nops + 3; j.ops = ops; got = sv_new(3); state_of(&j, NULL, &got); }
          CHECK(aligned_err(&got, &rf) < TOL, "commuting trotter exact (%.2e)", aligned_err(&got, &rf));
          sv_free(&got); sv_free(&rf); hyq_owned_circuit_destroy(oc); oc = NULL;
      } else CHECK(0, "commuting trotter build"); }
    CHECK(hyq_trotter_circuit_new(3, &H, 0.1, 0, 1, &oc) == HYQ_E_ARG && hyq_trotter_circuit_new(3, &H, 0.1, 1, 3, &oc) == HYQ_E_ARG && hyq_trotter_circuit_new(3, &H, NAN, 1, 1, &oc) != HYQ_OK, "trotter args");
    t[0].x = 0x8; CHECK(hyq_trotter_circuit_new(3, &H, 0.1, 1, 1, &oc) == HYQ_E_ARG, "trotter term out of range");
    sv_free(&ref); sv_free(&init);
}

static void test_qaoa_ansatz(void) {
    hyq_pauli t[3]; hyq_observable C; hyq_qaoa_ansatz_options o; hyq_owned_circuit *oc = NULL; double cs[4] = {0.1, 0.5, 0.93, 0.0}; int q;
    t[0].x = 0; t[0].z = 0x3; t[0].coeff = 0.5; t[1].x = 0; t[1].z = 0x6; t[1].coeff = -0.8; t[2].x = 0; t[2].z = 0x8; t[2].coeff = 0.3;
    C.nterms = 3; C.terms = t;
    hyq_qaoa_ansatz_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.depth_p == 1 && o.mixer_kind == HYQ_QAOA_ANSATZ_MIXER_X, "qaoa ansatz defaults");
    /* warm start at gamma = beta = 0: P(q = 1) = c*_q exactly */
    o.mixer_kind = HYQ_QAOA_ANSATZ_MIXER_WARM_START; o.warm_c_star = cs; o.depth_p = 2;
    if (hyq_ansatz_qaoa_new(4, &C, &o, &oc) == HYQ_OK) {
        double th[4] = {0, 0, 0, 0}; sv got = run_oc(oc, th); size_t i; double worst = 0.0;
        CHECK(hyq_owned_circuit_get(oc)->nparams == 4, "qaoa nparams 2p");
        for (q = 0; q < 4; ++q) { double p1 = 0.0; for (i = 0; i < got.dim; ++i) if (i >> q & 1) p1 += got.re[i] * got.re[i] + got.im[i] * got.im[i]; if (fabs(p1 - cs[q]) > worst) worst = fabs(p1 - cs[q]); }
        CHECK(worst < TOL, "warm-start QAOA at zero parameters: P(q = 1) = c*_q (%.2e)", worst);
        sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL;
    } else CHECK(0, "warm start build");
    /* X mixer p = 1 vs the oracle */
    hyq_qaoa_ansatz_options_init(&o);
    if (hyq_ansatz_qaoa_new(4, &C, &o, &oc) == HYQ_OK) {
        double th[2] = {0.37, -0.81}; sv got = run_oc(oc, th), ref = sv_new(4); size_t k;
        for (q = 0; q < 4; ++q) sv_h(&ref, q);
        for (k = 0; k < 3; ++k) sv_pexp(&ref, 0, t[k].z, th[0] * t[k].coeff);
        for (q = 0; q < 4; ++q) sv_rot(&ref, HYQ_RX, q, 2.0 * th[1]);
        CHECK(aligned_err(&got, &ref) < TOL, "qaoa X mixer == oracle (%.2e)", aligned_err(&got, &ref));
        sv_free(&got); sv_free(&ref); hyq_owned_circuit_destroy(oc); oc = NULL;
    } else CHECK(0, "qaoa X build");
    /* XY ring: Hamming weight conserved */
    o.mixer_kind = HYQ_QAOA_ANSATZ_MIXER_XY_RING; o.init_bitstring = 0x5; o.depth_p = 3;
    if (hyq_ansatz_qaoa_new(4, &C, &o, &oc) == HYQ_OK) {
        double th[6]; sv got; for (q = 0; q < 6; ++q) th[q] = srnd(PI);
        got = run_oc(oc, th);
        CHECK(sector_leak(&got, 0xF, 2, 0) < TOL, "xy-ring mixer conserves the Hamming weight");
        sv_free(&got); hyq_owned_circuit_destroy(oc); oc = NULL;
    } else CHECK(0, "xy ring build");
    o.mixer_kind = HYQ_QAOA_ANSATZ_MIXER_XY_CUSTOM; o.npairs = 0; CHECK(hyq_ansatz_qaoa_new(4, &C, &o, &oc) == HYQ_E_ARG, "xy custom without pairs");
    o.mixer_kind = HYQ_QAOA_ANSATZ_MIXER_WARM_START; cs[0] = 1.5; o.warm_c_star = cs; CHECK(hyq_ansatz_qaoa_new(4, &C, &o, &oc) == HYQ_E_ARG, "warm c* > 1");
    o.mixer_kind = 9; CHECK(hyq_ansatz_qaoa_new(4, &C, &o, &oc) == HYQ_E_ARG, "bad mixer");
}

static void test_vqls_ansatz(void) {
    /* 3Q system: diagonally dominant symmetric 8 x 8 */
    double A[64], b[8], xs[8]; size_t rp[9]; int32_t ci[64]; double val[64]; hyq_csr csr; int i, j, k = 0;
    hyq_vqls_options vo; hyq_hea_options ho; hyq_owned_circuit *oc = NULL; hyq_alg *a; hyq_report rep; int rc;
    for (i = 0; i < 8; ++i) for (j = 0; j < 8; ++j) A[i * 8 + j] = (i == j) ? 3.0 + 0.25 * i : (abs(i - j) == 1 ? 0.4 : (abs(i - j) == 4 ? -0.3 : 0.0));
    for (i = 0; i < 8; ++i) b[i] = 1.0 + 0.2 * i - 0.05 * i * i;
    for (i = 0; i < 8; ++i) { rp[i] = (size_t)k; for (j = 0; j < 8; ++j) if (A[i * 8 + j] != 0.0) { ci[k] = j; val[k] = A[i * 8 + j]; ++k; } }
    rp[8] = (size_t)k; csr.nrows = csr.ncols = 8; csr.row_ptr = rp; csr.col_ind = ci; csr.values = val;
    (void)xs;
    hyq_vqls_options_init(&vo); vo.refine_passes = 3; vo.max_iters = 60;
    hyq_hea_options_init(&ho); ho.rot_kind = HYQ_ROT_RY; ho.entangler_gate = HYQ_CX; ho.layers = 3;
    if (hyq_ansatz_hea_new(3, &ho, &oc) != HYQ_OK) { CHECK(0, "vqls hea build"); return; }
    a = hyq_vqls_ansatz_new(&csr, b, hyq_owned_circuit_get(oc), &vo);
    CHECK(a != NULL, "hyq_vqls_ansatz_new accepts a real HEA (RY + CX)");
    if (a) {
        rc = hyq_run(a, g_be, NULL, NULL);
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) CHECK(rep.nvalues == 8 && rep.error < 1e-6, "vqls on an HEA ansatz solves the 3Q system: rel. residual %.2e", rep.error);
        else CHECK(0, "vqls hea run rc %d: %s", rc, a->error(a->self));
        a->destroy(a->self);
    }
    hyq_owned_circuit_destroy(oc); oc = NULL;
    /* refusals: complex gates, reused parameters, wrong width */
    hyq_hea_options_init(&ho); ho.rot_kind = HYQ_ROT_RY_RZ;
    if (hyq_ansatz_hea_new(3, &ho, &oc) == HYQ_OK) { CHECK(hyq_vqls_ansatz_new(&csr, b, hyq_owned_circuit_get(oc), &vo) == NULL, "vqls refuses RZ (complex amplitudes)"); hyq_owned_circuit_destroy(oc); oc = NULL; }
    hyq_hea_options_init(&ho); ho.rot_kind = HYQ_ROT_RY;
    if (hyq_ansatz_hea_new(4, &ho, &oc) == HYQ_OK) { CHECK(hyq_vqls_ansatz_new(&csr, b, hyq_owned_circuit_get(oc), &vo) == NULL, "vqls refuses a 4Q ansatz for a 3Q system"); hyq_owned_circuit_destroy(oc); oc = NULL; }
    { hyq_op ops[2]; hyq_circuit c; memset(ops, 0, sizeof(ops)); memset(&c, 0, sizeof(c));
      for (i = 0; i < 2; ++i) { ops[i].gate = HYQ_RY; ops[i].q[0] = i; ops[i].a[0].param = 0; ops[i].a[0].scale = 1.0; ops[i].a[1].param = ops[i].a[2].param = -1; }
      c.id = 42; c.nqubits = 3; c.nparams = 1; c.nops = 2; c.ops = ops;
      CHECK(hyq_vqls_ansatz_new(&csr, b, &c, &vo) == NULL, "vqls refuses a parameter used twice");
      ops[1].a[0].param = 1; c.nparams = 2; ops[1].a[0].scale = 2.0; CHECK(hyq_vqls_ansatz_new(&csr, b, &c, &vo) == NULL, "vqls refuses scale 2");
      ops[1].a[0].scale = -1.0; a = hyq_vqls_ansatz_new(&csr, b, &c, &vo); CHECK(a != NULL, "vqls accepts scale -1 (once each)"); if (a) a->destroy(a->self);
      c.nparams = 3; CHECK(hyq_vqls_ansatz_new(&csr, b, &c, &vo) == NULL, "vqls refuses an unused parameter"); }
    CHECK(hyq_vqls_ansatz_new(&csr, b, NULL, &vo) == NULL, "vqls NULL ansatz");
}

/* ================================================================== Re-Strike #1 (Carbon r022b FAIL 501490a) */
/* fake AVERAGES backend: every item's one observable reads fb_val with flags fb_flags */
static double fb_val; static uint32_t fb_flags;
static hyq_result fb_res[64]; static hyq_reply fb_rep;
static int fb_run(void *self, const hyq_request *req, const hyq_reply **out) {
    size_t k; (void)self;
    if (req->nitems > 64) return HYQ_E_ARG;
    for (k = 0; k < req->nitems; ++k) { memset(&fb_res[k], 0, sizeof(hyq_result)); fb_res[k].flags = fb_flags; fb_res[k].mean = &fb_val; }
    fb_rep.request_id = req->id; fb_rep.nitems = req->nitems; fb_rep.results = fb_res; memset(&fb_rep.cost, 0, sizeof(fb_rep.cost));
    *out = &fb_rep; return HYQ_OK;
}
static const char *fb_err(void *self) { (void)self; return "fake"; }
static void fb_destroy(void *self) { (void)self; }

static void test_restrike1(void) {
    hyq_fmap_spec s; hyq_owned_circuit *oc = NULL; hyq_qkernel_ext_options o; double Xr[16], Xe[32], vals[256], err = 0.0; size_t nv = 0; int mode, nd, i, j, rc;
    hyq_backend fb; memset(&fb, 0, sizeof(fb)); fb.abi = HYQ_ABI; fb.self = &fb; fb.run = fb_run; fb.error = fb_err; fb.destroy = fb_destroy;
    /* BLOCKER-02 (Trap #48): finite rows whose bound angle 2 * (pi - 1e154)^2 overflows -> HYQ_E_NUMERIC, every mode */
    hyq_fmap_spec_init(&s); s.kind = HYQ_FMAP_ZZ; s.nqubits = 2; s.nfeatures = 2;
    Xr[0] = 1e154; Xr[1] = 1e154; Xr[2] = 0.2; Xr[3] = 0.7;
    CHECK(hyq_fmap_expand_features(&s, Xr, 2, 2, Xe) == HYQ_OK && isfinite(Xe[2]), "expanded pair feature 1e308 is itself finite");
    if (hyq_fmap_new(&s, &oc) != HYQ_OK) { CHECK(0, "fm build"); return; }
    for (mode = HYQ_QKERNEL_EXT_ADJOINT; mode <= HYQ_QKERNEL_EXT_HELSTROM; ++mode) {
        double y[2] = {1.0, -1.0};
        hyq_qkernel_ext_options_init(&o); o.mode = mode; o.rbf_gamma = 0.5; o.n_snapshots = 50;
        if (mode == HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP) o.shots_per_entry = 100;
        if (mode == HYQ_QKERNEL_EXT_HELSTROM) { o.task_kind = HYQ_KERNEL_TASK_HELSTROM; o.n_train = 1; }
        rc = run_kernel(hyq_owned_circuit_get(oc), Xe, 2, 3, mode == HYQ_QKERNEL_EXT_HELSTROM ? y : NULL, &o, g_be, vals, &nv, NULL);
        CHECK(rc == HYQ_E_NUMERIC, "mode %d: overflowing bound angle -> HYQ_E_NUMERIC (got %d)", mode, rc);
    }
    hyq_qkernel_ext_options_init(&o);
    rc = run_kernel(hyq_owned_circuit_get(oc), Xe, 1, 3, NULL, &o, g_be, vals, &nv, NULL);
    CHECK(rc == HYQ_E_NUMERIC, "N == 1 (no items) still checks the bound angles (got %d)", rc);
    rc = run_kernel(hyq_owned_circuit_get(oc), Xe + 3, 1, 3, NULL, &o, g_be, vals, &nv, NULL);
    CHECK(rc == HYQ_OK && nv == 1 && vals[0] == 1.0, "finite-angle row still runs");
    hyq_owned_circuit_destroy(oc); oc = NULL;

    /* BLOCKER-04 (Trap #34): identical rows on an exact noiseless backend -> K_01 == 1 exactly, all entries in [0, 1] */
    hyq_fmap_spec_init(&s); s.kind = HYQ_FMAP_ZZ; s.nqubits = 3; s.nfeatures = 3; s.entanglement = HYQ_TOPO_LINEAR;
    for (i = 0; i < 9; ++i) Xr[i] = srnd(1.5);
    for (i = 0; i < 3; ++i) Xr[3 + i] = Xr[i];
    hyq_fmap_expand_features(&s, Xr, 3, 3, Xe);
    if (hyq_fmap_new(&s, &oc) != HYQ_OK) { CHECK(0, "fm build"); return; }
    for (mode = HYQ_QKERNEL_EXT_ADJOINT; mode <= HYQ_QKERNEL_EXT_SWAP_TEST; ++mode) for (nd = 0; nd <= (mode == HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP); ++nd) {
        int ok = 1;
        hyq_qkernel_ext_options_init(&o); o.mode = mode; o.clip_psd = 0; o.normalize_diagonal = nd;
        if (run_kernel(hyq_owned_circuit_get(oc), Xe, 3, 5, NULL, &o, g_be, vals, &nv, NULL) != HYQ_OK) { CHECK(0, "dup run mode %d", mode); continue; }
        for (i = 0; i < 9; ++i) if (!(vals[i] >= 0.0 && vals[i] <= 1.0)) ok = 0;
        CHECK(vals[1] == 1.0 && vals[3] == 1.0 && ok, "mode %d normalize %d: identical rows K_01 == 1 exactly (%.17g), entries in [0, 1]", mode, nd, vals[1]);
    }
    { /* ADJOINT on an ANGLE map: these rows gave K_01 = 1 - 2.2e-16 before the snap (found by search on 744c55e) */
      hyq_fmap_spec a; hyq_owned_circuit *ao = NULL;
      const double XA[9] = {-2.6812384378543301, 2.4255749822713319, 2.638727034273896, -2.6812384378543301, 2.4255749822713319, 2.638727034273896,
                            2.6012224180629584, 2.7451803841372859, -1.7532838046333212};
      hyq_fmap_spec_init(&a); a.kind = HYQ_FMAP_ANGLE; a.nqubits = 3; a.nfeatures = 3;
      hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_ADJOINT; o.clip_psd = 0;
      CHECK(hyq_fmap_new(&a, &ao) == HYQ_OK && run_kernel(hyq_owned_circuit_get(ao), XA, 3, 3, NULL, &o, g_be, vals, &nv, NULL) == HYQ_OK && vals[1] == 1.0 && vals[3] == 1.0,
            "adjoint ANGLE identical rows: K_01 == 1 exactly (%.17g)", vals[1]);
      hyq_owned_circuit_destroy(ao); }
    /* SVM on identical rows with opposite labels: training error 1/3 (one duplicate must be wrong), not 0 */
    for (mode = HYQ_QKERNEL_EXT_ADJOINT; mode <= HYQ_QKERNEL_EXT_SWAP_TEST; ++mode) {
        double y[3] = {1.0, -1.0, 1.0};
        hyq_qkernel_ext_options_init(&o); o.mode = mode; o.task_kind = HYQ_KERNEL_TASK_SVM; o.n_train = 3;
        rc = run_kernel(hyq_owned_circuit_get(oc), Xe, 3, 5, y, &o, g_be, vals, &nv, &err);
        CHECK(rc == HYQ_OK && fabs(err - 1.0 / 3.0) < 1e-12 && fabs(vals[0] - vals[1]) < 1e-9, "mode %d SVM duplicate rows, opposite labels: error 1/3 (%.4f), equal decisions", mode, err);
    }
    { double y[3] = {0.4, -0.4, 0.9}, ymax = 0.0;
      hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_SWAP_TEST; o.task_kind = HYQ_KERNEL_TASK_KRR; o.n_train = 3;
      rc = run_kernel(hyq_owned_circuit_get(oc), Xe, 3, 5, y, &o, g_be, vals, &nv, NULL);
      for (i = 0; i < 3 && rc == HYQ_OK; ++i) if (fabs(vals[i]) > ymax) ymax = fabs(vals[i]);
      CHECK(rc == HYQ_OK && ymax <= 1.0 && fabs(vals[0] - vals[1]) < 1e-9, "swap_test KRR duplicate rows: bounded predictions (max %.3g)", ymax); }
    /* the snap / clamp never touches a non-exact or noisy reply (Honesty Rule #1): fake backend reads 1 + 6.4e-15 */
    fb_val = 1.0000000000000064;
    for (j = 0; j < 2; ++j) {
        fb_flags = j ? (HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS) : HYQ_FLAG_EXACT;
        hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_SWAP_TEST; o.clip_psd = 0;
        rc = run_kernel(hyq_owned_circuit_get(oc), Xe, 3, 5, NULL, &o, &fb, vals, &nv, NULL);
        if (j) CHECK(rc == HYQ_OK && vals[1] == 1.0 && vals[2] == 1.0, "exact noiseless: clamp to 1 (dup %.17g, distinct %.17g)", vals[1], vals[2]);
        else CHECK(rc == HYQ_OK && vals[1] == fb_val && vals[2] == fb_val, "noisy (no NOISELESS flag): raw overlap passed through (%.17g)", vals[1]);
    }
    /* NB-03: DESTRUCTIVE_SWAP normalize_diagonal with a non-positive purity -> HYQ_E_NUMERIC (deterministic) */
    fb_val = 0.0; fb_flags = HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS;
    hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP; o.normalize_diagonal = 1;
    rc = run_kernel(hyq_owned_circuit_get(oc), Xe, 3, 5, NULL, &o, &fb, vals, &nv, NULL);
    CHECK(rc == HYQ_E_NUMERIC, "P_i <= 0 on the diagonal -> HYQ_E_NUMERIC (got %d)", rc);
    /* NB-03: PQK_SHADOW median-of-means mom_k = 5 still converges; SVM held-out test predictions */
    { double e = 0.0; kset ks = kset_make(&s, Xr, 3);
      hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_PQK_SHADOW; o.clip_psd = 0; o.rbf_gamma = 0.3; o.n_snapshots = 6400; o.mom_k = 5; o.seed = 4;
      rc = run_kernel(hyq_owned_circuit_get(oc), Xe, 3, 5, NULL, &o, g_be, vals, &nv, NULL);
      for (i = 0; i < 3 && rc == HYQ_OK; ++i) for (j = 0; j < 3; ++j) { const double d = fabs(vals[i * 3 + j] - kexact(&ks, 5, i, j, 0.3, 1)); if (d > e) e = d; }
      CHECK(rc == HYQ_OK && e < 0.06, "pqk_shadow mom_k 5 (S 6400) within 0.06 of pqk_exact (%.3g)", e);
      kset_free(&ks); }
    hyq_owned_circuit_destroy(oc); oc = NULL;
    { double X4[20], X4e[40], y[5] = {1, 1, -1, -1, 0}; hyq_fmap_spec a;
      hyq_fmap_spec_init(&a); a.kind = HYQ_FMAP_ANGLE; a.nqubits = 2; a.nfeatures = 2; a.rot_gate = HYQ_RY;
      X4[0] = 0.1; X4[1] = 0.2; X4[2] = 0.3; X4[3] = -0.1; X4[4] = 2.9; X4[5] = 3.0; X4[6] = 2.7; X4[7] = 3.1; X4[8] = 0.2; X4[9] = 0.05;
      if (hyq_fmap_new(&a, &oc) == HYQ_OK && hyq_fmap_expand_features(&a, X4, 5, 2, X4e) == HYQ_OK) {
          hyq_qkernel_ext_options_init(&o); o.mode = HYQ_QKERNEL_EXT_ADJOINT; o.task_kind = HYQ_KERNEL_TASK_SVM; o.n_train = 4; o.reg_lambda = 1e-2;
          rc = run_kernel(hyq_owned_circuit_get(oc), X4e, 5, 2, y, &o, g_be, vals, &nv, &err);
          CHECK(rc == HYQ_OK && nv == 1 && vals[0] > 0.0 && err == 0.0, "SVM held-out test row near class +1 decides +1 (%.3g), training error 0", vals[0]);
      } else CHECK(0, "angle fm");
      hyq_owned_circuit_destroy(oc); oc = NULL; }

    /* MEDIUM-01: hyq_fmap_expand_features size_t wrap and aliasing */
    hyq_fmap_spec_init(&s); s.kind = HYQ_FMAP_ZZ; s.nqubits = 3; s.nfeatures = 3;
    for (i = 0; i < 6; ++i) Xr[i] = 0.1 * (i + 1);
    CHECK(hyq_fmap_expand_features(&s, Xr, SIZE_MAX / 8, 3, Xe) == HYQ_E_ARG, "N * w * 8 wrapping size_t -> HYQ_E_ARG");
    CHECK(hyq_fmap_expand_features(&s, Xr, (SIZE_MAX / 3) + 2, 3, Xe) == HYQ_E_ARG, "N * d wrapping size_t -> HYQ_E_ARG");
    { double buf[32], ref[10]; memcpy(buf, Xr, 6 * sizeof(double));
      CHECK(hyq_fmap_expand_features(&s, buf, 2, 3, buf) == HYQ_E_ARG, "in-place expand with pair features and N > 1 -> HYQ_E_ARG");
      CHECK(hyq_fmap_expand_features(&s, buf, 2, 3, buf + 1) == HYQ_E_ARG && hyq_fmap_expand_features(&s, buf + 4, 2, 3, buf) == HYQ_E_ARG, "partial overlap -> HYQ_E_ARG");
      CHECK(hyq_fmap_expand_features(&s, Xr, 1, 3, ref) == HYQ_OK && hyq_fmap_expand_features(&s, buf, 1, 3, buf) == HYQ_OK && memcmp(buf, ref, 5 * sizeof(double)) == 0, "in-place N == 1 == out-of-place");
      CHECK(hyq_fmap_expand_features(&s, buf, 2, 3, buf + 6) == HYQ_OK, "adjacent, non-overlapping buffers accepted");
      s.kind = HYQ_FMAP_ANGLE; memcpy(buf, Xr, 6 * sizeof(double));
      CHECK(hyq_fmap_expand_features(&s, buf, 2, 3, buf) == HYQ_OK && memcmp(buf, Xr, 6 * sizeof(double)) == 0, "ANGLE (no pairs) in place: identity copy"); }
}

int main(void) {
    g_be = hyq_ref_statevector_new(7);
    if (!g_be) { printf("no reference backend\n"); return 1; }
    test_hea();
    test_ry_cz();
    test_np_fabric();
    test_uccsd();
    test_fmaps();
    test_qkernel_ext();
    test_prep();
    test_trotter();
    test_qaoa_ansatz();
    test_vqls_ansatz();
    test_restrike1();
    g_be->destroy(g_be->self);
    printf("test_ansatz: %ld checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
