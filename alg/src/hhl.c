/* alg/src/hhl.c - hyq_hhl: HHL quantum linear solver (QPE + reciprocal rotation + uncompute, post-selected tomography).

   Qubits (n_tot = n_sys + m + 1): system 0 .. n_sys-1, clock c_j = n_sys + j (j < m), ancilla anc = n_sys + m.
   A_pauli is merged into A = c_0 I + sum_t c_t P_t (terms sorted by (x, z)); base slice tau = t0 / trotter_steps.
   Body:  b_prep;  F;  UCR_Y(clock -> anc);  F^dagger,  with the forward QPE F =
     H(c_j) for all j;
     for j < m: Ctrl_{c_j}(e^{+i 2^j t0 A}) = 2^j copies of U(t0), U(t0) = trotter_steps slices of tau. A slice applies,
       per non-identity term, PAULI_ROT(P_t, -tau c_t) then PAULI_ROT(Z_{c_j} P_t, +tau c_t)  (= Ctrl e^{+i tau c_t P_t});
       even slices visit the terms in ascending (x, z) order, odd slices in reverse (palindromic pairs: symmetric
       second-order steps; every copy of U(t0) is the same unitary, so U(2^j t0) = U(t0)^(2^j) exactly).
       Identity part: RZ(+2^j t0 c_0) on c_j;
     inverse QFT_m: SWAP(c_j, c_{m-1-j}) for j < m/2, then for j < m: CP(-pi / 2^(j-l)) on (c_l, c_j) for l < j
       (RZ, RZ, CX, RZ, CX), H(c_j)  => natural binary k = sum b_j 2^j on the clock.
   UCR_Y: k_s = k <= 2^(m-1) ? k : k - 2^m,  lambda_k = 2 pi k_s / (2^m t0),  theta_0 = 0,
          theta_k = 2 asin(clamp(C / lambda_k, -1, 1));  Gray-ordered Walsh angles alpha_r with RY(alpha_r, anc) then
          CX(c_ctz(g_r ^ g_{r+1}), anc), g_r = r ^ (r >> 1), g_{2^m} = 0 (no Toffolis).
   F^dagger is the exact adjoint of F (reversed op list, negated angles).
   Read-out, conditioned on anc = 1:
     shots == 0: one HYQ_AVERAGES item measuring {P, P Z_anc} for all 4^n_sys system Paulis (HYQ_FLAG_EXACT);
                 p_succ = (1 - <Z_anc>) / 2,  r_P = (<P> - <P Z_anc>) / (2 p_succ).
     shots >  0: 3^n_sys adjacent HYQ_COUNTS items (bases {X, Y, Z}^n_sys via tails H / SDG,H), post-selected on
                 anc = 1; r_P pools every basis setting compatible with P.
   rho = 2^-n_sys sum_P r_P P;  x = leading unit eigenvector (phase: largest |x_i| real positive);
   report: values = {p_succ, Re x_0, Im x_0, ...},  error = max(0, 1 - lambda_max(rho)).
   Pure C99, no mutable global state. */
#include "hyq/alg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HH_JACOBI_SWEEPS 100
#define HH_MAX_OPS 2e7
#define HH_PI 3.14159265358979323846

enum { HH_SAMPLE, HH_DONE, HH_FAILED };

typedef struct { uint64_t x, z; double c; } hh_pc;

typedef struct {
    hyq_alg base; /* first: base.self == this */
    hyq_hhl_options o;
    int32_t ns, m, ntot, anc;
    size_t nset, np4, d;            /* 3^ns, 4^ns, 2^ns */
    hyq_op *ops; hyq_circuit body;
    hyq_op *tops; hyq_circuit *tails;
    hyq_pauli *oterms; hyq_observable *obs;
    hyq_item *items; hyq_request req; double dummy_theta;
    int awaiting; uint64_t req_counter;
    double *vals; double psucc, resid;
    int phase, status; uint32_t flags;
    hyq_report rep_buf;
    char err[256];
} hhl_t;

static uint64_t hh_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static int hh_popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }
static int hh_ctz(uint64_t v) { int c = 0; if (!v) return 64; while (!(v & 1ULL)) { v >>= 1; ++c; } return c; }
static int hh_is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int hh_nang(int32_t g) { return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0; }

