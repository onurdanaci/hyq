/* cal/src/cal_math.c - calibration synthesis (mirrors sim/src/hyq_sim.cpp calibrate()), PTM <-> vec(rho) superop,
   pre-fused folded noisy native gates, accessors (r015). C99. */
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cal_internal.h"

#define HF_OVER_KB 0.047992430733662212 /* h * 1 GHz / k_B in kelvin (sim/src/hyq_sim.cpp) */

typedef struct { double re, im; } cx;

static cx cmk(double re, double im) { cx z; z.re = re; z.im = im; return z; }
static cx cadd(cx a, cx b) { return cmk(a.re + b.re, a.im + b.im); }
static cx cmul(cx a, cx b) { return cmk(a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re); }
static cx cconj(cx a) { return cmk(a.re, -a.im); }

void cal_err(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap;
    if (!buf || cap == 0) return;
    va_start(ap, fmt);
    vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
}

/* ------------------------------------------------------------------ Pauli / unitary algebra */
static void pauli1(int a, cx *P) {
    int i;
    for (i = 0; i < 4; ++i) P[i] = cmk(0, 0);
    switch (a & 3) {
        case 1: P[1] = cmk(1, 0); P[2] = cmk(1, 0); break;
        case 2: P[1] = cmk(0, -1); P[2] = cmk(0, 1); break;
        case 3: P[0] = cmk(1, 0); P[3] = cmk(-1, 0); break;
        default: P[0] = cmk(1, 0); P[3] = cmk(1, 0); break;
    }
}
/* kron with `first` on the low bit: r[(r1*2 + r0)*4 + (c1*2 + c0)] = second[r1][c1] * first[r0][c0] */
static void kron2(const cx *first, const cx *second, cx *r) {
    int r1, r0, c1, c0;
    for (r1 = 0; r1 < 2; ++r1) for (r0 = 0; r0 < 2; ++r0) for (c1 = 0; c1 < 2; ++c1) for (c0 = 0; c0 < 2; ++c0)
        r[(r1 * 2 + r0) * 4 + (c1 * 2 + c0)] = cmul(second[r1 * 2 + c1], first[r0 * 2 + c0]);
}
static void pauli_k(int k, int a, cx *P) {
    if (k == 1) { pauli1(a, P); return; }
    {
        cx A[4], B[4];
        pauli1(a & 3, A); pauli1(a >> 2, B);
        kron2(A, B, P);
    }
}
static void cm_mul(const cx *a, const cx *b, cx *r, int d) {
    int i, j, k;
    for (i = 0; i < d * d; ++i) r[i] = cmk(0, 0);
    for (i = 0; i < d; ++i) for (k = 0; k < d; ++k) {
        const cx x = a[i * d + k];
        for (j = 0; j < d; ++j) r[i * d + j] = cadd(r[i * d + j], cmul(x, b[k * d + j]));
    }
}
static void cm_dag(const cx *a, cx *r, int d) {
    int i, j;
    for (i = 0; i < d; ++i) for (j = 0; j < d; ++j) r[j * d + i] = cconj(a[i * d + j]);
}
/* R[a][b] = Re Tr(P_a U P_b U^dag) / d */
static void ptm_of_unitary(const cx *U, int k, double *R) {
    const int d = 1 << k, d2 = d * d;
    cx Ud[16], P[16], t[16], M[16], Pa[16];
    int a, b, i, j;
    cm_dag(U, Ud, d);
    for (b = 0; b < d2; ++b) {
        pauli_k(k, b, P);
        cm_mul(U, P, t, d);
        cm_mul(t, Ud, M, d);
        for (a = 0; a < d2; ++a) {
            cx tr = cmk(0, 0);
            pauli_k(k, a, Pa);
            for (i = 0; i < d; ++i) for (j = 0; j < d; ++j) tr = cadd(tr, cmul(Pa[i * d + j], M[j * d + i]));
            R[a * d2 + b] = tr.re / d;
        }
    }
}
/* unitary of a pre-fusable gate (local bit 0 = q[0]); `dag` returns U^dag. Returns k (1 or 2), 0 if unsupported */
static int gate_u(int32_t g, int dag, cx *U) {
    const double r2 = 0.70710678118654752440;
    cx tmp[16];
    int i, k = 2;
    for (i = 0; i < 16; ++i) tmp[i] = cmk(0, 0);
    switch (g) {
        case HYQ_X: pauli1(1, tmp); k = 1; break;
        case HYQ_SX: tmp[0] = cmk(0.5, 0.5); tmp[1] = cmk(0.5, -0.5); tmp[2] = cmk(0.5, -0.5); tmp[3] = cmk(0.5, 0.5); k = 1; break;
        case HYQ_CX: tmp[0] = cmk(1, 0); tmp[2 * 4 + 2] = cmk(1, 0); tmp[3 * 4 + 1] = cmk(1, 0); tmp[1 * 4 + 3] = cmk(1, 0); break;
        case HYQ_CZ: tmp[0] = cmk(1, 0); tmp[5] = cmk(1, 0); tmp[10] = cmk(1, 0); tmp[15] = cmk(-1, 0); break;
        case HYQ_SWAP: tmp[0] = cmk(1, 0); tmp[1 * 4 + 2] = cmk(1, 0); tmp[2 * 4 + 1] = cmk(1, 0); tmp[15] = cmk(1, 0); break;
        case HYQ_ECR: {
            cx X[4], I[4], Y[4], A[16], B[16];
            pauli1(1, X); pauli1(0, I); pauli1(2, Y);
            kron2(X, I, A); kron2(Y, X, B);
            for (i = 0; i < 16; ++i) tmp[i] = cmk(r2 * (A[i].re - B[i].re), r2 * (A[i].im - B[i].im));
            break;
        }
        default: return 0;
    }
    {
        const int d = 1 << k;
        if (dag) cm_dag(tmp, U, d);
        else for (i = 0; i < d * d; ++i) U[i] = tmp[i];
    }
    return k;
}

/* ------------------------------------------------------------------ real matrices */
static void rm_mul(const double *a, const double *b, double *r, int d) {
    double t[256];
    int i, j, k;
    for (i = 0; i < d * d; ++i) t[i] = 0.0;
    for (i = 0; i < d; ++i) for (k = 0; k < d; ++k) {
        const double x = a[i * d + k];
        for (j = 0; j < d; ++j) t[i * d + j] += x * b[k * d + j];
    }
    memcpy(r, t, (size_t)d * d * sizeof(double));
}
static void rm_kron4(const double *first, const double *second, double *r) {
    int a1, a0, b1, b0;
    for (a1 = 0; a1 < 4; ++a1) for (a0 = 0; a0 < 4; ++a0) for (b1 = 0; b1 < 4; ++b1) for (b0 = 0; b0 < 4; ++b0)
        r[(a0 + 4 * a1) * 16 + (b0 + 4 * b1)] = first[a0 * 4 + b0] * second[a1 * 4 + b1];
}

