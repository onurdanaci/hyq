/* alg/src/ansatz.c - hyq/ansatz.h circuit builders: HEA, single-bond RY-CZ, number-preserving fabrics (qubit Givens,
   spin-adapted QNP), Trotterized UCCSD with algebraic Jordan-Wigner lowering, five feature maps with the bilinear
   expander, bitstring / amplitude state preparation, Trotter circuits and the QAOA ansatz.

   Fermionic excitations: T is a product of JW factors a+_m = X_m (I + Z_m)/2 Z_{<m}, a_m = X_m (I - Z_m)/2 Z_{<m},
   expanded in the X^x Z^z basis with exact dyadic coefficients ((X^x1 Z^z1)(X^x2 Z^z2) = (-1)^popc(z1 & x2)
   X^(x1^x2) Z^(z1^z2)); T - T^dagger is rewritten on Hermitian Paulis P = i^popc(x & z) X^x Z^z as i sum_P c_P P
   (c_P real, checked), and the strings are checked to commute, so exp(s theta (T - T^dagger)) =
   prod_P PAULI_ROT(P, -2 s c_P theta) exactly. Pure C99, no mutable global state. */
#include "hyq/ansatz.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define AN_PI 3.14159265358979323846
#define AN_MAX_OPS 20000000.0

/* ------------------------------------------------------------------ emitter */
typedef struct { hyq_op *o; size_t n, cap; int bad; } an_em;

static void an_push(an_em *e, hyq_op op) {
    if (e->bad) return;
    if ((double)e->n >= AN_MAX_OPS) { e->bad = HYQ_E_ARG; return; }
    if (e->n == e->cap) {
        const size_t nc = e->cap ? 2 * e->cap : 64;
        hyq_op *o2 = (hyq_op *)realloc(e->o, nc * sizeof(hyq_op));
        if (!o2) { e->bad = HYQ_E_MEMORY; return; }
        e->o = o2; e->cap = nc;
    }
    e->o[e->n++] = op;
}
static hyq_angle an_k(double v) { hyq_angle a; a.param = -1; a.reserved = 0; a.scale = 0.0; a.shift = v; return a; }
static hyq_angle an_p(int32_t p, double scale) { hyq_angle a; a.param = p; a.reserved = 0; a.scale = scale; a.shift = 0.0; return a; }
static hyq_op an_op(int32_t g, int32_t q0, int32_t q1) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) o.a[a] = an_k(0.0);
    return o;
}
static void e1(an_em *e, int32_t g, int32_t q) { an_push(e, an_op(g, q, -1)); }
static void e1a(an_em *e, int32_t g, int32_t q, hyq_angle a) { hyq_op o = an_op(g, q, -1); o.a[0] = a; an_push(e, o); }
static void e2(an_em *e, int32_t g, int32_t q0, int32_t q1) { an_push(e, an_op(g, q0, q1)); }
static int an_ctz(uint64_t v) { int c = 0; if (!v) return 64; while (!(v & 1ULL)) { v >>= 1; ++c; } return c; }
static int an_popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }
static uint64_t an_low(int32_t n) { return n >= 64 ? ~0ULL : ((1ULL << n) - 1ULL); }
static void epr(an_em *e, uint64_t x, uint64_t z, hyq_angle a) {
    hyq_op o = an_op(HYQ_PAULI_ROT, an_ctz(x | z), -1);
    o.x = x; o.z = z; o.a[0] = a;
    an_push(e, o);
}
static void an_xbits(an_em *e, uint64_t mask) {
    int32_t q;
    for (q = 0; q < 64; ++q) if ((mask >> q) & 1ULL) e1(e, HYQ_X, q);
}

static int an_finish(an_em *e, int32_t nq, int64_t np, hyq_owned_circuit **out) {
    hyq_circuit c;
    int rc;
    if (e->bad) { free(e->o); return e->bad; }
    if (np < 0 || np > INT32_MAX) { free(e->o); return HYQ_E_ARG; }
    c.id = 1; c.nqubits = nq; c.nparams = (int32_t)np; c.nops = e->n; c.ops = e->o;
    rc = hyq_owned_circuit_new(&c, out);
    free(e->o);
    e->o = NULL;
    return rc;
}

/* ------------------------------------------------------------------ pair topologies */
/* writes pairs (if p != NULL) and returns their number, or -1 for a bad topology */
static int64_t an_pairs(int32_t n, int32_t topo, int32_t *p) {
    int64_t k = 0; int32_t i, j, par;
    if (n < 2) return 0;
    switch (topo) {
    case HYQ_TOPO_LINEAR: for (i = 0; i + 1 < n; ++i) { if (p) { p[2 * k] = i; p[2 * k + 1] = i + 1; } ++k; } return k;
    case HYQ_TOPO_RING:
        for (i = 0; i + 1 < n; ++i) { if (p) { p[2 * k] = i; p[2 * k + 1] = i + 1; } ++k; }
        if (n >= 3) { if (p) { p[2 * k] = n - 1; p[2 * k + 1] = 0; } ++k; }
        return k;
    case HYQ_TOPO_BRICK:
        for (par = 0; par < 2; ++par) for (i = par; i + 1 < n; i += 2) { if (p) { p[2 * k] = i; p[2 * k + 1] = i + 1; } ++k; }
        return k;
    case HYQ_TOPO_FULL: for (i = 0; i < n; ++i) for (j = i + 1; j < n; ++j) { if (p) { p[2 * k] = i; p[2 * k + 1] = j; } ++k; } return k;
    default: return -1;
    }
}

/* ================================================================== Pauli algebra */
typedef struct { double re, im; uint64_t x, z; } an_term;
typedef struct { an_term *t; size_t n, cap; } an_sum;

static int an_sum_add(an_sum *s, double re, double im, uint64_t x, uint64_t z) {
    size_t i;
    for (i = 0; i < s->n; ++i) if (s->t[i].x == x && s->t[i].z == z) { s->t[i].re += re; s->t[i].im += im; return 0; }
    if (s->n == s->cap) {
        const size_t nc = s->cap ? 2 * s->cap : 16;
        an_term *t2 = (an_term *)realloc(s->t, nc * sizeof(an_term));
        if (!t2) return HYQ_E_MEMORY;
        s->t = t2; s->cap = nc;
    }
    s->t[s->n].re = re; s->t[s->n].im = im; s->t[s->n].x = x; s->t[s->n].z = z; ++s->n;
    return 0;
}

