/* alg/tests/test_hhl.c - r008 kill gate for hyq_hhl (HHL quantum linear solver).

   Truth is computed independently of the solver:
   - |b> comes from b_prep alone through the backend's HYQ_EXACT_STATE oracle;
   - A is assembled as a dense 2^n x 2^n matrix from the Pauli list and x_exact = A^-1 b by complex Gaussian
     elimination with partial pivoting;  fidelity = |<x_exact|x_hhl>|^2 / |x_exact|^2;
   - p_succ theory = C^2 || A^-1 b ||^2 (|b| = 1).
   Test operators are rotated diagonal Pauli sums A = R D R^dagger, D = c0 + d1 Z0 + d2 Z1 + d3 Z0 Z1 and per-qubit
   Z -> cos(phi) Z + sin(phi) X, so the eigenvalues are known integers (on the QPE grid 2 pi k / (2^m t0) for
   t0 = 2 pi / 2^m) and the Pauli terms do not commute (Trotter error is real).
   The depolarizing sweep wraps the reference simulator in a Monte-Carlo Pauli-trajectory channel: after every gate,
   each qubit it touches suffers a uniformly random X, Y or Z with total probability p, averaged over T trajectories
   with common random numbers across p. */
#include "hyq/alg.h"
#include "hyq/core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_checks = 0;
static int g_fail = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }
static uint64_t mix(uint64_t *st) { uint64_t z = (*st += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double urand(uint64_t *st) { return (double)(mix(st) >> 11) / 9007199254740992.0; }

#define PI 3.14159265358979323846
#define DMAX 16

typedef struct { double re, im; } cpx;

static hyq_op mk(int32_t g, int32_t q0, int32_t q1, double shift) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) o.a[a].param = -1;
    o.a[0].shift = shift;
    return o;
}

typedef struct { int ns; size_t nt; hyq_pauli t[24]; hyq_op bops[16]; hyq_circuit b; double lam[DMAX]; } prob_t;

static void add(prob_t *P, uint64_t x, uint64_t z, double c) { P->t[P->nt].x = x; P->t[P->nt].z = z; P->t[P->nt].coeff = c; ++P->nt; }
static void bprep(prob_t *P) {
    size_t w = 0;
    if (P->ns == 1) { P->bops[w++] = mk(HYQ_RY, 0, -1, 0.9); P->bops[w++] = mk(HYQ_RZ, 0, -1, 0.4); }
    else if (P->ns >= 3) { int q;
        for (q = 0; q < P->ns; ++q) P->bops[w++] = mk(HYQ_RY, q, -1, 0.4 + 0.3 * q);
        for (q = 0; q + 1 < P->ns; ++q) P->bops[w++] = mk(HYQ_CX, q, q + 1, 0.0);
        for (q = 0; q < P->ns; ++q) P->bops[w++] = mk(HYQ_RZ, q, -1, 0.5 + 0.2 * q);
    } else {
        P->bops[w++] = mk(HYQ_RY, 0, -1, 1.1); P->bops[w++] = mk(HYQ_RY, 1, -1, 0.5); P->bops[w++] = mk(HYQ_CX, 0, 1, 0.0);
        P->bops[w++] = mk(HYQ_RZ, 1, -1, 0.7); P->bops[w++] = mk(HYQ_RY, 0, -1, 0.3);
    }
    P->b.id = 4100 + (uint64_t)P->ns; P->b.nqubits = P->ns; P->b.nparams = 0; P->b.nops = w; P->b.ops = P->bops;
}
/* 1 qubit: A = c0 + d1 (cos phi Z + sin phi X), eigenvalues c0 +- d1 (identity split in two: exercises the merge) */
static void prob1(prob_t *P, double c0, double d1, double phi) {
    memset(P, 0, sizeof(*P)); P->ns = 1;
    add(P, 0, 0, 0.5 * c0); add(P, 0, 1, d1 * cos(phi)); add(P, 1, 0, d1 * sin(phi)); add(P, 0, 0, 0.5 * c0);
    P->lam[0] = c0 + d1; P->lam[1] = c0 - d1;
    bprep(P);
}
/* 2 qubits: A = R (c0 + d1 Z0 + d2 Z1 + d3 Z0 Z1) R^dagger with Z_q -> cos(phi_q) Z_q + sin(phi_q) X_q */
static void prob2(prob_t *P, double c0, double d1, double d2, double d3, double f0, double f1) {
    const double a0 = cos(f0), b0 = sin(f0), a1 = cos(f1), b1 = sin(f1);
    memset(P, 0, sizeof(*P)); P->ns = 2;
    add(P, 0, 0, c0);
    if (d1 != 0.0) { add(P, 0, 1, d1 * a0); add(P, 1, 0, d1 * b0); }
    if (d2 != 0.0) { add(P, 0, 2, d2 * a1); add(P, 2, 0, d2 * b1); }
    if (d3 != 0.0) { add(P, 0, 3, d3 * a0 * a1); add(P, 2, 1, d3 * a0 * b1); add(P, 1, 2, d3 * b0 * a1); add(P, 3, 0, d3 * b0 * b1); }
    P->lam[0] = c0 + d1 + d2 + d3; P->lam[1] = c0 - d1 + d2 - d3; P->lam[2] = c0 + d1 - d2 - d3; P->lam[3] = c0 - d1 - d2 + d3;
    bprep(P);
}

