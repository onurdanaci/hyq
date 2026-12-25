/* alg/src/qkernel_ext.c - hyq_qkernel_ext: six quantum-kernel modes on any feature map, one request, with the
   hardened hyq_qkernel Gram post-processing (PSD clip, kernel ridge regression, dual SMO SVM; qk_internal.h).

   ADJOINT          U(x_j) then U^dagger(x_i) (params 2 nf, theta = [x_j, x_i]); K = clamp(p_0)^copies with p_0 the
                    |0><0| projector average (n <= 10, shots = 0: 2^-n sum_S Z_S), the COUNTS key-0 frequency
                    (shots > 0), or |<psi_i|psi_j>|^2 from one EXACT_STATE item per sample (n > 10, shots = 0).
   DESTRUCTIVE_SWAP hyq_prim_destructive_swap_new(U, U) on 2n qubits, theta = [x_i, x_j]; Tr(rho_i rho_j) from the
                    4^n-term diagonal parity observable prod_q (1 + Z_q + Z_{n+q} - Z_q Z_{n+q})/2 (shots = 0, n <= 6)
                    or the COUNTS parity (shots > 0). normalize_diagonal adds N items (x_i, x_i): K_ij / sqrt(P_i P_j).
   SWAP_TEST        hyq_prim_swap_test_new(U, U), <Z_{2n}> = Tr(rho_i rho_j).
   PQK_EXACT        3 AVERAGES items per sample (tails H / SDG;H / none, observables Z_q): Bloch vectors r_q;
                    K = exp(-gamma sum_q ||rho_q - rho'_q||_F^2) = exp(-gamma/2 sum_q |r_q - r'_q|^2).
   PQK_SHADOW       S keyed local-Clifford settings (hyq_shadow_sample_bases(n, S, seed)) shared by all samples,
                    N S adjacent COUNTS items (shots = shadow_reps); per sample hyq_shadow_from_counts then the MoM
                    1-RDM (rdm_order 1) or every 2-RDM rho_{qr}, q < r (rdm_order 2); K = exp(-gamma sum ||.||_F^2).
   HELSTROM         hyq_prim_multicopy_swap_new(U, U, n_c) per (test, train) pair, theta = [x_m, x~]:
                    f(x~) = sum_m w_m y_m <Z_anc> = sum_m w_m y_m |<phi(x_m)|phi(x~)>|^(2 n_c).
   K_ii = 1 except DESTRUCTIVE_SWAP with normalize_diagonal (measured, then 1 after normalization).
   Pure C99, no mutable global state; circuit and tail ids are content hashes (no heap address). */
#include "hyq/ansatz.h"
#include "qk_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { QX_SAMPLE, QX_DONE, QX_FAILED };

typedef struct {
    hyq_alg base; /* first: base.self == this */
    hyq_qkernel_ext_options o;
    size_t N, nf, M, nout, nq, width;
    double *X, *y, *w;
    hyq_owned_circuit *oc;           /* the circuit every item runs (except tails) */
    hyq_owned_circuit *fmc;          /* owned copy of the feature map: bound-angle check (Trap #48) */
    int angles_ok;
    hyq_op *tops; hyq_circuit *tails; size_t ntails;
    hyq_pauli *oterms; hyq_observable *obs; size_t nobs;
    hyq_item *items; size_t nitems; hyq_request req; double *thetas;
    size_t *pi, *pj, npair, ndiag;
    int32_t ikind;                   /* HYQ_AVERAGES / HYQ_COUNTS / HYQ_EXACT_STATE */
    uint8_t *bases;
    double *K, *vals; size_t nvals; double err;
    int awaiting, conv, phase, status;
    uint32_t flags;
    uint64_t req_counter, tag;
    hyq_report rep_buf;
    char err_s[256];
} qx_t;

static uint64_t qx_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static uint64_t qx_h64(uint64_t h, uint64_t v) { return qx_mix(h ^ qx_mix(v)); }
static uint64_t qx_clamp(uint64_t h) { return h == 0 ? 1 : (h > UINT64_MAX - 3 ? UINT64_MAX - 3 : h); }

static int qx_fail(qx_t *s, int code, const char *msg) {
    s->phase = QX_FAILED; s->status = code;
    snprintf(s->err_s, sizeof(s->err_s), "hyq_qkernel_ext: %s", msg);
    return code;
}

