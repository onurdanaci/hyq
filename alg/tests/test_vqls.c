/* alg/tests/test_vqls.c - r005 kill gate for hyq_vqls (pure C99, reference statevector backend). */
#include "hyq/alg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
static long g_checks = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rs = 0x5eed5eed12345678ULL;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static double nrand(void) { double u = urand(), v = urand(); if (u < 1e-300) u = 1e-300; return sqrt(-2.0 * log(u)) * cos(6.283185307179586 * v); }

#define NMAX 16
typedef struct { size_t N; double A[NMAX * NMAX], b[NMAX]; size_t rp[NMAX + 1]; int32_t ci[NMAX * NMAX]; double val[NMAX * NMAX]; hyq_csr csr; } prob_t;

static void prob_csr(prob_t *p) {
    size_t i, j, k = 0;
    p->rp[0] = 0;
    for (i = 0; i < p->N; ++i) { for (j = 0; j < p->N; ++j) if (p->A[i * p->N + j] != 0.0) { p->ci[k] = (int32_t)j; p->val[k] = p->A[i * p->N + j]; ++k; } p->rp[i + 1] = k; }
    p->csr.nrows = p->N; p->csr.ncols = p->N; p->csr.row_ptr = p->rp; p->csr.col_ind = p->ci; p->csr.values = p->val;
}
/* random orthogonal N x N by Gram-Schmidt (twice) on a Gaussian matrix, columns in Q */
static void rand_orth(size_t N, double *Q) {
    size_t i, j, k; int pass;
    for (i = 0; i < N * N; ++i) Q[i] = nrand();
    for (j = 0; j < N; ++j) {
        double nn = 0.0;
        for (pass = 0; pass < 2; ++pass) for (k = 0; k < j; ++k) {
            double d = 0.0; for (i = 0; i < N; ++i) d += Q[i * N + k] * Q[i * N + j];
            for (i = 0; i < N; ++i) Q[i * N + j] -= d * Q[i * N + k];
        }
        for (i = 0; i < N; ++i) nn += Q[i * N + j] * Q[i * N + j];
        nn = sqrt(nn); for (i = 0; i < N; ++i) Q[i * N + j] /= nn;
    }
}
/* A = U diag(s) V^T with s log-spaced on [1/kappa, 1] (non-symmetric), random b */
static void prob_random(prob_t *p, size_t N, double kappa) {
    double U[NMAX * NMAX], V[NMAX * NMAX], s[NMAX]; size_t i, j, k;
    p->N = N; rand_orth(N, U); rand_orth(N, V);
    for (k = 0; k < N; ++k) s[k] = N > 1 ? pow(kappa, -(double)k / (double)(N - 1)) : 1.0;
    for (i = 0; i < N; ++i) for (j = 0; j < N; ++j) { double t = 0.0; for (k = 0; k < N; ++k) t += U[i * N + k] * s[k] * V[j * N + k]; p->A[i * N + j] = t; }
    for (i = 0; i < N; ++i) p->b[i] = nrand();
    prob_csr(p);
}
static double rel_resid(const prob_t *p, const double *x) {
    double rr = 0.0, bb = 0.0; size_t i, j;
    for (i = 0; i < p->N; ++i) { double t = -p->b[i]; for (j = 0; j < p->N; ++j) t += p->A[i * p->N + j] * x[j]; rr += t * t; bb += p->b[i] * p->b[i]; }
    return sqrt(rr / bb);
}
/* exact solve by Gaussian elimination with partial pivoting */
static void solve_exact(const prob_t *p, double *x) {
    double M[NMAX * (NMAX + 1)]; size_t N = p->N, i, j, k, piv;
    for (i = 0; i < N; ++i) { for (j = 0; j < N; ++j) M[i * (N + 1) + j] = p->A[i * N + j]; M[i * (N + 1) + N] = p->b[i]; }
    for (k = 0; k < N; ++k) {
        for (piv = k, i = k + 1; i < N; ++i) if (fabs(M[i * (N + 1) + k]) > fabs(M[piv * (N + 1) + k])) piv = i;
        for (j = 0; j <= N; ++j) { double t = M[k * (N + 1) + j]; M[k * (N + 1) + j] = M[piv * (N + 1) + j]; M[piv * (N + 1) + j] = t; }
        for (i = k + 1; i < N; ++i) { double f = M[i * (N + 1) + k] / M[k * (N + 1) + k]; for (j = k; j <= N; ++j) M[i * (N + 1) + j] -= f * M[k * (N + 1) + j]; }
    }
    for (k = N; k-- > 0;) { double t = M[k * (N + 1) + N]; for (j = k + 1; j < N; ++j) t -= M[k * (N + 1) + j] * x[j]; x[k] = t / M[k * (N + 1) + k]; }
}
static double dir_err(const prob_t *p, const double *x) { /* distance of the unit solution direction to the exact one, best sign */
    double xs[NMAX], nx = 0.0, ns = 0.0, d = 0.0; size_t i;
    solve_exact(p, xs);
    for (i = 0; i < p->N; ++i) { nx += x[i] * x[i]; ns += xs[i] * xs[i]; d += x[i] * xs[i]; }
    if (nx == 0.0) return sqrt(2.0);
    return sqrt(fmax(0.0, 2.0 - 2.0 * fabs(d) / sqrt(nx * ns)));
}

