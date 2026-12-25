/* alg/src/primitives.c - hyq/primitives.h: Hadamard tests (Pauli, Pauli rotation, unitary, overlap, matrix element)
   and copy-based tests (ancilla / destructive / multi-copy SWAP, generalized Helstrom classifier) as owned,
   content-hashed circuits, plus one-request evaluators.

   Every gate of core.h has an exact controlled lowering (see primitives.h); the only freedom used is a global phase
   of the whole circuit (CP via RZ RZ RZZ, Toffoli with T = RZ(pi/4), SX's e^{i pi/4} as RZ(c, pi/4)), which no
   measurement sees. Angles stay affine in theta: halving / negating a parametric angle scales (scale, shift).

   Pure C99, no mutable global state. */
#include "hyq/primitives.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PR_PI 3.14159265358979323846
#define PR_ID_SALT 0x9E1D0C1A5ULL

struct hyq_owned_circuit {
    hyq_circuit c;
    hyq_op     *ops;
};

/* ------------------------------------------------------------------ helpers */
static uint64_t pr_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static uint64_t pr_h64(uint64_t h, uint64_t v) { return pr_mix(h ^ pr_mix(v)); }
static uint64_t pr_hd(uint64_t h, double d) {
    uint64_t u;
    if (d == 0.0) d = 0.0; /* -0.0 -> +0.0 */
    memcpy(&u, &d, sizeof(u));
    return pr_h64(h, u);
}
static uint64_t pr_clamp_id(uint64_t h) { return h == 0 ? 1 : (h > UINT64_MAX - 3 ? UINT64_MAX - 3 : h); }
static uint64_t pr_lowmask(int32_t n) { return n >= 64 ? ~0ULL : ((1ULL << n) - 1ULL); }
static int pr_popc(uint64_t v) {
    v = v - ((v >> 1) & 0x5555555555555555ULL);
    v = (v & 0x3333333333333333ULL) + ((v >> 2) & 0x3333333333333333ULL);
    v = (v + (v >> 4)) & 0x0f0f0f0f0f0f0f0fULL;
    return (int)((v * 0x0101010101010101ULL) >> 56);
}
static int pr_ctz(uint64_t v) { int c = 0; if (!v) return 64; while (!(v & 1ULL)) { v >>= 1; ++c; } return c; }
static int pr_nang(int32_t g) {
    return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0;
}
static int pr_is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }

/* a valid input circuit: gates, qubits, masks, parameter indices and finite (scale, shift) */
static int pr_check(const hyq_circuit *c) {
    size_t i;
    if (!c || c->nqubits < 1 || c->nqubits > HYQ_PRIM_MAX_QUBITS || c->nparams < 0) return 0;
    if (c->nops > 0 && !c->ops) return 0;
    for (i = 0; i < c->nops; ++i) {
        const hyq_op *op = &c->ops[i];
        int a;
        if (op->gate < HYQ_H || op->gate > HYQ_PAULI_ROT) return 0;
        if (op->gate == HYQ_PAULI_ROT) {
            if (!(op->x | op->z) || ((op->x | op->z) & ~pr_lowmask(c->nqubits))) return 0;
        } else {
            if (op->q[0] < 0 || op->q[0] >= c->nqubits) return 0;
            if (pr_is2q(op->gate) && (op->q[1] < 0 || op->q[1] >= c->nqubits || op->q[1] == op->q[0])) return 0;
        }
        for (a = 0; a < pr_nang(op->gate); ++a) {
            if (op->a[a].param >= c->nparams) return 0;
            if (!isfinite(op->a[a].shift) || (op->a[a].param >= 0 && !isfinite(op->a[a].scale))) return 0;
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ emission */
typedef struct { hyq_op *o; size_t n, cap; int oom; } pe_t;

static void pe_push(pe_t *e, hyq_op op) {
    if (e->oom) return;
    if (e->n == e->cap) {
        const size_t nc = e->cap ? 2 * e->cap : 64;
        hyq_op *o2 = (hyq_op *)realloc(e->o, nc * sizeof(hyq_op));
        if (!o2) { e->oom = 1; return; }
        e->o = o2; e->cap = nc;
    }
    e->o[e->n++] = op;
}
static hyq_angle ang_k(double v) { hyq_angle a; a.param = -1; a.reserved = 0; a.scale = 0.0; a.shift = v; return a; }
/* f * a, re-indexed by poff */
static hyq_angle ang_f(hyq_angle a, double f) {
    hyq_angle r;
    r.param = a.param >= 0 ? a.param : -1; r.reserved = 0;
    r.scale = a.param >= 0 ? f * a.scale : 0.0;
    r.shift = f * a.shift;
    return r;
}
static hyq_op mk(int32_t g, int32_t q0, int32_t q1) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) { o.a[a].param = -1; o.a[a].scale = 0.0; o.a[a].shift = 0.0; }
    return o;
}
static void e1(pe_t *e, int32_t g, int32_t q) { pe_push(e, mk(g, q, -1)); }
static void e1a(pe_t *e, int32_t g, int32_t q, hyq_angle a) { hyq_op o = mk(g, q, -1); o.a[0] = a; pe_push(e, o); }
static void e2(pe_t *e, int32_t g, int32_t q0, int32_t q1) { pe_push(e, mk(g, q0, q1)); }
static void e2a(pe_t *e, int32_t g, int32_t q0, int32_t q1, hyq_angle a) { hyq_op o = mk(g, q0, q1); o.a[0] = a; pe_push(e, o); }
static void epr(pe_t *e, uint64_t x, uint64_t z, hyq_angle a) {
    hyq_op o = mk(HYQ_PAULI_ROT, pr_ctz(x | z), -1);
    o.a[0] = a; o.x = x; o.z = z;
    pe_push(e, o);
}

/* op shifted by qoff qubits and poff parameters, unused slots scrubbed */
static hyq_op pr_shift(const hyq_op *in, int32_t qoff, int32_t poff) {
    hyq_op o = mk(in->gate, -1, -1);
    int a;
    for (a = 0; a < pr_nang(in->gate); ++a) {
        o.a[a] = in->a[a];
        o.a[a].reserved = 0;
        if (o.a[a].param >= 0) o.a[a].param += poff; else { o.a[a].param = -1; o.a[a].scale = 0.0; }
    }
    if (in->gate == HYQ_PAULI_ROT) {
        o.x = in->x << qoff; o.z = in->z << qoff;
        o.q[0] = pr_ctz(o.x | o.z);
    } else {
        o.q[0] = in->q[0] + qoff;
        o.q[1] = pr_is2q(in->gate) ? in->q[1] + qoff : -1;
    }
    return o;
}

/* Toffoli(a, b -> t) with 6 CX and T = RZ(pi/4) (global phase only) */
static void e_ccx(pe_t *e, int32_t a, int32_t b, int32_t t) {
    const double q = PR_PI / 4.0;
    e1(e, HYQ_H, t); e2(e, HYQ_CX, b, t); e1a(e, HYQ_RZ, t, ang_k(-q));
    e2(e, HYQ_CX, a, t); e1a(e, HYQ_RZ, t, ang_k(q)); e2(e, HYQ_CX, b, t);
    e1a(e, HYQ_RZ, t, ang_k(-q)); e2(e, HYQ_CX, a, t); e1a(e, HYQ_RZ, b, ang_k(q));
    e1a(e, HYQ_RZ, t, ang_k(q)); e1(e, HYQ_H, t); e2(e, HYQ_CX, a, b);
    e1a(e, HYQ_RZ, a, ang_k(q)); e1a(e, HYQ_RZ, b, ang_k(-q)); e2(e, HYQ_CX, a, b);
}
/* controlled RX / RY / RZ(a) on t: R(a/2); K; R(-a/2); K with K = CZ for RX, CX for RY / RZ */
static void e_crot(pe_t *e, int32_t g, int32_t c, int32_t t, hyq_angle a) {
    const int32_t k = g == HYQ_RX ? HYQ_CZ : HYQ_CX;
    e1a(e, g, t, ang_f(a, 0.5)); e2(e, k, c, t); e1a(e, g, t, ang_f(a, -0.5)); e2(e, k, c, t);
}
/* controlled exp(-i a/2 P): P(+a/2) then (Z_c P)(-a/2) */
static void e_cpauli_rot(pe_t *e, int32_t c, uint64_t x, uint64_t z, hyq_angle a) {
    epr(e, x, z, ang_f(a, 0.5));
    epr(e, x, z | (1ULL << c), ang_f(a, -0.5));
}

/* exact controlled version of the (already shifted) op o, control c */
static void pr_ctrl(pe_t *e, const hyq_op *o, int32_t c) {
    const int32_t t = o->q[0], t1 = o->q[1];
    const double q4 = PR_PI / 4.0;
    switch (o->gate) {
    case HYQ_X: e2(e, HYQ_CX, c, t); break;
    case HYQ_Z: e2(e, HYQ_CZ, c, t); break;
    case HYQ_Y: e1(e, HYQ_SDG, t); e2(e, HYQ_CX, c, t); e1(e, HYQ_S, t); break;
    case HYQ_H: e1a(e, HYQ_RY, t, ang_k(-q4)); e2(e, HYQ_CZ, c, t); e1a(e, HYQ_RY, t, ang_k(q4)); break;
    case HYQ_S: case HYQ_SDG: { /* CP(+-pi/2) = e^{-+i pi/8} RZ(c, +-pi/4) RZ(t, +-pi/4) RZZ(c, t, -+pi/4) */
        const double sg = o->gate == HYQ_S ? 1.0 : -1.0;
        e1a(e, HYQ_RZ, c, ang_k(sg * q4)); e1a(e, HYQ_RZ, t, ang_k(sg * q4)); e2a(e, HYQ_RZZ, c, t, ang_k(-sg * q4));
        break;
    }
    case HYQ_SX: /* SX = e^{i pi/4} RX(pi/2) */
        e_crot(e, HYQ_RX, c, t, ang_k(PR_PI / 2.0)); e1a(e, HYQ_RZ, c, ang_k(q4)); break;
    case HYQ_RX: case HYQ_RY: case HYQ_RZ: e_crot(e, o->gate, c, t, o->a[0]); break;
    case HYQ_PRX: /* RZ(a1) RX(a0) RZ(-a1): the outer RZs cancel on the control-0 branch */
        e1a(e, HYQ_RZ, t, ang_f(o->a[1], -1.0)); e_crot(e, HYQ_RX, c, t, o->a[0]); e1a(e, HYQ_RZ, t, o->a[1]); break;
    case HYQ_U3: /* RZ(a1) RY(a0) RZ(a2) exactly (ref_sim matrix, no extra phase) */
        e_crot(e, HYQ_RZ, c, t, o->a[2]); e_crot(e, HYQ_RY, c, t, o->a[0]); e_crot(e, HYQ_RZ, c, t, o->a[1]); break;
    case HYQ_CX: e_ccx(e, c, t, t1); break;
    case HYQ_CZ: e1(e, HYQ_H, t1); e_ccx(e, c, t, t1); e1(e, HYQ_H, t1); break;
    case HYQ_SWAP: e2(e, HYQ_CX, t1, t); e_ccx(e, c, t, t1); e2(e, HYQ_CX, t1, t); break;
    case HYQ_ECR: /* ECR = X_{q0} exp(-i pi/4 Z_{q0} X_{q1}) */
        e_cpauli_rot(e, c, 1ULL << t1, 1ULL << t, ang_k(PR_PI / 2.0)); e2(e, HYQ_CX, c, t); break;
    case HYQ_RZZ: e_cpauli_rot(e, c, 0ULL, (1ULL << t) | (1ULL << t1), o->a[0]); break;
    case HYQ_PAULI_ROT: e_cpauli_rot(e, c, o->x, o->z, o->a[0]); break;
    default: e->oom = 1; break; /* unreachable after pr_check */
    }
}

/* append circuit U shifted by (qoff, poff); ctrl >= 0 => controlled by ctrl */
static void pr_put(pe_t *e, const hyq_circuit *U, int32_t qoff, int32_t poff, int32_t ctrl) {
    size_t i;
    for (i = 0; i < U->nops; ++i) {
        const hyq_op o = pr_shift(&U->ops[i], qoff, poff);
        if (ctrl >= 0) pr_ctrl(e, &o, ctrl); else pe_push(e, o);
    }
}

/* append U^dagger shifted by (qoff, poff); ctrl >= 0 => controlled */
static void pr_put_adj(pe_t *e, const hyq_circuit *U, int32_t qoff, int32_t poff, int32_t ctrl) {
    size_t i;
    for (i = U->nops; i-- > 0;) {
        hyq_op o = pr_shift(&U->ops[i], qoff, poff), o2 = o;
        int two = 0;
        switch (o.gate) {
        case HYQ_S: o.gate = HYQ_SDG; break;
        case HYQ_SDG: o.gate = HYQ_S; break;
        case HYQ_SX: o2 = mk(HYQ_X, o.q[0], -1); two = 1; break; /* SX^dag = X SX: apply SX, then X */
        case HYQ_RX: case HYQ_RY: case HYQ_RZ: case HYQ_RZZ: case HYQ_PAULI_ROT: o.a[0] = ang_f(o.a[0], -1.0); break;
        case HYQ_PRX: o.a[0] = ang_f(o.a[0], -1.0); break;
        case HYQ_U3: { const hyq_angle p = o.a[1]; o.a[0] = ang_f(o.a[0], -1.0); o.a[1] = ang_f(o.a[2], -1.0); o.a[2] = ang_f(p, -1.0); break; }
        default: break; /* H, X, Y, Z, CX, CZ, SWAP, ECR are self-inverse */
        }
        if (ctrl >= 0) { pr_ctrl(e, &o, ctrl); if (two) pr_ctrl(e, &o2, ctrl); }
        else { pe_push(e, o); if (two) pe_push(e, o2); }
    }
}

/* basis tail measuring P = (x, z) as Z: X -> H, Y -> SDG;H */
static void pr_basis(pe_t *e, uint64_t x, uint64_t z, int32_t n) {
    int32_t q;
    for (q = 0; q < n; ++q) {
        if (!((x >> q) & 1ULL)) continue;
        if ((z >> q) & 1ULL) e1(e, HYQ_SDG, q);
        e1(e, HYQ_H, q);
    }
}
static void pr_anc_tail(pe_t *e, int32_t anc, int32_t imag_part) {
    if (imag_part == HYQ_PRIM_REAL) e1(e, HYQ_H, anc);
    else if (imag_part == HYQ_PRIM_IMAG) { e1(e, HYQ_SDG, anc); e1(e, HYQ_H, anc); }
}

static int pr_finish(pe_t *e, int32_t nq, int64_t np, hyq_owned_circuit **out) {
    hyq_owned_circuit *oc;
    uint64_t h;
    size_t i;
    if (e->oom) { free(e->o); return HYQ_E_MEMORY; }
    if (np > INT32_MAX) { free(e->o); return HYQ_E_ARG; }
    oc = (hyq_owned_circuit *)calloc(1, sizeof(*oc));
    if (!oc) { free(e->o); return HYQ_E_MEMORY; }
    oc->ops = e->o ? e->o : (hyq_op *)calloc(1, sizeof(hyq_op));
    if (!oc->ops) { free(oc); return HYQ_E_MEMORY; }
    h = pr_h64(pr_h64(pr_h64(PR_ID_SALT, (uint64_t)nq), (uint64_t)np), (uint64_t)e->n);
    for (i = 0; i < e->n; ++i) { /* content hash: every field, -0.0 canonical, no heap address */
        const hyq_op *o = &oc->ops[i];
        int a;
        h = pr_h64(h, (uint64_t)(uint32_t)o->gate);
        h = pr_h64(h, ((uint64_t)(uint32_t)o->q[0] << 32) | (uint64_t)(uint32_t)o->q[1]);
        for (a = 0; a < 3; ++a) {
            h = pr_h64(h, (uint64_t)(uint32_t)o->a[a].param);
            h = pr_hd(h, o->a[a].scale);
            h = pr_hd(h, o->a[a].shift);
        }
        h = pr_h64(h, o->x);
        h = pr_h64(h, o->z);
    }
    oc->c.id = pr_clamp_id(h);
    oc->c.nqubits = nq;
    oc->c.nparams = (int32_t)np;
    oc->c.nops = e->n;
    oc->c.ops = oc->ops;
    *out = oc;
    return HYQ_OK;
}

const hyq_circuit *hyq_owned_circuit_get(const hyq_owned_circuit *c) { return c ? &c->c : NULL; }
void hyq_owned_circuit_destroy(hyq_owned_circuit *c) {
    if (!c) return;
    free(c->ops);
    free(c);
}

int hyq_owned_circuit_new(const hyq_circuit *src, hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_check(src)) return HYQ_E_ARG;
    pr_put(&e, src, 0, 0, -1);
    return pr_finish(&e, src->nqubits, src->nparams, out);
}

