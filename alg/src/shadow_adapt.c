/* alg/src/shadow_adapt.c - ADAPT-VQE with classical-shadow pool screening (r023c, include/hyq/adaptive.h).
   Macro-step m: screen all pool gradients g_k = <(i/2)[A_k, H]> from ONE request (an embedded
   hyq_shadow_collector batch, or one exact AVERAGES item), append the argmax operator as tied PAULI_ROTs and
   re-optimize every angle with an embedded hyq_vqe (COBYLA / SPSA / CMA-ES) or hyq_qng (BLOCK_DIAG).
   Pure C99, no mutable global state. */
#include "hyq/adaptive.h"
#include "hyq/alg.h"
#include "ex_internal.h"
#include "hyq/grad.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SA_SCREEN, SA_INNER, SA_DONE, SA_FAILED };

typedef struct {
    hyq_alg base;
    int32_t nq;
    hyq_owned_circuit *ref;
    hyq_pauli *hterms; hyq_observable H;
    size_t M;
    hyq_pauli **aterms; size_t *anterm;    /* pool copies */
    hyq_pauli **cterms; hyq_observable *C; /* C_k = (i/2)[A_k, H]; an empty commutator is the single term 0 * I */
    int *czero;
    hyq_shadow_adapt_options o;
    double ro_u[64], ro_d[64]; int have_ro;
    /* current ansatz */
    int32_t *chosen; size_t nch;
    double *th;
    double E; int have_E;
    /* screening */
    hyq_alg *coll;                  /* shadow mode */
    hyq_owned_circuit *cur;         /* current circuit (exact screening item and inner ansatz) */
    hyq_observable *xobs;           /* exact mode: C_0 .. C_{M-1}, H */
    hyq_item xitem; hyq_request xreq; uint64_t xid; int xawait;
    double *g;
    /* inner */
    hyq_alg *inner; hyq_opt *iopt;
    /* history */
    int32_t *h_idx; double *h_g, *h_E; size_t nh;
    int phase, status, stop_by_tol;
    int32_t k_prev;
    uint32_t flags;
    double gmax_last;
    double *vals; hyq_report rep;
    char err[256];
} sa_t;

static uint64_t sa_mix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

static int sa_fail(sa_t *s, int code, const char *msg) {
    s->status = code; s->phase = SA_FAILED;
    snprintf(s->err, sizeof(s->err), "hyq_shadow_adapt: %s", msg);
    return code;
}

static int sa_fail_inner(sa_t *s, int code, const char *what, const hyq_alg *a) {
    char m[200];
    snprintf(m, sizeof(m), "%s failed (%d): %.150s", what, code, a && a->error ? a->error(a->self) : "");
    return sa_fail(s, code, m);
}

/* ------------------------------------------------------------------ commutator C = (i/2)[A, H] */
static int sa_pcmp(const void *a, const void *b) {
    const hyq_pauli *p = (const hyq_pauli *)a, *q = (const hyq_pauli *)b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return 0;
}

static int sa_commutator(const hyq_pauli *A, size_t na, const hyq_observable *H, hyq_pauli **out, size_t *nout, int *zero) {
    size_t i, j, n = 0, w = 0;
    double scale = 0.0;
    hyq_pauli *t = (hyq_pauli *)malloc((na > 0 && H->nterms > 0 ? na * H->nterms : 1) * sizeof(hyq_pauli));
    if (!t) return HYQ_E_MEMORY;
    for (i = 0; i < na; ++i)
        for (j = 0; j < H->nterms; ++j) {
            uint64_t x, z;
            const int e = hyq__ex_pmul(A[i].x, A[i].z, H->terms[j].x, H->terms[j].z, &x, &z);
            const double c = A[i].coeff * H->terms[j].coeff;
            if ((e & 1) == 0) continue;              /* commuting pair */
            t[n].x = x; t[n].z = z; t[n].coeff = e == 1 ? -c : c; /* (i/2) * 2 * i^e */
            if (fabs(c) > scale) scale = fabs(c);
            ++n;
        }
    if (n) qsort(t, n, sizeof(hyq_pauli), sa_pcmp);
    for (i = 0; i < n; ++i) {
        if (w > 0 && t[w - 1].x == t[i].x && t[w - 1].z == t[i].z) t[w - 1].coeff += t[i].coeff;
        else t[w++] = t[i];
    }
    n = w; w = 0;
    for (i = 0; i < n; ++i) {
        if (!isfinite(2.0 * t[i].coeff)) { free(t); return HYQ_E_ARG; } /* Trap #48 */
        if (fabs(t[i].coeff) > 1e-14 * scale) t[w++] = t[i];
    }
    if (!isfinite(scale)) { free(t); return HYQ_E_ARG; }
    *zero = w == 0;
    if (w == 0) { t[0].x = 0; t[0].z = 0; t[0].coeff = 0.0; w = 1; }
    *out = t; *nout = w;
    return HYQ_OK;
}