static int hh_fail(hhl_t *s, int code, const char *msg) {
    s->status = code; s->phase = HH_FAILED;
    snprintf(s->err, sizeof(s->err), "%s", msg);
    return code;
}

static int hh_cmp_pc(const void *a, const void *b) {
    const hh_pc *p = (const hh_pc *)a, *q = (const hh_pc *)b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return 0;
}
static size_t hh_merge(hh_pc *t, size_t n) {
    size_t i, k = 0;
    if (n == 0) return 0;
    qsort(t, n, sizeof(hh_pc), hh_cmp_pc);
    for (i = 0; i < n; ++i) {
        if (k > 0 && t[k - 1].x == t[i].x && t[k - 1].z == t[i].z) t[k - 1].c += t[i].c;
        else t[k++] = t[i];
    }
    for (i = 0, n = k, k = 0; i < n; ++i) if (t[i].c != 0.0) t[k++] = t[i];
    return k;
}

/* ------------------------------------------------------------------ complex Hermitian Jacobi (scale-safe) */
/* Trap #30: the matrix is first scaled by mx0 = max |entry| (rotations then never meet subnormal or near-DBL_MAX
   operands; entries below 1e-30 of the scale are treated as converged), eigenvalues are scaled back on exit. */
static void hh_heig(double *Ar, double *Ai, size_t n, double *w, double *Vr, double *Vi) {
    size_t i, j, k, p, q; int sw;
    double mx0 = 0.0;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) { Vr[i * n + j] = i == j ? 1.0 : 0.0; Vi[i * n + j] = 0.0; }
    for (i = 0; i < n * n; ++i) mx0 = fmax(mx0, fmax(fabs(Ar[i]), fabs(Ai[i])));
    if (!(mx0 > 0.0) || !isfinite(mx0)) { for (i = 0; i < n; ++i) w[i] = mx0 > 0.0 ? Ar[i * n + i] : 0.0; return; }
    for (i = 0; i < n * n; ++i) { Ar[i] /= mx0; Ai[i] /= mx0; }
    for (sw = 0; sw < HH_JACOBI_SWEEPS; ++sw) {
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
            if (!(r > 1e-30)) continue;
            er = ar / r; ei = ai / r;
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
            th = (Ar[q * n + q] - Ar[p * n + p]) / (2.0 * r);
            t = (th >= 0.0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
            cs = 1.0 / sqrt(t * t + 1.0); sn = t * cs;
            for (k = 0; k < n; ++k) {
                const double a = Ar[k * n + p], b = Ar[k * n + q], c = Ai[k * n + p], dd = Ai[k * n + q];
                Ar[k * n + p] = cs * a - sn * b; Ar[k * n + q] = sn * a + cs * b;
                Ai[k * n + p] = cs * c - sn * dd; Ai[k * n + q] = sn * c + cs * dd;
            }
            for (k = 0; k < n; ++k) {
                const double a = Ar[p * n + k], b = Ar[q * n + k], c = Ai[p * n + k], dd = Ai[q * n + k];
                Ar[p * n + k] = cs * a - sn * b; Ar[q * n + k] = sn * a + cs * b;
                Ai[p * n + k] = cs * c - sn * dd; Ai[q * n + k] = sn * c + cs * dd;
            }
            for (k = 0; k < n; ++k) {
                const double a = Vr[k * n + p], b = Vr[k * n + q], c = Vi[k * n + p], dd = Vi[k * n + q];
                Vr[k * n + p] = cs * a - sn * b; Vr[k * n + q] = sn * a + cs * b;
                Vi[k * n + p] = cs * c - sn * dd; Vi[k * n + q] = sn * c + cs * dd;
            }
        }
    }
    for (i = 0; i < n; ++i) w[i] = Ar[i * n + i] * mx0;
}

/* ------------------------------------------------------------------ circuit emission (count pass: o == NULL) */
typedef struct { hyq_op *o; size_t n; int bad; } hh_em;

