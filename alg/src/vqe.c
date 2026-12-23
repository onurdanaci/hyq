/* alg/src/vqe.c - hyq_vqe: variational ground-state energy with a borrowed ask/tell optimizer.

   H is merged (duplicate (x, z) terms summed) and split into a classical identity constant E_const plus the
   non-identity terms. shots_per_group == 0 measures <H_non_id> directly (one item per point, HYQ_FLAG_EXACT from
   the backend); shots_per_group > 0 measures qubit-wise-commuting cliques (group_commuting = 1) or single terms
   (group_commuting = 0) through parameter-free basis tails (X -> H; Y -> SDG then H; Z -> none) as diagonal
   observables. Every item is HYQ_AVERAGES with fold = 1 so hyq_zne_new / hyq_readout_fix_new compose.
   When the optimizer reports done, opt->best is required to succeed with finite parameters; E is then reported at
   exactly those parameters: reused from the last batch when opt->best returns (bitwise) one of its points, else
   from one final evaluation batch (SPSA's best is never an evaluated point, so it always gets a fresh one). Pure C99, no mutable global state; the optimizer is borrowed, never destroyed. */
#include "hyq/alg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t ve_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

enum { VE_OPT, VE_FINAL, VE_DONE, VE_FAILED };

typedef struct {
    hyq_alg base; /* first: base.self == this */
    hyq_vqe_options o;
    hyq_opt *opt;  /* borrowed */
    int32_t nq, np;
    hyq_op *aops; hyq_circuit ansatz;
    double e_const;
    size_t nterm;                      /* non-identity terms */
    hyq_pauli *terms;                  /* merged non-identity terms (exact mode observable) */
    hyq_observable h_obs;
    size_t C;                          /* groups per point (0 when H is identity-only) */
    hyq_circuit *tails;                /* [C] (NULL tail encoded by nops == 0) */
    hyq_op *tops;                      /* [C * 2 * nq] */
    hyq_pauli *gterms;                 /* rotated diagonal terms, grouped */
    hyq_observable *gobs;              /* [C] */
    /* request */
    hyq_item *items; size_t icap;
    double *pts; size_t pcap, npts;
    hyq_request req; uint64_t req_counter; int awaiting;
    double *E, *V; size_t ecap;
    /* results */
    double *th_best, e_best, v_best;
    int has_best, opt_done, batch_ok, phase, status; /* batch_ok: s->pts / E / V hold a fully fed batch */
    uint32_t flags;
    double *vals; hyq_report rep_buf;
    char err[256];
} vqe_t;

static int ve_fail(vqe_t *s, int code, const char *msg) {
    s->status = code; s->phase = VE_FAILED;
    snprintf(s->err, sizeof(s->err), "%s", msg);
    return code;
}

static int ve_gate_ok(int32_t g) { return g >= HYQ_H && g <= HYQ_PAULI_ROT; }
static int ve_is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int ve_nang(int32_t g) { return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0; }

static int ve_cmp_term(const void *a, const void *b) {
    const hyq_pauli *p = (const hyq_pauli *)a, *q = (const hyq_pauli *)b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return 0;
}