/* ------------------------------------------------------------------ circuit */
static int sa_ctz(uint64_t m) { int q = 0; while (!((m >> q) & 1)) ++q; return q; }

static int sa_build_circuit(const sa_t *s, hyq_owned_circuit **out) {
    const hyq_circuit *R = hyq_owned_circuit_get(s->ref);
    size_t n = R->nops, m, t, k = 0;
    hyq_op *ops;
    hyq_circuit c;
    int rc;
    for (m = 0; m < s->nch; ++m) n += s->anterm[s->chosen[m]];
    ops = (hyq_op *)calloc(n ? n : 1, sizeof(hyq_op));
    if (!ops) return HYQ_E_MEMORY;
    if (R->nops) memcpy(ops, R->ops, R->nops * sizeof(hyq_op));
    k = R->nops;
    for (m = 0; m < s->nch; ++m) {
        const hyq_pauli *A = s->aterms[s->chosen[m]];
        for (t = 0; t < s->anterm[s->chosen[m]]; ++t, ++k) {
            hyq_op *o = &ops[k];
            int a;
            for (a = 0; a < 3; ++a) { o->a[a].param = -1; o->a[a].scale = 0.0; o->a[a].shift = 0.0; o->a[a].reserved = 0; }
            o->gate = HYQ_PAULI_ROT; o->x = A[t].x; o->z = A[t].z;
            o->q[0] = sa_ctz(A[t].x | A[t].z); o->q[1] = -1;
            o->a[0].param = (int32_t)m; o->a[0].scale = A[t].coeff;
        }
    }
    c.id = 1; c.nqubits = s->nq; c.nparams = (int32_t)s->nch; c.nops = n; c.ops = ops;
    rc = hyq_owned_circuit_new(&c, out);
    free(ops);
    return rc;
}

/* ------------------------------------------------------------------ phases */
static int sa_start_screen(sa_t *s) {
    const hyq_circuit *C;
    size_t i;
    int rc;
    hyq_owned_circuit_destroy(s->cur); s->cur = NULL;
    if ((rc = sa_build_circuit(s, &s->cur)) < 0) return sa_fail(s, rc, "cannot build the current ADAPT circuit");
    C = hyq_owned_circuit_get(s->cur);
    if (!hyq__ex_angles_finite(C, s->th)) return sa_fail(s, HYQ_E_NUMERIC, "non-finite bound angle (Trap #48)");
    for (i = 0; i < s->nch; ++i) if (!isfinite(s->th[i])) return sa_fail(s, HYQ_E_NUMERIC, "non-finite angle (Trap #48)");
    s->phase = SA_SCREEN;
    if (s->o.use_exact_gradients) {
        memset(&s->xitem, 0, sizeof(s->xitem));
        s->xitem.circuit = C; s->xitem.theta = s->nch ? s->th : NULL; s->xitem.kind = HYQ_AVERAGES; s->xitem.fold = s->o.fold;
        s->xitem.shots = 0; s->xitem.nobs = s->M + 1; s->xitem.obs = s->xobs;
        s->xreq.id = ++s->xid; s->xreq.nitems = 1; s->xreq.items = &s->xitem;
        s->xawait = 0;
        return HYQ_OK;
    } else {
        hyq_shadow_collect_options co;
        hyq_shadow_collect_options_init(&co);
        co.n_snapshots = s->o.n_snapshots; co.reps = s->o.shadow_reps; co.fold = s->o.fold;
        co.seed = sa_mix(s->o.seed ^ (uint64_t)s->nh); /* Trap #8: keyed on seed ^ m */
        co.max_items_per_request = 0;
        if (s->coll) s->coll->destroy(s->coll->self);
        s->coll = hyq_shadow_collector_new(C, s->nch ? s->th : NULL, NULL, &co);
        if (!s->coll) return sa_fail(s, HYQ_E_ARG, "shadow collector rejected the circuit");
        return HYQ_OK;
    }
}

