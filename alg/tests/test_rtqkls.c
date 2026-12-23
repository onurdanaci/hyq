/* alg/tests/test_rtqkls.c - r007 kill gate for hyq_rtqkls (Real-Time Quantum Krylov Linear Solver).

   Truth is computed independently of the solver's post-processing:
   - the Krylov states psi_k = U_1^k |b> are rebuilt from the same palindromic Trotter product (even slices in the
     solver's documented ascending (x, z) order, odd slices reversed) through the backend's HYQ_EXACT_STATE oracle;
   - the solution x = sum_k c_k psi_k from the report is applied to a dense 2^n x 2^n A built from the Pauli list,
     giving the TRUE relative residual || A x - b ||_2 (|b| = 1);
   - the exact classical Krylov optimum min_c || A Psi c - b || is computed by double complex Gram-Schmidt;
   - the equal-K random control is the same optimum over span{b, K - 1 random complex vectors} (it holds b, like
     the Krylov space does). */
#include "hyq/alg.h"
#include "hyq/core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_checks = 0;
static int g_fail = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t g_rng = 0x5EED0007ULL;
static uint64_t rnd(void) { uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static double nrand(void) { double u = urand(), v = urand(); if (u < 1e-300) u = 1e-300; return sqrt(-2.0 * log(u)) * cos(6.283185307179586 * v); }
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

#define NQ 4
#define DIM 16
#define KMAX 16

static hyq_op mk(int32_t g, int32_t q0, int32_t q1, double shift) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) o.a[a].param = -1;
    o.a[0].shift = shift;
    return o;
}
static hyq_op mkrot(uint64_t x, uint64_t z, double shift) { hyq_op o = mk(HYQ_PAULI_ROT, 0, -1, shift); o.x = x; o.z = z; return o; }

/* ------------------------------------------------------------------ dense complex helpers */
typedef struct { double re, im; } cpx;
/* y = A x for A = sum c P(x,z):  P|b> = i^nY (-1)^popc(z&b) |b^x> */
static void apply_A(const hyq_pauli *t, size_t nt, const cpx *x, cpx *y) {
    size_t b, i;
    for (b = 0; b < DIM; ++b) y[b].re = y[b].im = 0.0;
    for (i = 0; i < nt; ++i) for (b = 0; b < DIM; ++b) {
        const int ny = popc(t[i].x & t[i].z) & 3, sg = popc(t[i].z & b) & 1; const uint64_t a = b ^ t[i].x;
        const double c = sg ? -t[i].coeff : t[i].coeff; double pr = 0, pi = 0;
        switch (ny) { case 0: pr = c; break; case 1: pi = c; break; case 2: pr = -c; break; default: pi = -c; }
        y[a].re += pr * x[b].re - pi * x[b].im; y[a].im += pr * x[b].im + pi * x[b].re;
    }
}
static double nrm(const cpx *v, size_t n) { double s = 0; size_t i; for (i = 0; i < n; ++i) s += v[i].re * v[i].re + v[i].im * v[i].im; return sqrt(s); }
/* min_c || [cols] c - b || via double modified Gram-Schmidt on cols (n vectors of DIM); drops columns whose
   remaining norm is below drop * original norm */
static double ls_resid(cpx cols[][DIM], size_t ncol, const cpx *b, double drop) {
    static cpx Q[KMAX + 1][DIM]; size_t r = 0, c, l, i, pass; cpx res[DIM];
    for (c = 0; c < ncol; ++c) {
        cpx v[DIM]; const double n0 = nrm(cols[c], DIM); double nv;
        memcpy(v, cols[c], sizeof(v));
        for (pass = 0; pass < 2; ++pass) for (l = 0; l < r; ++l) {
            double pr = 0, pi = 0;
            for (i = 0; i < DIM; ++i) { pr += Q[l][i].re * v[i].re + Q[l][i].im * v[i].im; pi += Q[l][i].re * v[i].im - Q[l][i].im * v[i].re; }
            for (i = 0; i < DIM; ++i) { v[i].re -= pr * Q[l][i].re - pi * Q[l][i].im; v[i].im -= pr * Q[l][i].im + pi * Q[l][i].re; }
        }
        nv = nrm(v, DIM);
        if (!(nv > drop * n0)) continue;
        for (i = 0; i < DIM; ++i) { Q[r][i].re = v[i].re / nv; Q[r][i].im = v[i].im / nv; }
        ++r;
    }
    memcpy(res, b, sizeof(res));
    for (pass = 0; pass < 2; ++pass) for (l = 0; l < r; ++l) {
        double pr = 0, pi = 0;
        for (i = 0; i < DIM; ++i) { pr += Q[l][i].re * res[i].re + Q[l][i].im * res[i].im; pi += Q[l][i].re * res[i].im - Q[l][i].im * res[i].re; }
        for (i = 0; i < DIM; ++i) { res[i].re -= pr * Q[l][i].re - pi * Q[l][i].im; res[i].im -= pr * Q[l][i].im + pi * Q[l][i].re; }
    }
    return nrm(res, DIM);
}