static int pr_imag_ok(int32_t v) { return v == HYQ_PRIM_BODY_ONLY || v == HYQ_PRIM_REAL || v == HYQ_PRIM_IMAG; }
static int pr_pauli_ok(uint64_t x, uint64_t z, int32_t n) { return ((x | z) & ~pr_lowmask(n)) == 0; }

/* ------------------------------------------------------------------ builders */
int hyq_prim_controlled_new(const hyq_circuit *U, hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_check(U) || U->nqubits + 1 > HYQ_PRIM_MAX_QUBITS) return HYQ_E_ARG;
    pr_put(&e, U, 0, 0, U->nqubits);
    return pr_finish(&e, U->nqubits + 1, U->nparams, out);
}

int hyq_prim_adjoint_new(const hyq_circuit *U, hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_check(U)) return HYQ_E_ARG;
    pr_put_adj(&e, U, 0, 0, -1);
    return pr_finish(&e, U->nqubits, U->nparams, out);
}

/* controlled Pauli string (x, z) from c: per qubit CX / CZ / C-Y */
static void pr_cpauli(pe_t *e, int32_t c, uint64_t x, uint64_t z, int32_t n) {
    int32_t q;
    for (q = 0; q < n; ++q) {
        const int bx = (int)((x >> q) & 1ULL), bz = (int)((z >> q) & 1ULL);
        if (bx && bz) { e1(e, HYQ_SDG, q); e2(e, HYQ_CX, c, q); e1(e, HYQ_S, q); }
        else if (bx) e2(e, HYQ_CX, c, q);
        else if (bz) e2(e, HYQ_CZ, c, q);
    }
}