/* generator strings of one excitation: T = prod_k f_k (modes[k], dag[k] = 1 creation), returns T - T^dagger =
   i sum c_P P on Hermitian Paulis in out (c in .re). HYQ_E_NUMERIC if c_P is not real or two strings anticommute. */
static int an_excitation(const int32_t *modes, const int *dag, int k, an_sum *out) {
    an_sum cur = {NULL, 0, 0}, nxt = {NULL, 0, 0};
    size_t i, j;
    int f, rc = 0;
    out->n = 0;
    if (an_sum_add(&cur, 1.0, 0.0, 0, 0) < 0) return HYQ_E_MEMORY;
    for (f = 0; f < k; ++f) {
        const uint64_t bit = 1ULL << modes[f], low = bit - 1ULL;
        const double s2 = dag[f] ? 0.5 : -0.5; /* a+ = X (I + Z)/2 Z_<, a = X (I - Z)/2 Z_< */
        nxt.n = 0;
        for (i = 0; i < cur.n; ++i) {
            int b;
            for (b = 0; b < 2; ++b) {
                const uint64_t fx = bit, fz = low | (b ? bit : 0ULL);
                const double c = b ? s2 : 0.5;
                const double sg = (an_popc(cur.t[i].z & fx) & 1) ? -1.0 : 1.0;
                if (an_sum_add(&nxt, sg * c * cur.t[i].re, sg * c * cur.t[i].im, cur.t[i].x ^ fx, cur.t[i].z ^ fz) < 0) { rc = HYQ_E_MEMORY; goto done; }
            }
        }
        { an_sum t = cur; cur = nxt; nxt = t; }
    }
    for (i = 0; i < cur.n; ++i) {
        const uint64_t x = cur.t[i].x, z = cur.t[i].z;
        const int w = an_popc(x & z) & 3;
        /* d = c - conj(c) (-1)^w; T - T^dag = sum d X^x Z^z = sum d (-i)^w P; c_P = d (-i)^(w+1) */
        double dr = cur.t[i].re - ((w & 1) ? -cur.t[i].re : cur.t[i].re);
        double di = cur.t[i].im + ((w & 1) ? -cur.t[i].im : cur.t[i].im);
        double pr, pi; int m;
        for (m = 0; m < w + 1; ++m) { const double tr = di, ti = -dr; dr = tr; di = ti; } /* multiply by -i */
        pr = dr; pi = di;
        if (pi != 0.0) { rc = HYQ_E_NUMERIC; goto done; }
        if (pr == 0.0) continue;
        if (an_sum_add(out, pr, 0.0, x, z) < 0) { rc = HYQ_E_MEMORY; goto done; }
    }
    for (i = 0; i < out->n; ++i) for (j = i + 1; j < out->n; ++j) {
        const int sp = an_popc(out->t[i].x & out->t[j].z) + an_popc(out->t[i].z & out->t[j].x);
        if (sp & 1) { rc = HYQ_E_NUMERIC; goto done; }
    }
done:
    free(cur.t); free(nxt.t);
    return rc;
}

/* exp(s theta_param (T - T^dagger)) for the generator strings g */
static void an_emit_exc(an_em *e, const an_sum *g, int32_t param, double s) {
    size_t i;
    for (i = 0; i < g->n; ++i) epr(e, g->t[i].x, g->t[i].z, an_p(param, -2.0 * s * g->t[i].re));
}

/* ================================================================== HEA */
void hyq_hea_options_init(hyq_hea_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->layers = 1; o->rot_kind = HYQ_ROT_RY_RZ; o->entangler_gate = HYQ_CX; o->topology = HYQ_TOPO_LINEAR; o->final_rot_layer = 1;
}
static int an_rot_arity(int32_t k) { return k == HYQ_ROT_RY ? 1 : k == HYQ_ROT_RY_RZ || k == HYQ_ROT_RX_RZ ? 2 : k == HYQ_ROT_U3 ? 3 : 0; }
static int an_hea_ok(int32_t n, const hyq_hea_options *o) {
    size_t i;
    if (!o || o->struct_size != sizeof(*o) || n < 1 || n > 62) return 0;
    if (o->layers < 1 || o->layers > 100000 || !an_rot_arity(o->rot_kind)) return 0;
    if (o->entangler_gate != HYQ_CX && o->entangler_gate != HYQ_CZ && o->entangler_gate != HYQ_ECR) return 0;
    if (o->final_rot_layer != 0 && o->final_rot_layer != 1) return 0;
    if (o->topology == HYQ_TOPO_CUSTOM) {
        if (o->npairs == 0 || !o->pairs || o->npairs > 100000) return 0;
        for (i = 0; i < o->npairs; ++i) {
            const int32_t a = o->pairs[2 * i], b = o->pairs[2 * i + 1];
            if (a < 0 || a >= n || b < 0 || b >= n || a == b) return 0;
        }
    } else if (an_pairs(n, o->topology, NULL) < 0) return 0;
    return 1;
}
int32_t hyq_ansatz_hea_nparams(int32_t n, const hyq_hea_options *o) {
    double np;
    if (!an_hea_ok(n, o)) return HYQ_E_ARG;
    np = (double)(o->layers + o->final_rot_layer) * (double)n * (double)an_rot_arity(o->rot_kind);
    return np > (double)INT32_MAX ? HYQ_E_ARG : (int32_t)np;
}
static void an_rot_layer(an_em *e, int32_t n, int32_t kind, int32_t base) {
    const int ar = an_rot_arity(kind);
    int32_t q;
    for (q = 0; q < n; ++q) {
        const int32_t p = base + q * ar;
        switch (kind) {
        case HYQ_ROT_RY: e1a(e, HYQ_RY, q, an_p(p, 1.0)); break;
        case HYQ_ROT_RY_RZ: e1a(e, HYQ_RY, q, an_p(p, 1.0)); e1a(e, HYQ_RZ, q, an_p(p + 1, 1.0)); break;
        case HYQ_ROT_RX_RZ: e1a(e, HYQ_RX, q, an_p(p, 1.0)); e1a(e, HYQ_RZ, q, an_p(p + 1, 1.0)); break;
        default: { hyq_op o = an_op(HYQ_U3, q, -1); o.a[0] = an_p(p, 1.0); o.a[1] = an_p(p + 1, 1.0); o.a[2] = an_p(p + 2, 1.0); an_push(e, o); }
        }
    }
}
int hyq_ansatz_hea_new(int32_t n, const hyq_hea_options *o, hyq_owned_circuit **out) {
    an_em e = {NULL, 0, 0, 0};
    int32_t *pr = NULL, l, np;
    int64_t npairs, k;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    np = hyq_ansatz_hea_nparams(n, o);
    if (np < 0) return HYQ_E_ARG;
    if (o->topology == HYQ_TOPO_CUSTOM) npairs = (int64_t)o->npairs;
    else {
        npairs = an_pairs(n, o->topology, NULL);
        pr = (int32_t *)malloc((size_t)(npairs ? 2 * npairs : 1) * sizeof(int32_t));
        if (!pr) return HYQ_E_MEMORY;
        an_pairs(n, o->topology, pr);
    }
    for (l = 0; l < o->layers; ++l) {
        an_rot_layer(&e, n, o->rot_kind, l * n * an_rot_arity(o->rot_kind));
        for (k = 0; k < npairs; ++k) {
            const int32_t *pp = pr ? pr + 2 * k : o->pairs + 2 * k;
            e2(&e, o->entangler_gate, pp[0], pp[1]);
        }
    }
    if (o->final_rot_layer) an_rot_layer(&e, n, o->rot_kind, o->layers * n * an_rot_arity(o->rot_kind));
    free(pr);
    return an_finish(&e, n, np, out);
}