/* ------------------------------------------------------------------ problem */
typedef struct { hyq_pauli t[32]; size_t nt; hyq_op bops[16]; hyq_circuit b; } prob_t;
static int cmp_pauli(const void *a, const void *b) {
    const hyq_pauli *p = (const hyq_pauli *)a, *q = (const hyq_pauli *)b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return 0;
}
/* the solver's Trotter order: merged terms sorted by (x, z), identity skipped; odd slices of each U_1 reversed */
static size_t trotter_terms(const prob_t *P, hyq_pauli *out) {
    size_t i, k = 0, m = 0;
    memcpy(out, P->t, P->nt * sizeof(hyq_pauli));
    qsort(out, P->nt, sizeof(hyq_pauli), cmp_pauli);
    for (i = 0; i < P->nt; ++i) { if (k && out[k - 1].x == out[i].x && out[k - 1].z == out[i].z) out[k - 1].coeff += out[i].coeff; else out[k++] = out[i]; }
    for (i = 0; i < k; ++i) if ((out[i].x | out[i].z) != 0 && out[i].coeff != 0.0) out[m++] = out[i];
    return m;
}
/* psi_k = U_1^k |b> via HYQ_EXACT_STATE */
static int krylov_states(hyq_backend *be, const prob_t *P, int K, int steps, double dt, cpx psi[][DIM]) {
    static hyq_op ops[16 + KMAX * 64 * 32]; hyq_pauli tt[32]; size_t m = trotter_terms(P, tt), w, i; int k, s;
    const double tau = dt / steps; double c0 = 0.0;
    for (i = 0; i < P->nt; ++i) if ((P->t[i].x | P->t[i].z) == 0) c0 += P->t[i].coeff;
    for (k = 0; k < K; ++k) {
        hyq_circuit c; hyq_item it; hyq_request rq; const hyq_reply *rp;
        w = 0; for (i = 0; i < P->b.nops; ++i) ops[w++] = P->bops[i];
        for (s = 0; s < k * steps; ++s) for (i = 0; i < m; ++i) { /* slice s % steps even: ascending, odd: reversed */
            const size_t t = ((s % steps) & 1) ? m - 1 - i : i;
            ops[w++] = mkrot(tt[t].x, tt[t].z, 2.0 * tau * tt[t].coeff);
        }
        c.id = 900 + (uint64_t)k; c.nqubits = NQ; c.nparams = 0; c.nops = w; c.ops = ops;
        memset(&it, 0, sizeof(it)); it.circuit = &c; it.theta = NULL; it.kind = HYQ_EXACT_STATE; it.fold = 1;
        rq.id = 77 + (uint64_t)k; rq.nitems = 1; rq.items = &it;
        if (be->run(be->self, &rq, &rp) != HYQ_OK || rp->results[0].status < 0) return -1;
        { /* U_1 includes the identity part: psi_k = e^{-i k dt c0} (prod_t exp(-i tau c_t P_t))^(k steps) |b> */
            const double ph = -(double)k * dt * c0, cr = cos(ph), ci = sin(ph);
            for (i = 0; i < DIM; ++i) {
                const double vr = rp->results[0].state[2 * i], vi = rp->results[0].state[2 * i + 1];
                psi[k][i].re = cr * vr - ci * vi; psi[k][i].im = cr * vi + ci * vr;
            }
        }
    }
    return 0;
}

typedef struct { int rc; double true_res, rep_err, ref_res, ctl_res; uint32_t flags; hyq_cost cost; size_t nitems; } res_t;
static res_t run_case(hyq_backend *be, const prob_t *P, const hyq_rtqkls_options *o, int ctl_draws) {
    res_t r; hyq_observable A; hyq_alg *a; hyq_report rep; static cpx psi[KMAX][DIM], Apsi[KMAX][DIM], ctl[KMAX][DIM];
    cpx x[DIM], Ax[DIM], *b = psi[0]; int k, d; size_t i;
    memset(&r, 0, sizeof(r)); r.rc = -99; r.true_res = r.rep_err = r.ref_res = r.ctl_res = HUGE_VAL;
    A.nterms = P->nt; A.terms = P->t;
    if (krylov_states(be, P, o->krylov_dim, o->trotter_steps, o->dt, psi) != 0) return r;
    a = hyq_rtqkls_new(&A, &P->b, o);
    if (!a) return r;
    { const hyq_request *rq = NULL; if (a->next(a->self, &rq) == HYQ_NEED_DATA && rq) r.nitems = rq->nitems; }
    r.rc = hyq_run(a, be, NULL, &r.cost);
    if (r.rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && rep.nvalues == 2 * (size_t)o->krylov_dim) {
        for (i = 0; i < DIM; ++i) x[i].re = x[i].im = 0.0;
        for (k = 0; k < o->krylov_dim; ++k) for (i = 0; i < DIM; ++i) {
            const double cr = rep.values[2 * k], ci = rep.values[2 * k + 1];
            x[i].re += cr * psi[k][i].re - ci * psi[k][i].im; x[i].im += cr * psi[k][i].im + ci * psi[k][i].re;
        }
        apply_A(P->t, P->nt, x, Ax);
        for (i = 0; i < DIM; ++i) { Ax[i].re -= b[i].re; Ax[i].im -= b[i].im; }
        r.true_res = nrm(Ax, DIM) / nrm(b, DIM);
        r.rep_err = rep.error; r.flags = rep.flags;
    }
    a->destroy(a->self);
    for (k = 0; k < o->krylov_dim; ++k) apply_A(P->t, P->nt, psi[k], Apsi[k]);
    r.ref_res = ls_resid(Apsi, (size_t)o->krylov_dim, b, 1e-10);
    r.ctl_res = 0.0;
    for (d = 0; d < ctl_draws; ++d) {
        cpx v[DIM];
        for (k = 0; k < o->krylov_dim; ++k) {
            if (k == 0) memcpy(v, b, sizeof(v));
            else for (i = 0; i < DIM; ++i) { v[i].re = nrand(); v[i].im = nrand(); }
            apply_A(P->t, P->nt, v, ctl[k]);
        }
        r.ctl_res += ls_resid(ctl, (size_t)o->krylov_dim, b, 1e-10) / ctl_draws;
    }
    return r;
}