/* n qubits: A = c0 + sum_q d_q (cos phi_q Z_q + sin phi_q X_q), eigenvalues c0 + sum_q +-d_q */
static void probN(prob_t *P, int ns, double c0, const double *d, const double *phi) {
    int q;
    memset(P, 0, sizeof(*P)); P->ns = ns;
    add(P, 0, 0, c0);
    for (q = 0; q < ns; ++q) { add(P, 0, 1ULL << q, d[q] * cos(phi[q])); add(P, 1ULL << q, 0, d[q] * sin(phi[q])); }
    bprep(P);
}
static void dense_A(const prob_t *P, cpx A[DMAX][DMAX]) {
    const size_t d = (size_t)1 << P->ns; size_t i, b;
    memset(A, 0, sizeof(cpx) * DMAX * DMAX);
    for (i = 0; i < P->nt; ++i) {
        const uint64_t x = P->t[i].x, z = P->t[i].z; const int ny = popc(x & z) & 3;
        for (b = 0; b < d; ++b) {
            const double c = (popc(z & b) & 1) ? -P->t[i].coeff : P->t[i].coeff;
            cpx *e = &A[b ^ x][b];
            switch (ny) { case 0: e->re += c; break; case 1: e->im += c; break; case 2: e->re -= c; break; default: e->im -= c; }
        }
    }
}
static int bstate(hyq_backend *be, const prob_t *P, cpx *b) {
    hyq_item it; hyq_request rq; const hyq_reply *rp; size_t i;
    memset(&it, 0, sizeof(it)); it.circuit = &P->b; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    rq.id = 991; rq.nitems = 1; rq.items = &it;
    if (be->run(be->self, &rq, &rp) != HYQ_OK || rp->results[0].status < 0) return -1;
    for (i = 0; i < ((size_t)1 << P->ns); ++i) { b[i].re = rp->results[0].state[2 * i]; b[i].im = rp->results[0].state[2 * i + 1]; }
    return 0;
}
/* complex Gaussian elimination, partial pivoting: x = A^-1 b */
static int csolve(cpx A[DMAX][DMAX], const cpx *b, cpx *x, size_t d) {
    cpx M[DMAX][DMAX + 1]; size_t i, j, k;
    for (i = 0; i < d; ++i) { for (j = 0; j < d; ++j) M[i][j] = A[i][j]; M[i][d] = b[i]; }
    for (k = 0; k < d; ++k) {
        size_t p = k; double best = hypot(M[k][k].re, M[k][k].im);
        for (i = k + 1; i < d; ++i) if (hypot(M[i][k].re, M[i][k].im) > best) { best = hypot(M[i][k].re, M[i][k].im); p = i; }
        if (best < 1e-14) return -1;
        if (p != k) for (j = 0; j <= d; ++j) { cpx t = M[k][j]; M[k][j] = M[p][j]; M[p][j] = t; }
        for (i = k + 1; i < d; ++i) {
            const double den = M[k][k].re * M[k][k].re + M[k][k].im * M[k][k].im;
            const cpx f = { (M[i][k].re * M[k][k].re + M[i][k].im * M[k][k].im) / den, (M[i][k].im * M[k][k].re - M[i][k].re * M[k][k].im) / den };
            for (j = k; j <= d; ++j) { M[i][j].re -= f.re * M[k][j].re - f.im * M[k][j].im; M[i][j].im -= f.re * M[k][j].im + f.im * M[k][j].re; }
        }
    }
    for (k = d; k-- > 0;) {
        cpx s = M[k][d]; double den;
        for (j = k + 1; j < d; ++j) { s.re -= M[k][j].re * x[j].re - M[k][j].im * x[j].im; s.im -= M[k][j].re * x[j].im + M[k][j].im * x[j].re; }
        den = M[k][k].re * M[k][k].re + M[k][k].im * M[k][k].im;
        x[k].re = (s.re * M[k][k].re + s.im * M[k][k].im) / den; x[k].im = (s.im * M[k][k].re - s.re * M[k][k].im) / den;
    }
    return 0;
}

typedef struct { int rc; double fid, ps, ps_th, err; uint32_t flags; size_t nitems; hyq_cost cost; cpx x[DMAX]; } res_t;
static res_t run_hhl(hyq_backend *be, const prob_t *P, const hyq_hhl_options *o) {
    res_t r; hyq_observable A; hyq_alg *a; hyq_report rep; cpx Am[DMAX][DMAX], b[DMAX], xe[DMAX];
    const size_t d = (size_t)1 << P->ns; size_t i; double nx = 0.0, ip_r = 0.0, ip_i = 0.0;
    memset(&r, 0, sizeof(r)); r.rc = -99; r.fid = -1.0;
    A.nterms = P->nt; A.terms = P->t;
    dense_A(P, Am);
    if (bstate(be, P, b) != 0 || csolve(Am, b, xe, d) != 0) return r;
    for (i = 0; i < d; ++i) nx += xe[i].re * xe[i].re + xe[i].im * xe[i].im;
    r.ps_th = o->inv_scale_c * o->inv_scale_c * nx;
    a = hyq_hhl_new(&A, &P->b, o);
    if (!a) return r;
    { const hyq_request *rq; if (a->next(a->self, &rq) == HYQ_NEED_DATA) r.nitems = rq->nitems; }
    r.rc = hyq_run(a, be, NULL, &r.cost);
    if (r.rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && rep.nvalues == 1 + 2 * d) {
        r.ps = rep.values[0]; r.err = rep.error; r.flags = rep.flags;
        for (i = 0; i < d; ++i) {
            r.x[i].re = rep.values[1 + 2 * i]; r.x[i].im = rep.values[2 + 2 * i];
            ip_r += xe[i].re * r.x[i].re + xe[i].im * r.x[i].im; ip_i += xe[i].re * r.x[i].im - xe[i].im * r.x[i].re;
        }
        r.fid = (ip_r * ip_r + ip_i * ip_i) / nx;
        CHECK(rep.converged == 1 && rep.problem_size == d && rep.quantum_size == d, "report sizes / converged");
    } else if (r.rc == HYQ_OK) r.rc = -98;
    a->destroy(a->self);
    return r;
}
static void opts_for(hyq_hhl_options *o, int m, int steps, double C, uint64_t shots) {
    hyq_hhl_options_init(o);
    o->clock_qubits = m; o->trotter_steps = steps; o->evolution_time = 2.0 * PI / ldexp(1.0, m); o->inv_scale_c = C; o->shots = shots;
}

