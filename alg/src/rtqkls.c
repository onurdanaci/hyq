/* alg/src/rtqkls.c - hyq_rtqkls: Real-Time Quantum Krylov Linear Solver.

   Basis |psi_k> = U_1^k |b>, k < K: U_1 = e^{-i dt c_0} V_{s-1} ... V_1 V_0 with s = trotter_steps slices of
   tau = dt / s, V_even = prod_t exp(-i tau c_t P_t) over the merged terms in ascending (x, z) order and V_odd the
   same product in reverse order (palindromic pairs: a symmetric second-order step; every U_1 is the same unitary).
   Every overlap <psi_j| O |psi_k> (O = I, A, A^2; j <= k) comes from one Hadamard-test body on n + 1 qubits
   (ancilla = qubit n):  b_prep;  U_1^j (uncontrolled);  H(anc);  Ctrl_1(U_1^(k-j)),
   with Ctrl(exp(-i tau c P)) = PAULI_ROT(P, +tau c) PAULI_ROT(P Z_anc, -tau c)  (|1><1| = (I - Z) / 2) and the
   identity part c_0 as a relative phase RZ(-(k-j) dt c_0) on the ancilla.
       Re <psi_j|O|psi_k> = <X_anc (x) O>,   Im <psi_j|O|psi_k> = <Y_anc (x) O>.
   shots_per_circuit == 0: one HYQ_AVERAGES item per pair, six direct observables (HYQ_FLAG_EXACT).
   shots_per_circuit > 0: the distinct non-identity system Paulis of A and A^2 are split into qubit-wise-commuting
   cliques; each pair emits 2 C adjacent items (Re, Im per clique) sharing the body, with parameter-free basis
   tails (H for X, SDG then H for Y, on the ancilla and system) and diagonal observables (real Z-basis shots).
   Solve: minimize || A sum_k c_k psi_k - b ||^2 over the S-whitened Krylov space (normal equations with
   M = <psi|A^2|psi>, h0_j = <psi_j|A|b>), report.error = sqrt(max(0, c^H M c - 2 Re c^H h0 + 1)).
   Pure C99, no mutable global state. */
#include "hyq/alg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RQ_JACOBI_SWEEPS 100

enum { RQ_SAMPLE, RQ_DONE, RQ_FAILED };

typedef struct { uint64_t x, z; double ca, cm; } rq_term; /* system Pauli with its A and A^2 coefficients */

typedef struct {
    hyq_alg base; /* first: base.self == this */
    hyq_rtqkls_options o;
    int32_t n;                      /* system qubits; ancilla = n */
    size_t K, npair, C, nU, nobs_item;
    double c0, c0n, m0, as;         /* c0: raw identity part of A (angles); c0n, m0: identity parts of A/as, (A/as)^2; as = max|c| */
    rq_term *U;                     /* [nU] distinct non-identity system Paulis */
    int32_t *pj, *pk;               /* [npair] */
    hyq_op *ops; hyq_circuit *circ; /* [npair] bodies */
    hyq_op *tops; hyq_circuit *tails; /* [2 C] (shots mode) */
    hyq_pauli *oterms; hyq_observable *obs;
    hyq_item *items; hyq_request req; double dummy_theta;
    int awaiting; uint64_t req_counter;
    double *Sr, *Si, *Hr, *Hi, *Mr, *Mi; /* K x K */
    double *vals; double resid;
    int phase, status; uint32_t flags;
    hyq_report rep_buf;
    char err[256];
} rtqkls_t;

static uint64_t rq_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static int rq_popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }
static int rq_is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int rq_nang(int32_t g) { return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0; }

static int rq_fail(rtqkls_t *s, int code, const char *msg) {
    s->status = code; s->phase = RQ_FAILED;
    snprintf(s->err, sizeof(s->err), "%s", msg);
    return code;
}

/* ------------------------------------------------------------------ Pauli algebra */
typedef struct { uint64_t x, z; double c; } rq_pc;
static int rq_cmp_pc(const void *a, const void *b) {
    const rq_pc *p = (const rq_pc *)a, *q = (const rq_pc *)b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return 0;
}
/* sort and merge equal (x, z); drops exact zeros; returns the new count */
static size_t rq_merge(rq_pc *t, size_t n) {
    size_t i, k = 0;
    if (n == 0) return 0;
    qsort(t, n, sizeof(rq_pc), rq_cmp_pc);
    for (i = 0; i < n; ++i) {
        if (k > 0 && t[k - 1].x == t[i].x && t[k - 1].z == t[i].z) t[k - 1].c += t[i].c;
        else t[k++] = t[i];
    }
    for (i = 0, n = k, k = 0; i < n; ++i) if (t[i].c != 0.0) t[k++] = t[i];
    return k;
}
/* P(x1,z1) P(x2,z2) for P(x,z) = i^popc(x&z) X^x Z^z: real sign when they commute, 0 when they anti-commute */
static int rq_prod_sign(uint64_t x1, uint64_t z1, uint64_t x2, uint64_t z2) {
    const int anti = (rq_popc(x1 & z2) + rq_popc(z1 & x2)) & 1;
    int e;
    if (anti) return 0;
    /* X^x1 Z^z1 X^x2 Z^z2 = (-1)^popc(z1&x2) X^(x1^x2) Z^(z1^z2);  phase i^(n1 + n2 - n3) (-1)^popc(z1&x2) */
    e = rq_popc(x1 & z1) + rq_popc(x2 & z2) - rq_popc((x1 ^ x2) & (z1 ^ z2)) + 2 * (rq_popc(z1 & x2) & 1);
    e = ((e % 4) + 4) % 4; /* even for commuting pairs */
    return e == 0 ? 1 : -1;
}