typedef struct { int rc; double err, dir; int conv; uint32_t flags; double x[NMAX]; hyq_cost cost; uint64_t qsize, psize; } outcome_t;
static outcome_t run_one(const prob_t *p, const hyq_vqls_options *o, hyq_backend *be) {
    outcome_t r; hyq_alg *a = hyq_vqls_new(&p->csr, p->b, o); hyq_report rep;
    memset(&r, 0, sizeof(r)); r.rc = -99; r.err = HUGE_VAL;
    if (!a) return r;
    r.rc = hyq_run(a, be, NULL, &r.cost);
    if (r.rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
        size_t i;
        r.err = rep.error; r.conv = rep.converged; r.flags = rep.flags; r.qsize = rep.quantum_size; r.psize = rep.problem_size;
        for (i = 0; i < rep.nvalues && i < NMAX; ++i) r.x[i] = rep.values[i];
        CHECK(rep.nvalues == p->N && fabs(rep.error - rel_resid(p, r.x)) <= 1e-12 * (1.0 + rep.error), "report error matches ||Ax-b||/||b||");
        r.dir = dir_err(p, r.x);
    }
    a->destroy(a->self);
    return r;
}
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static double median(double *v, size_t n) { qsort(v, n, sizeof(double), cmpd); return n & 1 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]); }
static double mean(const double *v, size_t n) { double t = 0.0; size_t i; for (i = 0; i < n; ++i) t += v[i]; return t / (double)n; }

/* ------------------------------------------------------------------ fault-injecting backend */
typedef struct { hyq_backend base; hyq_backend *inner; int mode; hyq_result res[4096]; hyq_reply rep; char err[64]; } fault_t;
static int fault_run(void *self, const hyq_request *req, const hyq_reply **out) {
    fault_t *f = (fault_t *)self; const hyq_reply *ir; int s = f->inner->run(f->inner->self, req, &ir); size_t i;
    if (s < 0) return s;
    if (ir->nitems > 4096) return HYQ_E_BACKEND;
    f->rep = *ir;
    for (i = 0; i < ir->nitems; ++i) f->res[i] = ir->results[i];
    if (f->mode == 1 && ir->nitems > 1) { f->res[1].status = HYQ_E_BACKEND; f->res[1].mean = NULL; f->res[1].var = NULL; } /* per-item failure, NULL payload */
    if (f->mode == 2) f->rep.request_id ^= 1; /* mismatched request id */
    f->rep.results = f->res;
    *out = &f->rep;
    return HYQ_OK;
}
static const char *fault_error(void *self) { return ((fault_t *)self)->err; }
static void fault_destroy(void *self) { (void)self; }

/* ------------------------------------------------------------------ tests */
static void test_options_and_errors(void) {
    hyq_vqls_options o, ob; prob_t p; hyq_alg *a; size_t rp_bad[3];
    hyq_vqls_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.shots_per_setting == 0 && o.ansatz_bonds == 0 && o.max_iters == 40 && o.refine_passes == 0 &&
          o.purify_state == 1 && o.gn_damping == 1e-2 && o.tol == 1e-6 && o.seed == 1, "options_init defaults");
    hyq_vqls_options_init(NULL);
    prob_random(&p, 2, 3.0);
    CHECK(hyq_vqls_new(NULL, p.b, &o) == NULL && hyq_vqls_new(&p.csr, NULL, &o) == NULL && hyq_vqls_new(&p.csr, p.b, NULL) == NULL, "NULL args");
#define BAD(field, value, what) do { ob = o; ob.field = value; a = hyq_vqls_new(&p.csr, p.b, &ob); CHECK(a == NULL, what); if (a) a->destroy(a->self); } while (0)
    BAD(struct_size, 8, "struct_size");
    BAD(ansatz_bonds, -1, "ansatz_bonds < 0");
    BAD(max_iters, -1, "max_iters < 0");
    BAD(refine_passes, -1, "refine_passes < 0");
    BAD(purify_state, 2, "purify_state 2");
    BAD(gn_damping, 0.0, "gn_damping 0");
    BAD(gn_damping, NAN, "gn_damping NaN");
    BAD(gn_damping, INFINITY, "gn_damping Inf");
    BAD(tol, -1.0, "tol < 0");
    BAD(tol, NAN, "tol NaN");
