/* alg/tests/test_qkernel.c - r009 kill gate for hyq_qkernel (fidelity, projected and swap-test Helstrom kernels).

   Truth is computed independently of the solver: feature states |phi(x)> come from the feature map alone through
   the backend's HYQ_EXACT_STATE oracle; overlaps, 1-local Pauli expectations and the Blank et al. identity
   <Z_anc Z_label> = sum_m w_m y_m |<phi(x_m)|phi(x~)>|^(2 n_c) are evaluated on those vectors in this file.
   Learning gates compare against classical baselines computed here: RBF kernel ridge (classification by sign) and
   linear ridge on the raw features. Labels are heap-allocated with exactly n_train entries (ASan catches any read
   of y[m >= n_train]). */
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
static uint64_t g_rng = 0x5EED0009ULL;
static uint64_t rnd(void) { uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }

#define SMAX 2048 /* 2^11 amplitudes */

typedef struct { double re, im; } cpx;

static hyq_op mk(int32_t g, int32_t q0, int32_t q1, double shift) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) o.a[a].param = -1;
    o.a[0].shift = shift;
    return o;
}
static hyq_op par(hyq_op o, int a, int32_t p, double scale, double shift) { o.a[a].param = p; o.a[a].scale = scale; o.a[a].shift = shift; return o; }

/* feature maps */
static hyq_op fa_ops[8], fb_ops[24], fl_ops[16], f11_ops[16];
static hyq_circuit fmA, fmB, fmL, fm11;
static void build_maps(void) {
    size_t w = 0;
    /* fmA: 1 qubit, 2 features: H, RY, PRX (both params), U3 (constant lambda), SX, RZ */
    fa_ops[w++] = mk(HYQ_H, 0, -1, 0.0);
    fa_ops[w++] = par(mk(HYQ_RY, 0, -1, 0.0), 0, 0, 1.0, 0.1);
    { hyq_op o = mk(HYQ_PRX, 0, -1, 0.0); o = par(o, 0, 1, 1.0, 0.0); o = par(o, 1, 0, 0.5, 0.3); fa_ops[w++] = o; }
    { hyq_op o = mk(HYQ_U3, 0, -1, 0.0); o = par(o, 0, 0, 0.8, 0.0); o = par(o, 1, 1, 1.0, 0.0); o.a[2].shift = -0.4; fa_ops[w++] = o; }
    fa_ops[w++] = mk(HYQ_SX, 0, -1, 0.0);
    fa_ops[w++] = par(mk(HYQ_RZ, 0, -1, 0.0), 0, 1, 1.0, 0.0);
    fmA.id = 7001; fmA.nqubits = 1; fmA.nparams = 2; fmA.nops = w; fmA.ops = fa_ops;
    /* fmB: 2 qubits, 2 features, every gate kind with adjoint rules */
    w = 0;
    fb_ops[w++] = mk(HYQ_H, 0, -1, 0.0); fb_ops[w++] = mk(HYQ_H, 1, -1, 0.0);
    fb_ops[w++] = par(mk(HYQ_RZ, 0, -1, 0.0), 0, 0, 1.0, 0.0);
    fb_ops[w++] = par(mk(HYQ_RX, 1, -1, 0.0), 0, 1, 0.9, 0.2);
    fb_ops[w++] = mk(HYQ_CX, 0, 1, 0.0);
    fb_ops[w++] = par(mk(HYQ_RZZ, 0, 1, 0.0), 0, 0, 0.5, 0.5);
    { hyq_op o = par(mk(HYQ_PAULI_ROT, 0, -1, 0.0), 0, 1, 1.0, 0.0); o.x = 3; o.z = 2; fb_ops[w++] = o; } /* X0 Y1 */
    fb_ops[w++] = mk(HYQ_ECR, 0, 1, 0.0);
    fb_ops[w++] = par(mk(HYQ_RY, 1, -1, 0.0), 0, 0, 1.0, 0.0);
    fb_ops[w++] = mk(HYQ_SX, 1, -1, 0.0);
    fb_ops[w++] = mk(HYQ_CZ, 0, 1, 0.0);
    fb_ops[w++] = mk(HYQ_SWAP, 0, 1, 0.0);
    { hyq_op o = mk(HYQ_PRX, 0, -1, 0.0); o = par(o, 0, 1, 1.0, 0.0); o.a[1].shift = 0.3; fb_ops[w++] = o; }
    { hyq_op o = mk(HYQ_U3, 1, -1, 0.0); o = par(o, 0, 0, 1.0, 0.0); o = par(o, 1, 1, 1.0, 0.0); o.a[2].shift = 0.2; fb_ops[w++] = o; }
    fb_ops[w++] = mk(HYQ_S, 0, -1, 0.0); fb_ops[w++] = mk(HYQ_SDG, 1, -1, 0.0);
    fb_ops[w++] = mk(HYQ_Y, 0, -1, 0.0); fb_ops[w++] = mk(HYQ_X, 1, -1, 0.0); fb_ops[w++] = mk(HYQ_Z, 0, -1, 0.0);
    fb_ops[w++] = par(mk(HYQ_RX, 0, -1, 0.0), 0, 1, -0.7, 0.0);
    fmB.id = 7002; fmB.nqubits = 2; fmB.nparams = 2; fmB.nops = w; fmB.ops = fb_ops;
    /* fmL: learning map, 2 qubits, 2 features (U3, PRX, ECR, SX on the data path) */
    w = 0;
    fl_ops[w++] = mk(HYQ_H, 0, -1, 0.0); fl_ops[w++] = mk(HYQ_H, 1, -1, 0.0);
    { hyq_op o = mk(HYQ_U3, 0, -1, 0.0); o = par(o, 0, 0, 1.3, 0.0); o = par(o, 1, 1, 0.9, 0.0); o.a[2].shift = 0.3; fl_ops[w++] = o; }
    { hyq_op o = mk(HYQ_PRX, 1, -1, 0.0); o = par(o, 0, 1, 1.3, 0.0); o = par(o, 1, 0, 0.7, -0.2); fl_ops[w++] = o; }
    fl_ops[w++] = mk(HYQ_ECR, 0, 1, 0.0);
    fl_ops[w++] = mk(HYQ_SX, 0, -1, 0.0);
    fl_ops[w++] = par(mk(HYQ_RZ, 0, -1, 0.0), 0, 1, 0.8, 0.0);
    fl_ops[w++] = par(mk(HYQ_RY, 1, -1, 0.0), 0, 0, 0.8, 0.0);
    fmL.id = 7003; fmL.nqubits = 2; fmL.nparams = 2; fmL.nops = w; fmL.ops = fl_ops;
    /* fm11: 11 qubits (COUNTS fallback) */
    w = 0;
    { int q; for (q = 0; q < 11; ++q) f11_ops[w++] = par(mk(HYQ_RY, q, -1, 0.0), 0, q & 1, 0.15, 0.0); }
    f11_ops[w++] = mk(HYQ_CX, 0, 1, 0.0);
    fm11.id = 7004; fm11.nqubits = 11; fm11.nparams = 2; fm11.nops = w; fm11.ops = f11_ops;
}

static int state(hyq_backend *be, const hyq_circuit *fm, const double *x, cpx *psi) {
    hyq_item it; hyq_request rq; const hyq_reply *rp; size_t i;
    memset(&it, 0, sizeof(it)); it.circuit = fm; it.theta = x; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    rq.id = 4242; rq.nitems = 1; rq.items = &it;
    if (be->run(be->self, &rq, &rp) != HYQ_OK || rp->results[0].status < 0) return -1;
    for (i = 0; i < ((size_t)1 << fm->nqubits); ++i) { psi[i].re = rp->results[0].state[2 * i]; psi[i].im = rp->results[0].state[2 * i + 1]; }
    return 0;
}
static double ovl2(const cpx *a, const cpx *b, size_t d) {
    double r = 0.0, im = 0.0; size_t i;
    for (i = 0; i < d; ++i) { r += a[i].re * b[i].re + a[i].im * b[i].im; im += a[i].re * b[i].im - a[i].im * b[i].re; }
    return r * r + im * im;
}
static double pexp(const cpx *psi, size_t d, uint64_t x, uint64_t z) {
    const int ny = popc(x & z) & 3; double acc = 0.0; size_t b;
    for (b = 0; b < d; ++b) { /* <psi| P |psi>,  P|b> = i^ny (-1)^popc(z&b) |b^x> */
        const double sg = (popc(z & b) & 1) ? -1.0 : 1.0; const cpx u = psi[b ^ x], v = psi[b];
        const double re = u.re * v.re + u.im * v.im, im = u.re * v.im - u.im * v.re; /* conj(u) v */
        switch (ny) { case 0: acc += sg * re; break; case 1: acc -= sg * im; break; case 2: acc -= sg * re; break; default: acc += sg * im; }
    }
    return acc;
}
/* exact kernel matrix from statevectors */
static void exact_K(hyq_backend *be, const hyq_circuit *fm, const double *X, size_t N, int copies, double *K) {
    static cpx S[64][SMAX]; size_t i, j; const size_t d = (size_t)1 << fm->nqubits;
    for (i = 0; i < N; ++i) state(be, fm, X + i * (size_t)fm->nparams, S[i]);
    for (i = 0; i < N; ++i) for (j = 0; j < N; ++j) K[i * N + j] = pow(ovl2(S[i], S[j], d), copies);
}

