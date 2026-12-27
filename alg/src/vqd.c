/* alg/src/vqd.c - variational quantum deflation (VQD) and subspace-search VQE (SSVQE) (r023b,
   include/hyq/excited.h). Both drive hyq_opt objects through ask / tell; every point batch is ONE request
   (energy QWC items + overlap items), and the final pure energies are re-measured at the optimizers' best points.
   Pure C99, no mutable global state. */
#include "ex_internal.h"
#include "hyq/grad.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { VQ_VQD = 1, VQ_SSVQE = 2 };
enum { VQ_OPT, VQ_FINAL, VQ_DONE, VQ_FAILED };

typedef struct {
    hyq_alg base;
    int kind;
    int32_t nq, np, K;
    hyq_owned_circuit *ans;            /* VQD ansatz */
    hyq_owned_circuit **preps;         /* SSVQE: [K] X-prepended ansatz */
    hyq__ex_hplan hp;
    /* VQD overlap */
    int32_t mode;
    uint64_t ov_shots;
    hyq_owned_circuit *ovc;            /* composite with theta = [theta, theta_j*] */
    hyq_pauli *ovterms; hyq_observable ovobs; int ov_counts;
    double *betas;                     /* [K - 1] */
    hyq_opt **opts; int *owned;        /* [K] (VQD) or [1] (SSVQE) */
    double *w;                         /* SSVQE weights [K] */
    /* progress */
    int32_t k;                         /* current state (VQD) */
    int phase, status, awaiting;
    size_t npts, pcap;
    double *pts;                       /* [pcap * np] */
    double *pth;                       /* [pcap * K * 2 np] composite thetas */
    hyq_item *items; size_t icap, nitems;
    double *vals_tmp, *var_tmp;        /* [pcap] */
    hyq_request req; uint64_t req_id;
    double *thstar;                    /* [K * np] */
    double *E, *V;                     /* [K] final pure energies / variances */
    double *F;                         /* [K * K] final overlaps F[k * K + j] (j < k) */
    double max_ov;
    uint32_t flags;
    double *vals; hyq_report rep;
    char err[256];
} vq_t;

static const char *vq_name(const vq_t *s) { return s->kind == VQ_VQD ? "hyq_vqd" : "hyq_ssvqe"; }

static int vq_fail(vq_t *s, int code, const char *msg) {
    s->status = code; s->phase = VQ_FAILED; s->awaiting = 0;
    snprintf(s->err, sizeof(s->err), "%s: %s", vq_name(s), msg);
    return code;
}