/* 4Q problems. b_prep: RY layer + CX chain + RZ layer (complex amplitudes) */
static void set_b(prob_t *P) {
    static const double th[NQ] = {0.7, -1.1, 0.4, 1.9}, ph[NQ] = {0.3, -0.8, 1.2, 0.5};
    int q, k = 0;
    for (q = 0; q < NQ; ++q) P->bops[k++] = mk(HYQ_RY, q, -1, th[q]);
    for (q = 0; q + 1 < NQ; ++q) P->bops[k++] = mk(HYQ_CX, q, q + 1, 0.0);
    for (q = 0; q < NQ; ++q) P->bops[k++] = mk(HYQ_RZ, q, -1, ph[q]);
    P->b.id = 1; P->b.nqubits = NQ; P->b.nparams = 0; P->b.nops = (size_t)k; P->b.ops = P->bops;
}
static void add(prob_t *P, uint64_t x, uint64_t z, double c) { P->t[P->nt].x = x; P->t[P->nt].z = z; P->t[P->nt].coeff = c; ++P->nt; }
/* Hermitian 4Q operator: c0 I + Z0 + X1 + Z2Z3 + X0X1 + Y2 + Z1Z2 + X3 + Y0Y3 (+ a duplicated term) */
static void base_terms(prob_t *P, double c0, double s) {
    P->nt = 0;
    add(P, 0, 0, c0);
    add(P, 0x0, 0x1, 0.50 * s); add(P, 0x2, 0x0, 0.40 * s); add(P, 0x0, 0xC, 0.30 * s); add(P, 0x3, 0x0, 0.25 * s);
    add(P, 0x4, 0x4, 0.20 * s); add(P, 0x0, 0x6, 0.35 * s); add(P, 0x8, 0x0, 0.15 * s); add(P, 0x9, 0x9, 0.20 * s);
    add(P, 0x9, 0x9, 0.10 * s); /* duplicate of Y0Y3: merged to 0.30 s */
    set_b(P);
}

/* ------------------------------------------------------------------ deterministic checks */
static hyq_reply mk_reply(uint64_t id, size_t n, hyq_result *res) { hyq_reply rp; memset(&rp, 0, sizeof(rp)); rp.request_id = id; rp.nitems = n; rp.results = res; return rp; }

static void test_validation(const prob_t *P) {
    hyq_observable A; hyq_rtqkls_options o, b; hyq_alg *a;
    A.nterms = P->nt; A.terms = P->t;
    hyq_rtqkls_options_init(&o);
    a = hyq_rtqkls_new(&A, &P->b, &o); CHECK(a != NULL, "valid problem constructs"); if (a) a->destroy(a->self);
    CHECK(hyq_rtqkls_new(NULL, &P->b, &o) == NULL && hyq_rtqkls_new(&A, NULL, &o) == NULL && hyq_rtqkls_new(&A, &P->b, NULL) == NULL, "NULL args");
    b = o; b.struct_size = 8; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "struct_size");
    b = o; b.krylov_dim = 0; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "krylov_dim 0");
    b = o; b.trotter_steps = 0; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "trotter_steps 0");
    b = o; b.dt = 0.0; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "dt 0"); b.dt = -1.0; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "dt < 0");
    b.dt = NAN; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "dt NaN"); b.dt = INFINITY; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "dt Inf");
    b = o; b.svd_reg_cutoff = -1e-3; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "svd_reg_cutoff < 0"); b.svd_reg_cutoff = NAN; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "svd_reg_cutoff NaN");
    b = o; b.assume_toeplitz = 2; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "assume_toeplitz 2");
    b = o; b.dt = 1e308; CHECK(hyq_rtqkls_new(&A, &P->b, &b) == NULL, "2 tau c overflow (dt = 1e308) -> NULL");
    { hyq_observable E = A; E.nterms = 0; CHECK(hyq_rtqkls_new(&E, &P->b, &o) == NULL, "empty A"); E.nterms = 1; E.terms = NULL; CHECK(hyq_rtqkls_new(&E, &P->b, &o) == NULL, "NULL terms"); }
    { hyq_pauli t[1]; hyq_observable E; E.nterms = 1; E.terms = t; t[0].x = 1ULL << NQ; t[0].z = 0; t[0].coeff = 1.0;
      CHECK(hyq_rtqkls_new(&E, &P->b, &o) == NULL, "A bit >= n"); t[0].x = 1; t[0].coeff = NAN; CHECK(hyq_rtqkls_new(&E, &P->b, &o) == NULL, "NaN coeff");
      t[0].coeff = INFINITY; CHECK(hyq_rtqkls_new(&E, &P->b, &o) == NULL, "Inf coeff"); }
    { hyq_circuit c = P->b; c.nparams = 1; CHECK(hyq_rtqkls_new(&A, &c, &o) == NULL, "b_prep nparams != 0");
      c = P->b; c.nqubits = 0; CHECK(hyq_rtqkls_new(&A, &c, &o) == NULL, "n = 0"); c.nqubits = 63; CHECK(hyq_rtqkls_new(&A, &c, &o) == NULL, "n = 63 (ancilla needs n + 1 <= 63)");
      { hyq_op op[1]; c = P->b; c.ops = op; c.nops = 1; op[0] = mk(HYQ_RY, 0, -1, 0.3); op[0].a[0].param = 0; CHECK(hyq_rtqkls_new(&A, &c, &o) == NULL, "b_prep parametric op");
        op[0] = mk(HYQ_RY, NQ, -1, 0.3); CHECK(hyq_rtqkls_new(&A, &c, &o) == NULL, "b_prep qubit >= n (the ancilla is reserved)");
        op[0] = mk(HYQ_RY, 0, -1, NAN); CHECK(hyq_rtqkls_new(&A, &c, &o) == NULL, "b_prep NaN angle"); } }
}