/* ------------------------------------------------------------------ complex Hermitian Jacobi */
/* eigen-decomposition of the n x n Hermitian (Ar + i Ai) (destroyed): eigenvalues in w, eigenvectors in columns
   of (Vr + i Vi). Convergence test on squares of entries / max |entry| (no overflow / underflow). */
static void rq_heig(double *Ar, double *Ai, size_t n, double *w, double *Vr, double *Vi) {
    size_t i, j, k, p, q; int sw;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) { Vr[i * n + j] = i == j ? 1.0 : 0.0; Vi[i * n + j] = 0.0; }
    for (sw = 0; sw < RQ_JACOBI_SWEEPS; ++sw) {
        double off = 0.0, tot = 0.0, mx = 0.0;
        for (i = 0; i < n * n; ++i) mx = fmax(mx, fmax(fabs(Ar[i]), fabs(Ai[i])));
        if (!(mx > 0.0)) break;
        for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) {
            const double a = Ar[i * n + j] / mx, b = Ai[i * n + j] / mx, t = a * a + b * b;
            tot += t; if (i != j) off += t;
        }
        if (!(off > 1e-30 * tot)) break;
        for (p = 0; p < n; ++p) for (q = p + 1; q < n; ++q) {
            const double ar = Ar[p * n + q], ai = Ai[p * n + q], r = hypot(ar, ai);
            double er, ei, th, t, cs, sn;
            if (r == 0.0) continue;
            er = ar / r; ei = ai / r; /* a_pq = r e^{i phi} */
            /* phase step: column q *= e^{-i phi}, row q *= e^{+i phi}  => a_pq real = r */
            for (k = 0; k < n; ++k) {
                const double xr = Ar[k * n + q], xi = Ai[k * n + q];
                Ar[k * n + q] = xr * er + xi * ei; Ai[k * n + q] = xi * er - xr * ei;
            }
            for (k = 0; k < n; ++k) {
                const double xr = Ar[q * n + k], xi = Ai[q * n + k];
                Ar[q * n + k] = xr * er - xi * ei; Ai[q * n + k] = xi * er + xr * ei;
            }
            for (k = 0; k < n; ++k) {
                const double xr = Vr[k * n + q], xi = Vi[k * n + q];
                Vr[k * n + q] = xr * er + xi * ei; Vi[k * n + q] = xi * er - xr * ei;
            }
            Ai[p * n + q] = 0.0; Ai[q * n + p] = 0.0; Ai[q * n + q] = 0.0; Ar[p * n + q] = Ar[q * n + p] = r;
            /* real Givens rotation zeroing (p, q) */
            th = (Ar[q * n + q] - Ar[p * n + p]) / (2.0 * r);
            t = (th >= 0.0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
            cs = 1.0 / sqrt(t * t + 1.0); sn = t * cs;
            for (k = 0; k < n; ++k) {
                const double a = Ar[k * n + p], b = Ar[k * n + q], c = Ai[k * n + p], d = Ai[k * n + q];
                Ar[k * n + p] = cs * a - sn * b; Ar[k * n + q] = sn * a + cs * b;
                Ai[k * n + p] = cs * c - sn * d; Ai[k * n + q] = sn * c + cs * d;
            }
            for (k = 0; k < n; ++k) {
                const double a = Ar[p * n + k], b = Ar[q * n + k], c = Ai[p * n + k], d = Ai[q * n + k];
                Ar[p * n + k] = cs * a - sn * b; Ar[q * n + k] = sn * a + cs * b;
                Ai[p * n + k] = cs * c - sn * d; Ai[q * n + k] = sn * c + cs * d;
            }
            for (k = 0; k < n; ++k) {
                const double a = Vr[k * n + p], b = Vr[k * n + q], c = Vi[k * n + p], d = Vi[k * n + q];
                Vr[k * n + p] = cs * a - sn * b; Vr[k * n + q] = sn * a + cs * b;
                Vi[k * n + p] = cs * c - sn * d; Vi[k * n + q] = sn * c + cs * d;
            }
        }
    }
    for (i = 0; i < n; ++i) w[i] = Ar[i * n + i];
}