/* vec(rho) superop, column stacking s = r + d*c: S = T R T^dag / d with T[s][a] = P_a[r][c] */
void cal_superop_of_ptm(const double *R, int k, double *S) {
    const int d = 1 << k, d2 = d * d;
    cx T[256], M[256], P[16];
    int a, b, s, si, r, c;
    for (a = 0; a < d2; ++a) {
        pauli_k(k, a, P);
        for (c = 0; c < d; ++c) for (r = 0; r < d; ++r) T[(r + d * c) * d2 + a] = P[r * d + c];
    }
    for (s = 0; s < d2; ++s) for (b = 0; b < d2; ++b) {
        cx acc = cmk(0, 0);
        for (a = 0; a < d2; ++a) {
            const cx t = T[s * d2 + a];
            if (t.re == 0.0 && t.im == 0.0) continue;
            acc = cadd(acc, cmk(t.re * R[a * d2 + b], t.im * R[a * d2 + b]));
        }
        M[s * d2 + b] = acc;
    }
    for (s = 0; s < d2; ++s) for (si = 0; si < d2; ++si) {
        cx acc = cmk(0, 0);
        for (b = 0; b < d2; ++b) {
            const cx t = T[si * d2 + b];
            if (t.re == 0.0 && t.im == 0.0) continue;
            acc = cadd(acc, cmul(M[s * d2 + b], cconj(t)));
        }
        S[2 * (s * d2 + si)] = acc.re / d;
        S[2 * (s * d2 + si) + 1] = acc.im / d;
    }
}

/* ------------------------------------------------------------------ CPTP check (Trap #33 scale-safe Jacobi) */
/* smallest eigenvalue of the Hermitian n x n matrix H via cyclic Jacobi on the real-symmetric embedding
   [[Re, -Im], [Im, Re]]; entries must be finite; pre-normalized by mx0 and rescaled on exit */
static double min_eig_herm(const cx *H, int n) {
    const int m = 2 * n;
    double A[32 * 32], mx0 = 0.0, mn;
    int i, j, p, q, k, sweep;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) {
        const cx h = H[i * n + j];
        if (!isfinite(h.re) || !isfinite(h.im)) return -INFINITY;
        if (fabs(h.re) > mx0) mx0 = fabs(h.re);
        if (fabs(h.im) > mx0) mx0 = fabs(h.im);
    }
    if (mx0 == 0.0) return 0.0;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) {
        const cx h = H[i * n + j];
        A[i * m + j] = h.re / mx0; A[(i + n) * m + (j + n)] = h.re / mx0;
        A[i * m + (j + n)] = -h.im / mx0; A[(i + n) * m + j] = h.im / mx0;
    }
    for (sweep = 0; sweep < 100; ++sweep) {
        double off = 0;
        for (p = 0; p < m; ++p) for (q = p + 1; q < m; ++q) off += A[p * m + q] * A[p * m + q];
        if (off < 1e-30) break;
        for (p = 0; p < m; ++p) for (q = p + 1; q < m; ++q) {
            const double apq = A[p * m + q];
            double th, t, cs, sn;
            if (!(fabs(apq) > 1e-30)) continue;
            th = (A[q * m + q] - A[p * m + p]) / (2 * apq);
            t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1));
            cs = 1 / sqrt(t * t + 1); sn = t * cs;
            for (k = 0; k < m; ++k) {
                const double akp = A[k * m + p], akq = A[k * m + q];
                A[k * m + p] = cs * akp - sn * akq; A[k * m + q] = sn * akp + cs * akq;
            }
            for (k = 0; k < m; ++k) {
                const double apk = A[p * m + k], aqk = A[q * m + k];
                A[p * m + k] = cs * apk - sn * aqk; A[q * m + k] = sn * apk + cs * aqk;
            }
        }
    }
    mn = A[0];
    for (i = 1; i < m; ++i) if (A[i * m + i] < mn) mn = A[i * m + i];
    return mn * mx0;
}
/* Choi (input (x) output) of a k-qubit PTM: J = (1/d) sum_ab R_ab P_b^T (x) P_a */
static double ptm_min_choi_eig(const double *R, int k) {
    const int d = 1 << k, d2 = d * d;
    cx J[256], Pa[16], Pb[16];
    int a, b, i, j, o, o2;
    for (i = 0; i < d2 * d2; ++i) J[i] = cmk(0, 0);
    for (a = 0; a < d2; ++a) for (b = 0; b < d2; ++b) {
        const double w = R[a * d2 + b] / d;
        if (w == 0.0) continue;
        pauli_k(k, a, Pa); pauli_k(k, b, Pb);
        for (i = 0; i < d; ++i) for (j = 0; j < d; ++j) for (o = 0; o < d; ++o) for (o2 = 0; o2 < d; ++o2) {
            const cx z = cmul(Pb[j * d + i], Pa[o * d + o2]);
            J[(i * d + o) * d2 + (j * d + o2)] = cadd(J[(i * d + o) * d2 + (j * d + o2)], cmk(w * z.re, w * z.im));
        }
    }
    return min_eig_herm(J, d2);
}
static int ptm_ok(const double *R, int k) {
    const int d2 = 1 << (2 * k);
    int j;
    for (j = 0; j < d2 * d2; ++j) if (!isfinite(R[j])) return 0;
    if (!(fabs(R[0] - 1) < 1e-9)) return 0;
    for (j = 1; j < d2; ++j) if (!(fabs(R[j]) < 1e-9)) return 0;
    return ptm_min_choi_eig(R, k) >= -1e-9;
}

/* ------------------------------------------------------------------ noise math (noise-math.md section 1) */
static void composed_udc(double tau, double T1, double T2, double pe, double p, int order, double *u, double *d, double *c) {
    const double oma = -expm1(-tau / T1), b = exp(-tau / T2), a = 1.0 - oma, lam = 1.0 - p;
    if (order == HYQ_NOISE_THERMAL_FIRST) {
        *u = lam * pe * oma + p / 2; *d = lam * (1 - pe) * oma + p / 2;
    } else {
        *u = pe * oma + a * p / 2; *d = (1 - pe) * oma + a * p / 2;
    }
    *c = lam * b;
}
static void ptm_udc(double u, double d, double c, double *R) {
    int i;
    for (i = 0; i < 16; ++i) R[i] = 0.0;
    R[0] = 1; R[5] = c; R[10] = c; R[12] = d - u; R[15] = 1 - u - d;
}

