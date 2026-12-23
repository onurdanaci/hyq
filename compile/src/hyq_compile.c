/* compile/src/hyq_compile.c - libhyq_compile: symbolic affine compiler with the mandatory 6-step pass order
     1. Optimize & Noise-Aware Route -> 2. Fold -> 3. Twirl -> 4. Merge 1Q Only -> 5. ALAP Schedule -> 6. DD
   Pure C99. Pass 1 is the deterministic built-in backend (HYQ_COMPILER_QISKIT_C without Qiskit C present);
   see compile/CONTEXT.md and r002 strike-report.md for the Qiskit C qk_transpile probe status.

   Internal invariants:
   - Constant 1Q gates travel as 2x2 matrices (K_C1) and are re-synthesised into the native basis only when
     materialised; every re-synthesis is multiplied back and checked (fails loudly with HYQ_E_NUMERIC).
   - Parametric angles are affine in theta at all times (no acos/atan2 on symbolic values).
   - Every op carries a segment id: Pass 1 output is segment 0, every fold copy gets a fresh segment, and
     Pass 4 merges only ops of the same segment, so it can never merge across a HYQ_OP_FLAG_FOLDED boundary. */
#include "hyq/compile.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HQ_PI 3.14159265358979323846
#define HQ_MAX_FOLDED_OPS (1u << 24) /* cap on fold * |pass-1 program|; also keeps the int32 segment counter in range */
#define MAXT 8          /* max affine terms per angle */
#define TOL_SYN 1e-10   /* re-synthesis self-check tolerance */
#define TOL_ANG 1e-12   /* angle classification tolerance */

/* ------------------------------------------------------------------ complex / small matrices */
typedef struct { double re, im; } cplx;
typedef struct { cplx m[4]; } u2;    /* row-major [r*2+c] */
typedef struct { cplx m[16]; } u4;   /* basis index = bit(first) + 2*bit(second) */

static cplx cx_(double re, double im) { cplx z; z.re = re; z.im = im; return z; }
static cplx cmul(cplx a, cplx b) { return cx_(a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re); }
static cplx cadd(cplx a, cplx b) { return cx_(a.re + b.re, a.im + b.im); }
static cplx cconj(cplx a) { return cx_(a.re, -a.im); }
static double cabs2(cplx a) { return a.re * a.re + a.im * a.im; }
static cplx cexpi(double t) { return cx_(cos(t), sin(t)); }

static u2 u2_mk(cplx a, cplx b, cplx c, cplx d) { u2 u; u.m[0] = a; u.m[1] = b; u.m[2] = c; u.m[3] = d; return u; }
static u2 u2_id(void) { return u2_mk(cx_(1, 0), cx_(0, 0), cx_(0, 0), cx_(1, 0)); }
static u2 u2_mul(u2 a, u2 b) { /* a * b */
    u2 r; int i, j;
    for (i = 0; i < 2; ++i)
        for (j = 0; j < 2; ++j)
            r.m[i * 2 + j] = cadd(cmul(a.m[i * 2], b.m[j]), cmul(a.m[i * 2 + 1], b.m[2 + j]));
    return r;
}
static u2 u2_dag(u2 a) { return u2_mk(cconj(a.m[0]), cconj(a.m[2]), cconj(a.m[1]), cconj(a.m[3])); }
/* a == e^{i phi} b ? */
static int u2_eqp(u2 a, u2 b, double tol) {
    int k, piv = 0; double best = -1; cplx ph;
    for (k = 0; k < 4; ++k) if (cabs2(b.m[k]) > best) { best = cabs2(b.m[k]); piv = k; }
    if (best < 1e-24) return 0;
    ph = cmul(a.m[piv], cconj(b.m[piv])); ph.re /= best; ph.im /= best;
    if (fabs(sqrt(cabs2(ph)) - 1.0) > tol) return 0;
    for (k = 0; k < 4; ++k) { cplx d = cmul(ph, b.m[k]); if (fabs(d.re - a.m[k].re) > tol || fabs(d.im - a.m[k].im) > tol) return 0; }
    return 1;
}
static u4 u4_mul(const u4 *a, const u4 *b) {
    u4 r; int i, j, k;
    for (i = 0; i < 4; ++i) for (j = 0; j < 4; ++j) {
        cplx s = cx_(0, 0);
        for (k = 0; k < 4; ++k) s = cadd(s, cmul(a->m[i * 4 + k], b->m[k * 4 + j]));
        r.m[i * 4 + j] = s;
    }
    return r;
}
static u4 u4_dag(const u4 *a) { u4 r; int i, j; for (i = 0; i < 4; ++i) for (j = 0; j < 4; ++j) r.m[i * 4 + j] = cconj(a->m[j * 4 + i]); return r; }
static u4 u4_kron(u2 first, u2 second) { /* first acts on bit 0 */
    u4 r; int r0, r1, c0, c1;
    for (r1 = 0; r1 < 2; ++r1) for (r0 = 0; r0 < 2; ++r0) for (c1 = 0; c1 < 2; ++c1) for (c0 = 0; c0 < 2; ++c0)
        r.m[(r1 * 2 + r0) * 4 + (c1 * 2 + c0)] = cmul(second.m[r1 * 2 + c1], first.m[r0 * 2 + c0]);
    return r;
}
/* a == s * b with s on the unit circle; returns 1 and the phase, else 0 */
static int u4_eqp(const u4 *a, const u4 *b, double tol, cplx *phase) {
    int k, piv = 0; double best = -1; cplx ph;
    for (k = 0; k < 16; ++k) if (cabs2(b->m[k]) > best) { best = cabs2(b->m[k]); piv = k; }
    if (best < 1e-24) return 0;
    ph = cmul(a->m[piv], cconj(b->m[piv])); ph.re /= best; ph.im /= best;
    if (fabs(sqrt(cabs2(ph)) - 1.0) > tol) return 0;
    for (k = 0; k < 16; ++k) { cplx d = cmul(ph, b->m[k]); if (fabs(d.re - a->m[k].re) > tol || fabs(d.im - a->m[k].im) > tol) return 0; }
    if (phase) *phase = ph;
    return 1;
}

static const double R2 = 0.70710678118654752440;
static u2 m_x(void) { return u2_mk(cx_(0, 0), cx_(1, 0), cx_(1, 0), cx_(0, 0)); }
static u2 m_y(void) { return u2_mk(cx_(0, 0), cx_(0, -1), cx_(0, 1), cx_(0, 0)); }
static u2 m_z(void) { return u2_mk(cx_(1, 0), cx_(0, 0), cx_(0, 0), cx_(-1, 0)); }
static u2 m_h(void) { return u2_mk(cx_(R2, 0), cx_(R2, 0), cx_(R2, 0), cx_(-R2, 0)); }
static u2 m_s(void) { return u2_mk(cx_(1, 0), cx_(0, 0), cx_(0, 0), cx_(0, 1)); }
static u2 m_sdg(void) { return u2_mk(cx_(1, 0), cx_(0, 0), cx_(0, 0), cx_(0, -1)); }
static u2 m_sx(void) { return u2_mk(cx_(0.5, 0.5), cx_(0.5, -0.5), cx_(0.5, -0.5), cx_(0.5, 0.5)); }
static u2 m_rx(double t) { double c = cos(t / 2), s = sin(t / 2); return u2_mk(cx_(c, 0), cx_(0, -s), cx_(0, -s), cx_(c, 0)); }
static u2 m_ry(double t) { double c = cos(t / 2), s = sin(t / 2); return u2_mk(cx_(c, 0), cx_(-s, 0), cx_(s, 0), cx_(c, 0)); }
static u2 m_rz(double t) { return u2_mk(cexpi(-t / 2), cx_(0, 0), cx_(0, 0), cexpi(t / 2)); }
static u2 m_u3(double t, double p, double l) { return u2_mul(m_rz(p), u2_mul(m_ry(t), m_rz(l))); }
static u2 m_prx(double t, double p) { return u2_mul(m_rz(p), u2_mul(m_rx(t), m_rz(-p))); }

/* ------------------------------------------------------------------ affine angles */
typedef struct { double off; int n; int32_t idx[MAXT]; double coef[MAXT]; } aff;

static aff aff_c(double v) { aff a; memset(&a, 0, sizeof(a)); a.off = v; return a; }
static aff aff_from(const hyq_angle *h) {
    aff a = aff_c(h->shift);
    if (h->param >= 0 && h->scale != 0.0) { a.n = 1; a.idx[0] = h->param; a.coef[0] = h->scale; }
    return a;
}
static int aff_isc(const aff *a) { return a->n == 0; }
static aff aff_scale(aff a, double s) { int k; a.off *= s; for (k = 0; k < a.n; ++k) a.coef[k] *= s; return a; }
static aff aff_addc(aff a, double c) { a.off += c; return a; }
/* out = a + b; returns 0 if the term budget overflows */
static int aff_add(const aff *a, const aff *b, aff *out) {
    aff r = *a; int k, j;
    r.off += b->off;
    for (k = 0; k < b->n; ++k) {
        for (j = 0; j < r.n; ++j) if (r.idx[j] == b->idx[k]) { r.coef[j] += b->coef[k]; break; }
        if (j == r.n) { if (r.n >= MAXT) return 0; r.idx[r.n] = b->idx[k]; r.coef[r.n] = b->coef[k]; r.n++; }
    }
    /* drop cancelled terms */
    for (k = 0, j = 0; k < r.n; ++k) if (r.coef[k] != 0.0) { r.idx[j] = r.idx[k]; r.coef[j] = r.coef[k]; ++j; }
    r.n = j;
    *out = r;
    return 1;
}

/* ------------------------------------------------------------------ IR */
enum { K_NAT = 0, K_C1 = 1, K_A2 = 2 };

typedef struct {
    int      kind;
    int32_t  gate, q0, q1;
    int      na;
    aff      a[3];
    u2       u;
    uint32_t flags;
    int32_t  seg;
    double   idle[2];
    int      dead;
} op_t;

typedef struct { op_t *v; size_t n, cap; } opv;

static int opv_push(opv *v, const op_t *o) {
    if (v->n == v->cap) {
        size_t nc = v->cap ? 2 * v->cap : 256;
        op_t *p = (op_t *)realloc(v->v, nc * sizeof(op_t));
        if (!p) return HYQ_E_MEMORY;
        v->v = p; v->cap = nc;
    }
    v->v[v->n++] = *o;
    return HYQ_OK;
}

static op_t op_nat(int32_t g, int32_t q0, int32_t q1, int na, const aff *a) {
    op_t o; int k;
    memset(&o, 0, sizeof(o));
    o.kind = K_NAT; o.gate = g; o.q0 = q0; o.q1 = q1; o.na = na;
    for (k = 0; k < na; ++k) o.a[k] = a[k];
    return o;
}
static op_t op_c1(int32_t q, u2 u) { op_t o; memset(&o, 0, sizeof(o)); o.kind = K_C1; o.gate = -1; o.q0 = q; o.q1 = -1; o.u = u; return o; }

static int is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int gate_nang(int32_t g) {
    switch (g) {
        case HYQ_RX: case HYQ_RY: case HYQ_RZ: case HYQ_RZZ: case HYQ_PAULI_ROT: return 1;
        case HYQ_PRX: return 2;
        case HYQ_U3: return 3;
        default: return 0;
    }
}
static int op_is2q(const op_t *o) { return o->kind != K_C1 && is2q(o->gate); }
static int op_allconst(const op_t *o) { int k; for (k = 0; k < o->na; ++k) if (!aff_isc(&o->a[k])) return 0; return 1; }
static int op_const1q(const op_t *o) { return o->kind == K_C1 || (o->kind == K_NAT && !is2q(o->gate) && op_allconst(o)); }

/* matrix of a constant 1Q native op */
static u2 nat_mat(const op_t *o) {
    double a0 = o->na > 0 ? o->a[0].off : 0, a1 = o->na > 1 ? o->a[1].off : 0, a2 = o->na > 2 ? o->a[2].off : 0;
    if (o->kind == K_C1) return o->u;
    switch (o->gate) {
        case HYQ_H: return m_h();
        case HYQ_X: return m_x();
        case HYQ_Y: return m_y();
        case HYQ_Z: return m_z();
        case HYQ_S: return m_s();
        case HYQ_SDG: return m_sdg();
        case HYQ_SX: return m_sx();
        case HYQ_RX: return m_rx(a0);
        case HYQ_RY: return m_ry(a0);
        case HYQ_RZ: return m_rz(a0);
        case HYQ_PRX: return m_prx(a0, a1);
        case HYQ_U3: return m_u3(a0, a1, a2);
        default: return u2_id();
    }
}

/* 4x4 matrices in frame (first = q0, second = q1) */
static u4 g4(int32_t g) {
    u4 r; int k;
    memset(&r, 0, sizeof(r));
    switch (g) {
        case HYQ_CX: /* control first (bit0), target second (bit1) */
            r.m[0 * 4 + 0] = cx_(1, 0); r.m[2 * 4 + 2] = cx_(1, 0); r.m[3 * 4 + 1] = cx_(1, 0); r.m[1 * 4 + 3] = cx_(1, 0);
            break;
        case HYQ_CZ:
            r.m[0] = cx_(1, 0); r.m[5] = cx_(1, 0); r.m[10] = cx_(1, 0); r.m[15] = cx_(-1, 0);
            break;
        case HYQ_SWAP:
            r.m[0] = cx_(1, 0); r.m[1 * 4 + 2] = cx_(1, 0); r.m[2 * 4 + 1] = cx_(1, 0); r.m[15] = cx_(1, 0);
            break;
        case HYQ_ECR: { /* (X_first - Y_first X_second) / sqrt2 */
            u4 a = u4_kron(m_x(), u2_id()), b = u4_kron(m_y(), m_x());
            for (k = 0; k < 16; ++k) r.m[k] = cx_(R2 * (a.m[k].re - b.m[k].re), R2 * (a.m[k].im - b.m[k].im));
            break;
        }
        default:
            for (k = 0; k < 4; ++k) r.m[k * 5] = cx_(1, 0);
    }
    return r;
}
static u4 swap_frame(const u4 *a) { u4 s = g4(HYQ_SWAP), t = u4_mul(&s, a); return u4_mul(&t, &s); }

