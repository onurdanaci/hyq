/* alg/src/qkernel.c - hyq_qkernel: fidelity, projected and swap-test Helstrom quantum kernels with classical
   Gram post-processing (PSD clip, kernel ridge regression, dual SMO SVM).

   HYQ_KERNEL_FIDELITY: one parametric circuit on n_q qubits with 2 nfeatures parameters, U(theta[0..nf-1]) followed
     by the reverse-order adjoint U^dagger(theta[nf..2nf-1]) (S <-> SDG, SX -> [X, SX], rotations negated,
     PRX(-t, +p), U3(-t, -l, -p)); item theta = [x_j, x_i]; observable |0><0| = 2^-n_q sum_S Z_S (n_q <= 10) or the
     COUNTS key-0 frequency (n_q > 10, shots > 0). K_ij = clamp(p_0, 0, 1)^fidelity_copies, K_ii = 1.
   HYQ_KERNEL_PROJECTED: per sample 3 adjacent AVERAGES items sharing (feature_map, x_i), tails H (X), SDG;H (Y),
     none (Z), observables Z_q; K_ij = exp(-gamma |v_i - v_j|^2), v = (<X_q>, <Y_q>, <Z_q>).
   HYQ_KERNEL_SWAP_CLASSIFIER (Blank et al., arXiv:1909.02611): qubits anc = 0, idx (k = max(1, ceil log2 M)),
     data (n_c copies), test (n_c copies), label. Index state sum_m sqrt(w_m)|m> by a tree of Gray-code UCR_Y;
     data: fixed feature-map gates once per copy, parametric rotations as k-controlled Gray-code UCRs (the
     anti-commuting flip is CX, or CZ when the rotation has an X on its pivot qubit; PRX / U3 are split into
     RZ/RX/RY rotations); label l_m = (y_m < 0) by X / CX(idx_0) for k = 1, else H, UCR_Z(pi l_m), H; test copies
     U(x~)^{(x) n_c} bound through the item theta; H(anc), CSWAP(anc, d, t) = CX(t, d) CCX(anc, d, t) CX(t, d) with
     the 6-CX Toffoli (T = RZ(+pi/4)), H(anc). One observable Z_anc Z_label:
       <Z_anc Z_label> = sum_m w_m y_m |<phi(x_m)|phi(x~)>|^(2 n_c).
   Pure C99, no mutable global state. */
#include "hyq/alg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QK_PI 3.14159265358979323846
#define QK_JACOBI_SWEEPS 100
#define QK_MAX_OPS 2e7

enum { QK_SAMPLE, QK_DONE, QK_FAILED };

typedef struct {
    hyq_alg base; /* first: base.self == this */
    hyq_qkernel_options o;
    size_t N, nf, M, nout, nq, nobs;
    double *X, *y, *w;                  /* deep copies: X [N nf], y [M], w [M] */
    hyq_op *cops; hyq_circuit circ;     /* FIDELITY combined / PROJECTED copy / SWAP circuit */
    hyq_op *tops; hyq_circuit tails[2]; /* PROJECTED X, Y tails */
    hyq_pauli *oterms; hyq_observable *obs;
    hyq_item *items; size_t nitems; hyq_request req; double *thetas;
    size_t *pi, *pj, npair;
    int use_counts;
    double *K, *vals; size_t nvals; double err;
    int awaiting; uint64_t req_counter;
    int phase, status; uint32_t flags;
    hyq_report rep_buf;
    char err_s[256];
} qk_t;

static uint64_t qk_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static int qk_popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }
static int qk_ctz(uint64_t v) { int c = 0; if (!v) return 64; while (!(v & 1ULL)) { v >>= 1; ++c; } return c; }
static int qk_is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int qk_nang(int32_t g) { return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0; }

static int qk_fail(qk_t *s, int code, const char *msg) {
    s->status = code; s->phase = QK_FAILED;
    snprintf(s->err_s, sizeof(s->err_s), "%s", msg);
    return code;
}

/* ------------------------------------------------------------------ emission (count pass: o == NULL) */
typedef struct { hyq_op *o; size_t n; int bad; } qk_em;

static hyq_op qk_op(int32_t g, int32_t q0, int32_t q1, double shift) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) { o.a[a].param = -1; o.a[a].scale = 0.0; }
    o.a[0].shift = shift;
    return o;
}
static void qk_put(qk_em *e, hyq_op op) {
    int a;
    for (a = 0; a < qk_nang(op.gate); ++a) if (!isfinite(op.a[a].shift) || (op.a[a].param >= 0 && !isfinite(op.a[a].scale))) e->bad = 1;
    if (e->o) e->o[e->n] = op;
    ++e->n;
}
/* exp(-i ang/2 P(x, z)) as RX / RY / RZ / RZZ / PAULI_ROT */
static void qk_rot(qk_em *e, uint64_t x, uint64_t z, double ang) {
    const uint64_t sp = x | z;
    if (qk_popc(sp) == 1) {
        const int32_t q = qk_ctz(sp);
        qk_put(e, qk_op((x && z) ? HYQ_RY : x ? HYQ_RX : HYQ_RZ, q, -1, ang));
    } else if (x == 0 && qk_popc(z) == 2) {
        qk_put(e, qk_op(HYQ_RZZ, qk_ctz(z), qk_ctz(z & (z - 1)), ang));
    } else {
        hyq_op o = qk_op(HYQ_PAULI_ROT, qk_ctz(sp), -1, ang);
        o.x = x; o.z = z;
        qk_put(e, o);
    }
}
/* in-place fast Walsh-Hadamard transform, length n = 2^c */
static void qk_fwht(double *a, size_t n) {
    size_t h, i, j;
    for (h = 1; h < n; h <<= 1)
        for (i = 0; i < n; i += 2 * h)
            for (j = i; j < i + h; ++j) { const double u = a[j], v = a[j + h]; a[j] = u + v; a[j + h] = u - v; }
}
/* uniformly controlled rotation: exp(-i th[p]/2 P) on branch p of the controls (bit i of p <-> ctl[i]), Gray order.
   The flip Q anti-commutes with P on its lowest qubit: X there => CZ, otherwise CX. th is overwritten. */
