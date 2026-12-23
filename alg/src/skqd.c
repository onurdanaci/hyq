/* alg/src/skqd.c - hyq_skqd: sample-based Krylov quantum diagonalization.

   One HYQ_COUNTS batch of K = krylov_dim items samples the Krylov states ref_prep, U ref_prep, ..., U^(K-1)
   ref_prep with U = (first-order Trotter of exp(-i H dt), trotter_steps slices; each Pauli factor is
   HYQ_PAULI_ROT with a[0] = 2 tau c_t because PAULI_ROT is exp(-i a/2 P)). Observed bitstrings that obey every
   (mask, popcount) rule (plus the reference determinant when ref_prep is a pure X / Z / RZ product) form S;
   H is projected exactly onto span{|b> : b in S} using P_(x,z)|b> = i^popc(x&z) (-1)^popc(z&b) |b ^ x>, giving
   H_S = A + iB. Its lowest eigenpair comes from cyclic Jacobi (|S| <= 64; real fast path when B == 0, otherwise
   the real block [[A, -B], [B, A]]) or from a seeded Lanczos with two-pass full reorthogonalization (|S| > 64).
   report.error is the exact full-space residual ||(H - E) Psi_S||_2. Pure C99, no mutable global state. */
#include "hyq/alg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SK_DENSE_MAX 64
#define SK_LANCZOS_MAX 80
#define SK_JACOBI_SWEEPS 60

static uint64_t sk_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static int sk_popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

enum { SK_SAMPLE, SK_DONE, SK_FAILED };

typedef struct {
    hyq_alg base; /* first */
    hyq_skqd_options o;
    int32_t nq;
    size_t M;                           /* non-identity terms */
    hyq_pauli *terms; double e_const;   /* solver copy: divided by hs (circuits use the caller's scale) */
    double hs;                          /* max |coefficient|: the subspace solve runs on H / hs (r006 re-audit S1/S2) */
    hyq_symmetry_rule *rules;
    int has_ref; uint64_t b_ref;
    hyq_op *ops; hyq_circuit *circ; double dummy_theta;
    hyq_item *items; hyq_request req; int awaiting; uint64_t req_counter;
    int phase, status; uint32_t flags;
    double e_skqd, resid; size_t nS;
    double vals[2]; hyq_report rep_buf;
    char err[256];
} skqd_t;

static int sk_fail(skqd_t *s, int code, const char *msg) {
    s->status = code; s->phase = SK_FAILED;
    snprintf(s->err, sizeof(s->err), "%s", msg);
    return code;
}

/* ------------------------------------------------------------------ numerics */
/* lowest eigenpair of a real symmetric n x n matrix (destroyed) by cyclic Jacobi; V is n x n scratch */
static double sk_jacobi_min(double *R, double *V, size_t n, double *vec) {
    size_t i, j, k, p, q, best = 0; int sw;
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) V[i * n + j] = i == j ? 1.0 : 0.0;
    for (sw = 0; sw < SK_JACOBI_SWEEPS; ++sw) {
        double off = 0.0, tot = 0.0, mx = 0.0;
        for (i = 0; i < n * n; ++i) mx = fmax(mx, fabs(R[i]));
        if (!(mx > 0.0)) break;
        for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) { const double u = R[i * n + j] / mx, t = u * u; tot += t; if (i != j) off += t; } /* squares of R / max|R|: no overflow / underflow */
        if (!(off > 1e-32 * tot)) break;
        for (p = 0; p < n; ++p) for (q = p + 1; q < n; ++q) {
            const double apq = R[p * n + q];
            double th, t, cs, sn;
            if (apq == 0.0) continue;
            th = (R[q * n + q] - R[p * n + p]) / (2.0 * apq);
            t = (th >= 0.0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
            cs = 1.0 / sqrt(t * t + 1.0); sn = t * cs;
            for (k = 0; k < n; ++k) { const double a = R[k * n + p], b = R[k * n + q]; R[k * n + p] = cs * a - sn * b; R[k * n + q] = sn * a + cs * b; }
            for (k = 0; k < n; ++k) { const double a = R[p * n + k], b = R[q * n + k]; R[p * n + k] = cs * a - sn * b; R[q * n + k] = sn * a + cs * b; }
            for (k = 0; k < n; ++k) { const double a = V[k * n + p], b = V[k * n + q]; V[k * n + p] = cs * a - sn * b; V[k * n + q] = sn * a + cs * b; }
        }
    }
    for (i = 1; i < n; ++i) if (R[i * n + i] < R[best * n + best]) best = i;
    if (vec) for (i = 0; i < n; ++i) vec[i] = V[i * n + best];
    return R[best * n + best];
}

