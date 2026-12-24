/* alg/src/qaoa.c - hyq_qaoa (r016): QAOA for diagonal cost Hamiltonians with a borrowed ask/tell optimizer.

   The cost Hamiltonian is merged (duplicate z masks summed), its identity part is split off into a classical
   constant e_const (added once per energy, never sent to the backend), and exact-zero merged terms are dropped.
   Every remaining term is diagonal, so all of them commute and one HYQ_AVERAGES item per optimizer point measures
   <H_C - e_const> directly (shots_per_eval == 0: exact, HYQ_FLAG_EXACT from the backend; > 0: sampled mean and
   variance through the backend's Z-basis estimator).

   Circuit (nparams = 2 p, theta = gamma[0..p-1] then beta[0..p-1]):
     init     MIXER_X: H on every qubit.  MIXER_XY_RING: X on every set bit of init_bitstring.
     layer l  cost  exp(-i gamma_l H_C):   c Z_q     -> RZ(q)     angle 2 c gamma_l
                                            c Z_a Z_b -> RZZ(a, b) angle 2 c gamma_l
                                            c Z_S     -> CX(s, t) for s in S \ {t} ascending (t = highest bit of S),
                                                         RZ(t) angle 2 c gamma_l, the CX ladder reversed
              mixer MIXER_X:  RX(q) angle 2 beta_l on every qubit = exp(-i beta_l sum_q X_q)
                    MIXER_XY_RING: for each ring bond (a, b) = (q, q + 1 mod n), even q first then odd q
                                   (n == 2: the single bond (0, 1)): PAULI_ROT(X_a X_b) then PAULI_ROT(Y_a Y_b), both
                                   angle beta_l. XX and YY commute, so the pair is exactly
                                   exp(-i beta_l (X_a X_b + Y_a Y_b) / 2), which conserves Hamming weight.
   When the optimizer reports done, opt->best must succeed with finite parameters; the expected cost is then
   reported at exactly those angles (reused bitwise from the last batch when best is one of its points, otherwise
   from one final AVERAGES item). With final_sample_shots > 0 the final request also carries one HYQ_COUNTS item at
   the best angles; the decoded bitstring minimizes hyq_qaoa_eval_cost over the observed keys (ties: larger count,
   then smaller key). Pure C99, no mutable global state; the optimizer is borrowed, never destroyed. */
#include "hyq/qaoa.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t qa_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
/* order-sensitive content hash (Trap #35: circuit ids follow content, not just the heap address) */
static uint64_t qa_h64(uint64_t h, uint64_t v) { return qa_mix(h ^ qa_mix(v)); }
static uint64_t qa_hd(uint64_t h, double d) { uint64_t u; if (d == 0.0) d = 0.0; memcpy(&u, &d, sizeof(u)); return qa_h64(h, u); }

static int qa_parity(uint64_t v) {
    v ^= v >> 32; v ^= v >> 16; v ^= v >> 8; v ^= v >> 4; v ^= v >> 2; v ^= v >> 1;
    return (int)(v & 1u);
}
static int qa_popcount(uint64_t v) { int c = 0; while (v) { v &= v - 1u; ++c; } return c; }

enum { QA_OPT, QA_FINAL, QA_DONE, QA_FAILED };

typedef struct {
    hyq_alg base; /* first: base.self == this */
    hyq_qaoa_options o;
    hyq_opt *opt;  /* borrowed */
    int32_t nq, p, np;
    hyq_pauli *orig; size_t norig;     /* caller's cost_H, copied: hyq_qaoa_eval_cost for the decode */
    double e_const;
    hyq_pauli *terms; size_t nterm;    /* merged non-identity, non-zero diagonal terms */
    double max_sc;                     /* max_t |2 c_t|: every cost angle is (2 c_t) gamma_l */
    hyq_observable h_obs;
    hyq_op *ops; hyq_circuit circ;
    /* request */
    hyq_item *items; size_t icap;
    double *pts; size_t pcap, npts;
    hyq_request req; uint64_t req_counter; int awaiting;
    double *E, *V; size_t ecap;
    int fin_avg, fin_cnt;              /* final request layout: [AVERAGES][COUNTS] */
    /* results */
    double *th_best, e_best, v_best;
    int has_best, opt_done, batch_ok, phase, status;
    int has_sample; uint64_t z_best; double c_best;
    uint32_t flags;
    double *vals; hyq_report rep_buf;
    char err[256];
} qaoa_t;