static int sa_history(sa_t *s, int32_t idx, double gmax, double E) {
    s->h_idx[s->nh] = idx; s->h_g[s->nh] = gmax; s->h_E[s->nh] = E; s->nh++;
    return HYQ_OK;
}

static int sa_start_inner(sa_t *s, int32_t k);

/* gradients in s->g (and energy) are ready: select or stop */
static int sa_select(sa_t *s, double E_ref) {
    size_t k;
    double gmax = 0.0, best = -1.0;
    int32_t kb = -1;
    for (k = 0; k < s->M; ++k) {
        const double a = fabs(s->g[k]);
        if (!isfinite(a)) return sa_fail(s, HYQ_E_NUMERIC, "non-finite pool gradient (Trap #32)");
        if (a > gmax) gmax = a;
        if (!s->o.allow_repeat_adjacent && s->M > 1 && (int32_t)k == s->k_prev) continue;
        if (a > best) { best = a; kb = (int32_t)k; }
    }
    s->gmax_last = gmax;
    if (!isfinite(E_ref)) return sa_fail(s, HYQ_E_NUMERIC, "non-finite reference energy");
    if (!s->have_E) { s->E = E_ref; s->have_E = 1; } /* after an inner run its energy stays the reported one */
    if (kb < 0 || best < s->o.grad_tol || s->nch >= s->o.max_ops) {
        s->stop_by_tol = kb < 0 || best < s->o.grad_tol;
        sa_history(s, -1, gmax, s->E);
        s->phase = SA_DONE;
        return HYQ_OK;
    }
    s->h_g[s->nh] = gmax; /* completed in sa_finish_inner */
    return sa_start_inner(s, kb);
}