/* request layout: body structure, Hadamard-test signs/angles, items, tails, observables */
static void test_layout(hyq_backend *be, const prob_t *P) {
    hyq_observable A; hyq_rtqkls_options o; hyq_alg *a; const hyq_request *rq = NULL; hyq_pauli tt[32]; const size_t m = trotter_terms(P, tt);
    double c0 = 0.0; size_t i; const uint64_t ab = 1ULL << NQ;
    for (i = 0; i < P->nt; ++i) if ((P->t[i].x | P->t[i].z) == 0) c0 += P->t[i].coeff;
    A.nterms = P->nt; A.terms = P->t;
    hyq_rtqkls_options_init(&o); o.krylov_dim = 3; o.trotter_steps = 2; o.dt = 0.4;
    a = hyq_rtqkls_new(&A, &P->b, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
        const hyq_item *it = rq->items; const hyq_circuit *c12 = rq->items[4].circuit; /* pairs (0,0) (0,1) (0,2) (1,1) (1,2) (2,2) */
        const double tau = o.dt / o.trotter_steps; size_t w = P->b.nops, ok = 1, k;
        CHECK(rq->nitems == 6, "exact mode: K(K+1)/2 = 6 items (%lu)", (unsigned long)rq->nitems);
        for (k = 0; k < rq->nitems; ++k) ok &= it[k].kind == HYQ_AVERAGES && it[k].fold == 1 && it[k].shots == 0 && it[k].tail == NULL && it[k].nobs == 6 && it[k].circuit->nqubits == NQ + 1 && it[k].circuit->nparams == 0 && it[k].circuit->id != 0;
        CHECK(ok, "exact items: AVERAGES, fold 1, shots 0, no tail, 6 observables, n + 1 qubits, parameter-free, id != 0");
        /* pair (1, 2): b_prep, 1 uncontrolled U_1 (2 slices, 2nd reversed), H(anc), 1 controlled U_1, RZ(-dt c0) */
        CHECK(c12->nops == P->b.nops + 2 * m + 1 + 2 * 2 * m + 1, "body (1,2) length b + j s M + 1 + (k-j) s 2M + 1 (%lu)", (unsigned long)c12->nops);
        ok = 1;
        for (i = 0; i < m; ++i) ok &= c12->ops[w + i].gate == HYQ_PAULI_ROT && c12->ops[w + i].x == tt[i].x && c12->ops[w + i].z == tt[i].z && fabs(c12->ops[w + i].a[0].shift - 2.0 * tau * tt[i].coeff) < 1e-15 && c12->ops[w + i].a[0].param < 0;
        for (i = 0; i < m; ++i) ok &= c12->ops[w + m + i].x == tt[m - 1 - i].x && c12->ops[w + m + i].z == tt[m - 1 - i].z;
        CHECK(ok, "uncontrolled slice: PAULI_ROT(P_t, 2 tau c_t), second slice of U_1 reversed");
        w += 2 * m;
        CHECK(c12->ops[w].gate == HYQ_H && c12->ops[w].q[0] == NQ, "H on the ancilla after U_1^j");
        ++w; ok = 1;
        for (i = 0; i < m; ++i) ok &= c12->ops[w + 2 * i].x == tt[i].x && c12->ops[w + 2 * i].z == tt[i].z && fabs(c12->ops[w + 2 * i].a[0].shift - tau * tt[i].coeff) < 1e-15
                                   && c12->ops[w + 2 * i + 1].x == tt[i].x && c12->ops[w + 2 * i + 1].z == (tt[i].z | ab) && fabs(c12->ops[w + 2 * i + 1].a[0].shift + tau * tt[i].coeff) < 1e-15;
        CHECK(ok, "controlled slice: PAULI_ROT(P, +tau c) PAULI_ROT(P Z_anc, -tau c)");
        CHECK(c12->ops[c12->nops - 1].gate == HYQ_RZ && c12->ops[c12->nops - 1].q[0] == NQ && fabs(c12->ops[c12->nops - 1].a[0].shift + o.dt * c0) < 1e-15, "identity part: RZ(-(k-j) dt c0) on the ancilla");
        CHECK(rq->items[0].obs[0].terms[0].x == ab && rq->items[0].obs[0].terms[0].z == 0 && rq->items[0].obs[1].terms[0].x == ab && rq->items[0].obs[1].terms[0].z == ab, "Re S = <X_anc>, Im S = <Y_anc>");
    } else CHECK(0, "exact layout request");
    if (a) a->destroy(a->self);
    o.assume_toeplitz = 1; a = hyq_rtqkls_new(&A, &P->b, &o);
    CHECK(a && a->next(a->self, &rq) == HYQ_NEED_DATA && rq->nitems == 3, "Toeplitz: K = 3 items (pairs (0, d))");
    if (a) a->destroy(a->self);
    /* shots: 2 C adjacent items per pair sharing the body; tails end H(anc) / SDG(anc) H(anc); diagonal observables */
    o.assume_toeplitz = 0; o.shots_per_circuit = 1000; a = hyq_rtqkls_new(&A, &P->b, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
        const size_t per = rq->nitems / 6, C = per / 2; size_t p, k, t2, ok = 1, diag = 1;
        CHECK(rq->nitems % 12 == 0 && C >= 1, "shots: 6 pairs x 2 C items (%lu items)", (unsigned long)rq->nitems);
        for (p = 0; p < 6; ++p) for (k = 0; k < per; ++k) {
            const hyq_item *it = &rq->items[p * per + k]; const hyq_circuit *tl = it->tail;
            ok &= it->circuit == rq->items[p * per].circuit && it->theta == rq->items[p * per].theta && it->shots == 1000 && it->fold == 1 && it->nobs == 3 && tl != NULL;
            if (tl) {
                const int im = (int)(k & 1);
                ok &= tl->ops[tl->nops - 1].gate == HYQ_H && tl->ops[tl->nops - 1].q[0] == NQ;
                if (im) ok &= tl->nops >= 2 && tl->ops[tl->nops - 2].gate == HYQ_SDG && tl->ops[tl->nops - 2].q[0] == NQ;
            }
            for (t2 = 0; t2 < 3; ++t2) { size_t u; for (u = 0; u < it->obs[t2].nterms; ++u) diag &= it->obs[t2].terms[u].x == 0; }
        }
        CHECK(ok, "shot items: adjacent, shared body / theta, Re tail ends H(anc), Im tail ends SDG(anc) H(anc)");
        CHECK(diag, "shot observables are diagonal (x = 0): real Z-basis shots");
        printf("rtqkls shot layout: %lu QWC cliques -> %lu items for 6 pairs\n", (unsigned long)C, (unsigned long)rq->nitems);
    } else CHECK(0, "shot layout request");
    if (a) a->destroy(a->self);
    (void)be;
}