/* ================================================================== RY-CZ (Trap #1) */
int32_t hyq_ansatz_ry_cz_default_bonds(int32_t n) {
    if (n < 1 || n > 62) return HYQ_E_ARG;
    if (n == 1) return 0;
    if (n == 2) return 1;
    if (n > 21) return HYQ_E_ARG; /* 2^(n-1) bonds: beyond any useful circuit size */
    return (1 << (n - 1)) + n - 3;
}
int hyq_ansatz_ry_cz_new(int32_t n, int32_t nbonds, uint64_t init, hyq_owned_circuit **out) {
    an_em e = {NULL, 0, 0, 0};
    int32_t q, placed, par;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (n < 1 || n > 62 || (init & ~an_low(n))) return HYQ_E_ARG;
    if (nbonds < 0) return HYQ_E_ARG;
    if (nbonds == 0) { nbonds = hyq_ansatz_ry_cz_default_bonds(n); if (nbonds < 0) return HYQ_E_ARG; } /* brief: 0 => default */
    if ((n == 1 && nbonds > 0) || nbonds > 1000000) return HYQ_E_ARG;
    an_xbits(&e, init);
    for (q = 0; q < n; ++q) e1a(&e, HYQ_RY, q, an_p(q, 1.0));
    for (placed = 0, par = 0; placed < nbonds; par ^= 1)
        for (q = par; q < n - 1 && placed < nbonds; q += 2, ++placed) {
            const int32_t p0 = n + 2 * placed;
            e2(&e, HYQ_CZ, q, q + 1);
            e1a(&e, HYQ_RY, q, an_p(p0, 1.0));
            e1a(&e, HYQ_RY, q + 1, an_p(p0 + 1, 1.0));
        }
    return an_finish(&e, n, (int64_t)n + 2 * (int64_t)nbonds, out);
}

/* ================================================================== NP fabrics */
int32_t hyq_ansatz_np_fabric_nparams(int32_t n, int32_t kind, int32_t layers) {
    if (layers < 1 || layers > 1000000) return HYQ_E_ARG;
    if (kind == HYQ_NP_QUBIT_GIVENS) { if (n < 2 || n > 62) return HYQ_E_ARG; return (int32_t)((int64_t)layers * (n - 1) > INT32_MAX ? HYQ_E_ARG : layers * (n - 1)); }
    if (kind == HYQ_NP_SPIN_ADAPTED_QNP) { if (n < 4 || n > 62 || (n & 1)) return HYQ_E_ARG; return (int32_t)((int64_t)layers * (n - 2) > INT32_MAX ? HYQ_E_ARG : layers * (n - 2)); }
    return HYQ_E_ARG;
}
int hyq_ansatz_np_fabric_new(int32_t n, int32_t kind, int32_t layers, uint64_t init, hyq_owned_circuit **out) {
    an_em e = {NULL, 0, 0, 0};
    const int32_t np = hyq_ansatz_np_fabric_nparams(n, kind, layers);
    int32_t l, par, i, p = 0;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (np < 0 || (init & ~an_low(n))) return HYQ_E_ARG;
    an_xbits(&e, init);
    if (kind == HYQ_NP_QUBIT_GIVENS) {
        for (l = 0; l < layers; ++l) for (par = 0; par < 2; ++par) for (i = par; i + 1 < n; i += 2, ++p) {
            const uint64_t a = 1ULL << i, b = 1ULL << (i + 1);
            epr(&e, a | b, b, an_p(p, 0.5));  /* X_i Y_{i+1}: exp(-i theta/4 X Y)  */
            epr(&e, a | b, a, an_p(p, -0.5)); /* Y_i X_{i+1}: exp(+i theta/4 Y X)  */
        }
    } else {
        const int32_t M = n / 2;
        an_sum gpx = {NULL, 0, 0}, ga = {NULL, 0, 0}, gb = {NULL, 0, 0};
        int rc = 0;
        for (l = 0; l < layers && !rc; ++l) for (par = 0; par < 2 && !rc; ++par) for (i = par; i + 1 < M && !rc; i += 2, p += 2) {
            const int32_t w0 = 2 * i;
            const int32_t mpx[4] = {w0 + 2, w0 + 3, w0 + 1, w0}; const int dpx[4] = {1, 1, 0, 0};
            const int32_t ma[2] = {w0 + 2, w0}, mb[2] = {w0 + 3, w0 + 1}; const int dh[2] = {1, 0};
            if ((rc = an_excitation(mpx, dpx, 4, &gpx)) < 0 || (rc = an_excitation(ma, dh, 2, &ga)) < 0 ||
                (rc = an_excitation(mb, dh, 2, &gb)) < 0) break;
            an_emit_exc(&e, &gpx, p, 0.5);     /* pair exchange (phi_k)       */
            an_emit_exc(&e, &ga, p + 1, 0.5);  /* alpha hopping (theta_k)     */
            an_emit_exc(&e, &gb, p + 1, 0.5);  /* beta hopping (theta_k)      */
        }
        free(gpx.t); free(ga.t); free(gb.t);
        if (rc < 0) { free(e.o); return rc; }
    }
    return an_finish(&e, n, np, out);
}