/* ------------------------------------------------------------------ finish (Gram tasks) */
static double qx_dec(const double *a, const double *y, const double *Krow, size_t M, double b) {
    double f = 0.0; size_t m;
    for (m = 0; m < M; ++m) { const double c = y ? a[m] * y[m] : a[m]; const double t = c * Krow[m]; f += t; }
    return f + b;
}
static int qx_finish(qx_t *s) {
    const size_t N = s->N, M = s->M, nout = s->nout, off = (M < N) ? M : 0;
    const int32_t task = s->o.task_kind;
    size_t i, m;
    int rc;
    if (s->o.mode == HYQ_QKERNEL_EXT_HELSTROM) {
        /* values already written by feed */
    } else if (task == HYQ_KERNEL_TASK_GRAM_ONLY) {
        double lmin = 0.0;
        rc = hyq__qk_psd(s->K, N, N, s->o.clip_psd, &lmin);
        if (rc < 0) return qx_fail(s, rc, rc == HYQ_E_MEMORY ? "out of memory" : "non-finite Gram matrix");
        memcpy(s->vals, s->K, N * N * sizeof(double));
        if (!isfinite(lmin)) return qx_fail(s, HYQ_E_NUMERIC, "non-finite Gram eigenvalue");
        s->err = lmin < 0.0 ? -lmin : 0.0;
    } else {
        double *a = (double *)calloc(2 * M, sizeof(double)), *ys, b = 0.0, acc = 0.0, lmin, ymax = 1.0, rmax = 0.0;
        if (!a) return qx_fail(s, HYQ_E_MEMORY, "out of memory");
        ys = a + M;
        if (s->o.clip_psd) {
            rc = hyq__qk_psd(s->K, N, M, 1, &lmin);
            if (rc < 0) { free(a); return qx_fail(s, rc, "non-finite Gram matrix"); }
        }
        if (task == HYQ_KERNEL_TASK_KRR) {
            ymax = 0.0;
            for (m = 0; m < M; ++m) if (fabs(s->y[m]) > ymax) ymax = fabs(s->y[m]);
            if (ymax > 0.0) { for (m = 0; m < M; ++m) ys[m] = s->y[m] / ymax; rc = hyq__qk_ridge(s->K, N, M, s->o.reg_lambda, ys, a); }
            else rc = HYQ_OK;
        } else rc = hyq__qk_smo(s->K, N, M, s->y, 0.5 / s->o.reg_lambda, a, &b, &s->conv);
        if (rc < 0) { free(a); return qx_fail(s, rc, rc == HYQ_E_MEMORY ? "out of memory" : "singular kernel system"); }
        for (i = 0; i < nout; ++i) {
            const double f = qx_dec(a, task == HYQ_KERNEL_TASK_SVM ? s->y : NULL, s->K + (off + i) * N, M, b);
            s->vals[i] = task == HYQ_KERNEL_TASK_KRR ? f * ymax : f;
        }
        for (i = 0; i < M; ++i) {
            const double f = qx_dec(a, task == HYQ_KERNEL_TASK_SVM ? s->y : NULL, s->K + i * N, M, b);
            if (task == HYQ_KERNEL_TASK_KRR) { ys[i] = f - ys[i]; if (!(fabs(ys[i]) <= rmax)) rmax = fabs(ys[i]); }
            else acc += (f * s->y[i] > 0.0) ? 0.0 : 1.0;
        }
        if (task == HYQ_KERNEL_TASK_KRR) {
            if (rmax > 0.0 && isfinite(rmax)) { for (i = 0; i < M; ++i) { const double r = ys[i] / rmax; acc += r * r; } s->err = ymax * (rmax * sqrt(acc / (double)M)); }
            else s->err = (rmax == 0.0) ? 0.0 : rmax;
        } else s->err = acc / (double)M;
        free(a);
    }
    for (i = 0; i < s->nvals; ++i) if (!isfinite(s->vals[i])) return qx_fail(s, HYQ_E_NUMERIC, "non-finite output");
    if (!isfinite(s->err)) return qx_fail(s, HYQ_E_NUMERIC, "non-finite error estimate");
    s->phase = QX_DONE;
    return HYQ_DONE;
}

/* ------------------------------------------------------------------ vtable */
/* Trap #48: every bound angle scale * theta[param] + shift of the feature map must be finite for every row
   (finite X can still overflow, e.g. 2 * 1e308 -> +Inf). Every item circuit (adjoint, SWAP, multicopy) is
   built from the feature-map ops with params re-indexed and the angle negated at most, so checking the
   feature map against all N rows covers every item. */