/* ------------------------------------------------------------------ compiler object */
enum { TG_CX = 0, TG_CZ = 1, TG_ECR = 2, TG_N = 3 };
#define P1_CACHE_MAX 65536 /* Pass-1 cache entries; FIFO eviction only beyond this (r002 re-audit P14) */
/* Pass 1 cache: Pass 1 runs once per (body id, has_tail, tail id, content hash) per compiler, so layout[] and the
   Pass 1 gate list are invariant across fold / twirl_instance even when the Pass 1 backend (qk_transpile) is not
   bit-reproducible between calls (Rust HashMap iteration order). */
typedef struct { int valid; uint64_t body_id, has_tail, tail_id, hash; opv P; int32_t *l2p; } p1entry;
static int tg_of(int32_t g) { return g == HYQ_CX ? TG_CX : g == HYQ_CZ ? TG_CZ : g == HYQ_ECR ? TG_ECR : -1; }
static const int32_t TG_GATE[TG_N] = {HYQ_CX, HYQ_CZ, HYQ_ECR};

struct hyq_compiler {
    hyq_compile_options o;
    int32_t  nq, npairs, vrz;
    uint32_t mask;
    int32_t *pairs;
    double  *eps2, *t1, *t2;
    int32_t *edge;            /* [nq*nq] directed pair index or -1 */
    int32_t  ent;             /* native Clifford entangler (CX, CZ, ECR) or -1 */
    u2       clif[24];
    int      dec_state[TG_N][2];  /* 0 unknown, 1 found, -1 impossible */
    u2       dec_pre[TG_N][2][2], dec_post[TG_N][2][2];
    int      pc_ok[TG_N + 1];
    int      pc_out[TG_N + 1][16];
    int      pc_sgn[TG_N + 1][16];
    p1entry *p1;              /* growable: every (body, tail) of a ZNE batch keeps its layout across folds */
    size_t   p1n, p1cap, p1_next;
    int32_t *l2p, *p2l, *prev, *path; /* path: [nq] routing scratch (r002 polemos P11) */
    double  *dist;
    int     *vis;
    /* merge scratch */
    size_t  *run, scr_cap;
    int32_t *ins_head, *ins_tail, *ins_next;
    opv      pool;
    /* outputs */
    int32_t *o_gate, *o_q0, *o_q1, *o_ab, *o_ptr, *o_idx, *o_layout;
    uint32_t *o_flags;
    double  *o_idle, *o_coef, *o_off;
    size_t   cap_ops, cap_ang, cap_terms;
    hyq_native nat;
    /* current run keys */
    uint64_t k_body, k_tail, k_has_tail, k_fold, k_twirl;
    int32_t  nlog, nparams;
    char     err[256];
};

static int fail(hyq_compiler *c, int code, const char *msg) {
    snprintf(c->err, sizeof(c->err), "%s", msg);
    return code;
}
static int nat_has(const hyq_compiler *c, int32_t g) { return g >= 0 && g < 32 && ((c->mask >> g) & 1u); }
static int32_t edge_of(const hyq_compiler *c, int32_t a, int32_t b) {
    if (a < 0 || b < 0 || a >= c->nq || b >= c->nq) return -1;
    return c->edge[a * c->nq + b];
}
static int adj(const hyq_compiler *c, int32_t a, int32_t b) { return edge_of(c, a, b) >= 0 || edge_of(c, b, a) >= 0; }

static uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

/* ------------------------------------------------------------------ Clifford tables */
static void build_cliffords(hyq_compiler *c) {
    u2 gen[2]; int n = 1, i, g, k;
    gen[0] = m_h(); gen[1] = m_s();
    c->clif[0] = u2_id();
    for (i = 0; i < n && n < 24; ++i) {
        for (g = 0; g < 2 && n < 24; ++g) {
            u2 cand = u2_mul(gen[g], c->clif[i]);
            for (k = 0; k < n; ++k) if (u2_eqp(cand, c->clif[k], 1e-9)) break;
            if (k == n) c->clif[n++] = cand;
        }
    }
}

/* find (post_f (x) post_s) * E_frame * (pre_f (x) pre_s) ~ T_frame */
static int find_local(hyq_compiler *c, int tg, int orient) {
    u4 T, E, Ef;
    int i, j, a, b;
    if (c->dec_state[tg][orient]) return c->dec_state[tg][orient] > 0;
    c->dec_state[tg][orient] = -1;
    if (c->ent < 0) return 0;
    T = g4(TG_GATE[tg]);
    E = g4(c->ent);
    Ef = orient ? swap_frame(&E) : E;
    for (i = 0; i < 24; ++i) for (j = 0; j < 24; ++j) {
        u4 B = u4_kron(c->clif[i], c->clif[j]);
        u4 L = u4_mul(&Ef, &B), Ld = u4_dag(&L), M = u4_mul(&T, &Ld);
        for (a = 0; a < 24; ++a) for (b = 0; b < 24; ++b) {
            u4 A = u4_kron(c->clif[a], c->clif[b]);
            if (u4_eqp(&M, &A, 1e-9, NULL)) {
                c->dec_pre[tg][orient][0] = c->clif[i]; c->dec_pre[tg][orient][1] = c->clif[j];
                c->dec_post[tg][orient][0] = c->clif[a]; c->dec_post[tg][orient][1] = c->clif[b];
                c->dec_state[tg][orient] = 1;
                return 1;
            }
        }
    }
    return 0;
}

/* Pauli conjugation G P G^dag = sgn * P' for G in {CX, CZ, ECR, SWAP}; index 3 = SWAP */
static void build_pauli_tables(hyq_compiler *c) {
    u2 pa[4]; int t, m, mm;
    pa[0] = u2_id(); pa[1] = m_x(); pa[2] = m_y(); pa[3] = m_z();
    for (t = 0; t <= TG_N; ++t) {
        u4 G = g4(t == TG_N ? HYQ_SWAP : TG_GATE[t]), Gd = u4_dag(&G);
        c->pc_ok[t] = 1;
        for (m = 0; m < 16; ++m) {
            u4 P = u4_kron(pa[m & 3], pa[m >> 2]), t1 = u4_mul(&G, &P), R = u4_mul(&t1, &Gd);
            int found = 0;
            for (mm = 0; mm < 16 && !found; ++mm) {
                u4 Q = u4_kron(pa[mm & 3], pa[mm >> 2]);
                cplx ph;
                if (u4_eqp(&R, &Q, 1e-9, &ph) && fabs(ph.im) < 1e-9) {
                    c->pc_out[t][m] = mm; c->pc_sgn[t][m] = ph.re > 0 ? 1 : -1; found = 1;
                }
            }
            if (!found) c->pc_ok[t] = 0;
        }
    }
}

/* ------------------------------------------------------------------ 1Q re-synthesis */
static double wrap(double t) { t = fmod(t, 2 * HQ_PI); if (t > HQ_PI) t -= 2 * HQ_PI; if (t <= -HQ_PI) t += 2 * HQ_PI; return t; }

/* U = e^{ia} RZ(phi) RY(theta) RZ(lam), theta in [0, pi] */
static void zyz(u2 U, double *th, double *ph, double *la) {
    double a00 = sqrt(cabs2(U.m[0])), a10 = sqrt(cabs2(U.m[2]));
    double t = 2.0 * atan2(a10, a00);
    double g00 = atan2(U.m[0].im, U.m[0].re), g10 = atan2(U.m[2].im, U.m[2].re);
    double g11 = atan2(U.m[3].im, U.m[3].re), g01m = atan2(-U.m[1].im, -U.m[1].re);
    if (a10 < 1e-14) { *ph = 0.0; *la = g11 - g00; }
    else if (a00 < 1e-14) { *la = 0.0; *ph = g10 - g01m; }
    else { *ph = g10 - g00; *la = g11 - g10; }
    *th = t;
}

/* emit native op list realising constant U on qubit q; returns count or <0 */
static int synth1q(hyq_compiler *c, u2 U, int32_t q, op_t *out) {
    double th, ph, la; int n = 0, k; u2 chk = u2_id();
    aff a[3];
    if (u2_eqp(U, u2_id(), 1e-13)) return 0;
    zyz(U, &th, &ph, &la);
#define RZ_(t) do { double w_ = wrap(t); if (fabs(w_) > 1e-15) { a[0] = aff_c(w_); out[n++] = op_nat(HYQ_RZ, q, -1, 1, a); } } while (0)
    if (th < TOL_ANG && nat_has(c, HYQ_RZ)) { RZ_(ph + la); }
    else if (th < TOL_ANG && nat_has(c, HYQ_U3)) { a[0] = aff_c(0); a[1] = aff_c(ph); a[2] = aff_c(la); out[n++] = op_nat(HYQ_U3, q, -1, 3, a); }
    else if (nat_has(c, HYQ_U3)) { a[0] = aff_c(th); a[1] = aff_c(ph); a[2] = aff_c(la); out[n++] = op_nat(HYQ_U3, q, -1, 3, a); }
    else if (nat_has(c, HYQ_RZ) && nat_has(c, HYQ_X) && fabs(th - HQ_PI) < TOL_ANG) {
        RZ_(la + HQ_PI); out[n++] = op_nat(HYQ_X, q, -1, 0, a); RZ_(ph);
    } else if (nat_has(c, HYQ_RZ) && nat_has(c, HYQ_SX) && fabs(th - HQ_PI / 2) < TOL_ANG) {
        RZ_(la - HQ_PI / 2); out[n++] = op_nat(HYQ_SX, q, -1, 0, a); RZ_(ph + HQ_PI / 2);
    } else if (nat_has(c, HYQ_RZ) && nat_has(c, HYQ_SX)) {
        RZ_(la + HQ_PI); out[n++] = op_nat(HYQ_SX, q, -1, 0, a); RZ_(HQ_PI - th);
        out[n++] = op_nat(HYQ_SX, q, -1, 0, a); RZ_(ph);
    } else if (nat_has(c, HYQ_RZ) && nat_has(c, HYQ_RX)) {
        RZ_(la - HQ_PI / 2); a[0] = aff_c(th); out[n++] = op_nat(HYQ_RX, q, -1, 1, a); RZ_(ph + HQ_PI / 2);
    } else if (nat_has(c, HYQ_RZ) && nat_has(c, HYQ_RY)) {
        RZ_(la); a[0] = aff_c(th); out[n++] = op_nat(HYQ_RY, q, -1, 1, a); RZ_(ph);
    } else if (nat_has(c, HYQ_PRX)) {
        /* U ~ PRX(th, ph + pi/2) RZ(ph + la); without a native RZ, RZ(g) ~ PRX(pi, g/2) PRX(pi, 0) */
        const double gz = wrap(ph + la);
        if (fabs(gz) > 1e-15) {
            if (nat_has(c, HYQ_RZ)) { RZ_(gz); }
            else {
                a[0] = aff_c(HQ_PI); a[1] = aff_c(0.0);    out[n++] = op_nat(HYQ_PRX, q, -1, 2, a);
                a[0] = aff_c(HQ_PI); a[1] = aff_c(gz / 2); out[n++] = op_nat(HYQ_PRX, q, -1, 2, a);
            }
        }
        if (th >= TOL_ANG) { a[0] = aff_c(th); a[1] = aff_c(ph + HQ_PI / 2); out[n++] = op_nat(HYQ_PRX, q, -1, 2, a); }
    } else {
        return fail(c, HYQ_E_UNSUPPORTED, "native_mask cannot express an arbitrary 1Q gate (need U3, or RZ with SX/RX/RY)");
    }
#undef RZ_
    for (k = 0; k < n; ++k) chk = u2_mul(nat_mat(&out[k]), chk);
    if (!u2_eqp(chk, U, TOL_SYN)) return fail(c, HYQ_E_NUMERIC, "internal: 1Q re-synthesis self-check failed");
    return n;
}

/* ------------------------------------------------------------------ Pass 1a: logical lowering */
static int push(opv *v, op_t o) { return opv_push(v, &o); }