/* ================================================================== UCCSD */
void hyq_uccsd_options_init(hyq_uccsd_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->n_modes = 4; o->n_alpha = 1; o->n_beta = 1;
    o->spin_order = HYQ_SPIN_INTERLEAVED; o->variant = HYQ_UCCSD_SPIN_CONSERVING;
    o->trotter_steps = 1; o->trotter_order = 1; o->hf_override = 0;
}
static int an_ucc_ok(const hyq_uccsd_options *o) {
    int32_t ns;
    if (!o || o->struct_size != sizeof(*o)) return 0;
    if (o->n_modes < 4 || o->n_modes > 62 || (o->n_modes & 1)) return 0;
    ns = o->n_modes / 2;
    if (o->n_alpha < 0 || o->n_alpha > ns || o->n_beta < 0 || o->n_beta > ns) return 0;
    if (o->spin_order != HYQ_SPIN_INTERLEAVED && o->spin_order != HYQ_SPIN_BLOCKED) return 0;
    if (o->variant != HYQ_UCCSD_SPIN_CONSERVING && o->variant != HYQ_UCCSD_SINGLET) return 0;
    if (o->variant == HYQ_UCCSD_SINGLET && o->n_alpha != o->n_beta) return 0;
    if (o->trotter_steps < 1 || o->trotter_steps > 1000000 || (o->trotter_order != 1 && o->trotter_order != 2)) return 0;
    if (o->hf_override & ~an_low(o->n_modes)) return 0;
    if (o->hf_override) { /* the override must sit in the declared (N_alpha, N_beta) sector */
        int32_t k, na = 0, nb = 0;
        for (k = 0; k < ns; ++k) {
            const int32_t am = o->spin_order == HYQ_SPIN_BLOCKED ? k : 2 * k, bm = o->spin_order == HYQ_SPIN_BLOCKED ? ns + k : 2 * k + 1;
            na += (int32_t)(o->hf_override >> am & 1); nb += (int32_t)(o->hf_override >> bm & 1);
        }
        if (na != o->n_alpha || nb != o->n_beta) return 0;
    }
    return 1;
}
static double an_c2(double v) { return v * (v - 1.0) / 2.0; }
int32_t hyq_ansatz_uccsd_nparams(const hyq_uccsd_options *o) {
    double np, oa, ob, va, vb;
    if (!an_ucc_ok(o)) return HYQ_E_ARG;
    oa = o->n_alpha; ob = o->n_beta; va = o->n_modes / 2 - oa; vb = o->n_modes / 2 - ob;
    if (o->variant == HYQ_UCCSD_SPIN_CONSERVING) np = oa * va + ob * vb + an_c2(oa) * an_c2(va) + an_c2(ob) * an_c2(vb) + oa * va * ob * vb;
    else { const double s = oa * va; np = 2.0 * s + an_c2(s); }
    return np > 1e8 ? HYQ_E_ARG : (int32_t)np;
}

/* one excitation of the UCCSD list: up to 4 factors, owning parameter */
typedef struct { int32_t m[4]; int d[4]; int k; int32_t param; } an_exc;

/* enumerate excitations (ex == NULL: count only) */
static size_t an_ucc_list(const hyq_uccsd_options *o, an_exc *ex) {
    const int32_t ns = o->n_modes / 2, oa = o->n_alpha, ob = o->n_beta;
    const int blk = o->spin_order == HYQ_SPIN_BLOCKED;
#define AMODE(k) (blk ? (k) : 2 * (k))
#define BMODE(k) (blk ? ns + (k) : 2 * (k) + 1)
#define SMODE(s, k) ((s) ? BMODE(k) : AMODE(k))
#define PUT(P, M0, D0, M1, D1, M2, D2, M3, D3, K) do { if (ex) { an_exc *x_ = &ex[ne]; x_->param = (P); x_->k = (K); \
        x_->m[0] = (M0); x_->d[0] = (D0); x_->m[1] = (M1); x_->d[1] = (D1); x_->m[2] = (M2); x_->d[2] = (D2); \
        x_->m[3] = (M3); x_->d[3] = (D3); } ++ne; } while (0)
    size_t ne = 0;
    int32_t p = 0, i, j, a, b, s;
    if (o->variant == HYQ_UCCSD_SPIN_CONSERVING) {
        for (s = 0; s < 2; ++s) { const int32_t occ = s ? ob : oa;
            for (i = 0; i < occ; ++i) for (a = occ; a < ns; ++a, ++p) PUT(p, SMODE(s, a), 1, SMODE(s, i), 0, 0, 0, 0, 0, 2); }
        for (s = 0; s < 2; ++s) { const int32_t occ = s ? ob : oa;
            for (i = 0; i < occ; ++i) for (j = i + 1; j < occ; ++j) for (a = occ; a < ns; ++a) for (b = a + 1; b < ns; ++b, ++p)
                PUT(p, SMODE(s, a), 1, SMODE(s, b), 1, SMODE(s, j), 0, SMODE(s, i), 0, 4); }
        for (i = 0; i < oa; ++i) for (a = oa; a < ns; ++a) for (j = 0; j < ob; ++j) for (b = ob; b < ns; ++b, ++p)
            PUT(p, AMODE(a), 1, BMODE(b), 1, BMODE(j), 0, AMODE(i), 0, 4);
    } else {
        const int32_t O = oa, V = ns - oa, nsg = O * V;
        int32_t u, v;
        for (u = 0; u < nsg; ++u) { const int32_t vs = O + u / O, os = u % O; /* (p virt, q occ): p outer, q inner */
            for (s = 0; s < 2; ++s) PUT(u, SMODE(s, vs), 1, SMODE(s, os), 0, 0, 0, 0, 0, 2); }
        for (u = 0; u < nsg; ++u) { const int32_t vs = O + u / O, os = u % O;
            for (s = 0; s < 2; ++s) PUT(nsg + u, SMODE(s, vs), 1, SMODE(s, os), 0, SMODE(1 - s, vs), 1, SMODE(1 - s, os), 0, 4); }
        p = 2 * nsg;
        for (u = 0; u < nsg; ++u) for (v = u + 1; v < nsg; ++v, ++p) {
            const int32_t v1 = O + u / O, o1 = u % O, v2 = O + v / O, o2 = v % O;
            int sa, sb;
            for (sa = 0; sa < 2; ++sa) for (sb = 0; sb < 2; ++sb) {
                const int32_t v1a = SMODE(sa, v1), o1a = SMODE(sa, o1), v2b = SMODE(sb, v2), o2b = SMODE(sb, o2);
                if (v1a == v2b || o1a == o2b) continue;
                PUT(p, v1a, 1, o1a, 0, v2b, 1, o2b, 0, 4);
            }
        }
        (void)j; (void)a; (void)b; (void)i;
    }