static int sa_start_inner(sa_t *s, int32_t k) {
    double *x0;
    const size_t np = s->nch + 1;
    const uint64_t sd = sa_mix(s->o.seed + 0x632BE59BD9B4E019ULL * (uint64_t)(s->nh + 1));
    int rc;
    s->chosen[s->nch] = k; s->nch++;
    s->th[s->nch - 1] = 0.0;
    s->k_prev = k;
    hyq_owned_circuit_destroy(s->cur); s->cur = NULL;
    if ((rc = sa_build_circuit(s, &s->cur)) < 0) return sa_fail(s, rc, "cannot build the ADAPT circuit");
    x0 = s->th;
    if (s->o.inner_opt_kind == HYQ_ADAPT_INNER_QNG) {
        hyq_qng_options q;
        hyq_qng_options_init(&q);
        q.metric_kind = HYQ_METRIC_BLOCK_DIAG; q.group_commuting = s->o.group_commuting;
        q.max_steps = s->o.inner_max_evals; q.grad_tol = 0.1 * s->o.grad_tol;
        q.enforce_monotonic = 1; q.max_backtracks = 8;
        if (s->o.inner_rhobeg > 0.0) q.step_size = s->o.inner_rhobeg;
        q.shots_per_group = s->o.inner_shots_per_group; q.seed = sd;
        s->inner = hyq_qng_new(hyq_owned_circuit_get(s->cur), &s->H, x0, &q);
        if (!s->inner) return sa_fail(s, HYQ_E_ARG, "inner QNG rejected the ADAPT circuit");
    } else if (s->o.inner_opt_kind == HYQ_ADAPT_INNER_LBFGS_PSR || s->o.inner_opt_kind == HYQ_ADAPT_INNER_ADAM_PSR) { /* r025b */
        hyq_grad_vqe_options gv;
        hyq_grad_opt *g;
        if (s->o.inner_opt_kind == HYQ_ADAPT_INNER_LBFGS_PSR) {
            hyq_lbfgs_options lo; hyq_lbfgs_options_init(&lo);
            lo.max_iters = s->o.inner_max_evals; lo.max_evals = s->o.inner_max_evals; lo.grad_tol = 0.1 * s->o.grad_tol;
            g = hyq_lbfgs_new(np, x0, &lo);
        } else {
            hyq_adam_options ao; hyq_adam_options_init(&ao); ao.max_iters = s->o.inner_max_evals;
            ao.lr = s->o.inner_rhobeg > 0.0 ? s->o.inner_rhobeg : 0.05; ao.grad_tol = 0.1 * s->o.grad_tol;
            g = hyq_adam_new(np, x0, &ao);
        }
        if (!g) return sa_fail(s, HYQ_E_ARG, "inner gradient optimizer rejected its options");
        hyq_grad_vqe_options_init(&gv);
        gv.shots_per_group = s->o.inner_shots_per_group; gv.group_commuting = s->o.group_commuting; gv.owns_grad_opt = 1;
        s->inner = hyq_grad_vqe_new(hyq_owned_circuit_get(s->cur), &s->H, g, &gv); /* exact untied PSR (Trap #52) */
        if (!s->inner) { /* RA1-B1: a NULL hyq_grad_vqe_new never destroys g (grad.h) */
            g->destroy(g->self);
            return sa_fail(s, HYQ_E_ARG, "inner gradient VQE rejected the ADAPT circuit");
        }
    } else if (s->o.inner_opt_kind == HYQ_ADAPT_INNER_QNSPSA) {
        hyq_qnspsa_options qo;
        hyq_qnspsa_options_init(&qo);
        qo.max_steps = s->o.inner_max_evals; qo.seed = sd; qo.group_commuting = s->o.group_commuting;
        qo.shots_per_group = s->o.inner_shots_per_group;
        if (s->o.inner_rhobeg > 0.0) qo.a = s->o.inner_rhobeg;
        s->inner = hyq_qnspsa_new(hyq_owned_circuit_get(s->cur), &s->H, x0, &qo);
        if (!s->inner) return sa_fail(s, HYQ_E_ARG, "inner QN-SPSA rejected the ADAPT circuit");
    } else {
        hyq_vqe_options vo;
        if (s->o.inner_opt_kind == HYQ_ADAPT_INNER_COBYLA) {
            hyq_cobyla_options c; hyq_cobyla_options_init(&c); c.max_evals = s->o.inner_max_evals;
            if (s->o.inner_rhobeg > 0.0) c.rhobeg = s->o.inner_rhobeg;
            if (c.rhoend >= c.rhobeg) c.rhoend = 1e-3 * c.rhobeg;
            s->iopt = hyq_cobyla_new(np, x0, &c);
        } else if (s->o.inner_opt_kind == HYQ_ADAPT_INNER_SPSA) {
            hyq_spsa_options c; hyq_spsa_options_init(&c); c.max_evals = s->o.inner_max_evals; c.seed = sd;
            if (s->o.inner_rhobeg > 0.0) c.a = s->o.inner_rhobeg;
            s->iopt = hyq_spsa_new(np, x0, &c);
        } else if (s->o.inner_opt_kind == HYQ_ADAPT_INNER_CMAES) {
            hyq_cmaes_options c; hyq_cmaes_options_init(&c); c.max_evals = s->o.inner_max_evals; c.seed = sd;
            if (s->o.inner_rhobeg > 0.0) c.sigma0 = s->o.inner_rhobeg;
            s->iopt = hyq_cmaes_new(np, x0, &c);
        } else if (s->o.inner_opt_kind == HYQ_ADAPT_INNER_ROTOSOLVE) { /* r025b: NULL for incommensurate pools (Trap #52) */
            hyq_rotosolve_options c; hyq_rotosolve_options_init(&c); c.max_evals = s->o.inner_max_evals;
            s->iopt = hyq_rotosolve_opt_new(hyq_owned_circuit_get(s->cur), x0, &c);
        } else {
            hyq_spsa2_options c; hyq_spsa2_options_init(&c); c.max_evals = s->o.inner_max_evals; c.seed = sd;
            if (s->o.inner_rhobeg > 0.0) c.a = s->o.inner_rhobeg;
            s->iopt = hyq_spsa2_new(np, x0, &c);
        }
        if (!s->iopt) return sa_fail(s, HYQ_E_ARG, "inner optimizer rejected its options");
        hyq_vqe_options_init(&vo);
        vo.shots_per_group = s->o.inner_shots_per_group; vo.group_commuting = s->o.group_commuting; vo.seed = sd;
        s->inner = hyq_vqe_new(hyq_owned_circuit_get(s->cur), &s->H, s->iopt, &vo);
        if (!s->inner) return sa_fail(s, HYQ_E_ARG, "inner VQE rejected the ADAPT circuit");
    }
    s->phase = SA_INNER;
    return HYQ_OK;
}