/* ------------------------------------------------------------------ options, layout, allocation */
void hyq_cal_options_init(hyq_cal_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->noise_order = HYQ_NOISE_DEPOL_FIRST;
    o->two_q_noise_model = HYQ_2Q_CORRELATED_DEPOL;
    o->cp_policy = HYQ_CP_STRICT;
    o->overrot_axis = HYQ_OVERROT_NONE;
    o->overrot_angle_rad = 0.0;
    o->nfolds = 3;
    o->folds[0] = 1; o->folds[1] = 3; o->folds[2] = 5; o->folds[3] = 0;
}

int cal_check_options(const hyq_cal_options *o, char *err, size_t cap) {
    int i, j;
    if (!o) { cal_err(err, cap, "HYQ_E_ARG: options is NULL"); return 0; }
    if (o->struct_size != sizeof(hyq_cal_options)) { cal_err(err, cap, "HYQ_E_ARG: options.struct_size %lu != %lu", (unsigned long)o->struct_size, (unsigned long)sizeof(hyq_cal_options)); return 0; }
    if (o->noise_order < HYQ_NOISE_DEPOL_FIRST || o->noise_order > HYQ_NOISE_DIRECT_PTM) { cal_err(err, cap, "HYQ_E_ARG: noise_order %d invalid", (int)o->noise_order); return 0; }
    if (o->two_q_noise_model < HYQ_2Q_CORRELATED_DEPOL || o->two_q_noise_model > HYQ_2Q_LOCAL_DEPOL) { cal_err(err, cap, "HYQ_E_ARG: two_q_noise_model %d invalid", (int)o->two_q_noise_model); return 0; }
    if (o->cp_policy < HYQ_CP_STRICT || o->cp_policy > HYQ_CP_RESCALE_TIME) { cal_err(err, cap, "HYQ_E_ARG: cp_policy %d invalid", (int)o->cp_policy); return 0; }
    if (o->overrot_axis < HYQ_OVERROT_NONE || o->overrot_axis > HYQ_OVERROT_Z) { cal_err(err, cap, "HYQ_E_ARG: overrot_axis %d invalid", (int)o->overrot_axis); return 0; }
    if (!isfinite(o->overrot_angle_rad)) { cal_err(err, cap, "HYQ_E_ARG: overrot_angle_rad is not finite"); return 0; }
    if (o->nfolds < 1 || o->nfolds > HYQ_CAL_MAX_FOLDS) { cal_err(err, cap, "HYQ_E_ARG: nfolds %d outside [1, %d]", (int)o->nfolds, (int)HYQ_CAL_MAX_FOLDS); return 0; }
    for (i = 0; i < o->nfolds; ++i) {
        const int32_t f = o->folds[i];
        if (f < 1 || f % 2 == 0) { cal_err(err, cap, "HYQ_E_ARG: folds[%d] = %d must be an odd integer >= 1", i, (int)f); return 0; }
        for (j = 0; j < i; ++j) if (o->folds[j] == f) { cal_err(err, cap, "HYQ_E_ARG: fold %d listed twice", (int)f); return 0; }
    }
    return 1;
}

int cal_native_gates(uint32_t mask, int32_t *g1, int32_t *g1n, int32_t *g2, int32_t *g2n) {
    static const int32_t c1[CAL_G1_MAX] = {HYQ_SX, HYQ_X};
    static const int32_t c2[CAL_G2_MAX] = {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP};
    int i;
    *g1n = 0; *g2n = 0;
    for (i = 0; i < CAL_G1_MAX; ++i) if (mask & (1u << c1[i])) g1[(*g1n)++] = c1[i];
    for (i = 0; i < CAL_G2_MAX; ++i) if (mask & (1u << c2[i])) g2[(*g2n)++] = c2[i];
    return 1;
}

int cal_layout_for(cal_layout *L, int64_t nq, int64_t np, int64_t nf, int64_t g1n, int64_t g2n) {
    int64_t at = 0;
    if (nq < 1 || nq > CAL_MAX_QUBITS || np < 0 || np > CAL_MAX_PAIRS || nf < 1 || nf > HYQ_CAL_MAX_FOLDS ||
        g1n < 0 || g1n > CAL_G1_MAX || g2n < 0 || g2n > CAL_G2_MAX) return 0;
#define CAL_SLOT(f, n) do { L->f = (size_t)at; at += (n); } while (0)
    CAL_SLOT(meta, CAL_META); CAL_SLOT(freq, nq); CAL_SLOT(T1, nq); CAL_SLOT(T2, nq); CAL_SLOT(T2s, nq); CAL_SLOT(eps1, nq); CAL_SLOT(t1, nq);
    CAL_SLOT(ro_u, nq); CAL_SLOT(ro_d, nq); CAL_SLOT(pairs, 2 * np); CAL_SLOT(eps2, np); CAL_SLOT(t2, np);
    CAL_SLOT(n1, 16 * nq); CAL_SLOT(n1s, 32 * nq);
    CAL_SLOT(n2u, 256 * np); CAL_SLOT(n2t, 256 * np); CAL_SLOT(n2us, 512 * np); CAL_SLOT(n2ts, 512 * np);
    CAL_SLOT(g1p, g1n * nf * nq * 16); CAL_SLOT(g1s, g1n * nf * nq * 32);
    CAL_SLOT(g2p, g2n * 2 * nf * np * 256); CAL_SLOT(g2s, g2n * 2 * nf * np * 512);
#undef CAL_SLOT
    if ((uint64_t)at > (uint64_t)(SIZE_MAX / sizeof(double))) return 0;
    L->total = (size_t)at;
    return 1;
}

void cal_fill_meta(double *m, const hyq_cal_bundle *b) {
    uint32_t h = 2166136261u;
    const char *s;
    int i;
    for (i = 0; i < CAL_META; ++i) m[i] = 0.0;
    m[0] = (double)b->hw.native_mask; m[1] = b->hw.virtual_rz; m[2] = b->hw.temperature_k;
    m[3] = b->opts.noise_order; m[4] = b->opts.two_q_noise_model; m[5] = b->opts.cp_policy; m[6] = b->opts.overrot_axis;
    m[7] = b->opts.overrot_angle_rad; m[8] = b->opts.nfolds;
    for (i = 0; i < HYQ_CAL_MAX_FOLDS; ++i) m[9 + i] = i < b->opts.nfolds ? b->opts.folds[i] : 0;
    m[13] = b->cp_clipped;
    m[14] = (double)(b->has_freq | (b->has_eps1 << 1) | (b->has_eps2 << 2) | (b->has_t2star_in << 3));
    for (s = b->hw.device_name; *s; ++s) { h ^= (unsigned char)*s; h *= 16777619u; }
    h ^= 0; h *= 16777619u;
    for (s = b->hw.calibration_timestamp; *s; ++s) { h ^= (unsigned char)*s; h *= 16777619u; }
    m[15] = (double)h;
}