/* parametric U3(t, p, l) with affine angles on qubit q */
static int emit_u3_aff(hyq_compiler *c, opv *v, int32_t q, aff t, aff p, aff l) {
    aff a[3]; int s = HYQ_OK;
    if (aff_isc(&t) && aff_isc(&p) && aff_isc(&l)) return push(v, op_c1(q, m_u3(t.off, p.off, l.off)));
    if (nat_has(c, HYQ_U3)) { a[0] = t; a[1] = p; a[2] = l; return push(v, op_nat(HYQ_U3, q, -1, 3, a)); }
    if (nat_has(c, HYQ_RZ) && nat_has(c, HYQ_SX)) {
        /* RZ(p) RY(t) RZ(l) ~ RZ(p) SX RZ(pi - t) SX RZ(l + pi)   (time order reversed) */
        a[0] = aff_addc(l, HQ_PI);                 if ((s = push(v, op_nat(HYQ_RZ, q, -1, 1, a))) < 0) return s;
        if ((s = push(v, op_nat(HYQ_SX, q, -1, 0, a))) < 0) return s;
        a[0] = aff_addc(aff_scale(t, -1.0), HQ_PI); if ((s = push(v, op_nat(HYQ_RZ, q, -1, 1, a))) < 0) return s;
        if ((s = push(v, op_nat(HYQ_SX, q, -1, 0, a))) < 0) return s;
        a[0] = p;                                  return push(v, op_nat(HYQ_RZ, q, -1, 1, a));
    }
    if (nat_has(c, HYQ_RZ) && nat_has(c, HYQ_RX)) {
        a[0] = aff_addc(l, -HQ_PI / 2); if ((s = push(v, op_nat(HYQ_RZ, q, -1, 1, a))) < 0) return s;
        a[0] = t;                       if ((s = push(v, op_nat(HYQ_RX, q, -1, 1, a))) < 0) return s;
        a[0] = aff_addc(p, HQ_PI / 2);  return push(v, op_nat(HYQ_RZ, q, -1, 1, a));
    }
    if (nat_has(c, HYQ_RZ) && nat_has(c, HYQ_RY)) {
        a[0] = l; if ((s = push(v, op_nat(HYQ_RZ, q, -1, 1, a))) < 0) return s;
        a[0] = t; if ((s = push(v, op_nat(HYQ_RY, q, -1, 1, a))) < 0) return s;
        a[0] = p; return push(v, op_nat(HYQ_RZ, q, -1, 1, a));
    }
    if (nat_has(c, HYQ_RZ) && nat_has(c, HYQ_PRX)) {
        /* RZ(p) RY(t) RZ(l) ~ PRX(t, p + pi/2) RZ(p) RZ(l)   (time order: RZ(l), RZ(p), PRX) */
        a[0] = l; if ((s = push(v, op_nat(HYQ_RZ, q, -1, 1, a))) < 0) return s;
        a[0] = p; if ((s = push(v, op_nat(HYQ_RZ, q, -1, 1, a))) < 0) return s;
        a[0] = t; a[1] = aff_addc(p, HQ_PI / 2); return push(v, op_nat(HYQ_PRX, q, -1, 2, a));
    }
    if (nat_has(c, HYQ_PRX)) {
        /* PRX-only (r002 re-audit P15): PRX(pi, g/2) PRX(pi, 0) = -RZ(g) (time order PRX(pi, 0) first), so
           RZ(p) RY(t) RZ(l) ~ PRX(t, p + pi/2) RZ(p + l) = PRX(t, p + pi/2) PRX(pi, (p + l)/2) PRX(pi, 0) */
        aff pl; int k, nz;
        const aff *zs[2]; zs[0] = &l; zs[1] = &p;
        if (aff_add(&l, &p, &pl)) { zs[0] = &pl; nz = 1; } else nz = 2; /* term budget overflow: two RZ lowerings */
        for (k = 0; k < nz; ++k) {
            if (aff_isc(zs[k]) && zs[k]->off == 0.0) continue;
            a[0] = aff_c(HQ_PI); a[1] = aff_c(0.0);             if ((s = push(v, op_nat(HYQ_PRX, q, -1, 2, a))) < 0) return s;
            a[0] = aff_c(HQ_PI); a[1] = aff_scale(*zs[k], 0.5); if ((s = push(v, op_nat(HYQ_PRX, q, -1, 2, a))) < 0) return s;
        }
        if (aff_isc(&t) && t.off == 0.0) return HYQ_OK;
        a[0] = t; a[1] = aff_addc(p, HQ_PI / 2); return push(v, op_nat(HYQ_PRX, q, -1, 2, a));
    }
    return fail(c, HYQ_E_UNSUPPORTED, "native_mask cannot express a parametric 1Q rotation");
}

static int emit_rz_aff(hyq_compiler *c, opv *v, int32_t q, aff t) {
    if (aff_isc(&t)) return push(v, op_c1(q, m_rz(t.off)));
    if (nat_has(c, HYQ_RZ)) return push(v, op_nat(HYQ_RZ, q, -1, 1, &t));
    return emit_u3_aff(c, v, q, aff_c(0), aff_c(0), t);
}

static int lower_logical(hyq_compiler *c, const hyq_circuit *cir, opv *v) {
    size_t i; int s = HYQ_OK;
    for (i = 0; i < cir->nops && s >= 0; ++i) {
        const hyq_op *op = &cir->ops[i];
        int32_t q0 = op->q[0], q1 = op->q[1];
        aff a0 = aff_from(&op->a[0]), a1 = aff_from(&op->a[1]), a2 = aff_from(&op->a[2]);
        op_t o;
        switch (op->gate) {
            case HYQ_H: s = push(v, op_c1(q0, m_h())); break;
            case HYQ_X: s = push(v, op_c1(q0, m_x())); break;
            case HYQ_Y: s = push(v, op_c1(q0, m_y())); break;
            case HYQ_Z: s = push(v, op_c1(q0, m_z())); break;
            case HYQ_S: s = push(v, op_c1(q0, m_s())); break;
            case HYQ_SDG: s = push(v, op_c1(q0, m_sdg())); break;
            case HYQ_SX: s = push(v, op_c1(q0, m_sx())); break;
            case HYQ_RZ: s = emit_rz_aff(c, v, q0, a0); break;
            case HYQ_RX:
                if (aff_isc(&a0)) s = push(v, op_c1(q0, m_rx(a0.off)));
                else if (nat_has(c, HYQ_RX)) s = push(v, op_nat(HYQ_RX, q0, -1, 1, &a0));
                else s = emit_u3_aff(c, v, q0, a0, aff_c(-HQ_PI / 2), aff_c(HQ_PI / 2));
                break;
            case HYQ_RY:
                if (aff_isc(&a0)) s = push(v, op_c1(q0, m_ry(a0.off)));
                else if (nat_has(c, HYQ_RY)) s = push(v, op_nat(HYQ_RY, q0, -1, 1, &a0));
                else s = emit_u3_aff(c, v, q0, a0, aff_c(0), aff_c(0));
                break;
            case HYQ_PRX:
                if (aff_isc(&a0) && aff_isc(&a1)) s = push(v, op_c1(q0, m_prx(a0.off, a1.off)));
                else if (nat_has(c, HYQ_PRX)) { aff aa[2]; aa[0] = a0; aa[1] = a1; s = push(v, op_nat(HYQ_PRX, q0, -1, 2, aa)); }
                else s = emit_u3_aff(c, v, q0, a0, aff_addc(a1, -HQ_PI / 2), aff_addc(aff_scale(a1, -1.0), HQ_PI / 2));
                break;
            case HYQ_U3: s = emit_u3_aff(c, v, q0, a0, a1, a2); break;
            case HYQ_CX: case HYQ_CZ: case HYQ_ECR: case HYQ_SWAP:
                memset(&o, 0, sizeof(o)); o.kind = K_A2; o.gate = op->gate; o.q0 = q0; o.q1 = q1;
                s = push(v, o);
                break;
            case HYQ_RZZ:
                memset(&o, 0, sizeof(o)); o.kind = K_A2; o.gate = HYQ_RZZ; o.q0 = q0; o.q1 = q1; o.na = 1; o.a[0] = a0;
                s = push(v, o);
                break;
            case HYQ_PAULI_ROT: {
                /* exp(-i t/2 P) = V^dag [CX ladder; RZ(t); ladder^dag] V with V P V^dag = Z on each support qubit */
                int32_t sup[64]; int ns = 0, k; int32_t q;
                for (q = 0; q < cir->nqubits && q < 64; ++q) if (((op->x | op->z) >> q) & 1ULL) sup[ns++] = q;
                if (ns == 0) break; /* identity: global phase only */
                for (k = 0; k < ns && s >= 0; ++k) {
                    int xb = (int)((op->x >> sup[k]) & 1ULL), zb = (int)((op->z >> sup[k]) & 1ULL);
                    if (xb && !zb) s = push(v, op_c1(sup[k], m_h()));
                    else if (xb && zb) s = push(v, op_c1(sup[k], u2_mul(m_h(), m_sdg())));
                }
                for (k = 0; k + 1 < ns && s >= 0; ++k) {
                    memset(&o, 0, sizeof(o)); o.kind = K_A2; o.gate = HYQ_CX; o.q0 = sup[k]; o.q1 = sup[k + 1]; s = push(v, o);
                }
                if (s >= 0) s = emit_rz_aff(c, v, sup[ns - 1], a0);
                for (k = ns - 2; k >= 0 && s >= 0; --k) {
                    memset(&o, 0, sizeof(o)); o.kind = K_A2; o.gate = HYQ_CX; o.q0 = sup[k]; o.q1 = sup[k + 1]; s = push(v, o);
                }
                for (k = 0; k < ns && s >= 0; ++k) {
                    int xb = (int)((op->x >> sup[k]) & 1ULL), zb = (int)((op->z >> sup[k]) & 1ULL);
                    if (xb && !zb) s = push(v, op_c1(sup[k], m_h()));
                    else if (xb && zb) s = push(v, op_c1(sup[k], u2_dag(u2_mul(m_h(), m_sdg()))));
                }
                break;
            }
            default:
                return fail(c, HYQ_E_UNSUPPORTED, "unsupported logical gate");
        }
    }
    return s;
}

/* ------------------------------------------------------------------ Pass 1b: route + 2Q lowering */
static int emit_2q_clifford(hyq_compiler *c, opv *v, int32_t g, int32_t p, int32_t q) {
    int tg = tg_of(g), orient, s;
    if (nat_has(c, g) && edge_of(c, p, q) >= 0) return push(v, op_nat(g, p, q, 0, NULL));
    if (g == HYQ_CZ && nat_has(c, HYQ_CZ) && edge_of(c, q, p) >= 0) return push(v, op_nat(HYQ_CZ, q, p, 0, NULL));
    /* SWAP is symmetric too: a native SWAP on the reverse directed edge realises it in one op (r002 polemos P07) */
    if (g == HYQ_SWAP && nat_has(c, HYQ_SWAP) && edge_of(c, q, p) >= 0) return push(v, op_nat(HYQ_SWAP, q, p, 0, NULL));
    if (g == HYQ_SWAP) {
        if ((s = emit_2q_clifford(c, v, HYQ_CX, p, q)) < 0) return s;
        if ((s = emit_2q_clifford(c, v, HYQ_CX, q, p)) < 0) return s;
        return emit_2q_clifford(c, v, HYQ_CX, p, q);
    }
    if (tg < 0) return fail(c, HYQ_E_UNSUPPORTED, "internal: non-Clifford 2Q in Clifford emitter");
    orient = edge_of(c, p, q) >= 0 ? 0 : (edge_of(c, q, p) >= 0 ? 1 : -1);
    if (orient < 0) return fail(c, HYQ_E_BACKEND, "internal: router left a non-adjacent 2Q gate");
    if (!find_local(c, tg, orient)) return fail(c, HYQ_E_UNSUPPORTED, "no native Clifford entangler (CX/CZ/ECR) can realise this 2Q gate");
    if (!u2_eqp(c->dec_pre[tg][orient][0], u2_id(), 1e-12) && (s = push(v, op_c1(p, c->dec_pre[tg][orient][0]))) < 0) return s;
    if (!u2_eqp(c->dec_pre[tg][orient][1], u2_id(), 1e-12) && (s = push(v, op_c1(q, c->dec_pre[tg][orient][1]))) < 0) return s;
    if ((s = push(v, orient ? op_nat(c->ent, q, p, 0, NULL) : op_nat(c->ent, p, q, 0, NULL))) < 0) return s;
    if (!u2_eqp(c->dec_post[tg][orient][0], u2_id(), 1e-12) && (s = push(v, op_c1(p, c->dec_post[tg][orient][0]))) < 0) return s;
    if (!u2_eqp(c->dec_post[tg][orient][1], u2_id(), 1e-12) && (s = push(v, op_c1(q, c->dec_post[tg][orient][1]))) < 0) return s;
    return HYQ_OK;
}

static int route_path(hyq_compiler *c, int32_t src, int32_t dst) {
    int32_t n = c->nq, i, u, w;
    for (i = 0; i < n; ++i) { c->dist[i] = HUGE_VAL; c->prev[i] = -1; c->vis[i] = 0; }
    c->dist[src] = 0.0;
    for (;;) {
        double best = HUGE_VAL; u = -1;
        for (i = 0; i < n; ++i) if (!c->vis[i] && c->dist[i] < best) { best = c->dist[i]; u = i; }
        if (u < 0 || u == dst) break;
        c->vis[u] = 1;
        for (w = 0; w < n; ++w) {
            double wt;
            int32_t e1 = edge_of(c, u, w), e2 = edge_of(c, w, u);
            if (e1 < 0 && e2 < 0) continue;
            wt = 1.0;
            if (c->o.noise_aware && c->eps2) {
                double ep = 1.0;
                if (e1 >= 0 && c->eps2[e1] < ep) ep = c->eps2[e1];
                if (e2 >= 0 && c->eps2[e2] < ep) ep = c->eps2[e2];
                wt = -log(1.0 - (ep < 0.999999 ? ep : 0.999999)) + 1e-9;
            }
            if (c->dist[u] + wt < c->dist[w]) { c->dist[w] = c->dist[u] + wt; c->prev[w] = u; }
        }
    }
    return c->dist[dst] < HUGE_VAL;
}

static int do_swap_phys(hyq_compiler *c, opv *v, int32_t a, int32_t b) {
    int32_t la = c->p2l[a], lb = c->p2l[b];
    int s = emit_2q_clifford(c, v, HYQ_SWAP, a, b);
    if (s < 0) return s;
    c->p2l[a] = lb; c->p2l[b] = la;
    if (la >= 0) c->l2p[la] = b;
    if (lb >= 0) c->l2p[lb] = a;
    return HYQ_OK;
}

static int route_and_lower(hyq_compiler *c, const opv *L, opv *P) {
    size_t i; int32_t k; int s = HYQ_OK;
    for (k = 0; k < c->nq; ++k) c->p2l[k] = -1;
    for (k = 0; k < c->nlog; ++k) { c->l2p[k] = k; c->p2l[k] = k; }
    for (i = 0; i < L->n && s >= 0; ++i) {
        op_t o = L->v[i];
        if (o.kind != K_A2) { o.q0 = c->l2p[o.q0]; s = push(P, o); continue; }
        if (o.gate == HYQ_SWAP && c->o.opt_level >= 2) { /* elide permutation: relabel only */
            int32_t pa = c->l2p[o.q0], pb = c->l2p[o.q1];
            c->l2p[o.q0] = pb; c->l2p[o.q1] = pa; c->p2l[pa] = o.q1; c->p2l[pb] = o.q0;
            continue;
        }
        {
            int32_t p = c->l2p[o.q0], q = c->l2p[o.q1];
            if (!adj(c, p, q)) {
                int32_t *path = c->path, np = 0, x;
                if (!route_path(c, p, q)) return fail(c, HYQ_E_UNSUPPORTED, "coupling map is disconnected for a required 2Q gate");
                for (x = q; x >= 0 && np < c->nq; x = c->prev[x]) path[np++] = x; /* reversed: q ... p (simple path, <= nq nodes) */
                /* walk p toward q until adjacent */
                for (k = np - 1; k >= 2 && s >= 0; --k) s = do_swap_phys(c, P, path[k], path[k - 1]);
                if (s < 0) return s;
                p = c->l2p[o.q0]; q = c->l2p[o.q1];
                if (!adj(c, p, q)) return fail(c, HYQ_E_BACKEND, "internal: routing failed");
            }
            if (o.gate == HYQ_RZZ) {
                if (nat_has(c, HYQ_RZZ) && !c->o.pauli_twirl_2q) {
                    s = push(P, edge_of(c, p, q) >= 0 ? op_nat(HYQ_RZZ, p, q, 1, o.a) : op_nat(HYQ_RZZ, q, p, 1, o.a));
                } else {
                    if ((s = emit_2q_clifford(c, P, HYQ_CX, p, q)) < 0) return s;
                    if ((s = emit_rz_aff(c, P, q, o.a[0])) < 0) return s;
                    s = emit_2q_clifford(c, P, HYQ_CX, p, q);
                }
            } else {
                s = emit_2q_clifford(c, P, o.gate, p, q);
            }
        }
    }
    return s;
}