static int sa_finish_inner(sa_t *s) {
    hyq_report r;
    size_t i;
    int rc = s->inner->report(s->inner->self, &r);
    if (rc < 0) return sa_fail_inner(s, rc, "inner report", s->inner);
    if (r.nvalues != 1 + s->nch || !r.values) return sa_fail(s, HYQ_E_NUMERIC, "inner report has the wrong size");
    for (i = 0; i <= s->nch; ++i) if (!isfinite(r.values[i])) return sa_fail(s, HYQ_E_NUMERIC, "non-finite inner result");
    s->E = r.values[0]; s->have_E = 1;
    memcpy(s->th, r.values + 1, s->nch * sizeof(double));
    s->flags |= r.flags;
    s->h_idx[s->nh] = s->chosen[s->nch - 1]; s->h_E[s->nh] = s->E; s->nh++;
    s->inner->destroy(s->inner->self); s->inner = NULL;
    if (s->iopt) { s->iopt->destroy(s->iopt->self); s->iopt = NULL; }
    return sa_start_screen(s);
}

static int sa_finish_shadow(sa_t *s) {
    const hyq_shadow_data *d = hyq_shadow_collector_data(s->coll);
    hyq_shadow_est_options eo;
    hyq_shadow_estimate est;
    hyq_shadow_info info;
    size_t k;
    int rc;
    double Eh;
    if (!d) return sa_fail(s, HYQ_E_BACKEND, "shadow collector finished without data");
    hyq_shadow_est_options_init(&eo);
    eo.mom_k = s->o.mom_k;
    if (s->have_ro) { eo.ro_u = s->ro_u; eo.ro_d = s->ro_d; }
    for (k = 0; k < s->M; ++k) {
        if (s->czero[k]) { s->g[k] = 0.0; continue; }
        if ((rc = hyq_shadow_estimate_observable(d, &s->C[k], &eo, &est)) < 0) return sa_fail(s, rc, "shadow gradient estimate failed");
        s->g[k] = est.mean;
    }
    if ((rc = hyq_shadow_estimate_observable(d, &s->H, &eo, &est)) < 0) return sa_fail(s, rc, "shadow energy estimate failed");
    Eh = est.mean;
    if (hyq_shadow_data_info(d, &info) == HYQ_OK) s->flags |= info.flags;
    s->flags |= est.flags;
    s->coll->destroy(s->coll->self); s->coll = NULL;
    return sa_select(s, Eh);
}

/* Trap #48: every bound angle of every forwarded item must be finite (scale * theta can overflow inside the
   inner optimizer even when each factor is finite). */
static int sa_req_finite(const hyq_request *r) {
    size_t i;
    if (!r || (r->nitems && !r->items)) return 0;
    for (i = 0; i < r->nitems; ++i) {
        const hyq_item *it = &r->items[i];
        if (!it->circuit || !hyq__ex_angles_finite(it->circuit, it->theta)) return 0;
        if (it->tail && !hyq__ex_angles_finite(it->tail, it->theta)) return 0;
    }
    return 1;
}