void cal_wire(hyq_cal_bundle *b) {
    double *p = b->pay;
    b->hw.freq_ghz = b->has_freq ? p + b->L.freq : NULL;
    b->hw.T1 = p + b->L.T1; b->hw.T2 = p + b->L.T2; b->hw.T2star = p + b->L.T2s;
    b->hw.eps1 = b->has_eps1 ? p + b->L.eps1 : NULL;
    b->hw.t1 = p + b->L.t1; b->hw.ro_u = p + b->L.ro_u; b->hw.ro_d = p + b->L.ro_d;
    b->hw.pairs = b->pairs_i;
    b->hw.eps2 = b->has_eps2 ? p + b->L.eps2 : NULL;
    b->hw.t2 = p + b->L.t2;
    b->hw.gst_ptm1 = p + b->L.n1;
    b->hw.gst_ptm2 = p + b->L.n2u;
}

hyq_cal_bundle *cal_alloc(int32_t nq, int32_t np, const hyq_cal_options *o, uint32_t native_mask) {
    hyq_cal_bundle *b = (hyq_cal_bundle *)calloc(1, sizeof(*b));
    if (!b) return NULL;
    b->opts = *o;
    cal_native_gates(native_mask, b->g1, &b->g1n, b->g2, &b->g2n);
    if (!cal_layout_for(&b->L, nq, np, o->nfolds, b->g1n, b->g2n)) { free(b); return NULL; }
    b->pay = (double *)calloc(b->L.total, sizeof(double));
    b->pairs_i = (int32_t *)calloc(2 * (size_t)np + 1, sizeof(int32_t));
    b->pair_sorted = (int32_t *)calloc((size_t)np + 1, sizeof(int32_t));
    if (!b->pay || !b->pairs_i || !b->pair_sorted) { hyq_cal_destroy(b); return NULL; }
    b->hw.nqubits = nq; b->hw.npairs = np; b->hw.native_mask = native_mask;
    return b;
}

void hyq_cal_destroy(hyq_cal_bundle *b) {
    if (!b) return;
    free(b->pay); free(b->pairs_i); free(b->pair_sorted);
    free(b);
}

/* bottom-up merge sort of edge indices keyed by (q0, q1): deterministic, reentrant, O(n log n) */
static int key_less(const int32_t *pr, int32_t i, int32_t j) {
    return pr[2 * i] != pr[2 * j] ? pr[2 * i] < pr[2 * j] : pr[2 * i + 1] < pr[2 * j + 1];
}
int cal_index_pairs(hyq_cal_bundle *b) {
    const int32_t np = b->hw.npairs, *pr = b->pairs_i;
    int32_t *src = b->pair_sorted, *tmp, *dst, w, i;
    for (i = 0; i < np; ++i) src[i] = i;
    if (np < 2) return 1;
    tmp = (int32_t *)malloc((size_t)np * sizeof(int32_t));
    if (!tmp) return 0;
    dst = tmp;
    for (w = 1; w < np; w *= 2) {
        int32_t lo;
        for (lo = 0; lo < np; lo += 2 * w) {
            int32_t mid = lo + w < np ? lo + w : np, hi = lo + 2 * w < np ? lo + 2 * w : np, x = lo, y = mid, k = lo;
            while (x < mid && y < hi) dst[k++] = key_less(pr, src[y], src[x]) ? src[y++] : src[x++];
            while (x < mid) dst[k++] = src[x++];
            while (y < hi) dst[k++] = src[y++];
        }
        { int32_t *t = src; src = dst; dst = t; }
    }
    if (src != b->pair_sorted) memcpy(b->pair_sorted, src, (size_t)np * sizeof(int32_t));
    free(tmp);
    return 1;
}

/* ------------------------------------------------------------------ table synthesis */
static int fold_index(const hyq_cal_bundle *b, int32_t fold) {
    int i;
    for (i = 0; i < b->opts.nfolds; ++i) if (b->opts.folds[i] == fold) return i;
    return -1;
}
/* Circuit g, g^dag, g, ... (f gates) fuses left-multiplied to (G Gd)^k G with k = (f-1)/2.
   O(log f): square-and-multiply on M = G Gd (d <= 16), then right-multiply G. */
static void fold_product(const double *G, const double *Gd, int d, int32_t f, double *out) {
    double M[256], P[256];
    uint32_t k = (uint32_t)(f - 1) / 2u;
    int i;
    for (i = 0; i < d * d; ++i) P[i] = (i % (d + 1) == 0) ? 1.0 : 0.0;
    rm_mul(G, Gd, M, d);
    while (k) {
        if (k & 1u) rm_mul(P, M, P, d);
        k >>= 1;
        if (k) rm_mul(M, M, M, d);
    }
    rm_mul(P, G, out, d);
}