typedef struct { int rc; hyq_report rep; uint32_t flags; size_t nitems, nq_circ; const hyq_circuit *circ; double vals[4096]; double err; size_t nv; } run_t;
static run_t run_k(hyq_backend *be, const hyq_circuit *fm, const double *X, size_t N, const double *y, const hyq_qkernel_options *o) {
    run_t r; hyq_alg *a; const hyq_request *rq; size_t i;
    memset(&r, 0, sizeof(r)); r.rc = -99;
    a = hyq_qkernel_new(fm, X, N, (size_t)fm->nparams, y, o);
    if (!a) return r;
    if (a->next(a->self, &rq) == HYQ_NEED_DATA) { r.nitems = rq->nitems; r.nq_circ = (size_t)rq->items[0].circuit->nqubits; }
    r.rc = hyq_run(a, be, NULL, NULL);
    if (r.rc == HYQ_OK && a->report(a->self, &r.rep) == HYQ_OK) {
        r.nv = r.rep.nvalues; r.err = r.rep.error; r.flags = r.rep.flags;
        for (i = 0; i < r.nv && i < 4096; ++i) r.vals[i] = r.rep.values[i];
        CHECK(r.rep.converged == 1 && r.rep.problem_size == N && r.rep.quantum_size == N, "report sizes / converged");
    } else if (r.rc == HYQ_OK) r.rc = -98;
    a->destroy(a->self);
    return r;
}
static double *labels(const double *src, size_t M) { double *y = (double *)malloc(M * sizeof(double)); memcpy(y, src, M * sizeof(double)); return y; }

/* ------------------------------------------------------------------ Helstrom */
static void helstrom_case(hyq_backend *be, const char *name, const hyq_circuit *fm, size_t M, size_t N, int nc, const double *ysrc,
                          const double *w, size_t expect_q, uint64_t shots) {
    static double X[64 * 2]; static cpx S[64][SMAX];
    hyq_qkernel_options o; double *y = labels(ysrc, M), maxd = 0.0, maxz = 0.0; size_t i, m, t; run_t r;
    const size_t d = (size_t)1 << fm->nqubits, off = M < N ? M : 0, nout = M < N ? N - M : M;
    for (i = 0; i < N * 2; ++i) X[i] = 2.0 * urand() - 1.0;
    hyq_qkernel_options_init(&o);
    o.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER; o.task_kind = HYQ_KERNEL_TASK_HELSTROM; o.fidelity_copies = nc;
    o.n_train = M; o.sample_weights = w; o.shots_per_entry = shots;
    r = run_k(be, fm, X, N, y, &o);
    for (i = 0; i < N; ++i) state(be, fm, X + i * 2, S[i]);
    for (t = 0; t < nout; ++t) {
        double z = 0.0;
        for (m = 0; m < M; ++m) z += (w ? w[m] : 1.0 / (double)M) * ysrc[m] * pow(ovl2(S[m], S[off + t], d), nc);
        if (t < r.nv) { maxd = fmax(maxd, fabs(r.vals[t] - z)); maxz = fmax(maxz, fabs(z)); }
    }
    printf("qkernel Helstrom %-34s qubits %2lu  outputs %2lu  shots %-6lu: max |<ZaZl> - exact| = %.3e (max |exact| %.3f)  error %.3e\n",
           name, (unsigned long)r.nq_circ, (unsigned long)nout, (unsigned long)shots, maxd, maxz, r.err);
    CHECK(r.rc == HYQ_OK && r.nv == nout && r.nitems == nout, "%s: runs, nvalues = n_out", name);
    CHECK(r.nq_circ == expect_q, "%s: %lu qubits (expected %lu)", name, (unsigned long)r.nq_circ, (unsigned long)expect_q);
    if (!shots) {
        CHECK(maxd <= 1e-12, "%s: <Z_anc Z_label> matches sum w y |<phi|phi~>|^(2 n_c) (%.3e)", name, maxd);
        CHECK(r.err == 0.0 && (r.flags & HYQ_FLAG_EXACT), "%s: exact, error 0", name);
    } else {
        CHECK(r.err > 0.0 && r.err <= 1.0 / sqrt((double)shots - 1.0) + 1e-12, "%s: shot std-error %.3e (unbiased: <= 1/sqrt(shots - 1))", name, r.err);
        CHECK(maxd <= 5.0 * r.err, "%s: shots within 5 std-errors (%.3e vs %.3e)", name, maxd, r.err);
        CHECK((r.flags & (HYQ_FLAG_EXACT | HYQ_FLAG_SYNTHETIC_SHOTS)) == 0, "%s: real shots", name);
    }
    free(y);
}

/* ------------------------------------------------------------------ classical baselines */
static int gsolve(double *A, double *b, size_t n) { /* Gaussian elimination, partial pivoting; A, b destroyed, x in b */
    size_t i, j, k;
    for (k = 0; k < n; ++k) {
        size_t p = k; for (i = k + 1; i < n; ++i) if (fabs(A[i * n + k]) > fabs(A[p * n + k])) p = i;
        if (fabs(A[p * n + k]) < 1e-300) return -1;
        if (p != k) { for (j = 0; j < n; ++j) { double t = A[k * n + j]; A[k * n + j] = A[p * n + j]; A[p * n + j] = t; } { double t = b[k]; b[k] = b[p]; b[p] = t; } }
        for (i = k + 1; i < n; ++i) { const double f = A[i * n + k] / A[k * n + k]; for (j = k; j < n; ++j) A[i * n + j] -= f * A[k * n + j]; b[i] -= f * b[k]; }
    }
    for (k = n; k-- > 0;) { double s = b[k]; for (j = k + 1; j < n; ++j) s -= A[k * n + j] * b[j]; b[k] = s / A[k * n + k]; }
    return 0;
}
/* kernel ridge with the RBF kernel exp(-g |x - x'|^2) (g > 0) or linear ridge with bias (g == 0); predictions on test */
static void baseline(const double *X, const double *y, size_t M, size_t N, double g, double lam, double *pred) {
    static double A[200 * 200], b[200]; size_t i, j, k;
    if (g > 0.0) {
        for (i = 0; i < M; ++i) for (j = 0; j < M; ++j) {
            const double d0 = X[2 * i] - X[2 * j], d1 = X[2 * i + 1] - X[2 * j + 1];
            A[i * M + j] = exp(-g * (d0 * d0 + d1 * d1)) + (i == j ? lam : 0.0);
        }
        for (i = 0; i < M; ++i) b[i] = y[i];
        gsolve(A, b, M);
        for (k = M; k < N; ++k) {
            double f = 0.0;
            for (i = 0; i < M; ++i) { const double d0 = X[2 * k] - X[2 * i], d1 = X[2 * k + 1] - X[2 * i + 1]; f += b[i] * exp(-g * (d0 * d0 + d1 * d1)); }
            pred[k - M] = f;
        }
    } else { /* features (1, x0, x1) */
        double F[3]; memset(A, 0, 9 * sizeof(double)); memset(b, 0, 3 * sizeof(double));
        for (k = 0; k < M; ++k) { F[0] = 1; F[1] = X[2 * k]; F[2] = X[2 * k + 1]; for (i = 0; i < 3; ++i) { b[i] += F[i] * y[k]; for (j = 0; j < 3; ++j) A[i * 3 + j] += F[i] * F[j]; } }
        for (i = 0; i < 3; ++i) A[i * 3 + i] += lam;
        gsolve(A, b, 3);
        for (k = M; k < N; ++k) pred[k - M] = b[0] + b[1] * X[2 * k] + b[2] * X[2 * k + 1];
    }
}
static double acc_of(const double *pred, const double *y, size_t n) { size_t i, c = 0; for (i = 0; i < n; ++i) c += pred[i] * y[i] > 0.0; return (double)c / (double)n; }
static double rmse_of(const double *pred, const double *y, size_t n) { size_t i; double s = 0.0; for (i = 0; i < n; ++i) s += (pred[i] - y[i]) * (pred[i] - y[i]); return sqrt(s / (double)n); }