static int qa_fail(qaoa_t *s, int code, const char *msg) {
    s->status = code; s->phase = QA_FAILED;
    snprintf(s->err, sizeof(s->err), "%s", msg);
    return code;
}
static int qa_opt_fail(qaoa_t *s, int code, const char *what) {
    char b[220];
    const char *em = s->opt->error(s->opt->self);
    snprintf(b, sizeof(b), "hyq_qaoa: optimizer %s failed: %.150s", what, em ? em : "(no message)");
    return qa_fail(s, code, b);
}

static double qa_cost(const hyq_pauli *t, size_t n, uint64_t z) {
    double c = 0.0; size_t i;
    for (i = 0; i < n; ++i) c += qa_parity(z & t[i].z) ? -t[i].coeff : t[i].coeff;
    return c;
}

double hyq_qaoa_eval_cost(int32_t nqubits, const hyq_observable *cost_H, uint64_t bitstring) {
    size_t i;
    if (nqubits < 1 || nqubits > 62 || !cost_H || cost_H->nterms == 0 || !cost_H->terms) return NAN;
    if ((bitstring >> nqubits) != 0) return NAN;
    for (i = 0; i < cost_H->nterms; ++i) {
        const hyq_pauli *t = &cost_H->terms[i];
        if (t->x != 0 || (t->z >> nqubits) != 0 || !isfinite(t->coeff)) return NAN;
    }
    return qa_cost(cost_H->terms, cost_H->nterms, bitstring);
}

/* every emitted angle must be finite (Trap #48 candidate): cost (2 c_t) gamma_l, mixer 2 beta_l (X) or beta_l (XY).
   A +-Inf angle makes cos / sin NaN in the backend and silently collapses sampled histograms. */
static int qa_theta_ok(const qaoa_t *s, const double *th) {
    int32_t l;
    for (l = 0; l < s->p; ++l) {
        const double g = th[l], b = th[s->p + l];
        if (!isfinite(g) || !isfinite(b)) return 0;
        if (s->nterm > 0 && !isfinite(s->max_sc * g)) return 0;
        if (s->o.mixer_kind == HYQ_QAOA_MIXER_X && !isfinite(2.0 * b)) return 0;
    }
    return 1;
}

static int qa_ensure(qaoa_t *s, size_t npts) {
    const size_t ni = npts + 1; /* + 1: the final request may carry a COUNTS item */
    if (npts == 0 || npts >= SIZE_MAX / sizeof(hyq_item) || npts > SIZE_MAX / ((size_t)s->np * sizeof(double))) return HYQ_E_MEMORY;
    if (ni > s->icap) {
        hyq_item *it = (hyq_item *)realloc(s->items, ni * sizeof(hyq_item));
        if (!it) return HYQ_E_MEMORY;
        s->items = it; s->icap = ni;
    }
    if (npts > s->pcap) {
        double *pp = (double *)realloc(s->pts, npts * (size_t)s->np * sizeof(double));
        if (!pp) return HYQ_E_MEMORY;
        s->pts = pp; s->pcap = npts;
    }
    if (npts > s->ecap) {
        double *e = (double *)realloc(s->E, npts * sizeof(double)), *v;
        if (!e) return HYQ_E_MEMORY;
        s->E = e;
        v = (double *)realloc(s->V, npts * sizeof(double));
        if (!v) return HYQ_E_MEMORY;
        s->V = v; s->ecap = npts;
    }
    return HYQ_OK;
}

static void qa_avg_item(qaoa_t *s, hyq_item *I, const double *theta) {
    memset(I, 0, sizeof(*I));
    I->circuit = &s->circ; I->theta = theta; I->tail = NULL;
    I->kind = HYQ_AVERAGES; I->fold = 1; I->shots = s->o.shots_per_eval; I->nobs = 1; I->obs = &s->h_obs;
}

static void qa_send(qaoa_t *s, size_t nitems) {
    s->req.id = ++s->req_counter; s->req.nitems = nitems; s->req.items = s->items;
    s->awaiting = 1;
}

