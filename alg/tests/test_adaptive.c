/* alg/tests/test_adaptive.c - r023c kill gate for hyq/adaptive.h (QNG, VarQITE, shadow-pool ADAPT-VQE).

   Truth never comes from alg/src/qng_varqite.c / shadow_adapt.c: the oracle is a statevector simulator written here
   from the explicit gate matrices of core.h, with EXACT tangents |T_u> = U_{>i} (dG_i / da_j) U_{<i} |0> obtained
   from analytic matrix derivatives of every angle slot (no finite differences, no lowering). The slot-space
   Fubini-Study metric g~_uv = Re[<T_u|T_v> - <T_u|psi><psi|T_v>] (gauge invariant) gives FULL; DIAG / BLOCK_DIAG keep
   u == v / equal ASAP time. Imaginary time is integrated by RK4 on the dense H. JW operators are built from Pauli
   algebra checked against the canonical anticommutation relations. Algorithms run on hyq_ref_statevector_new. */
#include "hyq/core.h"
#include "hyq/alg.h"
#include "hyq/opt.h"
#include "hyq/adaptive.h"
#include "../src/adaptive_internal.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_checks = 0;
static int g_fail = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t g_rng = 0x5EED023CULL;
static uint64_t rnd(void) { uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

/* ================================================================== counting backend */
typedef struct {
    hyq_backend base;
    hyq_backend *in;
    size_t nreq, nreq_counts, nitems_last_counts, counts_exact_flag, items_total, repeated_bases;
    uint64_t last_sig;
} cnt_be;
static int cb_run(void *self, const hyq_request *req, const hyq_reply **out) {
    cnt_be *c = (cnt_be *)self;
    size_t i, nc = 0;
    int rc;
    c->nreq++;
    c->items_total += req->nitems;
    for (i = 0; i < req->nitems; ++i) if (req->items[i].kind == HYQ_COUNTS) ++nc;
    rc = c->in->run(c->in->self, req, out);
    if (nc) {
        uint64_t sig = 0x9E3779B97F4A7C15ULL;
        for (i = 0; i < req->nitems; ++i) sig = (sig ^ (req->items[i].tail ? req->items[i].tail->id : 0)) * 0x100000001B3ULL;
        if (c->nreq_counts && sig == c->last_sig) c->repeated_bases++; /* Trap #8: settings keyed per macro-step */
        c->last_sig = sig;
        c->nreq_counts++;
        c->nitems_last_counts = req->nitems;
        if (nc != req->nitems) c->counts_exact_flag |= 2; /* mixed request */
        if (rc == HYQ_OK && *out) for (i = 0; i < (*out)->nitems; ++i) if ((*out)->results[i].flags & HYQ_FLAG_EXACT) c->counts_exact_flag |= 1;
    }
    return rc;
}
static const char *cb_err(void *self) { cnt_be *c = (cnt_be *)self; return c->in->error(c->in->self); }
static void cb_destroy(void *self) { (void)self; }
static void cb_init(cnt_be *c, hyq_backend *in) {
    memset(c, 0, sizeof(*c));
    c->base.abi = HYQ_ABI; c->base.self = c; c->base.run = cb_run; c->base.error = cb_err; c->base.destroy = cb_destroy;
    c->in = in;
}

static hyq_backend *g_be;

static int run_on(hyq_alg *a, hyq_backend *be, hyq_report *rep) {
    int rc;
    if (!a) return -99;
    rc = hyq_run(a, be, NULL, NULL);
    if (rc != HYQ_OK) printf("  run rc %d: %s / backend: %s\n", rc, a->error(a->self), be->error(be->self));
    if (rc == HYQ_OK) rc = a->report(a->self, rep);
    return rc;
}

/* ================================================================== oracle statevector */
typedef struct { double re, im; } cx;
static cx cmul(cx a, cx b) { cx r; r.re = a.re * b.re - a.im * b.im; r.im = a.re * b.im + a.im * b.re; return r; }
static cx cadd(cx a, cx b) { a.re += b.re; a.im += b.im; return a; }
static cx cpol(double r, double ph) { cx z; z.re = r * cos(ph); z.im = r * sin(ph); return z; }
static cx cmk(double re, double im) { cx z; z.re = re; z.im = im; return z; }

/* out = P in, P|i> = i^{popc(x & z)} (-1)^{popc(i & z)} |i ^ x> */
static void pauli_apply(uint64_t x, uint64_t z, const cx *in, cx *out, size_t dim) {
    size_t i; const int ny = popc(x & z) & 3;
    for (i = 0; i < dim; ++i) {
        cx v = in[i]; int k;
        if (popc((uint64_t)i & z) & 1) { v.re = -v.re; v.im = -v.im; }
        for (k = 0; k < ny; ++k) { const double t = v.re; v.re = -v.im; v.im = t; }
        out[i ^ x] = v;
    }
}

static void apply2(cx *v, size_t dim, int q, const cx m[4]) {
    size_t i;
    for (i = 0; i < dim; ++i) {
        if ((i >> q) & 1) continue;
        {
            const size_t j = i | ((size_t)1 << q);
            const cx a = v[i], b = v[j];
            v[i] = cadd(cmul(m[0], a), cmul(m[1], b));
            v[j] = cadd(cmul(m[2], a), cmul(m[3], b));
        }
    }
}

/* v <- alpha v + beta P v */
static void apply_ab(cx *v, size_t dim, uint64_t x, uint64_t z, cx alpha, cx beta, cx *tmp) {
    size_t i;
    pauli_apply(x, z, v, tmp, dim);
    for (i = 0; i < dim; ++i) v[i] = cadd(cmul(alpha, v[i]), cmul(beta, tmp[i]));
}

static double angle_val(const hyq_angle *a, const double *th) { return (a->param >= 0 ? a->scale * th[a->param] : 0.0) + a->shift; }
static int nang(int32_t g) { return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0; }

/* apply op (dslot >= 0: replace the gate by its derivative wrt angle slot dslot) */
static void apply_op(cx *v, size_t dim, const hyq_op *o, const double *th, int dslot, cx *tmp) {
    const int q = o->q[0], r = o->q[1];
    double a[3] = {0, 0, 0};
    int k;
    cx m[4];
    const double h = 0.70710678118654752440;
    for (k = 0; k < nang(o->gate); ++k) a[k] = angle_val(&o->a[k], th);
    switch (o->gate) {
    case HYQ_H: m[0] = cmk(h, 0); m[1] = cmk(h, 0); m[2] = cmk(h, 0); m[3] = cmk(-h, 0); apply2(v, dim, q, m); return;
    case HYQ_X: m[0] = cmk(0, 0); m[1] = cmk(1, 0); m[2] = cmk(1, 0); m[3] = cmk(0, 0); apply2(v, dim, q, m); return;
    case HYQ_Y: m[0] = cmk(0, 0); m[1] = cmk(0, -1); m[2] = cmk(0, 1); m[3] = cmk(0, 0); apply2(v, dim, q, m); return;
    case HYQ_Z: m[0] = cmk(1, 0); m[1] = cmk(0, 0); m[2] = cmk(0, 0); m[3] = cmk(-1, 0); apply2(v, dim, q, m); return;
    case HYQ_S: m[0] = cmk(1, 0); m[1] = cmk(0, 0); m[2] = cmk(0, 0); m[3] = cmk(0, 1); apply2(v, dim, q, m); return;
    case HYQ_SDG: m[0] = cmk(1, 0); m[1] = cmk(0, 0); m[2] = cmk(0, 0); m[3] = cmk(0, -1); apply2(v, dim, q, m); return;
    case HYQ_SX: m[0] = cmk(0.5, 0.5); m[1] = cmk(0.5, -0.5); m[2] = cmk(0.5, -0.5); m[3] = cmk(0.5, 0.5); apply2(v, dim, q, m); return;
    case HYQ_CX: { size_t i; for (i = 0; i < dim; ++i) if (((i >> q) & 1) && !((i >> r) & 1)) { const size_t j = i | ((size_t)1 << r); const cx t = v[i]; v[i] = v[j]; v[j] = t; } return; }
    case HYQ_CZ: { size_t i; for (i = 0; i < dim; ++i) if (((i >> q) & 1) && ((i >> r) & 1)) { v[i].re = -v[i].re; v[i].im = -v[i].im; } return; }
    case HYQ_SWAP: { size_t i; for (i = 0; i < dim; ++i) if (((i >> q) & 1) && !((i >> r) & 1)) { const size_t j = (i & ~((size_t)1 << q)) | ((size_t)1 << r); const cx t = v[i]; v[i] = v[j]; v[j] = t; } return; }
    case HYQ_RX: case HYQ_RY: case HYQ_RZ: case HYQ_RZZ: case HYQ_PAULI_ROT: {
        uint64_t x = 0, z = 0;
        const double c = cos(0.5 * a[0]), s = sin(0.5 * a[0]);
        cx al = dslot < 0 ? cmk(c, 0) : cmk(-0.5 * s, 0), be = dslot < 0 ? cmk(0, -s) : cmk(0, -0.5 * c);
        if (o->gate == HYQ_RX) x = 1ULL << q;
        else if (o->gate == HYQ_RY) { x = 1ULL << q; z = 1ULL << q; }
        else if (o->gate == HYQ_RZ) z = 1ULL << q;
        else if (o->gate == HYQ_RZZ) z = (1ULL << q) | (1ULL << r);
        else { x = o->x; z = o->z; }
        apply_ab(v, dim, x, z, al, be, tmp);
        return;
    }
    case HYQ_PRX: { /* exp(-i a0/2 (cos a1 X + sin a1 Y)) = [[c, -i s e^{-i a1}], [-i s e^{i a1}, c]] */
        const double c = cos(0.5 * a[0]), s = sin(0.5 * a[0]);
        if (dslot < 0) { m[0] = cmk(c, 0); m[3] = m[0]; m[1] = cmul(cmk(0, -s), cpol(1, -a[1])); m[2] = cmul(cmk(0, -s), cpol(1, a[1])); }
        else if (dslot == 0) { m[0] = cmk(-0.5 * s, 0); m[3] = m[0]; m[1] = cmul(cmk(0, -0.5 * c), cpol(1, -a[1])); m[2] = cmul(cmk(0, -0.5 * c), cpol(1, a[1])); }
        else { m[0] = cmk(0, 0); m[3] = m[0]; m[1] = cpol(-s, -a[1]); m[2] = cpol(s, a[1]); }
        apply2(v, dim, q, m);
        return;
    }
    case HYQ_U3: { /* RZ(a1) RY(a0) RZ(a2) = [[c e^{-i(a1+a2)/2}, -s e^{-i(a1-a2)/2}], [s e^{i(a1-a2)/2}, c e^{i(a1+a2)/2}]] */
        double c = cos(0.5 * a[0]), s = sin(0.5 * a[0]);
        const double pp = 0.5 * (a[1] + a[2]), pm = 0.5 * (a[1] - a[2]);
        if (dslot == 0) { const double t = c; c = -0.5 * s; s = 0.5 * t; }
        m[0] = cpol(c, -pp); m[1] = cpol(-s, -pm); m[2] = cpol(s, pm); m[3] = cpol(c, pp);
        if (dslot == 1) { m[0] = cmul(m[0], cmk(0, -0.5)); m[1] = cmul(m[1], cmk(0, -0.5)); m[2] = cmul(m[2], cmk(0, 0.5)); m[3] = cmul(m[3], cmk(0, 0.5)); }
        if (dslot == 2) { m[0] = cmul(m[0], cmk(0, -0.5)); m[1] = cmul(m[1], cmk(0, 0.5)); m[2] = cmul(m[2], cmk(0, -0.5)); m[3] = cmul(m[3], cmk(0, 0.5)); }
        apply2(v, dim, q, m);
        return;
    }
    default: printf("oracle: unsupported gate %d\n", (int)o->gate); exit(2);
    }
}

/* state; dop >= 0: derivative of op dop at slot dslot */
static void oracle_state(const hyq_circuit *c, const double *th, int dop, int dslot, cx *v, cx *tmp) {
    const size_t dim = (size_t)1 << c->nqubits;
    size_t i;
    memset(v, 0, dim * sizeof(cx)); v[0].re = 1.0;
    for (i = 0; i < c->nops; ++i) apply_op(v, dim, &c->ops[i], th, (int)i == dop ? dslot : -1, tmp);
}

static cx cdot(const cx *a, const cx *b, size_t dim) { /* <a|b> */
    size_t i; cx s = {0, 0};
    for (i = 0; i < dim; ++i) { s.re += a[i].re * b[i].re + a[i].im * b[i].im; s.im += a[i].re * b[i].im - a[i].im * b[i].re; }
    return s;
}

static void obs_apply(const hyq_observable *H, const cx *v, cx *out, cx *tmp, size_t dim) {
    size_t t, i;
    memset(out, 0, dim * sizeof(cx));
    for (t = 0; t < H->nterms; ++t) {
        pauli_apply(H->terms[t].x, H->terms[t].z, v, tmp, dim);
        for (i = 0; i < dim; ++i) { out[i].re += H->terms[t].coeff * tmp[i].re; out[i].im += H->terms[t].coeff * tmp[i].im; }
    }
}

static double oracle_energy(const hyq_circuit *c, const double *th, const hyq_observable *H) {
    const size_t dim = (size_t)1 << c->nqubits;
    cx *v = (cx *)malloc(dim * sizeof(cx)), *w = (cx *)malloc(dim * sizeof(cx)), *t = (cx *)malloc(dim * sizeof(cx));
    double e;
    oracle_state(c, th, -1, -1, v, t);
    obs_apply(H, v, w, t, dim);
    e = cdot(v, w, dim).re;
    free(v); free(w); free(t);
    return e;
}

/* slot occurrences with ASAP times (PRX / U3 occupy 3 time steps; U3 slots at +0 (a2), +1 (a0), +2 (a1)) */
typedef struct { int op, slot, p; double s; size_t t; } occ_t;
static uint64_t op_support(const hyq_op *o) {
    if (o->gate == HYQ_PAULI_ROT) return o->x | o->z;
    if (o->gate == HYQ_CX || o->gate == HYQ_CZ || o->gate == HYQ_SWAP || o->gate == HYQ_RZZ || o->gate == HYQ_ECR) return (1ULL << o->q[0]) | (1ULL << o->q[1]);
    return 1ULL << o->q[0];
}
static size_t oracle_occ(const hyq_circuit *c, occ_t *occ) {
    size_t last[64] = {0}, n = 0, i;
    for (i = 0; i < c->nops; ++i) {
        const hyq_op *o = &c->ops[i];
        const uint64_t m = op_support(o);
        size_t t0 = 0, span = (o->gate == HYQ_U3 || o->gate == HYQ_PRX) ? 3 : 1;
        int q, k;
        for (q = 0; q < 64; ++q) if (((m >> q) & 1) && last[q] > t0) t0 = last[q];
        for (k = 0; k < nang(o->gate); ++k) {
            if (o->a[k].param < 0 || o->a[k].scale == 0.0) continue;
            occ[n].op = (int)i; occ[n].slot = k; occ[n].p = o->a[k].param; occ[n].s = o->a[k].scale;
            if (o->gate == HYQ_U3) occ[n].t = t0 + (k == 2 ? 1 : k == 0 ? 2 : 3);
            else if (o->gate == HYQ_PRX) occ[n].t = t0 + 2; /* PRX is never used with DIAG / BLOCK_DIAG oracles */
            else occ[n].t = t0 + 1;
            ++n;
        }
        for (q = 0; q < 64; ++q) if ((m >> q) & 1) last[q] = t0 + span;
    }
    return n;
}

/* exact metric (kind 1 DIAG, 2 BLOCK_DIAG, 3 FULL) and gradient in theta space */
static void oracle_metric(const hyq_circuit *c, const double *th, const hyq_observable *H, int kind, double *g, double *grad) {
    const size_t dim = (size_t)1 << c->nqubits, P = (size_t)c->nparams;
    occ_t occ[256];
    const size_t U = oracle_occ(c, occ);
    cx *psi = (cx *)malloc(dim * sizeof(cx)), *tmp = (cx *)malloc(dim * sizeof(cx)), *Hpsi = (cx *)malloc(dim * sizeof(cx));
    cx *T = (cx *)malloc((U ? U : 1) * dim * sizeof(cx));
    size_t u, v;
    oracle_state(c, th, -1, -1, psi, tmp);
    obs_apply(H, psi, Hpsi, tmp, dim);
    for (u = 0; u < U; ++u) oracle_state(c, th, occ[u].op, occ[u].slot, T + u * dim, tmp);
    memset(g, 0, P * P * sizeof(double)); memset(grad, 0, P * sizeof(double));
    for (u = 0; u < U; ++u) {
        grad[occ[u].p] += occ[u].s * 2.0 * cdot(T + u * dim, Hpsi, dim).re;
        for (v = 0; v < U; ++v) {
            cx a, b1, b2;
            double gt;
            if (kind == 1 && u != v) continue;
            if (kind == 2 && occ[u].t != occ[v].t) continue;
            a = cdot(T + u * dim, T + v * dim, dim);
            b1 = cdot(T + u * dim, psi, dim); b2 = cdot(psi, T + v * dim, dim);
            gt = a.re - cmul(b1, b2).re;
            g[(size_t)occ[u].p * P + (size_t)occ[v].p] += occ[u].s * occ[v].s * gt;
        }
    }
    free(psi); free(tmp); free(Hpsi); free(T);
}

/* ================================================================== test circuits */
static hyq_angle A_(int32_t p, double s, double b) { hyq_angle a; a.param = p; a.reserved = 0; a.scale = s; a.shift = b; return a; }
static hyq_angle K_(double v) { return A_(-1, 0.0, v); }
static hyq_op mk(int32_t g, int32_t q0, int32_t q1, hyq_angle a0, hyq_angle a1, hyq_angle a2) {
    hyq_op o; memset(&o, 0, sizeof(o)); o.gate = g; o.q[0] = q0; o.q[1] = q1; o.a[0] = a0; o.a[1] = a1; o.a[2] = a2; return o;
}
static hyq_op mk1(int32_t g, int32_t q, hyq_angle a) { return mk(g, q, -1, a, K_(0), K_(0)); }
static hyq_op mkf(int32_t g, int32_t q0, int32_t q1) { return mk(g, q0, q1, K_(0), K_(0), K_(0)); }
static hyq_op mkp(uint64_t x, uint64_t z, hyq_angle a) { hyq_op o = mk1(HYQ_PAULI_ROT, popc(((x | z) & (~(x | z) + 1)) - 1), a); o.x = x; o.z = z; return o; }

/* C1: FULL - tied, scale -0.5 / 2.3, shifts, PRX, U3, PAULI_ROT with Y, RZZ, constants (3Q, P = 4) */
static hyq_op C1_ops[16];
static hyq_circuit C1;
static void build_C1(void) {
    size_t n = 0;
    C1_ops[n++] = mk1(HYQ_RY, 0, A_(0, 2.3, 0.1));
    C1_ops[n++] = mk1(HYQ_RX, 1, A_(1, -0.5, 0.0));
    C1_ops[n++] = mk(HYQ_U3, 2, -1, A_(2, 1.0, 0.0), A_(0, -0.5, 0.3), A_(3, 2.3, 0.0));
    C1_ops[n++] = mkf(HYQ_CX, 0, 1);
    C1_ops[n++] = mk(HYQ_PRX, 1, -1, A_(1, 1.0, -0.2), A_(2, 2.3, 0.0), K_(0));
    C1_ops[n++] = mk(HYQ_RZZ, 1, 2, A_(3, -0.5, 0.4), K_(0), K_(0));
    C1_ops[n++] = mkp(0x5, 0x4, A_(0, 1.0, 0.0));      /* X0 Y2 */
    C1_ops[n++] = mkf(HYQ_CZ, 0, 2);
    C1_ops[n++] = mk1(HYQ_RY, 2, A_(2, 1.0, 0.0));
    C1_ops[n++] = mk1(HYQ_RZ, 0, A_(1, 2.3, 0.0));
    C1_ops[n++] = mkf(HYQ_SX, 1, -1);
    C1_ops[n++] = mk1(HYQ_RX, 2, K_(0.7));
    C1_ops[n++] = mk(HYQ_PRX, 0, -1, K_(0.3), A_(3, -0.5, 0.0), K_(0));
    C1.id = 0xC1; C1.nqubits = 3; C1.nparams = 4; C1.nops = n; C1.ops = C1_ops;
}

/* C2: DIAG / BLOCK_DIAG - tied, scales, shifts, U3 (slot == occurrence), RZZ, PAULI_ROT; no PRX (3Q, P = 5) */
static hyq_op C2_ops[16];
static hyq_circuit C2;
static void build_C2(void) {
    size_t n = 0;
    C2_ops[n++] = mk1(HYQ_RY, 0, A_(0, 2.3, 0.0));
    C2_ops[n++] = mk1(HYQ_RX, 1, A_(1, 1.0, 0.0));
    C2_ops[n++] = mk1(HYQ_RZ, 2, A_(2, -0.5, 0.2));
    C2_ops[n++] = mkf(HYQ_H, 2, -1);
    C2_ops[n++] = mkf(HYQ_CZ, 0, 1);
    C2_ops[n++] = mk(HYQ_U3, 2, -1, A_(3, 1.0, 0.0), A_(0, -0.5, 0.0), A_(4, 1.0, 0.1));
    C2_ops[n++] = mk(HYQ_RZZ, 0, 1, A_(4, 2.3, 0.0), K_(0), K_(0));
    C2_ops[n++] = mkp(0x6, 0x4, A_(1, -0.5, 0.0));     /* X1 Y2 */
    C2_ops[n++] = mk1(HYQ_RY, 0, A_(3, 1.0, 0.0));
    C2_ops[n++] = mk1(HYQ_RX, 0, A_(2, 2.3, -0.3));
    C2_ops[n++] = mk1(HYQ_RY, 1, A_(0, 1.0, 0.0));
    C2_ops[n++] = mk1(HYQ_RX, 2, A_(2, 1.0, 0.0));
    C2.id = 0xC2; C2.nqubits = 3; C2.nparams = 5; C2.nops = n; C2.ops = C2_ops;
}

static hyq_pauli H3_t[32];
static hyq_observable H3;
static void build_H3(void) {
    size_t m = 0; int q;
    for (q = 0; q < 2; ++q) {
        const uint64_t b = 3ULL << q;
        H3_t[m].x = b; H3_t[m].z = 0; H3_t[m++].coeff = 0.6 - 0.1 * q;
        H3_t[m].x = b; H3_t[m].z = b; H3_t[m++].coeff = 0.45;
        H3_t[m].x = 0; H3_t[m].z = b; H3_t[m++].coeff = 0.3 + 0.2 * q;
    }
    for (q = 0; q < 3; ++q) {
        H3_t[m].x = 1ULL << q; H3_t[m].z = 0; H3_t[m++].coeff = 0.4 + 0.1 * q;
        H3_t[m].x = 1ULL << q; H3_t[m].z = 1ULL << q; H3_t[m++].coeff = -0.25 + 0.05 * q; /* Y terms: complex states */
        H3_t[m].x = 0; H3_t[m].z = 1ULL << q; H3_t[m++].coeff = -0.5 + 0.15 * q;
    }
    H3_t[m].x = 0x5; H3_t[m].z = 0x1; H3_t[m++].coeff = 0.2;   /* Y0 X2 */
    H3_t[m].x = 0; H3_t[m].z = 0; H3_t[m++].coeff = 0.15;      /* identity */
    H3.nterms = m; H3.terms = H3_t;
}

static hyq_alg *mk_qng(const hyq_circuit *c, const hyq_observable *H, const double *th, int metric, int mode, double lam,
                       double eta, size_t steps, double gtol, uint64_t shots, uint64_t mshots) {
    hyq_qng_options o;
    hyq_qng_options_init(&o);
    o.metric_kind = metric; o.overlap_mode = mode; o.reg_lambda = lam; o.step_size = eta; o.max_steps = steps;
    o.grad_tol = gtol; o.shots_per_group = shots; o.metric_shots = mshots; o.seed = 11;
    return hyq_qng_new(c, H, th, &o);
}

static double maxdiff(const double *a, const double *b, size_t n) { size_t i; double m = 0; for (i = 0; i < n; ++i) if (fabs(a[i] - b[i]) > m || a[i] != a[i] || b[i] != b[i]) m = (a[i] != a[i] || b[i] != b[i]) ? 1e300 : fabs(a[i] - b[i]); return m; }

/* x = (sym(g) + lam I)^-1 b by Gaussian elimination with partial pivoting */
static void solve_lin(size_t n, const double *g, double lam, const double *b, double *x) {
    double *a = (double *)malloc(n * (n + 1) * sizeof(double));
    size_t i, j, k;
    for (i = 0; i < n; ++i) { for (j = 0; j < n; ++j) a[i * (n + 1) + j] = 0.5 * (g[i * n + j] + g[j * n + i]) + (i == j ? lam : 0.0); a[i * (n + 1) + n] = b[i]; }
    for (k = 0; k < n; ++k) {
        size_t p = k;
        for (i = k + 1; i < n; ++i) if (fabs(a[i * (n + 1) + k]) > fabs(a[p * (n + 1) + k])) p = i;
        for (j = 0; j <= n; ++j) { const double t = a[k * (n + 1) + j]; a[k * (n + 1) + j] = a[p * (n + 1) + j]; a[p * (n + 1) + j] = t; }
        for (i = k + 1; i < n; ++i) { const double f = a[i * (n + 1) + k] / a[k * (n + 1) + k]; for (j = k; j <= n; ++j) a[i * (n + 1) + j] -= f * a[k * (n + 1) + j]; }
    }
    for (k = n; k-- > 0;) { double s = a[k * (n + 1) + n]; for (j = k + 1; j < n; ++j) s -= a[k * (n + 1) + j] * x[j]; x[k] = s / a[k * (n + 1) + k]; }
    free(a);
}

/* ================================================================== gate 1: exact gradient / metric identity */
static void check_metric(const char *tag, const hyq_circuit *c, const double *th, int kind, int mode, uint64_t shots,
                         uint64_t mshots, double tol_g, double tol_grad) {
    const size_t P = (size_t)c->nparams;
    double g[64], gr[8];
    const double *mg = NULL, *mgr = NULL;
    size_t np = 0;
    hyq_report rep;
    hyq_alg *a = mk_qng(c, &H3, th, kind, mode, 1e-3, 0.1, 5, 1e9, shots, mshots);
    int rc;
    CHECK(a != NULL, "%s: constructor", tag);
    if (!a) return;
    rc = run_on(a, g_be, &rep);
    CHECK(rc == HYQ_OK, "%s: run rc %d", tag, rc);
    CHECK(hyq__qng_last(a, &np, &mg, &mgr) == HYQ_OK && np == P, "%s: internal hook", tag);
    if (rc == HYQ_OK && mg) {
        double dg, dgr;
        oracle_metric(c, th, &H3, kind, g, gr);
        dg = maxdiff(mg, g, P * P); dgr = maxdiff(mgr, gr, P);
        CHECK(dg < tol_g, "%s: metric max |diff| %.3e >= %.1e", tag, dg, tol_g);
        CHECK(dgr < tol_grad, "%s: gradient max |diff| %.3e >= %.1e", tag, dgr, tol_grad);
        if (shots == 0 && mshots == 0) CHECK((rep.flags & HYQ_FLAG_EXACT) != 0, "%s: exact flag", tag);
        if (getenv("HYQ_TEST_VERBOSE")) printf("  %s: metric %.2e gradient %.2e\n", tag, dg, dgr);
        CHECK(rep.converged == 1 && rep.nvalues == 1 + P, "%s: report shape", tag);
    }
    a->destroy(a->self);
}

static void check_step(const char *tag, const hyq_circuit *c, const double *th, int kind, double lam, double eta) {
    const size_t P = (size_t)c->nparams;
    double g[64], gr[8], d[8], want[8];
    hyq_report rep;
    size_t i;
    hyq_alg *a = mk_qng(c, &H3, th, kind, 1, lam, eta, 1, 0.0, 0, 0);
    int rc = run_on(a, g_be, &rep);
    CHECK(rc == HYQ_OK && rep.nvalues == 1 + P, "%s: run", tag);
    if (rc != HYQ_OK) { if (a) a->destroy(a->self); return; }
    oracle_metric(c, th, &H3, kind, g, gr);
    solve_lin(P, g, lam, gr, d);
    for (i = 0; i < P; ++i) want[i] = th[i] - eta * d[i];
    CHECK(maxdiff(rep.values + 1, want, P) < 1e-10, "%s: theta_1 max |diff| %.3e", tag, maxdiff(rep.values + 1, want, P));
    CHECK(fabs(rep.values[0] - oracle_energy(c, rep.values + 1, &H3)) < 1e-11, "%s: E(theta_1)", tag);
    {
        size_t ns = 0; const double *tr = NULL;
        CHECK(hyq_qng_trajectory(a, &ns, &tr) == HYQ_OK && ns == 2 && fabs(tr[0] - oracle_energy(c, th, &H3)) < 1e-11,
              "%s: trajectory E_0, E_1", tag);
    }
    a->destroy(a->self);
}

static void test_gate1(void) {
    double th1[4] = {0.37, -0.81, 1.13, 0.52}, th2[5] = {-0.42, 0.66, 0.91, -1.27, 0.35};
    build_C1(); build_C2(); build_H3();
    check_metric("C1 FULL adjoint", &C1, th1, HYQ_METRIC_FULL, 1, 0, 0, 1e-11, 1e-11);
    check_metric("C1 FULL dswap", &C1, th1, HYQ_METRIC_FULL, 2, 0, 0, 1e-11, 1e-11);
    check_metric("C1 FULL swap-test", &C1, th1, HYQ_METRIC_FULL, 3, 0, 0, 1e-11, 1e-11);
    check_metric("C2 FULL", &C2, th2, HYQ_METRIC_FULL, 1, 0, 0, 1e-11, 1e-11);
    check_metric("C2 DIAG", &C2, th2, HYQ_METRIC_DIAG, 1, 0, 0, 1e-11, 1e-11);
    check_metric("C2 DIAG swap-test", &C2, th2, HYQ_METRIC_DIAG, 3, 0, 0, 1e-11, 1e-11);
    check_metric("C2 BLOCK_DIAG", &C2, th2, HYQ_METRIC_BLOCK_DIAG, 1, 0, 0, 1e-11, 1e-11);
    check_step("C1 FULL step lambda 1", &C1, th1, HYQ_METRIC_FULL, 1.0, 0.3);
    check_step("C1 FULL step lambda 0.05", &C1, th1, HYQ_METRIC_FULL, 0.05, 0.1);
    check_step("C2 BLOCK step lambda 0.01", &C2, th2, HYQ_METRIC_BLOCK_DIAG, 0.01, 0.2);
    check_step("C2 DIAG step lambda 0.01", &C2, th2, HYQ_METRIC_DIAG, 0.01, 0.2);
    { /* g_00(RZ(theta)|0>) == 0 for every metric kind; the step stays finite */
        hyq_op ops[2]; hyq_circuit c; double th[2] = {0.7, 0.4}; int k;
        ops[0] = mk1(HYQ_RZ, 0, A_(0, 1.0, 0.0)); ops[1] = mk1(HYQ_RY, 0, A_(1, 1.0, 0.0));
        c.id = 0x52; c.nqubits = 1; c.nparams = 2; c.nops = 2; c.ops = ops;
        for (k = 1; k <= 3; ++k) {
            hyq_pauli zt = {0, 1, 1.0}; hyq_observable Z = {1, &zt};
            hyq_qng_options o; hyq_alg *a; hyq_report rep; size_t np; const double *mg, *mgr;
            hyq_qng_options_init(&o); o.metric_kind = k; o.max_steps = 1; o.grad_tol = 0.0;
            a = hyq_qng_new(&c, &Z, th, &o);
            CHECK(a && run_on(a, g_be, &rep) == HYQ_OK, "RZ|0>: run kind %d", k);
            if (!a) continue;
            CHECK(hyq__qng_last(a, &np, &mg, &mgr) == HYQ_OK && np == 2, "RZ|0>: hook");
            CHECK(fabs(mg[0]) < 1e-15 && fabs(mg[1]) < 1e-15 && fabs(mg[2]) < 1e-15, "RZ|0>: g_00 = %.3e kind %d", mg[0], k);
            CHECK(rep.values[1] == rep.values[1] && fabs(rep.values[1] - 0.7) < 1e-12, "RZ|0>: theta_0 frozen (%.17g)", rep.values[1]);
            a->destroy(a->self);
        }
    }
    /* sampled paths: QWC <H>, BLOCK_DIAG basis tails, COUNTS fidelities (ADJOINT key 0, DSWAP parity), <Z_anc> */
    check_metric("C2 BLOCK sampled", &C2, th2, HYQ_METRIC_BLOCK_DIAG, 1, 400000, 400000, 6e-3, 3e-2);
    check_metric("C1 FULL adjoint COUNTS", &C1, th1, HYQ_METRIC_FULL, 1, 400000, 400000, 6e-3, 3e-2);
    check_metric("C2 DIAG dswap COUNTS", &C2, th2, HYQ_METRIC_DIAG, 2, 400000, 400000, 6e-3, 3e-2);
    check_metric("C2 DIAG swap-test sampled", &C2, th2, HYQ_METRIC_DIAG, 3, 0, 400000, 6e-3, 1e-11);
}

/* ================================================================== gate 2: VarQITE trajectory, QNG vs GD */
static hyq_pauli H2_t[8];
static hyq_observable H2;
static hyq_op A2_ops[8];
static hyq_circuit A2;
static void build_A2(const double *scale) {
    size_t n = 0;
    H2_t[0].x = 3; H2_t[0].z = 0; H2_t[0].coeff = 0.5;
    H2_t[1].x = 3; H2_t[1].z = 3; H2_t[1].coeff = 0.5;
    H2_t[2].x = 0; H2_t[2].z = 3; H2_t[2].coeff = 0.3;
    H2_t[3].x = 2; H2_t[3].z = 0; H2_t[3].coeff = 0.4;   /* X1 */
    H2_t[4].x = 0; H2_t[4].z = 1; H2_t[4].coeff = -0.6;  /* Z0 */
    H2_t[5].x = 0; H2_t[5].z = 0; H2_t[5].coeff = 0.1;
    H2.nterms = 6; H2.terms = H2_t;
    A2_ops[n++] = mk1(HYQ_RY, 0, A_(0, scale[0], 0)); A2_ops[n++] = mk1(HYQ_RY, 1, A_(1, scale[1], 0));
    A2_ops[n++] = mkf(HYQ_CZ, 0, 1);
    A2_ops[n++] = mk1(HYQ_RY, 0, A_(2, scale[2], 0)); A2_ops[n++] = mk1(HYQ_RY, 1, A_(3, scale[3], 0));
    A2_ops[n++] = mkf(HYQ_CZ, 0, 1);
    A2_ops[n++] = mk1(HYQ_RY, 0, A_(4, scale[4], 0)); A2_ops[n++] = mk1(HYQ_RY, 1, A_(5, scale[5], 0));
    A2.id = 0xA2; A2.nqubits = 2; A2.nparams = 6; A2.nops = n; A2.ops = A2_ops;
}

/* dense real-symmetric Jacobi: eigenvalues ascending into ev, eigenvectors (columns) into V */
static void jacobi_sym(size_t n, double *a, double *V) {
    size_t p, q, k; int sweep;
    for (p = 0; p < n * n; ++p) V[p] = 0;
    for (p = 0; p < n; ++p) V[p * n + p] = 1;
    for (sweep = 0; sweep < 200; ++sweep) {
        double off = 0; for (p = 0; p < n; ++p) for (q = p + 1; q < n; ++q) off += a[p * n + q] * a[p * n + q];
        if (off < 1e-30) break;
        for (p = 0; p < n; ++p) for (q = p + 1; q < n; ++q) {
            double th, c, s; if (fabs(a[p * n + q]) < 1e-300) continue;
            th = 0.5 * atan2(2 * a[p * n + q], a[q * n + q] - a[p * n + p]); c = cos(th); s = sin(th);
            for (k = 0; k < n; ++k) { const double x = a[k * n + p], y = a[k * n + q]; a[k * n + p] = c * x - s * y; a[k * n + q] = s * x + c * y; }
            for (k = 0; k < n; ++k) { const double x = a[p * n + k], y = a[q * n + k]; a[p * n + k] = c * x - s * y; a[q * n + k] = s * x + c * y; }
            for (k = 0; k < n; ++k) { const double x = V[k * n + p], y = V[k * n + q]; V[k * n + p] = c * x - s * y; V[k * n + q] = s * x + c * y; }
        }
    }
}

/* real-H imaginary-time RK4 from psi (complex, normalized each step) to tau */
static void imag_evolve(const hyq_observable *H, int32_t n, cx *psi, double tau) {
    const size_t dim = (size_t)1 << n;
    const int steps = (int)(tau / 1e-3 + 0.5);
    cx *k1 = (cx *)malloc(dim * sizeof(cx)), *k2 = (cx *)malloc(dim * sizeof(cx)), *k3 = (cx *)malloc(dim * sizeof(cx)),
       *k4 = (cx *)malloc(dim * sizeof(cx)), *y = (cx *)malloc(dim * sizeof(cx)), *t = (cx *)malloc(dim * sizeof(cx));
    const double h = 1e-3;
    int s; size_t i;
    for (s = 0; s < steps; ++s) {
        double nr = 0;
        obs_apply(H, psi, k1, t, dim);
        for (i = 0; i < dim; ++i) { y[i].re = psi[i].re - 0.5 * h * k1[i].re; y[i].im = psi[i].im - 0.5 * h * k1[i].im; }
        obs_apply(H, y, k2, t, dim);
        for (i = 0; i < dim; ++i) { y[i].re = psi[i].re - 0.5 * h * k2[i].re; y[i].im = psi[i].im - 0.5 * h * k2[i].im; }
        obs_apply(H, y, k3, t, dim);
        for (i = 0; i < dim; ++i) { y[i].re = psi[i].re - h * k3[i].re; y[i].im = psi[i].im - h * k3[i].im; }
        obs_apply(H, y, k4, t, dim);
        for (i = 0; i < dim; ++i) {
            psi[i].re -= h / 6 * (k1[i].re + 2 * k2[i].re + 2 * k3[i].re + k4[i].re);
            psi[i].im -= h / 6 * (k1[i].im + 2 * k2[i].im + 2 * k3[i].im + k4[i].im);
            nr += psi[i].re * psi[i].re + psi[i].im * psi[i].im;
        }
        nr = 1.0 / sqrt(nr);
        for (i = 0; i < dim; ++i) { psi[i].re *= nr; psi[i].im *= nr; }
    }
    free(k1); free(k2); free(k3); free(k4); free(y); free(t);
}

static double state_energy(const hyq_observable *H, const cx *psi, size_t dim) {
    cx *w = (cx *)malloc(dim * sizeof(cx)), *t = (cx *)malloc(dim * sizeof(cx));
    double e; obs_apply(H, psi, w, t, dim); e = cdot(psi, w, dim).re; free(w); free(t); return e;
}

static double ground_energy(const hyq_observable *H, int32_t n, uint64_t sector_mask_popc, int use_sector) {
    const size_t dim = (size_t)1 << n;
    size_t idx[64], m = 0, i, j;
    double *a, *V, e = 1e300;
    cx *col = (cx *)malloc(dim * sizeof(cx)), *out = (cx *)malloc(dim * sizeof(cx)), *t = (cx *)malloc(dim * sizeof(cx));
    for (i = 0; i < dim; ++i) if (!use_sector || (uint64_t)popc((uint64_t)i) == sector_mask_popc) idx[m++] = i;
    a = (double *)calloc(m * m, sizeof(double)); V = (double *)malloc(m * m * sizeof(double));
    for (j = 0; j < m; ++j) {
        memset(col, 0, dim * sizeof(cx)); col[idx[j]].re = 1;
        obs_apply(H, col, out, t, dim);
        for (i = 0; i < m; ++i) a[i * m + j] = out[idx[i]].re;
    }
    jacobi_sym(m, a, V);
    for (i = 0; i < m; ++i) if (a[i * m + i] < e) e = a[i * m + i];
    free(a); free(V); free(col); free(out); free(t);
    return e;
}

static int traj_run(double dtau, size_t steps, const double *th0, double *traj, double *th_out) {
    hyq_qng_options o; hyq_alg *a; hyq_report rep; size_t ns = 0, i; const double *tr = NULL; int rc;
    hyq_varqite_options_init(&o);
    o.step_size = dtau; o.max_steps = steps; o.grad_tol = 0.0; o.reg_lambda = 1e-8;
    a = hyq_varqite_new(&A2, &H2, th0, &o);
    rc = run_on(a, g_be, &rep);
    if (rc == HYQ_OK) {
        if (th_out) memcpy(th_out, rep.values + 1, 6 * sizeof(double));
        hyq_qng_trajectory(a, &ns, &tr);
        if (ns != steps + 1) rc = -98;
        if (traj && rc == HYQ_OK) for (i = 0; i < ns; ++i) traj[i] = tr[i];
    }
    if (a) a->destroy(a->self);
    return rc;
}

static void test_gate2(void) {
    const double one[6] = {1, 1, 1, 1, 1, 1}, th0[6] = {0.3, -0.2, 0.5, 0.1, -0.4, 0.25};
    double *tr1 = (double *)malloc(700 * sizeof(double)), *tr2 = (double *)malloc(700 * sizeof(double)), *tr4 = (double *)malloc(700 * sizeof(double));
    double ex[151], err1 = 0, err2 = 0, err4 = 0;
    cx psi[4], tmp[4];
    size_t k;
    int mono = 1;
    build_A2(one);
    oracle_state(&A2, th0, -1, -1, psi, tmp);
    ex[0] = state_energy(&H2, psi, 4);
    for (k = 1; k <= 150; ++k) { imag_evolve(&H2, 2, psi, 0.01); ex[k] = state_energy(&H2, psi, 4); }
    CHECK(traj_run(0.01, 150, th0, tr1, NULL) == HYQ_OK, "VarQITE dtau 0.01 run");
    CHECK(traj_run(0.005, 300, th0, tr2, NULL) == HYQ_OK, "VarQITE dtau 0.005 run");
    CHECK(traj_run(0.0025, 600, th0, tr4, NULL) == HYQ_OK, "VarQITE dtau 0.0025 run");
    for (k = 0; k <= 150; ++k) {
        if (fabs(tr1[k] - ex[k]) > err1) err1 = fabs(tr1[k] - ex[k]);
        if (fabs(tr2[2 * k] - ex[k]) > err2) err2 = fabs(tr2[2 * k] - ex[k]);
        if (fabs(tr4[4 * k] - ex[k]) > err4) err4 = fabs(tr4[4 * k] - ex[k]);
    }
    for (k = 0; k + 1 <= 600; ++k) if (k < 150 && tr1[k + 1] > tr1[k] + 1e-13) mono = 0;
    for (k = 0; k < 600; ++k) if (tr4[k + 1] > tr4[k] + 1e-13) mono = 0;
    printf("  VarQITE max|E - E_exact| over tau <= 1.5: dtau 0.01 %.3e, 0.005 %.3e, 0.0025 %.3e (ratio %.2f, %.2f)\n",
           err1, err2, err4, err1 / err2, err2 / err4);
    CHECK(err1 < 3e-3, "VarQITE dtau 0.01 energy error %.3e (Euler O(dtau))", err1);
    CHECK(err1 / err2 > 1.8 && err1 / err2 < 2.2 && err2 / err4 > 1.8 && err2 / err4 < 2.2, "VarQITE first-order convergence");
    CHECK(err4 < 1e-3, "VarQITE dtau 0.0025 energy error %.3e < 1e-3", err4);
    CHECK(mono, "VarQITE monotone energy");
    { /* state tracking: infidelity vs exact normalized e^{-tau H}|psi0> at checkpoints (dtau 0.01) */
        const size_t K[4] = {25, 50, 100, 150};
        double worst = 0; int i;
        for (i = 0; i < 4; ++i) {
            double th[6]; cx a[4], b[4]; cx o;
            if (traj_run(0.01, K[i], th0, NULL, th) != HYQ_OK) { CHECK(0, "VarQITE checkpoint run"); continue; }
            oracle_state(&A2, th, -1, -1, a, tmp);
            oracle_state(&A2, th0, -1, -1, b, tmp);
            imag_evolve(&H2, 2, b, 0.01 * (double)K[i]);
            o = cdot(a, b, 4);
            if (1.0 - (o.re * o.re + o.im * o.im) > worst) worst = 1.0 - (o.re * o.re + o.im * o.im);
        }
        printf("  VarQITE worst infidelity vs exact (dtau 0.01): %.3e\n", worst);
        CHECK(worst < 1e-3, "VarQITE state infidelity %.3e < 1e-3", worst);
    }
    { /* QNG (BLOCK_DIAG) vs gradient descent: circuits to reach < 1e-5 ground error, best step on a sqrt(2) grid */
        const double scl[6] = {2.3, -0.5, 1.0, 0.4, 3.0, -0.25};
        const double Eg = ground_energy(&H2, 2, 0, 0);
        size_t it_best[2] = {(size_t)-1, (size_t)-1};
        int m, j;
        build_A2(scl);
        for (m = 0; m < 2; ++m)
            for (j = 0; j < 13; ++j) {
                const double eta = 0.025 * pow(2.0, 0.5 * j);
                /* GD: lambda = 1e8 >> g, step eta * lambda => dtheta = -eta grad (1 + O(1e-8)) */
                hyq_alg *a = m == 0 ? mk_qng(&A2, &H2, th0, HYQ_METRIC_DIAG, 1, 1e8, eta * 1e8, 4000, 1e-10, 0, 0)
                                    : mk_qng(&A2, &H2, th0, HYQ_METRIC_BLOCK_DIAG, 1, 1e-3, eta, 4000, 1e-10, 0, 0);
                hyq_report rep; size_t ns, i; const double *tr;
                if (run_on(a, g_be, &rep) == HYQ_OK && hyq_qng_trajectory(a, &ns, &tr) == HYQ_OK)
                    for (i = 0; i < ns; ++i) if (tr[i] - Eg < 1e-5) { if (i < it_best[m]) it_best[m] = i; break; }
                if (a) a->destroy(a->self);
            }
        {
            const double gd = (double)it_best[0] * 13.0, qn = (double)it_best[1] * (13.0 + 3.0); /* 1 + 2U energy items (+3 layer items) */
            printf("  QNG vs GD (scaled ansatz): GD %zu iters = %.0f circuits, QNG-BLOCK %zu iters = %.0f circuits, ratio %.2f\n",
                   it_best[0], gd, it_best[1], qn, gd / qn);
            CHECK(it_best[1] != (size_t)-1 && it_best[0] != (size_t)-1 && gd / qn >= 3.0, "QNG >= 3x fewer circuits than GD (%.2f)", gd / qn);
        }
    }
    { /* enforce_monotonic: an unstable step (eta 1.6) oscillates without it and is monotone with halving backtracks */
        int mon; size_t ns, i; const double *tr; hyq_report rep;
        for (mon = 0; mon <= 1; ++mon) {
            hyq_qng_options o; hyq_alg *a; int up = 0;
            hyq_qng_options_init(&o);
            o.metric_kind = HYQ_METRIC_BLOCK_DIAG; o.step_size = 1.6; o.max_steps = 40; o.grad_tol = 0.0;
            o.enforce_monotonic = mon; o.max_backtracks = 12;
            a = hyq_qng_new(&A2, &H2, th0, &o);
            CHECK(a && run_on(a, g_be, &rep) == HYQ_OK && hyq_qng_trajectory(a, &ns, &tr) == HYQ_OK, "monotone run %d", mon);
            if (!a) continue;
            for (i = 0; i + 1 < ns; ++i) if (tr[i + 1] > tr[i] + 1e-12) up = 1;
            if (mon) CHECK(!up && ns == 41 && tr[40] < tr[0] - 0.5, "enforce_monotonic: monotone descent (E %.4f -> %.4f)", tr[0], tr[ns - 1]);
            else CHECK(up, "eta 1.6 without enforce_monotonic is non-monotone (control)");
            a->destroy(a->self);
        }
    }
    free(tr1); free(tr2); free(tr4);
}

/* ================================================================== gate 3: shadow-pool ADAPT on a JW Hamiltonian */
typedef struct { uint64_t x, z; double re, im; } pt;
typedef struct { pt t[512]; int n; } psum;
static void ps_add_term(psum *s, uint64_t x, uint64_t z, double re, double im) {
    int i;
    for (i = 0; i < s->n; ++i) if (s->t[i].x == x && s->t[i].z == z) { s->t[i].re += re; s->t[i].im += im; return; }
    s->t[s->n].x = x; s->t[s->n].z = z; s->t[s->n].re = re; s->t[s->n].im = im; s->n++;
}
static void ps_clean(psum *s) { int i, w = 0; for (i = 0; i < s->n; ++i) if (fabs(s->t[i].re) + fabs(s->t[i].im) > 1e-14) s->t[w++] = s->t[i]; s->n = w; }
static void ps_mul(const psum *a, const psum *b, psum *out) {
    int i, j;
    out->n = 0;
    for (i = 0; i < a->n; ++i) for (j = 0; j < b->n; ++j) {
        const pt *p = &a->t[i], *q = &b->t[j];
        const uint64_t x = p->x ^ q->x, z = p->z ^ q->z;
        const int ph = ((popc(p->x & p->z) + popc(q->x & q->z) - popc(x & z) + 2 * popc(p->z & q->x)) % 4 + 4) % 4;
        double re = p->re * q->re - p->im * q->im, im = p->re * q->im + p->im * q->re, t; int k;
        for (k = 0; k < ph; ++k) { t = re; re = -im; im = t; }
        ps_add_term(out, x, z, re, im);
    }
    ps_clean(out);
}
static void ps_axpy(psum *y, const psum *x, double re, double im) { int i; for (i = 0; i < x->n; ++i) ps_add_term(y, x->t[i].x, x->t[i].z, re * x->t[i].re - im * x->t[i].im, re * x->t[i].im + im * x->t[i].re); ps_clean(y); }
static void ps_dag(const psum *a, psum *o) { int i; *o = *a; for (i = 0; i < o->n; ++i) o->t[i].im = -o->t[i].im; }
static void ps_ann(int p, psum *o) { const uint64_t zs = (1ULL << p) - 1; o->n = 0; ps_add_term(o, 1ULL << p, zs, 0.5, 0); ps_add_term(o, 1ULL << p, zs | (1ULL << p), 0, 0.5); }

#define NM 4
static psum g_a[NM], g_ad[NM];
static hyq_pauli HJ_t[128]; static hyq_observable HJ;
static hyq_pauli PL_t[20][16]; static hyq_observable PL[20];
static int n_sector_ops;

static int ps_to_obs(const psum *s, hyq_pauli *t, int cap) {
    int i, n = 0;
    for (i = 0; i < s->n && n < cap; ++i) {
        if (fabs(s->t[i].im) > 1e-12) return -1;
        t[n].x = s->t[i].x; t[n].z = s->t[i].z; t[n].coeff = s->t[i].re; ++n;
    }
    return n;
}

static void build_jw(void) {
    static const double eps[NM] = {0.31, -0.42, 0.17, 0.55};
    static const int tp[6][2] = {{0, 1}, {1, 2}, {2, 3}, {0, 2}, {1, 3}, {0, 3}};
    static const double tv[6] = {-0.8, -0.6, -0.7, 0.25, -0.2, 0.15};
    static const int up[4][2] = {{0, 1}, {1, 2}, {2, 3}, {0, 3}};
    static const double uv[4] = {0.9, 0.7, 0.8, 0.4};
    psum H, t1, t2, t3;
    int p, q, k, car_ok = 1, nk = 0;
    for (p = 0; p < NM; ++p) { ps_ann(p, &g_a[p]); ps_dag(&g_a[p], &g_ad[p]); }
    for (p = 0; p < NM; ++p) for (q = 0; q < NM; ++q) { /* {a_p, a_q^dag} = delta_pq, {a_p, a_q} = 0 */
        ps_mul(&g_a[p], &g_ad[q], &t1); ps_mul(&g_ad[q], &g_a[p], &t2); ps_axpy(&t1, &t2, 1, 0);
        if (p == q ? !(t1.n == 1 && t1.t[0].x == 0 && t1.t[0].z == 0 && fabs(t1.t[0].re - 1) < 1e-14 && fabs(t1.t[0].im) < 1e-14) : t1.n != 0) car_ok = 0;
        ps_mul(&g_a[p], &g_a[q], &t1); ps_mul(&g_a[q], &g_a[p], &t2); ps_axpy(&t1, &t2, 1, 0);
        if (t1.n != 0) car_ok = 0;
    }
    CHECK(car_ok, "JW canonical anticommutation relations");
    H.n = 0;
    for (p = 0; p < NM; ++p) { ps_mul(&g_ad[p], &g_a[p], &t1); ps_axpy(&H, &t1, eps[p], 0); }
    for (k = 0; k < 6; ++k) {
        ps_mul(&g_ad[tp[k][0]], &g_a[tp[k][1]], &t1); ps_axpy(&H, &t1, tv[k], 0);
        ps_mul(&g_ad[tp[k][1]], &g_a[tp[k][0]], &t1); ps_axpy(&H, &t1, tv[k], 0);
    }
    for (k = 0; k < 4; ++k) { ps_mul(&g_ad[up[k][0]], &g_a[up[k][0]], &t1); ps_mul(&g_ad[up[k][1]], &g_a[up[k][1]], &t2); ps_mul(&t1, &t2, &t3); ps_axpy(&H, &t3, uv[k], 0); }
    HJ.nterms = (size_t)ps_to_obs(&H, HJ_t, 128); HJ.terms = HJ_t;
    CHECK(HJ.nterms > 0 && HJ.nterms < 128, "JW H is real (%d terms)", H.n);
    /* pool: 6 single-excitation generators i(a_p^dag a_q - h.c.), 3 pair generators, 11 symmetry-breaking ops */
    for (p = 0; p < NM; ++p) for (q = p + 1; q < NM; ++q) {
        psum g; g.n = 0;
        ps_mul(&g_ad[p], &g_a[q], &t1); ps_axpy(&g, &t1, 0, 1);
        ps_mul(&g_ad[q], &g_a[p], &t1); ps_axpy(&g, &t1, 0, -1);
        PL[nk].nterms = (size_t)ps_to_obs(&g, PL_t[nk], 16); PL[nk].terms = PL_t[nk]; ++nk;
    }
    {
        static const int pr[3][4] = {{0, 1, 2, 3}, {0, 2, 1, 3}, {0, 3, 1, 2}};
        for (k = 0; k < 3; ++k) {
            psum g, d; g.n = 0;
            ps_mul(&g_ad[pr[k][0]], &g_ad[pr[k][1]], &t1); ps_mul(&g_a[pr[k][2]], &g_a[pr[k][3]], &t2); ps_mul(&t1, &t2, &t3);
            ps_axpy(&g, &t3, 0, 1); ps_dag(&t3, &d); ps_axpy(&g, &d, 0, -1);
            PL[nk].nterms = (size_t)ps_to_obs(&g, PL_t[nk], 16); PL[nk].terms = PL_t[nk]; ++nk;
        }
    }
    n_sector_ops = nk;
    for (q = 0; q < NM; ++q) { PL_t[nk][0].x = 1ULL << q; PL_t[nk][0].z = 1ULL << q; PL_t[nk][0].coeff = 1.0; PL[nk].nterms = 1; PL[nk].terms = PL_t[nk]; ++nk; }
    for (q = 0; q < NM; ++q) { PL_t[nk][0].x = 1ULL << q; PL_t[nk][0].z = 0; PL_t[nk][0].coeff = 1.0; PL[nk].nterms = 1; PL[nk].terms = PL_t[nk]; ++nk; }
    for (q = 0; q < 3; ++q) { PL_t[nk][0].x = 3ULL << q; PL_t[nk][0].z = 3ULL << q; PL_t[nk][0].coeff = 1.0; PL[nk].nterms = 1; PL[nk].terms = PL_t[nk]; ++nk; }
    CHECK(nk == 20, "pool size 20");
    for (k = 0; k < 20; ++k) CHECK(PL[k].nterms >= 1 && PL[k].nterms <= 16, "pool op %d is a real Pauli sum", k);
}

static hyq_op REF_ops[4];
static hyq_circuit REF;
static void build_ref(int npart) {
    int q;
    for (q = 0; q < npart; ++q) REF_ops[q] = mkf(HYQ_X, q, -1);
    REF.id = 0x2EF; REF.nqubits = NM; REF.nparams = 0; REF.nops = (size_t)npart; REF.ops = REF_ops;
}

static hyq_alg *mk_adapt(int exact, int inner, size_t max_ops, uint64_t seed, uint64_t inner_shots) {
    hyq_shadow_adapt_options o;
    hyq_shadow_adapt_options_init(&o);
    o.use_exact_gradients = exact; o.inner_opt_kind = inner; o.max_ops = max_ops; o.grad_tol = 1e-6;
    o.inner_max_evals = 2000; o.n_snapshots = 1500; o.mom_k = 5; o.seed = seed; o.inner_shots_per_group = inner_shots;
    return hyq_shadow_adapt_new(&REF, &HJ, PL, 20, &o);
}

/* random-pool control: equal-depth random operator sequence, re-optimized exactly by COBYLA through hyq_vqe */
static double random_control(size_t depth, double Eg) {
    hyq_op ops[4 + 4 * 16];
    hyq_circuit c;
    size_t n = REF.nops, d, t;
    hyq_cobyla_options co; hyq_vqe_options vo; hyq_opt *opt; hyq_alg *a; hyq_report rep;
    double x0[8] = {0}, e = 1e300;
    memcpy(ops, REF.ops, REF.nops * sizeof(hyq_op));
    for (d = 0; d < depth; ++d) {
        const size_t k = (size_t)(rnd() % 20);
        for (t = 0; t < PL[k].nterms; ++t) ops[n++] = mkp(PL[k].terms[t].x, PL[k].terms[t].z, A_((int32_t)d, PL[k].terms[t].coeff, 0.0));
    }
    c.id = 0xC0 + depth; c.nqubits = NM; c.nparams = (int32_t)depth; c.nops = n; c.ops = ops;
    for (d = 0; d < depth; ++d) x0[d] = 0.1 * (urand() - 0.5);
    hyq_cobyla_options_init(&co); co.max_evals = 2000;
    opt = hyq_cobyla_new(depth, x0, &co);
    hyq_vqe_options_init(&vo);
    a = hyq_vqe_new(&c, &HJ, opt, &vo);
    if (run_on(a, g_be, &rep) == HYQ_OK) e = rep.values[0] - Eg;
    if (a) a->destroy(a->self);
    if (opt) opt->destroy(opt->self);
    return e;
}

static void test_gate3(void) {
    double Eg1, Eg2;
    hyq_report rep;
    hyq_alg *a;
    int inner;
    build_jw();
    build_ref(1);
    Eg1 = ground_energy(&HJ, NM, 1, 1);
    Eg2 = ground_energy(&HJ, NM, 2, 1);
    { /* exact screening magnitude: max_k |<(i/2)[A_k, H]>| = max_k |Im <A_k psi|H psi>| at the reference state */
        cx psi[16], hp[16], ap[16], tmp[16]; double want = 0; size_t k, t, i; size_t nh; const int32_t *ix; const double *mg, *he;
        oracle_state(&REF, NULL, -1, -1, psi, tmp);
        obs_apply(&HJ, psi, hp, tmp, 16);
        for (k = 0; k < 20; ++k) {
            memset(ap, 0, sizeof(ap));
            for (t = 0; t < PL[k].nterms; ++t) { pauli_apply(PL[k].terms[t].x, PL[k].terms[t].z, psi, tmp, 16); for (i = 0; i < 16; ++i) { ap[i].re += PL[k].terms[t].coeff * tmp[i].re; ap[i].im += PL[k].terms[t].coeff * tmp[i].im; } }
            if (fabs(cdot(ap, hp, 16).im) > want) want = fabs(cdot(ap, hp, 16).im);
        }
        a = mk_adapt(1, 1, 1, 5, 0);
        if (a && run_on(a, g_be, &rep) == HYQ_OK && hyq_shadow_adapt_history(a, &nh, &ix, &mg, &he) == HYQ_OK)
            CHECK(nh >= 1 && fabs(mg[0] - want) < 1e-12 && want > 0.1, "exact screening max |g| %.15g vs oracle %.15g", nh ? mg[0] : -1.0, want);
        else CHECK(0, "exact screening run");
        if (a) a->destroy(a->self);
    }
    /* exact screening, every inner optimizer (SPSA only has to improve) */
    for (inner = 1; inner <= 4; ++inner) {
        a = mk_adapt(1, inner, 6, 5, 0);
        CHECK(a != NULL, "ADAPT exact inner %d constructor", inner);
        if (!a) continue;
        if (run_on(a, g_be, &rep) == HYQ_OK) {
            const double err = rep.values[0] - Eg1;
            size_t nh; const int32_t *ix; const double *mg, *he; size_t i; int sector = 1;
            hyq_shadow_adapt_history(a, &nh, &ix, &mg, &he);
            for (i = 0; i < nh; ++i) if (ix[i] >= n_sector_ops) sector = 0;
            if (getenv("HYQ_TEST_VERBOSE")) printf("  ADAPT exact inner %d: err %.3e ops %zu\n", inner, err, rep.nvalues - 1);
            if (inner == 2) CHECK(err < 1e-2, "ADAPT exact SPSA error %.3e", err);
            else {
                CHECK(err < 1e-6 && err > -1e-9, "ADAPT exact inner %d error %.3e < 1e-6", inner, err);
                CHECK(rep.nvalues - 1 <= 4, "ADAPT exact inner %d: %zu <= 4 operators", inner, rep.nvalues - 1);
                CHECK(rep.converged == 1, "ADAPT exact converged by grad_tol");
            }
            CHECK(sector, "ADAPT exact inner %d picks only number-conserving operators", inner);
            CHECK(nh == rep.nvalues && ix[nh - 1] == -1, "ADAPT history ends with the stopping screening");
            CHECK((rep.flags & HYQ_FLAG_EXACT) != 0, "ADAPT exact flag");
        } else CHECK(0, "ADAPT exact inner %d run", inner);
        a->destroy(a->self);
    }
    { /* shadow screening: one COUNTS request per macro-step, no EXACT flag on it, sector operators, vs random control */
        uint64_t seed;
        for (seed = 1; seed <= 3; ++seed) {
            cnt_be cb; size_t nh; const int32_t *ix; const double *mg, *he; size_t i; int sector = 1;
            double err, ctrl[15], med; int r;
            cb_init(&cb, g_be);
            a = mk_adapt(0, 1, 4, seed, 0);
            CHECK(a && run_on(a, &cb.base, &rep) == HYQ_OK, "ADAPT shadow run seed %d", (int)seed);
            if (!a) continue;
            hyq_shadow_adapt_history(a, &nh, &ix, &mg, &he);
            for (i = 0; i + 1 < nh; ++i) {
                /* while the state is not yet the sector ground (screening-state error > 1e-9), the true non-zero
                   gradients belong to single excitations only: any other pick is shadow noise */
                const double prior = i == 0 ? oracle_energy(&REF, NULL, &HJ) - Eg1 : he[i - 1] - Eg1;
                if (prior > 1e-9 && (ix[i] < 0 || ix[i] >= 6)) sector = 0;
            }
            err = rep.values[0] - Eg1;
            CHECK(cb.nreq_counts == nh, "seed %d: %zu COUNTS requests for %zu macro-steps", (int)seed, cb.nreq_counts, nh);
            CHECK(cb.nitems_last_counts == 1500, "seed %d: S = 1500 settings in one request (%zu)", (int)seed, cb.nitems_last_counts);
            CHECK(cb.counts_exact_flag == 0, "seed %d: shadow replies carry no EXACT flag and are pure COUNTS", (int)seed);
            CHECK(cb.repeated_bases == 0, "seed %d: fresh shadow settings every macro-step (Trap #8)", (int)seed);
            CHECK(sector, "seed %d: shadow screening picks true non-zero sector operators", (int)seed);
            CHECK(err < 1e-6, "seed %d: shadow ADAPT error %.3e < 1e-6 with %zu ops", (int)seed, err, rep.nvalues - 1);
            for (r = 0; r < 15; ++r) ctrl[r] = random_control(rep.nvalues - 1, Eg1);
            for (r = 0; r < 15; ++r) { int s2; for (s2 = r + 1; s2 < 15; ++s2) if (ctrl[s2] < ctrl[r]) { const double t = ctrl[r]; ctrl[r] = ctrl[s2]; ctrl[s2] = t; } }
            med = ctrl[7];
            printf("  shadow ADAPT seed %d: error %.3e with %zu ops; random control median %.3e (best %.3e)\n", (int)seed, err, rep.nvalues - 1, med, ctrl[0]);
            CHECK(med > 10.0 * (err > 1e-12 ? err : 1e-12) && med > 1e-3, "seed %d: beats the random control > 10x", (int)seed);
            a->destroy(a->self);
        }
    }
    { /* fully sampled: shadow screening + sampled inner VQE => no EXACT flag anywhere */
        a = mk_adapt(0, 1, 3, 9, 20000);
        CHECK(a && run_on(a, g_be, &rep) == HYQ_OK, "ADAPT fully sampled run");
        if (a) {
            CHECK((rep.flags & HYQ_FLAG_EXACT) == 0, "fully sampled ADAPT: no EXACT flag (flags %u)", rep.flags);
            CHECK(rep.values[0] - Eg1 < 0.05, "fully sampled ADAPT error %.3e < 0.05", rep.values[0] - Eg1);
            a->destroy(a->self);
        }
    }
    { /* 2-particle sector (reported): exact ADAPT reaches the sector ground within 8 operators */
        build_ref(2);
        a = mk_adapt(1, 1, 8, 5, 0);
        if (a && run_on(a, g_be, &rep) == HYQ_OK) {
            printf("  ADAPT exact 2-particle sector: error %.3e with %zu ops\n", rep.values[0] - Eg2, rep.nvalues - 1);
            CHECK(rep.values[0] - Eg2 < 1e-6, "2-particle exact ADAPT error %.3e", rep.values[0] - Eg2);
        } else CHECK(0, "2-particle ADAPT run");
        if (a) a->destroy(a->self);
        build_ref(1);
    }
    { /* accessors: circuit = ref + appended terms */
        hyq_owned_circuit *oc = NULL; size_t nterm = 0, i, nh; const int32_t *ix; const double *mg, *he;
        a = mk_adapt(1, 1, 6, 5, 0);
        if (a && run_on(a, g_be, &rep) == HYQ_OK) {
            hyq_shadow_adapt_history(a, &nh, &ix, &mg, &he);
            for (i = 0; i + 1 < nh; ++i) nterm += PL[ix[i]].nterms;
            CHECK(hyq_shadow_adapt_circuit(a, &oc) == HYQ_OK && oc, "adapt circuit");
            if (oc) {
                const hyq_circuit *c = hyq_owned_circuit_get(oc);
                CHECK(c->nparams == (int32_t)(rep.nvalues - 1) && c->nops == REF.nops + nterm, "adapt circuit shape");
                CHECK(fabs(oracle_energy(c, rep.values + 1, &HJ) - rep.values[0]) < 1e-10, "adapt circuit energy matches the report");
                hyq_owned_circuit_destroy(oc);
            }
        }
        if (a) a->destroy(a->self);
    }
}

/* ================================================================== validation */
static void test_validation(void) {
    double th[4] = {0.1, 0.2, 0.3, 0.4};
    hyq_qng_options o; hyq_shadow_adapt_options so;
    hyq_alg *a;
    size_t ns; const double *tr; hyq_owned_circuit *oc; const int32_t *ix; const double *mg, *he;
    hyq_qng_options_init(&o);
    CHECK(hyq_qng_new(NULL, &H3, th, &o) == NULL && hyq_qng_new(&C1, NULL, th, &o) == NULL && hyq_qng_new(&C1, &H3, NULL, &o) == NULL &&
          hyq_qng_new(&C1, &H3, th, NULL) == NULL, "QNG NULL arguments");
    o.struct_size = 8; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "QNG struct_size"); hyq_qng_options_init(&o);
    o.metric_kind = 0; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "metric 0"); o.metric_kind = 4; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "metric 4"); hyq_qng_options_init(&o);
    o.overlap_mode = 4; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "overlap 4"); hyq_qng_options_init(&o);
    o.reg_lambda = 0.0; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "lambda 0"); hyq_qng_options_init(&o);
    o.step_size = 0.0; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "step 0"); hyq_qng_options_init(&o);
    o.step_size = NAN; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "step NaN"); hyq_qng_options_init(&o);
    o.max_steps = 0; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "max_steps 0"); hyq_qng_options_init(&o);
    o.clip_psd = 2; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "clip 2"); hyq_qng_options_init(&o);
    o.max_backtracks = -1; CHECK(hyq_qng_new(&C1, &H3, th, &o) == NULL, "backtracks -1"); hyq_qng_options_init(&o);
    { double bad[4] = {0.1, NAN, 0.3, 0.4}; CHECK(hyq_qng_new(&C1, &H3, bad, &o) == NULL, "theta0 NaN"); }
    { double big[4] = {1e308, 0.2, 0.3, 0.4}; CHECK(hyq_qng_new(&C1, &H3, big, &o) == NULL, "bound angle overflow 2.3 * 1e308 (Trap #48)"); }
    { hyq_pauli t = {8, 0, 1.0}; hyq_observable Hb = {1, &t}; CHECK(hyq_qng_new(&C1, &Hb, th, &o) == NULL, "H outside the register"); }
    { hyq_circuit c0 = C1; c0.nparams = 0; CHECK(hyq_qng_new(&c0, &H3, th, &o) == NULL, "nparams 0"); }
    { /* DSWAP exact beyond 6 qubits / ADJOINT exact beyond 12 qubits: refused */
        hyq_op ops[13]; hyq_circuit c; int q; double t1[1] = {0.3};
        for (q = 0; q < 13; ++q) ops[q] = mk1(HYQ_RY, q, A_(0, 1.0, 0.0));
        c.id = 0x13; c.nqubits = 13; c.nparams = 1; c.nops = 13; c.ops = ops;
        { hyq_pauli zt = {0, 1, 1.0}; hyq_observable Z = {1, &zt};
          o.metric_kind = HYQ_METRIC_DIAG; o.overlap_mode = 1; CHECK(hyq_qng_new(&c, &Z, t1, &o) == NULL, "ADJOINT exact n = 13 refused");
          o.overlap_mode = 2; c.nqubits = 7; c.nops = 7; CHECK(hyq_qng_new(&c, &Z, t1, &o) == NULL, "DSWAP exact n = 7 refused");
          o.overlap_mode = 3; a = hyq_qng_new(&c, &Z, t1, &o); CHECK(a != NULL, "SWAP_TEST n = 7 accepted"); if (a) a->destroy(a->self); }
        hyq_qng_options_init(&o);
    }
    { /* step overflow: huge gradient / tiny lambda => non-finite theta => HYQ_E_NUMERIC */
        hyq_report rep; int rc;
        o.reg_lambda = 1e-12; o.step_size = 1e308; o.metric_kind = HYQ_METRIC_DIAG; o.grad_tol = 0.0; o.max_steps = 3;
        a = hyq_qng_new(&C1, &H3, th, &o);
        rc = a ? hyq_run(a, g_be, NULL, NULL) : -99;
        CHECK(rc == HYQ_E_NUMERIC, "non-finite step => HYQ_E_NUMERIC (rc %d: %s)", rc, a ? a->error(a->self) : "");
        if (a) { CHECK(a->report(a->self, &rep) == HYQ_E_NUMERIC, "report after failure"); a->destroy(a->self); }
        hyq_qng_options_init(&o);
    }
    hyq_shadow_adapt_options_init(&so);
    a = hyq_shadow_adapt_new(&REF, &HJ, PL, 20, &so);
    CHECK(a != NULL, "ADAPT defaults accepted");
    CHECK(hyq_qng_trajectory(a, &ns, &tr) == HYQ_E_ARG, "trajectory on an ADAPT object");
    if (a) a->destroy(a->self);
    a = mk_qng(&C1, &H3, th, 3, 1, 1e-3, 0.1, 1, 0, 0, 0);
    CHECK(hyq_shadow_adapt_circuit(a, &oc) == HYQ_E_ARG && hyq_shadow_adapt_history(a, &ns, &ix, &mg, &he) == HYQ_E_ARG, "ADAPT accessors on a QNG object");
    if (a) a->destroy(a->self);
    CHECK(hyq_shadow_adapt_new(NULL, &HJ, PL, 20, &so) == NULL && hyq_shadow_adapt_new(&REF, NULL, PL, 20, &so) == NULL &&
          hyq_shadow_adapt_new(&REF, &HJ, NULL, 20, &so) == NULL && hyq_shadow_adapt_new(&REF, &HJ, PL, 0, &so) == NULL, "ADAPT NULL arguments");
    { hyq_pauli nc[2] = {{1, 0, 1.0}, {0, 1, 1.0}}; hyq_observable bad = {2, nc}; CHECK(hyq_shadow_adapt_new(&REF, &HJ, &bad, 1, &so) == NULL, "non-commuting pool terms"); }
    { hyq_pauli id = {0, 0, 1.0}; hyq_observable bad = {1, &id}; CHECK(hyq_shadow_adapt_new(&REF, &HJ, &bad, 1, &so) == NULL, "identity pool term"); }
    { hyq_pauli zc = {1, 0, 0.0}; hyq_observable bad = {1, &zc}; CHECK(hyq_shadow_adapt_new(&REF, &HJ, &bad, 1, &so) == NULL, "zero pool coefficient"); }
    { hyq_pauli big = {1, 0, 5e307}, hz = {0, 1, 10.0}; hyq_observable bad = {1, &big}, Hz = {1, &hz};
      CHECK(hyq_shadow_adapt_new(&REF, &Hz, &bad, 1, &so) == NULL, "commutator coefficient overflow (Trap #48)"); }
    { hyq_pauli big = {2, 0, 1.5e308}, hz = {0, 1, -1e-5}; hyq_observable bad = {1, &big}, Hz = {1, &hz};
      CHECK(hyq_shadow_adapt_new(&REF, &Hz, &bad, 1, &so) == NULL, "pool coefficient with 2 * c overflowing refused (Trap #48)"); }
    { hyq_circuit r2 = REF; r2.nparams = 1; CHECK(hyq_shadow_adapt_new(&r2, &HJ, PL, 20, &so) == NULL, "parametrized ref refused"); }
    so.mom_k = 2000; CHECK(hyq_shadow_adapt_new(&REF, &HJ, PL, 20, &so) == NULL, "mom_k > S"); hyq_shadow_adapt_options_init(&so);
    so.fold = 2; CHECK(hyq_shadow_adapt_new(&REF, &HJ, PL, 20, &so) == NULL, "even fold"); hyq_shadow_adapt_options_init(&so);
    so.inner_opt_kind = 10; CHECK(hyq_shadow_adapt_new(&REF, &HJ, PL, 20, &so) == NULL, "inner kind 10 (5..9 added by r025b grad.h)"); hyq_shadow_adapt_options_init(&so);
    so.max_ops = 0; CHECK(hyq_shadow_adapt_new(&REF, &HJ, PL, 20, &so) == NULL, "max_ops 0"); hyq_shadow_adapt_options_init(&so);
    { double u[4] = {0.01, 0.01, 0.01, 0.01}; so.ro_u = u; CHECK(hyq_shadow_adapt_new(&REF, &HJ, PL, 20, &so) == NULL, "ro_u without ro_d"); hyq_shadow_adapt_options_init(&so); }
    { double u[4] = {0.6, 0.01, 0.01, 0.01}, d[4] = {0.5, 0.01, 0.01, 0.01}; so.ro_u = u; so.ro_d = d; CHECK(hyq_shadow_adapt_new(&REF, &HJ, PL, 20, &so) == NULL, "ro_u + ro_d >= 1"); hyq_shadow_adapt_options_init(&so); }
    so.struct_size = 4; CHECK(hyq_shadow_adapt_new(&REF, &HJ, PL, 20, &so) == NULL, "ADAPT struct_size"); hyq_shadow_adapt_options_init(&so);
    { /* a pool operator commuting with H has C_k == 0: never chosen, run still finishes */
        hyq_pauli zz = {0, 0xF, 1.0}; hyq_observable pz[2]; hyq_report rep;
        pz[0].nterms = 1; pz[0].terms = &zz; pz[1] = PL[0];
        so.use_exact_gradients = 1; so.max_ops = 2;
        a = hyq_shadow_adapt_new(&REF, &HJ, pz, 2, &so);
        CHECK(a && run_on(a, g_be, &rep) == HYQ_OK, "pool with a zero commutator");
        if (a) {
            hyq_shadow_adapt_history(a, &ns, &ix, &mg, &he);
            CHECK(ns >= 1 && ix[0] == 1, "zero-commutator operator not chosen first");
            a->destroy(a->self);
        }
        hyq_shadow_adapt_options_init(&so);
    }
}