static int qk_ucr(qk_em *e, uint64_t x, uint64_t z, const int32_t *ctl, int c, double *th) {
    const uint64_t sp = x | z, n = 1ULL << c;
    const int32_t aq = qk_ctz(sp);
    const int use_cz = ((x >> aq) & 1ULL) && !((z >> aq) & 1ULL);
    uint64_t r;
    if (c == 0) { qk_rot(e, x, z, th[0]); return 0; }
    qk_fwht(th, (size_t)n);
    for (r = 0; r < n; ++r) {
        const uint64_t g = r ^ (r >> 1), gn = (r + 1 < n) ? ((r + 1) ^ ((r + 1) >> 1)) : 0ULL;
        qk_rot(e, x, z, th[g] / (double)n);
        qk_put(e, qk_op(use_cz ? HYQ_CZ : HYQ_CX, ctl[qk_ctz(g ^ gn)], aq, 0.0));
    }
    return 0;
}
/* Toffoli(a, b -> c) with 6 CX, T = RZ(+pi/4) (equal to the T gate up to a global phase) */
static void qk_ccx(qk_em *e, int32_t a, int32_t b, int32_t c) {
    const double t = QK_PI / 4.0;
    qk_put(e, qk_op(HYQ_H, c, -1, 0.0)); qk_put(e, qk_op(HYQ_CX, b, c, 0.0)); qk_put(e, qk_op(HYQ_RZ, c, -1, -t));
    qk_put(e, qk_op(HYQ_CX, a, c, 0.0)); qk_put(e, qk_op(HYQ_RZ, c, -1, t)); qk_put(e, qk_op(HYQ_CX, b, c, 0.0));
    qk_put(e, qk_op(HYQ_RZ, c, -1, -t)); qk_put(e, qk_op(HYQ_CX, a, c, 0.0)); qk_put(e, qk_op(HYQ_RZ, b, -1, t));
    qk_put(e, qk_op(HYQ_RZ, c, -1, t)); qk_put(e, qk_op(HYQ_H, c, -1, 0.0)); qk_put(e, qk_op(HYQ_CX, a, b, 0.0));
    qk_put(e, qk_op(HYQ_RZ, a, -1, t)); qk_put(e, qk_op(HYQ_RZ, b, -1, -t)); qk_put(e, qk_op(HYQ_CX, a, b, 0.0));
}
static uint64_t qk_remap_mask(uint64_t m, int32_t base) {
    uint64_t r = 0;
    while (m) { const int q = qk_ctz(m); r |= 1ULL << (base + q); m &= m - 1; }
    return r;
}
static hyq_op qk_remap(hyq_op o, int32_t base) {
    if (o.gate == HYQ_PAULI_ROT) { o.x = qk_remap_mask(o.x, base); o.z = qk_remap_mask(o.z, base); o.q[0] = qk_ctz(o.x | o.z); o.q[1] = -1; return o; }
    o.q[0] += base;
    o.q[1] = qk_is2q(o.gate) ? o.q[1] + base : -1;
    return o;
}
/* Pauli masks of a single-angle rotation gate (already remapped) */
static void qk_rot_masks(const hyq_op *o, uint64_t *x, uint64_t *z) {
    const uint64_t b0 = 1ULL << o->q[0];
    switch (o->gate) {
    case HYQ_RX: *x = b0; *z = 0; break;
    case HYQ_RY: *x = b0; *z = b0; break;
    case HYQ_RZ: *x = 0; *z = b0; break;
    case HYQ_RZZ: *x = 0; *z = b0 | (1ULL << o->q[1]); break;
    default: *x = o->x; *z = o->z; break;
    }
}

/* swap-test classifier circuit body */
typedef struct { size_t nq, M, nf; int k, nc; const double *X, *y, *w; const hyq_circuit *fm; } qk_sw;

static int qk_emit_swap(qk_em *e, const qk_sw *P) {
    const int32_t k = P->k, nq = (int32_t)P->nq, nc = P->nc;
    const int32_t dbase = 1 + k, tbase = 1 + k + nc * nq, label = 1 + k + 2 * nc * nq;
    const size_t n = (size_t)1 << k;
    int32_t ctl[64], b, r, q;
    size_t i, m;
    double *th = (double *)malloc(n * sizeof(double)), *wp = (double *)calloc(n, sizeof(double));
    if (!th || !wp) { free(th); free(wp); return -1; }
    for (m = 0; m < P->M; ++m) wp[m] = P->w[m];
    /* index state: bits from the top, each a UCR_Y controlled by the bits above it */
    for (b = k - 1; b >= 0; --b) {
        const int c = k - 1 - b; const size_t np = (size_t)1 << c, low = (size_t)1 << b; size_t p, l;
        for (p = 0; p < np; ++p) {
            double W0 = 0.0, W1 = 0.0;
            for (l = 0; l < low; ++l) { W0 += wp[(p << (b + 1)) | l]; W1 += wp[(p << (b + 1)) | low | l]; }
            th[p] = (W0 + W1 > 0.0) ? 2.0 * atan2(sqrt(W1), sqrt(W0)) : 0.0;
        }
        for (i = 0; i < (size_t)c; ++i) ctl[i] = 1 + b + 1 + (int32_t)i;
        qk_ucr(e, 1ULL << (1 + b), 1ULL << (1 + b), ctl, c, th);
    }
    for (i = 0; i < (size_t)k; ++i) ctl[i] = 1 + (int32_t)i; /* bit i of m <-> idx_i */
    /* data copies */
    for (i = 0; i < P->fm->nops; ++i) {
        const hyq_op *o0 = &P->fm->ops[i];
        for (r = 0; r < nc; ++r) {
            const int32_t base = dbase + r * nq;
            hyq_op o = qk_remap(*o0, base);
            if (qk_nang(o.gate) == 0) { qk_put(e, o); continue; }
            if (o.gate == HYQ_PRX || o.gate == HYQ_U3) {
                /* circuit order: PRX = RZ(-a1), RX(a0), RZ(a1);  U3 = RZ(a2), RY(a0), RZ(a1) */
                static const int prx_a[3] = {1, 0, 1}, u3_a[3] = {2, 0, 1};
                const uint64_t bq = 1ULL << o.q[0];
                int s3;
                for (s3 = 0; s3 < 3; ++s3) {
                    const int ai = o.gate == HYQ_PRX ? prx_a[s3] : u3_a[s3];
                    const double sg = (o.gate == HYQ_PRX && s3 == 0) ? -1.0 : 1.0;
                    const uint64_t rx = (s3 == 1) ? bq : 0ULL, rz = (s3 == 1) ? (o.gate == HYQ_U3 ? bq : 0ULL) : bq;
                    const hyq_angle *A = &o0->a[ai];
                    if (A->param < 0) { qk_rot(e, rx, rz, sg * A->shift); continue; }
                    for (m = 0; m < n; ++m) th[m] = sg * (m < P->M ? A->scale * P->X[m * P->nf + (size_t)A->param] + A->shift : A->shift);
                    qk_ucr(e, rx, rz, ctl, k, th);
                }
                continue;
            }
            {
                uint64_t rx, rz; const hyq_angle *A = &o0->a[0];
                qk_rot_masks(&o, &rx, &rz);
                if (A->param < 0) { qk_rot(e, rx, rz, A->shift); continue; }
                for (m = 0; m < n; ++m) th[m] = m < P->M ? A->scale * P->X[m * P->nf + (size_t)A->param] + A->shift : A->shift;
                qk_ucr(e, rx, rz, ctl, k, th);
            }
        }
    }
    /* label l_m = (y_m < 0) */
    if (k == 1) {
        const int l0 = P->y[0] < 0.0, l1 = P->M > 1 ? P->y[1] < 0.0 : 0;
        if (l0) qk_put(e, qk_op(HYQ_X, label, -1, 0.0));
        if (l0 != l1) qk_put(e, qk_op(HYQ_CX, 1, label, 0.0));
    } else {
        for (m = 0; m < n; ++m) th[m] = (m < P->M && P->y[m] < 0.0) ? QK_PI : 0.0;
        qk_put(e, qk_op(HYQ_H, label, -1, 0.0));
        qk_ucr(e, 0, 1ULL << label, ctl, k, th);
        qk_put(e, qk_op(HYQ_H, label, -1, 0.0));
    }
    /* test copies, bound through the item theta */
    for (r = 0; r < nc; ++r) for (i = 0; i < P->fm->nops; ++i) qk_put(e, qk_remap(P->fm->ops[i], tbase + r * nq));
    /* swap test */
    qk_put(e, qk_op(HYQ_H, 0, -1, 0.0));
    for (r = 0; r < nc; ++r) for (q = 0; q < nq; ++q) {
        const int32_t d = dbase + r * nq + q, t = tbase + r * nq + q;
        qk_put(e, qk_op(HYQ_CX, t, d, 0.0));
        qk_ccx(e, 0, d, t);
        qk_put(e, qk_op(HYQ_CX, t, d, 0.0));
    }
    qk_put(e, qk_op(HYQ_H, 0, -1, 0.0));
    free(th); free(wp);
    return 0;
}

