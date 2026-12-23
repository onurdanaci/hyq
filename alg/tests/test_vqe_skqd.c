/* alg/tests/test_vqe_skqd.c - r006 kill gate for hyq_vqe and hyq_skqd (pure C99, self-contained Jordan-Wigner,
   reference statevector backend). */
#include "hyq/alg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
static long g_checks = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rs = 0x0123456789abcdefULL;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

/* ------------------------------------------------------------------ Pauli algebra in X^x Z^z form */
typedef struct { uint64_t x, z; double re, im; } xz_t;
typedef struct { size_t n, cap; xz_t *t; } op_t;
static void op_push(op_t *o, uint64_t x, uint64_t z, double re, double im) {
    size_t i;
    for (i = 0; i < o->n; ++i) if (o->t[i].x == x && o->t[i].z == z) { o->t[i].re += re; o->t[i].im += im; return; }
    if (o->n == o->cap) { o->cap = o->cap ? 2 * o->cap : 16; o->t = (xz_t *)realloc(o->t, o->cap * sizeof(xz_t)); }
    o->t[o->n].x = x; o->t[o->n].z = z; o->t[o->n].re = re; o->t[o->n].im = im; ++o->n;
}
static void op_free(op_t *o) { free(o->t); o->t = NULL; o->n = o->cap = 0; }
/* out += s * a * b  (complex scalar s) */
static void op_mul_acc(op_t *out, const op_t *a, const op_t *b, double sre, double sim) {
    size_t i, j;
    for (i = 0; i < a->n; ++i) for (j = 0; j < b->n; ++j) {
        const xz_t *p = &a->t[i], *q = &b->t[j];
        const double sg = (popc(p->z & q->x) & 1) ? -1.0 : 1.0; /* Z^z1 X^x2 = (-1)^popc(z1 & x2) X^x2 Z^z1 */
        const double cr = p->re * q->re - p->im * q->im, ci = p->re * q->im + p->im * q->re;
        op_push(out, p->x ^ q->x, p->z ^ q->z, sg * (sre * cr - sim * ci), sg * (sre * ci + sim * cr));
    }
}
/* Jordan-Wigner a_p^dag (dag = 1) or a_p: (1/2) X^e Z^m +- (1/2) X^e Z^(m|e), |1> = occupied */
static op_t jw(int p, int dag) {
    op_t o; const uint64_t e = 1ULL << p, m = e - 1ULL;
    memset(&o, 0, sizeof(o));
    op_push(&o, e, m, 0.5, 0.0);
    op_push(&o, e, m | e, dag ? 0.5 : -0.5, 0.0);
    return o;
}
/* H += (cre + i cim) a_p^dag a_q + h.c. (p != q), or c n_p (p == q, real c) */
static void add_hop(op_t *H, int p, int q, double cre, double cim) {
    op_t ap = jw(p, 1), aq = jw(q, 0);
    op_mul_acc(H, &ap, &aq, cre, cim);
    op_free(&ap); op_free(&aq);
    if (p != q) { op_t aq2 = jw(q, 1), ap2 = jw(p, 0); op_mul_acc(H, &aq2, &ap2, cre, -cim); op_free(&aq2); op_free(&ap2); }
}
/* H += U n_p n_q */
static void add_nn(op_t *H, int p, int q, double U) {
    op_t np = {0, 0, NULL}, nq = {0, 0, NULL}, a, b;
    a = jw(p, 1); b = jw(p, 0); op_mul_acc(&np, &a, &b, 1.0, 0.0); op_free(&a); op_free(&b);
    a = jw(q, 1); b = jw(q, 0); op_mul_acc(&nq, &a, &b, 1.0, 0.0); op_free(&a); op_free(&b);
    op_mul_acc(H, &np, &nq, U, 0.0);
    op_free(&np); op_free(&nq);
}
/* to the ABI's (x, z) Pauli form with Y: X^x Z^z = (-i)^popc(x&z) P_(x,z); coefficients must be real */
static size_t to_paulis(const op_t *H, hyq_pauli *out, double *max_im) {
    size_t i, n = 0;
    *max_im = 0.0;
    for (i = 0; i < H->n; ++i) {
        const int ny = popc(H->t[i].x & H->t[i].z) & 3;
        double re = H->t[i].re, im = H->t[i].im, r2, i2;
        /* multiply by (-i)^ny */
        switch (ny) { case 0: r2 = re; i2 = im; break; case 1: r2 = im; i2 = -re; break; case 2: r2 = -re; i2 = -im; break; default: r2 = -im; i2 = re; }
        if (fabs(i2) > *max_im) *max_im = fabs(i2);
        if (fabs(r2) < 1e-14) continue;
        out[n].x = H->t[i].x; out[n].z = H->t[i].z; out[n].coeff = r2; ++n;
    }
    return n;
}