/* final request at th_best: [AVERAGES unless the energy is already known][COUNTS if final_sample_shots > 0] */
static int qa_start_final(qaoa_t *s, int need_avg) {
    size_t k = 0;
    int rc;
    s->fin_avg = need_avg; s->fin_cnt = s->o.final_sample_shots > 0;
    if (!s->fin_avg && !s->fin_cnt) { s->phase = QA_DONE; return HYQ_OK; }
    if ((rc = qa_ensure(s, 1)) < 0) return qa_fail(s, rc, "hyq_qaoa: out of memory");
    if (s->fin_avg) qa_avg_item(s, &s->items[k++], s->th_best);
    if (s->fin_cnt) {
        hyq_item *I = &s->items[k++];
        memset(I, 0, sizeof(*I));
        I->circuit = &s->circ; I->theta = s->th_best; I->tail = NULL;
        I->kind = HYQ_COUNTS; I->fold = 1; I->shots = s->o.final_sample_shots; I->nobs = 0; I->obs = NULL;
    }
    s->phase = QA_FINAL;
    qa_send(s, k);
    return HYQ_OK;
}

static int qa_next(void *self, const hyq_request **out) {
    qaoa_t *s = (qaoa_t *)self;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    for (;;) {
        if (s->phase == QA_FAILED) return s->status;
        if (s->phase == QA_DONE) return HYQ_DONE;
        if (s->awaiting) { *out = &s->req; return HYQ_NEED_DATA; }
        if (s->phase == QA_OPT) {
            size_t npts = 0, pt;
            const double *pts = NULL;
            int rc = s->opt->ask(s->opt->self, &npts, &pts);
            if (rc < 0) return qa_opt_fail(s, rc, "ask");
            if (rc == HYQ_DONE || npts == 0) {
                double v = 0.0;
                s->opt_done = 1;
                rc = s->opt->best(s->opt->self, s->th_best, &v);
                if (rc < 0) return qa_opt_fail(s, rc, "best");
                if (!qa_theta_ok(s, s->th_best)) return qa_fail(s, HYQ_E_NUMERIC, "hyq_qaoa: optimizer best returned non-finite parameters or gate angles");
                if (s->nterm == 0) { s->e_best = s->e_const; s->v_best = 0.0; s->has_best = 1; rc = qa_start_final(s, 0); if (rc < 0) return rc; continue; }
                for (pt = 0; s->batch_ok && pt < s->npts; ++pt) /* best is a point of the last batch: reuse its energy */
                    if (memcmp(s->pts + pt * (size_t)s->np, s->th_best, (size_t)s->np * sizeof(double)) == 0) break;
                if (s->batch_ok && pt < s->npts) { s->e_best = s->E[pt]; s->v_best = s->V[pt]; s->has_best = 1; rc = qa_start_final(s, 0); }
                else rc = qa_start_final(s, 1);
                if (rc < 0) return rc;
                continue;
            }
            if (!pts) return qa_fail(s, HYQ_E_ARG, "hyq_qaoa: optimizer returned NULL points");
            if ((rc = qa_ensure(s, npts)) < 0) return qa_fail(s, rc, "hyq_qaoa: out of memory");
            for (pt = 0; pt < npts; ++pt) if (!qa_theta_ok(s, pts + pt * (size_t)s->np)) return qa_fail(s, HYQ_E_NUMERIC, "hyq_qaoa: optimizer asked a non-finite point or gate angle");
            memcpy(s->pts, pts, npts * (size_t)s->np * sizeof(double));
            s->npts = npts; s->batch_ok = 0;
            if (s->nterm == 0) { /* constant cost: no quantum work for the optimizer loop */
                for (pt = 0; pt < npts; ++pt) { s->E[pt] = s->e_const; s->V[pt] = 0.0; }
                if (!s->has_best) { s->e_best = s->e_const; s->v_best = 0.0; s->has_best = 1; memcpy(s->th_best, s->pts, (size_t)s->np * sizeof(double)); }
                rc = s->opt->tell(s->opt->self, s->E, s->V);
                if (rc < 0) return qa_opt_fail(s, rc, "tell");
                continue;
            }
            for (pt = 0; pt < npts; ++pt) qa_avg_item(s, &s->items[pt], s->pts + pt * (size_t)s->np);
            qa_send(s, npts);
            continue;
        }
        return qa_fail(s, HYQ_E_ARG, "hyq_qaoa: invalid state");
    }
}