static void test_faults(const prob_t *P) {
    hyq_observable A; hyq_rtqkls_options o; hyq_alg *a; const hyq_request *rq = NULL; hyq_result res[8]; hyq_reply rp; hyq_report rep;
    double mu[8][6]; size_t i, j; int rc;
    A.nterms = P->nt; A.terms = P->t;
    hyq_rtqkls_options_init(&o); o.krylov_dim = 2; /* 3 pairs */
    for (i = 0; i < 8; ++i) for (j = 0; j < 6; ++j) mu[i][j] = 0.1;
    memset(res, 0, sizeof(res)); for (i = 0; i < 3; ++i) { res[i].status = HYQ_OK; res[i].mean = mu[i]; }
    a = hyq_rtqkls_new(&A, &P->b, &o);
    CHECK(a && a->report(a->self, &rep) < 0, "report before the solve refuses");
    CHECK(a && a->error(NULL) != NULL, "error(NULL) is safe");
    CHECK(a && a->feed(a->self, NULL) == HYQ_E_ARG, "feed without an outstanding request");
    if (a) a->destroy(a->self);
    a = hyq_rtqkls_new(&A, &P->b, &o); res[1].status = HYQ_E_BACKEND; res[1].mean = NULL;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    CHECK(rc == HYQ_E_BACKEND && strstr(a->error(a->self), "status"), "item status < 0 with NULL payload -> HYQ_E_BACKEND (%d)", rc);
    CHECK(a->next(a->self, &rq) == HYQ_E_BACKEND && a->report(a->self, &rep) == HYQ_E_BACKEND, "failure is sticky");
    a->destroy(a->self);
    res[1].status = HYQ_OK; res[1].mean = NULL; a = hyq_rtqkls_new(&A, &P->b, &o);
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    CHECK(rc == HYQ_E_BACKEND, "status OK with NULL mean -> HYQ_E_BACKEND (%d)", rc); if (a) a->destroy(a->self);
    res[1].mean = mu[1]; mu[1][3] = NAN; a = hyq_rtqkls_new(&A, &P->b, &o);
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    CHECK(rc == HYQ_E_NUMERIC, "NaN mean -> HYQ_E_NUMERIC (%d)", rc); if (a) a->destroy(a->self);
    mu[1][3] = 0.1; a = hyq_rtqkls_new(&A, &P->b, &o);
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id + 1, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    CHECK(rc == HYQ_E_ARG, "mismatched request id -> HYQ_E_ARG (%d)", rc); if (a) a->destroy(a->self);
    a = hyq_rtqkls_new(&A, &P->b, &o);
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems - 1, res), a->feed(a->self, &rp)) : -99;
    CHECK(rc == HYQ_E_ARG, "item-count mismatch -> HYQ_E_ARG (%d)", rc); if (a) a->destroy(a->self);
    { /* all measured means 0: S = I, H = c0 I, M = m0 I (S_jj = 1 fixed) -> a valid finite solve */
        for (i = 0; i < 3; ++i) for (j = 0; j < 6; ++j) mu[i][j] = 0.0;
        a = hyq_rtqkls_new(&A, &P->b, &o);
        rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
        CHECK(rc == HYQ_OK || rc == HYQ_E_NUMERIC, "degenerate measured data: HYQ_OK or HYQ_E_NUMERIC, never a crash (%d)", rc);
        if (rc == HYQ_OK) { CHECK(a->report(a->self, &rep) == HYQ_OK && isfinite(rep.error) && rep.nvalues == 4, "degenerate data report finite"); }
        if (a) a->destroy(a->self);
    }
}