/* ------------------------------------------------------------------ solve */
static int rq_solve(rtqkls_t *s) {
    const size_t K = s->K;
    size_t i, j, a, b, r = 0, r2 = 0;
    double sc = 0.0, smax = -HUGE_VAL, mm = 0.0, lmax = -HUGE_VAL, cut, acc1 = 0.0, acc2 = 0.0;
    double *Ar = (double *)malloc(K * K * sizeof(double)), *Ai = (double *)malloc(K * K * sizeof(double));
    double *Vr = (double *)malloc(K * K * sizeof(double)), *Vi = (double *)malloc(K * K * sizeof(double));
    double *w = (double *)malloc(K * sizeof(double)), *Wr = (double *)malloc(K * K * sizeof(double)), *Wi = (double *)malloc(K * K * sizeof(double));
    double *Br = (double *)malloc(K * K * sizeof(double)), *Bi = (double *)malloc(K * K * sizeof(double));
    double *Qr = (double *)malloc(K * K * sizeof(double)), *Qi = (double *)malloc(K * K * sizeof(double));
    double *lam = (double *)malloc(K * sizeof(double)), *gr = (double *)malloc(K * sizeof(double)), *gi = (double *)malloc(K * sizeof(double));
    double *yr = (double *)calloc(K, sizeof(double)), *yi = (double *)calloc(K, sizeof(double));
    double *xr = (double *)calloc(K, sizeof(double)), *xi = (double *)calloc(K, sizeof(double));
    int rc = HYQ_OK;
    if (!Ar || !Ai || !Vr || !Vi || !w || !Wr || !Wi || !Br || !Bi || !Qr || !Qi || !lam || !gr || !gi || !yr || !yi || !xr || !xi) { rc = HYQ_E_MEMORY; goto out; }
    cut = s->o.svd_reg_cutoff > 1e-12 ? s->o.svd_reg_cutoff : 1e-12;
    /* (1) S / max|S| = U Sigma U^H; keep sigma > cut sigma_max; W = U_keep Sigma^(-1/2) / sqrt(sc) */
    for (i = 0; i < K * K; ++i) sc = fmax(sc, fmax(fabs(s->Sr[i]), fabs(s->Si[i])));
    if (!(sc > 0.0) || !isfinite(sc)) { rc = HYQ_E_NUMERIC; goto out; }
    for (i = 0; i < K * K; ++i) { Ar[i] = s->Sr[i] / sc; Ai[i] = s->Si[i] / sc; }
    rq_heig(Ar, Ai, K, w, Vr, Vi);
    for (i = 0; i < K; ++i) smax = fmax(smax, w[i]);
    if (!(smax > 0.0)) { rc = HYQ_E_NUMERIC; goto out; }
    for (a = 0; a < K; ++a) {
        if (!(w[a] > cut * smax)) continue;
        { const double f = 1.0 / sqrt(w[a] * sc);
          for (i = 0; i < K; ++i) { Wr[i * K + r] = Vr[i * K + a] * f; Wi[i * K + r] = Vi[i * K + a] * f; } }
        ++r;
    }
    if (r == 0) { rc = HYQ_E_NUMERIC; goto out; }
    /* (2) B = W^H (M / mm) W (r x r), g = W^H h0, h0_j = H_{j,0} */
    for (i = 0; i < K * K; ++i) mm = fmax(mm, fmax(fabs(s->Mr[i]), fabs(s->Mi[i])));
    if (!(mm > 0.0) || !isfinite(mm)) { rc = HYQ_E_NUMERIC; goto out; }
    for (a = 0; a < r; ++a) {
        double tr = 0.0, ti = 0.0;
        for (i = 0; i < K; ++i) { /* conj(W_ia) h0_i */
            const double hr = s->Hr[i * K], hi = s->Hi[i * K];
            tr += Wr[i * K + a] * hr + Wi[i * K + a] * hi; ti += Wr[i * K + a] * hi - Wi[i * K + a] * hr;
        }
        gr[a] = tr; gi[a] = ti;
        for (b = 0; b < r; ++b) {
            double br = 0.0, bi = 0.0;
            for (i = 0; i < K; ++i) {
                double ur = 0.0, ui = 0.0; /* (M W)_{i b} / mm */
                for (j = 0; j < K; ++j) {
                    const double mr = s->Mr[i * K + j] / mm, mi = s->Mi[i * K + j] / mm, vr = Wr[j * K + b], vi = Wi[j * K + b];
                    ur += mr * vr - mi * vi; ui += mr * vi + mi * vr;
                }
                br += Wr[i * K + a] * ur + Wi[i * K + a] * ui; bi += Wr[i * K + a] * ui - Wi[i * K + a] * ur;
            }
            Br[a * r + b] = br; Bi[a * r + b] = bi;
        }
    }
    for (a = 0; a < r; ++a) for (b = a + 1; b < r; ++b) { /* Hermitize */
        const double pr = 0.5 * (Br[a * r + b] + Br[b * r + a]), pi = 0.5 * (Bi[a * r + b] - Bi[b * r + a]);
        Br[a * r + b] = pr; Br[b * r + a] = pr; Bi[a * r + b] = pi; Bi[b * r + a] = -pi;
    }
    for (a = 0; a < r; ++a) Bi[a * r + a] = 0.0;
    /* (3) B = Q Lambda Q^H; y = sum_{lambda > svd_reg_cutoff lambda_max} q (q^H g) / (mm lambda); c = W y */
    rq_heig(Br, Bi, r, lam, Qr, Qi);
    for (a = 0; a < r; ++a) lmax = fmax(lmax, lam[a]);
    if (!(lmax > 0.0)) { rc = HYQ_E_NUMERIC; goto out; }
    for (b = 0; b < r; ++b) {
        double pr = 0.0, pi = 0.0;
        if (!(lam[b] > s->o.svd_reg_cutoff * lmax) || !(lam[b] > 0.0)) continue; /* 1e-12 floor is for S only */
        ++r2;
        for (a = 0; a < r; ++a) { pr += Qr[a * r + b] * gr[a] + Qi[a * r + b] * gi[a]; pi += Qr[a * r + b] * gi[a] - Qi[a * r + b] * gr[a]; }
        pr /= mm * lam[b]; pi /= mm * lam[b];
        for (a = 0; a < r; ++a) { yr[a] += Qr[a * r + b] * pr - Qi[a * r + b] * pi; yi[a] += Qr[a * r + b] * pi + Qi[a * r + b] * pr; }
    }
    if (r2 == 0) { rc = HYQ_E_NUMERIC; goto out; }
    for (i = 0; i < K; ++i) for (a = 0; a < r; ++a) {
        xr[i] += Wr[i * K + a] * yr[a] - Wi[i * K + a] * yi[a];
        xi[i] += Wr[i * K + a] * yi[a] + Wi[i * K + a] * yr[a];
    }
    /* (4) residual^2 = c^H M c - 2 Re c^H h0 + 1 */
    for (i = 0; i < K; ++i) {
        double ur = 0.0, ui = 0.0;
        for (j = 0; j < K; ++j) { ur += s->Mr[i * K + j] * xr[j] - s->Mi[i * K + j] * xi[j]; ui += s->Mr[i * K + j] * xi[j] + s->Mi[i * K + j] * xr[j]; }
        acc1 += xr[i] * ur + xi[i] * ui;                       /* Re conj(c_i) (M c)_i */
        acc2 += xr[i] * s->Hr[i * K] + xi[i] * s->Hi[i * K];   /* Re conj(c_i) h0_i */
    }
    { /* fmax(0, NaN) == 0 in C99: test the radicand before clipping */
        const double rsq = acc1 - 2.0 * acc2 + 1.0;
        if (!isfinite(rsq)) rc = HYQ_E_NUMERIC;
        else s->resid = sqrt(fmax(0.0, rsq));
    }
    /* the solve ran on A / as (M / as^2, h0 / as): x = x~ / as */
    for (i = 0; i < K; ++i) {
        s->vals[2 * i] = xr[i] / s->as; s->vals[2 * i + 1] = xi[i] / s->as;
        if (!isfinite(s->vals[2 * i]) || !isfinite(s->vals[2 * i + 1])) rc = HYQ_E_NUMERIC;
    }
out:
    free(Ar); free(Ai); free(Vr); free(Vi); free(w); free(Wr); free(Wi); free(Br); free(Bi); free(Qr); free(Qi);
    free(lam); free(gr); free(gi); free(yr); free(yi); free(xr); free(xi);
    return rc;
}