static void build_gate_tables(hyq_cal_bundle *b) {
    const int32_t nq = b->hw.nqubits, np = b->hw.npairs, nf = b->opts.nfolds;
    double *p = b->pay, V[16];
    int32_t gi, q, e, fi, tw;
    {
        cx Vu[4];
        const double t = b->opts.overrot_angle_rad;
        if (b->opts.overrot_axis == HYQ_OVERROT_XY) {
            const double c = cos(t / 2), s = sin(t / 2);
            Vu[0] = cmk(c, 0); Vu[1] = cmk(0, -s); Vu[2] = cmk(0, -s); Vu[3] = cmk(c, 0);
        } else {
            Vu[0] = cmk(cos(-t / 2), sin(-t / 2)); Vu[1] = cmk(0, 0); Vu[2] = cmk(0, 0); Vu[3] = cmk(cos(t / 2), sin(t / 2));
        }
        ptm_of_unitary(Vu, 1, V);
    }
    for (q = 0; q < nq; ++q) cal_superop_of_ptm(p + b->L.n1 + 16 * (size_t)q, 1, p + b->L.n1s + 32 * (size_t)q);
    for (e = 0; e < np; ++e) {
        const double *N = p + b->L.n2u + 256 * (size_t)e;
        double *Nt = p + b->L.n2t + 256 * (size_t)e;
        int i;
        for (i = 0; i < 256; ++i) Nt[i] = 0.0;
        for (i = 0; i < 16; ++i) Nt[i * 17] = N[i * 17];
        cal_superop_of_ptm(N, 2, p + b->L.n2us + 512 * (size_t)e);
        cal_superop_of_ptm(Nt, 2, p + b->L.n2ts + 512 * (size_t)e);
    }
    for (gi = 0; gi < b->g1n; ++gi) {
        cx U[4], Ud[4];
        double Ru[16], Rd[16];
        gate_u(b->g1[gi], 0, U); gate_u(b->g1[gi], 1, Ud);
        ptm_of_unitary(U, 1, Ru); ptm_of_unitary(Ud, 1, Rd);
        if (b->opts.overrot_axis != HYQ_OVERROT_NONE) { rm_mul(V, Ru, Ru, 4); rm_mul(V, Rd, Rd, 4); }
        for (q = 0; q < nq; ++q) {
            double G[16], Gd[16];
            const double *N = p + b->L.n1 + 16 * (size_t)q;
            rm_mul(N, Ru, G, 4); rm_mul(N, Rd, Gd, 4);
            for (fi = 0; fi < nf; ++fi) {
                const size_t idx = ((size_t)gi * nf + fi) * nq + q;
                double *out = p + b->L.g1p + 16 * idx;
                fold_product(G, Gd, 4, b->opts.folds[fi], out);
                cal_superop_of_ptm(out, 1, p + b->L.g1s + 32 * idx);
            }
        }
    }
    for (gi = 0; gi < b->g2n; ++gi) {
        cx U[16], Ud[16];
        double Ru[256], Rd[256];
        gate_u(b->g2[gi], 0, U); gate_u(b->g2[gi], 1, Ud);
        ptm_of_unitary(U, 2, Ru); ptm_of_unitary(Ud, 2, Rd);
        for (e = 0; e < np; ++e) for (tw = 0; tw < 2; ++tw) {
            double G[256], Gd[256];
            const double *N = p + (tw ? b->L.n2t : b->L.n2u) + 256 * (size_t)e;
            rm_mul(N, Ru, G, 16); rm_mul(N, Rd, Gd, 16);
            for (fi = 0; fi < nf; ++fi) {
                const size_t idx = (((size_t)gi * 2 + tw) * nf + fi) * np + e;
                double *out = p + b->L.g2p + 256 * idx;
                fold_product(G, Gd, 16, b->opts.folds[fi], out);
                cal_superop_of_ptm(out, 2, p + b->L.g2s + 512 * idx);
            }
        }
    }
}

/* append "; msg" to the calibration report */
static void rep(char *acc, size_t cap, size_t *len, const char *msg) {
    int n;
    if (*len >= cap) return;
    n = snprintf(acc + *len, cap - *len, "%s%s", *len ? "; " : "", msg);
    if (n > 0) *len = (size_t)n + *len < cap ? *len + (size_t)n : cap;
}
static int fin_pos(double x) { return isfinite(x) && x > 0; }
static int in01(double x) { return x >= 0.0 && x <= 1.0; }
/* eps1 / eps2: [0, 1), the invariant hyq_compiler_new (bad_err) and load_cache also enforce */
static int in01h(double x) { return x >= 0.0 && x < 1.0; }