static hyq_op hh_op(int32_t g, int32_t q0, int32_t q1, double shift) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) o.a[a].param = -1;
    o.a[0].shift = shift;
    return o;
}
static void hh_put(hh_em *e, hyq_op op) {
    if (hh_nang(op.gate) > 0 && !isfinite(op.a[0].shift)) e->bad = 1;
    if (e->o) e->o[e->n] = op;
    ++e->n;
}
static void hh_rot(hh_em *e, uint64_t x, uint64_t z, double shift) {
    hyq_op o = hh_op(HYQ_PAULI_ROT, 0, -1, shift);
    o.x = x; o.z = z;
    hh_put(e, o);
}
/* forward QPE F (clock H, controlled evolutions, inverse QFT) */
static void hh_emit_qpe(hh_em *e, const hhl_t *s, const hh_pc *T, size_t MT, double c0) {
    const int32_t ns = s->ns, m = s->m;
    const size_t steps = (size_t)s->o.trotter_steps;
    const double t0 = s->o.evolution_time, tau = t0 / (double)steps;
    int32_t j, l;
    for (j = 0; j < m; ++j) hh_put(e, hh_op(HYQ_H, ns + j, -1, 0.0));
    for (j = 0; j < m; ++j) {
        const uint64_t cb = 1ULL << (ns + j), reps = 1ULL << j;
        uint64_t r; size_t st, t0i;
        if (MT > 0) for (r = 0; r < reps; ++r)
            for (st = 0; st < steps; ++st)
                for (t0i = 0; t0i < MT; ++t0i) {
                    const size_t t = (st & 1) ? MT - 1 - t0i : t0i;
                    const double a = tau * T[t].c;
                    hh_rot(e, T[t].x, T[t].z, -a);
                    hh_rot(e, T[t].x, T[t].z | cb, +a);
                }
        if (c0 != 0.0) hh_put(e, hh_op(HYQ_RZ, ns + j, -1, ldexp(t0 * c0, j)));
    }
    for (j = 0; j < m / 2; ++j) hh_put(e, hh_op(HYQ_SWAP, ns + j, ns + m - 1 - j, 0.0));
    for (j = 0; j < m; ++j) {
        for (l = 0; l < j; ++l) {
            const double th = -HH_PI / ldexp(1.0, j - l);
            hh_put(e, hh_op(HYQ_RZ, ns + l, -1, 0.5 * th));
            hh_put(e, hh_op(HYQ_RZ, ns + j, -1, 0.5 * th));
            hh_put(e, hh_op(HYQ_CX, ns + l, ns + j, 0.0));
            hh_put(e, hh_op(HYQ_RZ, ns + j, -1, -0.5 * th));
            hh_put(e, hh_op(HYQ_CX, ns + l, ns + j, 0.0));
        }
        hh_put(e, hh_op(HYQ_H, ns + j, -1, 0.0));
    }
}
/* Gray-code uniformly controlled RY on anc; alpha must hold 2^m Walsh angles */
static void hh_emit_ucry(hh_em *e, const hhl_t *s, const double *alpha) {
    const uint64_t N = 1ULL << s->m;
    uint64_t r;
    for (r = 0; r < N; ++r) {
        const uint64_t g = r ^ (r >> 1), gn = (r + 1 < N) ? ((r + 1) ^ ((r + 1) >> 1)) : 0ULL;
        hh_put(e, hh_op(HYQ_RY, s->anc, -1, alpha ? alpha[r] : 0.0));
        hh_put(e, hh_op(HYQ_CX, s->ns + hh_ctz(g ^ gn), s->anc, 0.0));
    }
}

/* ------------------------------------------------------------------ vtable */
static int hh_next(void *self, const hyq_request **out) {
    hhl_t *s = (hhl_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == HH_FAILED) return s->status;
    if (s->phase == HH_DONE) return HYQ_DONE;
    if (!s->awaiting) { s->req.id = ++s->req_counter; s->awaiting = 1; }
    *out = &s->req;
    return HYQ_NEED_DATA;
}