/* ------------------------------------------------------------------ Pass 1 via Qiskit C (qk_transpile) */
#ifdef HYQ_HAVE_QISKIT_C
#include <ctype.h>
#include <qiskit.h>

/* affine parser for qk_param_str output over symbols t0..t{np-1} (dense coefficients) */
typedef struct { const char *s; int np, bad; } qkp;
typedef struct { double off; double c[64]; } dense;
static dense d_c(double v) { dense d; memset(&d, 0, sizeof(d)); d.off = v; return d; }
static int d_isc(const dense *d, int np) { int i; for (i = 0; i < np; ++i) if (d->c[i] != 0.0) return 0; return 1; }
static void qsp(qkp *P) { while (*P->s == ' ') P->s++; }
static dense qexpr(qkp *P);
static dense qatom(qkp *P) {
    char *e; double v; dense a;
    qsp(P);
    if (*P->s == '(') { P->s++; a = qexpr(P); qsp(P); if (*P->s == ')') P->s++; else P->bad = 1; return a; }
    if (*P->s == '-') { int i; P->s++; a = qatom(P); a.off = -a.off; for (i = 0; i < P->np; ++i) a.c[i] = -a.c[i]; return a; }
    if (*P->s == 't' && isdigit((unsigned char)P->s[1])) {
        long k = strtol(P->s + 1, &e, 10); P->s = e; a = d_c(0.0);
        if (k >= 0 && k < P->np) a.c[k] = 1.0; else P->bad = 1;
        return a;
    }
    if (!strncmp(P->s, "pi", 2)) { P->s += 2; return d_c(HQ_PI); }
    v = strtod(P->s, &e);
    if (e == P->s) { P->bad = 1; return d_c(0.0); }
    P->s = e;
    return d_c(v);
}
static dense qterm(qkp *P) {
    dense a = qatom(P);
    for (;;) {
        int div, i; dense b; double f;
        qsp(P);
        if ((*P->s != '*' && *P->s != '/') || P->s[1] == '*') { if (*P->s == '*') P->bad = 1; return a; }
        div = *P->s++ == '/'; b = qatom(P);
        if (!d_isc(&b, P->np)) { dense t; if (div || !d_isc(&a, P->np)) P->bad = 1; t = a; a = b; b = t; }
        f = div ? 1.0 / b.off : b.off;
        a.off *= f; for (i = 0; i < P->np; ++i) a.c[i] *= f;
    }
}
static dense qexpr(qkp *P) {
    dense a = qterm(P);
    for (;;) {
        double sg; dense b; int i;
        qsp(P);
        if (*P->s != '+' && *P->s != '-') return a;
        sg = *P->s++ == '-' ? -1.0 : 1.0; b = qterm(P);
        a.off += sg * b.off; for (i = 0; i < P->np; ++i) a.c[i] += sg * b.c[i];
    }
}
static int qk_aff(hyq_compiler *c, const QkParam *prm, aff *out) {
    char *str = qk_param_str(prm); qkp P; dense d; int i;
    if (!str) return fail(c, HYQ_E_BACKEND, "qk_param_str failed");
    P.s = str; P.np = c->nparams; P.bad = 0;
    d = qexpr(&P); qsp(&P); if (*P.s) P.bad = 1;
    *out = aff_c(d.off);
    for (i = 0; i < c->nparams && !P.bad; ++i) if (d.c[i] != 0.0) {
        if (out->n >= MAXT) { P.bad = 1; break; }
        out->idx[out->n] = i; out->coef[out->n] = d.c[i]; out->n++;
    }
    if (P.bad) { snprintf(c->err, sizeof(c->err), "qk: angle is not affine in theta: %.180s", str); qk_str_free(str); return HYQ_E_NUMERIC; }
    qk_str_free(str);
    return HYQ_OK;
}
static QkParam *qk_from_aff(QkParam **sym, const aff *a) {
    QkParam *r = qk_param_from_double(a->off); int k;
    for (k = 0; k < a->n; ++k) {
        QkParam *cf = qk_param_from_double(a->coef[k]), *m = qk_param_zero(), *r2 = qk_param_zero();
        qk_param_mul(m, sym[a->idx[k]], cf); qk_param_add(r2, r, m);
        qk_param_free(cf); qk_param_free(m); qk_param_free(r);
        r = r2;
    }
    return r;
}
static int qk_gate_of(int32_t g, QkGate *out) {
    switch (g) {
        case HYQ_H: *out = QkGate_H; return 1; case HYQ_X: *out = QkGate_X; return 1; case HYQ_Y: *out = QkGate_Y; return 1;
        case HYQ_Z: *out = QkGate_Z; return 1; case HYQ_S: *out = QkGate_S; return 1; case HYQ_SDG: *out = QkGate_Sdg; return 1;
        case HYQ_SX: *out = QkGate_SX; return 1; case HYQ_RX: *out = QkGate_RX; return 1; case HYQ_RY: *out = QkGate_RY; return 1;
        case HYQ_RZ: *out = QkGate_RZ; return 1; case HYQ_PRX: *out = QkGate_R; return 1; case HYQ_U3: *out = QkGate_U3; return 1;
        case HYQ_CX: *out = QkGate_CX; return 1; case HYQ_CZ: *out = QkGate_CZ; return 1; case HYQ_ECR: *out = QkGate_ECR; return 1;
        case HYQ_SWAP: *out = QkGate_Swap; return 1; case HYQ_RZZ: *out = QkGate_RZZ; return 1;
        default: return 0;
    }
}
static int32_t hyq_of_name(const char *n) {
    static const char *names[] = {"h", "x", "y", "z", "s", "sdg", "sx", "rx", "ry", "rz", "r", "u3", "cx", "cz", "ecr", "swap", "rzz", "u"};
    static const int32_t ids[] = {HYQ_H, HYQ_X, HYQ_Y, HYQ_Z, HYQ_S, HYQ_SDG, HYQ_SX, HYQ_RX, HYQ_RY, HYQ_RZ, HYQ_PRX, HYQ_U3,
                                  HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP, HYQ_RZZ, HYQ_U3};
    size_t i;
    for (i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i) if (!strcmp(n, names[i])) return ids[i];
    return -1;
}

/* union-find helpers for the routability pre-check */
static int32_t uf_find(int32_t *p, int32_t x) { while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; } return x; }
/* component sizes of the union-find forest over [0, n) that are >= minsz, descending; returns their count */
static int32_t uf_sizes(int32_t *p, int32_t *cnt, int32_t n, int32_t minsz, int32_t *out) {
    int32_t i, m = 0;
    for (i = 0; i < n; ++i) cnt[i] = 0;
    for (i = 0; i < n; ++i) ++cnt[uf_find(p, i)];
    for (i = 0; i < n; ++i) if (cnt[i] >= minsz) {
        int32_t j = m++;
        while (j > 0 && out[j - 1] < cnt[i]) { out[j] = out[j - 1]; --j; }
        out[j] = cnt[i];
    }
    return m;
}
/* exact bin packing of items (descending) into bins by DFS, bounded by *budget nodes:
   1 packs, 0 cannot pack, -1 budget exhausted (undecided) */
static int pack_dfs(const int32_t *item, int32_t ni, int32_t *bin, int32_t nb, int32_t i, long *budget) {
    int32_t b, j;
    if (i == ni) return 1;
    if (--*budget < 0) return -1;
    for (b = 0; b < nb; ++b) {
        int r;
        if (bin[b] < item[i]) continue;
        for (j = 0; j < b; ++j) if (bin[j] == bin[b]) break;
        if (j < b) continue;                      /* a bin with this remaining capacity was tried already */
        bin[b] -= item[i]; r = pack_dfs(item, ni, bin, nb, i + 1, budget); bin[b] += item[i];
        if (r != 0) return r;
    }
    return 0;
}
/* Necessary routability condition (r002 polemos #9, re-audit P15): each connected component of the logical
   interaction graph must sit inside one connected component of the (undirected) coupling map, so the logical
   component sizes (>= 2) must bin-pack into the hardware component sizes (isolated logical qubits fit anywhere;
   nlogical <= nphysical is checked elsewhere). Exact up to a search budget; an undecided search counts as
   routable, so the check never rejects a routable circuit. Returns 1 routable, 0 not, <0 on allocation failure. */
static int qk_routable(const hyq_compiler *c, const opv *L) {
    int32_t *p = (int32_t *)malloc((size_t)c->nq * 4 * sizeof(int32_t)), *cnt, *hc, *lc, i, nh, nl;
    long budget = 1L << 20; size_t k; int r;
    if (!p) return HYQ_E_MEMORY;
    cnt = p + c->nq; hc = cnt + c->nq; lc = hc + c->nq;
    for (i = 0; i < c->nq; ++i) p[i] = i;
    for (i = 0; i < c->npairs; ++i) p[uf_find(p, c->pairs[2 * i])] = uf_find(p, c->pairs[2 * i + 1]);
    nh = uf_sizes(p, cnt, c->nq, 2, hc);
    for (i = 0; i < c->nq; ++i) p[i] = i;
    for (k = 0; k < L->n; ++k) if (L->v[k].kind == K_A2) p[uf_find(p, L->v[k].q0)] = uf_find(p, L->v[k].q1);
    nl = uf_sizes(p, cnt, c->nlog, 2, lc);
    r = pack_dfs(lc, nl, hc, nh, 0, &budget);
    free(p);
    return r != 0;
}

static int qk_pass1(hyq_compiler *c, const opv *L, opv *P) {
    QkTarget *T; QkCircuit *qc; QkParam **sym; QkTranspileOptions o; QkTranspileResult R; QkExitCode x;
    char *msg = NULL, nm[32]; size_t i, N; int32_t g, k; int s = HYQ_OK, any2q = 0;
    uint32_t *fl;
    for (i = 0; i < L->n; ++i) any2q |= L->v[i].kind == K_A2;
    if (c->o.pauli_twirl_2q && any2q && c->ent < 0)
        return fail(c, HYQ_E_UNSUPPORTED, "pauli_twirl_2q requires a native Clifford 2Q gate (CX/CZ/ECR)");
    if (any2q) {
        const int r = qk_routable(c, L);
        if (r < 0) return r;
        if (!r) return fail(c, HYQ_E_UNSUPPORTED, "coupling map is disconnected for a required 2Q interaction (no layout can route it)");
    }
    T = qk_target_new((uint32_t)c->nq);
    for (g = 0; g < HYQ_PAULI_ROT; ++g) {
        QkGate qg; QkTargetEntry *e;
        if (!nat_has(c, g) || !qk_gate_of(g, &qg)) continue;
        if (g == HYQ_RZZ && c->o.pauli_twirl_2q) continue; /* force Clifford 2Q + RZ */
        e = qk_target_entry_new(qg);  /* a native SWAP stays in the target (r002 polemos P07) */
        if (is2q(g)) {
            for (k = 0; k < c->npairs; ++k) {
                uint32_t qa[2]; qa[0] = (uint32_t)c->pairs[2 * k]; qa[1] = (uint32_t)c->pairs[2 * k + 1];
                if (c->edge[c->pairs[2 * k] * c->nq + c->pairs[2 * k + 1]] != k) continue; /* duplicate directed pair */
                qk_target_entry_add_property(e, qa, 2, c->t2 ? c->t2[k] * 1e-6 : 0.0, (c->o.noise_aware && c->eps2) ? c->eps2[k] : 0.0); /* noise_aware = 0: error-blind layout */
            }
        } else {
            for (k = 0; k < c->nq; ++k) {
                uint32_t qa = (uint32_t)k; int virt = g == HYQ_RZ && c->vrz;
                qk_target_entry_add_property(e, &qa, 1, virt || !c->t1 ? 0.0 : c->t1[k] * 1e-6, 0.0);
            }
        }
        qk_target_add_instruction(T, e);
    }
    qc = qk_circuit_new((uint32_t)c->nlog, 0);
    sym = (QkParam **)calloc((size_t)c->nparams + 1, sizeof(QkParam *));
    if (!sym) { qk_circuit_free(qc); qk_target_free(T); return HYQ_E_MEMORY; }
    for (k = 0; k < c->nparams; ++k) { snprintf(nm, sizeof(nm), "t%d", (int)k); sym[k] = qk_param_new_symbol(nm); }
    for (i = 0; i < L->n && s >= 0; ++i) {
        const op_t *op = &L->v[i]; uint32_t q[2]; QkGate qg;
        q[0] = (uint32_t)op->q0; q[1] = (uint32_t)(op->q1 < 0 ? 0 : op->q1);
        if (op->kind == K_C1) {
            double th, ph, la, ang[3];
            zyz(op->u, &th, &ph, &la); ang[0] = th; ang[1] = ph; ang[2] = la;
            qk_circuit_gate(qc, QkGate_U, q, ang);
            continue;
        }
        if (!qk_gate_of(op->gate, &qg)) { s = fail(c, HYQ_E_UNSUPPORTED, "qk: unmapped gate"); break; }
        if (op->na == 0) { qk_circuit_gate(qc, qg, q, NULL); continue; }
        if (op_allconst(op)) {
            double ang[3]; for (k = 0; k < op->na; ++k) ang[k] = op->a[k].off;
            qk_circuit_gate(qc, qg, q, ang);
        } else {
            QkParam *pp[3]; const QkParam *cp[3];
            for (k = 0; k < op->na; ++k) { pp[k] = qk_from_aff(sym, &op->a[k]); cp[k] = pp[k]; }
            qk_circuit_parameterized_gate(qc, qg, q, cp);
            for (k = 0; k < op->na; ++k) qk_param_free(pp[k]);
        }
    }
    if (s < 0) { qk_circuit_free(qc); qk_target_free(T); for (k = 0; k < c->nparams; ++k) qk_param_free(sym[k]); free(sym); return s; }
    o = qk_transpiler_default_options();
    o.optimization_level = (uint8_t)c->o.opt_level;
    {   /* Pass 1 RNG keyed only on (seed, body id, has_tail, tail id): layout is fold/twirl invariant */
        uint64_t h = splitmix64(c->o.seed);
        h = splitmix64(h ^ c->k_body); h = splitmix64(h ^ c->k_has_tail); h = splitmix64(h ^ c->k_tail);
        o.seed = (int64_t)(h >> 1);
    }
    x = qk_transpile(qc, T, &o, &R, &msg);
    qk_circuit_free(qc); qk_target_free(T);
    for (k = 0; k < c->nparams; ++k) qk_param_free(sym[k]);
    free(sym);
    if (x) { snprintf(c->err, sizeof(c->err), "qk_transpile: %.200s", msg ? msg : "failed"); if (msg) qk_str_free(msg); return HYQ_E_BACKEND; }
    fl = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)(c->nq + c->nlog + 1));
    if (!fl) { qk_circuit_free(R.circuit); qk_transpile_layout_free(R.layout); return HYQ_E_MEMORY; }
    qk_transpile_layout_final_layout(R.layout, true, fl);
    for (k = 0; k < c->nq; ++k) c->p2l[k] = -1;
    for (k = 0; k < c->nlog; ++k) { c->l2p[k] = (int32_t)fl[k]; if (fl[k] < (uint32_t)c->nq) c->p2l[fl[k]] = k; else s = fail(c, HYQ_E_BACKEND, "qk: bad final layout"); }
    free(fl);
    N = qk_circuit_num_instructions(R.circuit);
    for (i = 0; i < N && s >= 0; ++i) {
        QkCircuitInstruction in; int32_t hg; op_t op;
        qk_circuit_get_instruction(R.circuit, i, &in);
        if (!strcmp(in.name, "barrier") || !strcmp(in.name, "delay") || !strcmp(in.name, "id")) { qk_circuit_instruction_clear(&in); continue; }
        hg = hyq_of_name(in.name);
        if (hg < 0 || !nat_has(c, hg)) { snprintf(c->err, sizeof(c->err), "qk: unexpected output gate '%.40s'", in.name); s = HYQ_E_BACKEND; }
        else {
            aff a[3]; int na = gate_nang(hg);
            for (k = 0; k < na && s >= 0; ++k) s = qk_aff(c, in.params[k], &a[k]);
            if (s >= 0) {
                op = op_nat(hg, (int32_t)in.qubits[0], is2q(hg) ? (int32_t)in.qubits[1] : -1, na, a);
                if (is2q(hg) && edge_of(c, op.q0, op.q1) < 0) {
                    if ((hg == HYQ_CZ || hg == HYQ_RZZ || hg == HYQ_SWAP) && edge_of(c, op.q1, op.q0) >= 0) { int32_t t = op.q0; op.q0 = op.q1; op.q1 = t; }
                    else s = fail(c, HYQ_E_BACKEND, "qk: output 2Q gate off the directed coupling map");
                }
                if (s >= 0) s = opv_push(P, &op);
            }
        }
        qk_circuit_instruction_clear(&in);
    }
    qk_circuit_free(R.circuit); qk_transpile_layout_free(R.layout);
    return s;
}
#endif /* HYQ_HAVE_QISKIT_C */