/* physics: fills n1 / n2u from the copied tables; returns the number of reported problems */
static int synthesize(hyq_cal_bundle *b, const hyq_hardware *hw, char *acc, size_t cap, size_t *len) {
    const hyq_cal_options *o = &b->opts;
    const int32_t nq = b->hw.nqubits, np = b->hw.npairs;
    double *p = b->pay;
    double *T1 = p + b->L.T1, *T2 = p + b->L.T2, *T2s = p + b->L.T2s;
    double *pe = (double *)calloc((size_t)nq, sizeof(double));
    char m[192];
    int nbad = 0;
    int32_t q, e;
    if (!pe) { rep(acc, cap, len, "out of memory"); return 1; }
    for (q = 0; q < nq; ++q) {
        int clipped = 0;
        const double t1 = p[b->L.t1 + q];
        double eps, cd_, target, d1, lam, kap1 = 1.0, u, d, cc;
        if (T2[q] > 2 * T1[q] || T2s[q] > 2 * T1[q]) {
            if (o->cp_policy == HYQ_CP_CLIP_AER) {
                if (T2[q] > 2 * T1[q]) T2[q] = 2 * T1[q];
                if (T2s[q] > 2 * T1[q]) T2s[q] = 2 * T1[q];
                clipped = 1;
            } else {
                snprintf(m, sizeof(m), "Q%d T2=%g or T2star=%g exceeds 2*T1=%g", (int)q, T2[q], T2s[q], 2 * T1[q]);
                rep(acc, cap, len, m); ++nbad; continue;
            }
        }
        if (hw->temperature_k > 0 && b->has_freq) {
            const double x = HF_OVER_KB * p[b->L.freq + q] / hw->temperature_k;
            pe[q] = x > 700 ? 0.0 : 1.0 / (1.0 + exp(x));
        }
        if (o->noise_order == HYQ_NOISE_DIRECT_PTM) {
            double *N = p + b->L.n1 + 16 * (size_t)q;
            memcpy(N, hw->gst_ptm1 + 16 * (size_t)q, 16 * sizeof(double));
            if (!ptm_ok(N, 1)) { snprintf(m, sizeof(m), "Q%d gst_ptm1 is not CPTP", (int)q); rep(acc, cap, len, m); ++nbad; continue; }
            b->cp_clipped += clipped;
            continue;
        }
        eps = p[b->L.eps1 + q];
        if (!(eps >= 0 && eps < 0.5)) { snprintf(m, sizeof(m), "Q%d eps1=%g out of [0, 0.5)", (int)q, eps); rep(acc, cap, len, m); ++nbad; continue; }
        cd_ = cos(o->overrot_angle_rad);
#define CAL_DENOM(kap) (o->overrot_axis == HYQ_OVERROT_XY ? exp(-(kap) * t1 / T2[q]) + (exp(-(kap) * t1 / T1[q]) + exp(-(kap) * t1 / T2[q])) * cd_ \
                        : o->overrot_axis == HYQ_OVERROT_Z ? exp(-(kap) * t1 / T1[q]) + 2 * exp(-(kap) * t1 / T2[q]) * cd_ \
                        : exp(-(kap) * t1 / T1[q]) + 2 * exp(-(kap) * t1 / T2[q]))
        target = 3 * (1 - 2 * eps); d1 = CAL_DENOM(1.0);
        if (d1 >= target) lam = target / d1;
        else if (o->cp_policy == HYQ_CP_STRICT) {
            snprintf(m, sizeof(m), "Q%d eps1=%.3e below relaxation floor %.3e (CP_STRICT)", (int)q, eps, (3 - d1) / 6);
            rep(acc, cap, len, m); ++nbad; continue;
        } else if (o->cp_policy == HYQ_CP_CLIP_AER) { lam = 1.0; clipped = 1; }
        else {
            const int G = 4096;
            int i, gi = -1, it;
            double lo, hi;
            for (i = G; i >= 0; --i) if (CAL_DENOM((double)i / G) >= target) { gi = i; break; }
            if (gi < 0) { snprintf(m, sizeof(m), "Q%d eps1=%.3e unreachable by time rescaling", (int)q, eps); rep(acc, cap, len, m); ++nbad; continue; }
            lo = (double)gi / G; hi = gi == G ? lo : (double)(gi + 1) / G;
            for (it = 0; it < 200 && hi > lo; ++it) { const double mid = 0.5 * (lo + hi); if (CAL_DENOM(mid) >= target) lo = mid; else hi = mid; }
            kap1 = lo; lam = target / CAL_DENOM(lo);
            if (!(lam > 0.0) || lam > 1.0) lam = lam > 1.0 ? 1.0 : (lam > 0.0 ? lam : 0.0);
            clipped = 1;
        }
#undef CAL_DENOM
        composed_udc(kap1 * t1, T1[q], T2[q], pe[q], 1 - lam, o->noise_order, &u, &d, &cc);
        ptm_udc(u, d, cc, p + b->L.n1 + 16 * (size_t)q);
        b->cp_clipped += clipped;
    }
    if (nbad) { free(pe); return nbad; }
    for (e = 0; e < np; ++e) {
        const int32_t q0 = b->pairs_i[2 * e], q1 = b->pairs_i[2 * e + 1];
        const double t2 = p[b->L.t2 + e];
        double *N = p + b->L.n2u + 256 * (size_t)e;
        double eps, T, lam, kap2 = 1.0, u0, d0, c0, u1, d1, c1, R0[16], R1[16];
        const int local = o->two_q_noise_model == HYQ_2Q_LOCAL_DEPOL;
        if (o->noise_order == HYQ_NOISE_DIRECT_PTM) {
            memcpy(N, hw->gst_ptm2 + 256 * (size_t)e, 256 * sizeof(double));
            if (!ptm_ok(N, 2)) { snprintf(m, sizeof(m), "pair (%d,%d) gst_ptm2 is not CPTP", (int)q0, (int)q1); rep(acc, cap, len, m); ++nbad; }
            continue;
        }
        eps = p[b->L.eps2 + e];
        if (!(eps >= 0 && eps < 0.75)) { snprintf(m, sizeof(m), "pair (%d,%d) eps2=%g out of [0, 0.75)", (int)q0, (int)q1, eps); rep(acc, cap, len, m); ++nbad; continue; }
        T = 15.0 - 20.0 * eps;
#define CAL_SJ(kap, qq) (exp(-(kap) * t2 / T1[qq]) + 2 * exp(-(kap) * t2 / T2[qq]))
#define CAL_D(kap) ((1 + CAL_SJ(kap, q0)) * (1 + CAL_SJ(kap, q1)) - 1)
        {
            /* lam_at: only evaluated with D(kap) >= T > 0 (Trap #25: s0 + s1 > 0 there; Citardauq root, no 0/0) */
#define CAL_LAM(kap, out) do { const double s0_ = CAL_SJ(kap, q0), s1_ = CAL_SJ(kap, q1); \
            (out) = !local ? T / ((1 + s0_) * (1 + s1_) - 1) \
                           : 2.0 * T / ((s0_ + s1_) + sqrt((s0_ + s1_) * (s0_ + s1_) + 4.0 * s0_ * s1_ * T)); } while (0)
            if (CAL_D(1.0) >= T) { CAL_LAM(1.0, lam); if (lam > 1.0) lam = 1.0; }
            else if (o->cp_policy == HYQ_CP_STRICT) {
                snprintf(m, sizeof(m), "pair (%d,%d) eps2=%.3e below relaxation floor (CP_STRICT)", (int)q0, (int)q1, eps);
                rep(acc, cap, len, m); ++nbad; continue;
            } else if (o->cp_policy == HYQ_CP_CLIP_AER) { lam = 1.0; b->cp_clipped++; }
            else {
                double lo = 0, hi = 1;
                int it;
                if (!(CAL_D(0.0) >= T)) { snprintf(m, sizeof(m), "pair (%d,%d) eps2 unreachable by time rescaling", (int)q0, (int)q1); rep(acc, cap, len, m); ++nbad; continue; }
                for (it = 0; it < 200 && hi > lo; ++it) { const double mid = 0.5 * (lo + hi); if (CAL_D(mid) >= T) lo = mid; else hi = mid; }
                kap2 = lo; CAL_LAM(lo, lam); if (lam > 1.0) lam = 1.0;
                b->cp_clipped++;
            }
#undef CAL_LAM
        }
#undef CAL_D
#undef CAL_SJ
        if (local) {
            composed_udc(kap2 * t2, T1[q0], T2[q0], pe[q0], 1 - lam, o->noise_order, &u0, &d0, &c0);
            composed_udc(kap2 * t2, T1[q1], T2[q1], pe[q1], 1 - lam, o->noise_order, &u1, &d1, &c1);
            ptm_udc(u0, d0, c0, R0); ptm_udc(u1, d1, c1, R1);
            rm_kron4(R0, R1, N);
        } else {
            double R[256], D[256];
            int i;
            composed_udc(kap2 * t2, T1[q0], T2[q0], pe[q0], 0.0, o->noise_order, &u0, &d0, &c0);
            composed_udc(kap2 * t2, T1[q1], T2[q1], pe[q1], 0.0, o->noise_order, &u1, &d1, &c1);
            ptm_udc(u0, d0, c0, R0); ptm_udc(u1, d1, c1, R1);
            rm_kron4(R0, R1, R);
            for (i = 0; i < 256; ++i) D[i] = 0.0;
            D[0] = 1.0;
            for (i = 1; i < 16; ++i) D[i * 17] = lam;
            if (o->noise_order == HYQ_NOISE_THERMAL_FIRST) rm_mul(D, R, N, 16); else rm_mul(R, D, N, 16);
        }
    }
    free(pe);
    return nbad;
}