#undef PUT
#undef SMODE
#undef BMODE
#undef AMODE
    return ne;
}

int hyq_ansatz_uccsd_new(const hyq_uccsd_options *o, hyq_owned_circuit **out) {
    an_em e = {NULL, 0, 0, 0};
    an_exc *ex;
    an_sum *gen;
    size_t ne, i;
    int32_t np, st, q;
    int rc = 0;
    uint64_t ref;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    np = hyq_ansatz_uccsd_nparams(o);
    if (np < 0) return HYQ_E_ARG;
    ne = an_ucc_list(o, NULL);
    ex = (an_exc *)calloc(ne ? ne : 1, sizeof(an_exc));
    gen = (an_sum *)calloc(ne ? ne : 1, sizeof(an_sum));
    if (!ex || !gen) { free(ex); free(gen); return HYQ_E_MEMORY; }
    an_ucc_list(o, ex);
    for (i = 0; i < ne && !rc; ++i) rc = an_excitation(ex[i].m, ex[i].d, ex[i].k, &gen[i]);
    if (!rc) {
        if (o->hf_override) ref = o->hf_override;
        else {
            const int32_t ns = o->n_modes / 2;
            ref = 0;
            for (q = 0; q < o->n_alpha; ++q) ref |= 1ULL << (o->spin_order == HYQ_SPIN_BLOCKED ? q : 2 * q);
            for (q = 0; q < o->n_beta; ++q) ref |= 1ULL << (o->spin_order == HYQ_SPIN_BLOCKED ? ns + q : 2 * q + 1);
        }
        an_xbits(&e, ref);
        for (st = 0; st < o->trotter_steps; ++st) {
            const double r = (double)o->trotter_steps;
            if (o->trotter_order == 1) for (i = 0; i < ne; ++i) an_emit_exc(&e, &gen[i], ex[i].param, 1.0 / r);
            else {
                for (i = 0; i < ne; ++i) an_emit_exc(&e, &gen[i], ex[i].param, 0.5 / r);
                for (i = ne; i-- > 0;) an_emit_exc(&e, &gen[i], ex[i].param, 0.5 / r);
            }
        }
    }
    for (i = 0; i < ne; ++i) free(gen[i].t);
    free(gen); free(ex);
    if (rc < 0) { free(e.o); return rc; }
    return an_finish(&e, o->n_modes, np, out);
}