static int ve_ensure(vqe_t *s, size_t npts) {
    const size_t ni = npts * s->C;
    if (ni > s->icap) {
        hyq_item *it = (hyq_item *)realloc(s->items, ni * sizeof(hyq_item));
        if (!it) return HYQ_E_MEMORY;
        s->items = it; s->icap = ni;
    }
    if (npts > s->pcap) {
        double *p = (double *)realloc(s->pts, (npts * (size_t)(s->np ? s->np : 1)) * sizeof(double));
        if (!p) return HYQ_E_MEMORY;
        s->pts = p; s->pcap = npts;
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

static void ve_build_request(vqe_t *s) {
    size_t p, c, k = 0;
    for (p = 0; p < s->npts; ++p)
        for (c = 0; c < s->C; ++c, ++k) {
            hyq_item *I = &s->items[k];
            I->circuit = &s->ansatz; I->theta = s->pts + p * (size_t)s->np;
            I->kind = HYQ_AVERAGES; I->fold = 1; I->nobs = 1;
            if (s->o.shots_per_group == 0) { I->tail = NULL; I->shots = 0; I->obs = &s->h_obs; }
            else { I->tail = s->tails[c].nops ? &s->tails[c] : NULL; I->shots = s->o.shots_per_group; I->obs = &s->gobs[c]; }
        }
    s->req.id = ++s->req_counter; s->req.nitems = k; s->req.items = s->items;
    s->awaiting = 1;
}

static int ve_next(void *self, const hyq_request **out) {
    vqe_t *s = (vqe_t *)self;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    for (;;) {
        if (s->phase == VE_FAILED) return s->status;
        if (s->phase == VE_DONE) return HYQ_DONE;
        if (s->awaiting) { *out = &s->req; return HYQ_NEED_DATA; }
        if (s->phase == VE_OPT) {
            size_t npts = 0; const double *pts = NULL; int rc = s->opt->ask(s->opt->self, &npts, &pts), r2;
            if (rc < 0) { char b[200]; snprintf(b, sizeof(b), "hyq_vqe: optimizer ask failed: %.150s", s->opt->error(s->opt->self)); return ve_fail(s, rc, b); }
            if (rc == HYQ_DONE || npts == 0) {
                double v = 0.0; size_t i, p;
                s->opt_done = 1;
                r2 = s->opt->best(s->opt->self, s->th_best, &v);
                if (r2 < 0) { char b[200]; snprintf(b, sizeof(b), "hyq_vqe: optimizer best failed: %.150s", s->opt->error(s->opt->self)); return ve_fail(s, r2, b); }
                for (i = 0; i < (size_t)s->np; ++i) if (!isfinite(s->th_best[i])) return ve_fail(s, HYQ_E_NUMERIC, "hyq_vqe: optimizer best returned non-finite parameters");
                if (s->C == 0) { s->e_best = s->e_const; s->v_best = 0.0; s->has_best = 1; s->phase = VE_DONE; continue; }
                for (p = 0; s->batch_ok && p < s->npts; ++p) /* best is a point of the last evaluated batch: reuse its E */
                    if (s->np == 0 || memcmp(s->pts + p * (size_t)s->np, s->th_best, (size_t)s->np * sizeof(double)) == 0) break;
                if (s->batch_ok && p < s->npts) { s->e_best = s->E[p]; s->v_best = s->V[p]; s->has_best = 1; s->phase = VE_DONE; continue; }
                {
                    if ((r2 = ve_ensure(s, 1)) < 0) return ve_fail(s, r2, "hyq_vqe: out of memory");
                    if (s->np) memcpy(s->pts, s->th_best, (size_t)s->np * sizeof(double));
                    s->npts = 1; s->phase = VE_FINAL;
                    ve_build_request(s);
                    continue;
                }
            }
            if (!pts) return ve_fail(s, HYQ_E_ARG, "hyq_vqe: optimizer returned NULL points");
            if ((r2 = ve_ensure(s, npts)) < 0) return ve_fail(s, r2, "hyq_vqe: out of memory");
            {
                size_t i;
                for (i = 0; i < npts * (size_t)s->np; ++i) if (!isfinite(pts[i])) return ve_fail(s, HYQ_E_NUMERIC, "hyq_vqe: optimizer asked a non-finite point");
            }
            if (s->np) memcpy(s->pts, pts, npts * (size_t)s->np * sizeof(double));
            s->npts = npts; s->batch_ok = 0;
            if (s->C == 0) { /* identity-only H: no quantum work */
                size_t p;
                for (p = 0; p < npts; ++p) { s->E[p] = s->e_const; s->V[p] = 0.0; }
                rc = s->opt->tell(s->opt->self, s->E, s->V);
                if (rc < 0) { char b[200]; snprintf(b, sizeof(b), "hyq_vqe: optimizer tell failed: %.150s", s->opt->error(s->opt->self)); return ve_fail(s, rc, b); }
                if (!s->has_best || s->e_const < s->e_best) { s->e_best = s->e_const; s->v_best = 0.0; s->has_best = 1; if (s->np) memcpy(s->th_best, s->pts, (size_t)s->np * sizeof(double)); }
                continue;
            }
            ve_build_request(s);
            continue;
        }
        return ve_fail(s, HYQ_E_ARG, "hyq_vqe: invalid state");
    }
}

static int ve_feed(void *self, const hyq_reply *rep) {
    vqe_t *s = (vqe_t *)self; size_t k, p, c;
    if (s->phase == VE_FAILED) return s->status;
    if (!s->awaiting) return ve_fail(s, HYQ_E_ARG, "hyq_vqe: feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->req.nitems || (rep->nitems && !rep->results))
        return ve_fail(s, HYQ_E_ARG, "hyq_vqe: reply does not match the outstanding request");
    for (k = 0; k < rep->nitems; ++k) {
        const hyq_result *r = &rep->results[k];
        if (r->status < 0) {
            char b[96]; snprintf(b, sizeof(b), "hyq_vqe: backend item %lu failed with status %d", (unsigned long)k, (int)r->status);
            return ve_fail(s, r->status, b);
        }
        if (!r->mean || !isfinite(r->mean[0]) || (r->var && !(isfinite(r->var[0]) && r->var[0] >= 0.0)))
            return ve_fail(s, HYQ_E_NUMERIC, "hyq_vqe: missing or non-finite expectation value");
        if (s->o.shots_per_group > 0 && !r->var) return ve_fail(s, HYQ_E_NUMERIC, "hyq_vqe: sampled item without a variance (shots_per_group > 0)");
        s->flags |= r->flags;
    }
    for (p = 0; p < s->npts; ++p) {
        double e = s->e_const, v = 0.0;
        for (c = 0; c < s->C; ++c) { const hyq_result *r = &rep->results[p * s->C + c]; e += r->mean[0]; if (r->var) v += r->var[0]; }
        if (!isfinite(e) || !isfinite(v)) return ve_fail(s, HYQ_E_NUMERIC, "hyq_vqe: energy or variance sum overflows binary64");
        s->E[p] = e; s->V[p] = v;
    }
    s->awaiting = 0;
    if (s->phase == VE_FINAL) {
        s->e_best = s->E[0]; s->v_best = s->V[0]; s->has_best = 1;
        s->phase = VE_DONE;
        return HYQ_OK;
    }
    for (p = 0; p < s->npts; ++p)
        if (!s->has_best || s->E[p] < s->e_best) { /* interim only: replaced by the final evaluation at opt->best */
            s->e_best = s->E[p]; s->v_best = s->V[p]; s->has_best = 1;
            if (s->np) memcpy(s->th_best, s->pts + p * (size_t)s->np, (size_t)s->np * sizeof(double));
        }
    {
        const int rc = s->opt->tell(s->opt->self, s->E, s->V);
        if (rc < 0) { char b[200]; snprintf(b, sizeof(b), "hyq_vqe: optimizer tell failed: %.150s", s->opt->error(s->opt->self)); return ve_fail(s, rc, b); }
    }
    s->batch_ok = 1;
    return HYQ_OK;
}

static int ve_report(void *self, hyq_report *out) {
    vqe_t *s = (vqe_t *)self;
    if (!out) return HYQ_E_ARG;
    if (s->phase == VE_FAILED) return s->status;
    s->vals[0] = s->has_best ? s->e_best : NAN;
    if (s->np) memcpy(s->vals + 1, s->th_best, (size_t)s->np * sizeof(double));
    s->rep_buf.nvalues = 1 + (size_t)s->np; s->rep_buf.values = s->vals;
    s->rep_buf.error = s->o.shots_per_group == 0 ? 0.0 : sqrt(s->v_best > 0.0 ? s->v_best : 0.0);
    s->rep_buf.problem_size = s->rep_buf.quantum_size = 1ULL << s->nq;
    s->rep_buf.converged = s->opt_done && s->phase == VE_DONE ? 1 : 0;
    s->rep_buf.flags = s->flags;
    *out = s->rep_buf;
    return HYQ_OK;
}

static const char *ve_error(void *self) { const vqe_t *s = (const vqe_t *)self; if (!s) return "hyq_vqe: NULL handle"; return s->err[0] ? s->err : "hyq_vqe: no error"; }

static void ve_destroy(void *self) {
    vqe_t *s = (vqe_t *)self;
    if (!s) return;
    free(s->aops); free(s->terms); free(s->tails); free(s->tops); free(s->gterms); free(s->gobs); free(s->items);
    free(s->pts); free(s->E); free(s->V); free(s->th_best); free(s->vals);
    free(s); /* the optimizer is borrowed: never destroyed here */
}

void hyq_vqe_options_init(hyq_vqe_options *opts) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    opts->struct_size = sizeof(*opts);
    opts->shots_per_group = 0;
    opts->group_commuting = 1;
    opts->seed = 0;
}

hyq_alg *hyq_vqe_new(const hyq_circuit *ansatz, const hyq_observable *H, hyq_opt *opt, const hyq_vqe_options *opts) {
    vqe_t *s; size_t i, k, nm; int32_t nq; uint64_t qm;
    hyq_pauli *mt;
    if (!ansatz || !H || !opt || !opts) return NULL;
    if (opts->struct_size != sizeof(hyq_vqe_options)) return NULL;
    if (opt->abi != HYQ_ABI || !opt->ask || !opt->tell || !opt->best || !opt->error) return NULL;
    if (opts->group_commuting != 0 && opts->group_commuting != 1) return NULL;
    nq = ansatz->nqubits;
    if (nq < 1 || nq > 63 || ansatz->nparams < 0 || (ansatz->nops > 0 && !ansatz->ops)) return NULL;
    qm = (1ULL << nq) - 1ULL;
    for (i = 0; i < ansatz->nops; ++i) {
        const hyq_op *o = &ansatz->ops[i]; int a, na;
        if (!ve_gate_ok(o->gate) || o->q[0] < 0 || o->q[0] >= nq) return NULL;
        if (ve_is2q(o->gate) && (o->q[1] < 0 || o->q[1] >= nq || o->q[1] == o->q[0])) return NULL;
        if (o->gate == HYQ_PAULI_ROT && (((o->x | o->z) & ~qm) != 0 || (o->x | o->z) == 0)) return NULL;
        na = ve_nang(o->gate);
        for (a = 0; a < na; ++a) {
            if (!isfinite(o->a[a].scale) || !isfinite(o->a[a].shift)) return NULL;
            if (o->a[a].param >= ansatz->nparams) return NULL;
        }
    }
    if (H->nterms == 0 || !H->terms) return NULL;
    for (i = 0; i < H->nterms; ++i) if (((H->terms[i].x | H->terms[i].z) & ~qm) != 0 || !isfinite(H->terms[i].coeff)) return NULL;

    s = (vqe_t *)calloc(1, sizeof(vqe_t));
    if (!s) return NULL;
    s->o = *opts; s->opt = opt; s->nq = nq; s->np = ansatz->nparams;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = ve_next; s->base.feed = ve_feed; s->base.report = ve_report; s->base.error = ve_error; s->base.destroy = ve_destroy;
    s->aops = (hyq_op *)malloc((ansatz->nops ? ansatz->nops : 1) * sizeof(hyq_op));
    s->th_best = (double *)calloc((size_t)(s->np ? s->np : 1), sizeof(double));
    s->vals = (double *)calloc(1 + (size_t)s->np, sizeof(double));
    mt = (hyq_pauli *)malloc(H->nterms * sizeof(hyq_pauli));
    if (!s->aops || !s->th_best || !s->vals || !mt) { free(mt); ve_destroy(s); return NULL; }
    if (ansatz->nops) memcpy(s->aops, ansatz->ops, ansatz->nops * sizeof(hyq_op));
    s->ansatz.id = ve_mix((uint64_t)(uintptr_t)s ^ 0x5eedA25AULL ^ opts->seed); if (!s->ansatz.id) s->ansatz.id = 1;
    s->ansatz.nqubits = nq; s->ansatz.nparams = s->np; s->ansatz.nops = ansatz->nops; s->ansatz.ops = s->aops;

    /* merge duplicate terms, strip identity into E_const */
    memcpy(mt, H->terms, H->nterms * sizeof(hyq_pauli));
    qsort(mt, H->nterms, sizeof(hyq_pauli), ve_cmp_term);
    for (i = 0, nm = 0; i < H->nterms; ++i) {
        if (nm > 0 && mt[nm - 1].x == mt[i].x && mt[nm - 1].z == mt[i].z) mt[nm - 1].coeff += mt[i].coeff;
        else mt[nm++] = mt[i];
    }
    s->e_const = 0.0;
    s->terms = (hyq_pauli *)malloc(nm * sizeof(hyq_pauli));
    if (!s->terms) { free(mt); ve_destroy(s); return NULL; }
    for (i = 0; i < nm; ++i) {
        if (!isfinite(mt[i].coeff)) { free(mt); ve_destroy(s); return NULL; }
        if ((mt[i].x | mt[i].z) == 0) s->e_const += mt[i].coeff;
        else s->terms[s->nterm++] = mt[i];
    }
    free(mt);
    if (!isfinite(s->e_const)) { ve_destroy(s); return NULL; }
    s->h_obs.nterms = s->nterm; s->h_obs.terms = s->terms;

    /* measurement groups */
    if (s->nterm == 0) s->C = 0;
    else if (opts->shots_per_group == 0) s->C = 1;
    else {
        uint64_t *gx = (uint64_t *)malloc(s->nterm * sizeof(uint64_t)), *gz = (uint64_t *)malloc(s->nterm * sizeof(uint64_t));
        size_t *gof = (size_t *)malloc(s->nterm * sizeof(size_t)), *cnt, c, ng = 0;
        if (!gx || !gz || !gof) { free(gx); free(gz); free(gof); ve_destroy(s); return NULL; }
        for (k = 0; k < s->nterm; ++k) {
            const uint64_t tx = s->terms[k].x, tz = s->terms[k].z, ts = tx | tz;
            for (c = 0; c < ng && opts->group_commuting; ++c) {
                const uint64_t ov = ts & (gx[c] | gz[c]);
                if ((((tx ^ gx[c]) | (tz ^ gz[c])) & ov) == 0) break; /* qubit-wise commuting with the clique */
            }
            if (c == ng || !opts->group_commuting) { c = ng++; gx[c] = 0; gz[c] = 0; }
            gx[c] |= tx; gz[c] |= tz; gof[k] = c;
        }
        s->C = ng;
        s->tails = (hyq_circuit *)calloc(ng, sizeof(hyq_circuit));
        s->tops = (hyq_op *)calloc(ng * 2 * (size_t)nq, sizeof(hyq_op));
        s->gterms = (hyq_pauli *)malloc(s->nterm * sizeof(hyq_pauli));
        s->gobs = (hyq_observable *)calloc(ng, sizeof(hyq_observable));
        cnt = (size_t *)calloc(ng + 1, sizeof(size_t));
        if (!s->tails || !s->tops || !s->gterms || !s->gobs || !cnt) { free(gx); free(gz); free(gof); free(cnt); ve_destroy(s); return NULL; }
        for (k = 0; k < s->nterm; ++k) cnt[gof[k] + 1]++;
        for (c = 0; c < ng; ++c) cnt[c + 1] += cnt[c];
        for (c = 0; c < ng; ++c) { s->gobs[c].terms = s->gterms + cnt[c]; s->gobs[c].nterms = 0; }
        for (k = 0; k < s->nterm; ++k) {
            hyq_observable *ob = &s->gobs[gof[k]];
            hyq_pauli *t = (hyq_pauli *)ob->terms + ob->nterms++;
            t->x = 0ULL; t->z = s->terms[k].x | s->terms[k].z; t->coeff = s->terms[k].coeff;
        }
        for (c = 0; c < ng; ++c) {
            hyq_op *o = s->tops + c * 2 * (size_t)nq; size_t no = 0; int32_t q, a;
            for (q = 0; q < nq; ++q) {
                const int bx = (int)((gx[c] >> q) & 1), bz = (int)((gz[c] >> q) & 1);
                if (!bx) continue;
                if (bz) { memset(&o[no], 0, sizeof(hyq_op)); o[no].gate = HYQ_SDG; o[no].q[0] = q; for (a = 0; a < 3; ++a) o[no].a[a].param = -1; ++no; }
                memset(&o[no], 0, sizeof(hyq_op)); o[no].gate = HYQ_H; o[no].q[0] = q; for (a = 0; a < 3; ++a) o[no].a[a].param = -1; ++no;
            }
            s->tails[c].id = ve_mix((uint64_t)(uintptr_t)s ^ (0x7A11ULL << 24) ^ opts->seed) + 1 + c;
            if (!s->tails[c].id) s->tails[c].id = 1;
            s->tails[c].nqubits = nq; s->tails[c].nparams = 0; s->tails[c].nops = no; s->tails[c].ops = o;
        }
        free(gx); free(gz); free(gof); free(cnt);
    }
    s->phase = VE_OPT;
    return &s->base;
}