#undef BAD
    ob = o; ob.max_iters = 0; a = hyq_vqls_new(&p.csr, p.b, &ob); CHECK(a != NULL, "max_iters 0 allowed (random control)"); if (a) a->destroy(a->self);
    { hyq_csr c = p.csr; c.nrows = 0; c.ncols = 0; CHECK(hyq_vqls_new(&c, p.b, &o) == NULL, "nrows 0"); }
    { hyq_csr c = p.csr; c.ncols = 3; CHECK(hyq_vqls_new(&c, p.b, &o) == NULL, "non-square"); }
    { hyq_csr c = p.csr; c.nrows = c.ncols = 1025; CHECK(hyq_vqls_new(&c, p.b, &o) == NULL, "nrows > 1024"); }
    { hyq_csr c = p.csr; c.row_ptr = NULL; CHECK(hyq_vqls_new(&c, p.b, &o) == NULL, "NULL row_ptr"); }
    { hyq_csr c = p.csr; rp_bad[0] = 1; rp_bad[1] = 2; rp_bad[2] = 4; c.row_ptr = rp_bad; CHECK(hyq_vqls_new(&c, p.b, &o) == NULL, "row_ptr[0] != 0"); }
    { hyq_csr c = p.csr; rp_bad[0] = 0; rp_bad[1] = 3; rp_bad[2] = 2; c.row_ptr = rp_bad; CHECK(hyq_vqls_new(&c, p.b, &o) == NULL, "non-monotone row_ptr"); }
    { hyq_csr c = p.csr; c.col_ind = NULL; CHECK(hyq_vqls_new(&c, p.b, &o) == NULL, "NULL col_ind"); }
    { hyq_csr c = p.csr; c.values = NULL; CHECK(hyq_vqls_new(&c, p.b, &o) == NULL, "NULL values"); }
    { prob_t q = p; q.ci[0] = 2; prob_t *pq = &q; pq->csr.col_ind = pq->ci; CHECK(hyq_vqls_new(&pq->csr, pq->b, &o) == NULL, "col_ind >= ncols"); }
    { prob_t q = p; q.ci[0] = -1; q.csr.col_ind = q.ci; CHECK(hyq_vqls_new(&q.csr, q.b, &o) == NULL, "col_ind < 0"); }
    { prob_t q = p; q.val[1] = NAN; q.csr.values = q.val; CHECK(hyq_vqls_new(&q.csr, q.b, &o) == NULL, "NaN value"); }
    { prob_t q = p; q.val[1] = INFINITY; q.csr.values = q.val; CHECK(hyq_vqls_new(&q.csr, q.b, &o) == NULL, "Inf value"); }
    { prob_t q = p; q.b[0] = NAN; CHECK(hyq_vqls_new(&q.csr, q.b, &o) == NULL, "NaN b"); }
    { prob_t q; memset(&q, 0, sizeof(q)); q.N = 2; q.A[0] = 1.0; q.A[2] = 2.0; q.b[0] = 1.0; prob_csr(&q); /* column 1 is zero */
      CHECK(hyq_vqls_new(&q.csr, q.b, &o) == NULL, "zero column with b != 0"); }
    { prob_t q; memset(&q, 0, sizeof(q)); q.N = 2; q.rp[0] = 0; q.rp[1] = 2; q.rp[2] = 2; q.ci[0] = 0; q.ci[1] = 0; q.val[0] = 1e308; q.val[1] = 1e308;
      q.csr.nrows = q.csr.ncols = 2; q.csr.row_ptr = q.rp; q.csr.col_ind = q.ci; q.csr.values = q.val; q.b[0] = 1.0;
      CHECK(hyq_vqls_new(&q.csr, q.b, &o) == NULL, "duplicate entries summing to Inf"); }
}