#define LM 150
#define LN 300
static double LX[LN * 2], Ly[LN];
static void dataset(int kind) {
    size_t i;
    for (i = 0; i < LN; ++i) {
        double x0, x1, v;
        for (;;) {
            x0 = 2.0 * urand() - 1.0; x1 = 2.0 * urand() - 1.0;
            if (kind == 0) { v = x0 * x0 + x1 * x1 - 0.5; if (fabs(v) >= 0.05) break; }      /* circle, margin 0.05 */
            else if (kind == 1) { v = x0 * x1; if (fabs(v) >= 0.02) break; }                 /* XOR, margin 0.02 */
            else { v = 0.0; break; }
        }
        LX[2 * i] = x0; LX[2 * i + 1] = x1;
        Ly[i] = kind == 0 ? (v < 0.0 ? 1.0 : -1.0) : kind == 1 ? (v > 0.0 ? 1.0 : -1.0) : sin(1.5 * x0) * cos(x1) + 0.3 * x0 * x1;
    }
}
static void learn_gate(hyq_backend *be, const char *dname, int dkind, int32_t kk, int32_t task, double par1, double lam, double rbf_g) {
    hyq_qkernel_options o; double *y; run_t r; double pr[LN], q = 0.0, rbf = 0.0, lin = 0.0; const int cls = task == HYQ_KERNEL_TASK_SVM;
    dataset(dkind);
    y = labels(Ly, LM);
    hyq_qkernel_options_init(&o);
    o.kernel_kind = kk; o.task_kind = task; o.n_train = LM; o.reg_lambda = lam; o.clip_psd = 1;
    if (kk == HYQ_KERNEL_PROJECTED) o.rbf_gamma = par1; else o.fidelity_copies = (int32_t)par1;
    r = run_k(be, &fmL, LX, LN, y, &o);
    CHECK(r.rc == HYQ_OK && r.nv == LN - LM, "%s: runs", dname);
    q = cls ? acc_of(r.vals, Ly + LM, LN - LM) : rmse_of(r.vals, Ly + LM, LN - LM);
    baseline(LX, Ly, LM, LN, rbf_g, cls ? 1e-3 : 1e-4, pr); rbf = cls ? acc_of(pr, Ly + LM, LN - LM) : rmse_of(pr, Ly + LM, LN - LM);
    baseline(LX, Ly, LM, LN, 0.0, 1e-6, pr); lin = cls ? acc_of(pr, Ly + LM, LN - LM) : rmse_of(pr, Ly + LM, LN - LM);
    printf("qkernel %-10s %-4s %-26s: test %s %.4f (train %s %.4f) | classical RBF %.4f, linear %.4f\n",
           kk == HYQ_KERNEL_FIDELITY ? (o.fidelity_copies == 2 ? "FIDELITY^2" : "FIDELITY") : "PROJECTED", cls ? "SVM" : "KRR", dname, cls ? "acc" : "RMSE", q,
           cls ? "err" : "RMSE", r.err, rbf, lin);
    if (cls) CHECK(q >= 0.95, "%s %s: test accuracy %.4f >= 0.95", dname, kk == HYQ_KERNEL_FIDELITY ? "FIDELITY" : "PROJECTED", q);
    else CHECK(q <= 0.05, "%s %s: test RMSE %.4f <= 0.05", dname, kk == HYQ_KERNEL_FIDELITY ? "FIDELITY" : "PROJECTED", q);
    free(y);
}

/* ------------------------------------------------------------------ validation / layout / faults */
static void test_validation(void) {
    static double X[8 * 2]; double yv[4] = {1, -1, 1, -1}, wbad[2] = {0.6, 0.6}, wneg[2] = {1.5, -0.5}, wnan[2] = {NAN, 1.0};
    hyq_qkernel_options o, b; hyq_alg *a; hyq_circuit fc; hyq_op bo[2]; size_t i;
    for (i = 0; i < 16; ++i) X[i] = 0.1 * (double)i;
    hyq_qkernel_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.kernel_kind == HYQ_KERNEL_FIDELITY && o.task_kind == HYQ_KERNEL_TASK_GRAM_ONLY && o.fidelity_copies == 1
          && o.clip_psd == 1 && o.rbf_gamma == 1.0 && o.reg_lambda == 1e-3 && o.sample_weights == NULL && o.shots_per_entry == 0 && o.n_train == 0 && o.seed == 1, "options_init defaults");
    a = hyq_qkernel_new(&fmB, X, 4, 2, NULL, &o); CHECK(a != NULL, "valid GRAM_ONLY"); if (a) a->destroy(a->self);
    CHECK(!hyq_qkernel_new(NULL, X, 4, 2, NULL, &o) && !hyq_qkernel_new(&fmB, NULL, 4, 2, NULL, &o) && !hyq_qkernel_new(&fmB, X, 4, 2, NULL, NULL), "NULL args");
    b = o; b.struct_size = 4; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, NULL, &b), "struct_size");
    CHECK(!hyq_qkernel_new(&fmB, X, 0, 2, NULL, &o) && !hyq_qkernel_new(&fmB, X, 4, 0, NULL, &o), "nsamples / nfeatures 0");
    CHECK(!hyq_qkernel_new(&fmB, X, 4, 3, NULL, &o), "nparams != nfeatures");
    fc = fmB; fc.nqubits = 0; CHECK(!hyq_qkernel_new(&fc, X, 4, 2, NULL, &o), "nqubits 0");
    fc = fmB; fc.nqubits = 63; CHECK(!hyq_qkernel_new(&fc, X, 4, 2, NULL, &o), "nqubits 63");
    b = o; b.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER; b.task_kind = HYQ_KERNEL_TASK_SVM; b.n_train = 2; CHECK(!hyq_qkernel_new(&fmA, X, 4, 2, yv, &b), "SWAP requires HELSTROM");
    b = o; b.kernel_kind = HYQ_KERNEL_FIDELITY; b.task_kind = HYQ_KERNEL_TASK_HELSTROM; b.n_train = 2; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, yv, &b), "HELSTROM requires SWAP");
    b = o; b.kernel_kind = 4; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, NULL, &b), "bad kernel kind");
    b = o; b.task_kind = 7; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, NULL, &b), "bad task kind");
    b = o; b.fidelity_copies = 0; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, NULL, &b), "fidelity_copies 0");
    b = o; b.clip_psd = 2; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, NULL, &b), "clip_psd 2");
    b = o; b.kernel_kind = HYQ_KERNEL_PROJECTED; b.rbf_gamma = 0.0; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, NULL, &b), "PROJECTED gamma 0");
    b = o; b.kernel_kind = HYQ_KERNEL_PROJECTED; b.rbf_gamma = NAN; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, NULL, &b), "PROJECTED gamma NaN");
    b = o; b.task_kind = HYQ_KERNEL_TASK_KRR; b.n_train = 2; b.reg_lambda = 0.0; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, yv, &b), "KRR lambda 0");
    b = o; b.task_kind = HYQ_KERNEL_TASK_SVM; b.n_train = 2; b.reg_lambda = -1.0; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, yv, &b), "SVM lambda < 0");
    b = o; b.task_kind = HYQ_KERNEL_TASK_KRR; b.n_train = 2; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, NULL, &b), "KRR without labels");
    b = o; b.task_kind = HYQ_KERNEL_TASK_KRR; b.n_train = 0; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, yv, &b), "KRR n_train 0");
    b = o; b.task_kind = HYQ_KERNEL_TASK_KRR; b.n_train = 5; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, yv, &b), "n_train > nsamples");
    b = o; b.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER; b.task_kind = HYQ_KERNEL_TASK_HELSTROM; b.n_train = 2;
    { hyq_qkernel_options c = b; c.sample_weights = wbad; CHECK(!hyq_qkernel_new(&fmA, X, 4, 2, yv, &c), "weights sum != 1"); }
    { hyq_qkernel_options c = b; c.sample_weights = wneg; CHECK(!hyq_qkernel_new(&fmA, X, 4, 2, yv, &c), "negative weight"); }
    { hyq_qkernel_options c = b; c.sample_weights = wnan; CHECK(!hyq_qkernel_new(&fmA, X, 4, 2, yv, &c), "NaN weight"); }
    { double yb[2] = {1.0, 0.5}; CHECK(!hyq_qkernel_new(&fmA, X, 4, 2, yb, &b), "HELSTROM label not +-1"); }
    { double yb[2] = {1.0, -1.0 + 1e-6}; hyq_qkernel_options c = o; c.task_kind = HYQ_KERNEL_TASK_SVM; c.n_train = 2; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, yb, &c), "SVM label not +-1"); }
    { double yb[2] = {1.0, NAN}; hyq_qkernel_options c = o; c.task_kind = HYQ_KERNEL_TASK_KRR; c.n_train = 2; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, yb, &c), "KRR NaN label"); }
    { hyq_qkernel_options c = b; c.fidelity_copies = 7; CHECK(!hyq_qkernel_new(&fmA, X, 4, 2, yv, &c), "SWAP qubits > 16 (1+1+14+14+1)"); }
    { hyq_qkernel_options c = b; c.fidelity_copies = 4; c.n_train = 3; CHECK(!hyq_qkernel_new(&fmB, X, 4, 2, yv, &c), "SWAP qubits > 16 (1+2+8+8+1)"); }
    { hyq_qkernel_options c = b; c.fidelity_copies = 3; c.n_train = 3; a = hyq_qkernel_new(&fmB, X, 4, 2, yv, &c); CHECK(a != NULL, "SWAP exactly 16 qubits (1+2+6+6+1) accepted"); if (a) a->destroy(a->self); }
    { hyq_qkernel_options c = b; c.fidelity_copies = 3; c.n_train = 2; a = hyq_qkernel_new(&fmB, X, 4, 2, yv, &c); CHECK(a != NULL, "SWAP 15 qubits accepted"); if (a) a->destroy(a->self); }
    CHECK(!hyq_qkernel_new(&fm11, X, 4, 2, NULL, &o), "FIDELITY n_q > 10 needs shots");
    { hyq_qkernel_options c = o; c.shots_per_entry = 100; a = hyq_qkernel_new(&fm11, X, 4, 2, NULL, &c); CHECK(a != NULL, "FIDELITY n_q > 10 with shots (COUNTS)"); if (a) a->destroy(a->self); }
    { double Xn[8]; memcpy(Xn, X, sizeof(Xn)); Xn[3] = NAN; CHECK(!hyq_qkernel_new(&fmB, Xn, 4, 2, NULL, &o), "NaN feature"); }
    bo[0] = par(mk(HYQ_RY, 0, -1, 0.0), 0, 2, 1.0, 0.0); fc = fmB; fc.nops = 1; fc.ops = bo; CHECK(!hyq_qkernel_new(&fc, X, 4, 2, NULL, &o), "param index >= nfeatures");
    bo[0] = mk(HYQ_RY, 2, -1, 0.3); CHECK(!hyq_qkernel_new(&fc, X, 4, 2, NULL, &o), "qubit out of range");
    bo[0] = mk(HYQ_CX, 1, 1, 0.0); CHECK(!hyq_qkernel_new(&fc, X, 4, 2, NULL, &o), "CX on one qubit");
    bo[0] = mk(HYQ_RY, 0, -1, HUGE_VAL); CHECK(!hyq_qkernel_new(&fc, X, 4, 2, NULL, &o), "infinite shift");
    bo[0] = par(mk(HYQ_RY, 0, -1, 0.0), 0, 0, NAN, 0.0); CHECK(!hyq_qkernel_new(&fc, X, 4, 2, NULL, &o), "NaN scale");
    bo[0] = mk(HYQ_RY, 0, -1, 0.3); bo[0].a[0].scale = NAN; a = hyq_qkernel_new(&fc, X, 4, 2, NULL, &o); CHECK(a != NULL, "NaN scale on a constant angle is ignored"); if (a) a->destroy(a->self);
    { hyq_op big = par(mk(HYQ_RY, 0, -1, 0.0), 0, 0, 1e308, 0.0); double Xb[4] = {1e10, 0, 1e10, 0}; hyq_qkernel_options c = b;
      fc = fmA; fc.nops = 1; fc.ops = &big; CHECK(!hyq_qkernel_new(&fc, Xb, 2, 2, yv, &c), "SWAP: overflowing multiplexed angle"); }
}