/* ------------------------------------------------------------------ Monte-Carlo depolarizing wrapper */
typedef struct {
    hyq_backend base; hyq_backend *inner; double p; uint64_t seed; int T;
    hyq_op *buf; size_t cap; double *mean; hyq_result *res; hyq_reply rep; uint64_t idc; char err[96];
} dep_t;
static int dep_run(void *self, const hyq_request *req, const hyq_reply **out) {
    dep_t *D = (dep_t *)self; size_t i, k, tot = 0, off = 0; int t;
    for (i = 0; i < req->nitems; ++i) if (req->items[i].kind != HYQ_AVERAGES) return D->inner->run(D->inner->self, req, out); /* oracle: noiseless pass-through */
    for (i = 0; i < req->nitems; ++i) tot += req->items[i].nobs;
    free(D->mean); free(D->res);
    D->mean = (double *)calloc(tot ? tot : 1, sizeof(double)); D->res = (hyq_result *)calloc(req->nitems, sizeof(hyq_result));
    if (!D->mean || !D->res) return HYQ_E_MEMORY;
    for (i = 0; i < req->nitems; ++i) {
        const hyq_item *it = &req->items[i]; const hyq_circuit *c = it->circuit;
        const int T = D->p > 0.0 ? D->T : 1; uint64_t st = D->seed ^ (0x51ED0000ULL + i); uint32_t fl = 0;
        if (c->nops * (size_t)(1 + c->nqubits) > D->cap) {
            free(D->buf); D->cap = c->nops * (size_t)(1 + c->nqubits); D->buf = (hyq_op *)malloc(D->cap * sizeof(hyq_op));
            if (!D->buf) return HYQ_E_MEMORY;
        }
        for (t = 0; t < T; ++t) {
            hyq_circuit nc; hyq_item ni = *it; hyq_request nr; const hyq_reply *rp; size_t w = 0; int rc;
            for (k = 0; k < c->nops; ++k) {
                const hyq_op *o = &c->ops[k]; uint64_t touch = 0; int32_t q;
                D->buf[w++] = *o;
                if (o->gate == HYQ_PAULI_ROT) touch = o->x | o->z;
                else { touch = 1ULL << o->q[0]; if (o->gate == HYQ_CX || o->gate == HYQ_CZ || o->gate == HYQ_SWAP || o->gate == HYQ_ECR || o->gate == HYQ_RZZ) touch |= 1ULL << o->q[1]; }
                for (q = 0; q < c->nqubits; ++q) if ((touch >> q) & 1) {
                    const double u = urand(&st), v = urand(&st); /* drawn for every p: common random numbers */
                    if (u < D->p) D->buf[w++] = mk(v < 1.0 / 3.0 ? HYQ_X : v < 2.0 / 3.0 ? HYQ_Y : HYQ_Z, q, -1, 0.0);
                }
            }
            nc = *c; nc.id = 0xDE90000000ULL + ++D->idc; nc.nops = w; nc.ops = D->buf;
            ni.circuit = &nc; nr.id = D->idc; nr.nitems = 1; nr.items = &ni;
            rc = D->inner->run(D->inner->self, &nr, &rp);
            if (rc != HYQ_OK) return rc;
            if (rp->results[0].status < 0) { D->res[i].status = rp->results[0].status; break; }
            for (k = 0; k < it->nobs; ++k) D->mean[off + k] += rp->results[0].mean[k] / T;
            fl |= rp->results[0].flags;
        }
        D->res[i].mean = D->mean + off; D->res[i].flags = D->p > 0.0 ? (fl & ~(uint32_t)HYQ_FLAG_NOISELESS) : fl;
        off += it->nobs;
    }
    D->rep.request_id = req->id; D->rep.nitems = req->nitems; D->rep.results = D->res; memset(&D->rep.cost, 0, sizeof(D->rep.cost));
    D->rep.cost.circuits = req->nitems;
    *out = &D->rep;
    return HYQ_OK;
}
static const char *dep_error(void *self) { (void)self; return "dep wrapper"; }
static void dep_destroy(void *self) { dep_t *D = (dep_t *)self; if (!D) return; free(D->buf); free(D->mean); free(D->res); free(D); }
static hyq_backend *dep_new(hyq_backend *inner, double p, int T, uint64_t seed) {
    dep_t *D = (dep_t *)calloc(1, sizeof(dep_t));
    if (!D) return NULL;
    D->inner = inner; D->p = p; D->T = T; D->seed = seed;
    D->base.abi = HYQ_ABI; D->base.self = D; D->base.run = dep_run; D->base.error = dep_error; D->base.destroy = dep_destroy; D->base.quote = NULL;
    return &D->base;
}

/* ------------------------------------------------------------------ tests */
static void test_validation(const prob_t *P) {
    hyq_observable A; hyq_hhl_options o, b; hyq_alg *a; hyq_pauli bad[2]; hyq_circuit bc; hyq_op bo[2];
    A.nterms = P->nt; A.terms = P->t;
    opts_for(&o, 2, 2, 1.0, 0);
    a = hyq_hhl_new(&A, &P->b, &o); CHECK(a != NULL, "valid construction"); if (a) a->destroy(a->self);
    CHECK(hyq_hhl_new(NULL, &P->b, &o) == NULL && hyq_hhl_new(&A, NULL, &o) == NULL && hyq_hhl_new(&A, &P->b, NULL) == NULL, "NULL args");
    b = o; b.struct_size = 8; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "struct_size");
    b = o; b.clock_qubits = 0; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "m = 0");
    b = o; b.clock_qubits = 13; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "m = 13");
    b = o; b.trotter_steps = 0; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "steps = 0");
    b = o; b.evolution_time = 0.0; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "t0 = 0");
    b = o; b.evolution_time = -1.0; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "t0 < 0");
    b = o; b.evolution_time = NAN; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "t0 NaN");
    b = o; b.evolution_time = HUGE_VAL; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "t0 Inf");
    b = o; b.inv_scale_c = 0.0; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "C = 0");
    b = o; b.inv_scale_c = NAN; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "C NaN");
    b = o; b.inv_scale_c = HUGE_VAL; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "C Inf");
    b = o; b.evolution_time = 1e308; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "overflowing 2^j t0 c0 angle");
    b = o; b.clock_qubits = 12; b.trotter_steps = 1 << 20; CHECK(hyq_hhl_new(&A, &P->b, &b) == NULL, "op budget");
    { hyq_observable E; E.nterms = 0; E.terms = P->t; CHECK(hyq_hhl_new(&E, &P->b, &o) == NULL, "nterms = 0"); }
    { hyq_observable E; bad[0] = P->t[0]; bad[1] = P->t[1]; bad[1].x = 1ULL << P->ns; E.nterms = 2; E.terms = bad; CHECK(hyq_hhl_new(&E, &P->b, &o) == NULL, "term outside n_sys"); }
    { hyq_observable E; bad[0] = P->t[0]; bad[1] = P->t[1]; bad[1].coeff = NAN; E.nterms = 2; E.terms = bad; CHECK(hyq_hhl_new(&E, &P->b, &o) == NULL, "NaN coefficient"); }
    { hyq_observable E; bad[0] = P->t[0]; bad[1] = P->t[1]; bad[0].coeff = 1e308; bad[1].x = bad[0].x; bad[1].z = bad[0].z; bad[1].coeff = 1e308; E.nterms = 2; E.terms = bad; CHECK(hyq_hhl_new(&E, &P->b, &o) == NULL, "merged coefficient overflows"); }
    bc = P->b; bc.nparams = 1; CHECK(hyq_hhl_new(&A, &bc, &o) == NULL, "b_prep nparams != 0");
    bc = P->b; bc.nqubits = 0; CHECK(hyq_hhl_new(&A, &bc, &o) == NULL, "n_sys = 0");
    bc = P->b; bc.nqubits = 5; CHECK(hyq_hhl_new(&A, &bc, &o) == NULL, "n_sys = 5");
    bo[0] = mk(HYQ_RY, P->ns, -1, 0.3); bc = P->b; bc.nops = 1; bc.ops = bo; CHECK(hyq_hhl_new(&A, &bc, &o) == NULL, "b_prep qubit out of range");
    bo[0] = mk(HYQ_RY, 0, -1, NAN); CHECK(hyq_hhl_new(&A, &bc, &o) == NULL, "b_prep non-finite angle");
    bo[0] = mk(HYQ_RY, 0, -1, 0.3); bo[0].a[0].param = 0; CHECK(hyq_hhl_new(&A, &bc, &o) == NULL, "b_prep parametric angle");
}