/* rho from r_P, leading eigenvector into vals */
static int hh_finish(hhl_t *s, const double *rP) {
    const size_t d = s->d, n2 = d * d;
    const uint64_t qm = (uint64_t)d - 1ULL;
    double *Rr = (double *)calloc(4 * n2 + d, sizeof(double)), *Ri, *Vr, *Vi, *w;
    double lmax, best = -1.0, pr = 1.0, pi = 0.0;
    size_t i, b, imax = 0, kbest = 0;
    if (!Rr) return hh_fail(s, HYQ_E_MEMORY, "hyq_hhl: out of memory");
    Ri = Rr + n2; Vr = Ri + n2; Vi = Vr + n2; w = Vi + n2;
    for (i = 0; i < s->np4; ++i) {
        const uint64_t x = (uint64_t)i & qm, z = (uint64_t)i >> s->ns;
        const int ny = hh_popc(x & z) & 3;
        const double c = rP[i] / (double)d;
        /* P|b> = i^ny (-1)^popc(z & b) |b ^ x> */
        for (b = 0; b < d; ++b) {
            const double sg = (hh_popc(z & (uint64_t)b) & 1) ? -c : c;
            const size_t row = (size_t)((uint64_t)b ^ x);
            switch (ny) {
            case 0: Rr[row * d + b] += sg; break;
            case 1: Ri[row * d + b] += sg; break;
            case 2: Rr[row * d + b] -= sg; break;
            default: Ri[row * d + b] -= sg; break;
            }
        }
    }
    for (i = 0; i < d; ++i) for (b = i; b < d; ++b) { /* Hermitize */
        const double ar = 0.5 * (Rr[i * d + b] + Rr[b * d + i]), ai = 0.5 * (Ri[i * d + b] - Ri[b * d + i]);
        Rr[i * d + b] = Rr[b * d + i] = ar; Ri[i * d + b] = ai; Ri[b * d + i] = -ai;
        if (i == b) Ri[i * d + i] = 0.0;
    }
    for (i = 0; i < 2 * n2; ++i) if (!isfinite(Rr[i])) { free(Rr); return hh_fail(s, HYQ_E_NUMERIC, "hyq_hhl: non-finite tomography estimate"); }
    hh_heig(Rr, Ri, d, w, Vr, Vi);
    for (i = 0; i < d; ++i) if (i == 0 || w[i] > w[kbest]) kbest = i;
    lmax = w[kbest];
    for (i = 0; i < d; ++i) { const double a = hypot(Vr[i * d + kbest], Vi[i * d + kbest]); if (a > best) { best = a; imax = i; } }
    if (!(best > 0.0) || !isfinite(lmax)) { free(Rr); return hh_fail(s, HYQ_E_NUMERIC, "hyq_hhl: degenerate post-selected state"); }
    pr = Vr[imax * d + kbest] / best; pi = -Vi[imax * d + kbest] / best; /* multiply by conj phase */
    {
        double nrm = 0.0;
        for (i = 0; i < d; ++i) nrm += Vr[i * d + kbest] * Vr[i * d + kbest] + Vi[i * d + kbest] * Vi[i * d + kbest];
        nrm = sqrt(nrm);
        if (!(nrm > 0.0) || !isfinite(nrm)) { free(Rr); return hh_fail(s, HYQ_E_NUMERIC, "hyq_hhl: degenerate post-selected state"); }
        for (i = 0; i < d; ++i) {
            const double vr = Vr[i * d + kbest] / nrm, vi = Vi[i * d + kbest] / nrm;
            s->vals[1 + 2 * i] = vr * pr - vi * pi;
            s->vals[2 + 2 * i] = vr * pi + vi * pr;
        }
        s->vals[2 + 2 * imax] = 0.0;
    }
    free(Rr);
    s->vals[0] = s->psucc;
    s->resid = fmax(0.0, 1.0 - lmax);
    for (i = 0; i < 1 + 2 * d; ++i) if (!isfinite(s->vals[i])) return hh_fail(s, HYQ_E_NUMERIC, "hyq_hhl: non-finite solution");
    s->phase = HH_DONE;
    return HYQ_DONE;
}