static void test_layout(void) {
    static double X[6 * 2]; double y[3] = {1, -1, 1}; hyq_qkernel_options o; hyq_alg *a; const hyq_request *rq; size_t i, j;
    for (i = 0; i < 12; ++i) X[i] = 0.05 * (double)i - 0.2;
    hyq_qkernel_options_init(&o);
    a = hyq_qkernel_new(&fmB, X, 6, 2, NULL, &o);
    if (!a || a->next(a->self, &rq) != HYQ_NEED_DATA) { CHECK(0, "layout FIDELITY"); if (a) a->destroy(a->self); return; }
    {
        const hyq_circuit *c = rq->items[0].circuit; const hyq_op *op = c->ops; const size_t n = fmB.nops; int ok = 1;
        CHECK(rq->nitems == 15, "FIDELITY GRAM: N(N-1)/2 = 15 items (%lu)", (unsigned long)rq->nitems);
        CHECK(c->nparams == 4 && c->nqubits == 2 && c->nops == 2 * n + 1, "FIDELITY circuit: U then U^dagger, the one SX expands to X, SX (%lu ops)", (unsigned long)c->nops);
        for (i = 0; i < n; ++i) ok &= op[i].gate == fmB.ops[i].gate && op[i].a[0].param == fmB.ops[i].a[0].param;
        CHECK(ok, "FIDELITY: forward part is the feature map");
        CHECK(op[n].gate == HYQ_RX && op[n].a[0].param == 3 && op[n].a[0].scale == 0.7, "adjoint starts with the last op negated, params shifted by nf");
        CHECK(op[n + 1].gate == HYQ_Z && op[n + 4].gate == HYQ_S && op[n + 5].gate == HYQ_SDG, "adjoint: S <-> SDG (reversed)");
        CHECK(op[n + 6].gate == HYQ_U3 && op[n + 6].a[0].scale == -1.0 && op[n + 6].a[0].param == 2 && op[n + 6].a[1].shift == -0.2 && op[n + 6].a[1].param < 0
              && op[n + 6].a[2].param == 3 && op[n + 6].a[2].scale == -1.0, "adjoint: U3(-t, -l, -p)");
        CHECK(op[n + 7].gate == HYQ_PRX && op[n + 7].a[0].scale == -1.0 && op[n + 7].a[1].shift == 0.3, "adjoint: PRX(-t, +p)");
        CHECK(op[n + 10].gate == HYQ_X && op[n + 10].q[0] == 1 && op[n + 11].gate == HYQ_SX && op[n + 11].q[0] == 1, "adjoint: SX -> X, SX");
        CHECK(op[n + 13].gate == HYQ_ECR, "adjoint: ECR unchanged");
        CHECK(op[n + 14].gate == HYQ_PAULI_ROT && op[n + 14].x == 3 && op[n + 14].z == 2 && op[n + 14].a[0].scale == -1.0, "adjoint: PAULI_ROT negated");
        CHECK(op[n + 15].gate == HYQ_RZZ && op[n + 15].a[0].scale == -0.5 && op[n + 15].a[0].shift == -0.5, "adjoint: RZZ negated (scale and shift)");
        {
            const hyq_item *it = &rq->items[0]; const hyq_observable *ob = it->obs;
            ok = it->kind == HYQ_AVERAGES && it->nobs == 1 && ob->nterms == 4 && it->fold == 1 && it->tail == NULL;
            for (j = 0; j < 4 && ok; ++j) ok &= ob->terms[j].x == 0 && ob->terms[j].z == j && ob->terms[j].coeff == 0.25;
            CHECK(ok, "FIDELITY: |0><0| = 2^-n sum_S Z_S");
            CHECK(it->theta[0] == X[0] && it->theta[2] == X[2] && rq->items[1].theta[0] == X[0] && rq->items[1].theta[2] == X[4], "theta = [x_j, x_i]");
        }
    }
    a->destroy(a->self);
    o.task_kind = HYQ_KERNEL_TASK_KRR; o.n_train = 3;
    a = hyq_qkernel_new(&fmB, X, 6, 2, y, &o);
    CHECK(a && a->next(a->self, &rq) == HYQ_NEED_DATA && rq->nitems == 3 + 9, "KRR: train pairs + test-vs-train only (12)");
    if (a) a->destroy(a->self);
    hyq_qkernel_options_init(&o); o.kernel_kind = HYQ_KERNEL_PROJECTED;
    a = hyq_qkernel_new(&fmB, X, 6, 2, NULL, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
        const hyq_item *it = rq->items; int ok = rq->nitems == 18;
        for (i = 0; i < 6; ++i) ok &= it[3 * i].theta == it[3 * i + 1].theta && it[3 * i].theta == it[3 * i + 2].theta && it[3 * i].circuit == it[3 * i + 2].circuit;
        CHECK(ok, "PROJECTED: 3 adjacent items per sample sharing (circuit, x_i)");
        CHECK(it[0].tail && it[0].tail->nops == 2 && it[0].tail->ops[0].gate == HYQ_H && it[1].tail->nops == 4 && it[1].tail->ops[0].gate == HYQ_SDG && it[1].tail->ops[1].gate == HYQ_H && it[2].tail == NULL, "PROJECTED tails X: H, Y: SDG H, Z: none");
        CHECK(it[0].nobs == 2 && it[0].obs[1].terms[0].z == 2 && it[0].obs[1].terms[0].x == 0, "PROJECTED observables Z_q");
    } else CHECK(0, "layout PROJECTED");
    if (a) a->destroy(a->self);
    hyq_qkernel_options_init(&o); o.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER; o.task_kind = HYQ_KERNEL_TASK_HELSTROM; o.n_train = 2;
    a = hyq_qkernel_new(&fmA, X, 6, 2, y, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
        const hyq_circuit *c = rq->items[0].circuit; size_t ncx = 0, nt = 0;
        for (i = 0; i < c->nops; ++i) { ncx += c->ops[i].gate == HYQ_CX; nt += c->ops[i].gate == HYQ_RZ && fabs(fabs(c->ops[i].a[0].shift) - 3.14159265358979323846 / 4) < 1e-15; }
        CHECK(c->nqubits == 5 && rq->nitems == 4, "SWAP M=2 n_q=1 n_c=1: 5 qubits, 4 test items");
        CHECK(rq->items[0].nobs == 1 && rq->items[0].obs[0].nterms == 1 && rq->items[0].obs[0].terms[0].z == 0x11 && rq->items[0].obs[0].terms[0].x == 0 && rq->items[0].obs[0].terms[0].coeff == 1.0, "SWAP observable Z_anc Z_label");
        CHECK(nt >= 7, "SWAP: Toffoli T gates are RZ(+-pi/4) (%lu)", (unsigned long)nt);
        CHECK(c->ops[c->nops - 1].gate == HYQ_H && c->ops[c->nops - 1].q[0] == 0, "SWAP ends with H(anc)");
        CHECK(rq->items[1].theta == rq->items[0].theta + 2, "SWAP: item theta = test sample");
        (void)ncx;
    } else CHECK(0, "layout SWAP");
    if (a) a->destroy(a->self);
}