/* ------------------------------------------------------------------ linear algebra */
/* symmetric Jacobi (A destroyed): eigenvalues w, eigenvectors in columns of V; scale-safe convergence test */
static void qk_seig(double *A, size_t n, double *w, double *V) {
    size_t i, j, k, p, q; int sw;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) V[i * n + j] = i == j ? 1.0 : 0.0;
    for (sw = 0; sw < QK_JACOBI_SWEEPS; ++sw) {
        double off = 0.0, tot = 0.0, mx = 0.0;
        for (i = 0; i < n * n; ++i) mx = fmax(mx, fabs(A[i]));
        if (!(mx > 0.0)) break;
        for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) { const double a = A[i * n + j] / mx; tot += a * a; if (i != j) off += a * a; }
        if (!(off > 1e-30 * tot)) break;
        for (p = 0; p < n; ++p) for (q = p + 1; q < n; ++q) {
            const double apq = A[p * n + q];
            double th, t, c, s;
            if (apq == 0.0) continue;
            th = (A[q * n + q] - A[p * n + p]) / (2.0 * apq);
            t = (th >= 0.0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
            c = 1.0 / sqrt(t * t + 1.0); s = t * c;
            for (k = 0; k < n; ++k) { const double a = A[k * n + p], b = A[k * n + q]; A[k * n + p] = c * a - s * b; A[k * n + q] = s * a + c * b; }
            for (k = 0; k < n; ++k) { const double a = A[p * n + k], b = A[q * n + k]; A[p * n + k] = c * a - s * b; A[q * n + k] = s * a + c * b; }
            for (k = 0; k < n; ++k) { const double a = V[k * n + p], b = V[k * n + q]; V[k * n + p] = c * a - s * b; V[k * n + q] = s * a + c * b; }
        }
    }
    for (i = 0; i < n; ++i) w[i] = A[i * n + i];
}
/* eigen-decompose the leading n x n block of K (row stride ld): lambda_min in *lmin; clip => K block = V max(L, 0) V^T */
static int qk_psd(double *K, size_t ld, size_t n, int clip, double *lmin) {
    double *A = (double *)malloc((2 * n * n + n) * sizeof(double)), *V, *w;
    size_t i, j, k;
    if (!A) return HYQ_E_MEMORY;
    V = A + n * n; w = V + n * n;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) A[i * n + j] = 0.5 * (K[i * ld + j] + K[j * ld + i]);
    qk_seig(A, n, w, V);
    *lmin = HUGE_VAL;
    for (i = 0; i < n; ++i) if (w[i] < *lmin) *lmin = w[i];
    if (clip) {
        for (i = 0; i < n; ++i) if (w[i] < 0.0) w[i] = 0.0;
        for (i = 0; i < n; ++i) for (j = i; j < n; ++j) {
            double acc = 0.0;
            for (k = 0; k < n; ++k) acc += V[i * n + k] * w[k] * V[j * n + k];
            K[i * ld + j] = K[j * ld + i] = acc;
        }
    }
    free(A);
    return HYQ_OK;
}
/* solve (K_tr + lam I) a = y: Cholesky, Householder QR when not positive definite */
static int qk_ridge(const double *K, size_t ld, size_t n, double lam, const double *y, double *a) {
    double *L = (double *)malloc((n * n + n) * sizeof(double)), *v;
    size_t i, j, k;
    int pd = 1;
    if (!L) return HYQ_E_MEMORY;
    v = L + n * n;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) L[i * n + j] = K[i * ld + j] + (i == j ? lam : 0.0);
    for (j = 0; j < n && pd; ++j) {
        double d = L[j * n + j];
        for (k = 0; k < j; ++k) d -= L[j * n + k] * L[j * n + k];
        if (!(d > 0.0)) { pd = 0; break; }
        d = sqrt(d); L[j * n + j] = d;
        for (i = j + 1; i < n; ++i) {
            double s = L[i * n + j];
            for (k = 0; k < j; ++k) s -= L[i * n + k] * L[j * n + k];
            L[i * n + j] = s / d;
        }
    }
    if (pd) {
        for (i = 0; i < n; ++i) { double s = y[i]; for (k = 0; k < i; ++k) s -= L[i * n + k] * v[k]; v[i] = s / L[i * n + i]; }
        for (i = n; i-- > 0;) { double s = v[i]; for (k = i + 1; k < n; ++k) s -= L[k * n + i] * a[k]; a[i] = s / L[i * n + i]; }
        free(L);
        return HYQ_OK;
    }
    /* Householder QR: Q^T applied to y in place, back substitution on R */
    for (i = 0; i < n; ++i) { for (j = 0; j < n; ++j) L[i * n + j] = K[i * ld + j] + (i == j ? lam : 0.0); v[i] = y[i]; }
    for (k = 0; k < n; ++k) {
        double nrm = 0.0, mx = 0.0, alpha, vk, beta;
        for (i = k; i < n; ++i) mx = fmax(mx, fabs(L[i * n + k]));
        if (!(mx > 0.0)) { free(L); return HYQ_E_NUMERIC; }
        for (i = k; i < n; ++i) { const double t = L[i * n + k] / mx; nrm += t * t; }
        nrm = mx * sqrt(nrm);
        alpha = L[k * n + k] > 0.0 ? -nrm : nrm;
        vk = L[k * n + k] - alpha; /* Householder vector u = (vk, L[k+1..n-1][k]) */
        beta = -1.0 / (alpha * vk);  /* 2 / |u|^2 */
        L[k * n + k] = vk;
        for (j = k + 1; j < n; ++j) {
            double s = 0.0;
            for (i = k; i < n; ++i) s += L[i * n + k] * L[i * n + j];
            s *= beta;
            for (i = k; i < n; ++i) L[i * n + j] -= s * L[i * n + k];
        }
        { double s = 0.0; for (i = k; i < n; ++i) s += L[i * n + k] * v[i]; s *= beta; for (i = k; i < n; ++i) v[i] -= s * L[i * n + k]; }
        L[k * n + k] = alpha;
    }
    for (i = n; i-- > 0;) {
        double s = v[i];
        for (k = i + 1; k < n; ++k) s -= L[i * n + k] * a[k];
        if (L[i * n + i] == 0.0) { free(L); return HYQ_E_NUMERIC; }
        a[i] = s / L[i * n + i];
    }
    free(L);
    return HYQ_OK;
}
/* dual SVM by SMO (maximal-violating-pair working set, LIBSVM two-variable update); f(x) = sum a_m y_m K(x, x_m) + b */
static int qk_smo(const double *K, size_t ld, size_t n, const double *y, double C, double *a, double *b) {
    double *G = (double *)malloc(n * sizeof(double)), ub = HUGE_VAL, lb = -HUGE_VAL, sfree = 0.0;
    const double eps = 1e-8, tau = 1e-12;
    size_t t, it, nfree = 0, maxit = 100000 + 1000 * n;
    if (!G) return HYQ_E_MEMORY;
    for (t = 0; t < n; ++t) { a[t] = 0.0; G[t] = -1.0; }
    for (it = 0; it < maxit; ++it) {
        double gmax = -HUGE_VAL, gmin = HUGE_VAL, qc, dai, daj, oi, oj;
        size_t i = n, j = n;
        for (t = 0; t < n; ++t) {
            const double v = -y[t] * G[t];
            const int up = (y[t] > 0.0 && a[t] < C) || (y[t] < 0.0 && a[t] > 0.0);
            const int low = (y[t] > 0.0 && a[t] > 0.0) || (y[t] < 0.0 && a[t] < C);
            if (up && v > gmax) { gmax = v; i = t; }
            if (low && v < gmin) { gmin = v; j = t; }
        }
        if (i == n || j == n || gmax - gmin < eps) break;
        oi = a[i]; oj = a[j];
        if (y[i] != y[j]) {
            const double qij = y[i] * y[j] * K[i * ld + j], diff = a[i] - a[j];
            double delta;
            qc = K[i * ld + i] + K[j * ld + j] + 2.0 * qij; if (qc <= 0.0) qc = tau;
            delta = (-G[i] - G[j]) / qc;
            a[i] += delta; a[j] += delta;
            if (diff > 0.0) { if (a[j] < 0.0) { a[j] = 0.0; a[i] = diff; } }
            else { if (a[i] < 0.0) { a[i] = 0.0; a[j] = -diff; } }
            if (diff > 0.0) { if (a[i] > C) { a[i] = C; a[j] = C - diff; } }
            else { if (a[j] > C) { a[j] = C; a[i] = C + diff; } }
        } else {
            const double qij = y[i] * y[j] * K[i * ld + j], sum = a[i] + a[j];
            double delta;
            qc = K[i * ld + i] + K[j * ld + j] - 2.0 * qij; if (qc <= 0.0) qc = tau;
            delta = (G[i] - G[j]) / qc;
            a[i] -= delta; a[j] += delta;
            if (sum > C) { if (a[i] > C) { a[i] = C; a[j] = sum - C; } }
            else { if (a[j] < 0.0) { a[j] = 0.0; a[i] = sum; } }
            if (sum > C) { if (a[j] > C) { a[j] = C; a[i] = sum - C; } }
            else { if (a[i] < 0.0) { a[i] = 0.0; a[j] = sum; } }
        }
        dai = a[i] - oi; daj = a[j] - oj;
        for (t = 0; t < n; ++t) G[t] += y[t] * (y[i] * K[t * ld + i] * dai + y[j] * K[t * ld + j] * daj);
    }
    for (t = 0; t < n; ++t) {
        const double yg = y[t] * G[t];
        if (a[t] >= C) { if (y[t] < 0.0) ub = fmin(ub, yg); else lb = fmax(lb, yg); }
        else if (a[t] <= 0.0) { if (y[t] > 0.0) ub = fmin(ub, yg); else lb = fmax(lb, yg); }
        else { ++nfree; sfree += yg; }
    }
    if (nfree > 0) *b = -sfree / (double)nfree;
    else if (isfinite(ub) && isfinite(lb)) *b = -0.5 * (ub + lb);
    else *b = isfinite(ub) ? -ub : isfinite(lb) ? -lb : 0.0;
    free(G);
    return HYQ_OK;
}