/* Trap #20 / #31: status first, then every payload invariant */
static int qa_check_avg(qaoa_t *s, const hyq_result *r, size_t k) {
    if (r->status < 0) {
        char b[96]; snprintf(b, sizeof(b), "hyq_qaoa: backend item %lu failed with status %d", (unsigned long)k, (int)r->status);
        return qa_fail(s, r->status, b);
    }
    if (!r->mean || !isfinite(r->mean[0]) || (r->var && !(isfinite(r->var[0]) && r->var[0] >= 0.0)))
        return qa_fail(s, HYQ_E_NUMERIC, "hyq_qaoa: missing or non-finite expectation value");
    if (s->o.shots_per_eval > 0 && !r->var) return qa_fail(s, HYQ_E_NUMERIC, "hyq_qaoa: sampled item without a variance (shots_per_eval > 0)");
    return HYQ_OK;
}
static int qa_check_counts(qaoa_t *s, const hyq_result *r, size_t k) {
    uint64_t sum = 0; size_t j;
    const uint64_t shots = s->o.final_sample_shots;
    if (r->status < 0) {
        char b[96]; snprintf(b, sizeof(b), "hyq_qaoa: backend item %lu failed with status %d", (unsigned long)k, (int)r->status);
        return qa_fail(s, r->status, b);
    }
    if (r->nkeys == 0 || !r->keys || !r->counts) return qa_fail(s, HYQ_E_BACKEND, "hyq_qaoa: COUNTS result without keys/counts");
    for (j = 0; j < r->nkeys; ++j) {
        if ((r->keys[j] >> s->nq) != 0) return qa_fail(s, HYQ_E_BACKEND, "hyq_qaoa: COUNTS key outside 2^nqubits");
        if (j > 0 && r->keys[j] <= r->keys[j - 1]) return qa_fail(s, HYQ_E_BACKEND, "hyq_qaoa: COUNTS keys not strictly ascending");
        if (r->counts[j] > shots - sum) return qa_fail(s, HYQ_E_BACKEND, "hyq_qaoa: COUNTS total exceeds the requested shots");
        sum += r->counts[j];
    }
    if (sum != shots) return qa_fail(s, HYQ_E_BACKEND, "hyq_qaoa: COUNTS total differs from the requested shots");
    return HYQ_OK;
}