static int sk_cmpu64(const void *a, const void *b) { const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x < y ? -1 : x > y; }
static long sk_find(const uint64_t *S, size_t n, uint64_t key) {
    size_t lo = 0, hi = n;
    while (lo < hi) { const size_t mid = lo + (hi - lo) / 2; if (S[mid] < key) lo = mid + 1; else hi = mid; }
    return (lo < n && S[lo] == key) ? (long)lo : -1;
}
/* phase of P_(x,z)|b> = i^nY (-1)^popc(z&b) |b^x> times coeff c: returns (re, im) */
static void sk_elem(const hyq_pauli *t, uint64_t b, double *re, double *im) {
    const int ny = sk_popc(t->x & t->z) & 3, sg = sk_popc(t->z & b) & 1;
    const double c = sg ? -t->coeff : t->coeff;
    switch (ny) { case 0: *re = c; *im = 0.0; break; case 1: *re = 0.0; *im = c; break; case 2: *re = -c; *im = 0.0; break; default: *re = 0.0; *im = -c; }
}
/* y = H_S x on the subspace (complex, split re / im) */
static void sk_apply(const skqd_t *s, const uint64_t *S, size_t n, const double *xr, const double *xi, double *yr, double *yi) {
    size_t j, t;
    for (j = 0; j < n; ++j) { yr[j] = s->e_const * xr[j]; yi[j] = s->e_const * xi[j]; }
    for (j = 0; j < n; ++j) {
        if (xr[j] == 0.0 && xi[j] == 0.0) continue;
        for (t = 0; t < s->M; ++t) {
            const long a = sk_find(S, n, S[j] ^ s->terms[t].x);
            double er, ei;
            if (a < 0) continue;
            sk_elem(&s->terms[t], S[j], &er, &ei);
            yr[a] += er * xr[j] - ei * xi[j];
            yi[a] += er * xi[j] + ei * xr[j];
        }
    }
}

typedef struct { uint64_t k; double re, im; } sk_ent;
static int sk_cmp_ent(const void *a, const void *b) { const uint64_t x = ((const sk_ent *)a)->k, y = ((const sk_ent *)b)->k; return x < y ? -1 : x > y; }

/* exact full-space residual ||(H - E) psi||_2 for psi supported on S */
static int sk_full_resid(const skqd_t *s, const uint64_t *S, size_t n, const double *pr, const double *pi, double E, double *out) {
    const size_t ne = n * (s->M + 1);
    sk_ent *e = (sk_ent *)malloc(ne * sizeof(sk_ent));
    size_t j, t, k = 0, i; double acc = 0.0, sc = 0.0;
    if (!e) return HYQ_E_MEMORY;
    for (j = 0; j < n; ++j) {
        e[k].k = S[j]; e[k].re = (s->e_const - E) * pr[j]; e[k].im = (s->e_const - E) * pi[j]; ++k;
        for (t = 0; t < s->M; ++t) {
            double er, ei;
            sk_elem(&s->terms[t], S[j], &er, &ei);
            e[k].k = S[j] ^ s->terms[t].x; e[k].re = er * pr[j] - ei * pi[j]; e[k].im = er * pi[j] + ei * pr[j]; ++k;
        }
    }
    qsort(e, k, sizeof(sk_ent), sk_cmp_ent);
    for (i = 0, j = 0; i < k; ++j) { /* aggregate equal keys in place: e[j] = sum over the run */
        double r = 0.0, m = 0.0; size_t j2 = i;
        while (j2 < k && e[j2].k == e[i].k) { r += e[j2].re; m += e[j2].im; ++j2; }
        e[j].re = r; e[j].im = m;
        sc = fmax(sc, fmax(fabs(r), fabs(m)));
        i = j2;
    }
    if (sc > 0.0) for (i = 0; i < j; ++i) { const double r = e[i].re / sc, m = e[i].im / sc; acc += r * r + m * m; } /* scaled 2-norm */
    free(e);
    *out = sc > 0.0 ? sc * sqrt(acc) : 0.0;
    return HYQ_OK;
}