static hyq_alg *fresh(const hyq_circuit *fm, uint64_t shots, const hyq_request **rq) {
    static double X[3 * 2] = {0.1, 0.2, 0.3, -0.4, 0.5, 0.6}; hyq_qkernel_options o; hyq_alg *a;
    hyq_qkernel_options_init(&o); o.shots_per_entry = shots;
    a = hyq_qkernel_new(fm, X, 3, 2, NULL, &o);
    if (a && a->next(a->self, rq) != HYQ_NEED_DATA) { a->destroy(a->self); a = NULL; }
    return a;
}
static void test_faults(void) {
    const hyq_request *rq; hyq_alg *a; hyq_reply rp; hyq_result res[3]; double mean[3] = {0.5, 0.5, 0.5}; hyq_report rep; int w;
    uint64_t keys[3][2], cnt[3][2];
    memset(&rp, 0, sizeof(rp));
    a = fresh(&fmB, 0, &rq); if (!a) { CHECK(0, "faults: construct"); return; }
    CHECK(a->report(a->self, &rep) == HYQ_E_ARG, "report before data -> E_ARG");
    memset(res, 0, sizeof(res)); res[1].status = HYQ_E_BACKEND; res[0].mean = mean; res[2].mean = mean;
    rp.request_id = rq->id; rp.nitems = 3; rp.results = res;
    CHECK(a->feed(a->self, &rp) == HYQ_E_BACKEND, "status < 0 propagates");
    CHECK(a->next(a->self, &rq) == HYQ_E_BACKEND && a->report(a->self, &rep) == HYQ_E_BACKEND, "failure is sticky");
    a->destroy(a->self);
    a = fresh(&fmB, 0, &rq); memset(res, 0, sizeof(res)); res[0].mean = mean; res[2].mean = mean; rp.request_id = rq->id;
    CHECK(a->feed(a->self, &rp) == HYQ_E_BACKEND, "mean NULL -> E_BACKEND"); a->destroy(a->self);
    { double bad[1] = {NAN}; a = fresh(&fmB, 0, &rq); res[1].mean = bad; rp.request_id = rq->id;
      CHECK(a->feed(a->self, &rp) == HYQ_E_NUMERIC, "NaN mean -> E_NUMERIC"); a->destroy(a->self); res[1].mean = mean; }
    a = fresh(&fmB, 0, &rq); rp.request_id = rq->id + 9; CHECK(a->feed(a->self, &rp) == HYQ_E_ARG, "wrong id -> E_ARG"); a->destroy(a->self);
    a = fresh(&fmB, 0, &rq); rp.request_id = rq->id; rp.nitems = 2; CHECK(a->feed(a->self, &rp) == HYQ_E_ARG, "count mismatch -> E_ARG"); a->destroy(a->self); rp.nitems = 3;
    a = fresh(&fmB, 0, &rq); rp.request_id = rq->id;
    CHECK(a->feed(a->self, &rp) == HYQ_DONE, "fake reply accepted");
    CHECK(a->report(a->self, &rep) == HYQ_OK && rep.nvalues == 9 && fabs(rep.values[1] - 0.5) < 1e-12 && fabs(rep.values[0] - 1.0) < 1e-12, "fake reply -> K (PSD clip of a PSD K is the identity map)");
    CHECK(a->feed(a->self, &rp) == HYQ_E_ARG && a->report(a->self, &rep) == HYQ_E_ARG, "second feed -> E_ARG (sticky)");
    CHECK(a->error(NULL) != NULL, "error(NULL) safe");
    a->destroy(a->self);
    { double mo[3] = {1.2, -0.1, 0.5}; hyq_qkernel_options o; static double X[6] = {0.1, 0.2, 0.3, -0.4, 0.5, 0.6};
      hyq_qkernel_options_init(&o); o.clip_psd = 0; a = hyq_qkernel_new(&fmB, X, 3, 2, NULL, &o);
      if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
          res[0].mean = mo; res[1].mean = mo + 1; res[2].mean = mo + 2; rp.request_id = rq->id;
          CHECK(a->feed(a->self, &rp) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK && rep.values[3] == 1.0 && rep.values[6] == 0.0, "p_0 clamped to [0, 1]");
      } else CHECK(0, "clamp case");
      if (a) a->destroy(a->self);
      res[0].mean = res[1].mean = res[2].mean = mean; }
    /* COUNTS fallback (11 qubits) */
    for (w = 0; w < 7; ++w) {
        int j, rc, expect;
        for (j = 0; j < 3; ++j) { keys[j][0] = 0; keys[j][1] = 5; cnt[j][0] = 30; cnt[j][1] = 70; }
        memset(res, 0, sizeof(res));
        for (j = 0; j < 3; ++j) { res[j].nkeys = 2; res[j].keys = keys[j]; res[j].counts = cnt[j]; }
        switch (w) {
        case 0: res[2].nkeys = 0; expect = HYQ_E_BACKEND; break;
        case 1: res[2].keys = NULL; expect = HYQ_E_BACKEND; break;
        case 2: res[0].counts = NULL; expect = HYQ_E_BACKEND; break;
        case 3: keys[1][1] = 1ULL << 11; expect = HYQ_E_BACKEND; break;
        case 4: cnt[1][0] = UINT64_MAX; cnt[1][1] = 2; expect = HYQ_E_BACKEND; break;
        case 5: cnt[1][0] = 20; expect = HYQ_E_BACKEND; break;
        default: expect = HYQ_DONE; break;
        }
        a = fresh(&fm11, 100, &rq);
        if (!a) { CHECK(0, "COUNTS construct"); continue; }
        CHECK(rq->items[0].kind == HYQ_COUNTS && rq->items[0].shots == 100, "n_q > 10: COUNTS items");
        rp.request_id = rq->id; rp.nitems = 3; rp.results = res;
        rc = a->feed(a->self, &rp);
        CHECK(rc == expect, "COUNTS case %d: %d vs %d", w, rc, expect);
        if (rc == HYQ_DONE) CHECK(a->report(a->self, &rep) == HYQ_OK && fabs(rep.values[1] - 0.3) < 1e-15, "COUNTS: K = key-0 frequency");
        a->destroy(a->self);
    }
}