/* ------------------------------------------------------------------ independent reference eigensolver */
/* <a| op |b> from the X^x Z^z form: X^x Z^z |b> = (-1)^popc(z & b) |b ^ x> */
static void apply_sub(const op_t *H, const uint64_t *S, size_t n, const double *xr, const double *xi, double *yr, double *yi) {
    size_t j, t;
    for (j = 0; j < n; ++j) { yr[j] = 0.0; yi[j] = 0.0; }
    for (j = 0; j < n; ++j) for (t = 0; t < H->n; ++t) {
        const uint64_t a = S[j] ^ H->t[t].x; size_t lo = 0, hi = n;
        double sg, cr, ci;
        while (lo < hi) { size_t mid = (lo + hi) / 2; if (S[mid] < a) lo = mid + 1; else hi = mid; }
        if (lo >= n || S[lo] != a) continue;
        sg = (popc(H->t[t].z & S[j]) & 1) ? -1.0 : 1.0;
        cr = sg * H->t[t].re; ci = sg * H->t[t].im;
        yr[lo] += cr * xr[j] - ci * xi[j]; yi[lo] += cr * xi[j] + ci * xr[j];
    }
}
static double jacobi_min_ref(double *A, size_t n) { /* eigenvalue only, symmetric */
    size_t p, q, k, i; int sw; double mn;
    for (sw = 0; sw < 80; ++sw) {
        double off = 0.0;
        for (p = 0; p < n; ++p) for (q = p + 1; q < n; ++q) off += A[p * n + q] * A[p * n + q];
        if (off < 1e-30) break;
        for (p = 0; p < n; ++p) for (q = p + 1; q < n; ++q) {
            double apq = A[p * n + q], th, t, c, s;
            if (apq == 0.0) continue;
            th = (A[q * n + q] - A[p * n + p]) / (2 * apq); t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1)); c = 1 / sqrt(t * t + 1); s = t * c;
            for (k = 0; k < n; ++k) { double a = A[k * n + p], b = A[k * n + q]; A[k * n + p] = c * a - s * b; A[k * n + q] = s * a + c * b; }
            for (k = 0; k < n; ++k) { double a = A[p * n + k], b = A[q * n + k]; A[p * n + k] = c * a - s * b; A[q * n + k] = s * a + c * b; }
        }
    }
    for (mn = A[0], i = 1; i < n; ++i) if (A[i * n + i] < mn) mn = A[i * n + i];
    return mn;
}
/* ground energy of op projected onto span(S): Lanczos (full reorthogonalization, up to n steps) + Jacobi on T */
static double ground_sub(const op_t *H, const uint64_t *S, size_t n) {
    const size_t m = n < 300 ? n : 300;
    double *Qr = (double *)calloc(m * n, sizeof(double)), *Qi = (double *)calloc(m * n, sizeof(double));
    double *wr = (double *)malloc(n * sizeof(double)), *wi = (double *)malloc(n * sizeof(double));
    double *T = (double *)calloc(m * m, sizeof(double)), e, nr = 0.0; size_t k, i, l, used = 0; int pass;
    for (i = 0; i < n; ++i) { Qr[i] = urand() - 0.5; Qi[i] = urand() - 0.5; nr += Qr[i] * Qr[i] + Qi[i] * Qi[i]; }
    nr = sqrt(nr); for (i = 0; i < n; ++i) { Qr[i] /= nr; Qi[i] /= nr; }
    for (k = 0; k < m; ++k) {
        double a = 0.0, b = 0.0;
        apply_sub(H, S, n, Qr + k * n, Qi + k * n, wr, wi);
        for (i = 0; i < n; ++i) a += Qr[k * n + i] * wr[i] + Qi[k * n + i] * wi[i];
        T[k * m + k] = a; used = k + 1;
        for (pass = 0; pass < 2; ++pass) for (l = 0; l <= k; ++l) {
            double cr = 0.0, ci = 0.0;
            for (i = 0; i < n; ++i) { cr += Qr[l * n + i] * wr[i] + Qi[l * n + i] * wi[i]; ci += Qr[l * n + i] * wi[i] - Qi[l * n + i] * wr[i]; }
            for (i = 0; i < n; ++i) { wr[i] -= cr * Qr[l * n + i] - ci * Qi[l * n + i]; wi[i] -= cr * Qi[l * n + i] + ci * Qr[l * n + i]; }
        }
        for (i = 0; i < n; ++i) b += wr[i] * wr[i] + wi[i] * wi[i];
        b = sqrt(b);
        if (k + 1 == m || b < 1e-10) break;
        T[k * m + k + 1] = T[(k + 1) * m + k] = b;
        for (i = 0; i < n; ++i) { Qr[(k + 1) * n + i] = wr[i] / b; Qi[(k + 1) * n + i] = wi[i] / b; }
    }
    {
        double *Tu = (double *)malloc(used * used * sizeof(double)); size_t r, c;
        for (r = 0; r < used; ++r) for (c = 0; c < used; ++c) Tu[r * used + c] = T[r * m + c];
        e = jacobi_min_ref(Tu, used); free(Tu);
    }
    free(Qr); free(Qi); free(wr); free(wi); free(T);
    return e;
}
static size_t sector(int nq, uint64_t mup, int nup, uint64_t mdn, int ndn, uint64_t *S) {
    uint64_t b; size_t n = 0;
    for (b = 0; b < (1ULL << nq); ++b) if (popc(b & mup) == nup && popc(b & mdn) == ndn) S[n++] = b;
    return n;
}

/* ------------------------------------------------------------------ fault-injecting backend */
typedef struct { hyq_backend base; hyq_backend *inner; int mode; hyq_result res[64]; hyq_reply rep; } fault_t;
static int fault_run(void *self, const hyq_request *req, const hyq_reply **out) {
    fault_t *f = (fault_t *)self; const hyq_reply *ir; int s = f->inner->run(f->inner->self, req, &ir); size_t i;
    if (s < 0) return s;
    if (ir->nitems > 64) return HYQ_E_BACKEND;
    f->rep = *ir;
    for (i = 0; i < ir->nitems; ++i) f->res[i] = ir->results[i];
    if (f->mode == 1) { f->res[0].status = HYQ_E_BACKEND; f->res[0].mean = NULL; f->res[0].var = NULL; f->res[0].keys = NULL; f->res[0].counts = NULL; f->res[0].nkeys = 0; }
    if (f->mode == 2) f->rep.request_id += 1;
    f->rep.results = f->res;
    *out = &f->rep;
    return HYQ_OK;
}
static const char *fault_error(void *self) { (void)self; return "fault"; }
static void fault_destroy(void *self) { (void)self; }
static fault_t *fault_make(fault_t *f, hyq_backend *inner, int mode) {
    memset(f, 0, sizeof(*f)); f->base.abi = HYQ_ABI; f->base.self = f; f->base.run = fault_run; f->base.error = fault_error; f->base.destroy = fault_destroy;
    f->inner = inner; f->mode = mode; return f;
}
/* drive one next / run / feed by hand (hyq_run pre-screens item status itself) */
static int drive_once(hyq_alg *a, hyq_backend *be) {
    const hyq_request *rq = NULL; const hyq_reply *rp = NULL; int s = a->next(a->self, &rq);
    if (s != HYQ_NEED_DATA) return -99;
    if (be->run(be->self, rq, &rp) != HYQ_OK) return -98;
    return a->feed(a->self, rp);
}