static void test_layout(const prob_t *P1) {
    /* n_sys = 1, m = 2, steps = 2: sorted terms I, Z (0,1), X (1,0) */
    hyq_observable A; hyq_hhl_options o; hyq_alg *a; const hyq_request *rq; const hyq_op *op; size_t i, nF = 36, nb = 2;
    const double t0 = 0.7, tau = t0 / 2, C = 0.6, c0 = P1->t[0].coeff + P1->t[3].coeff, cz = P1->t[1].coeff, cx = P1->t[2].coeff;
    A.nterms = P1->nt; A.terms = P1->t;
    hyq_hhl_options_init(&o); o.clock_qubits = 2; o.trotter_steps = 2; o.evolution_time = t0; o.inv_scale_c = C;
    a = hyq_hhl_new(&A, &P1->b, &o);
    CHECK(a != NULL, "layout: construct"); if (!a) return;
    CHECK(a->next(a->self, &rq) == HYQ_NEED_DATA && rq->nitems == 1, "layout: exact mode = 1 item");
    {
        const hyq_item *it = &rq->items[0]; const hyq_circuit *c = it->circuit; op = c->ops;
        CHECK(it->kind == HYQ_AVERAGES && it->shots == 0 && it->tail == NULL && it->fold == 1 && it->nobs == 8, "layout: AVERAGES item, 2 * 4^n_sys observables");
        CHECK(it->obs[0].terms[0].x == 0 && it->obs[0].terms[0].z == 0 && it->obs[1].terms[0].z == 8 && it->obs[1].terms[0].x == 0, "layout: obs 0 = I, obs 1 = Z_anc");
        CHECK(it->obs[6].terms[0].x == 1 && it->obs[6].terms[0].z == 1 && it->obs[7].terms[0].z == 9, "layout: obs 6 = Y_0, obs 7 = Y_0 Z_anc");
        CHECK(c->nqubits == 4 && c->nparams == 0 && c->nops == nb + nF + 8 + nF, "layout: 4 qubits, %lu ops", (unsigned long)c->nops);
        CHECK(op[0].gate == HYQ_RY && op[1].gate == HYQ_RZ, "layout: b_prep first");
        CHECK(op[2].gate == HYQ_H && op[2].q[0] == 1 && op[3].gate == HYQ_H && op[3].q[0] == 2, "layout: clock H");
        CHECK(op[4].gate == HYQ_PAULI_ROT && op[4].x == 0 && op[4].z == 1 && fabs(op[4].a[0].shift + tau * cz) < 1e-15, "layout: PAULI_ROT(Z, -tau c)");
        CHECK(op[5].gate == HYQ_PAULI_ROT && op[5].x == 0 && op[5].z == 3 && fabs(op[5].a[0].shift - tau * cz) < 1e-15, "layout: PAULI_ROT(Z_c0 Z, +tau c)");
        CHECK(op[6].x == 1 && op[6].z == 0 && op[7].x == 1 && op[7].z == 2 && fabs(op[6].a[0].shift + tau * cx) < 1e-15, "layout: X term second in slice 0");
        CHECK(op[8].x == 1 && op[10].x == 0 && op[10].z == 1, "layout: slice 1 reversed (palindromic)");
        CHECK(op[12].gate == HYQ_RZ && op[12].q[0] == 1 && fabs(op[12].a[0].shift - t0 * c0) < 1e-15, "layout: RZ(+t0 c0) on c_0");
        CHECK(op[13].gate == HYQ_PAULI_ROT && op[13].z == 1 && op[14].z == 5, "layout: clock 1 controls block 1");
        CHECK(op[29].gate == HYQ_RZ && op[29].q[0] == 2 && fabs(op[29].a[0].shift - 2.0 * t0 * c0) < 1e-15, "layout: RZ(+2 t0 c0) on c_1");
        CHECK(op[30].gate == HYQ_SWAP && op[30].q[0] == 1 && op[30].q[1] == 2 && op[31].gate == HYQ_H && op[31].q[0] == 1, "layout: QFT^dagger swap, H(c_0)");
        CHECK(op[32].gate == HYQ_RZ && op[32].q[0] == 1 && fabs(op[32].a[0].shift + PI / 4) < 1e-15 && op[34].gate == HYQ_CX && op[34].q[0] == 1 && op[34].q[1] == 2
              && fabs(op[35].a[0].shift - PI / 4) < 1e-15 && op[37].gate == HYQ_H && op[37].q[0] == 2, "layout: CP(-pi/2) decomposition");
        { /* UCR_Y: RY/CX alternate, Gray controls 1, 2, 1, 2; net angle per clock value k = theta_k */
            static const int ctl[4] = {1, 2, 1, 2}; int k, r, ok = 1;
            for (r = 0; r < 4; ++r) ok &= op[38 + 2 * r].gate == HYQ_RY && op[38 + 2 * r].q[0] == 3 && op[39 + 2 * r].gate == HYQ_CX && op[39 + 2 * r].q[0] == ctl[r] && op[39 + 2 * r].q[1] == 3;
            CHECK(ok, "layout: Gray-code UCR_Y structure");
            for (k = 0; k < 4; ++k) {
                const int ks = k <= 2 ? k : k - 4; double th = 0.0, net = 0.0;
                if (ks) { double rr = C / (2 * PI * ks / (4 * t0)); rr = rr > 1 ? 1 : rr < -1 ? -1 : rr; th = 2 * asin(rr); }
                for (r = 0; r < 4; ++r) net += (popc((uint64_t)k & (uint64_t)(r ^ (r >> 1))) & 1 ? -1 : 1) * op[38 + 2 * r].a[0].shift;
                CHECK(fabs(net - th) < 1e-12, "layout: UCR_Y angle k = %d: %.15f vs %.15f", k, net, th);
            }
        }
        for (i = 0; i < nF; ++i) {
            const hyq_op *f = &op[nb + i], *g = &op[nb + nF + 8 + nF - 1 - i];
            const int neg = f->gate == HYQ_RZ || f->gate == HYQ_PAULI_ROT;
            if (f->gate != g->gate || f->q[0] != g->q[0] || f->x != g->x || f->z != g->z || (neg ? g->a[0].shift != -f->a[0].shift : g->a[0].shift != f->a[0].shift)) break;
        }
        CHECK(i == nF, "layout: uncompute is the exact adjoint of QPE (mismatch at %lu)", (unsigned long)i);
    }
    a->destroy(a->self);
    o.shots = 4000;
    a = hyq_hhl_new(&A, &P1->b, &o);
    CHECK(a != NULL, "layout shots: construct"); if (!a) return;
    CHECK(a->next(a->self, &rq) == HYQ_NEED_DATA && rq->nitems == 3, "layout: shots mode = 3^n_sys items");
    {
        const hyq_item *it = rq->items; int ok = 1;
        for (i = 0; i < 3; ++i) ok &= it[i].kind == HYQ_COUNTS && it[i].shots == 4000 && it[i].circuit == it[0].circuit && it[i].fold == 1;
        CHECK(ok, "layout: adjacent COUNTS items share the body");
        CHECK(it[0].tail && it[0].tail->nops == 1 && it[0].tail->ops[0].gate == HYQ_H && it[0].tail->nqubits == 4, "layout: X tail = H");
        CHECK(it[1].tail && it[1].tail->nops == 2 && it[1].tail->ops[0].gate == HYQ_SDG && it[1].tail->ops[1].gate == HYQ_H, "layout: Y tail = SDG, H");
        CHECK(it[2].tail == NULL, "layout: Z setting has no tail");
        CHECK(it[0].tail->id != it[1].tail->id && it[0].tail->id != it[0].circuit->id, "layout: distinct circuit ids");
    }
    a->destroy(a->self);
}