static int qa_feed(void *self, const hyq_reply *rep) {
    qaoa_t *s = (qaoa_t *)self;
    size_t k, pt;
    int rc;
    if (s->phase == QA_FAILED) return s->status;
    if (!s->awaiting) return qa_fail(s, HYQ_E_ARG, "hyq_qaoa: feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->req.nitems || (rep->nitems && !rep->results))
        return qa_fail(s, HYQ_E_ARG, "hyq_qaoa: reply does not match the outstanding request");
    if (s->phase == QA_FINAL) {
        k = 0;
        if (s->fin_avg) {
            const hyq_result *r = &rep->results[k];
            if ((rc = qa_check_avg(s, r, k)) < 0) return rc;
            s->e_best = s->e_const + r->mean[0]; s->v_best = r->var ? r->var[0] : 0.0;
            if (!isfinite(s->e_best)) return qa_fail(s, HYQ_E_NUMERIC, "hyq_qaoa: expected cost overflows binary64");
            s->has_best = 1; s->flags |= r->flags; ++k;
        }
        if (s->fin_cnt) {
            const hyq_result *r = &rep->results[k];
            size_t j;
            if ((rc = qa_check_counts(s, r, k)) < 0) return rc;
            s->has_sample = 0; pt = 0;
            for (j = 0; j < r->nkeys; ++j) {
                const double c = qa_cost(s->orig, s->norig, r->keys[j]);
                if (!isfinite(c)) return qa_fail(s, HYQ_E_NUMERIC, "hyq_qaoa: classical cost overflows binary64");
                if (r->counts[j] == 0) continue;
                if (!s->has_sample || c < s->c_best) { s->has_sample = 1; s->c_best = c; s->z_best = r->keys[j]; pt = j; }
                else if (c == s->c_best && r->counts[j] > r->counts[pt]) { s->z_best = r->keys[j]; pt = j; }
            }
            if (!s->has_sample) return qa_fail(s, HYQ_E_BACKEND, "hyq_qaoa: COUNTS result with zero total");
            s->flags |= r->flags;
        }
        s->awaiting = 0; s->phase = QA_DONE;
        return HYQ_OK;
    }
    for (k = 0; k < rep->nitems; ++k) if ((rc = qa_check_avg(s, &rep->results[k], k)) < 0) return rc;
    for (pt = 0; pt < s->npts; ++pt) {
        const hyq_result *r = &rep->results[pt];
        const double e = s->e_const + r->mean[0], v = r->var ? r->var[0] : 0.0;
        if (!isfinite(e) || !isfinite(v)) return qa_fail(s, HYQ_E_NUMERIC, "hyq_qaoa: expected cost or variance overflows binary64");
        s->E[pt] = e; s->V[pt] = v; s->flags |= r->flags;
    }
    s->awaiting = 0;
    for (pt = 0; pt < s->npts; ++pt)
        if (!s->has_best || s->E[pt] < s->e_best) { /* interim only: replaced at opt->best */
            s->e_best = s->E[pt]; s->v_best = s->V[pt]; s->has_best = 1;
            memcpy(s->th_best, s->pts + pt * (size_t)s->np, (size_t)s->np * sizeof(double));
        }
    rc = s->opt->tell(s->opt->self, s->E, s->V);
    if (rc < 0) return qa_opt_fail(s, rc, "tell");
    s->batch_ok = 1;
    return HYQ_OK;
}

static int qa_report(void *self, hyq_report *out) {
    qaoa_t *s = (qaoa_t *)self;
    if (!out) return HYQ_E_ARG;
    if (s->phase == QA_FAILED) return s->status;
    s->vals[0] = s->has_best ? s->e_best : NAN;
    s->vals[1] = s->has_sample ? (double)s->z_best : -1.0;
    s->vals[2] = s->has_sample ? s->c_best : 0.0;
    memcpy(s->vals + 3, s->th_best, (size_t)s->np * sizeof(double));
    s->rep_buf.nvalues = 3 + (size_t)s->np; s->rep_buf.values = s->vals;
    s->rep_buf.error = s->o.shots_per_eval == 0 ? 0.0 : sqrt(s->v_best > 0.0 ? s->v_best : 0.0);
    s->rep_buf.problem_size = s->rep_buf.quantum_size = 1ULL << s->nq;
    s->rep_buf.converged = s->opt_done && s->phase == QA_DONE ? 1 : 0;
    s->rep_buf.flags = s->flags;
    *out = s->rep_buf;
    return HYQ_OK;
}

static const char *qa_error(void *self) { const qaoa_t *s = (const qaoa_t *)self; if (!s) return "hyq_qaoa: NULL handle"; return s->err[0] ? s->err : "hyq_qaoa: no error"; }

static void qa_destroy(void *self) {
    qaoa_t *s = (qaoa_t *)self;
    if (!s) return;
    free(s->orig); free(s->terms); free(s->ops); free(s->items); free(s->pts); free(s->E); free(s->V);
    free(s->th_best); free(s->vals);
    free(s); /* the optimizer is borrowed: never destroyed here */
}

void hyq_qaoa_options_init(hyq_qaoa_options *opts) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    opts->struct_size = sizeof(*opts);
    opts->depth_p = 2;
    opts->mixer_kind = HYQ_QAOA_MIXER_X;
    opts->init_bitstring = 0;
    opts->shots_per_eval = 0;
    opts->final_sample_shots = 0;
    opts->seed = 0;
}

static int qa_cmp_term(const void *a, const void *b) {
    const hyq_pauli *p = (const hyq_pauli *)a, *q = (const hyq_pauli *)b;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return 0;
}

static hyq_op qa_op(int32_t gate, int32_t q0, int32_t q1) {
    hyq_op o;
    int a;
    memset(&o, 0, sizeof(o));
    o.gate = gate; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) { o.a[a].param = -1; o.a[a].scale = 0.0; o.a[a].shift = 0.0; } /* Trap #35 / #39 */
    return o;
}
static hyq_op qa_rot(int32_t gate, int32_t q0, int32_t q1, int32_t param, double scale) {
    hyq_op o = qa_op(gate, q0, q1);
    o.a[0].param = param; o.a[0].scale = scale;
    return o;
}