int hyq_prim_hadamard_pauli_new(const hyq_circuit *prep, uint64_t x, uint64_t z, int32_t imag_part,
                                hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    int32_t n, anc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_check(prep) || prep->nqubits + 1 > HYQ_PRIM_MAX_QUBITS || !pr_imag_ok(imag_part) || !pr_pauli_ok(x, z, prep->nqubits)) return HYQ_E_ARG;
    n = prep->nqubits; anc = n;
    pr_put(&e, prep, 0, 0, -1);
    e1(&e, HYQ_H, anc);
    pr_cpauli(&e, anc, x, z, n);
    pr_anc_tail(&e, anc, imag_part);
    return pr_finish(&e, n + 1, prep->nparams, out);
}

int hyq_prim_hadamard_pauli_rot_new(const hyq_circuit *prep, uint64_t x, uint64_t z, hyq_angle angle,
                                    int32_t imag_part, hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    int32_t n, anc;
    int64_t np;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_check(prep) || prep->nqubits + 1 > HYQ_PRIM_MAX_QUBITS || !pr_imag_ok(imag_part)) return HYQ_E_ARG;
    if (!(x | z) || !pr_pauli_ok(x, z, prep->nqubits)) return HYQ_E_ARG;
    if (!isfinite(angle.shift) || (angle.param >= 0 && !isfinite(angle.scale)) || angle.param == INT32_MAX) return HYQ_E_ARG;
    n = prep->nqubits; anc = n;
    np = prep->nparams;
    if (angle.param >= 0 && (int64_t)angle.param + 1 > np) np = (int64_t)angle.param + 1;
    pr_put(&e, prep, 0, 0, -1);
    e1(&e, HYQ_H, anc);
    e_cpauli_rot(&e, anc, x, z, ang_f(angle, 1.0));
    pr_anc_tail(&e, anc, imag_part);
    return pr_finish(&e, n + 1, np, out);
}

int hyq_prim_hadamard_unitary_new(const hyq_circuit *prep, const hyq_circuit *U, int32_t imag_part,
                                  hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    int32_t n;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_check(prep) || !pr_check(U) || U->nqubits != prep->nqubits || prep->nqubits + 1 > HYQ_PRIM_MAX_QUBITS || !pr_imag_ok(imag_part)) return HYQ_E_ARG;
    if ((int64_t)prep->nparams + U->nparams > INT32_MAX) return HYQ_E_ARG;
    n = prep->nqubits;
    pr_put(&e, prep, 0, 0, -1);
    e1(&e, HYQ_H, n);
    pr_put(&e, U, 0, prep->nparams, n);
    pr_anc_tail(&e, n, imag_part);
    return pr_finish(&e, n + 1, (int64_t)prep->nparams + U->nparams, out);
}

static int pr_pair_ok(const hyq_circuit *a, const hyq_circuit *b) {
    return pr_check(a) && pr_check(b) && a->nqubits == b->nqubits && (int64_t)a->nparams + b->nparams <= INT32_MAX;
}

/* (|0> psi_a + |1> psi_b) / sqrt 2 on anc = n */
static void pr_ctrl_both(pe_t *e, const hyq_circuit *U_a, const hyq_circuit *U_b) {
    const int32_t anc = U_a->nqubits;
    e1(e, HYQ_H, anc);
    e1(e, HYQ_X, anc);
    pr_put(e, U_a, 0, 0, anc);
    e1(e, HYQ_X, anc);
    pr_put(e, U_b, 0, U_a->nparams, anc);
}

int hyq_prim_overlap_hadamard_new(const hyq_circuit *U_a, const hyq_circuit *U_b, int32_t mode, int32_t imag_part,
                                  hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    int32_t n;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_pair_ok(U_a, U_b) || U_a->nqubits + 1 > HYQ_PRIM_MAX_QUBITS || !pr_imag_ok(imag_part)) return HYQ_E_ARG;
    if (mode != HYQ_OVERLAP_CTRL_BOTH && mode != HYQ_OVERLAP_CTRL_UDAG_U) return HYQ_E_ARG;
    n = U_a->nqubits;
    if (mode == HYQ_OVERLAP_CTRL_BOTH) pr_ctrl_both(&e, U_a, U_b);
    else {
        e1(&e, HYQ_H, n);
        pr_put(&e, U_b, 0, U_a->nparams, n);   /* U_b first ... */
        pr_put_adj(&e, U_a, 0, 0, n);          /* ... then U_a^dagger */
    }
    pr_anc_tail(&e, n, imag_part);
    return pr_finish(&e, n + 1, (int64_t)U_a->nparams + U_b->nparams, out);
}

int hyq_prim_matrix_element_pauli_new(const hyq_circuit *U_a, const hyq_circuit *U_b, uint64_t x, uint64_t z,
                                      int32_t imag_part, hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    int32_t n;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_pair_ok(U_a, U_b) || U_a->nqubits + 1 > HYQ_PRIM_MAX_QUBITS || !pr_imag_ok(imag_part) || !pr_pauli_ok(x, z, U_a->nqubits)) return HYQ_E_ARG;
    n = U_a->nqubits;
    pr_ctrl_both(&e, U_a, U_b);
    if (imag_part != HYQ_PRIM_BODY_ONLY) {
        pr_anc_tail(&e, n, imag_part);
        pr_basis(&e, x, z, n);
    }
    return pr_finish(&e, n + 1, (int64_t)U_a->nparams + U_b->nparams, out);
}

/* CSWAP(c; a, b) = CX(b, a) CCX(c, a, b) CX(b, a) */
static void e_cswap(pe_t *e, int32_t c, int32_t a, int32_t b) { e2(e, HYQ_CX, b, a); e_ccx(e, c, a, b); e2(e, HYQ_CX, b, a); }

int hyq_prim_swap_test_new(const hyq_circuit *U_a, const hyq_circuit *U_b, hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    int32_t n, q, anc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_pair_ok(U_a, U_b) || 2 * U_a->nqubits + 1 > HYQ_PRIM_MAX_QUBITS) return HYQ_E_ARG;
    n = U_a->nqubits; anc = 2 * n;
    pr_put(&e, U_a, 0, 0, -1);
    pr_put(&e, U_b, n, U_a->nparams, -1);
    e1(&e, HYQ_H, anc);
    for (q = 0; q < n; ++q) e_cswap(&e, anc, q, n + q);
    e1(&e, HYQ_H, anc);
    return pr_finish(&e, 2 * n + 1, (int64_t)U_a->nparams + U_b->nparams, out);
}