/* r005 re-audit BUG1 / BUG2: overflowing column norm rejected; unrepresentable steps never HYQ_OK with Inf / NaN */
static void test_extreme_scales(hyq_backend *be) {
    size_t rp1[3] = {0, 1, 3}, rp2[3] = {0, 1, 2}; int32_t ci1[3] = {0, 0, 1}, ci2[2] = {0, 1};
    double v1[3] = {1.5e308, 1.5e308, 1.0}, b1[2] = {1.0, 1.0};
    double vs[2] = {1e-310, 1.0}, bs[2] = {1e-310, 1.0}, vn[2] = {3e-308, 1.0}, bn[2] = {100.0, 1.0};
    hyq_csr c1 = {2, 2, rp1, ci1, v1}, cs = {2, 2, rp2, ci2, vs}, cn = {2, 2, rp2, ci2, vn};
    hyq_vqls_options o; hyq_alg *a; hyq_report rep; int rc;
    hyq_vqls_options_init(&o);
    a = hyq_vqls_new(&c1, b1, &o);
    CHECK(a == NULL, "column 2-norm overflowing binary64 is rejected");
    if (a) a->destroy(a->self);
    /* subnormal column, trained: x = (1, 1) is representable and recovered */
    o.refine_passes = 4; a = hyq_vqls_new(&cs, bs, &o);
    rc = a ? hyq_run(a, be, NULL, NULL) : -99;
    if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK)
        CHECK(isfinite(rep.values[0]) && isfinite(rep.values[1]) && rep.error <= 1e-6, "subnormal column solve: x = (%.6g, %.6g) err %.2e", rep.values[0], rep.values[1], rep.error);
    else CHECK(rc < 0, "subnormal column: error code rather than a non-finite HYQ_OK (%d)", rc);
    if (a) a->destroy(a->self);
    /* x0 = 100 / 3e-308 overflows: HYQ_E_NUMERIC (also with refinement), report never non-finite */
    { int r, ok = 1; for (r = 0; r <= 2; r += 2) { o.refine_passes = r; a = hyq_vqls_new(&cn, bn, &o); rc = a ? hyq_run(a, be, NULL, NULL) : -99;
        ok &= rc == HYQ_E_NUMERIC && a && strstr(a->error(a->self), "not") != NULL && a->report(a->self, &rep) == HYQ_E_NUMERIC; if (a) a->destroy(a->self); }
      CHECK(ok, "unrepresentable solution -> HYQ_E_NUMERIC (sticky, report refuses)"); }
    /* untrained random control on the subnormal system: any outcome but a non-finite HYQ_OK */
    { uint64_t sd; int ok = 1; o.max_iters = 0; o.refine_passes = 0;
      for (sd = 1; sd <= 16; ++sd) { o.seed = sd; a = hyq_vqls_new(&cs, bs, &o); rc = a ? hyq_run(a, be, NULL, NULL) : -99;
          if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) ok &= isfinite(rep.values[0]) && isfinite(rep.values[1]) && isfinite(rep.error);
          if (a) a->destroy(a->self); }
      CHECK(ok, "max_iters = 0 on the subnormal system never returns HYQ_OK with Inf / NaN"); }
}

static void test_b_zero(hyq_backend *be) {
    prob_t p; hyq_vqls_options o; hyq_alg *a; const hyq_request *rq = NULL; hyq_report rep; size_t i; int z = 1;
    hyq_vqls_options_init(&o);
    prob_random(&p, 5, 4.0); for (i = 0; i < 5; ++i) p.b[i] = 0.0;
    a = hyq_vqls_new(&p.csr, p.b, &o);
    CHECK(a && a->next(a->self, &rq) == HYQ_DONE && rq == NULL, "b = 0: done without any request");
    if (a && a->report(a->self, &rep) == HYQ_OK) { for (i = 0; i < rep.nvalues; ++i) z &= rep.values[i] == 0.0; CHECK(rep.nvalues == 5 && z && rep.error == 0.0 && rep.converged == 1, "b = 0: x = 0, error 0"); }
    if (a) a->destroy(a->self);
    { prob_t q; memset(&q, 0, sizeof(q)); q.N = 2; q.A[0] = 1.0; prob_csr(&q); /* zero column allowed when b = 0 */
      a = hyq_vqls_new(&q.csr, q.b, &o); CHECK(a && hyq_run(a, be, NULL, NULL) == HYQ_OK, "zero column with b = 0 accepted"); if (a) a->destroy(a->self); }
}