static hyq_alg *fresh(const prob_t *P, uint64_t shots, const hyq_request **rq) {
    hyq_observable A; hyq_hhl_options o; hyq_alg *a;
    A.nterms = P->nt; A.terms = P->t;
    opts_for(&o, 2, 2, 1.0, shots);
    a = hyq_hhl_new(&A, &P->b, &o);
    if (a && a->next(a->self, rq) != HYQ_NEED_DATA) { a->destroy(a->self); a = NULL; }
    return a;
}
static void test_faults(const prob_t *P1) {
    const hyq_request *rq; hyq_alg *a; hyq_reply rp; hyq_result res[3]; double mean[8]; hyq_report rep; int i;
    uint64_t keys[3][2], cnt[3][2];
    /* exact mode */
    for (i = 0; i < 8; ++i) mean[i] = 0.1;
    a = fresh(P1, 0, &rq); CHECK(a != NULL, "faults: construct");
    if (!a) return;
    CHECK(a->report(a->self, &rep) == HYQ_E_ARG, "report before data -> E_ARG");
    memset(res, 0, sizeof(res)); res[0].status = HYQ_E_BACKEND; res[0].mean = NULL;
    rp.request_id = rq->id; rp.nitems = 1; rp.results = res; memset(&rp.cost, 0, sizeof(rp.cost));
    CHECK(a->feed(a->self, &rp) == HYQ_E_BACKEND, "status < 0 propagates before payload");
    CHECK(a->next(a->self, &rq) == HYQ_E_BACKEND && a->report(a->self, &rep) == HYQ_E_BACKEND, "failure is sticky");
    a->destroy(a->self);
    a = fresh(P1, 0, &rq); memset(res, 0, sizeof(res)); rp.request_id = rq->id; rp.results = res;
    CHECK(a->feed(a->self, &rp) == HYQ_E_BACKEND, "status OK, mean NULL -> E_BACKEND"); a->destroy(a->self);
    a = fresh(P1, 0, &rq); memset(res, 0, sizeof(res)); res[0].mean = mean; mean[5] = NAN; rp.request_id = rq->id;
    CHECK(a->feed(a->self, &rp) == HYQ_E_NUMERIC, "non-finite mean -> E_NUMERIC"); a->destroy(a->self); mean[5] = 0.1;
    a = fresh(P1, 0, &rq); mean[1] = 1.0; rp.request_id = rq->id;
    CHECK(a->feed(a->self, &rp) == HYQ_E_NUMERIC, "p_succ = 0 -> E_NUMERIC"); a->destroy(a->self); mean[1] = 0.1;
    a = fresh(P1, 0, &rq); rp.request_id = rq->id + 1;
    CHECK(a->feed(a->self, &rp) == HYQ_E_ARG, "wrong request id -> E_ARG"); a->destroy(a->self);
    a = fresh(P1, 0, &rq); rp.request_id = rq->id; rp.nitems = 2;
    CHECK(a->feed(a->self, &rp) == HYQ_E_ARG, "item count mismatch -> E_ARG"); a->destroy(a->self); rp.nitems = 1;
    a = fresh(P1, 0, &rq); rp.request_id = rq->id;
    CHECK(a->feed(a->self, &rp) == HYQ_DONE && a->feed(a->self, &rp) == HYQ_E_ARG, "feed without outstanding request -> E_ARG"); a->destroy(a->self);
    { hyq_alg *b = fresh(P1, 0, &rq); if (b) { CHECK(b->error(NULL) != NULL, "error(NULL) is safe"); b->destroy(b->self); } }
    /* COUNTS mode: 3 settings, 4 qubits (anc = bit 3), shots = 100 */
    {
        int w;
        for (w = 0; w < 10; ++w) {
            int expect, j;
            for (j = 0; j < 3; ++j) { keys[j][0] = 0x8; keys[j][1] = 0x9; cnt[j][0] = 60; cnt[j][1] = 40; }
            memset(res, 0, sizeof(res));
            for (j = 0; j < 3; ++j) { res[j].nkeys = 2; res[j].keys = keys[j]; res[j].counts = cnt[j]; }
            switch (w) {
            case 0: res[1].nkeys = 0; expect = HYQ_E_BACKEND; break;
            case 1: res[1].keys = NULL; expect = HYQ_E_BACKEND; break;
            case 2: res[1].counts = NULL; expect = HYQ_E_BACKEND; break;
            case 3: keys[2][1] = 0x10; expect = HYQ_E_BACKEND; break;
            case 4: cnt[0][0] = UINT64_MAX; cnt[0][1] = 2; expect = HYQ_E_BACKEND; break;
            case 5: cnt[0][0] = 50; expect = HYQ_E_BACKEND; break;
            case 6: keys[1][0] = 0x0; keys[1][1] = 0x1; expect = HYQ_E_NUMERIC; break;
            case 7: res[0].nkeys = 0; res[2].status = HYQ_E_BUDGET; expect = HYQ_E_BUDGET; break;
            case 8: cnt[0][0] = 70; expect = HYQ_E_BACKEND; break; /* sum 110 > shots */
            default: keys[0][0] = 0x0; cnt[0][0] = 60; expect = HYQ_DONE; break; /* setting 0: 40 of 100 survive */
            }
            a = fresh(P1, 100, &rq);
            if (!a) { CHECK(0, "faults: construct counts"); continue; }
            rp.request_id = rq->id; rp.nitems = 3; rp.results = res;
            j = a->feed(a->self, &rp);
            CHECK(j == expect, "COUNTS case %d: got %d expected %d", w, j, expect);
            if (expect == HYQ_DONE && j == HYQ_DONE) {
                CHECK(a->report(a->self, &rep) == HYQ_OK && fabs(rep.values[0] - (40.0 + 100.0 + 100.0) / 300.0) < 1e-15, "COUNTS p_succ = surviving fraction");
                /* survivors: setting X: key 9 only (sys bit 1) -> <X> = -1; Y: 60 x bit0, 40 x bit1 -> 0.2; Z: 0.2 */
                CHECK(rep.error >= 0.0 && isfinite(rep.error), "COUNTS report error finite");
            }
            a->destroy(a->self);
        }
    }
}