static int hh_feed(void *self, const hyq_reply *rep) {
    hhl_t *s = (hhl_t *)self;
    size_t k, i, b;
    double *rP;
    int rc;
    if (!s) return HYQ_E_ARG;
    if (s->phase == HH_FAILED) return s->status;
    if (!s->awaiting) return hh_fail(s, HYQ_E_ARG, "hyq_hhl: feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->req.nitems || (rep->nitems && !rep->results))
        return hh_fail(s, HYQ_E_ARG, "hyq_hhl: reply does not match the outstanding request");
    for (k = 0; k < rep->nitems; ++k) if (rep->results[k].status < 0) {
        char m[96]; snprintf(m, sizeof(m), "hyq_hhl: backend item %lu failed with status %d", (unsigned long)k, (int)rep->results[k].status);
        return hh_fail(s, rep->results[k].status, m);
    }
    rP = (double *)calloc(s->np4 + 2 * s->np4 + s->d, sizeof(double));
    if (!rP) return hh_fail(s, HYQ_E_MEMORY, "hyq_hhl: out of memory");
    if (!s->o.shots) {
        const hyq_result *r = &rep->results[0];
        const size_t nobs = 2 * s->np4;
        if (!r->mean) { free(rP); return hh_fail(s, HYQ_E_BACKEND, "hyq_hhl: AVERAGES result without means"); }
        for (i = 0; i < nobs; ++i) if (!isfinite(r->mean[i])) { free(rP); return hh_fail(s, HYQ_E_NUMERIC, "hyq_hhl: non-finite expectation value"); }
        s->flags |= r->flags;
        s->psucc = 0.5 * (1.0 - r->mean[1]);
        if (!(s->psucc > 1e-15)) { free(rP); return hh_fail(s, HYQ_E_NUMERIC, "hyq_hhl: post-selection probability <= 1e-15"); }
        for (i = 0; i < s->np4; ++i) rP[i] = (r->mean[2 * i] - r->mean[2 * i + 1]) / (2.0 * s->psucc);
        rP[0] = 1.0;
    } else {
        double *num = rP + s->np4, *den = num + s->np4, *hist = den + s->np4, npost_tot = 0.0;
        const uint64_t shots = s->o.shots, ab = 1ULL << s->anc, qm = (uint64_t)s->d - 1ULL;
        for (k = 0; k < s->nset; ++k) {
            const hyq_result *r = &rep->results[k];
            uint64_t sum = 0, np = 0;
            if (r->nkeys == 0 || !r->keys || !r->counts) { free(rP); return hh_fail(s, HYQ_E_BACKEND, "hyq_hhl: COUNTS result without keys / counts"); }
            for (b = 0; b < s->d; ++b) hist[b] = 0.0;
            for (i = 0; i < r->nkeys; ++i) {
                if ((r->keys[i] >> s->ntot) != 0) { free(rP); return hh_fail(s, HYQ_E_BACKEND, "hyq_hhl: COUNTS key outside the register"); }
                if (r->counts[i] > shots - sum) { free(rP); return hh_fail(s, HYQ_E_BACKEND, "hyq_hhl: COUNTS exceed the requested shots"); }
                sum += r->counts[i];
                if (r->keys[i] & ab) { np += r->counts[i]; hist[r->keys[i] & qm] += (double)r->counts[i]; }
            }
            if (sum != shots) { free(rP); return hh_fail(s, HYQ_E_BACKEND, "hyq_hhl: COUNTS do not sum to the requested shots"); }
            if (np == 0) { free(rP); return hh_fail(s, HYQ_E_NUMERIC, "hyq_hhl: no shot survived post-selection in a basis setting"); }
            s->flags |= r->flags;
            npost_tot += (double)np;
            /* every system Pauli compatible with setting k (digits 0 = X, 1 = Y, 2 = Z per qubit) */
            for (i = 0; i < s->np4; ++i) {
                const uint64_t x = (uint64_t)i & qm, z = (uint64_t)i >> s->ns, sup = x | z;
                size_t kk = k; int32_t q, ok = 1; double acc = 0.0;
                for (q = 0; q < s->ns; ++q, kk /= 3) {
                    const int dg = (int)(kk % 3), xb = (int)((x >> q) & 1), zb = (int)((z >> q) & 1);
                    if (!xb && !zb) continue;
                    if ((xb && !zb && dg != 0) || (xb && zb && dg != 1) || (!xb && zb && dg != 2)) { ok = 0; break; }
                }
                if (!ok) continue;
                for (b = 0; b < s->d; ++b) acc += (hh_popc(sup & (uint64_t)b) & 1) ? -hist[b] : hist[b];
                num[i] += acc; den[i] += (double)np;
            }
        }
        s->psucc = npost_tot / ((double)s->nset * (double)shots);
        for (i = 0; i < s->np4; ++i) rP[i] = den[i] > 0.0 ? num[i] / den[i] : 0.0;
        rP[0] = 1.0;
    }
    s->awaiting = 0;
    rc = hh_finish(s, rP);
    free(rP);
    return rc;
}

static int hh_report(void *self, hyq_report *out) {
    hhl_t *s = (hhl_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    if (s->phase == HH_FAILED) return s->status;
    if (s->phase != HH_DONE) { snprintf(s->err, sizeof(s->err), "hyq_hhl: report before the solve completed"); return HYQ_E_ARG; }
    s->rep_buf.nvalues = 1 + 2 * s->d; s->rep_buf.values = s->vals;
    s->rep_buf.error = s->resid;
    s->rep_buf.problem_size = s->rep_buf.quantum_size = (uint64_t)s->d;
    s->rep_buf.converged = 1;
    s->rep_buf.flags = s->flags;
    *out = s->rep_buf;
    return HYQ_OK;
}

static const char *hh_error(void *self) { const hhl_t *s = (const hhl_t *)self; if (!s) return "hyq_hhl: NULL handle"; return s->err[0] ? s->err : "hyq_hhl: no error"; }

static void hh_destroy(void *self) {
    hhl_t *s = (hhl_t *)self;
    if (!s) return;
    free(s->ops); free(s->tops); free(s->tails); free(s->oterms); free(s->obs); free(s->items); free(s->vals);
    free(s);
}

void hyq_hhl_options_init(hyq_hhl_options *opts) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    opts->struct_size = sizeof(*opts);
    opts->clock_qubits = 4;
    opts->trotter_steps = 4;
    opts->evolution_time = 1.0;
    opts->inv_scale_c = 0.1;
    opts->shots = 0;
    opts->seed = 1;
}

hyq_alg *hyq_hhl_new(const hyq_observable *A_pauli, const hyq_circuit *b_prep, const hyq_hhl_options *opts) {
    hhl_t *s = NULL;
    hh_pc *A = NULL, *T;
    double *theta = NULL, *alpha = NULL, c0 = 0.0, nF;
    size_t i, nA, MT = 0, nb, nfw, N, k;
    int32_t ns, m;
    uint64_t qm, tag;
    hh_em e;
    if (!A_pauli || !b_prep || !opts) return NULL;
    if (opts->struct_size != sizeof(hyq_hhl_options)) return NULL;
    ns = b_prep->nqubits; m = opts->clock_qubits;
    if (ns < 1 || ns > 4 || m < 1 || m > 12 || opts->trotter_steps < 1) return NULL;
    if (!(opts->evolution_time > 0.0) || !isfinite(opts->evolution_time) || !(opts->inv_scale_c > 0.0) || !isfinite(opts->inv_scale_c)) return NULL;
    if (b_prep->nparams != 0 || (b_prep->nops > 0 && !b_prep->ops)) return NULL;
    if (A_pauli->nterms == 0 || !A_pauli->terms) return NULL;
    qm = (1ULL << ns) - 1ULL;
    for (i = 0; i < A_pauli->nterms; ++i)
        if (((A_pauli->terms[i].x | A_pauli->terms[i].z) & ~qm) != 0 || !isfinite(A_pauli->terms[i].coeff)) return NULL;
    for (i = 0; i < b_prep->nops; ++i) {
        const hyq_op *o = &b_prep->ops[i]; int a;
        if (o->gate < HYQ_H || o->gate > HYQ_PAULI_ROT || o->q[0] < 0 || o->q[0] >= ns) return NULL;
        if (hh_is2q(o->gate) && (o->q[1] < 0 || o->q[1] >= ns || o->q[1] == o->q[0])) return NULL;
        if (o->gate == HYQ_PAULI_ROT && (((o->x | o->z) & ~qm) != 0 || (o->x | o->z) == 0)) return NULL;
        for (a = 0; a < hh_nang(o->gate); ++a) if (o->a[a].param >= 0 || !isfinite(o->a[a].shift) || !isfinite(o->a[a].scale)) return NULL;
    }
    nb = b_prep->nops;

    s = (hhl_t *)calloc(1, sizeof(hhl_t));
    if (!s) return NULL;
    s->o = *opts; s->ns = ns; s->m = m; s->ntot = ns + m + 1; s->anc = ns + m;
    s->d = (size_t)1 << ns; s->np4 = s->d * s->d;
    for (s->nset = 1, i = 0; i < (size_t)ns; ++i) s->nset *= 3;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = hh_next; s->base.feed = hh_feed; s->base.report = hh_report; s->base.error = hh_error; s->base.destroy = hh_destroy;

    A = (hh_pc *)malloc(A_pauli->nterms * sizeof(hh_pc));
    if (!A) goto fail;
    for (i = 0; i < A_pauli->nterms; ++i) { A[i].x = A_pauli->terms[i].x; A[i].z = A_pauli->terms[i].z; A[i].c = A_pauli->terms[i].coeff; }
    nA = hh_merge(A, A_pauli->nterms);
    for (i = 0; i < nA; ++i) { if (!isfinite(A[i].c)) goto fail; if ((A[i].x | A[i].z) == 0) c0 = A[i].c; }
    T = A; /* non-identity terms follow the identity in the sorted list */
    if (nA > 0 && (A[0].x | A[0].z) == 0) { T = A + 1; MT = nA - 1; } else MT = nA;

    /* op budget (doubles: no overflow) */
    nF = (double)m + (double)opts->trotter_steps * (ldexp(1.0, m) - 1.0) * 2.0 * (double)MT + (c0 != 0.0 ? m : 0)
       + (double)(m / 2) + 2.5 * (double)m * (double)(m - 1) + (double)m;
    if ((double)nb + 2.0 * nF + ldexp(2.0, m) > HH_MAX_OPS) goto fail;

    /* reciprocal angles and Gray-ordered Walsh transform */
    N = (size_t)1 << m;
    theta = (double *)malloc(N * sizeof(double)); alpha = (double *)malloc(N * sizeof(double));
    if (!theta || !alpha) goto fail;
    theta[0] = 0.0;
    for (k = 1; k < N; ++k) {
        const double ks = (k <= N / 2) ? (double)k : (double)k - (double)N;
        /* r = C / lambda_k = C 2^m t0 / (2 pi k_s), formed on mantissas and exponents (no premature over/underflow) */
        int ec, et;
        const double mc = frexp(opts->inv_scale_c, &ec), mt = frexp(opts->evolution_time, &et);
        double r = ldexp((mc * mt) / (2.0 * HH_PI * ks), ec + et + m);
        if (isnan(r)) goto fail;
        if (r > 1.0) r = 1.0;
        if (r < -1.0) r = -1.0;
        theta[k] = 2.0 * asin(r);
    }
    for (i = 0; i < N; ++i) {
        const uint64_t g = (uint64_t)i ^ ((uint64_t)i >> 1);
        double acc = 0.0;
        for (k = 0; k < N; ++k) acc += (hh_popc((uint64_t)k & g) & 1) ? -theta[k] : theta[k];
        alpha[i] = acc / (double)N;
    }

    /* count, then emit: b_prep; F; UCR_Y; F^dagger */
    e.o = NULL; e.n = 0; e.bad = 0;
    hh_emit_qpe(&e, s, T, MT, c0);
    nfw = e.n;
    s->ops = (hyq_op *)malloc((nb + 2 * nfw + 2 * N) * sizeof(hyq_op));
    if (!s->ops) goto fail;
    if (nb) memcpy(s->ops, b_prep->ops, nb * sizeof(hyq_op));
    e.o = s->ops + nb; e.n = 0; e.bad = 0;
    hh_emit_qpe(&e, s, T, MT, c0);
    hh_emit_ucry(&e, s, alpha);
    for (i = 0; i < nfw; ++i) { /* exact adjoint of F */
        hyq_op o = s->ops[nb + nfw - 1 - i];
        if (o.gate == HYQ_RZ || o.gate == HYQ_PAULI_ROT || o.gate == HYQ_RY) o.a[0].shift = -o.a[0].shift;
        hh_put(&e, o);
    }
    if (e.bad) goto fail;
    tag = hh_mix((uint64_t)(uintptr_t)s ^ 0x4848UL ^ opts->seed);
    if (tag == 0 || tag > UINT64_MAX - (uint64_t)s->nset - 1) tag = 1; /* body + tails ids distinct, never 0 */
    s->body.id = tag; s->body.nqubits = s->ntot; s->body.nparams = 0; s->body.nops = nb + e.n; s->body.ops = s->ops;

    if (!opts->shots) {
        const size_t nobs = 2 * s->np4;
        s->oterms = (hyq_pauli *)malloc(nobs * sizeof(hyq_pauli));
        s->obs = (hyq_observable *)malloc(nobs * sizeof(hyq_observable));
        s->items = (hyq_item *)calloc(1, sizeof(hyq_item));
        if (!s->oterms || !s->obs || !s->items) goto fail;
        for (i = 0; i < s->np4; ++i) {
            const uint64_t x = (uint64_t)i & qm, z = (uint64_t)i >> ns;
            s->oterms[2 * i].x = x; s->oterms[2 * i].z = z; s->oterms[2 * i].coeff = 1.0;
            s->oterms[2 * i + 1].x = x; s->oterms[2 * i + 1].z = z | (1ULL << s->anc); s->oterms[2 * i + 1].coeff = 1.0;
        }
        for (i = 0; i < nobs; ++i) { s->obs[i].nterms = 1; s->obs[i].terms = &s->oterms[i]; }
        s->items[0].circuit = &s->body; s->items[0].theta = &s->dummy_theta; s->items[0].tail = NULL;
        s->items[0].kind = HYQ_AVERAGES; s->items[0].fold = 1; s->items[0].shots = 0;
        s->items[0].nobs = nobs; s->items[0].obs = s->obs;
        s->req.nitems = 1;
    } else {
        size_t nt = 0;
        s->tops = (hyq_op *)malloc(s->nset * 2 * (size_t)ns * sizeof(hyq_op));
        s->tails = (hyq_circuit *)calloc(s->nset, sizeof(hyq_circuit));
        s->items = (hyq_item *)calloc(s->nset, sizeof(hyq_item));
        if (!s->tops || !s->tails || !s->items) goto fail;
        for (k = 0; k < s->nset; ++k) {
            size_t kk = k, start = nt; int32_t q;
            for (q = 0; q < ns; ++q, kk /= 3) {
                const int dg = (int)(kk % 3);
                if (dg == 1) s->tops[nt++] = hh_op(HYQ_SDG, q, -1, 0.0);
                if (dg <= 1) s->tops[nt++] = hh_op(HYQ_H, q, -1, 0.0);
            }
            s->tails[k].id = tag + 1 + k; s->tails[k].nqubits = s->ntot; s->tails[k].nparams = 0;
            s->tails[k].nops = nt - start; s->tails[k].ops = s->tops + start;
            s->items[k].circuit = &s->body; s->items[k].theta = &s->dummy_theta;
            s->items[k].tail = nt > start ? &s->tails[k] : NULL;
            s->items[k].kind = HYQ_COUNTS; s->items[k].fold = 1; s->items[k].shots = opts->shots;
            s->items[k].nobs = 0; s->items[k].obs = NULL;
        }
        s->req.nitems = s->nset;
    }
    s->req.items = s->items;
    s->vals = (double *)calloc(1 + 2 * s->d, sizeof(double));
    if (!s->vals) goto fail;
    free(A); free(theta); free(alpha);
    s->phase = HH_SAMPLE;
    return &s->base;
fail:
    free(A); free(theta); free(alpha);
    hh_destroy(s);
    return NULL;
}