/* ------------------------------------------------------------------ cancellation & merging */
static size_t next_on_wire(const opv *v, size_t from, int32_t w) {
    size_t j;
    for (j = from; j < v->n; ++j) {
        const op_t *o = &v->v[j];
        if (o->dead) continue;
        if (o->q0 == w || (op_is2q(o) && o->q1 == w)) return j;
    }
    return (size_t)-1;
}

static int cancel_2q(opv *v) {
    size_t i; int changed = 0;
    for (i = 0; i < v->n; ++i) {
        op_t *o = &v->v[i]; size_t j1, j2;
        if (o->dead || !op_is2q(o) || o->gate == HYQ_RZZ) continue;
        j1 = next_on_wire(v, i + 1, o->q0); j2 = next_on_wire(v, i + 1, o->q1);
        if (j1 == (size_t)-1 || j1 != j2) continue;
        {
            op_t *p = &v->v[j1];
            int same = p->gate == o->gate && ((p->q0 == o->q0 && p->q1 == o->q1) ||
                       ((o->gate == HYQ_CZ || o->gate == HYQ_SWAP) && p->q0 == o->q1 && p->q1 == o->q0));
            if (same && p->seg == o->seg) { o->dead = 1; p->dead = 1; changed = 1; }
        }
    }
    return changed;
}

static int compact(opv *v) { size_t i, j = 0; for (i = 0; i < v->n; ++i) if (!v->v[i].dead) v->v[j++] = v->v[i]; v->n = j; return HYQ_OK; }

static int nonvirtual(const hyq_compiler *c, const op_t *o) {
    if (o->kind == K_C1) return 1000;
    if (o->gate == HYQ_RZ && c->vrz) return 0;
    return 1;
}

/* fuse adjacent RZ (same wire, same segment) */
static int fuse_rz(opv *v) {
    size_t i; int changed = 0;
    for (i = 0; i < v->n; ++i) {
        op_t *o = &v->v[i]; size_t j;
        if (o->dead || o->kind != K_NAT || o->gate != HYQ_RZ) continue;
        j = next_on_wire(v, i + 1, o->q0);
        if (j == (size_t)-1) continue;
        {
            op_t *p = &v->v[j]; aff sum;
            if (p->kind == K_NAT && p->gate == HYQ_RZ && p->seg == o->seg && aff_add(&o->a[0], &p->a[0], &sum)) {
                p->a[0] = sum; p->flags |= o->flags; o->dead = 1; changed = 1;
            }
        }
    }
    return changed;
}

/* runs of constant 1Q ops per wire (same segment); re-synthesise when it helps or when K_C1 must be materialised */
static int merge_runs(hyq_compiler *c, opv *v, int enable, int *changed) {
    int32_t w; size_t i, pool_base;
    size_t *run = c->run; int s;
    c->pool.n = 0;
    for (i = 0; i < v->n; ++i) { c->ins_head[i] = -1; c->ins_tail[i] = -1; }
    for (w = 0; w < c->nq; ++w) {
        size_t nr = 0;
        for (i = 0;; ++i) {
            int at_end = i >= v->n, barrier = 0, member = 0;
            if (!at_end) {
                op_t *o = &v->v[i];
                if (o->dead) continue;
                if (op_is2q(o)) barrier = (o->q0 == w || o->q1 == w);
                else if (o->q0 == w) {
                    /* runs always form per segment; with enable == 0 (opt_level 0) only runs holding a K_C1 (twirl
                       dressing / Clifford frame) are re-synthesised, so twirl Paulis are absorbed (r002 polemos P08) */
                    if (op_const1q(o)) {
                        if (nr > 0 && v->v[run[0]].seg != o->seg) barrier = 2;
                        member = 1;
                    } else barrier = 1;
                }
                if (!barrier && !member) continue;
            }
            if (at_end || barrier) {
                if (nr > 0) {
                    u2 U = u2_id(); op_t syn[8]; int ns, k, has_c1 = 0, nv_old = 0, nv_new = 0;
                    size_t r;
                    for (r = 0; r < nr; ++r) { U = u2_mul(nat_mat(&v->v[run[r]]), U); has_c1 |= v->v[run[r]].kind == K_C1; nv_old += nonvirtual(c, &v->v[run[r]]); }
                    ns = synth1q(c, U, w, syn);
                    if (ns < 0) return ns;
                    for (k = 0; k < ns; ++k) nv_new += nonvirtual(c, &syn[k]);
                    if (has_c1 || (enable && (nv_new < nv_old || (nv_new == nv_old && (size_t)ns < nr)))) {
                        size_t last = run[nr - 1];
                        int32_t seg = v->v[run[0]].seg; uint32_t fl = v->v[run[0]].flags & HYQ_OP_FLAG_FOLDED;
                        for (r = 0; r < nr; ++r) v->v[run[r]].dead = 1;
                        pool_base = c->pool.n;
                        for (k = 0; k < ns; ++k) {
                            syn[k].seg = seg; syn[k].flags = fl;
                            if ((s = opv_push(&c->pool, &syn[k])) < 0) return s;
                        }
                        /* chain pool entries after 'last' */
                        for (r = pool_base; r < c->pool.n; ++r) {
                            c->ins_next[r] = -1;
                            if (c->ins_tail[last] < 0) c->ins_head[last] = (int32_t)r; else c->ins_next[c->ins_tail[last]] = (int32_t)r;
                            c->ins_tail[last] = (int32_t)r;
                        }
                        *changed = 1;
                    }
                    nr = 0;
                }
                if (at_end) break;
                if (member) run[nr++] = i; /* barrier==2: new run starts with this op */
                continue;
            }
            run[nr++] = i;
        }
    }
    /* rebuild */
    if (c->pool.n > 0) {
        opv out; out.v = NULL; out.n = 0; out.cap = 0;
        for (i = 0; i < v->n; ++i) {
            int32_t p;
            if (!v->v[i].dead && (s = opv_push(&out, &v->v[i])) < 0) { free(out.v); return s; }
            for (p = c->ins_head[i]; p >= 0; p = c->ins_next[p]) if ((s = opv_push(&out, &c->pool.v[p])) < 0) { free(out.v); return s; }
        }
        free(v->v); *v = out;
    } else compact(v);
    return HYQ_OK;
}

static int ensure_scratch(hyq_compiler *c, size_t n) {
    size_t need = n + 64;
    if (c->scr_cap >= need) return HYQ_OK;
    free(c->run); free(c->ins_head); free(c->ins_tail); free(c->ins_next);
    c->scr_cap = 0;
    c->run = (size_t *)malloc(need * sizeof(size_t));
    c->ins_head = (int32_t *)malloc(need * sizeof(int32_t));
    c->ins_tail = (int32_t *)malloc(need * sizeof(int32_t));
    c->ins_next = (int32_t *)malloc(need * 8 * sizeof(int32_t));
    if (!c->run || !c->ins_head || !c->ins_tail || !c->ins_next) return HYQ_E_MEMORY;
    if (c->pool.cap < need * 8) {
        op_t *p = (op_t *)realloc(c->pool.v, need * 8 * sizeof(op_t));
        if (!p) return HYQ_E_MEMORY;
        c->pool.v = p; c->pool.cap = need * 8;
    }
    c->scr_cap = need;
    return HYQ_OK;
}

static int optimize(hyq_compiler *c, opv *v, int enable) {
    int it, s;
    for (it = 0; it < 16; ++it) {
        int changed = 0;
        if (enable) { changed |= cancel_2q(v); changed |= fuse_rz(v); compact(v); }
        if ((s = ensure_scratch(c, v->n)) < 0) return s;
        if ((s = merge_runs(c, v, enable, &changed)) < 0) return s;
        if (!enable || !changed) break;
    }
    return HYQ_OK;
}

/* ------------------------------------------------------------------ Pass 2: fold */
static int foldable(const hyq_compiler *c, const op_t *o) {
    if (op_is2q(o)) return 1;
    if (!c->o.fold_one_qubit) return 0;
    if (o->gate == HYQ_RZ && c->vrz) return 0;
    return 1;
}

static int emit_inverse(hyq_compiler *c, opv *v, const op_t *o, int32_t seg) {
    op_t r = *o; int s, k;
    r.seg = seg; r.flags = HYQ_OP_FLAG_FOLDED;
    switch (o->gate) {
        case HYQ_X: case HYQ_Y: case HYQ_Z: case HYQ_H: case HYQ_CX: case HYQ_CZ: case HYQ_ECR: case HYQ_SWAP:
            return opv_push(v, &r);
        case HYQ_RX: case HYQ_RY: case HYQ_RZ: case HYQ_RZZ:
            r.a[0] = aff_scale(o->a[0], -1.0); return opv_push(v, &r);
        case HYQ_PRX:
            r.a[0] = aff_scale(o->a[0], -1.0); return opv_push(v, &r);
        case HYQ_U3:
            r.a[0] = aff_scale(o->a[0], -1.0); r.a[1] = aff_scale(o->a[2], -1.0); r.a[2] = aff_scale(o->a[1], -1.0);
            return opv_push(v, &r);
        case HYQ_S: if (nat_has(c, HYQ_SDG)) { r.gate = HYQ_SDG; return opv_push(v, &r); } break; /* else synthesize */
        case HYQ_SDG: if (nat_has(c, HYQ_S)) { r.gate = HYQ_S; return opv_push(v, &r); } break;
        case HYQ_SX: {
            aff a[3];
            if (nat_has(c, HYQ_RZ) && c->vrz) { /* SX^dag ~ RZ(pi) SX RZ(pi): one non-virtual pulse */
                op_t z; a[0] = aff_c(HQ_PI);
                z = op_nat(HYQ_RZ, o->q0, -1, 1, a); z.seg = seg; z.flags = HYQ_OP_FLAG_FOLDED;
                if ((s = opv_push(v, &z)) < 0) return s;
                if ((s = opv_push(v, &r)) < 0) return s;
                return opv_push(v, &z);
            }
            if (nat_has(c, HYQ_U3)) { a[0] = aff_c(-HQ_PI / 2); a[1] = aff_c(-HQ_PI / 2); a[2] = aff_c(HQ_PI / 2);
                r = op_nat(HYQ_U3, o->q0, -1, 3, a); r.seg = seg; r.flags = HYQ_OP_FLAG_FOLDED; return opv_push(v, &r); }
            if (nat_has(c, HYQ_RX)) { a[0] = aff_c(-HQ_PI / 2); r = op_nat(HYQ_RX, o->q0, -1, 1, a); r.seg = seg; r.flags = HYQ_OP_FLAG_FOLDED; return opv_push(v, &r); }
            break;
        }
        default: break;
    }
    /* generic constant fallback */
    if (!op_is2q(o) && op_allconst(o)) {
        op_t syn[8]; int ns = synth1q(c, u2_dag(nat_mat(o)), o->q0, syn);
        if (ns < 0) return ns;
        for (k = 0; k < ns; ++k) { syn[k].seg = seg; syn[k].flags = HYQ_OP_FLAG_FOLDED; if ((s = opv_push(v, &syn[k])) < 0) return s; }
        return HYQ_OK;
    }
    return fail(c, HYQ_E_UNSUPPORTED, "cannot express the inverse of a native gate for folding");
}