static void gate(hyq_backend *be, const char *name, const prob_t *P, int m, int steps, double C, uint64_t shots, double ps_tol) {
    hyq_hhl_options o; res_t r;
    opts_for(&o, m, steps, C, shots);
    r = run_hhl(be, P, &o);
    printf("hhl %-26s n_tot=%d m=%d steps=%-3d shots=%-5lu: fidelity %.6f  p_succ %.6f (theory %.6f)  error %.3e  items %lu\n",
           name, P->ns + m + 1, m, steps, (unsigned long)shots, r.fid, r.ps, r.ps_th, r.err, (unsigned long)r.nitems);
    CHECK(r.rc == HYQ_OK, "%s: rc %d", name, r.rc);
    CHECK(r.fid >= 0.96, "%s m=%d shots=%lu: fidelity %.6f >= 0.96", name, m, (unsigned long)shots, r.fid);
    if (!shots) {
        CHECK((r.flags & HYQ_FLAG_EXACT) != 0, "%s: exact flag", name);
        CHECK(fabs(r.ps - r.ps_th) <= ps_tol * r.ps_th, "%s: p_succ %.6f vs theory %.6f (tol %.0e rel)", name, r.ps, r.ps_th, ps_tol);
    } else {
        CHECK((r.flags & (HYQ_FLAG_EXACT | HYQ_FLAG_SYNTHETIC_SHOTS)) == 0, "%s: real shots, no EXACT / SYNTHETIC flags (0x%x)", name, r.flags);
        /* 5% Trotter/QPE allowance + 4 binomial standard errors over all nitems * shots draws */
        CHECK(fabs(r.ps - r.ps_th) <= 0.05 * r.ps_th + 4.0 * sqrt(r.ps_th * (1.0 - r.ps_th) / ((double)r.nitems * (double)shots)), "%s: shot p_succ %.4f vs theory %.4f", name, r.ps, r.ps_th);
    }
}