/* ------------------------------------------------------------------ vtable */
static int rq_next(void *self, const hyq_request **out) {
    rtqkls_t *s = (rtqkls_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == RQ_FAILED) return s->status;
    if (s->phase == RQ_DONE) return HYQ_DONE;
    if (!s->awaiting) { s->req.id = ++s->req_counter; s->awaiting = 1; }
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static void rq_put(rtqkls_t *s, size_t p, double sr, double si, double hr, double hi, double mr, double mi) {
    const size_t K = s->K;
    size_t j, k;
    if (s->o.assume_toeplitz) {
        const size_t d = (size_t)s->pk[p]; /* pair (0, d): O_{j, j+d} = O_{0,d} */
        for (j = 0; j + d < K; ++j) {
            k = j + d;
            s->Sr[j * K + k] = sr; s->Si[j * K + k] = si; s->Hr[j * K + k] = hr; s->Hi[j * K + k] = hi; s->Mr[j * K + k] = mr; s->Mi[j * K + k] = mi;
            s->Sr[k * K + j] = sr; s->Si[k * K + j] = -si; s->Hr[k * K + j] = hr; s->Hi[k * K + j] = -hi; s->Mr[k * K + j] = mr; s->Mi[k * K + j] = -mi;
        }
    } else {
        j = (size_t)s->pj[p]; k = (size_t)s->pk[p];
        s->Sr[j * K + k] = sr; s->Si[j * K + k] = si; s->Hr[j * K + k] = hr; s->Hi[j * K + k] = hi; s->Mr[j * K + k] = mr; s->Mi[j * K + k] = mi;
        s->Sr[k * K + j] = sr; s->Si[k * K + j] = -si; s->Hr[k * K + j] = hr; s->Hi[k * K + j] = -hi; s->Mr[k * K + j] = mr; s->Mi[k * K + j] = -mi;
    }
}

static int rq_feed(void *self, const hyq_reply *rep) {
    rtqkls_t *s = (rtqkls_t *)self;
    const size_t K = s ? s->K : 0, per = s ? (s->o.shots_per_circuit ? 2 * s->C : 1) : 0;
    size_t k, p, c, i;
    int rc;
    if (!s) return HYQ_E_ARG;
    if (s->phase == RQ_FAILED) return s->status;
    if (!s->awaiting) return rq_fail(s, HYQ_E_ARG, "hyq_rtqkls: feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->req.nitems || (rep->nitems && !rep->results))
        return rq_fail(s, HYQ_E_ARG, "hyq_rtqkls: reply does not match the outstanding request");
    for (k = 0; k < rep->nitems; ++k) {
        const hyq_result *r = &rep->results[k];
        if (r->status < 0) {
            char b[96]; snprintf(b, sizeof(b), "hyq_rtqkls: backend item %lu failed with status %d", (unsigned long)k, (int)r->status);
            return rq_fail(s, r->status, b);
        }
        if (!r->mean) return rq_fail(s, HYQ_E_BACKEND, "hyq_rtqkls: AVERAGES result without means");
        for (i = 0; i < s->nobs_item; ++i) if (!isfinite(r->mean[i])) return rq_fail(s, HYQ_E_NUMERIC, "hyq_rtqkls: non-finite expectation value");
        s->flags |= r->flags;
    }
    s->awaiting = 0;
    for (p = 0; p < s->npair; ++p) {
        double v[6] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0}; /* Re S, Im S, Re H', Im H', Re M', Im M' (non-identity parts) */
        const hyq_result *R = &rep->results[p * per];
        if (!s->o.shots_per_circuit) for (i = 0; i < 6; ++i) v[i] = R[0].mean[i];
        else for (c = 0; c < s->C; ++c) {
            const double *re = R[2 * c].mean, *im = R[2 * c + 1].mean;
            v[0] += re[0]; v[1] += im[0]; v[2] += re[1]; v[3] += im[1]; v[4] += re[2]; v[5] += im[2];
        }
        if (s->pj[p] == s->pk[p]) { v[0] = 1.0; v[1] = v[3] = v[5] = 0.0; } /* S_jj = 1, Hermitian diagonal */
        rq_put(s, p, v[0], v[1], s->c0n * v[0] + v[2], s->c0n * v[1] + v[3], s->m0 * v[0] + v[4], s->m0 * v[1] + v[5]);
    }
    for (i = 0; i < K * K; ++i)
        if (!isfinite(s->Hr[i]) || !isfinite(s->Hi[i]) || !isfinite(s->Mr[i]) || !isfinite(s->Mi[i]))
            return rq_fail(s, HYQ_E_NUMERIC, "hyq_rtqkls: projected matrix overflows binary64");
    rc = rq_solve(s);
    if (rc == HYQ_E_MEMORY) return rq_fail(s, rc, "hyq_rtqkls: out of memory in the Krylov solve");
    if (rc < 0) return rq_fail(s, rc, "hyq_rtqkls: no valid Krylov mode (S or W^H M W numerically singular) or non-finite solution");
    s->phase = RQ_DONE;
    return HYQ_OK;
}

static int rq_report(void *self, hyq_report *out) {
    rtqkls_t *s = (rtqkls_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    if (s->phase == RQ_FAILED) return s->status;
    if (s->phase != RQ_DONE) return HYQ_E_ARG;
    s->rep_buf.nvalues = 2 * s->K; s->rep_buf.values = s->vals;
    s->rep_buf.error = s->resid;
    s->rep_buf.problem_size = s->rep_buf.quantum_size = 1ULL << s->n;
    s->rep_buf.converged = 1;
    s->rep_buf.flags = s->flags;
    *out = s->rep_buf;
    return HYQ_OK;
}

static const char *rq_error(void *self) { const rtqkls_t *s = (const rtqkls_t *)self; if (!s) return "hyq_rtqkls: NULL handle"; return s->err[0] ? s->err : "hyq_rtqkls: no error"; }

static void rq_destroy(void *self) {
    rtqkls_t *s = (rtqkls_t *)self;
    if (!s) return;
    free(s->U); free(s->pj); free(s->pk); free(s->ops); free(s->circ); free(s->tops); free(s->tails);
    free(s->oterms); free(s->obs); free(s->items); free(s->Sr); free(s->Si); free(s->Hr); free(s->Hi); free(s->Mr); free(s->Mi); free(s->vals);
    free(s);
}

void hyq_rtqkls_options_init(hyq_rtqkls_options *opts) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    opts->struct_size = sizeof(*opts);
    opts->krylov_dim = 6;
    opts->trotter_steps = 2;
    opts->dt = 0.25;
    opts->svd_reg_cutoff = 1e-3;
    opts->assume_toeplitz = 0;
    opts->shots_per_circuit = 0;
    opts->seed = 1;
}

static hyq_op rq_op(int32_t g, int32_t q, double shift) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q; o.q[1] = -1;
    for (a = 0; a < 3; ++a) o.a[a].param = -1;
    o.a[0].shift = shift;
    return o;
}
static hyq_op rq_rot(uint64_t x, uint64_t z, double shift) {
    hyq_op o = rq_op(HYQ_PAULI_ROT, 0, shift);
    o.x = x; o.z = z;
    return o;
}