/* physical pulses of an op: a virtual RZ costs no pulse */
static int phys_pulses(const hyq_compiler *c, const op_t *o) { return (o->gate == HYQ_RZ && c->vrz) ? 0 : 1; }

/* Unitary folding G (G^dag G)^k. If G^dag needs more physical pulses than G (e.g. SX^dag = RZ(pi) SX RZ(pi) with a
   non-virtual RZ), a pulse-count-preserving identity P P (P = native X or Y, self-inverse, one pulse) replaces
   G^dag G, so the physical op count and the per-pulse noise scale exactly with fold (r002 polemos P06). */
static int pass_fold(hyq_compiler *c, const opv *in, opv *out, int32_t fold, int32_t *segc) {
    size_t i, j; int32_t r; int s;
    for (i = 0; i < in->n; ++i) {
        const op_t *o = &in->v[i];
        if ((s = opv_push(out, o)) < 0) return s;
        if (fold > 1 && foldable(c, o)) {
            for (r = 0; r < (fold - 1) / 2; ++r) {
                op_t f = *o; opv inv; int np = 0;
                inv.v = NULL; inv.n = 0; inv.cap = 0;
                if ((s = emit_inverse(c, &inv, o, ++(*segc))) < 0) { free(inv.v); return s; }
                for (j = 0; j < inv.n; ++j) np += phys_pulses(c, &inv.v[j]);
                if (!op_is2q(o) && np > phys_pulses(c, o) && (nat_has(c, HYQ_X) || nat_has(c, HYQ_Y))) {
                    const int32_t pg = nat_has(c, HYQ_X) ? HYQ_X : HYQ_Y;
                    op_t pp = op_nat(pg, o->q0, -1, 0, NULL);
                    pp.flags = HYQ_OP_FLAG_FOLDED;
                    pp.seg = inv.n ? inv.v[0].seg : *segc;
                    free(inv.v);
                    if ((s = opv_push(out, &pp)) < 0) return s;
                    pp.seg = ++(*segc);
                    if ((s = opv_push(out, &pp)) < 0) return s;
                    continue;
                }
                for (j = 0; j < inv.n; ++j) if ((s = opv_push(out, &inv.v[j])) < 0) { free(inv.v); return s; }
                free(inv.v);
                f.seg = ++(*segc); f.flags = HYQ_OP_FLAG_FOLDED;
                if ((s = opv_push(out, &f)) < 0) return s;
            }
        }
    }
    return HYQ_OK;
}

/* ------------------------------------------------------------------ Pass 3: twirl */
static u2 pauli_m(int p) { return p == 1 ? m_x() : p == 2 ? m_y() : p == 3 ? m_z() : u2_id(); }

static int pass_twirl(hyq_compiler *c, const opv *in, opv *out) {
    size_t i; int s;
    for (i = 0; i < in->n; ++i) {
        op_t o = in->v[i];
        int t = o.gate == HYQ_SWAP ? TG_N : tg_of(o.gate);
        if (!c->o.pauli_twirl_2q || !op_is2q(&o) || t < 0) { if ((s = opv_push(out, &o)) < 0) return s; continue; }
        o.flags |= HYQ_OP_FLAG_TWIRL_2Q;
        if (c->k_twirl == 0) { if ((s = opv_push(out, &o)) < 0) return s; continue; }
        if (!c->pc_ok[t]) return fail(c, HYQ_E_NUMERIC, "internal: Pauli conjugation table incomplete");
        {
            uint64_t h = splitmix64(c->o.seed);
            int m, mo; op_t d;
            h = splitmix64(h ^ c->k_body); h = splitmix64(h ^ c->k_has_tail); h = splitmix64(h ^ c->k_tail);
            h = splitmix64(h ^ c->k_fold); h = splitmix64(h ^ c->k_twirl); h = splitmix64(h ^ (uint64_t)i);
            m = (int)(h >> 60); mo = c->pc_out[t][m];
            if ((m & 3) != 0) { d = op_c1(o.q0, pauli_m(m & 3)); d.seg = o.seg; d.flags = o.flags & HYQ_OP_FLAG_FOLDED; if ((s = opv_push(out, &d)) < 0) return s; }
            if ((m >> 2) != 0) { d = op_c1(o.q1, pauli_m(m >> 2)); d.seg = o.seg; d.flags = o.flags & HYQ_OP_FLAG_FOLDED; if ((s = opv_push(out, &d)) < 0) return s; }
            if ((s = opv_push(out, &o)) < 0) return s;
            if ((mo & 3) != 0) { d = op_c1(o.q0, pauli_m(mo & 3)); d.seg = o.seg; d.flags = o.flags & HYQ_OP_FLAG_FOLDED; if ((s = opv_push(out, &d)) < 0) return s; }
            if ((mo >> 2) != 0) { d = op_c1(o.q1, pauli_m(mo >> 2)); d.seg = o.seg; d.flags = o.flags & HYQ_OP_FLAG_FOLDED; if ((s = opv_push(out, &d)) < 0) return s; }
        }
    }
    return HYQ_OK;
}

/* ------------------------------------------------------------------ Pass 5/6: schedule + DD */
static double op_dur(const hyq_compiler *c, const op_t *o) {
    if (op_is2q(o)) {
        int32_t e = edge_of(c, o->q0, o->q1);
        if (e < 0) e = edge_of(c, o->q1, o->q0);
        return (e >= 0 && c->t2) ? c->t2[e] : 0.0;
    }
    if (o->gate == HYQ_RZ && c->vrz) return 0.0;
    return c->t1 ? c->t1[o->q0] : 0.0;
}

/* DD pulses use native gates only (r002 polemos P04): X = x, else sx;sx. Y = y, else rz(-pi/2); X; rz(pi/2)
   (needs a native virtual RZ). Returns the pulse duration, or -1 if the pulse cannot be built natively. */
static double dd_pulse_dur(const hyq_compiler *c, int32_t q, int y) {
    const double tp = c->t1 ? c->t1[q] : 0.0, xd = nat_has(c, HYQ_X) ? tp : 2.0 * tp;
    if (!nat_has(c, HYQ_X) && !nat_has(c, HYQ_SX)) return -1.0;
    if (!y) return xd;
    if (nat_has(c, HYQ_Y)) return tp;
    return (nat_has(c, HYQ_RZ) && c->vrz) ? xd : -1.0;
}
/* an idle window of d us on q gets DD only if it reaches dd_min_idle_us AND the whole sequence fits inside it */
static int dd_fits(const hyq_compiler *c, int32_t q, double d) {
    double px, py;
    if (c->o.dd_kind == HYQ_DD_NONE || !(d > 0.0) || d < c->o.dd_min_idle_us) return 0;
    px = dd_pulse_dur(c, q, 0);
    if (px < 0.0) return 0;
    if (c->o.dd_kind == HYQ_DD_CPMG) return d > 2.0 * px;
    py = dd_pulse_dur(c, q, 1);
    return py >= 0.0 && d > 2.0 * px + 2.0 * py;
}

static int pass_schedule_dd(hyq_compiler *c, opv *v) {
    size_t i, n = v->n; int32_t w; double T = 0.0; int s;
    double *avail = c->dist, *lastend;
    double *st = (double *)malloc((n + 1) * sizeof(double)), *en = (double *)malloc((n + 1) * sizeof(double));
    int *first = (int *)malloc((n + 1) * 2 * sizeof(int));
    lastend = (double *)malloc((size_t)c->nq * sizeof(double));
    if (!st || !en || !first || !lastend) { free(st); free(en); free(first); free(lastend); return HYQ_E_MEMORY; }
    /* ASAP for makespan */
    for (w = 0; w < c->nq; ++w) avail[w] = 0.0;
    for (i = 0; i < n; ++i) {
        op_t *o = &v->v[i]; double t0 = avail[o->q0];
        if (op_is2q(o) && avail[o->q1] > t0) t0 = avail[o->q1];
        avail[o->q0] = t0 + op_dur(c, o);
        if (op_is2q(o)) avail[o->q1] = avail[o->q0];
        if (avail[o->q0] > T) T = avail[o->q0];
    }
    /* ALAP */
    for (w = 0; w < c->nq; ++w) avail[w] = T;
    for (i = n; i-- > 0;) {
        op_t *o = &v->v[i]; double e = avail[o->q0];
        if (op_is2q(o) && avail[o->q1] < e) e = avail[o->q1];
        en[i] = e; st[i] = e - op_dur(c, o);
        avail[o->q0] = st[i];
        if (op_is2q(o)) avail[o->q1] = st[i];
    }
    for (w = 0; w < c->nq; ++w) lastend[w] = -1.0;
    for (i = 0; i < n; ++i) {
        op_t *o = &v->v[i]; int k;
        for (k = 0; k < (op_is2q(o) ? 2 : 1); ++k) {
            int32_t q = k ? o->q1 : o->q0;
            double idle = lastend[q] < 0 ? st[i] : st[i] - lastend[q];
            first[2 * i + k] = lastend[q] < 0;
            o->idle[k] = idle > 1e-15 ? idle : 0.0;
            lastend[q] = en[i];
        }
        if (!op_is2q(o)) { o->idle[1] = 0.0; first[2 * i + 1] = 1; }
    }
    /* DD: tag idle windows >= dd_min_idle_us (initial ground-state idles excluded) */
    s = HYQ_OK;
    if (c->o.dd_kind != HYQ_DD_NONE) {
        opv out; out.v = NULL; out.n = 0; out.cap = 0;
        for (i = 0; i < n && s >= 0; ++i) {
            op_t o = v->v[i]; int qk[2] = {0, 0}, k, nk = op_is2q(&o) ? 2 : 1;
            for (k = 0; k < nk; ++k) qk[k] = !first[2 * i + k] && dd_fits(c, k ? o.q1 : o.q0, o.idle[k]);
            if (nk == 2 && qk[0] != qk[1] && nat_has(c, HYQ_RZ) && c->vrz) {
                int kk = qk[0] ? 0 : 1; aff a0 = aff_c(0.0);
                op_t z = op_nat(HYQ_RZ, kk ? o.q1 : o.q0, -1, 1, &a0);
                z.seg = o.seg; z.flags = HYQ_OP_FLAG_DD_PULSE; z.idle[0] = o.idle[kk];
                o.idle[kk] = 0.0;
                if ((s = opv_push(&out, &z)) < 0) break;
            } else if (qk[0] || qk[1]) {
                o.flags |= HYQ_OP_FLAG_DD_PULSE;
            }
            s = opv_push(&out, &o);
        }
        if (s >= 0) { free(v->v); *v = out; } else free(out.v);
    }
    /* trailing idles (r002 polemos P03): every logical qubit is measured at the makespan T, so a layout qubit that
       finishes early (or is never touched) idles until T. hyq_native can only carry idles in idle_before, so a
       terminal RZ(0) carrier holds the window; like the 2Q-split DD carrier above, this requires a native virtual
       RZ (zero duration, zero error). Ground-state (never touched) qubits are not DD-tagged. */
    if (s >= 0 && nat_has(c, HYQ_RZ) && c->vrz && T > 0.0) {
        int32_t k, seg = n ? v->v[n - 1].seg : 0;
        for (k = 0; k < c->nlog && s >= 0; ++k) {
            const int32_t q = c->l2p[k];
            const double trail = lastend[q] < 0.0 ? T : T - lastend[q];
            if (trail > 1e-12) {
                aff a0 = aff_c(0.0);
                op_t z = op_nat(HYQ_RZ, q, -1, 1, &a0);
                z.seg = seg; z.idle[0] = trail; z.idle[1] = 0.0;
                if (lastend[q] >= 0.0 && dd_fits(c, q, trail)) z.flags |= HYQ_OP_FLAG_DD_PULSE;
                s = opv_push(v, &z);
            }
        }
    }
    free(st); free(en); free(first); free(lastend);
    return s;
}

/* ------------------------------------------------------------------ output */
/* realloc *p to hold need elements; capacity bookkeeping is done by the caller */
static int growv(void **p, size_t need, size_t elem) {
    void *q = realloc(*p, (need ? need : 1) * elem);
    if (!q) return HYQ_E_MEMORY;
    *p = q;
    return HYQ_OK;
}