/* circuit structure, bond counts, request layout; tomography exactness through c o x || psi(theta0) */
static void test_structure_and_tomography(hyq_backend *be) {
    static const size_t Ns[4] = {3, 8, 9, 20};
    static const int32_t want_np[4] = {2 + 2, 3 + 8, 4 + 18, 5 + 36};
    hyq_vqls_options o; prob_t p; size_t t;
    hyq_vqls_options_init(&o);
    for (t = 0; t < 4; ++t) {
        hyq_alg *a; const hyq_request *rq = NULL;
        if (Ns[t] > NMAX) { /* only inspect the request: build a diagonal CSR inline */
            static size_t rp[21]; static int32_t ci[20]; static double val[20], bb[20]; hyq_csr c; size_t i;
            for (i = 0; i < 20; ++i) { rp[i] = i; ci[i] = (int32_t)i; val[i] = 1.0 + (double)i; bb[i] = 1.0; } rp[20] = 20;
            c.nrows = c.ncols = 20; c.row_ptr = rp; c.col_ind = ci; c.values = val;
            a = hyq_vqls_new(&c, bb, &o);
        } else { prob_random(&p, Ns[t], 3.0); a = hyq_vqls_new(&p.csr, p.b, &o); }
        CHECK(a != NULL && a->abi == HYQ_ABI && a->self == (void *)a, "constructor N=%lu", (unsigned long)Ns[t]);
        if (!a) continue;
        if (a->next(a->self, &rq) == HYQ_NEED_DATA && rq) {
            const hyq_circuit *c = rq->items[0].circuit; const size_t D = (size_t)1 << c->nqubits; size_t m, k; int ok = 1;
            const int32_t B = (want_np[t] - c->nqubits) / 2;
            CHECK(c->nparams == want_np[t] && c->nops == (size_t)c->nqubits + 3 * (size_t)B && c->id != 0, "N=%lu: nparams %d (want %d), nops %lu",
                  (unsigned long)Ns[t], c->nparams, want_np[t], (unsigned long)c->nops);
            CHECK(rq->nitems == D, "first request is one setting group of D items");
            for (m = 0; m < rq->nitems; ++m) {
                const hyq_item *it = &rq->items[m];
                ok &= it->kind == HYQ_AVERAGES && it->fold == 1 && it->shots == 0 && it->circuit == c && it->theta == rq->items[0].theta;
                ok &= m == 0 ? (it->tail == NULL && it->nobs == D - 1) : (it->tail != NULL && it->tail->nparams == 0 && it->tail->id != 0 && it->nobs == D / 2);
                for (k = 0; k < it->nobs; ++k) ok &= it->obs[k].nterms == 1 && it->obs[k].terms[0].x == 0 && it->obs[k].terms[0].z != 0 && it->obs[k].terms[0].z < D;
            }
            CHECK(ok, "N=%lu: item layout (AVERAGES, fold 1, shared theta, D-1 / D/2 all-Z observables)", (unsigned long)Ns[t]);
        }
        a->destroy(a->self);
    }
    /* tomography: max_iters = 0 => x = alpha v / c, so c o x must be parallel to the exact ansatz state */
    {
        int pur;
        for (pur = 0; pur <= 1; ++pur) for (t = 0; t < 6; ++t) {
            const size_t N = 8; hyq_alg *a; const hyq_request *rq = NULL; hyq_report rep; double cs[NMAX], y[NMAX], ny = 0.0, d = 0.0, psn = 0.0;
            size_t i, j;
            prob_random(&p, N, 5.0); hyq_vqls_options_init(&o); o.max_iters = 0; o.purify_state = pur; o.seed = 100 + t;
            for (j = 0; j < N; ++j) { double c2 = 0.0; for (i = 0; i < N; ++i) c2 += p.A[i * N + j] * p.A[i * N + j]; cs[j] = sqrt(c2); }
            a = hyq_vqls_new(&p.csr, p.b, &o);
            if (!a || a->next(a->self, &rq) != HYQ_NEED_DATA) { CHECK(0, "tomography setup"); if (a) a->destroy(a->self); continue; }
            {   /* exact state of the same circuit / theta through EXACT_STATE */
                hyq_item it; hyq_request er; const hyq_reply *erp; double psi[2 * 8];
                memset(&it, 0, sizeof(it)); it.circuit = rq->items[0].circuit; it.theta = rq->items[0].theta; it.kind = HYQ_EXACT_STATE; it.fold = 1;
                er.id = 77; er.nitems = 1; er.items = &it;
                if (be->run(be->self, &er, &erp) != HYQ_OK || erp->results[0].status < 0) { CHECK(0, "EXACT_STATE"); a->destroy(a->self); continue; }
                for (i = 0; i < 8; ++i) psi[i] = erp->results[0].state[2 * i];
                CHECK(fabs(erp->results[0].state[1]) < 1e-14 && fabs(erp->results[0].state[7]) < 1e-14, "RY-CZ ansatz state is real");
                if (hyq_run(a, be, NULL, NULL) != HYQ_OK || a->report(a->self, &rep) != HYQ_OK) { CHECK(0, "tomography run"); a->destroy(a->self); continue; }
                for (i = 0; i < N; ++i) { y[i] = cs[i] * rep.values[i]; ny += y[i] * y[i]; d += y[i] * psi[i]; psn += psi[i] * psi[i]; }
                CHECK(fabs(fabs(d) / sqrt(ny * psn) - 1.0) < 1e-12, "purify=%d seed %d: reconstructed state parallel to the exact state (1 - |cos| = %.2e)",
                      pur, (int)t, 1.0 - fabs(d) / sqrt(ny * psn));
            }
            a->destroy(a->self);
        }
    }
}