/* emits the circuit into o (count-only when o == NULL); returns the op count */
static size_t qa_emit(const qaoa_t *s, hyq_op *o) {
    const int32_t nq = s->nq, p = s->p;
    size_t n = 0, t;
    int32_t q, l, pass;
#define QA_PUT(op) do { if (o) o[n] = (op); ++n; } while (0)
    if (s->o.mixer_kind == HYQ_QAOA_MIXER_X) { for (q = 0; q < nq; ++q) QA_PUT(qa_op(HYQ_H, q, 0)); }
    else { for (q = 0; q < nq; ++q) if ((s->o.init_bitstring >> q) & 1u) QA_PUT(qa_op(HYQ_X, q, 0)); }
    for (l = 0; l < p; ++l) {
        for (t = 0; t < s->nterm; ++t) {
            const uint64_t z = s->terms[t].z;
            const double sc = 2.0 * s->terms[t].coeff;
            const int w = qa_popcount(z);
            if (w == 1) { for (q = 0; !((z >> q) & 1u); ++q) {} QA_PUT(qa_rot(HYQ_RZ, q, 0, l, sc)); }
            else if (w == 2) {
                int32_t a, b;
                for (a = 0; !((z >> a) & 1u); ++a) {}
                for (b = a + 1; !((z >> b) & 1u); ++b) {}
                QA_PUT(qa_rot(HYQ_RZZ, a, b, l, sc));
            } else {
                int32_t top = 63;
                while (!((z >> top) & 1u)) --top;
                for (q = 0; q < top; ++q) if ((z >> q) & 1u) QA_PUT(qa_op(HYQ_CX, q, top));
                QA_PUT(qa_rot(HYQ_RZ, top, 0, l, sc));
                for (q = top - 1; q >= 0; --q) if ((z >> q) & 1u) QA_PUT(qa_op(HYQ_CX, q, top));
            }
        }
        if (s->o.mixer_kind == HYQ_QAOA_MIXER_X) { for (q = 0; q < nq; ++q) QA_PUT(qa_rot(HYQ_RX, q, 0, p + l, 2.0)); }
        else {
            for (pass = 0; pass < 2; ++pass)
                for (q = pass; q < (nq == 2 ? 1 : nq); q += 2) {
                    const int32_t b = (q + 1) % nq;
                    const uint64_t m = (1ULL << q) | (1ULL << b);
                    hyq_op xx = qa_rot(HYQ_PAULI_ROT, q, b, p + l, 1.0), yy = qa_rot(HYQ_PAULI_ROT, q, b, p + l, 1.0);
                    xx.x = m; xx.z = 0; yy.x = m; yy.z = m;
                    QA_PUT(xx); QA_PUT(yy);
                }
        }
    }
#undef QA_PUT
    return n;
}