/* ------------------------------------------------------------------ VQE */
static hyq_op mk1(int32_t g, int32_t q, int32_t param) { hyq_op o; int k; memset(&o, 0, sizeof(o)); o.gate = g; o.q[0] = q; for (k = 0; k < 3; ++k) o.a[k].param = -1; if (param >= 0) { o.a[0].param = param; o.a[0].scale = 1.0; } return o; }
static hyq_op mk2(int32_t g, int32_t a, int32_t b) { hyq_op o = mk1(g, a, -1); o.q[1] = b; return o; }

#define VQ_NQ 4
static hyq_op g_ans_ops[64]; static hyq_circuit g_ans;
static hyq_pauli g_hv[32]; static hyq_observable g_Hv; static double g_e0v;
static void vqe_setup(void) {
    static const double J[3] = {1.0, 0.45, 1.0};
    size_t k = 0, t = 0; int q, l, b;
    /* RY layer, then 3 x (CZ ladder + RY layer): 16 parameters, real amplitudes */
    for (q = 0; q < VQ_NQ; ++q) g_ans_ops[k++] = mk1(HYQ_RY, q, q);
    for (l = 0; l < 3; ++l) {
        for (b = l & 1; b < VQ_NQ - 1; b += 2) g_ans_ops[k++] = mk2(HYQ_CZ, b, b + 1);
        for (b = (l & 1) ^ 1; b < VQ_NQ - 1; b += 2) g_ans_ops[k++] = mk2(HYQ_CZ, b, b + 1);
        for (q = 0; q < VQ_NQ; ++q) g_ans_ops[k++] = mk1(HYQ_RY, q, VQ_NQ * (l + 1) + q);
    }
    g_ans.id = 4242; g_ans.nqubits = VQ_NQ; g_ans.nparams = VQ_NQ * 4; g_ans.nops = k; g_ans.ops = g_ans_ops;
    /* dimerized spin-mode chain: sum_b J_b (X X + Y Y + Z Z) - 0.4 sum Z + 0.3 I; the ZZ coupling is split into two
       duplicate entries (merge check) and the identity is split too (E_const check) */
    for (b = 0; b < VQ_NQ - 1; ++b) {
        const uint64_t m = 3ULL << b;
        g_hv[t].x = m; g_hv[t].z = 0; g_hv[t++].coeff = J[b];
        g_hv[t].x = m; g_hv[t].z = m; g_hv[t++].coeff = J[b];
        g_hv[t].x = 0; g_hv[t].z = m; g_hv[t++].coeff = 0.5 * J[b];
        g_hv[t].x = 0; g_hv[t].z = m; g_hv[t++].coeff = 0.5 * J[b];
    }
    for (q = 0; q < VQ_NQ; ++q) { g_hv[t].x = 0; g_hv[t].z = 1ULL << q; g_hv[t++].coeff = -0.4; }
    g_hv[t].x = 0; g_hv[t].z = 0; g_hv[t++].coeff = 0.1;
    g_hv[t].x = 0; g_hv[t].z = 0; g_hv[t++].coeff = 0.2;
    g_Hv.nterms = t; g_Hv.terms = g_hv;
    { /* exact ground energy: dense 16 x 16 (Y = i X Z on bits with x & z) */
        double A[256], Ai[256], B[32 * 32]; uint64_t bb; size_t i, j, d = 16;
        memset(A, 0, sizeof(A)); memset(Ai, 0, sizeof(Ai));
        for (bb = 0; bb < d; ++bb) for (i = 0; i < t; ++i) {
            const uint64_t a = bb ^ g_hv[i].x; const int ny = popc(g_hv[i].x & g_hv[i].z) & 3, sg = popc(g_hv[i].z & bb) & 1;
            const double c = sg ? -g_hv[i].coeff : g_hv[i].coeff;
            if (ny == 0) A[a * d + bb] += c; else if (ny == 2) A[a * d + bb] -= c; else if (ny == 1) Ai[a * d + bb] += c; else Ai[a * d + bb] -= c;
        }
        for (i = 0; i < d; ++i) for (j = 0; j < d; ++j) {
            B[i * 32 + j] = A[i * d + j]; B[(i + d) * 32 + j + d] = A[i * d + j]; B[i * 32 + j + d] = -Ai[i * d + j]; B[(i + d) * 32 + j] = Ai[i * d + j];
        }
        g_e0v = jacobi_min_ref(B, 32);
    }
}
typedef struct { int rc; double E, err; uint32_t flags; hyq_cost cost; int conv; size_t nvalues; uint64_t psize; } vres_t;
static vres_t vqe_run(const hyq_vqe_options *o, hyq_backend *be, size_t max_evals, uint64_t seed, const hyq_observable *H) {
    vres_t r; hyq_spsa_options so; hyq_opt *opt; hyq_alg *a; double x0[16]; size_t i; hyq_report rep;
    memset(&r, 0, sizeof(r)); r.rc = -99; r.E = HUGE_VAL;
    for (i = 0; i < 16; ++i) x0[i] = 0.3 * (urand() - 0.5);
    hyq_spsa_options_init(&so); so.max_evals = max_evals; so.seed = seed; so.a = 0.3; so.c = 0.15; so.A = 20.0;
    opt = hyq_spsa_new(16, x0, &so);
    a = opt ? hyq_vqe_new(&g_ans, H, opt, o) : NULL;
    if (!a) { if (opt) opt->destroy(opt->self); return r; }
    r.rc = hyq_run(a, be, NULL, &r.cost);
    if (r.rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) { r.E = rep.values[0]; r.err = rep.error; r.flags = rep.flags; r.conv = rep.converged; r.nvalues = rep.nvalues; r.psize = rep.problem_size; }
    a->destroy(a->self);
    { double xb[16], vb; CHECK(opt->best(opt->self, xb, &vb) == HYQ_OK, "optimizer still usable after vqe destroy (borrowed)"); }
    opt->destroy(opt->self);
    return r;
}
/* exact energy of the ansatz at theta via a direct shots = 0 AVERAGES item */
static double energy_at(hyq_backend *be, const double *th) {
    hyq_item it; hyq_request rq; const hyq_reply *rp;
    memset(&it, 0, sizeof(it)); it.circuit = &g_ans; it.theta = th; it.kind = HYQ_AVERAGES; it.fold = 1; it.nobs = 1; it.obs = &g_Hv;
    rq.id = 9; rq.nitems = 1; rq.items = &it;
    if (be->run(be->self, &rq, &rp) != HYQ_OK || rp->results[0].status < 0) return HUGE_VAL;
    return rp->results[0].mean[0];
}