int hyq_prim_destructive_swap_new(const hyq_circuit *U_a, const hyq_circuit *U_b, hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    int32_t n, q;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_pair_ok(U_a, U_b) || U_a->nqubits > 31) return HYQ_E_ARG;
    n = U_a->nqubits;
    pr_put(&e, U_a, 0, 0, -1);
    pr_put(&e, U_b, n, U_a->nparams, -1);
    for (q = 0; q < n; ++q) { e2(&e, HYQ_CX, q, n + q); e1(&e, HYQ_H, q); } /* depth-2 Bell measurement */
    return pr_finish(&e, 2 * n, (int64_t)U_a->nparams + U_b->nparams, out);
}

int hyq_prim_destructive_swap_parity(int32_t n, size_t nkeys, const uint64_t *keys, const uint64_t *counts,
                                     double *mean, double *var_mean) {
    const uint64_t lm = pr_lowmask(n);
    uint64_t sum = 0;
    double acc = 0.0, m;
    size_t j;
    if (n < 1 || n > 31 || nkeys == 0 || !keys || !counts || !mean || !var_mean) return HYQ_E_ARG;
    for (j = 0; j < nkeys; ++j) {
        if (keys[j] >> (2 * n)) return HYQ_E_ARG;
        if (j > 0 && keys[j] <= keys[j - 1]) return HYQ_E_ARG;
        if (counts[j] > UINT64_MAX - sum) return HYQ_E_ARG;
        sum += counts[j];
        acc += (double)counts[j] * ((pr_popc((keys[j] & lm) & (keys[j] >> n)) & 1) ? -1.0 : 1.0);
    }
    if (sum == 0) return HYQ_E_ARG;
    m = acc / (double)sum;
    *mean = m;
    *var_mean = (1.0 - m * m) / (double)(sum > 1 ? sum - 1 : 1);
    if (*var_mean < 0.0) *var_mean = 0.0;
    return HYQ_OK;
}

int hyq_prim_multicopy_swap_new(const hyq_circuit *U_a, const hyq_circuit *U_b, int32_t n_copies,
                                hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    int32_t n, k, q, anc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_pair_ok(U_a, U_b) || n_copies < 1 || n_copies > HYQ_PRIM_MAX_QUBITS) return HYQ_E_ARG;
    n = U_a->nqubits;
    if ((int64_t)2 * n_copies * n + 1 > HYQ_PRIM_MAX_QUBITS) return HYQ_E_ARG;
    anc = 2 * n_copies * n;
    for (k = 0; k < n_copies; ++k) pr_put(&e, U_a, k * n, 0, -1);
    for (k = 0; k < n_copies; ++k) pr_put(&e, U_b, (n_copies + k) * n, U_a->nparams, -1);
    e1(&e, HYQ_H, anc);
    for (k = 0; k < n_copies; ++k)
        for (q = 0; q < n; ++q) e_cswap(&e, anc, k * n + q, (n_copies + k) * n + q);
    e1(&e, HYQ_H, anc);
    return pr_finish(&e, anc + 1, (int64_t)U_a->nparams + U_b->nparams, out);
}

int hyq_prim_helstrom_classifier_new(const hyq_circuit *U_plus, const hyq_circuit *U_minus,
                                     const hyq_circuit *U_test, int32_t n_copies, double weight_plus,
                                     hyq_owned_circuit **out) {
    pe_t e = {NULL, 0, 0, 0};
    int32_t n, k, q, L, A;
    int64_t np;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!pr_pair_ok(U_plus, U_minus) || !pr_check(U_test) || U_test->nqubits != U_plus->nqubits) return HYQ_E_ARG;
    if (n_copies < 1 || n_copies > HYQ_PRIM_MAX_QUBITS || !(weight_plus >= 0.0 && weight_plus <= 1.0)) return HYQ_E_ARG;
    n = U_plus->nqubits;
    if ((int64_t)2 * n_copies * n + 2 > HYQ_PRIM_MAX_QUBITS) return HYQ_E_ARG;
    np = (int64_t)U_plus->nparams + U_minus->nparams + U_test->nparams;
    if (np > INT32_MAX) return HYQ_E_ARG;
    L = 2 * n_copies * n; A = L + 1;
    e1a(&e, HYQ_RY, L, ang_k(2.0 * acos(sqrt(weight_plus)))); /* sqrt(w+)|0> + sqrt(1 - w+)|1> */
    e1(&e, HYQ_X, L);
    for (k = 0; k < n_copies; ++k) pr_put(&e, U_plus, k * n, 0, L);
    e1(&e, HYQ_X, L);
    for (k = 0; k < n_copies; ++k) pr_put(&e, U_minus, k * n, U_plus->nparams, L);
    for (k = 0; k < n_copies; ++k) pr_put(&e, U_test, (n_copies + k) * n, U_plus->nparams + U_minus->nparams, -1);
    e1(&e, HYQ_H, A);
    for (k = 0; k < n_copies; ++k)
        for (q = 0; q < n; ++q) e_cswap(&e, A, k * n + q, (n_copies + k) * n + q);
    e1(&e, HYQ_H, A);
    return pr_finish(&e, A + 1, np, out);
}

/* ------------------------------------------------------------------ evaluators */
void hyq_prim_eval_options_init(hyq_prim_eval_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->shots = 0;
    o->fold = 1;
    o->use_averages = 1;
    o->request_id = 0;
}

static int pr_opts(const hyq_prim_eval_options *in, hyq_prim_eval_options *o) {
    hyq_prim_eval_options_init(o);
    if (in) {
        if (in->struct_size != sizeof(*o)) return HYQ_E_ARG; /* exact size (MEDIUM-01) */
        *o = *in;
        o->struct_size = sizeof(*o);
    }
    if (o->fold < 1 || (o->fold % 2) == 0 || (o->use_averages != 0 && o->use_averages != 1)) return HYQ_E_ARG;
    return HYQ_OK;
}