hyq_alg *hyq_qaoa_new(int32_t nqubits, const hyq_observable *cost_H, const hyq_qaoa_options *opts, hyq_opt *opt) {
    qaoa_t *s;
    size_t i, nm, nops;
    hyq_pauli *mt;
    if (nqubits < 1 || nqubits > 62 || !cost_H || cost_H->nterms == 0 || !cost_H->terms || !opts || !opt) return NULL;
    if (opts->struct_size != sizeof(hyq_qaoa_options)) return NULL;
    if (opts->depth_p < 1 || opts->depth_p > HYQ_QAOA_MAX_DEPTH) return NULL;
    if (opts->mixer_kind != HYQ_QAOA_MIXER_X && opts->mixer_kind != HYQ_QAOA_MIXER_XY_RING) return NULL;
    if (opts->mixer_kind == HYQ_QAOA_MIXER_XY_RING && (nqubits < 2 || (opts->init_bitstring >> nqubits) != 0)) return NULL;
    if (opt->abi != HYQ_ABI || !opt->ask || !opt->tell || !opt->best || !opt->error) return NULL;
    for (i = 0; i < cost_H->nterms; ++i) {
        const hyq_pauli *t = &cost_H->terms[i];
        if (t->x != 0 || (t->z >> nqubits) != 0 || !isfinite(t->coeff)) return NULL; /* Trap #19: never mask */
    }
    s = (qaoa_t *)calloc(1, sizeof(qaoa_t));
    if (!s) return NULL;
    s->o = *opts; s->opt = opt; s->nq = nqubits; s->p = opts->depth_p; s->np = 2 * opts->depth_p;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = qa_next; s->base.feed = qa_feed; s->base.report = qa_report; s->base.error = qa_error; s->base.destroy = qa_destroy;
    s->norig = cost_H->nterms;
    s->orig = (hyq_pauli *)malloc(cost_H->nterms * sizeof(hyq_pauli));
    mt = (hyq_pauli *)malloc(cost_H->nterms * sizeof(hyq_pauli));
    s->terms = (hyq_pauli *)malloc(cost_H->nterms * sizeof(hyq_pauli));
    s->th_best = (double *)calloc((size_t)s->np, sizeof(double));
    s->vals = (double *)calloc(3 + (size_t)s->np, sizeof(double));
    if (!s->orig || !mt || !s->terms || !s->th_best || !s->vals) { free(mt); qa_destroy(s); return NULL; }
    memcpy(s->orig, cost_H->terms, cost_H->nterms * sizeof(hyq_pauli));
    /* merge duplicate z masks, strip the identity into e_const, drop exact-zero terms */
    memcpy(mt, cost_H->terms, cost_H->nterms * sizeof(hyq_pauli));
    qsort(mt, cost_H->nterms, sizeof(hyq_pauli), qa_cmp_term);
    for (i = 0, nm = 0; i < cost_H->nterms; ++i) {
        if (nm > 0 && mt[nm - 1].z == mt[i].z) mt[nm - 1].coeff += mt[i].coeff;
        else mt[nm++] = mt[i];
    }
    s->e_const = 0.0;
    for (i = 0; i < nm; ++i) {
        if (!isfinite(mt[i].coeff)) { free(mt); qa_destroy(s); return NULL; }
        if (mt[i].z == 0) s->e_const += mt[i].coeff;
        else if (mt[i].coeff != 0.0) {
            if (!isfinite(2.0 * mt[i].coeff)) { free(mt); qa_destroy(s); return NULL; } /* the RZ / RZZ scale 2 c must be finite */
            if (fabs(2.0 * mt[i].coeff) > s->max_sc) s->max_sc = fabs(2.0 * mt[i].coeff);
            s->terms[s->nterm] = mt[i]; s->terms[s->nterm].x = 0; ++s->nterm;
        }
    }
    free(mt);
    if (!isfinite(s->e_const)) { qa_destroy(s); return NULL; }
    s->h_obs.nterms = s->nterm; s->h_obs.terms = s->terms;
    nops = qa_emit(s, NULL);
    s->ops = (hyq_op *)malloc((nops ? nops : 1) * sizeof(hyq_op));
    if (!s->ops) { qa_destroy(s); return NULL; }
    qa_emit(s, s->ops);
    {   /* Trap #35: content hash of every circuit-defining op plus the seed. No heap address: ids are identical
           across processes (ASLR) and handles, so seed-keyed backend randomness (NoisySim Pauli twirl) replays;
           different content always hashes differently, and identical content is the identical circuit */
        uint64_t h = qa_h64(0x9A0AULL, opts->seed); h = qa_h64(h, (uint64_t)(uint32_t)nqubits); h = qa_h64(h, (uint64_t)(uint32_t)s->np); h = qa_h64(h, (uint64_t)nops);
        for (i = 0; i < nops; ++i) {
            const hyq_op *o = &s->ops[i];
            int a;
            h = qa_h64(h, (uint64_t)(uint32_t)o->gate); h = qa_h64(h, (uint64_t)(uint32_t)o->q[0]); h = qa_h64(h, (uint64_t)(uint32_t)o->q[1]);
            h = qa_h64(h, o->x); h = qa_h64(h, o->z);
            for (a = 0; a < 3; ++a) { h = qa_h64(h, (uint64_t)(uint32_t)o->a[a].param); h = qa_hd(h, o->a[a].scale); h = qa_hd(h, o->a[a].shift); }
        }
        if (h == 0 || h > UINT64_MAX - 3) h = (h >> 1) | 1ULL;
        s->circ.id = h;
    }
    s->circ.nqubits = nqubits; s->circ.nparams = s->np; s->circ.nops = nops; s->circ.ops = s->ops;
    s->phase = QA_OPT;
    return &s->base;
}