static void test_vqe(hyq_backend *be) {
    hyq_vqe_options o; vres_t ex, qwc, per, mit; hyq_spsa_options so; hyq_opt *opt; double x0[16] = {0}, rbest = HUGE_VAL; size_t i, k;
    vqe_setup();
    hyq_vqe_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.shots_per_group == 0 && o.group_commuting == 1 && o.seed == 0, "vqe options_init defaults");
    /* validation */
    hyq_spsa_options_init(&so); opt = hyq_spsa_new(16, x0, &so);
    CHECK(hyq_vqe_new(NULL, &g_Hv, opt, &o) == NULL && hyq_vqe_new(&g_ans, NULL, opt, &o) == NULL && hyq_vqe_new(&g_ans, &g_Hv, NULL, &o) == NULL &&
          hyq_vqe_new(&g_ans, &g_Hv, opt, NULL) == NULL, "vqe NULL args");
    { hyq_vqe_options b = o; b.struct_size = 4; CHECK(hyq_vqe_new(&g_ans, &g_Hv, opt, &b) == NULL, "vqe struct_size"); }
    { hyq_vqe_options b = o; b.group_commuting = 2; CHECK(hyq_vqe_new(&g_ans, &g_Hv, opt, &b) == NULL, "vqe group_commuting 2"); }
    { hyq_opt bad = *opt; bad.abi = 2; CHECK(hyq_vqe_new(&g_ans, &g_Hv, &bad, &o) == NULL, "vqe opt abi"); bad = *opt; bad.tell = NULL; CHECK(hyq_vqe_new(&g_ans, &g_Hv, &bad, &o) == NULL, "vqe opt NULL tell"); }
    { hyq_circuit c = g_ans; c.nqubits = 0; CHECK(hyq_vqe_new(&c, &g_Hv, opt, &o) == NULL, "vqe nqubits 0"); c.nqubits = 64; CHECK(hyq_vqe_new(&c, &g_Hv, opt, &o) == NULL, "vqe nqubits 64"); c = g_ans; c.nparams = -1; CHECK(hyq_vqe_new(&c, &g_Hv, opt, &o) == NULL, "vqe nparams < 0"); }
    { hyq_op ops[2]; hyq_circuit c = g_ans; ops[0] = mk1(HYQ_RY, 4, 0); c.ops = ops; c.nops = 1; CHECK(hyq_vqe_new(&c, &g_Hv, opt, &o) == NULL, "vqe op qubit out of range");
      ops[0] = mk1(HYQ_RY, 0, 0); ops[0].a[0].shift = NAN; CHECK(hyq_vqe_new(&c, &g_Hv, opt, &o) == NULL, "vqe NaN shift");
      ops[0] = mk1(HYQ_RY, 0, 16); CHECK(hyq_vqe_new(&c, &g_Hv, opt, &o) == NULL, "vqe param >= nparams"); }
    { hyq_pauli t[1]; hyq_observable h; t[0].x = 1ULL << 4; t[0].z = 0; t[0].coeff = 1.0; h.nterms = 1; h.terms = t;
      CHECK(hyq_vqe_new(&g_ans, &h, opt, &o) == NULL, "vqe H bit >= nqubits"); t[0].x = 1; t[0].coeff = INFINITY; CHECK(hyq_vqe_new(&g_ans, &h, opt, &o) == NULL, "vqe Inf coeff");
      h.nterms = 0; CHECK(hyq_vqe_new(&g_ans, &h, opt, &o) == NULL, "vqe empty H"); }
    opt->destroy(opt->self);

    /* exact (shots = 0) */
    ex = vqe_run(&o, be, 1200, 11, &g_Hv);
    CHECK(ex.rc == HYQ_OK && (ex.flags & HYQ_FLAG_EXACT) && ex.err == 0.0 && ex.conv == 1 && ex.nvalues == 17 && ex.psize == 16, "vqe exact run (rc %d)", ex.rc);
    /* equal-budget untrained random control: the same number of energy evaluations at random parameters */
    for (k = 0; k < ex.cost.circuits; ++k) { double th[16]; for (i = 0; i < 16; ++i) th[i] = (2.0 * urand() - 1.0) * 3.14159265358979; { double e = energy_at(be, th); if (e < rbest) rbest = e; } }
    printf("vqe 4Q dimerized chain: E0 %.6f | trained (exact, %lu circuits) %.6f (err %.3e) | random control best of %lu: %.6f (err %.3e)\n",
           g_e0v, (unsigned long)ex.cost.circuits, ex.E, ex.E - g_e0v, (unsigned long)ex.cost.circuits, rbest, rbest - g_e0v);
    CHECK(ex.E < rbest && (ex.E - g_e0v) <= 0.25 * (rbest - g_e0v), "trained VQE beats the equal-budget random control by >= 4x in energy error (%.3e vs %.3e)", ex.E - g_e0v, rbest - g_e0v);
    CHECK(ex.E >= g_e0v - 1e-9, "variational bound E >= E0");
    /* shots: QWC cliques vs per-term */
    o.shots_per_group = 2000; o.group_commuting = 1; qwc = vqe_run(&o, be, 200, 12, &g_Hv);
    o.group_commuting = 0; per = vqe_run(&o, be, 200, 12, &g_Hv);
    printf("vqe shots=2000: QWC %lu circuits / %lu shots, E %.4f +- %.4f | per-term %lu circuits / %lu shots, E %.4f +- %.4f\n",
           (unsigned long)qwc.cost.circuits, (unsigned long)qwc.cost.shots, qwc.E, qwc.err, (unsigned long)per.cost.circuits, (unsigned long)per.cost.shots, per.E, per.err);
    CHECK(qwc.rc == HYQ_OK && per.rc == HYQ_OK && !(qwc.flags & HYQ_FLAG_EXACT) && !(qwc.flags & HYQ_FLAG_SYNTHETIC_SHOTS) && !(per.flags & HYQ_FLAG_SYNTHETIC_SHOTS), "sampled flags");
    CHECK(qwc.cost.circuits * 13 == per.cost.circuits * 3 && qwc.cost.shots < per.cost.shots, "QWC: 3 cliques vs 13 merged terms per point (%lu vs %lu circuits)", (unsigned long)qwc.cost.circuits, (unsigned long)per.cost.circuits);
    CHECK(qwc.err > 0.0 && qwc.err < 0.1, "sampled error estimate sqrt(var) (%.3e)", qwc.err);
    /* ZNE over readout_fix composition */
    {
        double ro[4] = {0.0, 0.0, 0.0, 0.0}; int32_t folds[3] = {1, 3, 5};
        hyq_backend *rf = hyq_readout_fix_new(be, ro, ro, 4), *zn = rf ? hyq_zne_new(rf, folds, 3, HYQ_ZNE_LINEAR) : NULL;
        hyq_vqe_options_init(&o); o.shots_per_group = 1000;
        mit = zn ? vqe_run(&o, zn, 100, 13, &g_Hv) : ex;
        CHECK(zn && mit.rc == HYQ_OK && (mit.flags & HYQ_FLAG_MITIGATED), "vqe through hyq_zne_new(hyq_readout_fix_new(...)) (rc %d)", mit.rc);
        if (zn) zn->destroy(zn->self);
        if (rf) rf->destroy(rf->self);
    }
    /* identity-only H: E = E_const, no request ever issued */
    {
        hyq_pauli t[2]; hyq_observable h; vres_t r;
        t[0].x = t[0].z = 0; t[0].coeff = 1.7; t[1].x = t[1].z = 0; t[1].coeff = 0.3; h.nterms = 2; h.terms = t;
        hyq_vqe_options_init(&o); r = vqe_run(&o, be, 20, 14, &h);
        CHECK(r.rc == HYQ_OK && r.E == 2.0 && r.cost.circuits == 0 && r.conv == 1, "identity-only H: E = 2.0 without circuits (E %.17g, %lu circuits)", r.E, (unsigned long)r.cost.circuits);
        o.shots_per_group = 100; r = vqe_run(&o, be, 20, 14, &h);
        CHECK(r.rc == HYQ_OK && r.E == 2.0 && r.cost.circuits == 0, "identity-only H with shots");
    }
    /* per-item failure and mismatched reply */
    {
        fault_t f; hyq_alg *a; hyq_spsa_options s2; hyq_opt *op2; int rc;
        hyq_vqe_options_init(&o); hyq_spsa_options_init(&s2); op2 = hyq_spsa_new(16, x0, &s2);
        a = hyq_vqe_new(&g_ans, &g_Hv, op2, &o); rc = a ? drive_once(a, &fault_make(&f, be, 1)->base) : -99;
        CHECK(rc == HYQ_E_BACKEND && a && strstr(a->error(a->self), "status") != NULL, "vqe item status < 0 -> HYQ_E_BACKEND (%d)", rc);
        if (a) a->destroy(a->self);
        op2->destroy(op2->self); op2 = hyq_spsa_new(16, x0, &s2); /* the borrowed optimizer is mid-ask after the fault: use a fresh one */
        a = hyq_vqe_new(&g_ans, &g_Hv, op2, &o); rc = a ? drive_once(a, &fault_make(&f, be, 2)->base) : -99;
        CHECK(rc == HYQ_E_ARG, "vqe mismatched request id -> HYQ_E_ARG (%d)", rc);
        if (a) a->destroy(a->self);
        a = hyq_vqe_new(&g_ans, &g_Hv, op2, &o); CHECK(a && a->error(NULL) != NULL, "vqe error(NULL) is safe"); if (a) a->destroy(a->self);
        op2->destroy(op2->self);
    }
}