/* ================================================================== feature maps */
void hyq_fmap_spec_init(hyq_fmap_spec *s) {
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->struct_size = sizeof(*s);
    s->kind = HYQ_FMAP_ZZ; s->nqubits = 2; s->nfeatures = 2; s->reps = 1; s->rot_gate = HYQ_RY;
    s->entanglement = 0; s->trainable = 0; s->weights = NULL; s->paulis = NULL;
}
static int32_t an_fm_topo(const hyq_fmap_spec *s) {
    if (s->entanglement) return s->entanglement;
    return s->kind == HYQ_FMAP_REUPLOAD ? HYQ_TOPO_LINEAR : HYQ_TOPO_FULL;
}
/* PAULI templates: fills codes (pairs of letters 1 X 2 Y 3 Z, second 0 for 1-letter), returns count or < 0 */
static int an_fm_templates(const char *p, int32_t *codes, int cap) {
    int n = 0;
    if (!p) p = "Z,ZZ";
    while (*p) {
        int32_t c0 = 0, c1 = 0;
        while (*p == ' ') ++p;
        if (*p == 'X' || *p == 'Y' || *p == 'Z') { c0 = *p == 'X' ? 1 : *p == 'Y' ? 2 : 3; ++p; } else return -1;
        if (*p == 'X' || *p == 'Y' || *p == 'Z') { c1 = *p == 'X' ? 1 : *p == 'Y' ? 2 : 3; ++p; }
        while (*p == ' ') ++p;
        if (*p == ',') ++p; else if (*p) return -1;
        if (n >= cap) return -1;
        codes[2 * n] = c0; codes[2 * n + 1] = c1; ++n;
    }
    return n > 0 ? n : -1;
}
static int an_fm_ok(const hyq_fmap_spec *s) {
    int32_t codes[64];
    if (!s || s->struct_size != sizeof(*s)) return 0;
    if (s->nfeatures < 1 || s->nqubits < 1 || s->nqubits > 62 || s->reps < 1 || s->reps > 100000) return 0;
    if (s->trainable != 0 && s->trainable != 1) return 0;
    if (s->entanglement && s->entanglement != HYQ_TOPO_LINEAR && s->entanglement != HYQ_TOPO_RING && s->entanglement != HYQ_TOPO_FULL) return 0;
    switch (s->kind) {
    case HYQ_FMAP_ANGLE: return s->nqubits == s->nfeatures && s->reps == 1 && !s->trainable &&
                                (s->rot_gate == HYQ_RX || s->rot_gate == HYQ_RY || s->rot_gate == HYQ_RZ);
    case HYQ_FMAP_REUPLOAD:
        if (s->nfeatures > 1000000) return 0;
        if (s->weights) { int64_t k; for (k = 0; k < (int64_t)s->reps * s->nqubits; ++k) if (!isfinite(s->weights[k])) return 0; }
        return 1;
    case HYQ_FMAP_ZZ: case HYQ_FMAP_IQP: return s->nqubits == s->nfeatures && !s->trainable;
    case HYQ_FMAP_PAULI: return s->nqubits == s->nfeatures && !s->trainable && an_fm_templates(s->paulis, codes, 32) > 0;
    default: return 0;
    }
}
int32_t hyq_fmap_npairs(const hyq_fmap_spec *s) {
    int32_t codes[64]; int nt, t, two = 0;
    if (!an_fm_ok(s)) return HYQ_E_ARG;
    if (s->kind == HYQ_FMAP_ANGLE || s->kind == HYQ_FMAP_REUPLOAD) return 0;
    if (s->kind == HYQ_FMAP_PAULI) { nt = an_fm_templates(s->paulis, codes, 32); for (t = 0; t < nt; ++t) if (codes[2 * t + 1]) two = 1; if (!two) return 0; }
    return (int32_t)an_pairs(s->nqubits, an_fm_topo(s), NULL);
}
int32_t hyq_fmap_nfeatures_expanded(const hyq_fmap_spec *s) {
    const int32_t np = hyq_fmap_npairs(s);
    return np < 0 ? np : s->nfeatures + np;
}
int32_t hyq_fmap_nparams(const hyq_fmap_spec *s) {
    const int32_t w = hyq_fmap_nfeatures_expanded(s);
    double t;
    if (w < 0) return w;
    t = (double)w + (s->kind == HYQ_FMAP_REUPLOAD && s->trainable ? 2.0 * s->reps * s->nqubits : 0.0);
    return t > (double)INT32_MAX ? HYQ_E_ARG : (int32_t)t;
}
int hyq_fmap_expand_features(const hyq_fmap_spec *s, const double *X, size_t N, size_t d, double *Y) {
    const int32_t np = hyq_fmap_npairs(s);
    int32_t *pr = NULL;
    size_t i, w;
    int64_t k;
    if (np < 0 || !X || !Y || N == 0 || d != (size_t)s->nfeatures) return HYQ_E_ARG;
    w = d + (size_t)np;
    if (w == 0 || N > SIZE_MAX / sizeof(double) / w) return HYQ_E_ARG; /* N * w (>= N * d) doubles: no size_t wrap */
    {   /* aliasing: Y may equal X only when no pair features are appended or N == 1; no other overlap */
        const uintptr_t x0 = (uintptr_t)X, x1 = x0 + N * d * sizeof(double), y0 = (uintptr_t)Y, y1 = y0 + N * w * sizeof(double);
        if (x0 < y1 && y0 < x1 && !(X == Y && (np == 0 || N == 1))) return HYQ_E_ARG;
    }
    for (i = 0; i < N * d; ++i) if (!isfinite(X[i])) return HYQ_E_NUMERIC;
    if (np > 0) {
        pr = (int32_t *)malloc(2 * (size_t)np * sizeof(int32_t));
        if (!pr) return HYQ_E_MEMORY;
        an_pairs(s->nqubits, an_fm_topo(s), pr);
    }
    for (i = 0; i < N; ++i) {
        const double *x = X + i * d;
        double *y = Y + i * w;
        memmove(y, x, d * sizeof(double)); /* X == Y only when np == 0 or N == 1 (checked above) */
        for (k = 0; k < np; ++k) {
            const double a = x[pr[2 * k]], b = x[pr[2 * k + 1]];
            y[d + (size_t)k] = s->kind == HYQ_FMAP_IQP ? a * b : (AN_PI - a) * (AN_PI - b);
            if (!isfinite(y[d + (size_t)k])) { free(pr); return HYQ_E_NUMERIC; }
        }
    }
    free(pr);
    return HYQ_OK;
}
static uint64_t an_pmask(int32_t code, int32_t q, uint64_t *z) {
    const uint64_t b = 1ULL << q;
    if (code == 2 || code == 3) *z |= b;
    return (code == 1 || code == 2) ? b : 0ULL;
}
int hyq_fmap_new(const hyq_fmap_spec *s, hyq_owned_circuit **out) {
    an_em e = {NULL, 0, 0, 0};
    int32_t *pr = NULL, codes[64], np, npairs, n, d, r, q, nt = 0, t;
    int64_t k, npr = 0;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    np = hyq_fmap_nparams(s);
    if (np < 0) return HYQ_E_ARG;
    n = s->nqubits; d = s->nfeatures; npairs = hyq_fmap_npairs(s);
    npr = an_pairs(n, an_fm_topo(s), NULL);
    if (npr > 0) {
        pr = (int32_t *)malloc(2 * (size_t)npr * sizeof(int32_t));
        if (!pr) return HYQ_E_MEMORY;
        an_pairs(n, an_fm_topo(s), pr);
    }
    if (s->kind == HYQ_FMAP_PAULI) nt = an_fm_templates(s->paulis, codes, 32);
    switch (s->kind) {
    case HYQ_FMAP_ANGLE:
        for (q = 0; q < n; ++q) e1a(&e, s->rot_gate, q, an_p(q, 1.0));
        break;
    case HYQ_FMAP_REUPLOAD:
        for (r = 0; r < s->reps; ++r) {
            for (q = 0; q < n; ++q) {
                const int32_t f = (int32_t)(((int64_t)r * n + q) % d);
                const double w = s->weights ? s->weights[(size_t)r * (size_t)n + (size_t)q] : 1.0;
                e1a(&e, HYQ_RY, q, an_p(f, w));
                if (s->trainable) {
                    const int32_t tp = d + 2 * (r * n + q);
                    e1a(&e, HYQ_RY, q, an_p(tp, 1.0));
                    e1a(&e, HYQ_RZ, q, an_p(tp + 1, 1.0));
                }
            }
            for (k = 0; k < npr; ++k) e2(&e, HYQ_CZ, pr[2 * k], pr[2 * k + 1]);
        }
        break;
    default: /* ZZ, IQP, PAULI */
        for (r = 0; r < s->reps; ++r) {
            for (q = 0; q < n; ++q) e1(&e, HYQ_H, q);
            if (s->kind == HYQ_FMAP_PAULI) {
                for (t = 0; t < nt; ++t) {
                    if (!codes[2 * t + 1]) for (q = 0; q < n; ++q) { uint64_t z = 0; const uint64_t x = an_pmask(codes[2 * t], q, &z); epr(&e, x, z, an_p(q, 2.0)); }
                    else for (k = 0; k < npairs; ++k) {
                        uint64_t z = 0, x = an_pmask(codes[2 * t], pr[2 * k], &z);
                        x |= an_pmask(codes[2 * t + 1], pr[2 * k + 1], &z);
                        epr(&e, x, z, an_p(d + (int32_t)k, 2.0));
                    }
                }
            } else {
                for (q = 0; q < n; ++q) e1a(&e, HYQ_RZ, q, an_p(q, 2.0));
                for (k = 0; k < npairs; ++k) { hyq_op o = an_op(HYQ_RZZ, pr[2 * k], pr[2 * k + 1]); o.a[0] = an_p(d + (int32_t)k, 2.0); an_push(&e, o); }
            }
        }
    }
    free(pr);
    return an_finish(&e, n, np, out);
}