hyq_cal_bundle *hyq_cal_from_hardware(const hyq_hardware *hw, const hyq_cal_options *opts, char *err, size_t cap) {
    hyq_cal_options o;
    hyq_cal_bundle *b;
    int32_t nq, np, q, e;
    int direct;
    char acc[1024];
    size_t len = 0;
    if (err && cap) err[0] = '\0';
    if (!opts) hyq_cal_options_init(&o); else o = *opts;
    if (!cal_check_options(&o, err, cap)) return NULL;
    if (!hw) { cal_err(err, cap, "HYQ_E_ARG: hardware is NULL"); return NULL; }
    nq = hw->nqubits; np = hw->npairs; direct = o.noise_order == HYQ_NOISE_DIRECT_PTM;
    if (nq < 1 || nq > CAL_MAX_QUBITS) { cal_err(err, cap, "HYQ_E_ARG: nqubits %d outside [1, %d]", (int)nq, CAL_MAX_QUBITS); return NULL; }
    if (np < 0 || np > CAL_MAX_PAIRS) { cal_err(err, cap, "HYQ_E_ARG: npairs %d outside [0, %d]", (int)np, CAL_MAX_PAIRS); return NULL; }
    if ((int64_t)np > (int64_t)nq * (nq - 1)) { cal_err(err, cap, "HYQ_E_ARG: npairs %d exceeds nqubits*(nqubits-1)", (int)np); return NULL; }
    if (hw->native_mask == 0u || (hw->native_mask >> HYQ_PAULI_ROT) != 0u) { cal_err(err, cap, "HYQ_E_ARG: native_mask 0x%x empty or sets bit >= 17", (unsigned)hw->native_mask); return NULL; }
    if (!hw->T1 || !hw->T2 || !hw->t1 || !hw->ro_u || !hw->ro_d || (!direct && !hw->eps1)) { cal_err(err, cap, "HYQ_E_ARG: a required per-qubit array (T1, T2, t1, ro_u, ro_d, eps1) is NULL"); return NULL; }
    if (np > 0 && (!hw->pairs || !hw->t2 || (!direct && !hw->eps2))) { cal_err(err, cap, "HYQ_E_ARG: a required per-pair array (pairs, t2, eps2) is NULL"); return NULL; }
    if (direct && (!hw->gst_ptm1 || (np > 0 && !hw->gst_ptm2))) { cal_err(err, cap, "HYQ_E_ARG: HYQ_NOISE_DIRECT_PTM needs gst_ptm1 and gst_ptm2"); return NULL; }
    if (!isfinite(hw->temperature_k) || hw->temperature_k < 0) { cal_err(err, cap, "HYQ_E_ARG: temperature_k=%g must be finite and >= 0", hw->temperature_k); return NULL; }
    if (hw->virtual_rz != 0 && hw->virtual_rz != 1) { cal_err(err, cap, "HYQ_E_ARG: virtual_rz must be 0 or 1"); return NULL; }
    if (memchr(hw->device_name, '\0', sizeof(hw->device_name)) == NULL || memchr(hw->calibration_timestamp, '\0', sizeof(hw->calibration_timestamp)) == NULL) {
        cal_err(err, cap, "HYQ_E_ARG: device_name / calibration_timestamp not NUL-terminated"); return NULL;
    }
    for (e = 0; e < np; ++e) {
        const int32_t a = hw->pairs[2 * e], c = hw->pairs[2 * e + 1];
        if (a < 0 || c < 0 || a >= nq || c >= nq) { cal_err(err, cap, "HYQ_E_ARG: pair %d = (%d,%d) outside [0, %d)", (int)e, (int)a, (int)c, (int)nq); return NULL; }
        if (a == c) { cal_err(err, cap, "HYQ_E_ARG: pair %d is a self-edge (%d,%d)", (int)e, (int)a, (int)c); return NULL; }
    }
    /* per-entity ranges (reported together, as calibration problems) */
    for (q = 0; q < nq; ++q) {
        char m[160];
        const double t2s = hw->T2star ? hw->T2star[q] : hw->T2[q];
        if (!fin_pos(hw->T1[q]) || !fin_pos(hw->T2[q]) || !fin_pos(t2s)) { snprintf(m, sizeof(m), "Q%d T1/T2/T2star must be finite and > 0", (int)q); rep(acc, sizeof(acc), &len, m); continue; }
        if (!isfinite(hw->t1[q]) || hw->t1[q] < 0) { snprintf(m, sizeof(m), "Q%d gate duration t1 invalid", (int)q); rep(acc, sizeof(acc), &len, m); continue; }
        if (!(in01(hw->ro_u[q]) && in01(hw->ro_d[q]) && hw->ro_u[q] + hw->ro_d[q] < 1)) { snprintf(m, sizeof(m), "Q%d readout (ro_u=%g, ro_d=%g) invalid", (int)q, hw->ro_u[q], hw->ro_d[q]); rep(acc, sizeof(acc), &len, m); continue; }
        if (hw->eps1 && !in01h(hw->eps1[q])) { snprintf(m, sizeof(m), "Q%d eps1=%g out of [0, 1)", (int)q, hw->eps1[q]); rep(acc, sizeof(acc), &len, m); continue; }
        if (hw->freq_ghz && !fin_pos(hw->freq_ghz[q])) { snprintf(m, sizeof(m), "Q%d freq_ghz invalid", (int)q); rep(acc, sizeof(acc), &len, m); continue; }
    }
    for (e = 0; e < np; ++e) {
        char m[160];
        if (!isfinite(hw->t2[e]) || hw->t2[e] < 0) { snprintf(m, sizeof(m), "pair (%d,%d) gate duration t2 invalid", (int)hw->pairs[2 * e], (int)hw->pairs[2 * e + 1]); rep(acc, sizeof(acc), &len, m); continue; }
        if (hw->eps2 && !in01h(hw->eps2[e])) { snprintf(m, sizeof(m), "pair (%d,%d) eps2=%g out of [0, 1)", (int)hw->pairs[2 * e], (int)hw->pairs[2 * e + 1], hw->eps2[e]); rep(acc, sizeof(acc), &len, m); continue; }
    }
    if (len) { cal_err(err, cap, "HYQ_E_CALIBRATION: %s", acc); return NULL; }
    b = cal_alloc(nq, np, &o, hw->native_mask);
    if (!b) { cal_err(err, cap, "HYQ_E_MEMORY: cannot allocate the calibration bundle (%d qubits, %d pairs)", (int)nq, (int)np); return NULL; }
    memcpy(b->hw.device_name, hw->device_name, sizeof(b->hw.device_name));
    memcpy(b->hw.calibration_timestamp, hw->calibration_timestamp, sizeof(b->hw.calibration_timestamp));
    b->hw.virtual_rz = hw->virtual_rz; b->hw.temperature_k = hw->temperature_k;
    b->has_freq = hw->freq_ghz != NULL; b->has_eps1 = hw->eps1 != NULL; b->has_eps2 = np > 0 ? hw->eps2 != NULL : 1;
    b->has_t2star_in = hw->T2star != NULL;
    for (q = 0; q < nq; ++q) {
        double *p = b->pay;
        p[b->L.freq + q] = hw->freq_ghz ? hw->freq_ghz[q] : 0.0;
        p[b->L.T1 + q] = hw->T1[q]; p[b->L.T2 + q] = hw->T2[q]; p[b->L.T2s + q] = hw->T2star ? hw->T2star[q] : hw->T2[q];
        p[b->L.eps1 + q] = hw->eps1 ? hw->eps1[q] : 0.0;
        p[b->L.t1 + q] = hw->t1[q]; p[b->L.ro_u + q] = hw->ro_u[q]; p[b->L.ro_d + q] = hw->ro_d[q];
    }
    for (e = 0; e < np; ++e) {
        double *p = b->pay;
        b->pairs_i[2 * e] = hw->pairs[2 * e]; b->pairs_i[2 * e + 1] = hw->pairs[2 * e + 1];
        p[b->L.pairs + 2 * (size_t)e] = hw->pairs[2 * e]; p[b->L.pairs + 2 * (size_t)e + 1] = hw->pairs[2 * e + 1];
        p[b->L.eps2 + e] = hw->eps2 ? hw->eps2[e] : 0.0;
        p[b->L.t2 + e] = hw->t2[e];
    }
    if (!cal_index_pairs(b)) { hyq_cal_destroy(b); cal_err(err, cap, "HYQ_E_MEMORY: pair index"); return NULL; }
    for (e = 1; e < np; ++e) {
        const int32_t i = b->pair_sorted[e - 1], j = b->pair_sorted[e];
        if (b->pairs_i[2 * i] == b->pairs_i[2 * j] && b->pairs_i[2 * i + 1] == b->pairs_i[2 * j + 1]) {
            cal_err(err, cap, "HYQ_E_ARG: duplicate directed pair (%d,%d)", (int)b->pairs_i[2 * i], (int)b->pairs_i[2 * i + 1]);
            hyq_cal_destroy(b); return NULL;
        }
    }
    cal_wire(b);
    if (synthesize(b, hw, acc, sizeof(acc), &len)) {
        cal_err(err, cap, "HYQ_E_CALIBRATION: %s", acc);
        hyq_cal_destroy(b); return NULL;
    }
    build_gate_tables(b);
    cal_fill_meta(b->pay + b->L.meta, b);
    return b;
}