/* A = c0 I: psi_k = e^{-i k dt c0} b, exact solution x = b / c0 */
static void test_identity_only(hyq_backend *be) {
    prob_t P; hyq_rtqkls_options o; res_t r; int sh;
    P.nt = 0; add(&P, 0, 0, 2.5); set_b(&P);
    for (sh = 0; sh < 2; ++sh) {
        hyq_rtqkls_options_init(&o); o.krylov_dim = 3; o.shots_per_circuit = sh ? 20000 : 0;
        r = run_case(be, &P, &o, 0);
        if (!sh) CHECK(r.rc == HYQ_OK && r.true_res <= 1e-9 && r.rep_err <= 1e-9, "A = 2.5 I (exact): x = b / 2.5, true residual %.2e, reported %.2e", r.true_res, r.rep_err);
        else CHECK(r.rc == HYQ_OK && r.true_res <= 0.05 && r.nitems == 12, "A = 2.5 I (shots: one clique, 6 pairs x (Re, Im)): true residual %.2e within shot noise, %lu items", r.true_res, (unsigned long)r.nitems);
    }
}

/* commuting A (Z-only): the Trotter product is exact and U commutes with A, so Toeplitz == full */
static void test_commuting_toeplitz(hyq_backend *be) {
    prob_t P; hyq_rtqkls_options o; res_t rf, rt;
    P.nt = 0; add(&P, 0, 0, 1.7); add(&P, 0, 0x1, 0.6); add(&P, 0, 0x6, -0.4); add(&P, 0, 0xC, 0.3); add(&P, 0, 0x9, 0.25); set_b(&P);
    hyq_rtqkls_options_init(&o); o.krylov_dim = 5; o.dt = 0.6; o.trotter_steps = 1; o.svd_reg_cutoff = 1e-10;
    rf = run_case(be, &P, &o, 0); o.assume_toeplitz = 1; rt = run_case(be, &P, &o, 0);
    CHECK(rf.rc == HYQ_OK && rt.rc == HYQ_OK && fabs(rf.true_res - rt.true_res) <= 1e-9 && fabs(rt.rep_err - rt.true_res) <= 1e-9,
          "commuting A: Toeplitz == full (true %.3e vs %.3e, Toeplitz reported %.3e)", rt.true_res, rf.true_res, rt.rep_err);
}

static void gate(hyq_backend *be, const char *name, const prob_t *P, int K, double dt, double cut, int toep, uint64_t shots, int check_rep) {
    hyq_rtqkls_options o; res_t r;
    hyq_rtqkls_options_init(&o); o.krylov_dim = K; o.dt = dt; o.trotter_steps = 16; o.svd_reg_cutoff = cut; o.assume_toeplitz = toep; o.shots_per_circuit = shots;
    r = run_case(be, P, &o, 20);
    printf("rtqkls %-22s toeplitz=%d K=%d dt=%.2f cut=%.0e shots=%-8lu: true resid %.3e | reported %.3e | classical Krylov optimum %.3e | equal-K random control %.3e (%.1fx) | %lu circuits, %lu shots\n",
           name, toep, K, dt, cut, (unsigned long)shots, r.true_res, r.rep_err, r.ref_res, r.ctl_res, r.ctl_res / r.true_res, (unsigned long)r.cost.circuits, (unsigned long)r.cost.shots);
    CHECK(r.rc == HYQ_OK, "%s toeplitz=%d shots=%lu: rc %d", name, toep, (unsigned long)shots, r.rc);
    CHECK(r.true_res <= 0.03, "%s toeplitz=%d shots=%lu: true relative residual %.3e <= 0.03", name, toep, (unsigned long)shots, r.true_res);
    CHECK(r.ctl_res >= 5.0 * r.true_res, "%s toeplitz=%d shots=%lu: >= 5x below the equal-K random control (%.1fx)", name, toep, (unsigned long)shots, r.ctl_res / r.true_res);
    if (shots) CHECK(!(r.flags & HYQ_FLAG_SYNTHETIC_SHOTS) && !(r.flags & HYQ_FLAG_EXACT) && r.cost.shots == (uint64_t)r.nitems * shots, "%s toeplitz=%d: real Z-basis shots (flags 0x%x, %lu shots = %lu items x %lu)", name, toep, r.flags, (unsigned long)r.cost.shots, (unsigned long)r.nitems, (unsigned long)shots);
    else CHECK((r.flags & HYQ_FLAG_EXACT) != 0, "%s toeplitz=%d: exact mode flags HYQ_FLAG_EXACT", name, toep);
    if (check_rep) CHECK(fabs(r.rep_err - r.true_res) <= 1e-9, "%s: report.error equals the true residual in exact full mode (%.3e vs %.3e)", name, r.rep_err, r.true_res);
}