static int sa_next(void *self, const hyq_request **out) {
    sa_t *s = (sa_t *)self;
    int guard;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    for (guard = 0; guard < 1000000; ++guard) {
        int rc;
        if (s->phase == SA_FAILED) return s->status;
        if (s->phase == SA_DONE) return HYQ_DONE;
        if (s->phase == SA_SCREEN) {
            if (s->o.use_exact_gradients) { s->xawait = 1; *out = &s->xreq; return HYQ_NEED_DATA; }
            rc = s->coll->next(s->coll->self, out);
            if (rc == HYQ_NEED_DATA) {
                if (!sa_req_finite(*out)) { *out = NULL; return sa_fail(s, HYQ_E_NUMERIC, "non-finite bound angle in a shadow request (Trap #48)"); }
                return rc;
            }
            if (rc != HYQ_DONE) { *out = NULL; return sa_fail_inner(s, rc < 0 ? rc : HYQ_E_BACKEND, "shadow collector", s->coll); }
            *out = NULL;
            if ((rc = sa_finish_shadow(s)) < 0) return rc;
        } else { /* SA_INNER */
            rc = s->inner->next(s->inner->self, out);
            if (rc == HYQ_NEED_DATA) {
                if (!sa_req_finite(*out)) { *out = NULL; return sa_fail(s, HYQ_E_NUMERIC, "non-finite bound angle in an inner request (Trap #48)"); }
                return rc;
            }
            if (rc != HYQ_DONE) { *out = NULL; return sa_fail_inner(s, rc < 0 ? rc : HYQ_E_BACKEND, "inner optimizer", s->inner); }
            *out = NULL;
            if ((rc = sa_finish_inner(s)) < 0) return rc;
        }
    }
    return sa_fail(s, HYQ_E_BUDGET, "internal state machine did not advance");
}

static int sa_feed(void *self, const hyq_reply *rep) {
    sa_t *s = (sa_t *)self;
    int rc;
    if (s->phase == SA_FAILED) return s->status;
    if (!rep) return sa_fail(s, HYQ_E_ARG, "NULL reply");
    if (s->phase == SA_SCREEN && s->o.use_exact_gradients) {
        const hyq_result *r;
        size_t k;
        if (!s->xawait || rep->request_id != s->xreq.id || rep->nitems != 1 || !rep->results)
            return sa_fail(s, HYQ_E_ARG, "reply does not match the outstanding request");
        r = &rep->results[0];
        if (r->status < 0) return sa_fail(s, r->status, "backend failed on the gradient screening item");
        if (!hyq__ex_result_ok(r, s->M + 1, 0)) return sa_fail(s, HYQ_E_NUMERIC, "invalid gradient screening result");
        s->xawait = 0;
        s->flags |= r->flags;
        for (k = 0; k < s->M; ++k) s->g[k] = s->czero[k] ? 0.0 : r->mean[k];
        return sa_select(s, r->mean[s->M]) < 0 ? s->status : HYQ_OK;
    }
    if (s->phase == SA_SCREEN) {
        if ((rc = s->coll->feed(s->coll->self, rep)) < 0) return sa_fail_inner(s, rc, "shadow collector feed", s->coll);
        return HYQ_OK;
    }
    if (s->phase == SA_INNER) {
        if ((rc = s->inner->feed(s->inner->self, rep)) < 0) return sa_fail_inner(s, rc, "inner feed", s->inner);
        return HYQ_OK;
    }
    return sa_fail(s, HYQ_E_ARG, "feed without an outstanding request");
}

static int sa_report(void *self, hyq_report *out) {
    sa_t *s = (sa_t *)self;
    if (!out) return HYQ_E_ARG;
    if (s->phase == SA_FAILED) return s->status;
    s->vals[0] = s->have_E ? s->E : NAN;
    if (s->nch) memcpy(s->vals + 1, s->th, s->nch * sizeof(double));
    memset(&s->rep, 0, sizeof(s->rep));
    s->rep.nvalues = 1 + s->nch; s->rep.values = s->vals;
    s->rep.converged = s->phase == SA_DONE && s->stop_by_tol;
    s->rep.flags = s->flags;
    s->rep.error = s->gmax_last;
    s->rep.problem_size = s->rep.quantum_size = 1ULL << s->nq;
    *out = s->rep;
    return HYQ_OK;
}

static const char *sa_error(void *self) {
    const sa_t *s = (const sa_t *)self;
    return !s ? "hyq_shadow_adapt: NULL handle" : s->err[0] ? s->err : "hyq_shadow_adapt: no error";
}