/* ------------------------------------------------------------------ SKQD */
typedef struct { int rc; double E, resid; size_t nS; uint32_t flags; hyq_cost cost; } sres_t;
static sres_t skqd_run(const hyq_observable *H, const hyq_circuit *ref, const hyq_skqd_options *o, hyq_backend *be) {
    sres_t r; hyq_alg *a = hyq_skqd_new(H, ref, o); hyq_report rep;
    memset(&r, 0, sizeof(r)); r.rc = -99; r.E = HUGE_VAL;
    if (!a) return r;
    r.rc = hyq_run(a, be, NULL, &r.cost);
    if (r.rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) { r.E = rep.values[0]; r.nS = (size_t)rep.values[1]; r.resid = rep.error; r.flags = rep.flags; }
    else if (r.rc != HYQ_OK) r.rc = r.rc;
    a->destroy(a->self);
    return r;
}
/* spinful dimerized chain on L sites: qubit s (up) and L + s (down); hopping t_s alternating, on-site U */
static void hubbard(op_t *H, int L, double t1, double t2, double U, double phase) {
    int s, sp;
    for (sp = 0; sp < 2; ++sp) for (s = 0; s + 1 < L; ++s) {
        const double t = (s & 1) ? t2 : t1;
        add_hop(H, sp * L + s, sp * L + s + 1, -t * cos(phase), -t * sin(phase));
    }
    for (s = 0; s < L; ++s) add_nn(H, s, L + s, U);
}
static hyq_circuit neel(int L, hyq_op *ops) { /* up on even sites, down on odd sites */
    hyq_circuit c; int s, k = 0;
    for (s = 0; s < L; ++s) ops[k++] = mk1(HYQ_X, (s & 1) ? L + s : s, -1);
    c.id = 0; c.nqubits = 2 * L; c.nparams = 0; c.nops = (size_t)k; c.ops = ops;
    return c;
}