/* ------------------------------------------------------------------ accessors */
const hyq_hardware *hyq_cal_hardware(const hyq_cal_bundle *b) { return b ? &b->hw : NULL; }
int32_t hyq_cal_nfolds(const hyq_cal_bundle *b) { return b ? b->opts.nfolds : 0; }
int32_t hyq_cal_fold_at(const hyq_cal_bundle *b, int32_t i) { return b && i >= 0 && i < b->opts.nfolds ? b->opts.folds[i] : 0; }
int32_t hyq_cal_cp_clipped_count(const hyq_cal_bundle *b) { return b ? b->cp_clipped : 0; }

int32_t hyq_cal_find_pair(const hyq_cal_bundle *b, int32_t q0, int32_t q1) {
    int32_t lo = 0, hi;
    if (!b) return -1;
    hi = b->hw.npairs;
    while (lo < hi) {
        const int32_t mid = lo + (hi - lo) / 2, e = b->pair_sorted[mid];
        const int32_t a = b->pairs_i[2 * e], c = b->pairs_i[2 * e + 1];
        if (a < q0 || (a == q0 && c < q1)) lo = mid + 1; else hi = mid;
    }
    if (lo < b->hw.npairs) {
        const int32_t e = b->pair_sorted[lo];
        if (b->pairs_i[2 * e] == q0 && b->pairs_i[2 * e + 1] == q1) return e;
    }
    return -1;
}

const double *hyq_cal_noise1_ptm(const hyq_cal_bundle *b, int32_t q) {
    return b && q >= 0 && q < b->hw.nqubits ? b->pay + b->L.n1 + 16 * (size_t)q : NULL;
}
const double *hyq_cal_noise1_superop(const hyq_cal_bundle *b, int32_t q) {
    return b && q >= 0 && q < b->hw.nqubits ? b->pay + b->L.n1s + 32 * (size_t)q : NULL;
}
const double *hyq_cal_noise2_ptm(const hyq_cal_bundle *b, int32_t e, int32_t tw) {
    if (!b || e < 0 || e >= b->hw.npairs || (tw != 0 && tw != 1)) return NULL;
    return b->pay + (tw ? b->L.n2t : b->L.n2u) + 256 * (size_t)e;
}
const double *hyq_cal_noise2_superop(const hyq_cal_bundle *b, int32_t e, int32_t tw) {
    if (!b || e < 0 || e >= b->hw.npairs || (tw != 0 && tw != 1)) return NULL;
    return b->pay + (tw ? b->L.n2ts : b->L.n2us) + 512 * (size_t)e;
}
static int g_index(const int32_t *g, int32_t n, int32_t gate) {
    int32_t i;
    for (i = 0; i < n; ++i) if (g[i] == gate) return i;
    return -1;
}
static const double *gate1(const hyq_cal_bundle *b, int32_t gate, int32_t q, int32_t fold, int super) {
    int gi, fi;
    if (!b || q < 0 || q >= b->hw.nqubits) return NULL;
    gi = g_index(b->g1, b->g1n, gate); fi = fold_index(b, fold);
    if (gi < 0 || fi < 0) return NULL;
    {
        const size_t idx = ((size_t)gi * b->opts.nfolds + fi) * b->hw.nqubits + q;
        return super ? b->pay + b->L.g1s + 32 * idx : b->pay + b->L.g1p + 16 * idx;
    }
}
static const double *gate2(const hyq_cal_bundle *b, int32_t gate, int32_t e, int32_t tw, int32_t fold, int super) {
    int gi, fi;
    if (!b || e < 0 || e >= b->hw.npairs || (tw != 0 && tw != 1)) return NULL;
    gi = g_index(b->g2, b->g2n, gate); fi = fold_index(b, fold);
    if (gi < 0 || fi < 0) return NULL;
    {
        const size_t idx = (((size_t)gi * 2 + tw) * b->opts.nfolds + fi) * b->hw.npairs + e;
        return super ? b->pay + b->L.g2s + 512 * idx : b->pay + b->L.g2p + 256 * idx;
    }
}
const double *hyq_cal_gate1_ptm(const hyq_cal_bundle *b, int32_t g, int32_t q, int32_t f) { return gate1(b, g, q, f, 0); }
const double *hyq_cal_gate1_superop(const hyq_cal_bundle *b, int32_t g, int32_t q, int32_t f) { return gate1(b, g, q, f, 1); }
const double *hyq_cal_gate2_ptm(const hyq_cal_bundle *b, int32_t g, int32_t e, int32_t tw, int32_t f) { return gate2(b, g, e, tw, f, 0); }
const double *hyq_cal_gate2_superop(const hyq_cal_bundle *b, int32_t g, int32_t e, int32_t tw, int32_t f) { return gate2(b, g, e, tw, f, 1); }