static void sa_destroy(void *self) {
    sa_t *s = (sa_t *)self;
    size_t k;
    if (!s) return;
    if (s->coll) s->coll->destroy(s->coll->self);
    if (s->inner) s->inner->destroy(s->inner->self);
    if (s->iopt) s->iopt->destroy(s->iopt->self);
    hyq_owned_circuit_destroy(s->ref);
    hyq_owned_circuit_destroy(s->cur);
    if (s->aterms) for (k = 0; k < s->M; ++k) free(s->aterms[k]);
    if (s->cterms) for (k = 0; k < s->M; ++k) free(s->cterms[k]);
    free(s->aterms); free(s->anterm); free(s->cterms); free(s->C); free(s->czero); free(s->hterms);
    free(s->chosen); free(s->th); free(s->xobs); free(s->g); free(s->h_idx); free(s->h_g); free(s->h_E); free(s->vals);
    free(s);
}

/* ------------------------------------------------------------------ construction */
void hyq_shadow_adapt_options_init(hyq_shadow_adapt_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_ops = 12; o->use_exact_gradients = 0; o->allow_repeat_adjacent = 0; o->mom_k = 5;
    o->inner_opt_kind = HYQ_ADAPT_INNER_COBYLA; o->inner_max_evals = 250; o->n_snapshots = 1024; o->shadow_reps = 1;
    o->inner_shots_per_group = 0; o->group_commuting = 1; o->fold = 1; o->grad_tol = 1e-3; o->inner_rhobeg = 0.0;
    o->ro_u = NULL; o->ro_d = NULL; o->seed = 0;
}