/* ------------------------------------------------------------------ vtable */
static int qk_finish(qk_t *s);

static int qk_next(void *self, const hyq_request **out) {
    qk_t *s = (qk_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == QK_FAILED) return s->status;
    if (s->phase == QK_DONE) return HYQ_DONE;
    if (s->nitems == 0) { const int rc = qk_finish(s); return rc < 0 ? rc : HYQ_DONE; }
    if (!s->awaiting) { s->req.id = ++s->req_counter; s->awaiting = 1; }
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static int qk_finish(qk_t *s) {
    const size_t N = s->N, M = s->M, nout = s->nout, off = (M < N) ? M : 0;
    const int32_t task = s->o.task_kind;
    size_t i, m;
    int rc;
    if (task == HYQ_KERNEL_TASK_GRAM_ONLY) {
        double lmin = 0.0;
        rc = qk_psd(s->K, N, N, s->o.clip_psd, &lmin);
        if (rc < 0) return qk_fail(s, rc, "hyq_qkernel: out of memory");
        memcpy(s->vals, s->K, N * N * sizeof(double));
        s->err = fmax(0.0, -lmin);
    } else if (task == HYQ_KERNEL_TASK_KRR || task == HYQ_KERNEL_TASK_SVM) {
        double *a = (double *)calloc(M, sizeof(double)), b = 0.0, acc = 0.0, lmin;
        if (!a) return qk_fail(s, HYQ_E_MEMORY, "hyq_qkernel: out of memory");
        if (s->o.clip_psd) { rc = qk_psd(s->K, N, M, 1, &lmin); if (rc < 0) { free(a); return qk_fail(s, rc, "hyq_qkernel: out of memory"); } }
        if (task == HYQ_KERNEL_TASK_KRR) rc = qk_ridge(s->K, N, M, s->o.reg_lambda, s->y, a);
        else rc = qk_smo(s->K, N, M, s->y, 1.0 / (2.0 * s->o.reg_lambda), a, &b);
        if (rc < 0) { free(a); return qk_fail(s, rc, rc == HYQ_E_MEMORY ? "hyq_qkernel: out of memory" : "hyq_qkernel: singular kernel system"); }
        for (i = 0; i < nout; ++i) {
            double f = (task == HYQ_KERNEL_TASK_SVM) ? b : 0.0;
            for (m = 0; m < M; ++m) f += (task == HYQ_KERNEL_TASK_SVM ? a[m] * s->y[m] : a[m]) * s->K[(off + i) * N + m];
            s->vals[i] = f;
        }
        for (i = 0; i < M; ++i) { /* training error */
            double f = (task == HYQ_KERNEL_TASK_SVM) ? b : 0.0;
            for (m = 0; m < M; ++m) f += (task == HYQ_KERNEL_TASK_SVM ? a[m] * s->y[m] : a[m]) * s->K[i * N + m];
            if (task == HYQ_KERNEL_TASK_KRR) acc += (f - s->y[i]) * (f - s->y[i]);
            else acc += (f * s->y[i] > 0.0) ? 0.0 : 1.0;
        }
        s->err = task == HYQ_KERNEL_TASK_KRR ? sqrt(acc / (double)M) : acc / (double)M;
        free(a);
    }
    for (i = 0; i < s->nvals; ++i) if (!isfinite(s->vals[i])) return qk_fail(s, HYQ_E_NUMERIC, "hyq_qkernel: non-finite output");
    if (!isfinite(s->err)) return qk_fail(s, HYQ_E_NUMERIC, "hyq_qkernel: non-finite error estimate");
    s->phase = QK_DONE;
    return HYQ_DONE;
}

static int qk_feed(void *self, const hyq_reply *rep) {
    qk_t *s = (qk_t *)self;
    const size_t N = s ? s->N : 0, nq = s ? s->nq : 0;
    size_t k, i, j;
    if (!s) return HYQ_E_ARG;
    if (s->phase == QK_FAILED) return s->status;
    if (!s->awaiting) return qk_fail(s, HYQ_E_ARG, "hyq_qkernel: feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->req.nitems || (rep->nitems && !rep->results))
        return qk_fail(s, HYQ_E_ARG, "hyq_qkernel: reply does not match the outstanding request");
    for (k = 0; k < rep->nitems; ++k) if (rep->results[k].status < 0) {
        char b[96]; snprintf(b, sizeof(b), "hyq_qkernel: backend item %lu failed with status %d", (unsigned long)k, (int)rep->results[k].status);
        return qk_fail(s, rep->results[k].status, b);
    }
    for (k = 0; k < rep->nitems; ++k) {
        const hyq_result *r = &rep->results[k];
        if (s->use_counts) {
            uint64_t sum = 0; const uint64_t shots = s->o.shots_per_entry;
            if (r->nkeys == 0 || !r->keys || !r->counts) return qk_fail(s, HYQ_E_BACKEND, "hyq_qkernel: COUNTS result without keys / counts");
            for (i = 0; i < r->nkeys; ++i) {
                if ((r->keys[i] >> nq) != 0) return qk_fail(s, HYQ_E_BACKEND, "hyq_qkernel: COUNTS key outside the register");
                if (r->counts[i] > shots - sum) return qk_fail(s, HYQ_E_BACKEND, "hyq_qkernel: COUNTS exceed the requested shots");
                sum += r->counts[i];
            }
            if (sum != shots) return qk_fail(s, HYQ_E_BACKEND, "hyq_qkernel: COUNTS do not sum to the requested shots");
        } else {
            if (!r->mean) return qk_fail(s, HYQ_E_BACKEND, "hyq_qkernel: AVERAGES result without means");
            for (i = 0; i < s->nobs; ++i) if (!isfinite(r->mean[i])) return qk_fail(s, HYQ_E_NUMERIC, "hyq_qkernel: non-finite expectation value");
        }
        s->flags |= r->flags;
    }
    s->awaiting = 0;
    if (s->o.kernel_kind == HYQ_KERNEL_FIDELITY) {
        for (i = 0; i < N; ++i) for (j = 0; j < N; ++j) s->K[i * N + j] = i == j ? 1.0 : 0.0;
        for (k = 0; k < s->npair; ++k) {
            const hyq_result *r = &rep->results[k];
            double p0 = 0.0;
            if (s->use_counts) { for (i = 0; i < r->nkeys; ++i) if (r->keys[i] == 0) p0 += (double)r->counts[i]; p0 /= (double)s->o.shots_per_entry; }
            else p0 = r->mean[0];
            p0 = p0 < 0.0 ? 0.0 : p0 > 1.0 ? 1.0 : p0;
            p0 = pow(p0, (double)s->o.fidelity_copies);
            s->K[s->pi[k] * N + s->pj[k]] = s->K[s->pj[k] * N + s->pi[k]] = p0;
        }
    } else if (s->o.kernel_kind == HYQ_KERNEL_PROJECTED) {
        const double g = s->o.rbf_gamma;
        for (i = 0; i < N; ++i) {
            s->K[i * N + i] = 1.0;
            for (j = i + 1; j < N; ++j) {
                double d2 = 0.0; size_t bsel, q;
                for (bsel = 0; bsel < 3; ++bsel) for (q = 0; q < nq; ++q) {
                    const double dv = rep->results[3 * i + bsel].mean[q] - rep->results[3 * j + bsel].mean[q];
                    d2 += dv * dv;
                }
                s->K[i * N + j] = s->K[j * N + i] = exp(-g * d2);
            }
        }
    } else { /* swap classifier: values = <Z_anc Z_label> */
        double emax = 0.0;
        for (k = 0; k < s->nout; ++k) {
            const hyq_result *r = &rep->results[k];
            s->vals[k] = r->mean[0];
            if (s->o.shots_per_entry) {
                double se = (r->var && isfinite(r->var[0]) && r->var[0] >= 0.0) ? sqrt(r->var[0])
                          : sqrt(fmax(0.0, 1.0 - r->mean[0] * r->mean[0]) / (double)s->o.shots_per_entry);
                emax = fmax(emax, se);
            }
        }
        s->err = emax;
    }
    return qk_finish(s);
}

static int qk_report(void *self, hyq_report *out) {
    qk_t *s = (qk_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    if (s->phase == QK_FAILED) return s->status;
    if (s->phase != QK_DONE) return HYQ_E_ARG;
    s->rep_buf.nvalues = s->nvals; s->rep_buf.values = s->vals;
    s->rep_buf.error = s->err;
    s->rep_buf.problem_size = s->rep_buf.quantum_size = (uint64_t)s->N;
    s->rep_buf.converged = 1;
    s->rep_buf.flags = s->flags;
    *out = s->rep_buf;
    return HYQ_OK;
}

static const char *qk_error(void *self) { const qk_t *s = (const qk_t *)self; if (!s) return "hyq_qkernel: NULL handle"; return s->err_s[0] ? s->err_s : "hyq_qkernel: no error"; }

static void qk_destroy(void *self) {
    qk_t *s = (qk_t *)self;
    if (!s) return;
    free(s->X); free(s->y); free(s->w); free(s->cops); free(s->tops); free(s->oterms); free(s->obs);
    free(s->items); free(s->thetas); free(s->pi); free(s->pj); free(s->K); free(s->vals);
    free(s);
}

void hyq_qkernel_options_init(hyq_qkernel_options *opts) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    opts->struct_size = sizeof(*opts);
    opts->kernel_kind = HYQ_KERNEL_FIDELITY;
    opts->task_kind = HYQ_KERNEL_TASK_GRAM_ONLY;
    opts->fidelity_copies = 1;
    opts->clip_psd = 1;
    opts->rbf_gamma = 1.0;
    opts->reg_lambda = 1e-3;
    opts->sample_weights = NULL;
    opts->shots_per_entry = 0;
    opts->n_train = 0;
    opts->seed = 1;
}

/* FIDELITY: adjoint of one feature-map op (params shifted by nf) appended to e */
static void qk_adjoint(qk_em *e, hyq_op o, int32_t nf) {
    int a;
    for (a = 0; a < 3; ++a) if (o.a[a].param >= 0) o.a[a].param += nf;
    switch (o.gate) {
    case HYQ_S: o.gate = HYQ_SDG; qk_put(e, o); return;
    case HYQ_SDG: o.gate = HYQ_S; qk_put(e, o); return;
    case HYQ_SX: { hyq_op x = o; x.gate = HYQ_X; qk_put(e, x); qk_put(e, o); return; } /* SX^dagger = X SX */
    case HYQ_RX: case HYQ_RY: case HYQ_RZ: case HYQ_RZZ: case HYQ_PAULI_ROT:
        o.a[0].scale = -o.a[0].scale; o.a[0].shift = -o.a[0].shift; qk_put(e, o); return;
    case HYQ_PRX: o.a[0].scale = -o.a[0].scale; o.a[0].shift = -o.a[0].shift; qk_put(e, o); return;
    case HYQ_U3: {
        const hyq_angle a1 = o.a[1];
        o.a[0].scale = -o.a[0].scale; o.a[0].shift = -o.a[0].shift;
        o.a[1] = o.a[2]; o.a[1].scale = -o.a[1].scale; o.a[1].shift = -o.a[1].shift;
        o.a[2] = a1; o.a[2].scale = -o.a[2].scale; o.a[2].shift = -o.a[2].shift;
        qk_put(e, o); return;
    }
    default: qk_put(e, o); return; /* H, X, Y, Z, CX, CZ, SWAP, ECR: self-inverse */
    }
}

hyq_alg *hyq_qkernel_new(const hyq_circuit *feature_map, const double *X_row_major, size_t nsamples, size_t nfeatures,
                         const double *y_optional, const hyq_qkernel_options *opts) {
    qk_t *s = NULL;
    int32_t kind, task, nq;
    size_t i, j, k, N, nf, M;
    uint64_t qm, tag;
    if (!feature_map || !X_row_major || !opts) return NULL;
    if (opts->struct_size != sizeof(hyq_qkernel_options)) return NULL;
    N = nsamples; nf = nfeatures; kind = opts->kernel_kind; task = opts->task_kind; M = opts->n_train;
    if (N == 0 || nf == 0 || feature_map->nparams < 0 || (size_t)feature_map->nparams != nf) return NULL;
    nq = feature_map->nqubits;
    if (nq < 1 || nq > 62 || (feature_map->nops > 0 && !feature_map->ops)) return NULL;
    if (kind == HYQ_KERNEL_SWAP_CLASSIFIER) { if (task != HYQ_KERNEL_TASK_HELSTROM) return NULL; }
    else if (kind == HYQ_KERNEL_FIDELITY || kind == HYQ_KERNEL_PROJECTED) {
        if (task != HYQ_KERNEL_TASK_GRAM_ONLY && task != HYQ_KERNEL_TASK_KRR && task != HYQ_KERNEL_TASK_SVM) return NULL;
    } else return NULL;
    if (opts->fidelity_copies < 1 || (opts->clip_psd != 0 && opts->clip_psd != 1)) return NULL;
    if (kind == HYQ_KERNEL_PROJECTED && (!(opts->rbf_gamma > 0.0) || !isfinite(opts->rbf_gamma))) return NULL;
    if ((task == HYQ_KERNEL_TASK_KRR || task == HYQ_KERNEL_TASK_SVM) && (!(opts->reg_lambda > 0.0) || !isfinite(opts->reg_lambda))) return NULL;
    if (task != HYQ_KERNEL_TASK_GRAM_ONLY && (!y_optional || M == 0 || M > N)) return NULL;
    if (M > N) return NULL;
    if (opts->sample_weights) {
        double sum = 0.0;
        for (i = 0; i < M; ++i) { const double w = opts->sample_weights[i]; if (!(w >= 0.0) || !isfinite(w)) return NULL; sum += w; }
        if (fabs(sum - 1.0) > 1e-6) return NULL;
    }
    if (task != HYQ_KERNEL_TASK_GRAM_ONLY) for (i = 0; i < M; ++i) { /* never read y beyond n_train */
        const double v = y_optional[i];
        if (!isfinite(v)) return NULL;
        if ((task == HYQ_KERNEL_TASK_SVM || task == HYQ_KERNEL_TASK_HELSTROM) && fabs(fabs(v) - 1.0) > 1e-9) return NULL;
    }
    if ((double)N * (double)nf > 1e9) return NULL;
    for (i = 0; i < N * nf; ++i) if (!isfinite(X_row_major[i])) return NULL;
    qm = nq >= 64 ? ~0ULL : (1ULL << nq) - 1ULL;
    for (i = 0; i < feature_map->nops; ++i) {
        const hyq_op *o = &feature_map->ops[i]; int a;
        if (o->gate < HYQ_H || o->gate > HYQ_PAULI_ROT) return NULL;
        if (o->gate != HYQ_PAULI_ROT && (o->q[0] < 0 || o->q[0] >= nq)) return NULL;
        if (qk_is2q(o->gate) && (o->q[1] < 0 || o->q[1] >= nq || o->q[1] == o->q[0])) return NULL;
        if (o->gate == HYQ_PAULI_ROT && (((o->x | o->z) & ~qm) != 0 || (o->x | o->z) == 0)) return NULL;
        for (a = 0; a < qk_nang(o->gate); ++a) {
            if (o->a[a].param >= 0 && (size_t)o->a[a].param >= nf) return NULL;
            if (!isfinite(o->a[a].shift) || (o->a[a].param >= 0 && !isfinite(o->a[a].scale))) return NULL;
        }
    }
    if (kind == HYQ_KERNEL_FIDELITY && nq > 10 && opts->shots_per_entry == 0) return NULL; /* see strike report */
    if (kind != HYQ_KERNEL_SWAP_CLASSIFIER && (double)N * (double)N > 1e8) return NULL;

    s = (qk_t *)calloc(1, sizeof(qk_t));
    if (!s) return NULL;
    s->o = *opts; s->o.sample_weights = NULL;
    s->N = N; s->nf = nf; s->M = M; s->nq = (size_t)nq;
    s->nout = (M < N) ? N - M : M;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = qk_next; s->base.feed = qk_feed; s->base.report = qk_report; s->base.error = qk_error; s->base.destroy = qk_destroy;
    s->X = (double *)malloc(N * nf * sizeof(double));
    if (!s->X) goto fail;
    memcpy(s->X, X_row_major, N * nf * sizeof(double));
    if (M > 0 && y_optional) {
        s->y = (double *)malloc(M * sizeof(double)); s->w = (double *)malloc(M * sizeof(double));
        if (!s->y || !s->w) goto fail;
        for (i = 0; i < M; ++i) {
            s->y[i] = (task == HYQ_KERNEL_TASK_SVM || task == HYQ_KERNEL_TASK_HELSTROM) ? (y_optional[i] > 0.0 ? 1.0 : -1.0) : y_optional[i];
            s->w[i] = opts->sample_weights ? opts->sample_weights[i] : 1.0 / (double)M;
        }
    }
    tag = qk_mix((uint64_t)(uintptr_t)s ^ 0x514BULL ^ opts->seed);
    s->circ.id = tag;
    s->nvals = task == HYQ_KERNEL_TASK_GRAM_ONLY ? N * N : s->nout;
    s->vals = (double *)calloc(s->nvals ? s->nvals : 1, sizeof(double));
    if (!s->vals) goto fail;

    if (kind == HYQ_KERNEL_FIDELITY) {
        qk_em e; size_t p;
        const size_t nfo = feature_map->nops;
        s->K = (double *)malloc(N * N * sizeof(double));
        if (!s->K) goto fail;
        /* pairs */
        if (task == HYQ_KERNEL_TASK_GRAM_ONLY) s->npair = N * (N - 1) / 2;
        else s->npair = M * (M - 1) / 2 + (N - M) * M;
        if ((double)s->npair * 2.0 * (double)nf > 2e8) goto fail;
        s->pi = (size_t *)malloc((s->npair ? s->npair : 1) * sizeof(size_t)); s->pj = (size_t *)malloc((s->npair ? s->npair : 1) * sizeof(size_t));
        s->thetas = (double *)malloc((s->npair ? s->npair : 1) * 2 * nf * sizeof(double));
        if (!s->pi || !s->pj || !s->thetas) goto fail;
        for (p = 0, i = 0; i < N; ++i) {
            const size_t jmax = (task == HYQ_KERNEL_TASK_GRAM_ONLY || i < M) ? i : M; /* skip test-vs-test */
            for (j = 0; j < jmax; ++j) { s->pi[p] = i; s->pj[p] = j; ++p; }
        }
        for (p = 0; p < s->npair; ++p) { /* theta = [x_j, x_i]: U(x_j) then U^dagger(x_i) */
            memcpy(s->thetas + p * 2 * nf, s->X + s->pj[p] * nf, nf * sizeof(double));
            memcpy(s->thetas + p * 2 * nf + nf, s->X + s->pi[p] * nf, nf * sizeof(double));
        }
        e.o = NULL; e.n = 0; e.bad = 0;
        for (i = 0; i < nfo; ++i) qk_put(&e, feature_map->ops[i]);
        for (i = nfo; i-- > 0;) qk_adjoint(&e, feature_map->ops[i], (int32_t)nf);
        s->cops = (hyq_op *)malloc((e.n ? e.n : 1) * sizeof(hyq_op));
        if (!s->cops) goto fail;
        k = e.n; e.o = s->cops; e.n = 0; e.bad = 0;
        for (i = 0; i < nfo; ++i) qk_put(&e, feature_map->ops[i]);
        for (i = nfo; i-- > 0;) qk_adjoint(&e, feature_map->ops[i], (int32_t)nf);
        if (e.bad || e.n != k) goto fail;
        s->circ.nqubits = nq; s->circ.nparams = (int32_t)(2 * nf); s->circ.nops = e.n; s->circ.ops = s->cops;
        s->use_counts = nq > 10;
        if (!s->use_counts) {
            const size_t nt = (size_t)1 << nq;
            s->oterms = (hyq_pauli *)malloc(nt * sizeof(hyq_pauli)); s->obs = (hyq_observable *)malloc(sizeof(hyq_observable));
            if (!s->oterms || !s->obs) goto fail;
            for (i = 0; i < nt; ++i) { s->oterms[i].x = 0; s->oterms[i].z = (uint64_t)i; s->oterms[i].coeff = 1.0 / (double)nt; }
            s->obs[0].nterms = nt; s->obs[0].terms = s->oterms; s->nobs = 1;
        }
        s->nitems = s->npair;
        s->items = (hyq_item *)calloc(s->nitems ? s->nitems : 1, sizeof(hyq_item));
        if (!s->items) goto fail;
        for (p = 0; p < s->npair; ++p) {
            hyq_item *it = &s->items[p];
            it->circuit = &s->circ; it->theta = s->thetas + p * 2 * nf; it->tail = NULL; it->fold = 1;
            it->shots = opts->shots_per_entry;
            if (s->use_counts) { it->kind = HYQ_COUNTS; it->nobs = 0; it->obs = NULL; }
            else { it->kind = HYQ_AVERAGES; it->nobs = 1; it->obs = s->obs; }
        }
    } else if (kind == HYQ_KERNEL_PROJECTED) {
        size_t nt = 0;
        s->K = (double *)malloc(N * N * sizeof(double));
        s->cops = (hyq_op *)malloc((feature_map->nops ? feature_map->nops : 1) * sizeof(hyq_op));
        s->tops = (hyq_op *)malloc(3 * (size_t)nq * sizeof(hyq_op));
        s->oterms = (hyq_pauli *)malloc((size_t)nq * sizeof(hyq_pauli)); s->obs = (hyq_observable *)malloc((size_t)nq * sizeof(hyq_observable));
        if (!s->K || !s->cops || !s->tops || !s->oterms || !s->obs) goto fail;
        if (feature_map->nops) memcpy(s->cops, feature_map->ops, feature_map->nops * sizeof(hyq_op));
        s->circ.nqubits = nq; s->circ.nparams = (int32_t)nf; s->circ.nops = feature_map->nops; s->circ.ops = s->cops;
        for (i = 0; i < (size_t)nq; ++i) s->tops[nt++] = qk_op(HYQ_H, (int32_t)i, -1, 0.0);
        s->tails[0].id = tag + 1; s->tails[0].nqubits = nq; s->tails[0].nparams = 0; s->tails[0].nops = (size_t)nq; s->tails[0].ops = s->tops;
        for (i = 0; i < (size_t)nq; ++i) { s->tops[nt++] = qk_op(HYQ_SDG, (int32_t)i, -1, 0.0); s->tops[nt++] = qk_op(HYQ_H, (int32_t)i, -1, 0.0); }
        s->tails[1].id = tag + 2; s->tails[1].nqubits = nq; s->tails[1].nparams = 0; s->tails[1].nops = 2 * (size_t)nq; s->tails[1].ops = s->tops + nq;
        for (i = 0; i < (size_t)nq; ++i) { s->oterms[i].x = 0; s->oterms[i].z = 1ULL << i; s->oterms[i].coeff = 1.0; s->obs[i].nterms = 1; s->obs[i].terms = &s->oterms[i]; }
        s->nobs = (size_t)nq;
        s->nitems = 3 * N;
        s->items = (hyq_item *)calloc(s->nitems, sizeof(hyq_item));
        if (!s->items) goto fail;
        for (i = 0; i < N; ++i) for (k = 0; k < 3; ++k) {
            hyq_item *it = &s->items[3 * i + k];
            it->circuit = &s->circ; it->theta = s->X + i * nf; it->tail = k < 2 ? &s->tails[k] : NULL;
            it->kind = HYQ_AVERAGES; it->fold = 1; it->shots = opts->shots_per_entry; it->nobs = (size_t)nq; it->obs = s->obs;
        }
    } else {
        qk_sw P; qk_em e; int kk = 0; size_t ntot;
        while (((size_t)1 << kk) < M) ++kk;
        if (kk < 1) kk = 1;
        ntot = 1 + (size_t)kk + 2 * (size_t)opts->fidelity_copies * (size_t)nq + 1;
        if (opts->fidelity_copies > 16 || ntot > 16) goto fail;
        P.nq = (size_t)nq; P.M = M; P.nf = nf; P.k = kk; P.nc = opts->fidelity_copies; P.X = s->X; P.y = s->y; P.w = s->w; P.fm = feature_map;
        e.o = NULL; e.n = 0; e.bad = 0;
        if (qk_emit_swap(&e, &P) != 0) goto fail;
        if ((double)e.n > QK_MAX_OPS) goto fail;
        s->cops = (hyq_op *)malloc(e.n * sizeof(hyq_op));
        if (!s->cops) goto fail;
        k = e.n; e.o = s->cops; e.n = 0; e.bad = 0;
        if (qk_emit_swap(&e, &P) != 0 || e.bad || e.n != k) goto fail;
        s->circ.nqubits = (int32_t)ntot; s->circ.nparams = (int32_t)nf; s->circ.nops = e.n; s->circ.ops = s->cops;
        s->oterms = (hyq_pauli *)malloc(sizeof(hyq_pauli)); s->obs = (hyq_observable *)malloc(sizeof(hyq_observable));
        if (!s->oterms || !s->obs) goto fail;
        s->oterms[0].x = 0; s->oterms[0].z = 1ULL | (1ULL << (ntot - 1)); s->oterms[0].coeff = 1.0;
        s->obs[0].nterms = 1; s->obs[0].terms = s->oterms; s->nobs = 1;
        s->nitems = s->nout;
        s->items = (hyq_item *)calloc(s->nitems, sizeof(hyq_item));
        if (!s->items) goto fail;
        for (i = 0; i < s->nout; ++i) {
            hyq_item *it = &s->items[i];
            it->circuit = &s->circ; it->theta = s->X + ((M < N ? M : 0) + i) * nf; it->tail = NULL;
            it->kind = HYQ_AVERAGES; it->fold = 1; it->shots = opts->shots_per_entry; it->nobs = 1; it->obs = s->obs;
        }
    }
    s->req.nitems = s->nitems; s->req.items = s->items;
    s->phase = QK_SAMPLE;
    return &s->base;
fail:
    qk_destroy(s);
    return NULL;
}