/* lowest eigenpair of H_S; psi (re, im) unit-normalized */
static int sk_solve(skqd_t *s, const uint64_t *S, size_t n, double *E, double *pr, double *pi) {
    size_t i, j, t; int cplx = 0;
    for (t = 0; t < s->M; ++t) if (sk_popc(s->terms[t].x & s->terms[t].z) & 1) cplx = 1;
    if (n <= SK_DENSE_MAX) {
        const size_t d = cplx ? 2 * n : n;
        double *R = (double *)calloc(d * d, sizeof(double)), *V = (double *)malloc(d * d * sizeof(double)), *v = (double *)malloc(d * sizeof(double));
        double nr = 0.0;
        if (!R || !V || !v) { free(R); free(V); free(v); return HYQ_E_MEMORY; }
        for (j = 0; j < n; ++j) {
            R[j * d + j] += s->e_const; if (cplx) R[(n + j) * d + n + j] += s->e_const;
            for (t = 0; t < s->M; ++t) {
                const long a = sk_find(S, n, S[j] ^ s->terms[t].x);
                double er, ei;
                if (a < 0) continue;
                sk_elem(&s->terms[t], S[j], &er, &ei); /* H[a][j] = er + i ei */
                R[(size_t)a * d + j] += er;
                if (cplx) { R[(n + (size_t)a) * d + n + j] += er; R[(size_t)a * d + n + j] -= ei; R[(n + (size_t)a) * d + j] += ei; }
            }
        }
        *E = sk_jacobi_min(R, V, d, v);
        for (i = 0; i < n; ++i) { pr[i] = v[i]; pi[i] = cplx ? v[n + i] : 0.0; nr += pr[i] * pr[i] + pi[i] * pi[i]; }
        nr = sqrt(nr); for (i = 0; i < n; ++i) { pr[i] /= nr; pi[i] /= nr; }
        free(R); free(V); free(v);
        return HYQ_OK;
    }
    {   /* Lanczos with two-pass full reorthogonalization */
        const size_t m = n < SK_LANCZOS_MAX ? n : SK_LANCZOS_MAX;
        double *Qr = (double *)calloc(m * n, sizeof(double)), *Qi = (double *)calloc(m * n, sizeof(double));
        double *wr = (double *)malloc(n * sizeof(double)), *wi = (double *)malloc(n * sizeof(double));
        double *al = (double *)calloc(m, sizeof(double)), *be = (double *)calloc(m, sizeof(double));
        double *T = NULL, *TV = NULL, *y = NULL, nr = 0.0;
        size_t k, used = 0; int pass;
        if (!Qr || !Qi || !wr || !wi || !al || !be) goto lan_mem;
        for (i = 0; i < n; ++i) { Qr[i] = (double)(sk_mix(s->o.seed ^ 0x1A2C705ULL ^ (uint64_t)i) >> 11) / 9007199254740992.0 - 0.5; nr += Qr[i] * Qr[i]; }
        nr = sqrt(nr); for (i = 0; i < n; ++i) Qr[i] /= nr;
        for (k = 0; k < m; ++k) {
            double a = 0.0, b = 0.0, wn = 0.0;
            sk_apply(s, S, n, Qr + k * n, Qi + k * n, wr, wi);
            for (i = 0; i < n; ++i) wn += wr[i] * wr[i] + wi[i] * wi[i]; /* ||H q_k||^2 (H / hs has O(1) entries) */
            wn = sqrt(wn);
            for (i = 0; i < n; ++i) a += Qr[k * n + i] * wr[i] + Qi[k * n + i] * wi[i]; /* Re <q_k, w> (Hermitian => real) */
            al[k] = a; used = k + 1;
            for (pass = 0; pass < 2; ++pass) {
                size_t l;
                for (l = 0; l <= k; ++l) { /* w -= q_l <q_l, w> */
                    double cr = 0.0, ci = 0.0;
                    for (i = 0; i < n; ++i) { cr += Qr[l * n + i] * wr[i] + Qi[l * n + i] * wi[i]; ci += Qr[l * n + i] * wi[i] - Qi[l * n + i] * wr[i]; }
                    for (i = 0; i < n; ++i) { wr[i] -= cr * Qr[l * n + i] - ci * Qi[l * n + i]; wi[i] -= cr * Qi[l * n + i] + ci * Qr[l * n + i]; }
                }
            }
            for (i = 0; i < n; ++i) b += wr[i] * wr[i] + wi[i] * wi[i];
            b = sqrt(b);
            if (k + 1 == m || !(b > 1e-12 * wn)) break; /* invariant subspace (relative to ||H q_k||, no absolute floor) or full size */
            be[k] = b;
            for (i = 0; i < n; ++i) { Qr[(k + 1) * n + i] = wr[i] / b; Qi[(k + 1) * n + i] = wi[i] / b; }
        }
        T = (double *)calloc(used * used, sizeof(double)); TV = (double *)malloc(used * used * sizeof(double)); y = (double *)malloc(used * sizeof(double));
        if (!T || !TV || !y) goto lan_mem;
        for (k = 0; k < used; ++k) { T[k * used + k] = al[k]; if (k + 1 < used) { T[k * used + k + 1] = be[k]; T[(k + 1) * used + k] = be[k]; } }
        *E = sk_jacobi_min(T, TV, used, y);
        nr = 0.0;
        for (i = 0; i < n; ++i) {
            double r = 0.0, im = 0.0;
            for (k = 0; k < used; ++k) { r += y[k] * Qr[k * n + i]; im += y[k] * Qi[k * n + i]; }
            pr[i] = r; pi[i] = im; nr += r * r + im * im;
        }
        nr = sqrt(nr); for (i = 0; i < n; ++i) { pr[i] /= nr; pi[i] /= nr; }
        free(Qr); free(Qi); free(wr); free(wi); free(al); free(be); free(T); free(TV); free(y);
        return HYQ_OK;
    lan_mem:
        free(Qr); free(Qi); free(wr); free(wi); free(al); free(be); free(T); free(TV); free(y);
        return HYQ_E_MEMORY;
    }
}