/* ================================================================== state preparation */
int hyq_prep_bitstring_new(int32_t n, uint64_t mask, hyq_owned_circuit **out) {
    an_em e = {NULL, 0, 0, 0};
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (n < 1 || n > 62 || (mask & ~an_low(n))) return HYQ_E_ARG;
    an_xbits(&e, mask);
    return an_finish(&e, n, 0, out);
}
static uint64_t an_gray(uint64_t i) { return i ^ (i >> 1); }
/* uniformly controlled rotation g in {RY, RZ} on target t with controls t+1 .. t+kc (control value j: bit i <-> qubit
   t+1+i), angles th[0 .. 2^kc - 1]; Gray-code decomposition alpha = 2^-kc sum_j (-1)^popc(j & gray(i)) th_j */
static int an_ucr(an_em *e, int32_t g, int32_t t, int32_t kc, const double *th) {
    const size_t m = (size_t)1 << kc;
    size_t i, j;
    double *al;
    if (kc == 0) { if (th[0] != 0.0) e1a(e, g, t, an_k(th[0])); return 0; }
    al = (double *)malloc(m * sizeof(double));
    if (!al) return HYQ_E_MEMORY;
    for (i = 0; i < m; ++i) {
        double acc = 0.0; const uint64_t gi = an_gray(i);
        for (j = 0; j < m; ++j) acc += (an_popc((uint64_t)j & gi) & 1) ? -th[j] : th[j];
        al[i] = acc / (double)m;
    }
    for (i = 0; i < m; ++i) {
        const uint64_t diff = an_gray(i) ^ an_gray((i + 1) % m);
        e1a(e, g, t, an_k(al[i]));
        e2(e, HYQ_CX, t + 1 + an_ctz(diff), t);
    }
    free(al);
    return 0;
}
int hyq_prep_amplitudes_new(int32_t n, const double *vec, int32_t is_complex, hyq_owned_circuit **out) {
    an_em e = {NULL, 0, 0, 0};
    size_t D, k, j;
    double *mag, *ph, *th, *blk, nrm = 0.0;
    int32_t t;
    int rc = 0;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (n < 1 || n > 16 || !vec || (is_complex != 0 && is_complex != 1)) return HYQ_E_ARG;
    D = (size_t)1 << n;
    mag = (double *)malloc(D * sizeof(double)); ph = (double *)malloc(D * sizeof(double));
    th = (double *)malloc(D * sizeof(double)); blk = (double *)malloc(2 * D * sizeof(double));
    if (!mag || !ph || !th || !blk) { rc = HYQ_E_MEMORY; goto done; }
    for (k = 0; k < D; ++k) {
        const double re = is_complex ? vec[2 * k] : vec[k], im = is_complex ? vec[2 * k + 1] : 0.0;
        if (!isfinite(re) || !isfinite(im)) { rc = HYQ_E_ARG; goto done; }
        mag[k] = hypot(re, im);
        ph[k] = mag[k] > 0.0 ? atan2(im, re) : 0.0;
        nrm = hypot(nrm, mag[k]);
    }
    if (!(nrm > 0.0) || !isfinite(nrm)) { rc = HYQ_E_ARG; goto done; }
    /* magnitudes: targets n-1 .. 0, controls = the qubits above the target */
    for (t = n - 1; t >= 0; --t) {
        const int32_t kc = n - 1 - t;
        const size_t nb = (size_t)1 << kc;
        for (j = 0; j < nb; ++j) { blk[2 * j] = 0.0; blk[2 * j + 1] = 0.0; }
        for (k = 0; k < D; ++k) { const size_t jj = k >> (t + 1); const int bt = (int)((k >> t) & 1); blk[2 * jj + (size_t)bt] = hypot(blk[2 * jj + (size_t)bt], mag[k]); }
        for (j = 0; j < nb; ++j) th[j] = 2.0 * atan2(blk[2 * j + 1], blk[2 * j]);
        if ((rc = an_ucr(&e, HYQ_RY, t, kc, th)) < 0) goto done;
    }
    /* phases: diag(e^{i ph}) = global * prod_t UCRZ(target t, controls above): RZ(ph_odd - ph_even), mean passed up */
    for (t = 0; t < n; ++t) {
        const int32_t kc = n - 1 - t;
        const size_t nb = (size_t)1 << kc;
        for (j = 0; j < nb; ++j) { th[j] = ph[2 * j + 1] - ph[2 * j]; ph[j] = 0.5 * (ph[2 * j] + ph[2 * j + 1]); }
        if ((rc = an_ucr(&e, HYQ_RZ, t, kc, th)) < 0) goto done;
    }
done:
    free(mag); free(ph); free(th); free(blk);
    if (rc < 0) { free(e.o); return rc; }
    return an_finish(&e, n, 0, out);
}