/* every bound angle of c finite (Trap #48) */
static int pr_angles_ok(const hyq_circuit *c, const double *theta) {
    size_t i;
    if (c->nparams > 0 && !theta) return 0;
    for (i = 0; i < (size_t)(c->nparams > 0 ? c->nparams : 0); ++i) if (!isfinite(theta[i])) return 0; /* unused too */
    for (i = 0; i < c->nops; ++i) {
        int a;
        for (a = 0; a < pr_nang(c->ops[i].gate); ++a) {
            const hyq_angle *g = &c->ops[i].a[a];
            const double v = g->param >= 0 ? g->scale * theta[g->param] + g->shift : g->shift;
            if (!isfinite(v)) return 0;
        }
    }
    return 1;
}

/* run one request of nitems items on body; results checked (status first, then payload) */
static int pr_run(hyq_backend *be, const hyq_circuit *body, const double *theta, hyq_item *items, size_t nitems,
                  const hyq_prim_eval_options *o, const hyq_reply **rep_out) {
    hyq_request req;
    const hyq_reply *rep = NULL;
    size_t i;
    int rc;
    if (!be || be->abi != HYQ_ABI || !be->run || (body->nparams > 0 && !theta)) return HYQ_E_ARG;
    if (!pr_angles_ok(body, theta)) return HYQ_E_NUMERIC;
    req.id = o->request_id ? o->request_id
                           : pr_clamp_id(pr_h64(pr_h64(pr_h64(0xE7A1ULL, body->id), o->shots), (uint64_t)o->fold ^ ((uint64_t)nitems << 32)));
    req.nitems = nitems;
    req.items = items;
    rc = be->run(be->self, &req, &rep);
    if (rc < 0) return rc;
    if (!rep || rep->request_id != req.id || rep->nitems != nitems || (nitems && !rep->results)) return HYQ_E_BACKEND;
    for (i = 0; i < nitems; ++i) {
        const hyq_result *r = &rep->results[i];
        if (r->status < 0) return r->status; /* Trap #20 */
        if (items[i].kind == HYQ_AVERAGES) {
            size_t k;
            if (!r->mean || (items[i].shots > 0 && !r->var)) return HYQ_E_BACKEND;
            for (k = 0; k < items[i].nobs; ++k)
                if (!isfinite(r->mean[k]) || (r->var && !isfinite(r->var[k]))) return HYQ_E_NUMERIC;
        }
    }
    *rep_out = rep;
    return HYQ_OK;
}

static hyq_item pr_item(const hyq_circuit *body, const double *theta, const hyq_circuit *tail, int32_t kind,
                        const hyq_prim_eval_options *o, size_t nobs, const hyq_observable *obs) {
    hyq_item it;
    memset(&it, 0, sizeof(it));
    it.circuit = body; it.theta = theta; it.tail = tail; it.kind = kind; it.fold = o->fold;
    it.shots = o->shots; it.nobs = nobs; it.obs = obs;
    return it;
}

static void pr_value_init(hyq_prim_value *v) { memset(v, 0, sizeof(*v)); }

/* body + {anc X tail, anc Y tail}, observable Z_anc: Re / Im */
static int pr_eval_xy(const hyq_circuit *body, int32_t anc, const double *theta, hyq_backend *be,
                      const hyq_prim_eval_options *o, hyq_prim_value *out) {
    pe_t ex = {NULL, 0, 0, 0}, ey = {NULL, 0, 0, 0};
    hyq_owned_circuit *tx = NULL, *ty = NULL;
    hyq_pauli zt; hyq_observable ob; hyq_item it[2];
    const hyq_reply *rep;
    int rc;
    pr_anc_tail(&ex, anc, HYQ_PRIM_REAL);
    pr_anc_tail(&ey, anc, HYQ_PRIM_IMAG);
    rc = pr_finish(&ex, body->nqubits, 0, &tx);
    if (rc < 0) { free(ey.o); return rc; }
    rc = pr_finish(&ey, body->nqubits, 0, &ty);
    if (rc < 0) { hyq_owned_circuit_destroy(tx); return rc; }
    zt.x = 0; zt.z = 1ULL << anc; zt.coeff = 1.0;
    ob.nterms = 1; ob.terms = &zt;
    it[0] = pr_item(body, theta, &tx->c, HYQ_AVERAGES, o, 1, &ob);
    it[1] = pr_item(body, theta, &ty->c, HYQ_AVERAGES, o, 1, &ob);
    rc = pr_run(be, body, theta, it, 2, o, &rep);
    if (rc >= 0) {
        out->re = rep->results[0].mean[0]; out->im = rep->results[1].mean[0];
        out->var_re = rep->results[0].var ? rep->results[0].var[0] : 0.0;
        out->var_im = rep->results[1].var ? rep->results[1].var[0] : 0.0;
        out->flags = rep->results[0].flags | rep->results[1].flags;
        out->cost = rep->cost;
    }
    hyq_owned_circuit_destroy(tx); hyq_owned_circuit_destroy(ty);
    return rc;
}

int hyq_prim_eval_hadamard_unitary(const hyq_circuit *prep, const hyq_circuit *U, const double *theta,
                                   hyq_backend *backend, const hyq_prim_eval_options *opts, hyq_prim_value *out) {
    hyq_prim_eval_options o;
    hyq_owned_circuit *body = NULL;
    int rc;
    if (!out) return HYQ_E_ARG;
    pr_value_init(out);
    if (pr_opts(opts, &o) < 0) return HYQ_E_ARG;
    rc = hyq_prim_hadamard_unitary_new(prep, U, HYQ_PRIM_BODY_ONLY, &body);
    if (rc < 0) return rc;
    rc = pr_eval_xy(&body->c, body->c.nqubits - 1, theta, backend, &o, out);
    hyq_owned_circuit_destroy(body);
    return rc;
}

int hyq_prim_eval_overlap(const hyq_circuit *U_a, const hyq_circuit *U_b, int32_t mode, const double *theta,
                          hyq_backend *backend, const hyq_prim_eval_options *opts, hyq_prim_value *out) {
    hyq_prim_eval_options o;
    hyq_owned_circuit *body = NULL;
    int rc;
    if (!out) return HYQ_E_ARG;
    pr_value_init(out);
    if (pr_opts(opts, &o) < 0) return HYQ_E_ARG;
    rc = hyq_prim_overlap_hadamard_new(U_a, U_b, mode, HYQ_PRIM_BODY_ONLY, &body);
    if (rc < 0) return rc;
    rc = pr_eval_xy(&body->c, body->c.nqubits - 1, theta, backend, &o, out);
    hyq_owned_circuit_destroy(body);
    return rc;
}