/* ------------------------------------------------------------------ vtable */
static int sk_next(void *self, const hyq_request **out) {
    skqd_t *s = (skqd_t *)self;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == SK_FAILED) return s->status;
    if (s->phase == SK_DONE) return HYQ_DONE;
    if (!s->awaiting) { s->req.id = ++s->req_counter; s->awaiting = 1; }
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static int sk_rule_ok(const skqd_t *s, uint64_t b) {
    size_t r;
    for (r = 0; r < s->o.nsymmetries; ++r) if (sk_popc(b & s->rules[r].mask) != s->rules[r].popcount) return 0;
    return 1;
}

static int sk_feed(void *self, const hyq_reply *rep) {
    skqd_t *s = (skqd_t *)self; size_t k, j, tot = 0, n = 0; uint64_t *S; double *pr, *pi; int rc;
    if (s->phase == SK_FAILED) return s->status;
    if (!s->awaiting) return sk_fail(s, HYQ_E_ARG, "hyq_skqd: feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->req.nitems || (rep->nitems && !rep->results))
        return sk_fail(s, HYQ_E_ARG, "hyq_skqd: reply does not match the outstanding request");
    for (k = 0; k < rep->nitems; ++k) {
        const hyq_result *r = &rep->results[k];
        if (r->status < 0) {
            char b[96]; snprintf(b, sizeof(b), "hyq_skqd: backend item %lu failed with status %d", (unsigned long)k, (int)r->status);
            return sk_fail(s, r->status, b);
        }
        if (r->nkeys == 0 || !r->keys || !r->counts) return sk_fail(s, HYQ_E_BACKEND, "hyq_skqd: COUNTS result without keys / counts under shots > 0");
        if (r->nkeys > (size_t)-1 / 8 - tot - 1) return sk_fail(s, HYQ_E_MEMORY, "hyq_skqd: too many keys");
        {
            uint64_t sum = 0;
            for (j = 0; j < r->nkeys; ++j) {
                if ((r->keys[j] >> s->nq) != 0) return sk_fail(s, HYQ_E_BACKEND, "hyq_skqd: COUNTS key out of range (b >= 2^nqubits)");
                if (r->counts[j] > s->o.shots_per_step - sum) return sk_fail(s, HYQ_E_BACKEND, "hyq_skqd: COUNTS sum exceeds shots_per_step");
                sum += r->counts[j];
            }
            if (sum != s->o.shots_per_step) return sk_fail(s, HYQ_E_BACKEND, "hyq_skqd: COUNTS sum differs from shots_per_step");
        }
        tot += r->nkeys;
        s->flags |= r->flags;
    }
    s->awaiting = 0;
    S = (uint64_t *)malloc((tot + 1) * sizeof(uint64_t));
    if (!S) return sk_fail(s, HYQ_E_MEMORY, "hyq_skqd: out of memory");
    for (k = 0; k < rep->nitems; ++k)
        for (j = 0; j < rep->results[k].nkeys; ++j) {
            const uint64_t b = rep->results[k].keys[j];
            if (rep->results[k].counts[j] > 0 && sk_rule_ok(s, b)) S[n++] = b; /* keys validated above */
        }
    if (s->has_ref && sk_rule_ok(s, s->b_ref)) S[n++] = s->b_ref;
    qsort(S, n, sizeof(uint64_t), sk_cmpu64);
    for (j = 0, k = 0; j < n; ++j) if (k == 0 || S[k - 1] != S[j]) S[k++] = S[j];
    n = k;
    if (n == 0) { free(S); return sk_fail(s, HYQ_E_NUMERIC, "hyq_skqd: no sampled bitstring satisfies the symmetry rules (empty subspace S)"); }
    pr = (double *)malloc(n * sizeof(double)); pi = (double *)malloc(n * sizeof(double));
    if (!pr || !pi) { free(S); free(pr); free(pi); return sk_fail(s, HYQ_E_MEMORY, "hyq_skqd: out of memory"); }
    rc = sk_solve(s, S, n, &s->e_skqd, pr, pi);
    if (rc == HYQ_OK) rc = sk_full_resid(s, S, n, pr, pi, s->e_skqd, &s->resid);
    free(S); free(pr); free(pi);
    if (rc < 0) return sk_fail(s, rc, "hyq_skqd: out of memory in the subspace solve");
    s->e_skqd *= s->hs; s->resid *= s->hs; /* back from H / hs; overflow -> non-finite -> HYQ_E_NUMERIC below */
    if (!isfinite(s->e_skqd) || !isfinite(s->resid)) return sk_fail(s, HYQ_E_NUMERIC, "hyq_skqd: non-finite subspace eigenvalue");
    s->nS = n;
    s->phase = SK_DONE;
    return HYQ_OK;
}

static int sk_report(void *self, hyq_report *out) {
    skqd_t *s = (skqd_t *)self;
    if (!out) return HYQ_E_ARG;
    if (s->phase == SK_FAILED) return s->status;
    s->vals[0] = s->phase == SK_DONE ? s->e_skqd : NAN; s->vals[1] = (double)s->nS;
    s->rep_buf.nvalues = 2; s->rep_buf.values = s->vals;
    s->rep_buf.error = s->phase == SK_DONE ? s->resid : NAN;
    s->rep_buf.problem_size = s->rep_buf.quantum_size = 1ULL << s->nq;
    s->rep_buf.converged = s->phase == SK_DONE ? 1 : 0;
    s->rep_buf.flags = s->flags;
    *out = s->rep_buf;
    return HYQ_OK;
}

static const char *sk_error(void *self) { const skqd_t *s = (const skqd_t *)self; if (!s) return "hyq_skqd: NULL handle"; return s->err[0] ? s->err : "hyq_skqd: no error"; }

static void sk_destroy(void *self) {
    skqd_t *s = (skqd_t *)self;
    if (!s) return;
    free(s->terms); free(s->rules); free(s->ops); free(s->circ); free(s->items);
    free(s);
}

void hyq_skqd_options_init(hyq_skqd_options *opts) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    opts->struct_size = sizeof(*opts);
    opts->krylov_dim = 6;
    opts->trotter_steps = 2;
    opts->dt = 0.25;
    opts->shots_per_step = 1000;
    opts->nsymmetries = 0;
    opts->symmetries = NULL;
    opts->seed = 0;
}