static void test_skqd(hyq_backend *be) {
    hyq_skqd_options o; static hyq_pauli P[4096]; static uint64_t Sx[1024]; double mi;
    hyq_skqd_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.krylov_dim == 6 && o.trotter_steps == 2 && o.dt == 0.25 && o.shots_per_step == 1000 && o.nsymmetries == 0 && o.symmetries == NULL && o.seed == 0, "skqd options_init defaults");
    /* (1) 8Q dimerized spinful chain, 2 up + 2 down */
    {
        op_t H = {0, 0, NULL}; hyq_observable Ho; hyq_op ops[8]; hyq_circuit ref = neel(4, ops); hyq_symmetry_rule R[2]; sres_t r; size_t nsec; double e0;
        hubbard(&H, 4, 1.0, 0.6, 4.0, 0.0);
        Ho.nterms = to_paulis(&H, P, &mi); Ho.terms = P;
        CHECK(mi < 1e-12, "8Q Jordan-Wigner H Hermitian (max imag %.1e)", mi);
        R[0].mask = 0x0F; R[0].popcount = 2; R[0].reserved = 0; R[1].mask = 0xF0; R[1].popcount = 2; R[1].reserved = 0;
        nsec = sector(8, 0x0F, 2, 0xF0, 2, Sx); e0 = ground_sub(&H, Sx, nsec);
        o.nsymmetries = 2; o.symmetries = R; o.seed = 3; o.krylov_dim = 8; o.dt = 1.0;
        r = skqd_run(&Ho, &ref, &o, be);
        printf("skqd 8Q chain (sector %lu): E0 %.10f | SKQD %.10f |S| %lu err %.3e Ha resid %.2e\n", (unsigned long)nsec, e0, r.E, (unsigned long)r.nS, r.E - e0, r.resid);
        CHECK(r.rc == HYQ_OK && fabs(r.E - e0) <= 1e-4 && r.E >= e0 - 1e-10, "8Q SKQD within 0.1 mHa (%.3e)", r.E - e0);
        CHECK(!(r.flags & HYQ_FLAG_EXACT) && !(r.flags & HYQ_FLAG_SYNTHETIC_SHOTS) && r.cost.shots == 8 * 1000, "skqd sampled COUNTS accounting");
        if (r.nS == nsec) CHECK(r.resid < 1e-8, "full-sector S: eigenstate residual %.2e", r.resid);
        { hyq_skqd_options b = o; b.shots_per_step = 0; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "shots_per_step 0 -> NULL"); }
        { /* empty S: impossible rule (no sampled state and not the reference) */
            hyq_symmetry_rule E1 = {0x0F, 4, 0}; hyq_skqd_options b = o; sres_t re;
            b.nsymmetries = 1; b.symmetries = &E1; re = skqd_run(&Ho, &ref, &b, be);
            CHECK(re.rc == HYQ_E_NUMERIC, "empty S -> HYQ_E_NUMERIC (%d)", re.rc);
        }
        { /* item failure, mismatched reply */
            fault_t f; hyq_alg *a = hyq_skqd_new(&Ho, &ref, &o); int rc = a ? drive_once(a, &fault_make(&f, be, 1)->base) : -99;
            CHECK(rc == HYQ_E_BACKEND && a && strstr(a->error(a->self), "status"), "skqd item status < 0 -> HYQ_E_BACKEND (%d)", rc);
            if (a) a->destroy(a->self);
            a = hyq_skqd_new(&Ho, &ref, &o); rc = a ? drive_once(a, &fault_make(&f, be, 2)->base) : -99;
            CHECK(rc == HYQ_E_ARG, "skqd mismatched request id (%d)", rc);
            if (a) a->destroy(a->self);
        }
        /* validation */
        { hyq_skqd_options b = o; b.struct_size = 1; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "skqd struct_size"); }
        { hyq_skqd_options b = o; b.krylov_dim = 0; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "krylov_dim 0"); b = o; b.trotter_steps = 0; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "trotter_steps 0");
          b = o; b.dt = 0.0; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "dt 0"); b.dt = NAN; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "dt NaN");
          b = o; b.symmetries = NULL; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "nsymmetries > 0 with NULL rules"); }
        { hyq_symmetry_rule B1 = {0x1FF, 1, 0}, B2 = {0x0F, 5, 0}, B3 = {0x0F, -1, 0}; hyq_skqd_options b = o; b.nsymmetries = 1;
          b.symmetries = &B1; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "rule mask beyond nqubits");
          b.symmetries = &B2; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "rule popcount > popcount(mask)");
          b.symmetries = &B3; CHECK(hyq_skqd_new(&Ho, &ref, &b) == NULL, "rule popcount < 0"); }
        { hyq_op po[1]; hyq_circuit pc = ref; po[0] = mk1(HYQ_RY, 0, 0); pc.ops = po; pc.nops = 1; pc.nparams = 1; CHECK(hyq_skqd_new(&Ho, &pc, &o) == NULL, "parametric ref_prep");
          pc.nparams = 0; CHECK(hyq_skqd_new(&Ho, &pc, &o) == NULL, "ref_prep op with param >= 0");
          po[0] = mk1(HYQ_X, 8, -1); CHECK(hyq_skqd_new(&Ho, &pc, &o) == NULL, "ref_prep qubit out of range"); }
        { hyq_pauli bt[1]; hyq_observable bh; bt[0].x = 1ULL << 8; bt[0].z = 0; bt[0].coeff = 1.0; bh.nterms = 1; bh.terms = bt;
          CHECK(hyq_skqd_new(&bh, &ref, &o) == NULL, "H bit >= nqubits"); bt[0].x = 1; bt[0].coeff = NAN; CHECK(hyq_skqd_new(&bh, &ref, &o) == NULL, "NaN coeff");
          bh.nterms = 0; CHECK(hyq_skqd_new(&bh, &ref, &o) == NULL, "empty H"); CHECK(hyq_skqd_new(NULL, &ref, &o) == NULL && hyq_skqd_new(&Ho, NULL, &o) == NULL && hyq_skqd_new(&Ho, &ref, NULL) == NULL, "skqd NULL args"); }
        op_free(&H);
    }
    /* (2) 12-site spinless dimerized t-V chain at half filling (sector C(12,6) = 924), V = 10 (CDW-dominated ground state),
       CDW reference, vs an equal-|S| sector-matched uniform random control */
    {
        op_t H = {0, 0, NULL}; hyq_observable Ho; hyq_op ops[12]; hyq_circuit ref; hyq_symmetry_rule R[1]; sres_t r; size_t nsec, i, trial; double e0, ectl = 0.0;
        static uint64_t Sr[1024]; int s, k = 0;
        for (s = 0; s + 1 < 12; ++s) { add_hop(&H, s, s + 1, -((s & 1) ? 0.8 : 1.0), 0.0); add_nn(&H, s, s + 1, 10.0); }
        Ho.nterms = to_paulis(&H, P, &mi); Ho.terms = P;
        for (s = 1; s < 12; s += 2) ops[k++] = mk1(HYQ_X, s, -1);
        ref.id = 0; ref.nqubits = 12; ref.nparams = 0; ref.nops = (size_t)k; ref.ops = ops;
        R[0].mask = 0xFFF; R[0].popcount = 6; R[0].reserved = 0;
        nsec = sector(12, 0xFFF, 6, 0, 0, Sx); e0 = ground_sub(&H, Sx, nsec);
        hyq_skqd_options_init(&o); o.nsymmetries = 1; o.symmetries = R; o.seed = 4; o.krylov_dim = 10; o.dt = 1.5; o.trotter_steps = 4; o.shots_per_step = 3000;
        r = skqd_run(&Ho, &ref, &o, be);
        /* control: the reference determinant b_ref (SKQD always holds it) plus |S| - 1 distinct bitstrings drawn uniformly
           from the rest of the same sector, mean over 5 draws */
        for (trial = 0; trial < 5; ++trial) {
            size_t n = r.nS < nsec ? r.nS : nsec, j;
            memcpy(Sr, Sx, nsec * sizeof(uint64_t));
            for (i = 0; i < nsec; ++i) if (Sr[i] == 0xAAAULL) { Sr[i] = Sr[0]; Sr[0] = 0xAAAULL; break; }
            for (i = 1; i < n; ++i) { size_t pick = i + (size_t)(rnd() % (uint64_t)(nsec - i)); uint64_t t = Sr[i]; Sr[i] = Sr[pick]; Sr[pick] = t; }
            for (i = 1; i < n; ++i) { uint64_t key = Sr[i]; j = i; while (j > 0 && Sr[j - 1] > key) { Sr[j] = Sr[j - 1]; --j; } Sr[j] = key; }
            ectl += (ground_sub(&H, Sr, n) - e0) / 5.0;
        }
        printf("skqd 12Q t-V chain (sector %lu, V=10): E0 %.8f | SKQD %.8f |S| %lu err %.3e Ha resid %.2e | equal-|S| random control (with b_ref) mean err %.3e (%.0fx)\n",
               (unsigned long)nsec, e0, r.E, (unsigned long)r.nS, r.E - e0, r.resid, ectl, ectl / fmax(r.E - e0, 1e-300));
        CHECK(nsec == 924, "12Q sector size C(12,6) = 924");
        CHECK(r.rc == HYQ_OK && r.E - e0 <= 1e-3 && r.E >= e0 - 1e-9, "12Q SKQD within 1 mHa (%.3e)", r.E - e0);
        CHECK(r.nS < nsec, "12Q S is a strict subset of the sector (%lu < %lu)", (unsigned long)r.nS, (unsigned long)nsec);
        CHECK(ectl >= 10.0 * (r.E - e0), "12Q SKQD >= 10x lower error than the equal-|S| random control (%.0fx)", ectl / fmax(r.E - e0, 1e-300));
        op_free(&H);
    }
    /* (3) odd-Y chiral: H = X0 Y1 - Y0 X1 -> -2 */
    {
        hyq_pauli t[2]; hyq_observable h; hyq_op ops[1]; hyq_circuit ref; sres_t r;
        t[0].x = 3; t[0].z = 2; t[0].coeff = 1.0; t[1].x = 3; t[1].z = 1; t[1].coeff = -1.0; h.nterms = 2; h.terms = t;
        ops[0] = mk1(HYQ_X, 0, -1); ref.id = 0; ref.nqubits = 2; ref.nparams = 0; ref.nops = 1; ref.ops = ops;
        hyq_skqd_options_init(&o); o.seed = 5;
        r = skqd_run(&h, &ref, &o, be);
        printf("skqd chiral X0Y1 - Y0X1: E %.15f |S| %lu resid %.2e\n", r.E, (unsigned long)r.nS, r.resid);
        CHECK(r.rc == HYQ_OK && fabs(r.E + 2.0) <= 1e-12, "odd-Y chiral H = X0Y1 - Y0X1 gives -2 (%.3e)", r.E + 2.0);
        { /* r006 re-audit S1/S2: scale invariance. H -> lam H with dt -> dt / lam leaves every circuit unchanged */
            static const double lam[2] = {1e-200, 1e200}; int l;
            for (l = 0; l < 2; ++l) {
                hyq_pauli ts[2]; hyq_observable hs; sres_t rs; hyq_skqd_options b = o;
                ts[0] = t[0]; ts[1] = t[1]; ts[0].coeff *= lam[l]; ts[1].coeff *= lam[l]; hs.nterms = 2; hs.terms = ts; b.dt = o.dt / lam[l];
                rs = skqd_run(&hs, &ref, &b, be);
                CHECK(rs.rc == HYQ_OK && fabs(rs.E / lam[l] + 2.0) <= 1e-12 && rs.resid <= 1e-12 * lam[l], "chiral at scale %.0e: E / scale = %.15f, resid / scale %.1e", lam[l], rs.E / lam[l], rs.resid / lam[l]);
            }
        }
        { hyq_alg *a = hyq_skqd_new(&h, &ref, &o); CHECK(a && a->error(NULL) != NULL, "skqd error(NULL) is safe"); if (a) a->destroy(a->self); }
    }
    /* (4) complex Hermitian (Peierls phase) chains: dense path (|S| <= 64) and Lanczos path (|S| > 64) */
    {
        static const int Ls[2] = {3, 5}, Nu[2] = {2, 2}, Nd[2] = {1, 2}; int c; /* sectors 3x3 = 9 (dense) and 10x10 = 100 (Lanczos) */
        for (c = 0; c < 2; ++c) {
            op_t H = {0, 0, NULL}; hyq_observable Ho; hyq_op ops[10]; hyq_circuit ref = neel(Ls[c], ops); hyq_symmetry_rule R[2]; sres_t r; size_t nsec; double e0;
            const uint64_t mu = (1ULL << Ls[c]) - 1ULL, md = mu << Ls[c];
            int s;
            hubbard(&H, Ls[c], 1.0, 0.8, 2.0, 0.7);
            for (s = 0; s + 2 < Ls[c]; ++s) { add_hop(&H, s, s + 2, 0.0, 0.3); add_hop(&H, Ls[c] + s, Ls[c] + s + 2, 0.0, 0.3); } /* imaginary next-nearest hopping */
            Ho.nterms = to_paulis(&H, P, &mi); Ho.terms = P;
            R[0].mask = mu; R[0].popcount = Nu[c]; R[0].reserved = 0; R[1].mask = md; R[1].popcount = Nd[c]; R[1].reserved = 0;
            nsec = sector(2 * Ls[c], mu, R[0].popcount, md, R[1].popcount, Sx); e0 = ground_sub(&H, Sx, nsec);
            ref.nops = 0; { int k = 0, q; for (q = 0; q < R[0].popcount; ++q) ops[k++] = mk1(HYQ_X, q, -1); for (q = 0; q < R[1].popcount; ++q) ops[k++] = mk1(HYQ_X, Ls[c] + Ls[c] - 1 - q, -1); ref.nops = (size_t)k; }
            hyq_skqd_options_init(&o); o.nsymmetries = 2; o.symmetries = R; o.seed = 6; o.krylov_dim = 10; o.dt = 0.4; o.shots_per_step = 4000;
            r = skqd_run(&Ho, &ref, &o, be);
            printf("skqd complex-hopping %dQ (sector %lu, %s path): E0 %.12f | SKQD %.12f |S| %lu resid %.2e\n", 2 * Ls[c], (unsigned long)nsec,
                   r.nS > 64 ? "Lanczos" : "dense", e0, r.E, (unsigned long)r.nS, r.resid);
            CHECK(r.rc == HYQ_OK && r.E >= e0 - 1e-9, "complex chain %d: variational", c);
            if (r.nS == nsec) CHECK(fabs(r.E - e0) <= 1e-9 && r.resid <= 1e-7, "complex chain %d full sector: exact (%.2e, resid %.2e)", c, r.E - e0, r.resid);
            CHECK(c == 0 ? r.nS <= 64 : r.nS > 64, "complex chain %d exercises the %s path (|S| %lu)", c, c == 0 ? "dense" : "Lanczos", (unsigned long)r.nS);
            if (c == 1) { /* Lanczos at 1e-120 scale (breakdown test relative, no absolute floor): same circuits via dt * 1e120 */
                static hyq_pauli Ps[4096]; hyq_observable Hs; sres_t rs; size_t q;
                for (q = 0; q < Ho.nterms; ++q) { Ps[q] = P[q]; Ps[q].coeff *= 1e-120; }
                Hs.nterms = Ho.nterms; Hs.terms = Ps; o.dt *= 1e120;
                rs = skqd_run(&Hs, &ref, &o, be);
                CHECK(rs.rc == HYQ_OK && rs.nS == r.nS && fabs(rs.E * 1e120 - r.E) <= 1e-9 * fabs(r.E) && rs.resid * 1e120 <= 1e-7,
                      "Lanczos at 1e-120 scale: E * 1e120 %.12f vs %.12f (|S| %lu)", rs.E * 1e120, r.E, (unsigned long)rs.nS);
            }
            op_free(&H);
        }
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(7);
    if (!be) { printf("FAIL: hyq_ref_statevector_new\n"); return 1; }
    test_skqd(be);
    test_vqe(be);
    be->destroy(be->self);
    printf("vqe+skqd checks: %ld, failures: %d\n", g_checks, g_fail);
    printf(g_fail ? "R006 KILL GATE: FAIL\n" : "R006 KILL GATE: PASS\n");
    return g_fail ? 1 : 0;
}