int hyq_prim_eval_matrix_element(const hyq_circuit *U_a, const hyq_circuit *U_b, const hyq_observable *O,
                                 const double *theta, hyq_backend *backend, const hyq_prim_eval_options *opts,
                                 hyq_prim_value *out) {
    hyq_prim_eval_options o;
    hyq_owned_circuit *body = NULL, **tails = NULL;
    uint64_t *gx = NULL, *gz = NULL;
    size_t *gof = NULL, *cnt = NULL, C = 0, t, g;
    hyq_pauli *gt = NULL;
    hyq_observable *gobs = NULL;
    hyq_item *it = NULL;
    const hyq_reply *rep;
    int32_t n, anc;
    int rc;
    if (!out) return HYQ_E_ARG;
    pr_value_init(out);
    if (pr_opts(opts, &o) < 0 || !O || O->nterms < 1 || !O->terms) return HYQ_E_ARG;
    rc = hyq_prim_matrix_element_pauli_new(U_a, U_b, 0, 0, HYQ_PRIM_BODY_ONLY, &body);
    if (rc < 0) return rc;
    n = U_a->nqubits; anc = n;
    for (t = 0; t < O->nterms; ++t)
        if (!pr_pauli_ok(O->terms[t].x, O->terms[t].z, n) || !isfinite(O->terms[t].coeff)) { hyq_owned_circuit_destroy(body); return HYQ_E_ARG; }
    gx = (uint64_t *)calloc(O->nterms, sizeof(uint64_t)); gz = (uint64_t *)calloc(O->nterms, sizeof(uint64_t));
    gof = (size_t *)calloc(O->nterms, sizeof(size_t)); cnt = (size_t *)calloc(O->nterms + 1, sizeof(size_t));
    gt = (hyq_pauli *)calloc(O->nterms, sizeof(hyq_pauli));
    if (!gx || !gz || !gof || !cnt || !gt) { rc = HYQ_E_MEMORY; goto done; }
    for (t = 0; t < O->nterms; ++t) { /* qubit-wise-commuting cliques (identity joins any) */
        const uint64_t tx = O->terms[t].x, tz = O->terms[t].z, ts = tx | tz;
        for (g = 0; g < C; ++g) {
            const uint64_t ov = ts & (gx[g] | gz[g]);
            if ((((tx ^ gx[g]) | (tz ^ gz[g])) & ov) == 0) break;
        }
        if (g == C) { gx[C] = 0; gz[C] = 0; ++C; }
        gx[g] |= tx; gz[g] |= tz; gof[t] = g;
    }
    tails = (hyq_owned_circuit **)calloc(2 * C, sizeof(*tails));
    gobs = (hyq_observable *)calloc(C, sizeof(hyq_observable));
    it = (hyq_item *)calloc(2 * C, sizeof(hyq_item));
    if (!tails || !gobs || !it) { rc = HYQ_E_MEMORY; goto done; }
    for (t = 0; t < O->nterms; ++t) cnt[gof[t] + 1]++;
    for (g = 0; g < C; ++g) cnt[g + 1] += cnt[g];
    for (g = 0; g < C; ++g) { gobs[g].terms = gt + cnt[g]; gobs[g].nterms = 0; }
    for (t = 0; t < O->nterms; ++t) {
        hyq_observable *ob = &gobs[gof[t]];
        hyq_pauli *p = (hyq_pauli *)ob->terms + ob->nterms++;
        p->x = 0; p->z = (1ULL << anc) | O->terms[t].x | O->terms[t].z; p->coeff = O->terms[t].coeff;
    }
    for (g = 0; g < C; ++g) {
        int part;
        for (part = 0; part < 2; ++part) {
            pe_t e = {NULL, 0, 0, 0};
            pr_anc_tail(&e, anc, part == 0 ? HYQ_PRIM_REAL : HYQ_PRIM_IMAG);
            pr_basis(&e, gx[g], gz[g], n);
            rc = pr_finish(&e, n + 1, 0, &tails[2 * g + (size_t)part]);
            if (rc < 0) goto done;
            it[2 * g + (size_t)part] = pr_item(&body->c, theta, &tails[2 * g + (size_t)part]->c, HYQ_AVERAGES, &o, 1, &gobs[g]);
        }
    }
    rc = pr_run(backend, &body->c, theta, it, 2 * C, &o, &rep);
    if (rc >= 0) {
        for (g = 0; g < C; ++g) {
            const hyq_result *rr = &rep->results[2 * g], *ri = &rep->results[2 * g + 1];
            out->re += rr->mean[0]; out->im += ri->mean[0];
            out->var_re += rr->var ? rr->var[0] : 0.0; out->var_im += ri->var ? ri->var[0] : 0.0;
            out->flags |= rr->flags | ri->flags;
        }
        out->cost = rep->cost;
    }
done:
    if (tails) for (g = 0; g < 2 * C; ++g) hyq_owned_circuit_destroy(tails[g]);
    free(tails); free(gobs); free(it); free(gx); free(gz); free(gof); free(cnt); free(gt);
    hyq_owned_circuit_destroy(body);
    return rc;
}

/* single item, one Pauli-Z-string observable */
static int pr_eval_z(const hyq_circuit *body, uint64_t zmask, const double *theta, hyq_backend *be,
                     const hyq_prim_eval_options *o, hyq_prim_value *out) {
    hyq_pauli zt; hyq_observable ob; hyq_item it;
    const hyq_reply *rep;
    int rc;
    zt.x = 0; zt.z = zmask; zt.coeff = 1.0;
    ob.nterms = 1; ob.terms = &zt;
    it = pr_item(body, theta, NULL, HYQ_AVERAGES, o, 1, &ob);
    rc = pr_run(be, body, theta, &it, 1, o, &rep);
    if (rc >= 0) {
        out->re = rep->results[0].mean[0];
        out->var_re = rep->results[0].var ? rep->results[0].var[0] : 0.0;
        out->flags = rep->results[0].flags;
        out->cost = rep->cost;
    }
    return rc;
}