static uint64_t vq_mix(uint64_t *st) { /* splitmix64 */
    uint64_t z = (*st += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

/* items per point: energy items (per state for SSVQE) + one overlap item per previous VQD state */
static size_t vq_per_point(const vq_t *s) {
    const size_t ne = hyq__ex_hplan_nitems(&s->hp);
    return s->kind == VQ_SSVQE ? ne * (size_t)s->K : ne + (size_t)s->k;
}

static int vq_ensure(vq_t *s, size_t npts) {
    const size_t ni = npts * (vq_per_point(s) ? vq_per_point(s) : 1);
    if (npts > s->pcap) {
        double *a = (double *)realloc(s->pts, npts * (size_t)s->np * sizeof(double)), *b, *c, *d;
        if (!a) return HYQ_E_MEMORY;
        s->pts = a;
        b = (double *)realloc(s->pth, npts * (size_t)s->K * 2 * (size_t)s->np * sizeof(double));
        if (!b) return HYQ_E_MEMORY;
        s->pth = b;
        c = (double *)realloc(s->vals_tmp, npts * sizeof(double));
        if (!c) return HYQ_E_MEMORY;
        s->vals_tmp = c;
        d = (double *)realloc(s->var_tmp, npts * sizeof(double));
        if (!d) return HYQ_E_MEMORY;
        s->var_tmp = d;
        s->pcap = npts;
    }
    if (!s->items || ni > s->icap) { /* >= 1 slot: an identity-only H builds zero items, never NULL + 0 */
        const size_t cap = ni ? ni : 1;
        hyq_item *p = (hyq_item *)realloc(s->items, cap * sizeof(hyq_item));
        if (!p) return HYQ_E_MEMORY;
        s->items = p; s->icap = cap;
    }
    return HYQ_OK;
}

static void vq_build(vq_t *s) {
    size_t p, j, n = 0, k;
    const size_t ne = hyq__ex_hplan_nitems(&s->hp), np = (size_t)s->np;
    for (p = 0; p < s->npts; ++p) {
        const double *x = s->pts + p * np;
        if (s->kind == VQ_SSVQE) {
            for (k = 0; k < (size_t)s->K; ++k) { hyq__ex_hplan_fill(&s->hp, s->items + n, hyq_owned_circuit_get(s->preps[k]), x); n += ne; }
            continue;
        }
        hyq__ex_hplan_fill(&s->hp, s->items + n, hyq_owned_circuit_get(s->ans), x); n += ne;
        for (j = 0; j < (size_t)s->k; ++j) {
            double *th = s->pth + (p * (size_t)s->K + j) * 2 * np;
            hyq_item *I = &s->items[n++];
            memcpy(th, x, np * sizeof(double));
            memcpy(th + np, s->thstar + j * np, np * sizeof(double));
            memset(I, 0, sizeof(*I));
            I->circuit = hyq_owned_circuit_get(s->ovc); I->theta = th; I->tail = NULL; I->fold = 1;
            if (s->ov_counts) { I->kind = HYQ_COUNTS; I->shots = s->ov_shots; I->nobs = 0; I->obs = NULL; }
            else { I->kind = HYQ_AVERAGES; I->shots = s->ov_shots; I->nobs = 1; I->obs = &s->ovobs; }
        }
    }
    s->nitems = n;
    s->req.id = ++s->req_id; s->req.nitems = n; s->req.items = s->items;
    s->awaiting = 1;
}

static const hyq_result vq_no_result;

/* overlap estimate from one reply item */
static int vq_overlap(const vq_t *s, const hyq_result *r, double *F, double *VF) {
    if (r->status < 0) return r->status;
    if (!s->ov_counts) {
        if (!hyq__ex_result_ok(r, 1, s->ov_shots > 0)) return HYQ_E_NUMERIC;
        *F = r->mean[0]; *VF = r->var ? r->var[0] : 0.0;
        return HYQ_OK;
    }
    {   /* Traps #19 / #31: validate the whole COUNTS reply first; a malformed histogram is a backend fault */
        const unsigned nbits = s->mode == HYQ_EXCITED_OVERLAP_DESTRUCTIVE_SWAP ? 2u * (unsigned)s->nq : (unsigned)s->nq;
        const uint64_t km = nbits >= 64 ? ~0ULL : ((1ULL << nbits) - 1ULL);
        size_t q;
        uint64_t tot = 0, c0 = 0;
        double p, N;
        if (r->nkeys == 0 || !r->keys || !r->counts) return HYQ_E_BACKEND;
        for (q = 0; q < r->nkeys; ++q) {
            if ((r->keys[q] & ~km) != 0) return HYQ_E_BACKEND;
            if (q > 0 && !(r->keys[q] > r->keys[q - 1])) return HYQ_E_BACKEND;
            if (r->counts[q] == 0 || r->counts[q] > UINT64_MAX - tot) return HYQ_E_BACKEND;
            tot += r->counts[q];
            if (r->keys[q] == 0) c0 = r->counts[q];
        }
        if (tot != s->ov_shots) return HYQ_E_BACKEND;
        if (s->mode == HYQ_EXCITED_OVERLAP_DESTRUCTIVE_SWAP)
            return hyq_prim_destructive_swap_parity(s->nq, r->nkeys, r->keys, r->counts, F, VF) < 0 ? HYQ_E_BACKEND : HYQ_OK;
        /* ADJOINT histogram: P(0...0) */
        N = (double)tot; p = (double)c0 / N;
        *F = p; *VF = tot > 1 ? p * (1.0 - p) / (N - 1.0) : 0.0;
        return HYQ_OK;
    }
}

static int vq_check_points(const vq_t *s, size_t npts, const double *pts) {
    size_t p;
    const hyq_circuit *c = s->kind == VQ_VQD ? hyq_owned_circuit_get(s->ans) : hyq_owned_circuit_get(s->preps[0]);
    for (p = 0; p < npts; ++p) {
        size_t i;
        for (i = 0; i < (size_t)s->np; ++i) if (!isfinite(pts[p * (size_t)s->np + i])) return 0;
        if (!hyq__ex_angles_finite(c, pts + p * (size_t)s->np)) return 0; /* Trap #48 */
    }
    return 1;
}

static hyq_opt *vq_cur_opt(vq_t *s) { return s->kind == VQ_VQD ? s->opts[s->k] : s->opts[0]; }

static int vq_next(void *self, const hyq_request **out) {
    vq_t *s = (vq_t *)self;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    for (;;) {
        if (s->phase == VQ_FAILED) return s->status;
        if (s->phase == VQ_DONE) return HYQ_DONE;
        if (s->awaiting) { *out = &s->req; return HYQ_NEED_DATA; }
        {
            hyq_opt *o = vq_cur_opt(s);
            size_t npts = 0;
            const double *pts = NULL;
            int rc, r2;
            char b[220];
            if (s->phase == VQ_FINAL) return vq_fail(s, HYQ_E_ARG, "internal: final batch lost");
            rc = o->ask(o->self, &npts, &pts);
            if (rc < 0) { snprintf(b, sizeof(b), "optimizer ask failed: %.150s", o->error(o->self)); return vq_fail(s, rc, b); }
            if (rc == HYQ_DONE || npts == 0) {
                double v = 0.0, *x = s->thstar + (s->kind == VQ_VQD ? (size_t)s->k * (size_t)s->np : 0);
                r2 = o->best(o->self, x, &v);
                if (r2 < 0) { snprintf(b, sizeof(b), "optimizer best failed: %.150s", o->error(o->self)); return vq_fail(s, r2, b); }
                if (!vq_check_points(s, 1, x)) return vq_fail(s, HYQ_E_NUMERIC, "optimizer best returned non-finite parameters");
                if ((r2 = vq_ensure(s, 1)) < 0) return vq_fail(s, r2, "out of memory");
                memcpy(s->pts, x, (size_t)s->np * sizeof(double));
                s->npts = 1; s->phase = VQ_FINAL;
                vq_build(s);
                *out = &s->req;
                return HYQ_NEED_DATA;
            }
            if (!pts) return vq_fail(s, HYQ_E_ARG, "optimizer returned NULL points");
            if (!vq_check_points(s, npts, pts)) return vq_fail(s, HYQ_E_NUMERIC, "non-finite bound angle at an optimizer point (Trap #48)");
            if ((r2 = vq_ensure(s, npts)) < 0) return vq_fail(s, r2, "out of memory");
            memcpy(s->pts, pts, npts * (size_t)s->np * sizeof(double));
            s->npts = npts;
            vq_build(s);
        }
    }
}

static int vq_feed(void *self, const hyq_reply *rep) {
    vq_t *s = (vq_t *)self;
    const size_t ne = hyq__ex_hplan_nitems(&s->hp), K = (size_t)s->K;
    size_t p, j, n = 0, k, it;
    const hyq_result *R;
    int rc;
    char b[220];
    if (s->phase == VQ_FAILED) return s->status;
    if (!s->awaiting) return vq_fail(s, HYQ_E_ARG, "feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->nitems || (rep->nitems && !rep->results))
        return vq_fail(s, HYQ_E_ARG, "reply does not match the outstanding request");
    for (it = 0; it < rep->nitems; ++it)
        if (rep->results[it].status < 0) {
            snprintf(b, sizeof(b), "backend item %lu failed with status %d", (unsigned long)it, (int)rep->results[it].status);
            return vq_fail(s, rep->results[it].status, b);
        }
    s->awaiting = 0;
    R = rep->nitems ? rep->results : &vq_no_result; /* identity-only H: empty reply, results may be NULL */
    for (p = 0; p < s->npts; ++p) {
        double L = 0.0, VL = 0.0, E, V;
        if (s->kind == VQ_SSVQE) {
            for (k = 0; k < K; ++k) {
                if ((rc = hyq__ex_hplan_sum(&s->hp, R + n, &E, &V, &s->flags)) < 0)
                    return vq_fail(s, rc, "missing or non-finite energy in the reply");
                n += ne;
                L += s->w[k] * E; VL += s->w[k] * s->w[k] * V;
                if (s->phase == VQ_FINAL) { s->E[k] = E; s->V[k] = V; }
            }
        } else {
            if ((rc = hyq__ex_hplan_sum(&s->hp, R + n, &E, &V, &s->flags)) < 0)
                return vq_fail(s, rc, "missing or non-finite energy in the reply");
            n += ne;
            L = E; VL = V;
            for (j = 0; j < (size_t)s->k; ++j) {
                double F = 0.0, VF = 0.0;
                const hyq_result *r = &R[n++];
                if ((rc = vq_overlap(s, r, &F, &VF)) < 0) return vq_fail(s, rc, "missing or invalid overlap estimate in the reply");
                s->flags |= r->flags;
                L += s->betas[j] * F; VL += s->betas[j] * s->betas[j] * VF;
                if (s->phase == VQ_FINAL) s->F[(size_t)s->k * K + j] = F;
            }
            if (s->phase == VQ_FINAL) { s->E[s->k] = E; s->V[s->k] = V; }
        }
        if (!isfinite(L) || !isfinite(VL)) return vq_fail(s, HYQ_E_NUMERIC, "non-finite objective");
        s->vals_tmp[p] = L; s->var_tmp[p] = VL;
    }
    if (s->phase == VQ_FINAL) {
        if (s->kind == VQ_VQD) {
            for (j = 0; j < (size_t)s->k; ++j) if (s->F[(size_t)s->k * K + j] > s->max_ov) s->max_ov = s->F[(size_t)s->k * K + j];
            if (s->k + 1 < s->K) { s->k++; s->phase = VQ_OPT; return HYQ_OK; }
        }
        s->phase = VQ_DONE;
        return HYQ_OK;
    }
    {
        hyq_opt *o = vq_cur_opt(s);
        rc = o->tell(o->self, s->vals_tmp, s->var_tmp);
        if (rc < 0) { snprintf(b, sizeof(b), "optimizer tell failed: %.150s", o->error(o->self)); return vq_fail(s, rc, b); }
    }
    return HYQ_OK;
}

static int vq_report(void *self, hyq_report *out) {
    vq_t *s = (vq_t *)self;
    size_t k, K = (size_t)s->K, nth = s->kind == VQ_VQD ? K * (size_t)s->np : (size_t)s->np;
    if (!out) return HYQ_E_ARG;
    if (s->phase == VQ_FAILED) return s->status;
    s->rep.error = 0.0;
    for (k = 0; k < K; ++k) {
        s->vals[k] = s->E[k];
        if (sqrt(s->V[k]) > s->rep.error) s->rep.error = sqrt(s->V[k]);
    }
    memcpy(s->vals + K, s->thstar, nth * sizeof(double));
    s->rep.nvalues = K + nth; s->rep.values = s->vals;
    s->rep.converged = s->phase == VQ_DONE ? 1 : 0;
    s->rep.flags = s->flags;
    s->rep.problem_size = s->rep.quantum_size = 1ULL << s->nq;
    *out = s->rep;
    return HYQ_OK;
}

static const char *vq_error(void *self) {
    const vq_t *s = (const vq_t *)self;
    return !s ? "hyq_vqd: NULL handle" : s->err[0] ? s->err : "hyq_vqd: no error";
}

static void vq_destroy(void *self) {
    vq_t *s = (vq_t *)self;
    int32_t k;
    if (!s) return;
    hyq_owned_circuit_destroy(s->ans);
    hyq_owned_circuit_destroy(s->ovc);
    if (s->preps) for (k = 0; k < s->K; ++k) hyq_owned_circuit_destroy(s->preps[k]);
    if (s->opts && s->owned) for (k = 0; k < (s->kind == VQ_VQD ? s->K : 1); ++k)
        if (s->owned[k] && s->opts[k]) s->opts[k]->destroy(s->opts[k]->self);
    hyq__ex_hplan_free(&s->hp);
    free(s->preps); free(s->ovterms); free(s->betas); free(s->opts); free(s->owned); free(s->w);
    free(s->pts); free(s->pth); free(s->items); free(s->vals_tmp); free(s->var_tmp);
    free(s->thstar); free(s->E); free(s->V); free(s->F); free(s->vals);
    free(s);
}

static vq_t *vq_alloc(int kind, int32_t K, int32_t np) {
    vq_t *s = (vq_t *)calloc(1, sizeof(vq_t));
    const size_t nth = kind == VQ_VQD ? (size_t)K * (size_t)np : (size_t)np;
    if (!s) return NULL;
    s->kind = kind; s->K = K; s->np = np;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = vq_next; s->base.feed = vq_feed; s->base.report = vq_report; s->base.error = vq_error;
    s->base.destroy = vq_destroy;
    s->phase = VQ_OPT;
    s->thstar = (double *)calloc(nth, sizeof(double));
    s->E = (double *)calloc((size_t)K, sizeof(double)); s->V = (double *)calloc((size_t)K, sizeof(double));
    s->F = (double *)calloc((size_t)K * (size_t)K, sizeof(double));
    s->vals = (double *)calloc((size_t)K + nth, sizeof(double));
    s->opts = (hyq_opt **)calloc((size_t)K, sizeof(hyq_opt *)); s->owned = (int *)calloc((size_t)K, sizeof(int));
    if (!s->thstar || !s->E || !s->V || !s->F || !s->vals || !s->opts || !s->owned) { vq_destroy(s); return NULL; }
    return s;
}

static int vq_obs_ok(const hyq_observable *o, uint64_t qm) {
    size_t k;
    if (!o || o->nterms == 0 || !o->terms) return 0;
    for (k = 0; k < o->nterms; ++k)
        if (((o->terms[k].x | o->terms[k].z) & ~qm) != 0 || !isfinite(o->terms[k].coeff)) return 0;
    return 1;
}

/* a borrowed optimizer must carry this ABI and every vtable entry the state machine calls */
static int vq_opt_ok(const hyq_opt *q) {
    return q && q->abi == HYQ_ABI && q->ask && q->tell && q->best && q->error;
}

/* U then V on the same register; theta = [theta_U..., theta_V...] */
static int vq_concat(const hyq_circuit *U, const hyq_circuit *V, int32_t vshift, hyq_owned_circuit **out) {
    hyq_op *ops;
    size_t i;
    int a, rc;
    hyq_circuit c;
    *out = NULL;
    /* shifted parameter indices stay int32_t: refuse any shift that would overflow */
    if (vshift < 0 || (int64_t)V->nparams + (int64_t)vshift > INT32_MAX) return HYQ_E_ARG;
    ops = (hyq_op *)malloc((U->nops + V->nops + 1) * sizeof(hyq_op));
    if (!ops) return HYQ_E_MEMORY;
    if (U->nops) memcpy(ops, U->ops, U->nops * sizeof(hyq_op));
    for (i = 0; i < V->nops; ++i) {
        hyq_op *o = &ops[U->nops + i];
        *o = V->ops[i];
        for (a = 0; a < 3; ++a) if (o->a[a].param >= 0) {
            if ((int64_t)o->a[a].param + (int64_t)vshift > INT32_MAX) { free(ops); return HYQ_E_ARG; }
            o->a[a].param += vshift;
        }
    }
    c.id = 1; c.nqubits = U->nqubits; c.nops = U->nops + V->nops; c.ops = ops;
    c.nparams = U->nparams > V->nparams + vshift ? U->nparams : V->nparams + vshift; /* max(U, shifted V) */
    rc = hyq_owned_circuit_new(&c, out);
    free(ops);
    return rc;
}

/* ================================================================== VQD */
void hyq_vqd_options_init(hyq_vqd_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->n_states = 2; o->overlap_mode = HYQ_EXCITED_OVERLAP_ADJOINT; o->group_commuting = 1; o->default_opt_kind = 1;
    o->max_evals_per_state = 300; o->shots_per_group = 0; o->overlap_shots = 0; o->beta_default = 0.0;
    o->betas = NULL; o->init_thetas = NULL; o->seed = 0;
}

static int vq_overlap_setup(vq_t *s, const hyq_circuit *A) {
    const int32_t n = s->nq;
    hyq_owned_circuit *tmp = NULL;
    size_t m, nt;
    int rc;
    if (s->mode == HYQ_EXCITED_OVERLAP_ADJOINT) {
        if (s->ov_shots == 0 && n > 12) return HYQ_E_ARG;
        if ((rc = hyq_prim_adjoint_new(A, &tmp)) < 0) return rc;
        rc = vq_concat(A, hyq_owned_circuit_get(tmp), s->np, &s->ovc);
        hyq_owned_circuit_destroy(tmp);
        if (rc < 0) return rc;
        if (s->ov_shots > 0) { s->ov_counts = 1; return HYQ_OK; }
        nt = (size_t)1 << n;
        s->ovterms = (hyq_pauli *)malloc(nt * sizeof(hyq_pauli));
        if (!s->ovterms) return HYQ_E_MEMORY;
        for (m = 0; m < nt; ++m) { s->ovterms[m].x = 0; s->ovterms[m].z = (uint64_t)m; s->ovterms[m].coeff = 1.0 / (double)nt; }
    } else if (s->mode == HYQ_EXCITED_OVERLAP_DESTRUCTIVE_SWAP) {
        if (n > 31 || (s->ov_shots == 0 && n > 6)) return HYQ_E_ARG;
        if ((rc = hyq_prim_destructive_swap_new(A, A, &s->ovc)) < 0) return rc;
        if (s->ov_shots > 0) { s->ov_counts = 1; return HYQ_OK; }
        nt = (size_t)1 << (2 * n);
        s->ovterms = (hyq_pauli *)malloc(nt * sizeof(hyq_pauli));
        if (!s->ovterms) return HYQ_E_MEMORY;
        for (m = 0; m < nt; ++m) { /* prod_q (1 + Z_q + Z_{n+q} - Z_q Z_{n+q}) / 2: base-4 digit per pair */
            uint64_t z = 0;
            double c = 1.0 / (double)((size_t)1 << n);
            size_t r = m;
            int32_t q;
            for (q = 0; q < n; ++q, r >>= 2) {
                const size_t d = r & 3;
                if (d == 1) z |= 1ULL << q;
                else if (d == 2) z |= 1ULL << (n + q);
                else if (d == 3) { z |= (1ULL << q) | (1ULL << (n + q)); c = -c; }
            }
            s->ovterms[m].x = 0; s->ovterms[m].z = z; s->ovterms[m].coeff = c;
        }
    } else if (s->mode == HYQ_EXCITED_OVERLAP_SWAP_TEST) {
        if (2 * n + 1 > HYQ_PRIM_MAX_QUBITS) return HYQ_E_ARG;
        if ((rc = hyq_prim_swap_test_new(A, A, &s->ovc)) < 0) return rc;
        nt = 1;
        s->ovterms = (hyq_pauli *)malloc(sizeof(hyq_pauli));
        if (!s->ovterms) return HYQ_E_MEMORY;
        s->ovterms[0].x = 0; s->ovterms[0].z = 1ULL << (2 * n); s->ovterms[0].coeff = 1.0;
    } else return HYQ_E_ARG;
    s->ovobs.nterms = nt; s->ovobs.terms = s->ovterms;
    return HYQ_OK;
}

hyq_alg *hyq_vqd_new(const hyq_circuit *ansatz, const hyq_observable *H, hyq_opt *const *optimizers_optional,
                     const hyq_vqd_options *o) {
    vq_t *s;
    hyq_owned_circuit *ans = NULL;
    const hyq_circuit *A;
    int32_t k, K, np, i;
    size_t n_;
    uint64_t qm, rng;
    double *x0 = NULL;
    if (!ansatz || !H || !o || o->struct_size != sizeof(hyq_vqd_options)) return NULL;
    if (o->n_states < 1 || o->n_states > 1024 || (o->group_commuting != 0 && o->group_commuting != 1)) return NULL;
    if (o->default_opt_kind < 1 || o->default_opt_kind > HYQ_VQD_OPT_SPSA2 || o->default_opt_kind == 4 || o->max_evals_per_state < 1) return NULL;
    if (!isfinite(o->beta_default) || o->beta_default < 0.0) return NULL;
    if (hyq_owned_circuit_new(ansatz, &ans) < 0 || !ans) return NULL;
    A = hyq_owned_circuit_get(ans);
    K = o->n_states; np = A->nparams;
    if (np < 1 || A->nqubits < 1 || A->nqubits > HYQ_PRIM_MAX_QUBITS || (A->nqubits < 31 && (uint64_t)K > (1ULL << A->nqubits))) {
        hyq_owned_circuit_destroy(ans); return NULL;
    }
    qm = A->nqubits >= 64 ? ~0ULL : (1ULL << A->nqubits) - 1ULL;
    if (!vq_obs_ok(H, qm)) { hyq_owned_circuit_destroy(ans); return NULL; }
    if (o->betas) for (k = 0; k + 1 < K; ++k) if (!(isfinite(o->betas[k]) && o->betas[k] > 0.0)) { hyq_owned_circuit_destroy(ans); return NULL; }
    if (optimizers_optional) for (k = 0; k < K; ++k) {
        const hyq_opt *q = optimizers_optional[k];
        int32_t k2;
        if (!vq_opt_ok(q)) { hyq_owned_circuit_destroy(ans); return NULL; }
        for (k2 = 0; k2 < k; ++k2) if (optimizers_optional[k2] == q) { hyq_owned_circuit_destroy(ans); return NULL; } /* one state per optimizer */
    }
    if (!optimizers_optional && o->init_thetas)
        for (n_ = 0; n_ < (size_t)K * (size_t)np; ++n_) if (!isfinite(o->init_thetas[n_])) { hyq_owned_circuit_destroy(ans); return NULL; }
    s = vq_alloc(VQ_VQD, K, np);
    if (!s) { hyq_owned_circuit_destroy(ans); return NULL; }
    s->ans = ans; s->nq = A->nqubits; s->mode = o->overlap_mode;
    s->ov_shots = o->overlap_shots ? o->overlap_shots : o->shots_per_group;
    if (hyq__ex_hplan_init(&s->hp, H, s->nq, o->group_commuting, o->shots_per_group, 1) < 0) goto fail;
    if (vq_overlap_setup(s, A) < 0) goto fail;
    s->betas = (double *)calloc((size_t)K, sizeof(double));
    if (!s->betas) goto fail;
    for (k = 0; k + 1 < K; ++k)
    {
        s->betas[k] = o->betas ? o->betas[k] : o->beta_default > 0.0 ? o->beta_default : 2.5 * s->hp.l1 + 1.0;
        if (!(isfinite(s->betas[k]) && s->betas[k] > 0.0)) goto fail; /* e.g. 2.5 * l1 overflowing */
    }
    x0 = (double *)malloc((size_t)np * sizeof(double));
    if (!x0) goto fail;
    rng = o->seed ^ 0x5851F42D4C957F2DULL;
    for (k = 0; k < K; ++k) {
        if (optimizers_optional) { s->opts[k] = optimizers_optional[k]; s->owned[k] = 0; continue; }
        for (i = 0; i < np; ++i)
            x0[i] = o->init_thetas ? o->init_thetas[(size_t)k * (size_t)np + (size_t)i] : 2.0 * ((double)(vq_mix(&rng) >> 11) * (1.0 / 9007199254740992.0)) - 1.0;
        if (o->default_opt_kind == 1) {
            hyq_cobyla_options co; hyq_cobyla_options_init(&co); co.max_evals = o->max_evals_per_state;
            s->opts[k] = hyq_cobyla_new((size_t)np, x0, &co);
        } else if (o->default_opt_kind == 2) {
            hyq_spsa_options so; hyq_spsa_options_init(&so); so.max_evals = o->max_evals_per_state; so.seed = vq_mix(&rng);
            s->opts[k] = hyq_spsa_new((size_t)np, x0, &so);
        } else if (o->default_opt_kind == 3) {
            hyq_cmaes_options cm; hyq_cmaes_options_init(&cm); cm.max_evals = o->max_evals_per_state; cm.seed = vq_mix(&rng);
            s->opts[k] = hyq_cmaes_new((size_t)np, x0, &cm);
        } else if (o->default_opt_kind == HYQ_VQD_OPT_LBFGS_PSR || o->default_opt_kind == HYQ_VQD_OPT_ADAM_PSR) { /* r025b */
            hyq_psr_opt_options po; hyq_grad_opt *g;
            hyq_psr_opt_options_init(&po); po.owns_inner = 1;
            if (o->default_opt_kind == HYQ_VQD_OPT_LBFGS_PSR) {
                hyq_lbfgs_options lo; hyq_lbfgs_options_init(&lo);
                lo.max_iters = o->max_evals_per_state; lo.max_evals = o->max_evals_per_state;
                g = hyq_lbfgs_new((size_t)np, x0, &lo);
            } else {
                hyq_adam_options ao; hyq_adam_options_init(&ao); ao.max_iters = o->max_evals_per_state; ao.lr = 0.05;
                g = hyq_adam_new((size_t)np, x0, &ao);
            }
            s->opts[k] = g ? hyq_psr_opt_new(A, g, &po) : NULL; /* STRICT: NULL for incommensurate ansatze (Trap #52) */
            if (!s->opts[k] && g) g->destroy(g->self); /* RA1-B1: a NULL hyq_psr_opt_new never destroys g (grad.h) */
        } else if (o->default_opt_kind == HYQ_VQD_OPT_ROTOSOLVE) {
            hyq_rotosolve_options ro; hyq_rotosolve_options_init(&ro); ro.max_evals = o->max_evals_per_state;
            s->opts[k] = hyq_rotosolve_opt_new(A, x0, &ro);
        } else {
            hyq_spsa2_options so; hyq_spsa2_options_init(&so); so.max_evals = o->max_evals_per_state; so.seed = vq_mix(&rng);
            s->opts[k] = hyq_spsa2_new((size_t)np, x0, &so);
        }
        if (!s->opts[k]) goto fail;
        s->owned[k] = 1;
    }
    free(x0);
    return &s->base;
fail:
    free(x0);
    vq_destroy(s);
    return NULL;
}

int hyq_vqd_max_overlap(const hyq_alg *alg, double *max_offdiag_fidelity_out) {
    const vq_t *s;
    if (!alg || alg->next != vq_next || !alg->self) return HYQ_E_ARG;
    s = (const vq_t *)alg->self;
    if (s->kind != VQ_VQD || !max_offdiag_fidelity_out || s->phase != VQ_DONE) return HYQ_E_ARG; /* only after the run */
    *max_offdiag_fidelity_out = s->max_ov;
    return HYQ_OK;
}

/* ================================================================== SSVQE */
void hyq_ssvqe_options_init(hyq_ssvqe_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->n_states = 2; o->group_commuting = 1; o->shots_per_group = 0; o->basis_states = NULL; o->weights = NULL; o->seed = 0;
}

hyq_alg *hyq_ssvqe_new(const hyq_circuit *ansatz, const hyq_observable *H, hyq_opt *opt, const hyq_ssvqe_options *o) {
    vq_t *s;
    int32_t k, j, K, n;
    uint64_t qm;
    const hyq_circuit *A0;
    hyq_owned_circuit *a0 = NULL;
    if (!ansatz || !H || !vq_opt_ok(opt) || !o || o->struct_size != sizeof(hyq_ssvqe_options)) return NULL;
    if (o->n_states < 1 || o->n_states > 1024 || (o->group_commuting != 0 && o->group_commuting != 1)) return NULL;
    if (hyq_owned_circuit_new(ansatz, &a0) < 0 || !a0) return NULL;
    A0 = hyq_owned_circuit_get(a0);
    K = o->n_states; n = A0->nqubits;
    if (A0->nparams < 1 || n < 1 || n > HYQ_PRIM_MAX_QUBITS || (n < 31 && (uint64_t)K > (1ULL << n))) { hyq_owned_circuit_destroy(a0); return NULL; }
    qm = (1ULL << n) - 1ULL;
    if (!vq_obs_ok(H, qm)) { hyq_owned_circuit_destroy(a0); return NULL; }
    for (k = 0; k < K; ++k) {
        if (o->weights && !(isfinite(o->weights[k]) && o->weights[k] > 0.0)) { hyq_owned_circuit_destroy(a0); return NULL; }
        if (o->weights && k > 0 && !(o->weights[k] < o->weights[k - 1])) { hyq_owned_circuit_destroy(a0); return NULL; }
        if (o->basis_states) {
            if ((o->basis_states[k] & ~qm) != 0) { hyq_owned_circuit_destroy(a0); return NULL; }
            for (j = 0; j < k; ++j) if (o->basis_states[j] == o->basis_states[k]) { hyq_owned_circuit_destroy(a0); return NULL; }
        }
    }
    s = vq_alloc(VQ_SSVQE, K, A0->nparams);
    if (!s) { hyq_owned_circuit_destroy(a0); return NULL; }
    s->nq = n; s->opts[0] = opt; s->owned[0] = 0;
    s->preps = (hyq_owned_circuit **)calloc((size_t)K, sizeof(*s->preps));
    s->w = (double *)malloc((size_t)K * sizeof(double));
    if (!s->preps || !s->w) goto fail;
    if (hyq__ex_hplan_init(&s->hp, H, n, o->group_commuting, o->shots_per_group, 1) < 0) goto fail;
    for (k = 0; k < K; ++k) {
        const uint64_t bits = o->basis_states ? o->basis_states[k] : (uint64_t)k;
        hyq_op *xo = (hyq_op *)malloc((size_t)(n + 1) * sizeof(hyq_op));
        hyq_circuit xc;
        size_t nx = 0;
        int32_t q, a;
        int rc;
        s->w[k] = o->weights ? o->weights[k] : (double)(K - k);
        if (!xo) goto fail;
        for (q = 0; q < n; ++q)
            if ((bits >> q) & 1) {
                memset(&xo[nx], 0, sizeof(hyq_op));
                xo[nx].gate = HYQ_X; xo[nx].q[0] = q; xo[nx].q[1] = -1;
                for (a = 0; a < 3; ++a) xo[nx].a[a].param = -1;
                ++nx;
            }
        xc.id = 1; xc.nqubits = n; xc.nparams = 0; xc.nops = nx; xc.ops = xo;
        rc = vq_concat(&xc, A0, 0, &s->preps[k]);
        free(xo);
        if (rc < 0) goto fail;
    }
    hyq_owned_circuit_destroy(a0);
    return &s->base;
fail:
    hyq_owned_circuit_destroy(a0);
    vq_destroy(s);
    return NULL;
}