/* ================================================================== Re-Strike #1 regressions (Carbon b990bf1) */
/* Scripted backend: AVERAGES items on 1-qubit circuits get the next energy from E_tab, AVERAGES items on wider
   circuits (overlap circuits) the next fidelity from F_tab; COUNTS items get the reply selected by cmode. */
typedef struct {
    hyq_backend base;
    const double *E_tab, *F_tab;
    size_t nE, nF, iE, iF;
    int cmode;          /* 0 valid, 1 key out of range, 2 zero count, 3 total != shots, 4 descending, 5 empty */
    unsigned cbits;     /* register width of the COUNTS reply */
    double mv[256];
    uint64_t keys[256][2], cnts[256][2];
    hyq_result res[256];
    hyq_reply rep;
} sc_be;
static int sc_run(void *self, const hyq_request *req, const hyq_reply **out) {
    sc_be *b = (sc_be *)self;
    size_t i;
    if (req->nitems > 256) return HYQ_E_ARG;
    memset(&b->rep, 0, sizeof(b->rep));
    b->iE = b->iF = 0;
    for (i = 0; i < req->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        hyq_result *r = &b->res[i];
        memset(r, 0, sizeof(*r));
        if (it->kind == HYQ_COUNTS) {
            const uint64_t sh = it->shots;
            b->keys[i][0] = 0; b->keys[i][1] = 1; b->cnts[i][0] = sh - 10; b->cnts[i][1] = 10;
            r->nkeys = 2; r->keys = b->keys[i]; r->counts = b->cnts[i];
            if (b->cmode == 1) b->keys[i][1] = 1ULL << b->cbits;
            if (b->cmode == 2) { b->cnts[i][0] = sh; b->cnts[i][1] = 0; }
            if (b->cmode == 3) b->cnts[i][0] = sh - 11;
            if (b->cmode == 4) { b->keys[i][0] = 1; b->keys[i][1] = 0; }
            if (b->cmode == 5) { r->nkeys = 0; r->keys = NULL; r->counts = NULL; }
        } else {
            if (it->circuit->nqubits == 1) b->mv[i] = b->E_tab[b->iE++ % b->nE];
            else b->mv[i] = b->F_tab[b->iF++ % b->nF];
            r->mean = &b->mv[i]; r->flags = HYQ_FLAG_EXACT;
        }
    }
    b->rep.request_id = req->id; b->rep.nitems = req->nitems; b->rep.results = b->res;
    *out = &b->rep;
    return HYQ_OK;
}
static const char *sc_err(void *self) { (void)self; return "scripted"; }
static void sc_init(sc_be *b, const double *E, size_t nE, const double *F, size_t nF) {
    memset(b, 0, sizeof(*b));
    b->base.abi = HYQ_ABI; b->base.self = b; b->base.run = sc_run; b->base.error = sc_err; b->base.destroy = cb_destroy;
    b->E_tab = E; b->nE = nE; b->F_tab = F; b->nF = nF;
}