static int emit_native(hyq_compiler *c, const opv *v) {
    size_t i, nang = 0, nterm = 0;
    int k, s = HYQ_OK;
    for (i = 0; i < v->n; ++i) { nang += (size_t)v->v[i].na; for (k = 0; k < v->v[i].na; ++k) nterm += (size_t)v->v[i].a[k].n; }
    if (v->n + 1 > c->cap_ops) {
        size_t need = v->n + 1;
        if (s == HYQ_OK) s = growv((void **)&c->o_gate, need, sizeof(int32_t));
        if (s == HYQ_OK) s = growv((void **)&c->o_q0, need, sizeof(int32_t));
        if (s == HYQ_OK) s = growv((void **)&c->o_q1, need, sizeof(int32_t));
        if (s == HYQ_OK) s = growv((void **)&c->o_ab, need, sizeof(int32_t));
        if (s == HYQ_OK) s = growv((void **)&c->o_flags, need, sizeof(uint32_t));
        if (s == HYQ_OK) s = growv((void **)&c->o_idle, 2 * need, sizeof(double));
        if (s != HYQ_OK) return fail(c, s, "out of memory (native ops)");
        c->cap_ops = need;
    }
    if (nang + 1 > c->cap_ang) {
        size_t need = nang + 1;
        if (s == HYQ_OK) s = growv((void **)&c->o_off, need, sizeof(double));
        if (s == HYQ_OK) s = growv((void **)&c->o_ptr, need + 1, sizeof(int32_t));
        if (s != HYQ_OK) return fail(c, s, "out of memory (angles)");
        c->cap_ang = need;
    }
    if (nterm + 1 > c->cap_terms) {
        size_t need = nterm + 1;
        if (s == HYQ_OK) s = growv((void **)&c->o_idx, need, sizeof(int32_t));
        if (s == HYQ_OK) s = growv((void **)&c->o_coef, need, sizeof(double));
        if (s != HYQ_OK) return fail(c, s, "out of memory (affine terms)");
        c->cap_terms = need;
    }
    nang = 0; nterm = 0; c->o_ptr[0] = 0;
    for (i = 0; i < v->n; ++i) {
        const op_t *o = &v->v[i];
        if (o->kind != K_NAT) return fail(c, HYQ_E_NUMERIC, "internal: non-native op reached output");
        c->o_gate[i] = o->gate; c->o_q0[i] = o->q0; c->o_q1[i] = op_is2q(o) ? o->q1 : -1;
        c->o_flags[i] = o->flags; c->o_idle[2 * i] = o->idle[0]; c->o_idle[2 * i + 1] = o->idle[1];
        c->o_ab[i] = o->na > 0 ? (int32_t)nang : -1;
        for (k = 0; k < o->na; ++k) {
            int t;
            c->o_off[nang] = o->a[k].off;
            for (t = 0; t < o->a[k].n; ++t) { c->o_idx[nterm] = o->a[k].idx[t]; c->o_coef[nterm] = o->a[k].coef[t]; ++nterm; }
            ++nang; c->o_ptr[nang] = (int32_t)nterm;
        }
    }
    for (k = 0; k < c->nlog; ++k) c->o_layout[k] = c->l2p[k];
    c->nat.nphysical = c->nq; c->nat.nlogical = c->nlog; c->nat.nparams = c->nparams; c->nat.nangles = (int32_t)nang;
    c->nat.nops = v->n; c->nat.gate = c->o_gate; c->nat.q0 = c->o_q0; c->nat.q1 = c->o_q1; c->nat.ang_base = c->o_ab;
    c->nat.op_flags = c->o_flags; c->nat.idle_before = c->o_idle; c->nat.ptr = c->o_ptr; c->nat.idx = c->o_idx;
    c->nat.coef = c->o_coef; c->nat.off = c->o_off; c->nat.layout = c->o_layout;
    return HYQ_OK;
}

/* ------------------------------------------------------------------ validation */
static int check_circuit(hyq_compiler *c, const hyq_circuit *cir, int is_tail) {
    size_t i;
    if (cir->nqubits < 1 || cir->nqubits > c->nq || (cir->nops > 0 && !cir->ops) || cir->nparams < 0)
        return fail(c, HYQ_E_ARG, is_tail ? "invalid tail circuit" : "invalid body circuit (nqubits must be 1..hw->nqubits)");
    for (i = 0; i < cir->nops; ++i) {
        const hyq_op *o = &cir->ops[i]; int k, na;
        if (o->gate < HYQ_H || o->gate > HYQ_PAULI_ROT) return fail(c, HYQ_E_ARG, "unknown gate id");
        if (o->gate == HYQ_PAULI_ROT) {
            uint64_t m = o->x | o->z;
            if (cir->nqubits < 64 && (m >> cir->nqubits) != 0) return fail(c, HYQ_E_ARG, "PAULI_ROT (x|z) bit >= nqubits");
        } else {
            if (o->q[0] < 0 || o->q[0] >= cir->nqubits) return fail(c, HYQ_E_ARG, "qubit index out of range");
            if (is2q(o->gate) && (o->q[1] < 0 || o->q[1] >= cir->nqubits || o->q[1] == o->q[0]))
                return fail(c, HYQ_E_ARG, "2Q qubit index out of range or repeated");
        }
        na = gate_nang(o->gate);
        for (k = 0; k < na; ++k) {
            const hyq_angle *a = &o->a[k];
            if (a->param >= cir->nparams) return fail(c, HYQ_E_ARG, "angle param >= nparams");
            if (!isfinite(a->shift) || (a->param >= 0 && !isfinite(a->scale))) return fail(c, HYQ_E_ARG, "non-finite angle");
        }
    }
    return HYQ_OK;
}

/* ------------------------------------------------------------------ Pass 1 cache */
static uint64_t fnv(uint64_t h, uint64_t v) { int k; for (k = 0; k < 8; ++k) { h ^= (v >> (8 * k)) & 0xffu; h *= 0x100000001b3ULL; } return h; }
static uint64_t dbits(double d) { uint64_t u; memcpy(&u, &d, sizeof(u)); return u; }
static uint64_t circ_hash(uint64_t h, const hyq_circuit *cir) {
    size_t i; int k;
    h = fnv(h, (uint64_t)(uint32_t)cir->nqubits); h = fnv(h, (uint64_t)(uint32_t)cir->nparams); h = fnv(h, (uint64_t)cir->nops);
    for (i = 0; i < cir->nops; ++i) {
        const hyq_op *o = &cir->ops[i];
        /* hash only the fields the gate actually uses: callers need not initialise the rest (r002 polemos P12) */
        h = fnv(h, (uint64_t)(uint32_t)o->gate);
        if (o->gate == HYQ_PAULI_ROT) { h = fnv(h, o->x); h = fnv(h, o->z); }
        else { h = fnv(h, (uint64_t)(uint32_t)o->q[0]); if (is2q(o->gate)) h = fnv(h, (uint64_t)(uint32_t)o->q[1]); }
        for (k = 0; k < gate_nang(o->gate); ++k) {
            h = fnv(h, (uint64_t)(uint32_t)(o->a[k].param < 0 ? -1 : o->a[k].param));
            if (o->a[k].param >= 0) h = fnv(h, dbits(o->a[k].scale));
            h = fnv(h, dbits(o->a[k].shift));
        }
    }
    return h;
}
static int opv_copy(opv *dst, const opv *src) {
    if (dst->cap < src->n) {
        op_t *p = (op_t *)realloc(dst->v, (src->n ? src->n : 1) * sizeof(op_t));
        if (!p) return HYQ_E_MEMORY;
        dst->v = p; dst->cap = src->n ? src->n : 1;
    }
    if (src->n) memcpy(dst->v, src->v, src->n * sizeof(op_t));
    dst->n = src->n;
    return HYQ_OK;
}

/* ------------------------------------------------------------------ public API */
void hyq_compile_options_init(hyq_compile_options *opts) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    opts->struct_size = sizeof(*opts);
    opts->backend_kind = HYQ_COMPILER_QISKIT_C;
    opts->opt_level = 1;
    opts->noise_aware = 1;
    opts->fold_one_qubit = 1;
    opts->pauli_twirl_2q = 0;
    opts->dd_kind = HYQ_DD_NONE;
    opts->dd_min_idle_us = 0.0;
    opts->seed = 0;
}

/* device.h calibration contract, validated whether or not Pass 1 consumes the field (r002 polemos P01):
   T1 > 0, 0 < T2 <= 2 T1, 0 < T2star <= 2 T1 (optional), ro_u/ro_d in [0, 1] with ro_u + ro_d < 1,
   freq_ghz > 0 (optional), temperature_k finite; each array is optional only where device.h says so */
static int bad_cal(const hyq_hardware *hw) {
    int32_t q;
    if (!isfinite(hw->temperature_k)) return 1;
    for (q = 0; q < hw->nqubits; ++q) {
        const double T1 = hw->T1 ? hw->T1[q] : 1.0;
        if (hw->T1 && !(isfinite(T1) && T1 > 0.0)) return 1;
        if (hw->T2 && !(isfinite(hw->T2[q]) && hw->T2[q] > 0.0 && (!hw->T1 || hw->T2[q] <= 2.0 * T1))) return 1;
        if (hw->T2star && !(isfinite(hw->T2star[q]) && hw->T2star[q] > 0.0 && (!hw->T1 || hw->T2star[q] <= 2.0 * T1))) return 1;
        if (hw->ro_u && !(hw->ro_u[q] >= 0.0 && hw->ro_u[q] <= 1.0)) return 1;
        if (hw->ro_d && !(hw->ro_d[q] >= 0.0 && hw->ro_d[q] <= 1.0)) return 1;
        if (hw->ro_u && hw->ro_d && !(hw->ro_u[q] + hw->ro_d[q] < 1.0)) return 1;
        if (hw->freq_ghz && !(isfinite(hw->freq_ghz[q]) && hw->freq_ghz[q] > 0.0)) return 1;
    }
    return 0;
}

static int bad_dur(const double *a, int32_t n) {
    int32_t i;
    if (!a) return 0;
    for (i = 0; i < n; ++i) if (!isfinite(a[i]) || a[i] < 0.0) return 1;
    return 0;
}
static int bad_err(const double *a, int32_t n) {
    int32_t i;
    if (!a) return 0;
    for (i = 0; i < n; ++i) if (!isfinite(a[i]) || a[i] < 0.0 || a[i] >= 1.0) return 1;
    return 0;
}
static double *dupd(const double *a, int32_t n) {
    double *p;
    if (!a) return NULL;
    p = (double *)malloc((size_t)(n > 0 ? n : 1) * sizeof(double));
    if (p) memcpy(p, a, (size_t)n * sizeof(double));
    return p;
}

hyq_compiler *hyq_compiler_new(const hyq_hardware *hw, const hyq_compile_options *opts) {
    hyq_compiler *c; int32_t i, n;
    if (!hw || !opts || opts->struct_size != sizeof(hyq_compile_options)) return NULL;
    if (opts->backend_kind != HYQ_COMPILER_QISKIT_C) return NULL; /* TKET co-route deferred */
    if (hw->nqubits < 1 || hw->nqubits > 4096 || hw->npairs < 0 || (hw->npairs > 0 && !hw->pairs)) return NULL;
    /* a directed edge list has at most n(n-1) entries; checked before pairs[] is read (r002 polemos P01) */
    if ((int64_t)hw->npairs > (int64_t)hw->nqubits * (int64_t)(hw->nqubits - 1)) return NULL;
    if (hw->native_mask == 0u || (hw->native_mask >> HYQ_PAULI_ROT) != 0u) return NULL;
    if (bad_cal(hw)) return NULL;
    if (opts->opt_level < 0 || opts->opt_level > 3) return NULL;
    if (opts->dd_kind < HYQ_DD_NONE || opts->dd_kind > HYQ_DD_XY4) return NULL;
    if (!isfinite(opts->dd_min_idle_us) || opts->dd_min_idle_us < 0.0) return NULL;
    n = hw->nqubits;
    if (bad_dur(hw->t1, n) || bad_dur(hw->t2, hw->npairs) || bad_err(hw->eps1, n) || bad_err(hw->eps2, hw->npairs)) return NULL;
    for (i = 0; i < hw->npairs; ++i) {
        int32_t a = hw->pairs[2 * i], b = hw->pairs[2 * i + 1];
        if (a < 0 || b < 0 || a >= n || b >= n || a == b) return NULL;
    }
    c = (hyq_compiler *)calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->o = *opts; c->nq = n; c->npairs = hw->npairs; c->mask = hw->native_mask; c->vrz = hw->virtual_rz ? 1 : 0;
    c->pairs = (int32_t *)malloc((2 * (size_t)hw->npairs + 1) * sizeof(int32_t));
    c->edge = (int32_t *)malloc((size_t)n * (size_t)n * sizeof(int32_t));
    c->l2p = (int32_t *)malloc((size_t)n * sizeof(int32_t));
    c->p2l = (int32_t *)malloc((size_t)n * sizeof(int32_t));
    c->prev = (int32_t *)malloc((size_t)n * sizeof(int32_t));
    c->path = (int32_t *)malloc((size_t)n * sizeof(int32_t));
    c->dist = (double *)malloc((size_t)n * sizeof(double));
    c->vis = (int *)malloc((size_t)n * sizeof(int));
    c->o_layout = (int32_t *)malloc((size_t)n * sizeof(int32_t));
    c->eps2 = dupd(hw->eps2, hw->npairs); c->t1 = dupd(hw->t1, n); c->t2 = dupd(hw->t2, hw->npairs);
    if (!c->pairs || !c->edge || !c->l2p || !c->p2l || !c->prev || !c->path || !c->dist || !c->vis || !c->o_layout ||
        (hw->eps2 && !c->eps2) || (hw->t1 && !c->t1) || (hw->t2 && !c->t2)) { hyq_compiler_destroy(c); return NULL; }
    if (hw->npairs > 0) memcpy(c->pairs, hw->pairs, (size_t)(2 * hw->npairs) * sizeof(int32_t));
    for (i = 0; i < n * n; ++i) c->edge[i] = -1;
    for (i = 0; i < hw->npairs; ++i) if (c->edge[c->pairs[2 * i] * n + c->pairs[2 * i + 1]] < 0) c->edge[c->pairs[2 * i] * n + c->pairs[2 * i + 1]] = i;
    c->ent = nat_has(c, HYQ_CX) ? HYQ_CX : nat_has(c, HYQ_CZ) ? HYQ_CZ : nat_has(c, HYQ_ECR) ? HYQ_ECR : -1;
    build_cliffords(c);
    build_pauli_tables(c);
    snprintf(c->err, sizeof(c->err), "ok");
    return c;
}