/* ================================================================== Trotter */
static int an_obs_ok(const hyq_observable *H, int32_t n) {
    size_t t;
    if (!H || (H->nterms > 0 && !H->terms)) return 0;
    for (t = 0; t < H->nterms; ++t) if (((H->terms[t].x | H->terms[t].z) & ~an_low(n)) || !isfinite(H->terms[t].coeff)) return 0;
    return 1;
}
int hyq_trotter_circuit_new(int32_t n, const hyq_observable *H, double dt, int32_t steps, int32_t order, hyq_owned_circuit **out) {
    an_em e = {NULL, 0, 0, 0};
    int32_t s;
    size_t t;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (n < 1 || n > 62 || !an_obs_ok(H, n) || !isfinite(dt) || steps < 1 || steps > 10000000 || (order != 1 && order != 2)) return HYQ_E_ARG;
    for (s = 0; s < steps; ++s) {
        if (order == 1) {
            for (t = 0; t < H->nterms; ++t) if (H->terms[t].x | H->terms[t].z) epr(&e, H->terms[t].x, H->terms[t].z, an_k(2.0 * H->terms[t].coeff * dt));
        } else {
            for (t = 0; t < H->nterms; ++t) if (H->terms[t].x | H->terms[t].z) epr(&e, H->terms[t].x, H->terms[t].z, an_k(H->terms[t].coeff * dt));
            for (t = H->nterms; t-- > 0;) if (H->terms[t].x | H->terms[t].z) epr(&e, H->terms[t].x, H->terms[t].z, an_k(H->terms[t].coeff * dt));
        }
    }
    return an_finish(&e, n, 0, out);
}

/* ================================================================== QAOA ansatz */
void hyq_qaoa_ansatz_options_init(hyq_qaoa_ansatz_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->depth_p = 1; o->mixer_kind = HYQ_QAOA_ANSATZ_MIXER_X;
}
int hyq_ansatz_qaoa_new(int32_t n, const hyq_observable *C, const hyq_qaoa_ansatz_options *o, hyq_owned_circuit **out) {
    an_em e = {NULL, 0, 0, 0};
    int32_t *pr = NULL, l, q, p;
    int64_t npr = 0, k;
    size_t t;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (n < 1 || n > 62 || !an_obs_ok(C, n) || !o || o->struct_size != sizeof(*o)) return HYQ_E_ARG;
    p = o->depth_p;
    if (p < 1 || p > 100000) return HYQ_E_ARG;
    switch (o->mixer_kind) {
    case HYQ_QAOA_ANSATZ_MIXER_X: break;
    case HYQ_QAOA_ANSATZ_MIXER_XY_RING: if (n < 2 || (o->init_bitstring & ~an_low(n))) return HYQ_E_ARG; break;
    case HYQ_QAOA_ANSATZ_MIXER_XY_CUSTOM:
        if (n < 2 || (o->init_bitstring & ~an_low(n)) || o->npairs == 0 || !o->pairs) return HYQ_E_ARG;
        for (t = 0; t < o->npairs; ++t) { const int32_t a = o->pairs[2 * t], b = o->pairs[2 * t + 1]; if (a < 0 || a >= n || b < 0 || b >= n || a == b) return HYQ_E_ARG; }
        break;
    case HYQ_QAOA_ANSATZ_MIXER_WARM_START:
        if (!o->warm_c_star) return HYQ_E_ARG;
        for (q = 0; q < n; ++q) if (!(o->warm_c_star[q] >= 0.0 && o->warm_c_star[q] <= 1.0)) return HYQ_E_ARG;
        break;
    default: return HYQ_E_ARG;
    }
    if (o->mixer_kind == HYQ_QAOA_ANSATZ_MIXER_XY_RING) {
        npr = an_pairs(n, HYQ_TOPO_RING, NULL);
        pr = (int32_t *)malloc(2 * (size_t)npr * sizeof(int32_t));
        if (!pr) return HYQ_E_MEMORY;
        an_pairs(n, HYQ_TOPO_RING, pr);
    }
    /* initial state */
    if (o->mixer_kind == HYQ_QAOA_ANSATZ_MIXER_X) for (q = 0; q < n; ++q) e1(&e, HYQ_H, q);
    else if (o->mixer_kind == HYQ_QAOA_ANSATZ_MIXER_WARM_START) for (q = 0; q < n; ++q) e1a(&e, HYQ_RY, q, an_k(2.0 * asin(sqrt(o->warm_c_star[q]))));
    else an_xbits(&e, o->init_bitstring);
    for (l = 0; l < p; ++l) {
        for (t = 0; t < C->nterms; ++t) if (C->terms[t].x | C->terms[t].z) epr(&e, C->terms[t].x, C->terms[t].z, an_p(l, 2.0 * C->terms[t].coeff));
        switch (o->mixer_kind) {
        case HYQ_QAOA_ANSATZ_MIXER_X: for (q = 0; q < n; ++q) e1a(&e, HYQ_RX, q, an_p(p + l, 2.0)); break;
        case HYQ_QAOA_ANSATZ_MIXER_WARM_START:
            for (q = 0; q < n; ++q) {
                const double tq = 2.0 * asin(sqrt(o->warm_c_star[q]));
                e1a(&e, HYQ_RY, q, an_k(-tq)); e1a(&e, HYQ_RZ, q, an_p(p + l, -2.0)); e1a(&e, HYQ_RY, q, an_k(tq));
            }
            break;
        default: {
            const int64_t np2 = pr ? npr : (int64_t)o->npairs;
            for (k = 0; k < np2; ++k) {
                const int32_t a = pr ? pr[2 * k] : o->pairs[2 * k], b = pr ? pr[2 * k + 1] : o->pairs[2 * k + 1];
                const uint64_t m = (1ULL << a) | (1ULL << b);
                epr(&e, m, 0, an_p(p + l, 1.0)); /* exp(-i beta XX / 2) */
                epr(&e, m, m, an_p(p + l, 1.0)); /* exp(-i beta YY / 2) */
            }
        }
        }
    }
    free(pr);
    return an_finish(&e, n, 2 * (int64_t)p, out);
}