static int sk_is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int sk_nang(int32_t g) { return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0; }

hyq_alg *hyq_skqd_new(const hyq_observable *H, const hyq_circuit *ref_prep, const hyq_skqd_options *opts) {
    skqd_t *s; size_t i, k, M = 0, nref, slice, total, K; int32_t nq; uint64_t qm; int det = 1;
    double tau;
    if (!H || !ref_prep || !opts) return NULL;
    if (opts->struct_size != sizeof(hyq_skqd_options)) return NULL;
    nq = ref_prep->nqubits;
    if (nq < 1 || nq > 63 || ref_prep->nparams != 0 || (ref_prep->nops > 0 && !ref_prep->ops)) return NULL;
    qm = (1ULL << nq) - 1ULL;
    if (H->nterms == 0 || !H->terms) return NULL;
    if (opts->krylov_dim < 1 || opts->trotter_steps < 1 || !(opts->dt > 0.0 && isfinite(opts->dt)) || opts->shots_per_step == 0) return NULL;
    if (opts->nsymmetries > 0 && !opts->symmetries) return NULL;
    for (i = 0; i < opts->nsymmetries; ++i) {
        const hyq_symmetry_rule *r = &opts->symmetries[i];
        if ((r->mask & ~qm) != 0 || r->popcount < 0 || r->popcount > sk_popc(r->mask)) return NULL;
    }
    for (i = 0; i < H->nterms; ++i) {
        if (((H->terms[i].x | H->terms[i].z) & ~qm) != 0 || !isfinite(H->terms[i].coeff)) return NULL;
        if ((H->terms[i].x | H->terms[i].z) != 0) ++M;
    }
    for (i = 0; i < ref_prep->nops; ++i) {
        const hyq_op *o = &ref_prep->ops[i]; int a;
        if (o->gate < HYQ_H || o->gate > HYQ_PAULI_ROT || o->q[0] < 0 || o->q[0] >= nq) return NULL;
        if (sk_is2q(o->gate) && (o->q[1] < 0 || o->q[1] >= nq || o->q[1] == o->q[0])) return NULL;
        if (o->gate == HYQ_PAULI_ROT && (((o->x | o->z) & ~qm) != 0 || (o->x | o->z) == 0)) return NULL;
        for (a = 0; a < sk_nang(o->gate); ++a) if (o->a[a].param >= 0 || !isfinite(o->a[a].shift) || !isfinite(o->a[a].scale)) return NULL; /* parameter-free */
        if (o->gate != HYQ_X && o->gate != HYQ_Z && o->gate != HYQ_RZ) det = 0;
    }
    K = (size_t)opts->krylov_dim;
    nref = ref_prep->nops; slice = M;
    if ((double)K * (double)K * (double)opts->trotter_steps * (double)(slice ? slice : 1) > 1e9) return NULL; /* op storage cap */

    s = (skqd_t *)calloc(1, sizeof(skqd_t));
    if (!s) return NULL;
    s->o = *opts; s->nq = nq; s->M = M;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = sk_next; s->base.feed = sk_feed; s->base.report = sk_report; s->base.error = sk_error; s->base.destroy = sk_destroy;
    s->terms = (hyq_pauli *)malloc((M ? M : 1) * sizeof(hyq_pauli));
    s->rules = (hyq_symmetry_rule *)malloc((opts->nsymmetries ? opts->nsymmetries : 1) * sizeof(hyq_symmetry_rule));
    if (!s->terms || !s->rules) { sk_destroy(s); return NULL; }
    if (opts->nsymmetries) memcpy(s->rules, opts->symmetries, opts->nsymmetries * sizeof(hyq_symmetry_rule));
    s->o.symmetries = s->rules;
    for (i = 0, k = 0; i < H->nterms; ++i) {
        if ((H->terms[i].x | H->terms[i].z) == 0) s->e_const += H->terms[i].coeff;
        else s->terms[k++] = H->terms[i];
    }
    if (!isfinite(s->e_const)) { sk_destroy(s); return NULL; }
    if (det) {
        s->has_ref = 1; s->b_ref = 0;
        for (i = 0; i < ref_prep->nops; ++i) if (ref_prep->ops[i].gate == HYQ_X) s->b_ref ^= 1ULL << ref_prep->ops[i].q[0];
    }
    /* Krylov circuits: item k = ref_prep then k * trotter_steps slices; all K share one op array (prefixes) */
    tau = opts->dt / (double)opts->trotter_steps;
    total = nref + (K - 1) * (size_t)opts->trotter_steps * slice;
    s->ops = (hyq_op *)malloc((total ? total : 1) * sizeof(hyq_op));
    s->circ = (hyq_circuit *)calloc(K, sizeof(hyq_circuit));
    s->items = (hyq_item *)calloc(K, sizeof(hyq_item));
    if (!s->ops || !s->circ || !s->items) { sk_destroy(s); return NULL; }
    if (nref) memcpy(s->ops, ref_prep->ops, nref * sizeof(hyq_op));
    for (i = nref; i < total; ++i) {
        const hyq_pauli *t = &s->terms[(i - nref) % slice]; hyq_op *o = &s->ops[i]; int a;
        memset(o, 0, sizeof(*o));
        o->gate = HYQ_PAULI_ROT; o->x = t->x; o->z = t->z;
        for (a = 0; a < 3; ++a) o->a[a].param = -1;
        o->a[0].scale = 0.0; o->a[0].shift = 2.0 * tau * t->coeff; /* exp(-i tau c P) = PAULI_ROT(2 tau c) */
        if (!isfinite(o->a[0].shift)) { sk_destroy(s); return NULL; } /* 2 tau c overflows binary64 (r006 re-audit S4) */
    }
    /* the subspace solve runs on H / hs with hs = max |c| (all entries O(1)): scale-free Jacobi / Lanczos / residual */
    s->hs = fabs(s->e_const);
    for (i = 0; i < M; ++i) s->hs = fmax(s->hs, fabs(s->terms[i].coeff));
    if (!(s->hs > 0.0)) s->hs = 1.0;
    for (i = 0; i < M; ++i) s->terms[i].coeff /= s->hs;
    s->e_const /= s->hs;
    for (k = 0; k < K; ++k) {
        hyq_item *I = &s->items[k];
        s->circ[k].id = sk_mix((uint64_t)(uintptr_t)s ^ 0x5Cd0ULL ^ opts->seed) + k; if (!s->circ[k].id) s->circ[k].id = 1;
        s->circ[k].nqubits = nq; s->circ[k].nparams = 0;
        s->circ[k].nops = nref + k * (size_t)opts->trotter_steps * slice; s->circ[k].ops = s->ops;
        I->circuit = &s->circ[k]; I->theta = &s->dummy_theta; I->tail = NULL; I->kind = HYQ_COUNTS; I->fold = 1;
        I->shots = opts->shots_per_step; I->nobs = 0; I->obs = NULL;
    }
    s->req.nitems = K; s->req.items = s->items;
    s->phase = SK_SAMPLE;
    return &s->base;
}