int hyq_compiler_run(void *compiler_self, const hyq_circuit *body, const hyq_circuit *tail,
                     int32_t fold, uint64_t twirl_instance, const hyq_native **out) {
    hyq_compiler *c = (hyq_compiler *)compiler_self;
    opv L, P, F, T; int s; int32_t segc = 0;
    if (!c) return HYQ_E_ARG;
    if (!body || !out) return fail(c, HYQ_E_ARG, "null body or out");
    if (fold < 1 || (fold & 1) == 0) return fail(c, HYQ_E_ARG, "fold must be odd and >= 1");
    if ((s = check_circuit(c, body, 0)) < 0) return s;
    if (tail) {
        if (tail->nparams != 0 || tail->nqubits != body->nqubits) return fail(c, HYQ_E_ARG, "tail must be parameter-free with body->nqubits");
        if ((s = check_circuit(c, tail, 1)) < 0) return s;
    }
    c->nlog = body->nqubits; c->nparams = body->nparams;
    c->k_body = body->id; c->k_has_tail = tail ? 1ULL : 0ULL; c->k_tail = tail ? tail->id : 0ULL;
    c->k_fold = (uint64_t)fold; c->k_twirl = twirl_instance;
    memset(&L, 0, sizeof(L)); memset(&P, 0, sizeof(P)); memset(&F, 0, sizeof(F)); memset(&T, 0, sizeof(T));
    /* Pass 1: optimize & route (independent of fold / twirl_instance => layout invariant; cached) */
    {
        uint64_t h = circ_hash(0xcbf29ce484222325ULL, body); int k; size_t j; long hit = -1;
        if (tail) h = circ_hash(fnv(h, 0x7a11ULL), tail);
        for (j = 0; j < c->p1n; ++j)
            if (c->p1[j].valid && c->p1[j].body_id == c->k_body && c->p1[j].has_tail == c->k_has_tail &&
                c->p1[j].tail_id == c->k_tail && c->p1[j].hash == h) { hit = (long)j; break; }
        if (hit >= 0) {
            s = opv_copy(&P, &c->p1[hit].P);
            for (k = 0; k < c->nlog; ++k) c->l2p[k] = c->p1[hit].l2p[k];
        } else {
            p1entry *e;
            s = lower_logical(c, body, &L);
            if (s >= 0 && tail) s = lower_logical(c, tail, &L);
#ifdef HYQ_HAVE_QISKIT_C
            if (s >= 0) s = c->nparams <= 64 ? qk_pass1(c, &L, &P) : route_and_lower(c, &L, &P); /* parser holds 64 symbols */
#else
            if (s >= 0) s = route_and_lower(c, &L, &P);
#endif
            if (s >= 0) s = optimize(c, &P, c->o.opt_level >= 1);
            e = NULL;
            if (s >= 0 && c->p1n == c->p1cap && c->p1cap < P1_CACHE_MAX) {
                const size_t nc = c->p1cap ? 2 * c->p1cap : 8;
                p1entry *g = (p1entry *)realloc(c->p1, nc * sizeof(p1entry));
                if (!g) s = HYQ_E_MEMORY;
                else { memset(g + c->p1cap, 0, (nc - c->p1cap) * sizeof(p1entry)); c->p1 = g; c->p1cap = nc; }
            }
            if (s >= 0) {
                if (c->p1n < c->p1cap) e = &c->p1[c->p1n++];
                else { e = &c->p1[c->p1_next]; c->p1_next = (c->p1_next + 1) % c->p1cap; }
                e->valid = 0;
                if (!e->l2p) e->l2p = (int32_t *)malloc((size_t)c->nq * sizeof(int32_t));
                if (!e->l2p) s = HYQ_E_MEMORY;
                if (s >= 0) s = opv_copy(&e->P, &P);
                if (s >= 0) {
                    for (k = 0; k < c->nlog; ++k) e->l2p[k] = c->l2p[k];
                    e->body_id = c->k_body; e->has_tail = c->k_has_tail; e->tail_id = c->k_tail; e->hash = h; e->valid = 1;
                }
            }
        }
    }
    /* Pass 2: fold. The folded program has ~fold * |P| ops and one segment per copy: cap it before allocating
       (fold = INT32_MAX used to OOM / overflow segc; r002 polemos P12) */
    if (s >= 0 && (double)fold * (double)(P.n ? P.n : 1) > (double)HQ_MAX_FOLDED_OPS)
        s = fail(c, HYQ_E_ARG, "fold * pass-1 op count exceeds the folded-program cap (2^24 ops)");
    if (s >= 0) s = pass_fold(c, &P, &F, fold, &segc);
    /* Pass 3: twirl */
    if (s >= 0) s = pass_twirl(c, &F, &T);
    /* Pass 4: merge 1Q only (segment-local; also materialises twirl dressings) */
    if (s >= 0) s = ensure_scratch(c, T.n);
    if (s >= 0) { int ch = 0; if (c->o.opt_level >= 1) { fuse_rz(&T); compact(&T); } s = merge_runs(c, &T, c->o.opt_level >= 1, &ch);
        if (s >= 0 && ch && c->o.opt_level >= 1 && fuse_rz(&T)) compact(&T); } /* re-synthesis can leave RZ next to RZ */
    /* Pass 5 + 6: ALAP schedule, DD */
    if (s >= 0) s = pass_schedule_dd(c, &T);
    if (s >= 0) s = emit_native(c, &T);
    free(L.v); free(P.v); free(F.v); free(T.v);
    if (s < 0) return s;
    *out = &c->nat;
    return HYQ_OK;
}

/* ------------------------------------------------------------------ QASM3 export */
typedef struct { char *p; size_t n, cap; int oom; } sbuf;
static void sb_put(sbuf *b, const char *fmt, ...) {
    va_list ap; int k;
    if (b->oom) return;
    for (;;) {
        size_t room = b->cap - b->n;
        va_start(ap, fmt);
        k = vsnprintf(b->p ? b->p + b->n : NULL, b->p ? room : 0, fmt, ap);
        va_end(ap);
        if (k < 0) { b->oom = 1; return; }
        if (b->p && (size_t)k < room) { b->n += (size_t)k; return; }
        {
            size_t nc = (b->cap ? 2 * b->cap : 1024); char *q;
            while (nc < b->n + (size_t)k + 1) nc *= 2;
            q = (char *)realloc(b->p, nc);
            if (!q) { b->oom = 1; return; }
            b->p = q; b->cap = nc;
        }
    }
}

static const char *qasm_name(int32_t g) {
    switch (g) {
        case HYQ_H: return "h"; case HYQ_X: return "x"; case HYQ_Y: return "y"; case HYQ_Z: return "z";
        case HYQ_S: return "s"; case HYQ_SDG: return "sdg"; case HYQ_SX: return "sx"; case HYQ_RX: return "rx";
        case HYQ_RY: return "ry"; case HYQ_RZ: return "rz"; case HYQ_PRX: return "prx"; case HYQ_U3: return "u3";
        case HYQ_CX: return "cx"; case HYQ_CZ: return "cz"; case HYQ_ECR: return "ecr"; case HYQ_SWAP: return "swap";
        case HYQ_RZZ: return "rzz"; default: return NULL;
    }
}

static void qasm_pulse(const hyq_compiler *c, sbuf *b, int32_t q, int y) {
    if (y && nat_has(c, HYQ_Y)) { sb_put(b, "y q[%d];\n", (int)q); return; }
    if (y) sb_put(b, "rz(%.17g) q[%d];\n", -0.5 * HQ_PI, (int)q);
    if (nat_has(c, HYQ_X)) sb_put(b, "x q[%d];\n", (int)q);
    else sb_put(b, "sx q[%d];\nsx q[%d];\n", (int)q, (int)q);
    if (y) sb_put(b, "rz(%.17g) q[%d];\n", 0.5 * HQ_PI, (int)q);
}
/* dd != 0 only when dd_fits() held: the sequence (built from native pulses) fits strictly inside the window */
static void qasm_idle(const hyq_compiler *c, sbuf *b, int32_t q, double d, int dd) {
    if (d <= 0.0) return;
    if (dd && c->o.dd_kind == HYQ_DD_CPMG) {
        const double f = d - 2.0 * dd_pulse_dur(c, q, 0);
        sb_put(b, "delay[%.17gus] q[%d];\n", f / 4, (int)q); qasm_pulse(c, b, q, 0);
        sb_put(b, "delay[%.17gus] q[%d];\n", f / 2, (int)q); qasm_pulse(c, b, q, 0);
        sb_put(b, "delay[%.17gus] q[%d];\n", f / 4, (int)q);
    } else if (dd && c->o.dd_kind == HYQ_DD_XY4) {
        const double f = d - 2.0 * dd_pulse_dur(c, q, 0) - 2.0 * dd_pulse_dur(c, q, 1);
        sb_put(b, "delay[%.17gus] q[%d];\n", f / 8, (int)q); qasm_pulse(c, b, q, 0);
        sb_put(b, "delay[%.17gus] q[%d];\n", f / 4, (int)q); qasm_pulse(c, b, q, 1);
        sb_put(b, "delay[%.17gus] q[%d];\n", f / 4, (int)q); qasm_pulse(c, b, q, 0);
        sb_put(b, "delay[%.17gus] q[%d];\n", f / 4, (int)q); qasm_pulse(c, b, q, 1);
        sb_put(b, "delay[%.17gus] q[%d];\n", f / 8, (int)q);
    } else {
        sb_put(b, "delay[%.17gus] q[%d];\n", d, (int)q);
    }
}

int hyq_compiler_export_qasm3(const hyq_compiler *comp, const hyq_native *nat,
                              const double *theta, char *buf, size_t buf_cap, size_t *written) {
    hyq_compiler *c = (hyq_compiler *)comp; /* error text only */
    sbuf b; size_t i; int32_t k; int has_ecr = 0, has_rzz = 0, has_prx = 0, *seen;
    if (!comp || !nat || !written) return HYQ_E_ARG;
    if (nat->nparams > 0 && !theta) return fail(c, HYQ_E_ARG, "theta required");
    for (k = 0; k < nat->nparams; ++k) if (!isfinite(theta[k])) return fail(c, HYQ_E_ARG, "non-finite theta");
    /* every bound angle must be finite before anything is emitted (inf - inf, 1e308 + 1e308; r002 polemos P02) */
    for (k = 0; k < nat->nangles; ++k) {
        int32_t t; double v = nat->off[k];
        for (t = nat->ptr[k]; t < nat->ptr[k + 1]; ++t) v += nat->coef[t] * theta[nat->idx[t]];
        if (!isfinite(v)) return fail(c, HYQ_E_ARG, "bound angle is not finite");
    }
    if (!buf && buf_cap != 0) return fail(c, HYQ_E_ARG, "buf == NULL requires buf_cap == 0 (sizing query)");
    for (i = 0; i < nat->nops; ++i) {
        has_ecr |= nat->gate[i] == HYQ_ECR; has_rzz |= nat->gate[i] == HYQ_RZZ; has_prx |= nat->gate[i] == HYQ_PRX;
        if (!qasm_name(nat->gate[i])) return fail(c, HYQ_E_ARG, "gate cannot be exported");
    }
    seen = (int *)calloc((size_t)(nat->nphysical > 0 ? nat->nphysical : 1), sizeof(int));
    if (!seen) return HYQ_E_MEMORY;
    memset(&b, 0, sizeof(b));
    sb_put(&b, "OPENQASM 3.0;\ninclude \"stdgates.inc\";\n");
    if (has_ecr) sb_put(&b, "gate rzx(theta) a, b { h b; cx a, b; rz(theta) b; cx a, b; h b; }\n"
                            "gate ecr a, b { rzx(pi/4) a, b; x a; rzx(-pi/4) a, b; }\n");
    if (has_rzz) sb_put(&b, "gate rzz(theta) a, b { cx a, b; rz(theta) b; cx a, b; }\n");
    if (has_prx) sb_put(&b, "gate prx(theta, phi) a { rz(phi) a; rx(theta) a; rz(-phi) a; }\n");
    sb_put(&b, "qubit[%d] q;\nbit[%d] c;\n", (int)nat->nphysical, (int)nat->nlogical);
    for (i = 0; i < nat->nops; ++i) {
        int32_t g = nat->gate[i], nq = is2q(g) ? 2 : 1, j, na = gate_nang(g);
        int dd = (nat->op_flags[i] & HYQ_OP_FLAG_DD_PULSE) != 0;
        for (j = 0; j < nq; ++j) {
            int32_t q = j ? nat->q1[i] : nat->q0[i];
            double d = nat->idle_before ? nat->idle_before[2 * i + j] : 0.0;
            qasm_idle(c, &b, q, d, dd && seen[q] && dd_fits(c, q, d));
            seen[q] = 1;
        }
        sb_put(&b, "%s", qasm_name(g));
        if (na > 0) {
            sb_put(&b, "(");
            for (j = 0; j < na; ++j) {
                int32_t ai = nat->ang_base[i] + j, t; double v = nat->off[ai];
                for (t = nat->ptr[ai]; t < nat->ptr[ai + 1]; ++t) v += nat->coef[t] * theta[nat->idx[t]];
                sb_put(&b, "%s%.17g", j ? ", " : "", v);
            }
            sb_put(&b, ")");
        }
        if (nq == 2) sb_put(&b, " q[%d], q[%d];\n", (int)nat->q0[i], (int)nat->q1[i]);
        else sb_put(&b, " q[%d];\n", (int)nat->q0[i]);
    }
    for (k = 0; k < nat->nlogical; ++k) sb_put(&b, "c[%d] = measure q[%d];\n", (int)k, (int)nat->layout[k]);
    free(seen);
    if (b.oom) { free(b.p); return fail(c, HYQ_E_MEMORY, "out of memory building QASM3"); }
    *written = b.n;
    if (!buf) { free(b.p); return HYQ_OK; }
    if (buf_cap <= b.n) { free(b.p); return fail(c, HYQ_E_MEMORY, "buf_cap too small (need written + 1)"); }
    memcpy(buf, b.p, b.n + 1);
    free(b.p);
    return HYQ_OK;
}

const char *hyq_compiler_error(const hyq_compiler *comp) { return comp ? comp->err : "null compiler"; }

void hyq_compiler_destroy(hyq_compiler *c) {
    if (!c) return;
    free(c->pairs); free(c->eps2); free(c->t1); free(c->t2); free(c->edge);
    free(c->l2p); free(c->p2l); free(c->prev); free(c->path); free(c->dist); free(c->vis);
    free(c->run); free(c->ins_head); free(c->ins_tail); free(c->ins_next); free(c->pool.v);
    { size_t k; for (k = 0; k < c->p1n; ++k) { free(c->p1[k].P.v); free(c->p1[k].l2p); } free(c->p1); }
    free(c->o_gate); free(c->o_q0); free(c->o_q1); free(c->o_ab); free(c->o_ptr); free(c->o_idx); free(c->o_layout);
    free(c->o_flags); free(c->o_idle); free(c->o_coef); free(c->o_off);
    free(c);
}