static void test_kill_gate(hyq_backend *be) {
    enum { NM = 40, NP = 20 };
    static prob_t P[NM];
    double raw[NM], ref[NM], ctl_raw[NM], ctl_ref[NM], rsr[NM], s_raw[NM], s_ref[NM], tmp[NM], best_rand[NM];
    hyq_vqls_options o; size_t k; int conv = 0;
    for (k = 0; k < NM; ++k) prob_random(&P[k], 8, 2.0 + 8.0 * urand());
    for (k = 0; k < NM; ++k) {
        outcome_t a, b, c, d;
        hyq_vqls_options_init(&o); o.seed = 1000 + k;
        a = run_one(&P[k], &o, be);
        o.refine_passes = 8; b = run_one(&P[k], &o, be);
        o.max_iters = 0; o.refine_passes = 0; c = run_one(&P[k], &o, be);
        o.refine_passes = 8; d = run_one(&P[k], &o, be);
        CHECK(a.rc == HYQ_OK && b.rc == HYQ_OK && c.rc == HYQ_OK && d.rc == HYQ_OK, "matrix %lu runs", (unsigned long)k);
        CHECK((a.flags & HYQ_FLAG_EXACT) && !(a.flags & HYQ_FLAG_SYNTHETIC_SHOTS) && a.qsize == 8 && a.psize == 8, "exact flags / sizes");
        raw[k] = a.err; ref[k] = b.err; ctl_raw[k] = c.err; ctl_ref[k] = d.err; conv += b.conv;
        /* equal-circuit-budget random search (informational): best of K untrained seeds */
        {
            const uint64_t K = a.cost.circuits / (c.cost.circuits ? c.cost.circuits : 1); uint64_t s; double best = HUGE_VAL;
            hyq_vqls_options_init(&o); o.max_iters = 0;
            for (s = 0; s < K; ++s) { outcome_t e; o.seed = 5000000 + 1000 * k + s; e = run_one(&P[k], &o, be); if (e.err < best) best = e.err; }
            best_rand[k] = best;
        }
    }
    {
        double mr, mf, ar, af, mcr, mcf, mbr;
        memcpy(tmp, raw, sizeof(raw)); mr = median(tmp, NM); ar = mean(raw, NM);
        memcpy(tmp, ref, sizeof(ref)); mf = median(tmp, NM); af = mean(ref, NM);
        memcpy(tmp, ctl_raw, sizeof(raw)); mcr = median(tmp, NM);
        memcpy(tmp, ctl_ref, sizeof(raw)); mcf = median(tmp, NM);
        memcpy(tmp, best_rand, sizeof(raw)); mbr = median(tmp, NM);
        printf("vqls 40x 8x8 kappa in [2,10]: raw median %.3e mean %.3e | refined(8) median %.3e mean %.3e | converged %d/40\n", mr, ar, mf, af, conv);
        printf("vqls random control (max_iters=0): raw median %.3e (ratio %.1fx) | refined median %.3e (ratio %.2ex)\n", mcr, mcr / mr, mcf, mcf / mf);
        printf("vqls equal-circuit-budget random search (best of K untrained seeds, informational): raw median %.3e (ratio %.1fx)\n", mbr, mbr / mr);
        for (k = 0; k < NM; ++k) printf("  vqls matrix %2lu raw %.3e refined %.3e control %.3e / %.3e\n", (unsigned long)k, raw[k], ref[k], ctl_raw[k], ctl_ref[k]);
        CHECK(mr <= 0.05 && ar <= 0.05, "raw median/mean <= 0.05 (%.3e / %.3e)", mr, ar);
        CHECK(mf <= 1e-6 && af <= 1e-6, "refined median/mean <= 1e-6 (%.3e / %.3e)", mf, af);
        CHECK(mcr >= 10.0 * mr, "beats random control >= 10x raw (%.1fx)", mcr / mr);
        CHECK(mcf >= 1e4 * mf, "beats random control >= 1e4x refined (%.2ex)", mcf / mf);
    }
    /* refinement must actually run: (a) short training max_iters = 2, (b) tol = 1e-12 below the raw solve accuracy */
    {
        double s8[NM], r8[NM], t12[NM], m8, mr8, m12;
        for (k = 0; k < NM; ++k) {
            outcome_t a, b, c;
            hyq_vqls_options_init(&o); o.seed = 1000 + k; o.max_iters = 2;
            a = run_one(&P[k], &o, be);
            o.refine_passes = 8; b = run_one(&P[k], &o, be);
            hyq_vqls_options_init(&o); o.seed = 1000 + k; o.tol = 1e-12; o.refine_passes = 8;
            c = run_one(&P[k], &o, be);
            CHECK(a.rc == HYQ_OK && b.rc == HYQ_OK && c.rc == HYQ_OK, "refinement runs %lu", (unsigned long)k);
            s8[k] = a.err; r8[k] = b.err; t12[k] = c.err;
        }
        m8 = median(s8, NM); mr8 = median(r8, NM); m12 = median(t12, NM);
        printf("vqls refinement exercised: max_iters=2 raw median %.3e -> refined(8) median %.3e | tol=1e-12 refined(8) median %.3e\n", m8, mr8, m12);
        CHECK(mr8 <= 0.05 * m8, "8 refinement passes after 2-iteration training contract the residual >= 20x (%.3e from %.3e)", mr8, m8);
        CHECK(m12 <= 1e-10, "refinement to tol 1e-12 reaches <= 1e-10 (%.3e)", m12);
    }
    /* purification at 2000 shots per setting */
    for (k = 0; k < NP; ++k) {
        outcome_t a, b;
        hyq_vqls_options_init(&o); o.seed = 2000 + k; o.shots_per_setting = 2000;
        o.purify_state = 1; a = run_one(&P[k], &o, be);
        o.purify_state = 0; b = run_one(&P[k], &o, be);
        CHECK(a.rc == HYQ_OK && b.rc == HYQ_OK, "shots run %lu", (unsigned long)k);
        CHECK(!(a.flags & HYQ_FLAG_EXACT) && !(a.flags & HYQ_FLAG_SYNTHETIC_SHOTS) && a.cost.shots == a.cost.circuits * 2000, "sampled flags / shot accounting");
        s_raw[k] = b.err / a.err; s_ref[k] = b.dir / a.dir; rsr[k] = a.err;
        printf("  vqls shots=2000 matrix %lu: residual purify %.3e plain %.3e | dir err purify %.3e plain %.3e\n", (unsigned long)k, a.err, b.err, a.dir, b.dir);
    }
    {
        double gr, gs, mres;
        memcpy(tmp, s_raw, sizeof(double) * NP); gr = median(tmp, NP);
        memcpy(tmp, s_ref, sizeof(double) * NP); gs = median(tmp, NP);
        memcpy(tmp, rsr, sizeof(double) * NP); mres = median(tmp, NP);
        printf("vqls purification gain at 2000 shots/setting (20 trained solves): residual median %.2fx, solution-direction error median %.2fx (purified residual median %.3e)\n", gr, gs, mres);
        CHECK(gs >= 2.0, "purification reduces the solution-direction error >= 2x (median %.2fx)", gs);
    }
}