/* re-strike 1 regressions for the r007 03_polemos findings (Carbon, cb1841b) */
static void test_restrike1(hyq_backend *be, const prob_t *spd) {
    hyq_rtqkls_options o; hyq_alg *a; const hyq_request *rq; size_t i; int w;
    { /* #1 Trap #30: A -> s A with dt -> dt / s leaves every circuit unchanged; x -> x / s, same true residual */
        static const double sc[3] = {1.0, 1e-200, 1e200}; double base = 0.0;
        for (w = 0; w < 3; ++w) {
            prob_t P = *spd; res_t r;
            for (i = 0; i < P.nt; ++i) P.t[i].coeff *= sc[w];
            hyq_rtqkls_options_init(&o); o.krylov_dim = 6; o.dt = 0.7 / sc[w]; o.trotter_steps = 16; o.svd_reg_cutoff = 1e-4;
            r = run_case(be, &P, &o, 0);
            if (w == 0) base = r.true_res;
            printf("rtqkls scale %-6.0e: true resid %.12e (reported %.12e)\n", sc[w], r.true_res, r.rep_err);
            CHECK(r.rc == HYQ_OK && fabs(r.true_res - base) <= 1e-9 * base, "scale %.0e: rc %d, true residual %.12e vs %.12e", sc[w], r.rc, r.true_res, base);
        }
    }
    { /* #2 fmax(0, NaN): finite means whose residual radicand is Inf - 2 Inf + 1 = NaN must fail, not report 0 */
        hyq_pauli z1; hyq_observable A; hyq_circuit b; hyq_reply rp; hyq_result res; double mean[6] = {1.0, 0.0, 1e160, 0.0, 0.0, 0.0}; hyq_report rep;
        z1.x = 0; z1.z = 1; z1.coeff = 1.0; A.nterms = 1; A.terms = &z1;
        b.id = 31; b.nqubits = 1; b.nparams = 0; b.nops = 0; b.ops = NULL;
        hyq_rtqkls_options_init(&o); o.krylov_dim = 1;
        a = hyq_rtqkls_new(&A, &b, &o);
        if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
            memset(&res, 0, sizeof(res)); res.mean = mean; rp.request_id = rq->id; rp.nitems = 1; rp.results = &res; memset(&rp.cost, 0, sizeof(rp.cost));
            CHECK(a->feed(a->self, &rp) == HYQ_E_NUMERIC && a->report(a->self, &rep) == HYQ_E_NUMERIC, "NaN residual radicand -> HYQ_E_NUMERIC (not HYQ_OK with error 0)");
        } else CHECK(0, "NaN-swallow case constructs");
        if (a) a->destroy(a->self);
    }
    { /* #3 svd_reg_cutoff = 0: the 1e-12 floor is for S only. A = diag(1, 3e-7), |b> = |+>, K = 2 (kappa(S) = 6.45) */
        hyq_pauli t[2]; hyq_observable A; hyq_circuit b; hyq_op h = mk(HYQ_H, 0, -1, 0.0); hyq_report rep; double lam[2] = {1.0, 3e-7}, res2 = 0.0;
        t[0].x = 0; t[0].z = 0; t[0].coeff = 0.5 * (1.0 + 3e-7); t[1].x = 0; t[1].z = 1; t[1].coeff = 0.5 * (1.0 - 3e-7);
        A.nterms = 2; A.terms = t; b.id = 32; b.nqubits = 1; b.nparams = 0; b.nops = 1; b.ops = &h;
        hyq_rtqkls_options_init(&o); o.krylov_dim = 2; o.dt = 1.5; o.trotter_steps = 1; o.svd_reg_cutoff = 0.0;
        a = hyq_rtqkls_new(&A, &b, &o);
        if (a && hyq_run(a, be, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            size_t q; int k;
            for (q = 0; q < 2; ++q) { /* (A x - b)_q,  x = sum_k c_k e^{-i k dt lam_q} / sqrt 2 */
                double xr = 0.0, xi = 0.0;
                for (k = 0; k < 2; ++k) {
                    const double ph = -(double)k * 1.5 * lam[q], cr = rep.values[2 * k], ci = rep.values[2 * k + 1];
                    xr += (cr * cos(ph) - ci * sin(ph)) / sqrt(2.0); xi += (cr * sin(ph) + ci * cos(ph)) / sqrt(2.0);
                }
                xr = lam[q] * xr - 1.0 / sqrt(2.0); xi = lam[q] * xi;
                res2 += xr * xr + xi * xi;
            }
            printf("rtqkls cutoff 0, A = diag(1, 3e-7), K = 2: true resid %.3e (reported %.3e)\n", sqrt(res2), rep.error);
            CHECK(sqrt(res2) <= 1e-2, "cutoff 0 keeps the small W^H M W mode (true residual %.3e)", sqrt(res2));
        } else CHECK(0, "cutoff-0 case runs");
        if (a) a->destroy(a->self);
    }
    { /* #4 every Trotter angle validated in both layouts: dt = 1.5e308 overflows 2 tau c */
        hyq_pauli z1; hyq_observable A; hyq_circuit b; int tp;
        z1.x = 0; z1.z = 1; z1.coeff = 1.0; A.nterms = 1; A.terms = &z1;
        b.id = 33; b.nqubits = 1; b.nparams = 0; b.nops = 0; b.ops = NULL;
        for (tp = 0; tp < 2; ++tp) {
            hyq_rtqkls_options_init(&o); o.krylov_dim = 2; o.trotter_steps = 1; o.dt = 1.5e308; o.assume_toeplitz = tp;
            a = hyq_rtqkls_new(&A, &b, &o);
            CHECK(a == NULL, "dt = 1.5e308, toeplitz = %d: overflowing 2 tau c rejected", tp);
            if (a) a->destroy(a->self);
        }
    }
    { /* identity-only A with a huge step count constructs without spinning over empty slices */
        hyq_pauli id; hyq_observable A;
        id.x = 0; id.z = 0; id.coeff = 2.5; A.nterms = 1; A.terms = &id;
        hyq_rtqkls_options_init(&o); o.krylov_dim = 6; o.trotter_steps = 1 << 30;
        a = hyq_rtqkls_new(&A, &spd->b, &o);
        CHECK(a != NULL, "identity-only A, trotter_steps = 2^30 constructs");
        if (a) a->destroy(a->self);
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(11);
    prob_t spd, ind, spd3, ind2;
    hyq_rtqkls_options o;
    if (!be) { printf("FAIL: hyq_ref_statevector_new\n"); return 1; }
    base_terms(&spd, 3.0, 1.0);                               /* SPD, spectrum in [0.55, 5.45] (kappa ~ 10), c0 = 3 */
    base_terms(&ind, 0.30, 0.35); add(&ind, 0x0, 0x1, 2.0);   /* indefinite, bands [-2.56, -0.84] u [1.44, 3.16], c0 = 0.3 */
    base_terms(&spd3, 2.45, 0.5);                             /* SPD, spectrum in [1.225, 3.675] (kappa 3), c0 = 2.45 */
    base_terms(&ind2, 0.30, 0.2); add(&ind2, 0x0, 0x1, 2.25); /* indefinite, two bands of both signs, c0 = 0.3 */
    hyq_rtqkls_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.krylov_dim == 6 && o.trotter_steps == 2 && o.dt == 0.25 && o.svd_reg_cutoff == 1e-3 && o.assume_toeplitz == 0 && o.shots_per_circuit == 0 && o.seed == 1, "options_init defaults");
    test_validation(&spd);
    test_layout(be, &spd);
    test_faults(&spd);
    test_identity_only(be);
    test_commuting_toeplitz(be);
    test_restrike1(be, &spd);
    /* exact classical Krylov reference: with the cutoff at its 1e-12 floor the solver reaches the optimum over its basis */
    {
        static const prob_t *ps[2]; int w; ps[0] = &spd; ps[1] = &ind;
        for (w = 0; w < 2; ++w) {
            hyq_rtqkls_options_init(&o); o.krylov_dim = 6; o.dt = 0.7; o.trotter_steps = 16; o.svd_reg_cutoff = 0.0;
            { res_t r = run_case(be, ps[w], &o, 0);
              printf("rtqkls %s exact, cutoff floor: true %.6e vs classical Krylov optimum %.6e\n", w ? "indefinite" : "SPD", r.true_res, r.ref_res);
              CHECK(r.rc == HYQ_OK && fabs(r.true_res - r.ref_res) <= 1e-6 + 1e-3 * r.ref_res, "%s: matches the exact classical Krylov optimum (%.6e vs %.6e)", w ? "indefinite" : "SPD", r.true_res, r.ref_res); }
        }
    }
    /* kill gate, shots = 0 (kappa ~ 10 systems) */
    gate(be, "SPD kappa~10", &spd, 6, 0.7, 1e-4, 0, 0, 1);
    gate(be, "SPD kappa~10", &spd, 6, 0.7, 1e-4, 1, 0, 0);
    gate(be, "indefinite 2-band", &ind, 6, 0.7, 1e-4, 0, 0, 1);
    gate(be, "indefinite 2-band", &ind, 6, 0.7, 1e-4, 1, 0, 0);
    /* kill gate, shots > 0 (equal total shot budget per system: Toeplitz runs K instead of K(K+1)/2 bodies) */
    gate(be, "SPD kappa=3", &spd3, 4, 1.0, 1e-3, 0, 2000000, 0);
    gate(be, "SPD kappa=3", &spd3, 4, 1.0, 1e-3, 1, 5000000, 0);
    gate(be, "indefinite narrow-band", &ind2, 5, 0.8, 1e-3, 0, 3000000, 0);
    gate(be, "indefinite narrow-band", &ind2, 5, 0.8, 1e-3, 1, 6000000, 0);
    be->destroy(be->self);
    printf("rtqkls checks: %ld, failures: %d\n", g_checks, g_fail);
    printf(g_fail ? "R007 KILL GATE: FAIL\n" : "R007 KILL GATE: PASS\n");
    return g_fail ? 1 : 0;
}