/* re-strike 1 regressions (r009 03_polemos fail e2e1bc0): every check has an independent reference */
static int feed3f(hyq_alg *a, const double *p, const double *var, uint32_t flags) { /* one-shot manual reply for a 3-item AVERAGES request */
    const hyq_request *rq; hyq_reply rp; hyq_result res[3]; int k;
    if (!a || a->next(a->self, &rq) != HYQ_NEED_DATA || rq->nitems != 3) return -99;
    memset(&rp, 0, sizeof(rp)); memset(res, 0, sizeof(res));
    for (k = 0; k < 3; ++k) { res[k].mean = &p[k]; res[k].var = var ? &var[k] : NULL; res[k].flags = flags; }
    rp.request_id = rq->id; rp.nitems = 3; rp.results = res;
    return a->feed(a->self, &rp);
}
static int feed3(hyq_alg *a, const double *p, const double *var) { return feed3f(a, p, var, 0u); }
static void test_restrike1(hyq_backend *be) {
    hyq_qkernel_options o; run_t r, r0; size_t i, j;
    { /* #1 N = 1: no pair items, K = [1] */
        static const double X1[2] = {0.3, -0.7}, y1[1] = {2.0};
        hyq_qkernel_options_init(&o); o.clip_psd = 0;
        r = run_k(be, &fmA, X1, 1, NULL, &o);
        CHECK(r.rc == HYQ_OK && r.nv == 1 && r.vals[0] == 1.0 && r.err == 0.0, "N=1 FIDELITY GRAM K = [1] (got %.17g)", r.vals[0]);
        o.kernel_kind = HYQ_KERNEL_PROJECTED; r = run_k(be, &fmA, X1, 1, NULL, &o);
        CHECK(r.rc == HYQ_OK && r.nv == 1 && r.vals[0] == 1.0, "N=1 PROJECTED GRAM K = [1]");
        hyq_qkernel_options_init(&o); o.task_kind = HYQ_KERNEL_TASK_KRR; o.n_train = 1; o.reg_lambda = 1.0; o.clip_psd = 0;
        r = run_k(be, &fmA, X1, 1, y1, &o);
        CHECK(r.rc == HYQ_OK && r.nv == 1 && fabs(r.vals[0] - 1.0) < 1e-15 && fabs(r.err - 1.0) < 1e-15, "N=1 KRR: a = y / (1 + lam), pred 1, RMSE 1 (%.17g, %.17g)", r.vals[0], r.err);
    }
    { /* #3/#5 KRR: eigen solve vs Gaussian elimination on exact K; Trap #30 scale invariance in y */
        double X[9 * 2], y[5], ys[5], K[81], A[25], b[5], pred[4], mx = 0.0; double sc[5] = {1e-200, 1e-100, 1.0, 1e100, 1e200}; int t;
        for (i = 0; i < 18; ++i) X[i] = 2.0 * urand() - 1.0;
        for (i = 0; i < 5; ++i) y[i] = 2.0 * urand() - 1.0;
        exact_K(be, &fmB, X, 9, 1, K);
        for (i = 0; i < 5; ++i) { b[i] = y[i]; for (j = 0; j < 5; ++j) A[i * 5 + j] = K[i * 9 + j] + (i == j ? 1e-3 : 0.0); }
        gsolve(A, b, 5);
        for (i = 0; i < 4; ++i) { pred[i] = 0.0; for (j = 0; j < 5; ++j) pred[i] += b[j] * K[(5 + i) * 9 + j]; }
        hyq_qkernel_options_init(&o); o.task_kind = HYQ_KERNEL_TASK_KRR; o.n_train = 5; o.reg_lambda = 1e-3; o.clip_psd = 0;
        r0 = run_k(be, &fmB, X, 9, y, &o);
        for (i = 0; i < 4; ++i) mx = fmax(mx, fabs(r0.vals[i] - pred[i]));
        printf("qkernel re-strike KRR eigen solve vs Gaussian elimination on exact K: max |dpred| = %.3e\n", mx);
        CHECK(r0.rc == HYQ_OK && r0.nv == 4 && mx < 1e-10, "KRR eigen solve = (K + lam I)^-1 y reference (%.3e)", mx);
        for (t = 0; t < 5; ++t) {
            double dv = 0.0;
            for (i = 0; i < 5; ++i) ys[i] = y[i] * sc[t];
            r = run_k(be, &fmB, X, 9, ys, &o);
            for (i = 0; i < 4 && r.rc == HYQ_OK; ++i) dv = fmax(dv, fabs(r.vals[i] / sc[t] - r0.vals[i]));
            CHECK(r.rc == HYQ_OK && dv < 1e-13 && fabs(r.err / sc[t] - r0.err) < 1e-13 * r0.err && r.err > 0.0, "KRR y * %.0e: predictions and RMSE scale exactly (%.3e)", sc[t], dv);
        }
    }
    { /* #5 ridgeless limit: duplicate training rows; lam below resolution returns the pseudo-inverse fit */
        double X[4 * 2], y3[3] = {1.0, 2.0, 3.0}; double lams[3] = {1e-19, 1e-30, 1e-300}; int t;
        X[0] = 0.3; X[1] = -0.4; X[2] = 0.3; X[3] = -0.4; X[4] = -0.8; X[5] = 0.6; X[6] = 0.3; X[7] = -0.4;
        for (t = 0; t < 3; ++t) {
            hyq_qkernel_options_init(&o); o.task_kind = HYQ_KERNEL_TASK_KRR; o.n_train = 3; o.reg_lambda = lams[t]; o.clip_psd = 0;
            r = run_k(be, &fmB, X, 4, y3, &o);
            CHECK(r.rc == HYQ_OK && fabs(r.vals[0] - 1.5) < 1e-9 && fabs(r.err - sqrt(0.5 / 3.0)) < 1e-9,
                  "duplicate rows lam=%.0e: projection fit (1.5, 1.5, 3), pred 1.5 (%.12g), RMSE sqrt(1/6) (%.12g)", lams[t], r.vals[0], r.err);
        }
    }
    { /* #5 1-qubit fidelity features span 4 real dims: rank(K_tr) = 4 < 7 */
        double X[9 * 2], y[7]; run_t ra, rb, rc; double d1 = 0.0, d2 = 0.0;
        for (i = 0; i < 18; ++i) X[i] = 2.0 * urand() - 1.0;
        for (i = 0; i < 7; ++i) y[i] = 2.0 * urand() - 1.0;
        hyq_qkernel_options_init(&o); o.task_kind = HYQ_KERNEL_TASK_KRR; o.n_train = 7; o.clip_psd = 0;
        o.reg_lambda = 1e-9; ra = run_k(be, &fmA, X, 9, y, &o);
        o.reg_lambda = 1e-19; rb = run_k(be, &fmA, X, 9, y, &o);
        o.reg_lambda = 1e-40; rc = run_k(be, &fmA, X, 9, y, &o);
        for (i = 0; i < 2; ++i) { d1 = fmax(d1, fabs(ra.vals[i] - rb.vals[i])); d2 = fmax(d2, fabs(rb.vals[i] - rc.vals[i])); }
        printf("qkernel re-strike rank-4 KRR (M=7): |pred(1e-9) - pred(1e-19)| = %.3e, |pred(1e-19) - pred(1e-40)| = %.3e\n", d1, d2);
        CHECK(ra.rc == HYQ_OK && rb.rc == HYQ_OK && rc.rc == HYQ_OK && d1 < 1e-5 && d2 < 1e-14, "rank-deficient KRR: tiny lam converges to the lam -> 0+ limit");
    }
    { /* #5 genuinely singular indefinite system: lam = -lambda_min of K = [[1,.9,0],[.9,1,.9],[0,.9,1]] */
        static const double X3[6] = {0.1, 0.2, 0.3, 0.4, 0.5, 0.6}, y3[3] = {1.0, -0.5, 2.0}; const double p[3] = {0.9, 0.0, 0.9};
        hyq_alg *a; hyq_report rep; double A[9] = {1.1, 0.9, 0.0, 0.9, 1.1, 0.9, 0.0, 0.9, 1.1}, b[3] = {1.0, -0.5, 2.0};
        hyq_qkernel_options_init(&o); o.task_kind = HYQ_KERNEL_TASK_KRR; o.n_train = 3; o.clip_psd = 0; o.reg_lambda = 0.9 * sqrt(2.0) - 1.0;
        a = hyq_qkernel_new(&fmA, X3, 3, 2, y3, &o);
        CHECK(feed3(a, p, NULL) == HYQ_E_NUMERIC, "KRR with K_tr + lam I singular (indefinite K) -> E_NUMERIC");
        if (a) a->destroy(a->self);
        o.reg_lambda = 0.1; a = hyq_qkernel_new(&fmA, X3, 3, 2, y3, &o);
        gsolve(A, b, 3);
        CHECK(feed3(a, p, NULL) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK && fabs(rep.values[0] - (1.1 * b[0] + 0.9 * b[1]) + 0.1 * b[0]) < 1e-12,
              "indefinite non-singular KRR (eigenvalues -0.173, 1.1, 2.373) = Gaussian elimination");
        if (a) a->destroy(a->self);
    }
    { /* #4 SMO: C = 1/(2 lam) never overflows / collapses; qc = 0 pair jumps to the box endpoint */
        static hyq_op ry; hyq_circuit fry; static const double Xo[4] = {0.0, 3.14159265358979323846, 0.0, 3.14159265358979323846}, y2[2] = {1.0, -1.0};
        static const double X4[8] = {0.2, 0.3, 0.2, 0.3, -0.6, -0.6, -0.6, -0.6}, y3[3] = {1.0, -1.0, 1.0};
        hyq_alg *a;
        ry = par(mk(HYQ_RY, 0, -1, 0.0), 0, 0, 1.0, 0.0);
        fry.id = 9101; fry.nqubits = 1; fry.nparams = 1; fry.nops = 1; fry.ops = &ry;
        hyq_qkernel_options_init(&o); o.task_kind = HYQ_KERNEL_TASK_SVM; o.n_train = 2; o.reg_lambda = 1e308;
        r = run_k(be, &fry, Xo, 4, y2, &o);
        CHECK(r.rc == HYQ_OK && r.vals[0] > 0.0 && r.vals[1] < 0.0 && r.err == 0.0, "SVM lam=1e308 (C = 5e-309): margins (%.3e, %.3e) keep their signs", r.vals[0], r.vals[1]);
        o.reg_lambda = 1e-309; a = hyq_qkernel_new(&fry, Xo, 4, 1, y2, &o);
        CHECK(a == NULL, "SVM lam=1e-309: C = 1/(2 lam) overflows -> NULL"); if (a) a->destroy(a->self);
        o.reg_lambda = 3e-308; a = hyq_qkernel_new(&fry, Xo, 4, 1, y2, &o);
        CHECK(a != NULL, "SVM lam=3e-308 (C = 1.7e307 finite) constructs"); if (a) a->destroy(a->self);
        hyq_qkernel_options_init(&o); o.task_kind = HYQ_KERNEL_TASK_SVM; o.n_train = 3; o.reg_lambda = 1e-20;
        r = run_k(be, &fmA, X4, 4, y3, &o); /* x0 == x1 with opposite labels: dual optimum a = (C, C, 0), f = b = 1 */
        CHECK(r.rc == HYQ_OK && r.vals[0] == 1.0 && fabs(r.err - 1.0 / 3.0) < 1e-15, "SVM lam=1e-20, x0 == x1 opposite labels: f = 1 exactly (%.17g), train error 1/3", r.vals[0]);
    }
    { /* #6/#7 corrupt variances are rejected, valid ones accepted */
        const double p[3] = {0.5, 0.5, 0.5}; const double bad[3] = {NAN, -0.25, INFINITY}; double v[3]; int t; hyq_alg *a; const hyq_request *rq;
        static const double X3[6] = {0.1, 0.2, 0.3, 0.4, 0.5, 0.6};
        for (t = 0; t < 4; ++t) {
            v[0] = v[1] = v[2] = 0.01; if (t < 3) v[1] = bad[t];
            hyq_qkernel_options_init(&o); a = hyq_qkernel_new(&fmA, X3, 3, 2, NULL, &o);
            CHECK(feed3(a, p, v) == (t < 3 ? HYQ_E_NUMERIC : HYQ_DONE), "AVERAGES var %s -> %s", t == 0 ? "NaN" : t == 1 ? "-0.25" : t == 2 ? "Inf" : "0.01", t < 3 ? "E_NUMERIC" : "DONE");
            if (a) { if (t < 3) CHECK(a->next(a->self, &rq) == HYQ_E_NUMERIC, "variance failure is sticky"); a->destroy(a->self); }
        }
    }
    { /* #2 unused angle slots carrying INT32_MAX never reach the adjoint arithmetic; emitted ops are clean */
        hyq_op ops[3]; hyq_circuit fm; hyq_alg *a; const hyq_request *rq; static const double X2[4] = {0.4, -0.2, 0.7, 0.1}; int bad = 0, k;
        ops[0] = mk(HYQ_H, 0, -1, 0.0); ops[0].a[0].param = INT32_MAX; ops[0].a[1].param = INT32_MAX; ops[0].a[2].param = INT32_MAX - 1;
        ops[1] = par(mk(HYQ_RX, 0, -1, 0.0), 0, 1, 1.0, 0.0); ops[1].a[1].param = INT32_MAX; ops[1].a[2].param = INT32_MAX;
        ops[2] = par(mk(HYQ_PRX, 0, -1, 0.0), 0, 0, 0.5, 0.1); ops[2] = par(ops[2], 1, 1, 1.0, 0.0); ops[2].a[2].param = INT32_MAX;
        fm.id = 9102; fm.nqubits = 1; fm.nparams = 2; fm.nops = 3; fm.ops = ops;
        hyq_qkernel_options_init(&o); a = hyq_qkernel_new(&fm, X2, 2, 2, NULL, &o);
        if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
            const hyq_circuit *c = rq->items[0].circuit; size_t q;
            for (q = 0; q < c->nops; ++q) {
                const int na = c->ops[q].gate == HYQ_PRX ? 2 : c->ops[q].gate == HYQ_RX ? 1 : 0;
                for (k = 0; k < 3; ++k) { const int32_t pp = c->ops[q].a[k].param; if (k >= na ? pp != -1 : (pp < -1 || pp >= c->nparams)) bad = 1; }
            }
            CHECK(c->nops == 6 && !bad, "INT32_MAX in unused angle slots: 6 ops, unused slots reset to -1, used params < 2 nf");
        } else CHECK(0, "INT32_MAX in unused angle slots: constructs");
        if (a) a->destroy(a->self);
    }
    { /* #8 circuit ids: content-hashed, non-zero, distinct across reused heap addresses */
        static const double X[6] = {0.1, 0.2, -0.4, 0.5, 0.7, -0.3}, ya[2] = {1.0, -1.0}, yb[2] = {-1.0, 1.0}; int t, coll = 0, zero = 0; hyq_alg *a; const hyq_request *rq;
        for (t = 0; t < 8; ++t) {
            uint64_t id1 = 0, id2 = 0;
            hyq_qkernel_options_init(&o); o.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER; o.task_kind = HYQ_KERNEL_TASK_HELSTROM; o.n_train = 2;
            a = hyq_qkernel_new(&fmA, X, 3, 2, ya, &o); if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) id1 = rq->items[0].circuit->id; if (a) a->destroy(a->self);
            a = hyq_qkernel_new(&fmA, X, 3, 2, yb, &o); if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) id2 = rq->items[0].circuit->id; if (a) a->destroy(a->self);
            zero |= id1 == 0 || id2 == 0; coll |= id1 == id2;
        }
        CHECK(!zero && !coll, "new/destroy/new with different labels: distinct non-zero circuit ids");
    }
    { /* re-strike 2 (BLOCKER-R1): the x_i == x_j -> K = 1 rule applies only to exact noiseless replies */
        static const double Xd[6] = {0.3, -0.4, 0.3, -0.4, 0.7, 0.1}; const double p[3] = {0.62, 0.3, 0.4}; /* pairs (1,0), (2,0), (2,1) */
        const uint32_t fl[3] = {0u, HYQ_FLAG_NOISELESS, HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS}; const char *nm[3] = {"flags 0 (noisy)", "NOISELESS only", "EXACT|NOISELESS"};
        int t; hyq_alg *a; hyq_report rep;
        for (t = 0; t < 3; ++t) {
            const double want = t == 2 ? 1.0 : 0.62;
            hyq_qkernel_options_init(&o); o.clip_psd = 0; a = hyq_qkernel_new(&fmA, Xd, 3, 2, NULL, &o);
            CHECK(feed3f(a, p, NULL, fl[t]) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK && rep.values[1] == want && rep.values[3] == want && rep.values[2] == 0.3,
                  "identical rows, reply %s: K01 = %.2f (measured value kept unless exact noiseless)", nm[t], want);
            if (a) a->destroy(a->self);
        }
        { /* shots: a sampled K01 for identical rows is the measurement, not 1 */
            hyq_qkernel_options_init(&o); o.clip_psd = 0; o.shots_per_entry = 100; a = hyq_qkernel_new(&fmA, Xd, 3, 2, NULL, &o);
            CHECK(feed3f(a, p, NULL, HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK && rep.values[1] == 0.62,
                  "identical rows with shots_per_entry > 0: sampled K01 = 0.62 kept");
            if (a) a->destroy(a->self);
        }
    }
    { /* PSD clip is a no-op (bit-exact) on a K that is PSD to working precision */
        double X[6 * 2]; run_t rc0, rc1; int same = 1;
        for (i = 0; i < 12; ++i) X[i] = 2.0 * urand() - 1.0;
        X[10] = X[0]; X[11] = X[1]; /* duplicate row: exactly singular K */
        hyq_qkernel_options_init(&o); o.clip_psd = 0; rc0 = run_k(be, &fmB, X, 6, NULL, &o);
        o.clip_psd = 1; rc1 = run_k(be, &fmB, X, 6, NULL, &o);
        for (i = 0; i < 36; ++i) same &= rc0.vals[i] == rc1.vals[i];
        CHECK(rc0.rc == HYQ_OK && rc1.rc == HYQ_OK && same && rc0.vals[5 * 6 + 0] == 1.0 && rc1.vals[0] == 1.0,
              "clip_psd on a PSD (singular) K leaves every entry bit-exact; duplicate rows give K = 1 exactly");
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(11);
    if (!be) { printf("FAIL: hyq_ref_statevector_new\n"); return 1; }
    build_maps();
    test_validation();
    test_layout();
    test_faults();
    { /* Blank et al. swap-test Helstrom: exact identity */
        static const double y2[2] = {1, -1}, y2r[2] = {-1, 1}, y2s[2] = {-1, -1}, y3[3] = {1, -1, 1}, y4[4] = {1, -1, -1, 1}, w2[2] = {0.3, 0.7}, w3[3] = {0.2, 0.5, 0.3};
        helstrom_case(be, "M=2 n_q=1 n_c=1 uniform", &fmA, 2, 6, 1, y2, NULL, 5, 0);
        helstrom_case(be, "M=2 n_q=1 n_c=2 w={.3,.7} y={-1,+1}", &fmA, 2, 6, 2, y2r, w2, 7, 0);
        helstrom_case(be, "M=2 n_q=1 n_c=1 y={-1,-1}", &fmA, 2, 5, 1, y2s, w2, 5, 0);
        helstrom_case(be, "M=3 n_q=2 n_c=1 w={.2,.5,.3} (pad)", &fmB, 3, 7, 1, y3, w3, 8, 0);
        helstrom_case(be, "M=4 n_q=1 n_c=2 uniform", &fmA, 4, 8, 2, y4, NULL, 8, 0);
        helstrom_case(be, "M=3 n_q=2 n_c=2 predict-on-train", &fmB, 3, 3, 2, y3, NULL, 12, 0);
        helstrom_case(be, "M=2 n_q=1 n_c=1 shots", &fmA, 2, 6, 1, y2, NULL, 5, 20000);
    }
    { /* FIDELITY Gram: exact |<phi_i|phi_j>|^(2c) with every adjoint rule (fmB) */
        static double X[8 * 2], K[64]; hyq_qkernel_options o; int c; size_t i; double md;
        for (i = 0; i < 16; ++i) X[i] = 2.0 * urand() - 1.0;
        for (c = 1; c <= 2; ++c) {
            run_t r; hyq_qkernel_options_init(&o); o.fidelity_copies = c; o.clip_psd = 0;
            r = run_k(be, &fmB, X, 8, NULL, &o); exact_K(be, &fmB, X, 8, c, K);
            for (md = 0.0, i = 0; i < 64; ++i) md = fmax(md, fabs(r.vals[i] - K[i]));
            printf("qkernel FIDELITY GRAM fmB copies=%d: max |K - exact| = %.3e  error (=-lambda_min) %.3e  items %lu\n", c, md, r.err, (unsigned long)r.nitems);
            CHECK(r.rc == HYQ_OK && r.nv == 64 && md <= 1e-12 && r.err <= 1e-12 && (r.flags & HYQ_FLAG_EXACT), "FIDELITY copies=%d exact (%.3e)", c, md);
        }
        { /* shots: binomial-consistent; PSD clip */
            run_t r0, r1; double maxz = 0.0, mx = 0.0;
            hyq_qkernel_options_init(&o); o.shots_per_entry = 400; o.clip_psd = 0; r0 = run_k(be, &fmB, X, 8, NULL, &o);
            exact_K(be, &fmB, X, 8, 1, K);
            for (i = 0; i < 64; ++i) { const double sd = sqrt(fmax(K[i] * (1 - K[i]), 1e-4) / 400.0); maxz = fmax(maxz, fabs(r0.vals[i] - K[i]) / sd); }
            o.clip_psd = 1; r1 = run_k(be, &fmB, X, 8, NULL, &o);
            for (i = 0; i < 64; ++i) mx = fmax(mx, fabs(r1.vals[i] - r1.vals[(i % 8) * 8 + i / 8]));
            printf("qkernel FIDELITY GRAM shots=400: max z-score %.2f, raw -lambda_min %.3e (clip_psd 1 error %.3e)\n", maxz, r0.err, r1.err);
            CHECK(r0.rc == HYQ_OK && maxz <= 5.0 && (r0.flags & (HYQ_FLAG_EXACT | HYQ_FLAG_SYNTHETIC_SHOTS)) == 0, "FIDELITY shots within 5 sigma, real shots");
            CHECK(r1.rc == HYQ_OK && fabs(r1.err - r0.err) < 1e-12 && mx < 1e-12, "clip_psd: error is the raw -lambda_min, K symmetric");
            { /* clipped K is PSD: Cholesky of K + 1e-9 I */
                double L[64]; size_t a2, b2, k2; int pd = 1;
                for (a2 = 0; a2 < 8 && pd; ++a2) for (b2 = 0; b2 <= a2 && pd; ++b2) {
                    double s = r1.vals[a2 * 8 + b2] + (a2 == b2 ? 1e-9 : 0.0);
                    for (k2 = 0; k2 < b2; ++k2) s -= L[a2 * 8 + k2] * L[b2 * 8 + k2];
                    if (a2 == b2) { if (s <= 0.0) pd = 0; else L[a2 * 8 + a2] = sqrt(s); } else L[a2 * 8 + b2] = s / L[b2 * 8 + b2];
                }
                CHECK(pd, "clip_psd: clipped Gram is PSD");
            }
        }
        { /* COUNTS fallback on 11 qubits */
            run_t r; double K11[4], sd; hyq_qkernel_options_init(&o); o.shots_per_entry = 4000;
            r = run_k(be, &fm11, X, 2, NULL, &o); exact_K(be, &fm11, X, 2, 1, K11);
            sd = sqrt(K11[1] * (1 - K11[1]) / 4000.0);
            printf("qkernel FIDELITY n_q=11 COUNTS: K01 %.4f vs exact %.4f (sd %.4f)\n", r.vals[1], K11[1], sd);
            CHECK(r.rc == HYQ_OK && fabs(r.vals[1] - K11[1]) <= 5 * sd + 1e-12, "COUNTS fallback K within 5 sigma");
        }
    }
    { /* PROJECTED Gram: exact exp(-gamma |v_i - v_j|^2) */
        static double X[6 * 2]; static cpx S[SMAX]; double v[6][6], md = 0.0; hyq_qkernel_options o; run_t r; size_t i, j, q;
        for (i = 0; i < 12; ++i) X[i] = 2.0 * urand() - 1.0;
        for (i = 0; i < 6; ++i) { state(be, &fmB, X + 2 * i, S); for (q = 0; q < 2; ++q) { v[i][q] = pexp(S, 4, 1ULL << q, 0); v[i][2 + q] = pexp(S, 4, 1ULL << q, 1ULL << q); v[i][4 + q] = pexp(S, 4, 0, 1ULL << q); } }
        hyq_qkernel_options_init(&o); o.kernel_kind = HYQ_KERNEL_PROJECTED; o.rbf_gamma = 0.7; o.clip_psd = 0;
        r = run_k(be, &fmB, X, 6, NULL, &o);
        for (i = 0; i < 6; ++i) for (j = 0; j < 6; ++j) {
            double d2 = 0.0; for (q = 0; q < 6; ++q) d2 += (v[i][q] - v[j][q]) * (v[i][q] - v[j][q]);
            md = fmax(md, fabs(r.vals[i * 6 + j] - exp(-0.7 * d2)));
        }
        printf("qkernel PROJECTED GRAM fmB gamma=0.7: max |K - exact| = %.3e  items %lu\n", md, (unsigned long)r.nitems);
        CHECK(r.rc == HYQ_OK && md <= 1e-12, "PROJECTED exact (%.3e)", md);
    }
    { /* KRR / SVM semantics on train (n_train == N): error = train RMSE / misclassification of the returned values */
        static double X[12 * 2]; double yk[12], ys[12], e = 0.0; hyq_qkernel_options o; run_t r; size_t i; double *y;
        for (i = 0; i < 12; ++i) { X[2 * i] = 2 * urand() - 1; X[2 * i + 1] = 2 * urand() - 1; yk[i] = X[2 * i] - 0.5 * X[2 * i + 1]; ys[i] = yk[i] > 0 ? 1.0 : -1.0; }
        hyq_qkernel_options_init(&o); o.task_kind = HYQ_KERNEL_TASK_KRR; o.n_train = 12; o.reg_lambda = 0.05;
        y = labels(yk, 12); r = run_k(be, &fmL, X, 12, y, &o); free(y);
        for (i = 0; i < 12; ++i) e += (r.vals[i] - yk[i]) * (r.vals[i] - yk[i]);
        CHECK(r.rc == HYQ_OK && r.nv == 12 && fabs(sqrt(e / 12) - r.err) < 1e-12, "KRR on train: error = train RMSE");
        o.task_kind = HYQ_KERNEL_TASK_SVM; o.reg_lambda = 0.01; y = labels(ys, 12); r = run_k(be, &fmL, X, 12, y, &o); free(y);
        for (e = 0.0, i = 0; i < 12; ++i) e += r.vals[i] * ys[i] > 0 ? 0.0 : 1.0;
        CHECK(r.rc == HYQ_OK && r.nv == 12 && fabs(e / 12 - r.err) < 1e-15, "SVM on train: error = misclassification rate");
    }
    /* learning gates: 150 train / 150 test, 2 features in [-1, 1]^2; FIDELITY uses the tailored power kernel |<x~|x_m>|^4 (fidelity_copies = 2) */
    learn_gate(be, "circle r^2=0.5", 0, HYQ_KERNEL_FIDELITY, HYQ_KERNEL_TASK_SVM, 2, 0.005, 2.0);
    learn_gate(be, "circle r^2=0.5", 0, HYQ_KERNEL_PROJECTED, HYQ_KERNEL_TASK_SVM, 2.0, 0.005, 2.0);
    learn_gate(be, "XOR sign(x0 x1)", 1, HYQ_KERNEL_FIDELITY, HYQ_KERNEL_TASK_SVM, 2, 0.005, 2.0);
    learn_gate(be, "XOR sign(x0 x1)", 1, HYQ_KERNEL_PROJECTED, HYQ_KERNEL_TASK_SVM, 2.0, 0.005, 2.0);
    learn_gate(be, "sin(1.5x0)cos(x1)+.3x0x1", 2, HYQ_KERNEL_FIDELITY, HYQ_KERNEL_TASK_KRR, 2, 5e-4, 2.0);
    learn_gate(be, "sin(1.5x0)cos(x1)+.3x0x1", 2, HYQ_KERNEL_PROJECTED, HYQ_KERNEL_TASK_KRR, 2.0, 1e-4, 2.0);
    test_restrike1(be);
    be->destroy(be->self);
    printf("qkernel checks: %ld, failures: %d\n", g_checks, g_fail);
    printf("R009 KILL GATE: %s\n", g_fail ? "FAIL" : "PASS");
    return g_fail ? 1 : 0;
}