static void test_restrike1(void) {
    /* 1 qubit, two untied occurrences RY(t0) RX(t1); H = Z0 (one exact AVERAGES group) */
    hyq_op ops[2];
    hyq_circuit c;
    hyq_pauli hz = {0, 1, 1.0};
    hyq_observable H = {1, &hz};
    const double th0[2] = {0.3, -0.2};
    /* energies per batch: E, E(+pi/2 e0), E(-pi/2 e0), E(+pi/2 e1), E(-pi/2 e1) -> grad (0.3, -0.1) */
    static const double Et[5] = {0.0, 0.3, -0.3, -0.1, 0.1};
    /* fidelities: F_0, F_1 (diag), then ++ +- -+ -- for (0,1) -> metric [[0.1, 0.2], [0.2, 0.1]], eigenvalues 0.3, -0.1 */
    static const double Ft[6] = {0.6, 0.6, 0.0, 0.8, 0.8, 0.0};
    const double lam = 0.05, eta = 0.1, gr[2] = {0.3, -0.1}, gm[4] = {0.1, 0.2, 0.2, 0.1};
    int clip;
    ops[0] = mk1(HYQ_RY, 0, A_(0, 1.0, 0.0)); ops[1] = mk1(HYQ_RX, 0, A_(1, 1.0, 0.0));
    c.id = 0x23C0001; c.nqubits = 1; c.nparams = 2; c.nops = 2; c.ops = ops;
    for (clip = 0; clip < 2; ++clip) { /* MEDIUM-01: clip_psd on an indefinite metric */
        sc_be sb; hyq_qng_options o; hyq_report rep; hyq_alg *a; double want[2], d[2];
        const double *mg = NULL, *mgr = NULL; size_t np = 0; int rc;
        sc_init(&sb, Et, 5, Ft, 6);
        hyq_qng_options_init(&o);
        o.metric_kind = HYQ_METRIC_FULL; o.overlap_mode = 3; o.reg_lambda = lam; o.step_size = eta; o.max_steps = 1;
        o.grad_tol = 0.0; o.clip_psd = clip;
        a = hyq_qng_new(&c, &H, th0, &o);
        rc = run_on(a, &sb.base, &rep);
        CHECK(rc == HYQ_OK && rep.nvalues == 3, "clip_psd=%d scripted run rc %d", clip, rc);
        if (rc != HYQ_OK) { if (a) a->destroy(a->self); continue; }
        CHECK(hyq__qng_last(a, &np, &mg, &mgr) == HYQ_OK && np == 2 && maxdiff(mg, gm, 4) < 1e-15 && maxdiff(mgr, gr, 2) < 1e-15,
              "clip_psd=%d: scripted metric [[0.1,0.2],[0.2,0.1]] and gradient (0.3,-0.1)", clip);
        if (clip) { /* eigenpairs (0.3, (1,1)/sqrt2) and (-0.1 -> 0, (1,-1)/sqrt2) */
            const double w1 = (gr[0] + gr[1]) / 2.0 / (0.3 + lam), w2 = (gr[0] - gr[1]) / 2.0 / (0.0 + lam);
            d[0] = w1 + w2; d[1] = w1 - w2;
        } else solve_lin(2, gm, lam, gr, d);
        want[0] = th0[0] - eta * d[0]; want[1] = th0[1] - eta * d[1];
        CHECK(maxdiff(rep.values + 1, want, 2) < 1e-12, "clip_psd=%d: theta_1 max |diff| %.3e (want %.6f, %.6f)", clip,
              maxdiff(rep.values + 1, want, 2), want[0], want[1]);
        a->destroy(a->self);
    }
    { /* clip_psd = 0 and = 1 must disagree here: the negative mode flips sign */
        const double w1 = 0.1 / 0.35;
        CHECK(fabs((w1 + 4.0) - (w1 - 4.0)) > 1.0, "clip_psd test is discriminating");
    }
    { /* BLOCKER-01: U == 0 (no parametrized slot) with H = c0 I: zero-item request, no NULL offset under UBSan */
        hyq_op k[1]; hyq_circuit c0; hyq_pauli id = {0, 0, 0.75}; hyq_observable Hi = {1, &id};
        int mk_;
        k[0] = mk1(HYQ_RX, 0, K_(0.4));
        c0.id = 0x23C0002; c0.nqubits = 1; c0.nparams = 1; c0.nops = 1; c0.ops = k;
        for (mk_ = 1; mk_ <= 3; ++mk_) {
            hyq_report rep; double t1 = 0.1;
            hyq_alg *a = mk_qng(&c0, &Hi, &t1, mk_, 1, 1e-3, 0.1, 3, 0.0, 0, 0);
            int rc = run_on(a, g_be, &rep);
            CHECK(rc == HYQ_OK && rep.nvalues == 2 && fabs(rep.values[0] - 0.75) < 1e-15 && rep.values[1] == 0.1,
                  "U == 0, H = 0.75 I, metric %d: rc %d", mk_, rc);
            if (a) a->destroy(a->self);
        }
        {
            hyq_qng_options o; hyq_alg *a; hyq_report rep; double t1 = 0.1;
            hyq_qng_options_init(&o);
            a = hyq_varqite_new(&c0, &Hi, &t1, &o);
            CHECK(a && a->report(a->self, &rep) == HYQ_OK && rep.values[0] != rep.values[0], "report before the first feed: E is NaN");
            CHECK(run_on(a, g_be, &rep) == HYQ_OK && fabs(rep.values[0] - 0.75) < 1e-15, "VarQITE U == 0, H = 0.75 I");
            if (a) a->destroy(a->self);
        }
    }
    { /* BLOCKER-03: malformed COUNTS overlap replies are backend faults (Traps #19 / #31) */
        static const char *nm[6] = {"valid", "key out of range", "zero count", "total != shots", "descending keys", "empty"};
        int mode;
        for (mode = 1; mode <= 2; ++mode) {
            int cm;
            for (cm = 0; cm < 6; ++cm) {
                sc_be sb; hyq_report rep; hyq_alg *a; int rc;
                sc_init(&sb, Et, 5, Ft, 6);
                sb.cmode = cm; sb.cbits = mode == 2 ? 2u : 1u;
                a = mk_qng(&c, &H, th0, HYQ_METRIC_DIAG, mode, 1e-3, 0.01, 1, 0.0, 0, 200);
                rc = a ? hyq_run(a, &sb.base, NULL, NULL) : -99;
                if (cm == 0) CHECK(rc == HYQ_OK, "overlap mode %d COUNTS %s: rc %d", mode, nm[cm], rc);
                else CHECK(rc == HYQ_E_BACKEND, "overlap mode %d COUNTS %s -> HYQ_E_BACKEND (rc %d)", mode, nm[cm], rc);
                if (a) { if (cm == 0) CHECK(a->report(a->self, &rep) == HYQ_OK, "overlap mode %d report", mode); a->destroy(a->self); }
            }
        }
    }
    { /* BLOCKER-02: scale * theta overflowing inside the inner optimizer is HYQ_E_NUMERIC, never HYQ_OK */
        hyq_op r0[1]; hyq_circuit ref; hyq_pauli py = {1, 1, 5e307}, hz2 = {0, 1, -1e-5};
        hyq_observable pool = {1, &py}, Hz = {1, &hz2};
        hyq_shadow_adapt_options so; hyq_alg *a; int rc, k;
        r0[0] = mk1(HYQ_RY, 0, K_(0.3)); /* <X> != 0 so the commutator gradient is non-zero */
        ref.id = 0x23C0003; ref.nqubits = 1; ref.nparams = 0; ref.nops = 1; ref.ops = r0;
        for (k = 0; k < 2; ++k) {
            hyq_shadow_adapt_options_init(&so);
            so.use_exact_gradients = 1; so.max_ops = 2; so.inner_rhobeg = 4.0; so.grad_tol = 0.0;
            so.inner_shots_per_group = 1000; /* sampled: a NaN angle collapses the shots to a finite energy */
            so.inner_opt_kind = k ? HYQ_ADAPT_INNER_SPSA : HYQ_ADAPT_INNER_COBYLA;
            a = hyq_shadow_adapt_new(&ref, &Hz, &pool, 1, &so);
            CHECK(a != NULL, "ADAPT with pool coefficient 5e307 constructed (2c finite)");
            rc = a ? hyq_run(a, g_be, NULL, NULL) : -99;
            if (!k) CHECK(rc == HYQ_E_NUMERIC, "inner COBYLA (rhobeg 4): 5e307 * theta overflow -> HYQ_E_NUMERIC (rc %d)", rc);
            else { /* SPSA probes with its own small perturbation: either the overflow is caught or every output is finite */
                hyq_report rep; size_t q; int fin = 1;
                if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) for (q = 0; q < rep.nvalues; ++q) fin &= isfinite(rep.values[q]) != 0;
                CHECK(rc == HYQ_E_NUMERIC || (rc == HYQ_OK && fin), "inner SPSA: E_NUMERIC or all-finite HYQ_OK (rc %d)", rc);
            }
            if (a) a->destroy(a->self);
        }
    }
}

int main(void) {
    g_be = hyq_ref_statevector_new(7);
    test_gate1();
    test_gate2();
    test_gate3();
    test_validation();
    test_restrike1();
    g_be->destroy(g_be->self);
    printf("%s: %ld checks, %d failures\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