/* direct state error of the 2000-shot tomography (max_iters = 0: c o x is the extracted state) vs the exact state */
static double state_err(hyq_backend *be, const prob_t *p, int pur, uint64_t seed) {
    hyq_vqls_options o; hyq_alg *a; const hyq_request *rq = NULL; hyq_report rep; double cs[NMAX], psi[16], ny = 0.0, d = 0.0, pn = 0.0, e = HUGE_VAL;
    size_t i, j, N = p->N;
    hyq_vqls_options_init(&o); o.max_iters = 0; o.purify_state = pur; o.seed = seed; o.shots_per_setting = 2000;
    for (j = 0; j < N; ++j) { double c2 = 0.0; for (i = 0; i < N; ++i) c2 += p->A[i * N + j] * p->A[i * N + j]; cs[j] = sqrt(c2); }
    a = hyq_vqls_new(&p->csr, p->b, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
        hyq_item it; hyq_request er; const hyq_reply *erp;
        memset(&it, 0, sizeof(it)); it.circuit = rq->items[0].circuit; it.theta = rq->items[0].theta; it.kind = HYQ_EXACT_STATE; it.fold = 1;
        er.id = 78; er.nitems = 1; er.items = &it;
        if (be->run(be->self, &er, &erp) == HYQ_OK && erp->results[0].status >= 0) {
            for (i = 0; i < 8; ++i) psi[i] = erp->results[0].state[2 * i];
            if (hyq_run(a, be, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
                for (i = 0; i < N; ++i) { const double y = cs[i] * rep.values[i]; ny += y * y; d += y * psi[i]; pn += psi[i] * psi[i]; }
                e = sqrt(fmax(0.0, 2.0 - 2.0 * fabs(d) / sqrt(ny * pn)));
            }
        }
    }
    if (a) a->destroy(a->self);
    return e;
}
static void test_purification_state(hyq_backend *be) {
    enum { NS = 40 };
    double g[NS], ep[NS], e0[NS], mg, mp, m0; size_t k; prob_t p;
    for (k = 0; k < NS; ++k) {
        prob_random(&p, 8, 4.0);
        ep[k] = state_err(be, &p, 1, 700 + k); e0[k] = state_err(be, &p, 0, 700 + k); g[k] = e0[k] / ep[k];
        CHECK(isfinite(ep[k]) && isfinite(e0[k]), "state error %lu finite", (unsigned long)k);
    }
    mg = median(g, NS); mp = median(ep, NS); m0 = median(e0, NS);
    printf("vqls 2000-shot tomography state error (40 random states): purified median %.3e, diagonal+sign median %.3e, gain median %.2fx\n", mp, m0, mg);
    /* informational: first-order theory gives a gain of about sqrt(D / 2) = 2 for a flat 8-dim state, less for skewed ones */
    CHECK(mg > 1.0, "purification reduces the extracted-state error (median %.2fx)", mg);
}

static void test_coverage(hyq_backend *be) {
    static const size_t Ns[5] = {1, 2, 3, 5, 6};
    hyq_vqls_options o; size_t t;
    for (t = 0; t < 5; ++t) {
        prob_t p; outcome_t r;
        prob_random(&p, Ns[t], 4.0);
        hyq_vqls_options_init(&o); o.refine_passes = 8; o.seed = 300 + t;
        r = run_one(&p, &o, be);
        printf("vqls N=%lu refined residual %.3e\n", (unsigned long)Ns[t], r.err);
        CHECK(r.rc == HYQ_OK && r.err <= 1e-6 && r.conv == 1 && r.qsize == Ns[t], "N=%lu refined residual %.3e <= 1e-6", (unsigned long)Ns[t], r.err);
    }
}

static void test_wrappers_and_faults(hyq_backend *be) {
    prob_t p; hyq_vqls_options o; outcome_t a, b, c; double ro[3] = {0.0, 0.0, 0.0};
    hyq_backend *rf = hyq_readout_fix_new(be, ro, ro, 3); int32_t folds[3] = {1, 3, 5}; hyq_backend *zn = hyq_zne_new(be, folds, 3, HYQ_ZNE_RICHARDSON);
    prob_random(&p, 7, 3.0); hyq_vqls_options_init(&o); o.seed = 9;
    a = run_one(&p, &o, be);
    b = rf ? run_one(&p, &o, rf) : a;
    c = zn ? run_one(&p, &o, zn) : a;
    CHECK(rf && b.rc == HYQ_OK && (b.flags & HYQ_FLAG_MITIGATED) && fabs(b.err - a.err) <= 1e-9 * (1.0 + a.err), "readout_fix composition (identity confusion): %.3e vs %.3e", b.err, a.err);
    CHECK(zn && c.rc == HYQ_OK && (c.flags & HYQ_FLAG_MITIGATED) && c.err <= 0.05, "ZNE composition (noiseless, Richardson 1/3/5): %.3e", c.err);
    CHECK(memcmp(a.x, run_one(&p, &o, be).x, sizeof(a.x)) == 0, "bitwise deterministic for a fixed seed");
    { /* shots > 0 through readout_fix */
        outcome_t d; o.shots_per_setting = 500; d = rf ? run_one(&p, &o, rf) : a;
        CHECK(d.rc == HYQ_OK && !(d.flags & HYQ_FLAG_EXACT) && (d.flags & HYQ_FLAG_MITIGATED), "sampled run through readout_fix"); o.shots_per_setting = 0; }
    if (rf) rf->destroy(rf->self);
    if (zn) zn->destroy(zn->self);
    { /* per-item failure: status < 0 with NULL payload must not be dereferenced */
        static fault_t f; hyq_alg *al; int rc; const hyq_request *rq = NULL;
        memset(&f, 0, sizeof(f)); f.base.abi = HYQ_ABI; f.base.self = &f; f.base.run = fault_run; f.base.error = fault_error; f.base.destroy = fault_destroy; f.inner = be;
        const hyq_reply *frp = NULL;
        /* hyq_run screens these itself; drive next / run / feed by hand so feed's own validation is exercised */
        f.mode = 1; al = hyq_vqls_new(&p.csr, p.b, &o);
        rc = (al && al->next(al->self, &rq) == HYQ_NEED_DATA && f.base.run(f.base.self, rq, &frp) == HYQ_OK) ? al->feed(al->self, frp) : -99;
        CHECK(rc == HYQ_E_BACKEND && al->error(al->self) && strstr(al->error(al->self), "status") && al->next(al->self, &rq) == HYQ_E_BACKEND,
              "item status < 0 with NULL payload -> sticky HYQ_E_BACKEND (%d)", rc);
        if (al) al->destroy(al->self);
        f.mode = 2; al = hyq_vqls_new(&p.csr, p.b, &o);
        rc = (al && al->next(al->self, &rq) == HYQ_NEED_DATA && f.base.run(f.base.self, rq, &frp) == HYQ_OK) ? al->feed(al->self, frp) : -99;
        CHECK(rc == HYQ_E_ARG, "mismatched request id -> HYQ_E_ARG (%d)", rc);
        if (al) al->destroy(al->self);
        f.mode = 1; al = hyq_vqls_new(&p.csr, p.b, &o);
        rc = al ? hyq_run(al, &f.base, NULL, NULL) : -99;
        CHECK(rc < 0, "hyq_run with a failing item stops with an error (%d)", rc);
        if (al) al->destroy(al->self);
        al = hyq_vqls_new(&p.csr, p.b, &o);
        CHECK(al && al->feed(al->self, NULL) == HYQ_E_ARG, "feed(NULL) -> HYQ_E_ARG");
        if (al) al->destroy(al->self);
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(42);
    if (!be) { printf("FAIL: hyq_ref_statevector_new\n"); return 1; }
    test_options_and_errors();
    test_b_zero(be);
    test_extreme_scales(be);
    test_structure_and_tomography(be);
    test_coverage(be);
    test_purification_state(be);
    test_wrappers_and_faults(be);
    test_kill_gate(be);
    be->destroy(be->self);
    printf("vqls checks: %ld, failures: %d\n", g_checks, g_fail);
    printf(g_fail ? "R005 KILL GATE: FAIL\n" : "R005 KILL GATE: PASS\n");
    return g_fail ? 1 : 0;
}