hyq_alg *hyq_rtqkls_new(const hyq_observable *A_pauli, const hyq_circuit *b_prep, const hyq_rtqkls_options *opts) {
    rtqkls_t *s = NULL;
    rq_pc *A = NULL, *An = NULL, *A2 = NULL;
    size_t i, j, p, nA = 0, nA2 = 0, MA, nb, K, steps, total = 0, nitems, nterm_obs = 0;
    int32_t n, anc;
    uint64_t qm, ab, *gx = NULL, *gz = NULL;
    size_t *cl = NULL;
    double tau;
    if (!A_pauli || !b_prep || !opts) return NULL;
    if (opts->struct_size != sizeof(hyq_rtqkls_options)) return NULL;
    n = b_prep->nqubits;
    if (n < 1 || n > 62 || b_prep->nparams != 0 || (b_prep->nops > 0 && !b_prep->ops)) return NULL;
    if (A_pauli->nterms == 0 || !A_pauli->terms) return NULL;
    if (opts->krylov_dim < 1 || opts->trotter_steps < 1 || !(opts->dt > 0.0) || !isfinite(opts->dt)) return NULL;
    if (!(opts->svd_reg_cutoff >= 0.0) || !isfinite(opts->svd_reg_cutoff) || (opts->assume_toeplitz != 0 && opts->assume_toeplitz != 1)) return NULL;
    qm = (1ULL << n) - 1ULL; anc = n; ab = 1ULL << anc;
    for (i = 0; i < A_pauli->nterms; ++i)
        if (((A_pauli->terms[i].x | A_pauli->terms[i].z) & ~qm) != 0 || !isfinite(A_pauli->terms[i].coeff)) return NULL;
    for (i = 0; i < b_prep->nops; ++i) {
        const hyq_op *o = &b_prep->ops[i]; int a;
        if (o->gate < HYQ_H || o->gate > HYQ_PAULI_ROT || o->q[0] < 0 || o->q[0] >= n) return NULL;
        if (rq_is2q(o->gate) && (o->q[1] < 0 || o->q[1] >= n || o->q[1] == o->q[0])) return NULL;
        if (o->gate == HYQ_PAULI_ROT && (((o->x | o->z) & ~qm) != 0 || (o->x | o->z) == 0)) return NULL;
        for (a = 0; a < rq_nang(o->gate); ++a) if (o->a[a].param >= 0 || !isfinite(o->a[a].shift) || !isfinite(o->a[a].scale)) return NULL;
    }
    K = (size_t)opts->krylov_dim; steps = (size_t)opts->trotter_steps; nb = b_prep->nops;
    if (K > 4096) return NULL;

    s = (rtqkls_t *)calloc(1, sizeof(rtqkls_t));
    if (!s) return NULL;
    s->o = *opts; s->n = n; s->K = K;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = rq_next; s->base.feed = rq_feed; s->base.report = rq_report; s->base.error = rq_error; s->base.destroy = rq_destroy;

    /* merged A = c0 I + sum c_t P_t and A^2 = sum over commuting ordered pairs (anti-commuting pairs cancel) */
    A = (rq_pc *)malloc(A_pauli->nterms * sizeof(rq_pc));
    if (!A) goto fail;
    for (i = 0; i < A_pauli->nterms; ++i) { A[i].x = A_pauli->terms[i].x; A[i].z = A_pauli->terms[i].z; A[i].c = A_pauli->terms[i].coeff; }
    nA = rq_merge(A, A_pauli->nterms);
    for (i = 0; i < nA; ++i) if (!isfinite(A[i].c)) goto fail;
    if (nA > 0 && (double)nA * (double)nA > 4e7) goto fail;
    /* Trap #30: observables, A^2 and the solve use A / as (as = max |c|); raw A only sets rotation angles */
    s->as = 0.0;
    for (i = 0; i < nA; ++i) s->as = fmax(s->as, fabs(A[i].c));
    if (!(s->as > 0.0)) s->as = 1.0;
    An = (rq_pc *)malloc((nA ? nA : 1) * sizeof(rq_pc));
    A2 = (rq_pc *)malloc((nA ? nA * nA : 1) * sizeof(rq_pc));
    if (!An || !A2) goto fail;
    for (i = 0; i < nA; ++i) { An[i] = A[i]; An[i].c = A[i].c / s->as; }
    for (i = 0; i < nA; ++i) for (j = 0; j < nA; ++j) {
        const int sg = rq_prod_sign(An[i].x, An[i].z, An[j].x, An[j].z);
        if (!sg) continue;
        A2[nA2].x = An[i].x ^ An[j].x; A2[nA2].z = An[i].z ^ An[j].z; A2[nA2].c = sg * An[i].c * An[j].c; ++nA2;
    }
    nA2 = rq_merge(A2, nA2);
    for (i = 0; i < nA2; ++i) if (!isfinite(A2[i].c)) goto fail;
    s->c0 = 0.0; s->m0 = 0.0; MA = 0;
    for (i = 0; i < nA; ++i) { if ((A[i].x | A[i].z) == 0) { s->c0 = A[i].c; s->c0n = An[i].c; } else ++MA; }
    /* every rotation angle the circuits can contain must be finite, whatever the pair layout or K */
    tau = opts->dt / (double)steps;
    if (!isfinite(opts->dt * s->c0)) goto fail;
    for (i = 0; i < nA; ++i) if (!isfinite(2.0 * tau * A[i].c) || !isfinite(tau * A[i].c)) goto fail;
    for (i = 0; i < nA2; ++i) if ((A2[i].x | A2[i].z) == 0) s->m0 = A2[i].c;
    /* union of non-identity system Paulis with their A / A^2 coefficients (both lists sorted by (x, z)) */
    s->U = (rq_term *)malloc((nA + nA2 + 1) * sizeof(rq_term));
    if (!s->U) goto fail;
    {
        size_t ia = 0, im = 0;
        while (ia < nA || im < nA2) {
            rq_term t; int ord;
            if (ia < nA && (A[ia].x | A[ia].z) == 0) { ++ia; continue; }
            if (im < nA2 && (A2[im].x | A2[im].z) == 0) { ++im; continue; }
            ord = ia >= nA ? 1 : im >= nA2 ? -1 : rq_cmp_pc(&A[ia], &A2[im]);
            if (ord < 0) { t.x = A[ia].x; t.z = A[ia].z; t.ca = An[ia].c; t.cm = 0.0; ++ia; }
            else if (ord > 0) { t.x = A2[im].x; t.z = A2[im].z; t.ca = 0.0; t.cm = A2[im].c; ++im; }
            else { t.x = A[ia].x; t.z = A[ia].z; t.ca = An[ia].c; t.cm = A2[im].c; ++ia; ++im; }
            s->U[s->nU++] = t;
        }
    }

    /* pairs */
    s->npair = opts->assume_toeplitz ? K : K * (K + 1) / 2;
    s->pj = (int32_t *)malloc(s->npair * sizeof(int32_t)); s->pk = (int32_t *)malloc(s->npair * sizeof(int32_t));
    if (!s->pj || !s->pk) goto fail;
    for (i = 0, p = 0; i < K; ++i) for (j = i; j < K; ++j) {
        if (opts->assume_toeplitz && i != 0) break;
        s->pj[p] = (int32_t)i; s->pk[p] = (int32_t)j; ++p;
    }
    /* body ops: b_prep + j steps M_A + H + (k-j) steps 2 M_A + (c0 != 0) */
    for (p = 0; p < s->npair; ++p) {
        const double tot = (double)nb + (double)s->pj[p] * (double)steps * (double)MA + 1.0 + (double)(s->pk[p] - s->pj[p]) * (double)steps * 2.0 * (double)MA + 1.0;
        if ((double)total + tot > 5e8) goto fail;
        total += (size_t)tot;
    }
    s->ops = (hyq_op *)malloc((total ? total : 1) * sizeof(hyq_op));
    s->circ = (hyq_circuit *)calloc(s->npair, sizeof(hyq_circuit));
    if (!s->ops || !s->circ) goto fail;
    {
        size_t w = 0, st, t0, d;
        for (p = 0; p < s->npair; ++p) {
            hyq_circuit *cc = &s->circ[p];
            const size_t j0 = (size_t)s->pj[p], dk = (size_t)(s->pk[p] - s->pj[p]);
            cc->ops = s->ops + w; cc->nqubits = n + 1; cc->nparams = 0;
            cc->id = rq_mix((uint64_t)(uintptr_t)s ^ 0x7A11C0DEULL ^ opts->seed) + p; if (!cc->id) cc->id = 1;
            if (nb) memcpy(s->ops + w, b_prep->ops, nb * sizeof(hyq_op));
            w += nb;
            if (MA) for (d = 0; d < j0; ++d) for (st = 0; st < steps; ++st) for (t0 = 0; t0 < nA; ++t0) {
                const size_t t = (st & 1) ? nA - 1 - t0 : t0; /* palindromic slice pairs: symmetric (2nd-order) U_1 */
                if ((A[t].x | A[t].z) == 0) continue;
                s->ops[w] = rq_rot(A[t].x, A[t].z, 2.0 * tau * A[t].c);
                if (!isfinite(s->ops[w].a[0].shift)) goto fail;
                ++w;
            }
            s->ops[w++] = rq_op(HYQ_H, anc, 0.0);
            if (MA) for (d = 0; d < dk; ++d) for (st = 0; st < steps; ++st) for (t0 = 0; t0 < nA; ++t0) {
                const size_t t = (st & 1) ? nA - 1 - t0 : t0;
                if ((A[t].x | A[t].z) == 0) continue;
                s->ops[w] = rq_rot(A[t].x, A[t].z, tau * A[t].c);
                s->ops[w + 1] = rq_rot(A[t].x, A[t].z | ab, -tau * A[t].c);
                if (!isfinite(s->ops[w].a[0].shift) || !isfinite(s->ops[w + 1].a[0].shift)) goto fail;
                w += 2;
            }
            if (s->c0 != 0.0 && dk > 0) {
                s->ops[w] = rq_op(HYQ_RZ, anc, -(double)dk * opts->dt * s->c0);
                if (!isfinite(s->ops[w].a[0].shift)) goto fail;
                ++w;
            }
            cc->nops = (size_t)(s->ops + w - cc->ops);
        }
    }

    /* measurement layout */
    if (!opts->shots_per_circuit) {
        s->C = 1; s->nobs_item = 6;
        nterm_obs = 2 + 2 * (MA ? MA : 1) + 2 * (nA2 ? nA2 : 1);
        s->oterms = (hyq_pauli *)malloc(nterm_obs * sizeof(hyq_pauli));
        s->obs = (hyq_observable *)malloc(6 * sizeof(hyq_observable));
        if (!s->oterms || !s->obs) goto fail;
        {
            size_t w = 0, q, part;
            for (part = 0; part < 2; ++part) { /* 0: Re (X_anc), 1: Im (Y_anc) */
                const uint64_t az = part ? ab : 0;
                s->obs[part].terms = s->oterms + w; s->obs[part].nterms = 1;
                s->oterms[w].x = ab; s->oterms[w].z = az; s->oterms[w].coeff = 1.0; ++w;
            }
            for (part = 0; part < 2; ++part) {
                const uint64_t az = part ? ab : 0; size_t c0w = w;
                s->obs[2 + part].terms = s->oterms + w;
                for (q = 0; q < s->nU; ++q) if (s->U[q].ca != 0.0) { s->oterms[w].x = s->U[q].x | ab; s->oterms[w].z = s->U[q].z | az; s->oterms[w].coeff = s->U[q].ca; ++w; }
                if (w == c0w) { s->oterms[w].x = ab; s->oterms[w].z = az; s->oterms[w].coeff = 0.0; ++w; }
                s->obs[2 + part].nterms = w - c0w;
            }
            for (part = 0; part < 2; ++part) {
                const uint64_t az = part ? ab : 0; size_t c0w = w;
                s->obs[4 + part].terms = s->oterms + w;
                for (q = 0; q < s->nU; ++q) if (s->U[q].cm != 0.0) { s->oterms[w].x = s->U[q].x | ab; s->oterms[w].z = s->U[q].z | az; s->oterms[w].coeff = s->U[q].cm; ++w; }
                if (w == c0w) { s->oterms[w].x = ab; s->oterms[w].z = az; s->oterms[w].coeff = 0.0; ++w; }
                s->obs[4 + part].nterms = w - c0w;
            }
        }
    } else {
        /* greedy qubit-wise-commuting cliques over U; clique 0 also carries X_anc (x) I for S */
        size_t q, c;
        gx = (uint64_t *)calloc(s->nU + 1, sizeof(uint64_t)); gz = (uint64_t *)calloc(s->nU + 1, sizeof(uint64_t));
        cl = (size_t *)malloc((s->nU + 1) * sizeof(size_t));
        if (!gx || !gz || !cl) goto fail;
        s->C = 0;
        for (q = 0; q < s->nU; ++q) {
            const uint64_t tx = s->U[q].x, tz = s->U[q].z, ts = tx | tz;
            for (c = 0; c < s->C; ++c) if (((((tx ^ gx[c]) | (tz ^ gz[c])) & ts & (gx[c] | gz[c])) == 0)) break;
            if (c == s->C) { gx[c] = 0; gz[c] = 0; ++s->C; }
            gx[c] |= tx; gz[c] |= tz; cl[q] = c;
        }
        if (s->C == 0) s->C = 1;
        s->nobs_item = 3;
        /* tails: 2 per clique (Re, Im) */
        s->tails = (hyq_circuit *)calloc(2 * s->C, sizeof(hyq_circuit));
        s->tops = (hyq_op *)malloc(2 * s->C * (size_t)(2 * n + 2) * sizeof(hyq_op));
        nterm_obs = 0;
        for (c = 0; c < s->C; ++c) {
            size_t nh = 0, nm = 0;
            for (q = 0; q < s->nU; ++q) if (cl[q] == c) { nh += s->U[q].ca != 0.0; nm += s->U[q].cm != 0.0; }
            nterm_obs += 1 + (nh ? nh : 1) + (nm ? nm : 1);
        }
        s->oterms = (hyq_pauli *)malloc(nterm_obs * sizeof(hyq_pauli));
        s->obs = (hyq_observable *)malloc(3 * s->C * sizeof(hyq_observable));
        if (!s->tails || !s->tops || !s->oterms || !s->obs) goto fail;
        {
            size_t w = 0, to = 0, part; int32_t b;
            for (c = 0; c < s->C; ++c) {
                hyq_observable *ob = &s->obs[3 * c]; size_t c0w;
                for (part = 0; part < 2; ++part) {
                    hyq_circuit *tl = &s->tails[2 * c + part];
                    tl->ops = s->tops + to; tl->nqubits = n + 1; tl->nparams = 0;
                    tl->id = rq_mix((uint64_t)(uintptr_t)s ^ 0x7A11ULL ^ opts->seed) + 0x100000ULL + 2 * c + part; if (!tl->id) tl->id = 1;
                    for (b = 0; b < n; ++b) {
                        const uint64_t m = 1ULL << b;
                        if ((gx[c] & m) && (gz[c] & m)) { s->tops[to++] = rq_op(HYQ_SDG, b, 0.0); s->tops[to++] = rq_op(HYQ_H, b, 0.0); }
                        else if (gx[c] & m) s->tops[to++] = rq_op(HYQ_H, b, 0.0);
                    }
                    if (part) s->tops[to++] = rq_op(HYQ_SDG, anc, 0.0);
                    s->tops[to++] = rq_op(HYQ_H, anc, 0.0);
                    tl->nops = (size_t)(s->tops + to - tl->ops);
                }
                /* diagonal observables: Z_anc (S, clique 0 only), Z_anc Z_supp (H', M') */
                ob[0].terms = s->oterms + w; ob[0].nterms = 1;
                s->oterms[w].x = 0; s->oterms[w].z = ab; s->oterms[w].coeff = c == 0 ? 1.0 : 0.0; ++w;
                c0w = w; ob[1].terms = s->oterms + w;
                for (q = 0; q < s->nU; ++q) if (cl[q] == c && s->U[q].ca != 0.0) { s->oterms[w].x = 0; s->oterms[w].z = (s->U[q].x | s->U[q].z) | ab; s->oterms[w].coeff = s->U[q].ca; ++w; }
                if (w == c0w) { s->oterms[w].x = 0; s->oterms[w].z = ab; s->oterms[w].coeff = 0.0; ++w; }
                ob[1].nterms = w - c0w;
                c0w = w; ob[2].terms = s->oterms + w;
                for (q = 0; q < s->nU; ++q) if (cl[q] == c && s->U[q].cm != 0.0) { s->oterms[w].x = 0; s->oterms[w].z = (s->U[q].x | s->U[q].z) | ab; s->oterms[w].coeff = s->U[q].cm; ++w; }
                if (w == c0w) { s->oterms[w].x = 0; s->oterms[w].z = ab; s->oterms[w].coeff = 0.0; ++w; }
                ob[2].nterms = w - c0w;
            }
        }
    }
    nitems = s->npair * (opts->shots_per_circuit ? 2 * s->C : 1);
    s->items = (hyq_item *)calloc(nitems, sizeof(hyq_item));
    if (!s->items) goto fail;
    {
        size_t k = 0, c, part;
        for (p = 0; p < s->npair; ++p) {
            if (!opts->shots_per_circuit) {
                hyq_item *I = &s->items[k++];
                I->circuit = &s->circ[p]; I->theta = &s->dummy_theta; I->tail = NULL; I->kind = HYQ_AVERAGES; I->fold = 1;
                I->shots = 0; I->nobs = 6; I->obs = s->obs;
            } else for (c = 0; c < s->C; ++c) for (part = 0; part < 2; ++part) {
                hyq_item *I = &s->items[k++];
                I->circuit = &s->circ[p]; I->theta = &s->dummy_theta; I->tail = &s->tails[2 * c + part]; I->kind = HYQ_AVERAGES; I->fold = 1;
                I->shots = opts->shots_per_circuit; I->nobs = 3; I->obs = &s->obs[3 * c];
            }
        }
        s->req.nitems = k; s->req.items = s->items;
    }
    s->Sr = (double *)calloc(K * K, sizeof(double)); s->Si = (double *)calloc(K * K, sizeof(double));
    s->Hr = (double *)calloc(K * K, sizeof(double)); s->Hi = (double *)calloc(K * K, sizeof(double));
    s->Mr = (double *)calloc(K * K, sizeof(double)); s->Mi = (double *)calloc(K * K, sizeof(double));
    s->vals = (double *)calloc(2 * K, sizeof(double));
    if (!s->Sr || !s->Si || !s->Hr || !s->Hi || !s->Mr || !s->Mi || !s->vals) goto fail;
    free(A); free(An); free(A2); free(gx); free(gz); free(cl);
    s->phase = RQ_SAMPLE;
    return &s->base;
fail:
    free(A); free(An); free(A2); free(gx); free(gz); free(cl);
    rq_destroy(s);
    return NULL;
}