static int qx_angles_ok(const qx_t *s) {
    const hyq_circuit *c = hyq_owned_circuit_get(s->fmc);
    size_t i, g;
    int a;
    for (i = 0; i < s->N; ++i) {
        const double *th = s->X + i * s->nf;
        for (g = 0; g < c->nops; ++g) for (a = 0; a < 3; ++a) {
            const hyq_angle *an = &c->ops[g].a[a];
            const double v = (an->param >= 0 ? an->scale * th[an->param] : 0.0) + an->shift;
            if (!isfinite(v)) return 0;
        }
    }
    return 1;
}
static int qx_next(void *self, const hyq_request **out) {
    qx_t *s = (qx_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == QX_FAILED) return s->status;
    if (s->phase == QX_DONE) return HYQ_DONE;
    if (!s->angles_ok) {
        if (!qx_angles_ok(s)) return qx_fail(s, HYQ_E_NUMERIC, "non-finite bound gate angle (scale * theta + shift overflows)");
        s->angles_ok = 1;
    }
    if (s->nitems == 0) { const int rc = qx_finish(s); return rc < 0 ? rc : HYQ_DONE; }
    if (!s->awaiting) { s->req.id = qx_clamp(qx_h64(s->tag ^ 0x0E77ULL, ++s->req_counter)); s->awaiting = 1; }
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static int qx_check_item(qx_t *s, const hyq_result *r, const hyq_item *it) {
    size_t i;
    if (s->ikind == HYQ_COUNTS) {
        uint64_t sum = 0;
        if (r->nkeys == 0 || !r->keys || !r->counts) return qx_fail(s, HYQ_E_BACKEND, "COUNTS result without keys / counts");
        for (i = 0; i < r->nkeys; ++i) {
            if (s->width < 64 && (r->keys[i] >> s->width) != 0) return qx_fail(s, HYQ_E_BACKEND, "COUNTS key outside the register");
            if (i > 0 && r->keys[i] <= r->keys[i - 1]) return qx_fail(s, HYQ_E_BACKEND, "COUNTS keys not strictly ascending");
            if (r->counts[i] > it->shots - sum) return qx_fail(s, HYQ_E_BACKEND, "COUNTS exceed the requested shots");
            sum += r->counts[i];
        }
        if (sum != it->shots) return qx_fail(s, HYQ_E_BACKEND, "COUNTS do not sum to the requested shots");
    } else if (s->ikind == HYQ_AVERAGES) {
        if (!r->mean) return qx_fail(s, HYQ_E_BACKEND, "AVERAGES result without means");
        for (i = 0; i < it->nobs; ++i) if (!isfinite(r->mean[i])) return qx_fail(s, HYQ_E_NUMERIC, "non-finite expectation value");
        if (r->var) for (i = 0; i < it->nobs; ++i) if (!isfinite(r->var[i]) || r->var[i] < 0.0) return qx_fail(s, HYQ_E_NUMERIC, "negative or non-finite variance");
    } else {
        const size_t D = (size_t)1 << s->nq;
        if (!r->state) return qx_fail(s, HYQ_E_BACKEND, "EXACT_STATE result without a state");
        for (i = 0; i < 2 * D; ++i) if (!isfinite(r->state[i])) return qx_fail(s, HYQ_E_NUMERIC, "non-finite state amplitude");
    }
    return 0;
}

/* Trap #34 (port of qkernel.c fidelity guard): only for an exact noiseless reply (shots_per_entry == 0 and
   HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS on the item) is the overlap clamped to [0, 1] and snapped to 1 for
   identical rows, so SMO / ridge never fit an O(eps) residue along a null direction. Sampled or noisy
   replies are the measurement and pass through untouched (Honesty Rule #1). */
static int qx_exact(const qx_t *s, uint32_t flags) {
    return s->o.shots_per_entry == 0 && (flags & (HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS)) == (HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS);
}
static int qx_same_rows(const qx_t *s, size_t i, size_t j) {
    const double *xi = s->X + i * s->nf, *xj = s->X + j * s->nf;
    size_t f;
    for (f = 0; f < s->nf && xi[f] == xj[f]; ++f) {}
    return f == s->nf;
}
static double qx_exact_fix(const qx_t *s, double v, size_t i, size_t j) {
    v = v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v;
    return qx_same_rows(s, i, j) ? 1.0 : v;
}

static double qx_p0(const qx_t *s, const hyq_result *r, uint64_t shots) {
    size_t i; double p = 0.0;
    if (s->ikind == HYQ_COUNTS) { for (i = 0; i < r->nkeys; ++i) if (r->keys[i] == 0) p += (double)r->counts[i]; return p / (double)shots; }
    return r->mean[0];
}

/* Bloch features or 2-RDMs per sample for PQK_SHADOW; feat [N * fdim] */
static int qx_shadow_features(qx_t *s, const hyq_reply *rep, double *feat, size_t fdim) {
    const size_t S = s->o.n_snapshots, n = s->nq;
    size_t i, k, nk;
    size_t *rp = (size_t *)malloc((S + 1) * sizeof(size_t));
    uint64_t *keys = NULL, *cnt = NULL;
    hyq_shadow_est_options eo;
    int rc = 0;
    if (!rp) return qx_fail(s, HYQ_E_MEMORY, "out of memory");
    hyq_shadow_est_options_init(&eo);
    eo.mom_k = s->o.mom_k;
    for (i = 0; i < s->N && !rc; ++i) {
        hyq_shadow_data *d = NULL;
        rp[0] = 0;
        for (k = 0; k < S; ++k) rp[k + 1] = rp[k] + rep->results[i * S + k].nkeys;
        nk = rp[S];
        free(keys); free(cnt);
        keys = (uint64_t *)malloc(nk * sizeof(uint64_t)); cnt = (uint64_t *)malloc(nk * sizeof(uint64_t));
        if (!keys || !cnt) { rc = qx_fail(s, HYQ_E_MEMORY, "out of memory"); break; }
        for (k = 0; k < S; ++k) {
            const hyq_result *r = &rep->results[i * S + k];
            memcpy(keys + rp[k], r->keys, r->nkeys * sizeof(uint64_t));
            memcpy(cnt + rp[k], r->counts, r->nkeys * sizeof(uint64_t));
        }
        rc = hyq_shadow_from_counts((int32_t)n, S, s->o.shadow_reps, s->bases, rp, keys, cnt, 0, &d);
        if (rc < 0) { rc = qx_fail(s, rc, "shadow ingestion failed"); break; }
        if (s->o.rdm_order == 1) {
            rc = hyq_shadow_1rdm(d, &eo, feat + i * fdim, NULL);
        } else {
            size_t q, r2, pidx = 0;
            for (q = 0; q < n && rc >= 0; ++q) for (r2 = q + 1; r2 < n && rc >= 0; ++r2, ++pidx) {
                const int32_t qs[2] = {(int32_t)q, (int32_t)r2};
                rc = hyq_shadow_krdm(d, qs, 2, 0, &eo, feat + i * fdim + pidx * 32);
            }
        }
        hyq_shadow_data_destroy(d);
        if (rc < 0) { rc = qx_fail(s, rc, "shadow estimate failed"); break; }
        rc = 0;
    }
    free(rp); free(keys); free(cnt);
    return rc;
}

static int qx_feed(void *self, const hyq_reply *rep) {
    qx_t *s = (qx_t *)self;
    size_t k, i, j;
    const int32_t mode = s ? s->o.mode : 0;
    if (!s) return HYQ_E_ARG;
    if (s->phase == QX_FAILED) return s->status;
    if (!s->awaiting) return qx_fail(s, HYQ_E_ARG, "feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->req.nitems || (rep->nitems && !rep->results))
        return qx_fail(s, HYQ_E_BACKEND, "reply does not match the outstanding request");
    for (k = 0; k < rep->nitems; ++k) if (rep->results[k].status < 0) { /* Trap #20: status before payload */
        char b[96]; snprintf(b, sizeof(b), "backend item %lu failed with status %d", (unsigned long)k, (int)rep->results[k].status);
        return qx_fail(s, rep->results[k].status, b);
    }
    for (k = 0; k < rep->nitems; ++k) { if (qx_check_item(s, &rep->results[k], &s->items[k]) < 0) return s->status; s->flags |= rep->results[k].flags; }
    s->awaiting = 0;
    if (mode != HYQ_QKERNEL_EXT_HELSTROM) for (i = 0; i < s->N; ++i) for (j = 0; j < s->N; ++j) s->K[i * s->N + j] = i == j ? 1.0 : 0.0;
    if (mode == HYQ_QKERNEL_EXT_ADJOINT && s->ikind == HYQ_EXACT_STATE) {
        const size_t D = (size_t)1 << s->nq;
        for (k = 0; k < s->npair; ++k) {
            const double *a = rep->results[s->pi[k]].state, *b = rep->results[s->pj[k]].state;
            double re = 0.0, im = 0.0, p;
            for (i = 0; i < D; ++i) { re += a[2 * i] * b[2 * i] + a[2 * i + 1] * b[2 * i + 1]; im += a[2 * i] * b[2 * i + 1] - a[2 * i + 1] * b[2 * i]; }
            p = re * re + im * im; p = p > 1.0 ? 1.0 : p;
            p = pow(p, (double)s->o.fidelity_copies);
            if (qx_exact(s, rep->results[s->pi[k]].flags & rep->results[s->pj[k]].flags)) p = qx_exact_fix(s, p, s->pi[k], s->pj[k]);
            s->K[s->pi[k] * s->N + s->pj[k]] = s->K[s->pj[k] * s->N + s->pi[k]] = p;
        }
    } else if (mode == HYQ_QKERNEL_EXT_ADJOINT || mode == HYQ_QKERNEL_EXT_SWAP_TEST || mode == HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP) {
        double *diag = NULL;
        if (s->ndiag) {
            diag = (double *)malloc(s->N * sizeof(double));
            if (!diag) return qx_fail(s, HYQ_E_MEMORY, "out of memory");
        }
        for (k = 0; k < s->npair + s->ndiag; ++k) {
            const hyq_result *r = &rep->results[k];
            double v;
            if (mode == HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP && s->ikind == HYQ_COUNTS) {
                double var;
                const int rc = hyq_prim_destructive_swap_parity((int32_t)s->nq, r->nkeys, r->keys, r->counts, &v, &var);
                if (rc < 0) { free(diag); return qx_fail(s, HYQ_E_BACKEND, "destructive SWAP histogram rejected"); }
            } else v = qx_p0(s, r, s->items[k].shots);
            if (mode == HYQ_QKERNEL_EXT_ADJOINT) { v = v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v; v = pow(v, (double)s->o.fidelity_copies); }
            if (k < s->npair && !s->ndiag && qx_exact(s, r->flags)) v = qx_exact_fix(s, v, s->pi[k], s->pj[k]);
            if (k < s->npair) s->K[s->pi[k] * s->N + s->pj[k]] = s->K[s->pj[k] * s->N + s->pi[k]] = v;
            else diag[k - s->npair] = v;
        }
        if (s->ndiag) {
            for (i = 0; i < s->N; ++i) if (!(diag[i] > 0.0)) { free(diag); return qx_fail(s, HYQ_E_NUMERIC, "non-positive purity estimate on the diagonal"); }
            for (i = 0; i < s->N; ++i) for (j = 0; j < s->N; ++j)
                s->K[i * s->N + j] = i == j ? 1.0 : s->K[i * s->N + j] / (sqrt(diag[i]) * sqrt(diag[j])); /* NB-01: no diag product underflow */
            for (k = 0; k < s->npair; ++k) if (qx_exact(s, rep->results[k].flags & rep->results[s->npair + s->pi[k]].flags & rep->results[s->npair + s->pj[k]].flags)) {
                const double v = qx_exact_fix(s, s->K[s->pi[k] * s->N + s->pj[k]], s->pi[k], s->pj[k]); /* Cauchy-Schwarz: <= 1 */
                s->K[s->pi[k] * s->N + s->pj[k]] = s->K[s->pj[k] * s->N + s->pi[k]] = v;
            }
            free(diag);
        }
    } else if (mode == HYQ_QKERNEL_EXT_PQK_EXACT || mode == HYQ_QKERNEL_EXT_PQK_SHADOW) {
        const size_t n = s->nq;
        const size_t fdim = (mode == HYQ_QKERNEL_EXT_PQK_EXACT || s->o.rdm_order == 1) ? 3 * n : 32 * (n * (n - 1) / 2);
        double *feat = (double *)malloc(((s->N * fdim) > 0 ? s->N * fdim : 1) * sizeof(double));
        if (!feat) return qx_fail(s, HYQ_E_MEMORY, "out of memory");
        if (mode == HYQ_QKERNEL_EXT_PQK_EXACT) {
            for (i = 0; i < s->N; ++i) for (k = 0; k < 3; ++k) for (j = 0; j < n; ++j) feat[i * fdim + 3 * j + k] = rep->results[3 * i + k].mean[j];
        } else if (qx_shadow_features(s, rep, feat, fdim) < 0) { free(feat); return s->status; }
        for (i = 0; i < s->N; ++i) for (j = i + 1; j < s->N; ++j) {
            double d2 = 0.0; size_t f;
            for (f = 0; f < fdim; ++f) { const double dv = feat[i * fdim + f] - feat[j * fdim + f]; d2 += dv * dv; }
            if (fdim == 3 * n) d2 *= 0.5; /* ||rho_q - rho'_q||_F^2 = |r_q - r'_q|^2 / 2 */
            s->K[i * s->N + j] = s->K[j * s->N + i] = exp(-s->o.rbf_gamma * d2);
        }
        free(feat);
    } else { /* HELSTROM: item (test t, train m) at t * M + m */
        double emax = 0.0;
        for (i = 0; i < s->nout; ++i) {
            double f = 0.0, v2 = 0.0;
            for (k = 0; k < s->M; ++k) {
                const hyq_result *r = &rep->results[i * s->M + k];
                const double c = s->w[k] * s->y[k];
                f += c * r->mean[0];
                if (s->o.shots_per_entry) {
                    const double q = 1.0 - r->mean[0] * r->mean[0];
                    const double var = r->var ? r->var[0] : (q > 0.0 ? q : 0.0) / (double)s->o.shots_per_entry;
                    v2 += c * c * var;
                }
            }
            s->vals[i] = f;
            if (sqrt(v2) > emax) emax = sqrt(v2);
        }
        s->err = emax;
    }
    return qx_finish(s);
}

static int qx_report(void *self, hyq_report *out) {
    qx_t *s = (qx_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    if (s->phase == QX_FAILED) return s->status;
    if (s->phase != QX_DONE) return HYQ_E_ARG;
    s->rep_buf.nvalues = s->nvals; s->rep_buf.values = s->vals;
    s->rep_buf.error = s->err;
    s->rep_buf.problem_size = (uint64_t)s->N; s->rep_buf.quantum_size = (uint64_t)s->width;
    s->rep_buf.converged = s->conv;
    s->rep_buf.flags = s->flags;
    *out = s->rep_buf;
    return HYQ_OK;
}
static const char *qx_error(void *self) { const qx_t *s = (const qx_t *)self; if (!s) return "hyq_qkernel_ext: NULL handle"; return s->err_s[0] ? s->err_s : "hyq_qkernel_ext: no error"; }
static void qx_destroy(void *self) {
    qx_t *s = (qx_t *)self;
    if (!s) return;
    hyq_owned_circuit_destroy(s->oc); hyq_owned_circuit_destroy(s->fmc);
    free(s->X); free(s->y); free(s->w); free(s->tops); free(s->tails); free(s->oterms); free(s->obs); free(s->items);
    free(s->thetas); free(s->pi); free(s->pj); free(s->bases); free(s->K); free(s->vals);
    free(s);
}

void hyq_qkernel_ext_options_init(hyq_qkernel_ext_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->mode = HYQ_QKERNEL_EXT_ADJOINT; o->task_kind = HYQ_KERNEL_TASK_GRAM_ONLY;
    o->normalize_diagonal = 0; o->clip_psd = 1; o->fidelity_copies = 1; o->rdm_order = 1; o->mom_k = 1;
    o->rbf_gamma = 1.0; o->reg_lambda = 1e-3; o->sample_weights = NULL; o->shots_per_entry = 0;
    o->n_snapshots = 1000; o->shadow_reps = 1; o->n_train = 0; o->seed = 1;
}

/* ------------------------------------------------------------------ construction */
static hyq_op qx_op(int32_t g, int32_t q) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q; o.q[1] = -1;
    for (a = 0; a < 3; ++a) { o.a[a].param = -1; o.a[a].scale = 0.0; o.a[a].shift = 0.0; }
    return o;
}

/* U(x_j) then U^dagger(x_i) as one owned circuit with 2 nf params */
static int qx_adjoint_circuit(const hyq_circuit *fm, hyq_owned_circuit **out) {
    hyq_owned_circuit *adj = NULL;
    const hyq_circuit *A;
    hyq_circuit c;
    hyq_op *ops;
    size_t i;
    int rc = hyq_prim_adjoint_new(fm, &adj), a;
    if (rc < 0) return rc;
    A = hyq_owned_circuit_get(adj);
    ops = (hyq_op *)malloc((fm->nops + A->nops + 1) * sizeof(hyq_op));
    if (!ops) { hyq_owned_circuit_destroy(adj); return HYQ_E_MEMORY; }
    if (fm->nops) memcpy(ops, fm->ops, fm->nops * sizeof(hyq_op));
    for (i = 0; i < A->nops; ++i) {
        hyq_op o = A->ops[i];
        for (a = 0; a < 3; ++a) if (o.a[a].param >= 0) o.a[a].param += fm->nparams;
        ops[fm->nops + i] = o;
    }
    c.id = 1; c.nqubits = fm->nqubits; c.nparams = 2 * fm->nparams; c.nops = fm->nops + A->nops; c.ops = ops;
    rc = hyq_owned_circuit_new(&c, out);
    free(ops); hyq_owned_circuit_destroy(adj);
    return rc;
}

hyq_alg *hyq_qkernel_ext_new(const hyq_circuit *fm, const double *X, size_t N, size_t nf, const double *y,
                             const hyq_qkernel_ext_options *opts) {
    qx_t *s = NULL;
    hyq_owned_circuit *probe = NULL;
    int32_t mode, task, nq;
    size_t i, j, k, M, p;
    uint64_t h;
    if (!fm || !X || !opts || opts->struct_size != sizeof(hyq_qkernel_ext_options)) return NULL;
    mode = opts->mode; task = opts->task_kind; M = opts->n_train; nq = fm->nqubits;
    if (N == 0 || nf == 0 || fm->nparams < 0 || (size_t)fm->nparams != nf) return NULL;
    if (hyq_owned_circuit_new(fm, &probe) < 0) return NULL; /* full circuit validation */
    hyq_owned_circuit_destroy(probe);
    if (mode < HYQ_QKERNEL_EXT_ADJOINT || mode > HYQ_QKERNEL_EXT_HELSTROM) return NULL;
    if (mode == HYQ_QKERNEL_EXT_HELSTROM) { if (task != HYQ_KERNEL_TASK_HELSTROM) return NULL; }
    else if (task != HYQ_KERNEL_TASK_GRAM_ONLY && task != HYQ_KERNEL_TASK_KRR && task != HYQ_KERNEL_TASK_SVM) return NULL;
    if ((opts->clip_psd != 0 && opts->clip_psd != 1) || (opts->normalize_diagonal != 0 && opts->normalize_diagonal != 1)) return NULL;
    if (opts->normalize_diagonal && mode != HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP) return NULL;
    if (opts->fidelity_copies < 1 || opts->fidelity_copies > 62) return NULL;
    if ((mode == HYQ_QKERNEL_EXT_PQK_EXACT || mode == HYQ_QKERNEL_EXT_PQK_SHADOW) && (!(opts->rbf_gamma > 0.0) || !isfinite(opts->rbf_gamma))) return NULL;
    if (mode == HYQ_QKERNEL_EXT_PQK_EXACT && opts->rdm_order != 1) return NULL;
    if (mode == HYQ_QKERNEL_EXT_PQK_SHADOW) {
        if ((opts->rdm_order != 1 && opts->rdm_order != 2) || (opts->rdm_order == 2 && nq < 2)) return NULL;
        if (opts->n_snapshots < 1 || opts->shadow_reps < 1 || opts->mom_k < 1 || (size_t)opts->mom_k > opts->n_snapshots) return NULL;
        if ((double)N * (double)opts->n_snapshots > 2e7) return NULL;
    }
    if ((task == HYQ_KERNEL_TASK_KRR || task == HYQ_KERNEL_TASK_SVM) && (!(opts->reg_lambda > 0.0) || !isfinite(opts->reg_lambda) || !isfinite(0.5 / opts->reg_lambda))) return NULL;
    if (task != HYQ_KERNEL_TASK_GRAM_ONLY && (!y || M == 0)) return NULL;
    if (M > N) return NULL;
    if (opts->sample_weights) {
        double sum = 0.0;
        for (i = 0; i < M; ++i) { const double w = opts->sample_weights[i]; if (!(w >= 0.0) || !isfinite(w)) return NULL; sum += w; }
        if (fabs(sum - 1.0) > 1e-6) return NULL;
    }
    if (task != HYQ_KERNEL_TASK_GRAM_ONLY) for (i = 0; i < M; ++i) {
        if (!isfinite(y[i])) return NULL;
        if ((task == HYQ_KERNEL_TASK_SVM || task == HYQ_KERNEL_TASK_HELSTROM) && fabs(fabs(y[i]) - 1.0) > 1e-9) return NULL;
    }
    if ((double)N * (double)nf > 1e9 || (double)N * (double)N > 1e8) return NULL;
    for (i = 0; i < N * nf; ++i) if (!isfinite(X[i])) return NULL;
    /* mode-specific width / kind limits */
    if (mode == HYQ_QKERNEL_EXT_ADJOINT && opts->shots_per_entry == 0 && nq > 10 && (nq > 26 || (double)N * ldexp(1.0, nq) > 1.0737e9)) return NULL;
    if (mode == HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP && (nq > 31 || (opts->shots_per_entry == 0 && nq > 6))) return NULL;
    if (mode == HYQ_QKERNEL_EXT_SWAP_TEST && 2 * nq + 1 > 62) return NULL;
    if (mode == HYQ_QKERNEL_EXT_HELSTROM && 2 * (int64_t)opts->fidelity_copies * nq + 1 > 62) return NULL;

    s = (qx_t *)calloc(1, sizeof(qx_t));
    if (!s) return NULL;
    s->o = *opts; s->o.sample_weights = NULL;
    s->N = N; s->nf = nf; s->M = M; s->nq = (size_t)nq; s->conv = 1;
    s->nout = (M < N) ? N - M : M;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = qx_next; s->base.feed = qx_feed; s->base.report = qx_report; s->base.error = qx_error; s->base.destroy = qx_destroy;
    s->X = (double *)malloc(N * nf * sizeof(double));
    if (!s->X) goto fail;
    memcpy(s->X, X, N * nf * sizeof(double));
    if (M > 0 && y) {
        s->y = (double *)malloc(M * sizeof(double)); s->w = (double *)malloc(M * sizeof(double));
        if (!s->y || !s->w) goto fail;
        for (i = 0; i < M; ++i) {
            s->y[i] = (task == HYQ_KERNEL_TASK_SVM || task == HYQ_KERNEL_TASK_HELSTROM) ? (y[i] > 0.0 ? 1.0 : -1.0) : y[i];
            s->w[i] = opts->sample_weights ? opts->sample_weights[i] : 1.0 / (double)M;
        }
    }
    /* content tag: feature-map id-free content (via the owned copy's hash), mode, sizes, seed */
    {
        if (hyq_owned_circuit_new(fm, &s->fmc) < 0) goto fail;
        h = qx_h64(0x9E7E47ULL, hyq_owned_circuit_get(s->fmc)->id);
        h = qx_h64(h, (uint64_t)(uint32_t)mode); h = qx_h64(h, (uint64_t)(uint32_t)task); h = qx_h64(h, (uint64_t)N);
        h = qx_h64(h, (uint64_t)M); h = qx_h64(h, opts->seed); h = qx_h64(h, opts->shots_per_entry);
        s->tag = qx_clamp(h);
    }
    s->nvals = (mode == HYQ_QKERNEL_EXT_HELSTROM || task != HYQ_KERNEL_TASK_GRAM_ONLY) ? s->nout : N * N;
    s->vals = (double *)calloc(s->nvals ? s->nvals : 1, sizeof(double));
    if (!s->vals) goto fail;
    if (mode != HYQ_QKERNEL_EXT_HELSTROM) {
        s->K = (double *)calloc(N * N, sizeof(double));
        if (!s->K) goto fail;
        for (i = 0; i < N; ++i) s->K[i * N + i] = 1.0;
    }

    /* pairs (modes 1-3): GRAM_ONLY all i > j; tasks skip test-vs-test */
    if (mode <= HYQ_QKERNEL_EXT_SWAP_TEST) {
        s->npair = task == HYQ_KERNEL_TASK_GRAM_ONLY ? N * (N - 1) / 2 : M * (M - 1) / 2 + (N - M) * M;
        s->pi = (size_t *)malloc((s->npair ? s->npair : 1) * sizeof(size_t)); s->pj = (size_t *)malloc((s->npair ? s->npair : 1) * sizeof(size_t));
        if (!s->pi || !s->pj) goto fail;
        for (p = 0, i = 0; i < N; ++i) {
            const size_t jmax = (task == HYQ_KERNEL_TASK_GRAM_ONLY || i < M) ? i : M;
            for (j = 0; j < jmax; ++j) { s->pi[p] = i; s->pj[p] = j; ++p; }
        }
    }

    if (mode == HYQ_QKERNEL_EXT_ADJOINT && opts->shots_per_entry == 0 && nq > 10) {
        /* EXACT_STATE: one item per sample on the feature map itself */
        if (hyq_owned_circuit_new(fm, &s->oc) < 0) goto fail;
        s->ikind = HYQ_EXACT_STATE; s->width = (size_t)nq;
        s->nitems = s->npair ? N : 0;
        s->items = (hyq_item *)calloc(N, sizeof(hyq_item));
        if (!s->items) goto fail;
        for (i = 0; i < N; ++i) { hyq_item *it = &s->items[i]; it->circuit = hyq_owned_circuit_get(s->oc); it->theta = s->X + i * nf; it->kind = HYQ_EXACT_STATE; it->fold = 1; }
    } else if (mode <= HYQ_QKERNEL_EXT_SWAP_TEST) {
        const size_t pw = mode == HYQ_QKERNEL_EXT_ADJOINT ? 2 * nf : 2 * nf;
        int rc = mode == HYQ_QKERNEL_EXT_ADJOINT ? qx_adjoint_circuit(fm, &s->oc)
               : mode == HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP ? hyq_prim_destructive_swap_new(fm, fm, &s->oc)
               : hyq_prim_swap_test_new(fm, fm, &s->oc);
        if (rc < 0) goto fail;
        s->width = (size_t)hyq_owned_circuit_get(s->oc)->nqubits;
        s->ndiag = opts->normalize_diagonal ? N : 0;
        s->ikind = (opts->shots_per_entry > 0 && mode != HYQ_QKERNEL_EXT_SWAP_TEST) ? HYQ_COUNTS : HYQ_AVERAGES;
        if (s->ikind == HYQ_AVERAGES) {
            size_t nt;
            if (mode == HYQ_QKERNEL_EXT_ADJOINT) nt = (size_t)1 << nq;
            else if (mode == HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP) nt = (size_t)1 << (2 * nq);
            else nt = 1;
            s->oterms = (hyq_pauli *)malloc(nt * sizeof(hyq_pauli)); s->obs = (hyq_observable *)malloc(sizeof(hyq_observable));
            if (!s->oterms || !s->obs) goto fail;
            if (mode == HYQ_QKERNEL_EXT_ADJOINT) for (i = 0; i < nt; ++i) { s->oterms[i].x = 0; s->oterms[i].z = (uint64_t)i; s->oterms[i].coeff = 1.0 / (double)nt; }
            else if (mode == HYQ_QKERNEL_EXT_SWAP_TEST) { s->oterms[0].x = 0; s->oterms[0].z = 1ULL << (2 * nq); s->oterms[0].coeff = 1.0; }
            else { /* prod_q (1 + Z_q + Z_{n+q} - Z_q Z_{n+q}) / 2: term t picks per pair one of {I, Z_a, Z_b, Z_a Z_b} */
                for (i = 0; i < nt; ++i) {
                    uint64_t z = 0; double c = 1.0; int32_t q;
                    for (q = 0; q < nq; ++q) {
                        const unsigned sel = (unsigned)((i >> (2 * q)) & 3u);
                        if (sel & 1u) z |= 1ULL << q;
                        if (sel & 2u) z |= 1ULL << (nq + q);
                        c *= (sel == 3u) ? -0.5 : 0.5;
                    }
                    s->oterms[i].x = 0; s->oterms[i].z = z; s->oterms[i].coeff = c;
                }
            }
            s->obs[0].nterms = nt; s->obs[0].terms = s->oterms; s->nobs = 1;
        }
        s->nitems = s->npair + s->ndiag;
        s->items = (hyq_item *)calloc(s->nitems ? s->nitems : 1, sizeof(hyq_item));
        s->thetas = (double *)malloc((s->nitems ? s->nitems : 1) * pw * sizeof(double));
        if (!s->items || !s->thetas) goto fail;
        for (k = 0; k < s->nitems; ++k) {
            hyq_item *it = &s->items[k];
            const size_t a = k < s->npair ? s->pi[k] : k - s->npair, b = k < s->npair ? s->pj[k] : k - s->npair;
            /* ADJOINT theta = [x_j, x_i] (U(x_j) then U^dag(x_i)); SWAP modes theta = [x_i, x_j] */
            memcpy(s->thetas + k * pw, s->X + (mode == HYQ_QKERNEL_EXT_ADJOINT ? b : a) * nf, nf * sizeof(double));
            memcpy(s->thetas + k * pw + nf, s->X + (mode == HYQ_QKERNEL_EXT_ADJOINT ? a : b) * nf, nf * sizeof(double));
            it->circuit = hyq_owned_circuit_get(s->oc); it->theta = s->thetas + k * pw; it->tail = NULL; it->fold = 1;
            it->shots = opts->shots_per_entry; it->kind = s->ikind;
            if (s->ikind == HYQ_AVERAGES) { it->nobs = 1; it->obs = s->obs; }
        }
    } else if (mode == HYQ_QKERNEL_EXT_PQK_EXACT) {
        if (hyq_owned_circuit_new(fm, &s->oc) < 0) goto fail;
        s->width = (size_t)nq; s->ikind = HYQ_AVERAGES; s->ntails = 2;
        s->tops = (hyq_op *)malloc(3 * (size_t)nq * sizeof(hyq_op)); s->tails = (hyq_circuit *)calloc(2, sizeof(hyq_circuit));
        s->oterms = (hyq_pauli *)malloc((size_t)nq * sizeof(hyq_pauli)); s->obs = (hyq_observable *)malloc((size_t)nq * sizeof(hyq_observable));
        if (!s->tops || !s->tails || !s->oterms || !s->obs) goto fail;
        for (i = 0; i < (size_t)nq; ++i) s->tops[i] = qx_op(HYQ_H, (int32_t)i);
        for (i = 0; i < (size_t)nq; ++i) { s->tops[nq + 2 * i] = qx_op(HYQ_SDG, (int32_t)i); s->tops[nq + 2 * i + 1] = qx_op(HYQ_H, (int32_t)i); }
        s->tails[0].id = qx_clamp(qx_h64(0x7A1F0ULL, (uint64_t)nq)); s->tails[0].nqubits = nq; s->tails[0].nops = (size_t)nq; s->tails[0].ops = s->tops;
        s->tails[1].id = qx_clamp(qx_h64(0x7A1F1ULL, (uint64_t)nq)); s->tails[1].nqubits = nq; s->tails[1].nops = 2 * (size_t)nq; s->tails[1].ops = s->tops + nq;
        for (i = 0; i < (size_t)nq; ++i) { s->oterms[i].x = 0; s->oterms[i].z = 1ULL << i; s->oterms[i].coeff = 1.0; s->obs[i].nterms = 1; s->obs[i].terms = &s->oterms[i]; }
        s->nobs = (size_t)nq;
        s->nitems = 3 * N;
        s->items = (hyq_item *)calloc(s->nitems, sizeof(hyq_item));
        if (!s->items) goto fail;
        for (i = 0; i < N; ++i) for (k = 0; k < 3; ++k) {
            hyq_item *it = &s->items[3 * i + k];
            it->circuit = hyq_owned_circuit_get(s->oc); it->theta = s->X + i * nf; it->tail = k < 2 ? &s->tails[k] : NULL;
            it->kind = HYQ_AVERAGES; it->fold = 1; it->shots = opts->shots_per_entry; it->nobs = (size_t)nq; it->obs = s->obs;
        }
    } else if (mode == HYQ_QKERNEL_EXT_PQK_SHADOW) {
        const size_t S = opts->n_snapshots;
        size_t nt = 0, off = 0;
        if (hyq_owned_circuit_new(fm, &s->oc) < 0) goto fail;
        s->width = (size_t)nq; s->ikind = HYQ_COUNTS;
        s->bases = (uint8_t *)malloc(S * (size_t)nq);
        if (!s->bases || hyq_shadow_sample_bases(nq, S, opts->seed, s->bases) < 0) goto fail;
        for (k = 0; k < S * (size_t)nq; ++k) nt += s->bases[k] == HYQ_SHADOW_X ? 1 : s->bases[k] == HYQ_SHADOW_Y ? 2 : 0;
        s->tops = (hyq_op *)malloc((nt ? nt : 1) * sizeof(hyq_op)); s->tails = (hyq_circuit *)calloc(S, sizeof(hyq_circuit));
        if (!s->tops || !s->tails) goto fail;
        s->ntails = S;
        for (k = 0; k < S; ++k) {
            const uint8_t *row = s->bases + k * (size_t)nq;
            const size_t start = off;
            uint64_t th = qx_h64(0x5AD7A11ULL, (uint64_t)nq);
            int32_t q;
            for (q = 0; q < nq; ++q) {
                th = qx_h64(th, row[q]);
                if (row[q] == HYQ_SHADOW_Y) s->tops[off++] = qx_op(HYQ_SDG, q);
                if (row[q] != HYQ_SHADOW_Z) s->tops[off++] = qx_op(HYQ_H, q);
            }
            s->tails[k].id = qx_clamp(th); s->tails[k].nqubits = nq; s->tails[k].nparams = 0;
            s->tails[k].nops = off - start; s->tails[k].ops = s->tops + start;
        }
        s->nitems = N * S;
        s->items = (hyq_item *)calloc(s->nitems, sizeof(hyq_item));
        if (!s->items) goto fail;
        for (i = 0; i < N; ++i) for (k = 0; k < S; ++k) {
            hyq_item *it = &s->items[i * S + k];
            it->circuit = hyq_owned_circuit_get(s->oc); it->theta = s->X + i * nf;
            it->tail = s->tails[k].nops ? &s->tails[k] : NULL;
            it->kind = HYQ_COUNTS; it->fold = 1; it->shots = opts->shadow_reps;
        }
    } else { /* HELSTROM */
        const size_t toff = (M < N) ? M : 0, pw = 2 * nf;
        if (M == 0 || !s->y) goto fail;
        if (hyq_prim_multicopy_swap_new(fm, fm, opts->fidelity_copies, &s->oc) < 0) goto fail;
        s->width = (size_t)hyq_owned_circuit_get(s->oc)->nqubits; s->ikind = HYQ_AVERAGES;
        s->oterms = (hyq_pauli *)malloc(sizeof(hyq_pauli)); s->obs = (hyq_observable *)malloc(sizeof(hyq_observable));
        if (!s->oterms || !s->obs) goto fail;
        s->oterms[0].x = 0; s->oterms[0].z = 1ULL << (s->width - 1); s->oterms[0].coeff = 1.0;
        s->obs[0].nterms = 1; s->obs[0].terms = s->oterms; s->nobs = 1;
        s->nitems = s->nout * M;
        s->items = (hyq_item *)calloc(s->nitems ? s->nitems : 1, sizeof(hyq_item));
        s->thetas = (double *)malloc((s->nitems ? s->nitems : 1) * pw * sizeof(double));
        if (!s->items || !s->thetas) goto fail;
        for (i = 0; i < s->nout; ++i) for (k = 0; k < M; ++k) {
            hyq_item *it = &s->items[i * M + k];
            double *th = s->thetas + (i * M + k) * pw;
            memcpy(th, s->X + k * nf, nf * sizeof(double));
            memcpy(th + nf, s->X + (toff + i) * nf, nf * sizeof(double));
            it->circuit = hyq_owned_circuit_get(s->oc); it->theta = th; it->tail = NULL; it->fold = 1;
            it->shots = opts->shots_per_entry; it->kind = HYQ_AVERAGES; it->nobs = 1; it->obs = s->obs;
        }
    }
    s->req.nitems = s->nitems; s->req.items = s->items;
    s->phase = QX_SAMPLE;
    return &s->base;
fail:
    qx_destroy(s);
    return NULL;
}