hyq_alg *hyq_shadow_adapt_new(const hyq_circuit *ref_circuit, const hyq_observable *H, const hyq_observable *pool,
                              size_t pool_size, const hyq_shadow_adapt_options *o) {
    sa_t *s;
    const hyq_circuit *R;
    uint64_t qm;
    size_t k, t, u;
    int32_t q;
    if (!ref_circuit || !H || !pool || pool_size < 1 || !o || o->struct_size != sizeof(hyq_shadow_adapt_options)) return NULL;
    if (o->max_ops < 1 || o->max_ops > 100000 || (o->use_exact_gradients != 0 && o->use_exact_gradients != 1) ||
        (o->allow_repeat_adjacent != 0 && o->allow_repeat_adjacent != 1) || o->inner_opt_kind < 1 || o->inner_opt_kind > HYQ_ADAPT_INNER_QNSPSA ||
        o->inner_max_evals < 1 || (o->group_commuting != 0 && o->group_commuting != 1) || o->fold < 1 || (o->fold % 2) == 0 ||
        !(isfinite(o->grad_tol) && o->grad_tol >= 0.0) || !(isfinite(o->inner_rhobeg) && o->inner_rhobeg >= 0.0)) return NULL;
    if (!o->use_exact_gradients && (o->n_snapshots < 1 || o->shadow_reps < 1 || o->mom_k < 1 || (size_t)o->mom_k > o->n_snapshots)) return NULL;
    if ((o->ro_u == NULL) != (o->ro_d == NULL)) return NULL;
    if (ref_circuit->nparams != 0 || ref_circuit->nqubits < 1 || ref_circuit->nqubits > HYQ_PRIM_MAX_QUBITS) return NULL;
    if (!H->terms || H->nterms == 0) return NULL;
    s = (sa_t *)calloc(1, sizeof(sa_t));
    if (!s) return NULL;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = sa_next; s->base.feed = sa_feed; s->base.report = sa_report; s->base.error = sa_error; s->base.destroy = sa_destroy;
    s->o = *o; s->o.ro_u = NULL; s->o.ro_d = NULL;
    s->nq = ref_circuit->nqubits; s->M = pool_size; s->k_prev = -1;
    qm = (1ULL << s->nq) - 1ULL;
    if (hyq_owned_circuit_new(ref_circuit, &s->ref) < 0 || !s->ref) goto fail;
    R = hyq_owned_circuit_get(s->ref);
    if (R->nparams != 0) goto fail;
    if (o->ro_u) {
        for (q = 0; q < s->nq; ++q) {
            if (!(isfinite(o->ro_u[q]) && isfinite(o->ro_d[q]) && o->ro_u[q] >= 0.0 && o->ro_d[q] >= 0.0 && o->ro_u[q] + o->ro_d[q] < 1.0)) goto fail;
            s->ro_u[q] = o->ro_u[q]; s->ro_d[q] = o->ro_d[q];
        }
        s->have_ro = 1;
    }
    s->hterms = (hyq_pauli *)malloc(H->nterms * sizeof(hyq_pauli));
    if (!s->hterms) goto fail;
    for (t = 0; t < H->nterms; ++t) {
        if (((H->terms[t].x | H->terms[t].z) & ~qm) != 0 || !isfinite(H->terms[t].coeff)) goto fail;
        s->hterms[t] = H->terms[t];
    }
    s->H.nterms = H->nterms; s->H.terms = s->hterms;
    s->aterms = (hyq_pauli **)calloc(s->M, sizeof(hyq_pauli *)); s->anterm = (size_t *)calloc(s->M, sizeof(size_t));
    s->cterms = (hyq_pauli **)calloc(s->M, sizeof(hyq_pauli *)); s->C = (hyq_observable *)calloc(s->M, sizeof(hyq_observable));
    s->czero = (int *)calloc(s->M, sizeof(int));
    if (!s->aterms || !s->anterm || !s->cterms || !s->C || !s->czero) goto fail;
    for (k = 0; k < s->M; ++k) {
        const hyq_observable *A = &pool[k];
        size_t nc = 0;
        if (!A->terms || A->nterms == 0) goto fail;
        for (t = 0; t < A->nterms; ++t) {
            const uint64_t m = A->terms[t].x | A->terms[t].z;
            if (m == 0 || (m & ~qm) != 0 || !isfinite(2.0 * A->terms[t].coeff) || A->terms[t].coeff == 0.0) goto fail; /* Trap #48 */
            for (u = 0; u < t; ++u) {
                uint64_t xx, zz;
                if (hyq__ex_pmul(A->terms[t].x, A->terms[t].z, A->terms[u].x, A->terms[u].z, &xx, &zz) & 1) goto fail; /* non-commuting */
            }
        }
        s->aterms[k] = (hyq_pauli *)malloc(A->nterms * sizeof(hyq_pauli));
        if (!s->aterms[k]) goto fail;
        memcpy(s->aterms[k], A->terms, A->nterms * sizeof(hyq_pauli));
        s->anterm[k] = A->nterms;
        if (sa_commutator(A->terms, A->nterms, &s->H, &s->cterms[k], &nc, &s->czero[k]) < 0) goto fail;
        s->C[k].nterms = nc; s->C[k].terms = s->cterms[k];
    }
    s->chosen = (int32_t *)calloc(o->max_ops + 1, sizeof(int32_t));
    s->th = (double *)calloc(o->max_ops + 1, sizeof(double));
    s->vals = (double *)calloc(o->max_ops + 2, sizeof(double));
    s->g = (double *)calloc(s->M, sizeof(double));
    s->h_idx = (int32_t *)calloc(o->max_ops + 2, sizeof(int32_t));
    s->h_g = (double *)calloc(o->max_ops + 2, sizeof(double));
    s->h_E = (double *)calloc(o->max_ops + 2, sizeof(double));
    s->xobs = (hyq_observable *)calloc(s->M + 1, sizeof(hyq_observable));
    if (!s->chosen || !s->th || !s->vals || !s->g || !s->h_idx || !s->h_g || !s->h_E || !s->xobs) goto fail;
    for (k = 0; k < s->M; ++k) s->xobs[k] = s->C[k];
    s->xobs[s->M] = s->H;
    if (sa_start_screen(s) < 0) goto fail;
    return &s->base;
fail:
    sa_destroy(s);
    return NULL;
}

/* ------------------------------------------------------------------ accessors */
int hyq_shadow_adapt_circuit(const hyq_alg *alg, hyq_owned_circuit **out) {
    if (!alg || alg->next != sa_next || !alg->self || !out) return HYQ_E_ARG;
    *out = NULL;
    return sa_build_circuit((const sa_t *)alg->self, out);
}

int hyq_shadow_adapt_history(const hyq_alg *alg, size_t *nsteps_out, const int32_t **pool_indices_out,
                             const double **max_grads_out, const double **energies_out) {
    const sa_t *s;
    if (!alg || alg->next != sa_next || !alg->self || !nsteps_out || !pool_indices_out || !max_grads_out || !energies_out) return HYQ_E_ARG;
    s = (const sa_t *)alg->self;
    *nsteps_out = s->nh; *pool_indices_out = s->h_idx; *max_grads_out = s->h_g; *energies_out = s->h_E;
    return HYQ_OK;
}