/* ------------------------------------------------------------------ re-strike 1 (r008 03_polemos fail b64e21a) */
static int run_vals(hyq_backend *be, const prob_t *P, const hyq_hhl_options *o, double *v, size_t *nv) {
    hyq_observable A; hyq_alg *a; hyq_report rep; size_t i; int rc;
    A.nterms = P->nt; A.terms = P->t;
    a = hyq_hhl_new(&A, &P->b, o);
    if (!a) return -99;
    rc = hyq_run(a, be, NULL, NULL);
    if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) { *nv = rep.nvalues; for (i = 0; i < rep.nvalues; ++i) v[i] = rep.values[i]; }
    else if (rc == HYQ_OK) rc = -98;
    a->destroy(a->self);
    return rc;
}
static double vfid(const double *u, const double *v, size_t d) { /* |<u|v>|^2 / (|u|^2 |v|^2) on interleaved vectors */
    double r = 0, im = 0, nu = 0, nv = 0; size_t i;
    for (i = 0; i < d; ++i) {
        r += u[2 * i] * v[2 * i] + u[2 * i + 1] * v[2 * i + 1]; im += u[2 * i] * v[2 * i + 1] - u[2 * i + 1] * v[2 * i];
        nu += u[2 * i] * u[2 * i] + u[2 * i + 1] * u[2 * i + 1]; nv += v[2 * i] * v[2 * i] + v[2 * i + 1] * v[2 * i + 1];
    }
    return (r * r + im * im) / (nu * nv);
}
static hyq_alg *crafted(const prob_t *P2, const hyq_request **rq) {
    hyq_observable A; hyq_hhl_options o; hyq_alg *a;
    A.nterms = P2->nt; A.terms = P2->t; opts_for(&o, 2, 2, 1.0, 0);
    a = hyq_hhl_new(&A, &P2->b, &o);
    if (a && a->next(a->self, rq) != HYQ_NEED_DATA) { a->destroy(a->self); a = NULL; }
    return a;
}
static void test_restrike1(hyq_backend *be, const prob_t *s2) {
    hyq_hhl_options o; const hyq_request *rq; hyq_alg *a; hyq_reply rp; hyq_result res; hyq_report rep; int w; size_t i;
    memset(&rp, 0, sizeof(rp)); rp.nitems = 1; rp.results = &res;
    { /* #1 Trap #30, subnormal off-diagonals: R[0,1] = mu + i mu (mu = DBL_TRUE_MIN) on PSD rho; the true answer ignores them */
        const double r4 = ldexp(1.0, -1072);
        for (w = 0; w < 2; ++w) {
            double mean[32], rP[16], vt[8], lt; memset(rP, 0, sizeof(rP)); memset(vt, 0, sizeof(vt)); memset(mean, 0, sizeof(mean));
            rP[0] = 1.0; rP[2] = 0.10; rP[6] = 0.10; rP[1] = r4; rP[5] = -r4;
            if (w == 0) { double a0; rP[4] = 0.10; rP[8] = -0.10; rP[12] = -0.80; lt = 0.5 * (0.55 + sqrt(0.45 * 0.45 + 0.01)); a0 = 0.05 / (lt - 0.05); vt[0] = a0; vt[4] = 1.0; }
            else { rP[4] = -0.30; rP[8] = 0.30; rP[12] = -0.80; lt = 0.60; vt[2] = 1.0; }
            mean[0] = 1.0; for (i = 1; i < 16; ++i) mean[2 * i] = rP[i];
            a = crafted(s2, &rq); if (!a) { CHECK(0, "crafted construct"); continue; }
            memset(&res, 0, sizeof(res)); res.mean = mean; rp.request_id = rq->id;
            CHECK(a->feed(a->self, &rp) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK && vfid(vt, rep.values + 1, 4) >= 1.0 - 1e-12 && fabs(rep.error - (1.0 - lt)) < 1e-12,
                  "subnormal off-diagonal rho_%d: leading vector and error exact", w + 1);
            a->destroy(a->self);
        }
    }
    { /* #1 Trap #30, near DBL_MAX: R(S) = I/4 + S H with cross-gaps above DBL_MAX; S = 1 and S = 1e308 give the same vector */
        double v[2][8]; int ok = 1;
        for (w = 0; w < 2; ++w) {
            const double S = w ? 1e308 : 1.0; double mean[32]; memset(mean, 0, sizeof(mean));
            mean[0] = 1.0; mean[4] = mean[20] = mean[18] = mean[26] = mean[24] = 1.76 * S; mean[6] = 0.32 * S;
            a = crafted(s2, &rq); if (!a) { ok = 0; break; }
            memset(&res, 0, sizeof(res)); res.mean = mean; rp.request_id = rq->id;
            if (a->feed(a->self, &rp) != HYQ_DONE || a->report(a->self, &rep) != HYQ_OK) ok = 0;
            else memcpy(v[w], rep.values + 1, 8 * sizeof(double));
            a->destroy(a->self);
        }
        CHECK(ok && vfid(v[0], v[1], 4) >= 1.0 - 1e-10, "Jacobi scale invariance R(1) vs R(1e308): fidelity %.12f", ok ? vfid(v[0], v[1], 4) : 0.0);
    }
    { /* #2 dimensionless scale invariance: (s A, s C, t0 / s) builds identical circuits => identical values */
        static const double sc[3] = {1.0, 5e-308, 7e307}; double v0[1 + 2 * DMAX], v[1 + 2 * DMAX]; size_t n0 = 0, n = 0; prob_t P;
        for (w = 0; w < 3; ++w) {
            int rc; memset(&P, 0, sizeof(P)); P.ns = 1; add(&P, 0, 0, 1.5 * sc[w]); add(&P, 0, 1, 0.5 * sc[w]); bprep(&P);
            opts_for(&o, 2, 2, sc[w], 0); o.evolution_time /= sc[w];
            rc = run_vals(be, &P, &o, w ? v : v0, w ? &n : &n0);
            CHECK(rc == HYQ_OK && (w == 0 || (n == n0 && fabs(v[0] - v0[0]) < 1e-12 && vfid(v + 1, v0 + 1, 2) >= 1.0 - 1e-12)),
                  "scale %.0e: rc %d, p_succ %.15f vs %.15f", sc[w], rc, w ? v[0] : v0[0], v0[0]);
        }
    }
    { /* #3 identity-only A with m = 12 and trotter_steps = INT32_MAX constructs without spinning over empty slices */
        hyq_pauli id; hyq_observable A; hyq_op h = mk(HYQ_H, 0, -1, 0.0); hyq_circuit b;
        id.x = 0; id.z = 0; id.coeff = 2.5; A.nterms = 1; A.terms = &id; b.id = 77; b.nqubits = 1; b.nparams = 0; b.nops = 1; b.ops = &h;
        hyq_hhl_options_init(&o); o.clock_qubits = 12; o.trotter_steps = 2147483647;
        a = hyq_hhl_new(&A, &b, &o); CHECK(a != NULL, "identity-only A, m = 12, steps = INT32_MAX constructs"); if (a) a->destroy(a->self);
    }
    { /* #4 coverage: m = 1 (A = I: x = b, p_succ = C^2) */
        prob_t P; res_t r; memset(&P, 0, sizeof(P)); P.ns = 1; add(&P, 0, 0, 1.0); bprep(&P);
        opts_for(&o, 1, 1, 0.5, 0); r = run_hhl(be, &P, &o);
        printf("hhl m=1, A = I                 : fidelity %.15f  p_succ %.15f (theory %.15f)\n", r.fid, r.ps, r.ps_th);
        CHECK(r.rc == HYQ_OK && r.fid >= 1.0 - 1e-12 && fabs(r.ps - 0.25) < 1e-12, "m = 1 exact");
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(11);
    prob_t s1, i1, s2, i2, s3, i3, cm, og;
    hyq_hhl_options o;
    if (!be) { printf("FAIL: hyq_ref_statevector_new\n"); return 1; }
    prob1(&s1, 1.5, 0.5, 0.7);                       /* SPD {2, 1} */
    prob1(&i1, 0.5, 1.5, 0.7);                       /* indefinite {2, -1} */
    prob2(&s2, 2.5, 0.0, 0.5, 1.0, 0.6, 1.1);        /* SPD {4, 1, 2, 3} */
    prob2(&i2, 0.25, 0.25, 1.75, 0.75, 0.6, 1.1);    /* indefinite {3, -2, 1, -1} */
    prob2(&s3, 4.25, 0.25, 1.75, 0.75, 0.5, 0.9);    /* SPD {7, 2, 5, 3} */
    prob2(&i3, 0.5, 0.0, 4.0, 1.5, 0.5, 0.9);        /* indefinite {6, -5, 3, -2} */
    prob2(&cm, 2.5, 0.0, 0.5, 1.0, 0.0, 0.0);        /* commuting (all-Z) SPD {4, 1, 2, 3} */
    prob1(&og, 2.0, 0.7, 0.4);                       /* off-grid SPD {2.7, 1.3} */
    hyq_hhl_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.clock_qubits == 4 && o.trotter_steps == 4 && o.evolution_time == 1.0 && o.inv_scale_c == 0.1 && o.shots == 0 && o.seed == 1, "options_init defaults");
    test_validation(&s2);
    test_layout(&s1);
    test_faults(&s1);
    { /* commuting A: Trotter exact and eigenvalues on the grid => HHL exact */
        res_t r; opts_for(&o, 3, 1, 1.0, 0); r = run_hhl(be, &cm, &o);
        printf("hhl commuting exact            : fidelity %.15f  p_succ %.15f (theory %.15f)  error %.3e\n", r.fid, r.ps, r.ps_th, r.err);
        CHECK(r.rc == HYQ_OK && r.fid >= 1.0 - 1e-9 && fabs(r.ps - r.ps_th) <= 1e-9 && r.err <= 1e-9, "commuting on-grid HHL is exact");
    }
    /* kill gate: 4-7 qubits, SPD and indefinite, c0 != 0, exact and 4000-shot COUNTS */
    gate(be, "1Q SPD {1,2}", &s1, 2, 8, 1.0, 0, 1e-2);
    gate(be, "1Q SPD {1,2}", &s1, 2, 8, 1.0, 4000, 0);
    gate(be, "1Q indefinite {-1,2}", &i1, 2, 8, 1.0, 0, 1e-2);
    gate(be, "1Q indefinite {-1,2}", &i1, 2, 8, 1.0, 4000, 0);
    gate(be, "2Q SPD {1,2,3,4}", &s2, 3, 8, 1.0, 0, 2e-2);
    gate(be, "2Q SPD {1,2,3,4}", &s2, 3, 8, 1.0, 4000, 0);
    gate(be, "2Q indefinite {-2,-1,1,3}", &i2, 3, 8, 1.0, 0, 2e-2);
    gate(be, "2Q indefinite {-2,-1,1,3}", &i2, 3, 8, 1.0, 4000, 0);
    gate(be, "2Q SPD {2,3,5,7}", &s3, 4, 16, 2.0, 0, 2e-2);
    gate(be, "2Q SPD {2,3,5,7}", &s3, 4, 16, 2.0, 4000, 0);
    gate(be, "2Q indefinite {-5,-2,3,6}", &i3, 4, 16, 2.0, 0, 2e-2);
    gate(be, "2Q indefinite {-5,-2,3,6}", &i3, 4, 16, 2.0, 4000, 0);
    { /* diagnostic: off-grid eigenvalues (QPE leakage), reported, not gated */
        int m; for (m = 2; m <= 5; ++m) {
            res_t r; opts_for(&o, m, 8, 1.0, 0); r = run_hhl(be, &og, &o);
            printf("hhl off-grid {1.3,2.7} m=%d     : fidelity %.6f  p_succ %.6f (theory %.6f)  error %.3e\n", m, r.fid, r.ps, r.ps_th, r.err);
            CHECK(r.rc == HYQ_OK, "off-grid m=%d runs", m);
        }
    }
    test_restrike1(be, &s2);
    { /* coverage: n_sys = 3 (8Q) and 4 (9Q), eigenvalues 1..7 on the m = 4 grid */
        static const double d3[3] = {0.5, 1.0, 1.5}, f3[3] = {0.6, 0.9, 1.2}, d4[4] = {0.5, 0.5, 1.0, 1.0}, f4[4] = {0.5, 0.8, 1.1, 0.7};
        prob_t n3, n4;
        probN(&n3, 3, 4.0, d3, f3); probN(&n4, 4, 4.0, d4, f4);
        gate(be, "3Q SPD {1..7}", &n3, 4, 16, 1.0, 0, 2e-2);
        gate(be, "3Q SPD {1..7}", &n3, 4, 16, 1.0, 4000, 0);
        gate(be, "4Q SPD {1..7}", &n4, 4, 16, 1.0, 0, 2e-2);
    }
    { /* off-grid {1.3, 2.7} with t0 FIXED at pi/4 (grid spacing 8/2^m shrinks as m grows): reported, fidelity gated at m = 6 */
        int m; double f6 = 0.0;
        for (m = 3; m <= 6; ++m) {
            res_t r; opts_for(&o, m, 8, 1.0, 0); o.evolution_time = 3.14159265358979323846 / 4.0; r = run_hhl(be, &og, &o);
            printf("hhl off-grid {1.3,2.7} t0=pi/4 m=%d: fidelity %.6f  p_succ %.6f (theory %.6f)  error %.3e\n", m, r.fid, r.ps, r.ps_th, r.err);
            CHECK(r.rc == HYQ_OK, "off-grid fixed t0 m=%d runs", m);
            if (m == 6) f6 = r.fid;
        }
        CHECK(f6 >= 0.99, "off-grid fixed t0: fidelity at m = 6 %.6f >= 0.99", f6);
    }
    { /* depolarizing sweep: Monte-Carlo Pauli trajectories, common random numbers; touches = qubit-gate incidences */
        static const double ps[6] = {0.0, 1e-5, 3e-5, 1e-4, 3e-4, 1e-3}; double fid[6], ref, touches = 0.0; int w, mono = 1;
        res_t r0; opts_for(&o, 3, 8, 1.0, 0); r0 = run_hhl(be, &s2, &o); ref = r0.fid;
        {
            hyq_observable A; hyq_alg *a; const hyq_request *rq; size_t k;
            A.nterms = s2.nt; A.terms = s2.t; a = hyq_hhl_new(&A, &s2.b, &o);
            if (a && a->next(a->self, &rq) == HYQ_NEED_DATA)
                for (k = 0; k < rq->items[0].circuit->nops; ++k) {
                    const hyq_op *op = &rq->items[0].circuit->ops[k];
                    touches += op->gate == HYQ_PAULI_ROT ? popc(op->x | op->z) : (op->gate == HYQ_CX || op->gate == HYQ_SWAP) ? 2 : 1;
                }
            if (a) a->destroy(a->self);
        }
        for (w = 0; w < 6; ++w) {
            hyq_backend *db = dep_new(be, ps[w], 200, 0xD0D0ULL); res_t r;
            r = run_hhl(db, &s2, &o); fid[w] = r.fid;
            printf("hhl depolarizing p=%.0e (%.2f err/trajectory): fidelity %.6f  p_succ %.6f  error %.3e  flags 0x%x\n", ps[w], ps[w] * touches, r.fid, r.ps, r.err, r.flags);
            CHECK(r.rc == HYQ_OK, "noise p=%.0e runs", ps[w]);
            if (w > 0) { mono &= fid[w] < fid[w - 1]; CHECK((r.flags & HYQ_FLAG_NOISELESS) == 0, "noisy run is not flagged noiseless"); }
            db->destroy(db->self);
        }
        printf("hhl depolarizing: body has %.0f qubit-gate touches (2Q-SPD, n_tot = 6, m = 3, steps = 8)\n", touches);
        CHECK(fabs(fid[0] - ref) < 1e-12, "p = 0 wrapper reproduces the noiseless fidelity");
        CHECK(mono, "fidelity decays monotonically with the depolarizing rate");
    }
    be->destroy(be->self);
    printf("hhl checks: %ld, failures: %d\n", g_checks, g_fail);
    printf("R008 KILL GATE: %s\n", g_fail ? "FAIL" : "PASS");
    return g_fail ? 1 : 0;
}