int hyq_prim_eval_swap_test(const hyq_circuit *U_a, const hyq_circuit *U_b, const double *theta,
                            hyq_backend *backend, const hyq_prim_eval_options *opts, hyq_prim_value *out) {
    hyq_prim_eval_options o;
    hyq_owned_circuit *c = NULL;
    int rc;
    if (!out) return HYQ_E_ARG;
    pr_value_init(out);
    if (pr_opts(opts, &o) < 0) return HYQ_E_ARG;
    rc = hyq_prim_swap_test_new(U_a, U_b, &c);
    if (rc < 0) return rc;
    rc = pr_eval_z(&c->c, 1ULL << (c->c.nqubits - 1), theta, backend, &o, out);
    hyq_owned_circuit_destroy(c);
    return rc;
}

int hyq_prim_eval_destructive_swap(const hyq_circuit *U_a, const hyq_circuit *U_b, const double *theta,
                                   hyq_backend *backend, const hyq_prim_eval_options *opts, hyq_prim_value *out) {
    hyq_prim_eval_options o;
    hyq_owned_circuit *c = NULL;
    const hyq_reply *rep;
    hyq_item it;
    int32_t n;
    int rc;
    if (!out) return HYQ_E_ARG;
    pr_value_init(out);
    if (pr_opts(opts, &o) < 0) return HYQ_E_ARG;
    rc = hyq_prim_destructive_swap_new(U_a, U_b, &c);
    if (rc < 0) return rc;
    n = U_a->nqubits;
    if (o.shots > 0 && (n > 6 || !o.use_averages)) {
        const hyq_result *r;
        it = pr_item(&c->c, theta, NULL, HYQ_COUNTS, &o, 0, NULL);
        rc = pr_run(backend, &c->c, theta, &it, 1, &o, &rep);
        if (rc >= 0) {
            uint64_t sum = 0;
            size_t j;
            r = &rep->results[0];
            if (r->nkeys == 0 || !r->keys || !r->counts) rc = HYQ_E_BACKEND; /* Trap #31 */
            for (j = 0; rc >= 0 && j < r->nkeys; ++j) {
                if (r->counts[j] > o.shots - sum) rc = HYQ_E_BACKEND; else sum += r->counts[j];
            }
            if (rc >= 0 && sum != o.shots) rc = HYQ_E_BACKEND;
            if (rc >= 0) rc = hyq_prim_destructive_swap_parity(n, r->nkeys, r->keys, r->counts, &out->re, &out->var_re);
            if (rc == HYQ_E_ARG) rc = HYQ_E_BACKEND;
            if (rc >= 0) { out->flags = r->flags; out->cost = rep->cost; }
        }
    } else if (n > 6) {
        rc = HYQ_E_ARG; /* shots == 0 needs the 4^n-term observable: n <= 6 only */
    } else {
        const size_t N = (size_t)1 << (2 * n);
        hyq_pauli *terms = (hyq_pauli *)malloc(N * sizeof(hyq_pauli));
        hyq_observable ob;
        size_t i;
        if (!terms) rc = HYQ_E_MEMORY;
        for (i = 0; terms && i < N; ++i) { /* digit q: 0 I, 1 Z_q, 2 Z_{n+q}, 3 -Z_q Z_{n+q} */
            uint64_t z = 0;
            double cf = ldexp(1.0, -n);
            int32_t q;
            for (q = 0; q < n; ++q) {
                const size_t dg = (i >> (2 * q)) & 3u;
                if (dg == 1 || dg == 3) z |= 1ULL << q;
                if (dg == 2 || dg == 3) z |= 1ULL << (n + q);
                if (dg == 3) cf = -cf;
            }
            terms[i].x = 0; terms[i].z = z; terms[i].coeff = cf;
        }
        if (terms) {
            ob.nterms = N; ob.terms = terms;
            it = pr_item(&c->c, theta, NULL, HYQ_AVERAGES, &o, 1, &ob);
            rc = pr_run(backend, &c->c, theta, &it, 1, &o, &rep);
            if (rc >= 0) {
                out->re = rep->results[0].mean[0];
                out->var_re = rep->results[0].var ? rep->results[0].var[0] : 0.0;
                out->flags = rep->results[0].flags;
                out->cost = rep->cost;
            }
            free(terms);
        }
    }
    hyq_owned_circuit_destroy(c);
    return rc;
}

int hyq_prim_eval_multicopy_swap(const hyq_circuit *U_a, const hyq_circuit *U_b, int32_t n_copies,
                                 const double *theta, hyq_backend *backend, const hyq_prim_eval_options *opts,
                                 hyq_prim_value *out) {
    hyq_prim_eval_options o;
    hyq_owned_circuit *c = NULL;
    int rc;
    if (!out) return HYQ_E_ARG;
    pr_value_init(out);
    if (pr_opts(opts, &o) < 0) return HYQ_E_ARG;
    rc = hyq_prim_multicopy_swap_new(U_a, U_b, n_copies, &c);
    if (rc < 0) return rc;
    rc = pr_eval_z(&c->c, 1ULL << (c->c.nqubits - 1), theta, backend, &o, out);
    hyq_owned_circuit_destroy(c);
    return rc;
}

int hyq_prim_eval_helstrom(const hyq_circuit *U_plus, const hyq_circuit *U_minus, const hyq_circuit *U_test,
                           int32_t n_copies, double weight_plus, const double *theta, hyq_backend *backend,
                           const hyq_prim_eval_options *opts, hyq_prim_value *out) {
    hyq_prim_eval_options o;
    hyq_owned_circuit *c = NULL;
    int rc;
    if (!out) return HYQ_E_ARG;
    pr_value_init(out);
    if (pr_opts(opts, &o) < 0) return HYQ_E_ARG;
    rc = hyq_prim_helstrom_classifier_new(U_plus, U_minus, U_test, n_copies, weight_plus, &c);
    if (rc < 0) return rc;
    rc = pr_eval_z(&c->c, 3ULL << (c->c.nqubits - 2), theta, backend, &o, out);
    hyq_owned_circuit_destroy(c);
    return rc;
}
