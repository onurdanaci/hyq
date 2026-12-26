/* alg/src/qng_varqite.c - quantum natural gradient and McLachlan VarQITE (r023c, include/hyq/adaptive.h).
   The ansatz is lowered to untied Pauli-rotation occurrences; each iteration measures E, the parameter-shift
   gradient and the Fubini-Study metric (DIAG / BLOCK_DIAG / FULL) in ONE request, then solves
   (g_PSD + lambda I) dtheta = -alpha grad E. Shared <H> / tail / QWC helpers come from ex_internal.h (r023b).
   Pure C99, no mutable global state. */
#include "hyq/adaptive.h"
#include "ex_internal.h"
#include "adaptive_internal.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QN_PI 3.14159265358979323846

enum { QN_QNG = 1, QN_VARQITE = 2 };
enum { QN_RUN, QN_DONE, QN_FAILED };

typedef struct { int32_t p; double s, b; uint64_t x, z; size_t t; } qn_occ; /* t: ASAP time of the occurrence */

typedef struct {
    hyq_alg base;
    int kind;
    int32_t nq, P;                 /* qubits, ansatz parameters */
    size_t U;                      /* active occurrences */
    qn_occ *occ;
    hyq_owned_circuit *low;        /* lowered circuit, nparams = U */
    hyq__ex_hplan hp;
    int32_t metric, mode, clip, mono, max_bt;
    size_t max_steps;
    double eta, lambda, gtol;
    uint64_t shots, mshots;
    /* overlap (DIAG / FULL) */
    hyq_owned_circuit *ovc; hyq_pauli *ovterms; hyq_observable ovobs; int ov_counts;
    /* BLOCK_DIAG */
    size_t nblk; size_t *blk_start, *blk_occ;  /* occurrences of block b: blk_occ[blk_start[b] .. blk_start[b+1]) */
    hyq_owned_circuit **blk_pre, **blk_tail; hyq_pauli *blk_terms; hyq_observable *blk_single;
    size_t *blk_soff, *blk_cnt;              /* block b: observables blk_single[blk_soff[b] .. + blk_cnt[b]) */
    /* iteration */
    int phase, status, awaiting;
    double *th, *th_try, *delta, *grad, *g, *thu;   /* thu: theta~ at th_try */
    double E_cur, E_try, ginf;
    int bt, have_cur;
    size_t k;
    double *traj; size_t ntraj, tcap;
    hyq_item *items; size_t nitems, icap;
    double *ithetas; size_t ithcap;
    hyq_request req; uint64_t req_id;
    uint32_t flags;
    double *vals; hyq_report rep;
    char err[256];
} qn_t;

static const char *qn_name(const qn_t *s) { return s->kind == QN_QNG ? "hyq_qng" : "hyq_varqite"; }

static int qn_fail(qn_t *s, int code, const char *msg) {
    s->status = code; s->phase = QN_FAILED; s->awaiting = 0;
    snprintf(s->err, sizeof(s->err), "%s: %s", qn_name(s), msg);
    return code;
}

/* ================================================================== lowering */
static void qn_scrub(hyq_op *o) { int a; for (a = 0; a < 3; ++a) { o->a[a].param = -1; o->a[a].scale = 0.0; o->a[a].shift = 0.0; o->a[a].reserved = 0; } }

typedef struct { hyq_op *ops; size_t n, cap; qn_occ *occ; size_t nocc, ocap; } qn_bld;

static int qn_push_op(qn_bld *b, const hyq_op *o) {
    if (b->n == b->cap) {
        size_t nc = b->cap ? 2 * b->cap : 64;
        hyq_op *p = (hyq_op *)realloc(b->ops, nc * sizeof(hyq_op));
        if (!p) return HYQ_E_MEMORY;
        b->ops = p; b->cap = nc;
    }
    b->ops[b->n++] = *o;
    return HYQ_OK;
}

/* emit one rotation gate g (RX / RY / RZ / RZZ / PAULI_ROT) with angle sign * a */
static int qn_rot(qn_bld *b, int32_t g, int32_t q0, int32_t q1, uint64_t x, uint64_t z, const hyq_angle *a, double sign) {
    hyq_op o;
    memset(&o, 0, sizeof(o));
    qn_scrub(&o);
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    if (g == HYQ_PAULI_ROT) { o.x = x; o.z = z; }
    if (a->param >= 0 && a->scale != 0.0) {
        qn_occ *oc;
        if (b->nocc == b->ocap) {
            size_t nc = b->ocap ? 2 * b->ocap : 32;
            qn_occ *p = (qn_occ *)realloc(b->occ, nc * sizeof(qn_occ));
            if (!p) return HYQ_E_MEMORY;
            b->occ = p; b->ocap = nc;
        }
        oc = &b->occ[b->nocc];
        oc->p = a->param; oc->s = sign * a->scale; oc->b = sign * a->shift; oc->t = 0;
        if (g == HYQ_RX) { oc->x = 1ULL << q0; oc->z = 0; }
        else if (g == HYQ_RY) { oc->x = 1ULL << q0; oc->z = 1ULL << q0; }
        else if (g == HYQ_RZ) { oc->x = 0; oc->z = 1ULL << q0; }
        else if (g == HYQ_RZZ) { oc->x = 0; oc->z = (1ULL << q0) | (1ULL << q1); }
        else { oc->x = x; oc->z = z; }
        if (!isfinite(oc->s) || !isfinite(oc->b)) return HYQ_E_ARG;
        o.a[0].param = (int32_t)b->nocc; o.a[0].scale = 1.0; o.a[0].shift = 0.0;
        b->nocc++;
    } else {
        o.a[0].shift = sign * a->shift; /* constant: (param < 0 or scale == 0) => angle = shift */
        if (!isfinite(o.a[0].shift)) return HYQ_E_ARG;
    }
    return qn_push_op(b, &o);
}

static uint64_t qn_support(const hyq_op *o) {
    uint64_t m = 0;
    if (o->gate == HYQ_PAULI_ROT) return o->x | o->z;
    if (o->q[0] >= 0) m |= 1ULL << o->q[0];
    if ((o->gate == HYQ_CX || o->gate == HYQ_CZ || o->gate == HYQ_ECR || o->gate == HYQ_SWAP || o->gate == HYQ_RZZ) && o->q[1] >= 0)
        m |= 1ULL << o->q[1];
    return m;
}

/* lower A into s->low / s->occ and the ASAP layers; *times_out[i] = ASAP time of lowered op i */
static int qn_lower(qn_t *s, const hyq_circuit *A, size_t **times_out, hyq_op **ops_out, size_t *nops_out) {
    qn_bld b;
    size_t i, *tm = NULL;
    int rc = HYQ_OK;
    size_t last[64];
    memset(&b, 0, sizeof(b));
    for (i = 0; i < A->nops && rc == HYQ_OK; ++i) {
        const hyq_op *o = &A->ops[i];
        const int32_t q0 = o->q[0], q1 = o->q[1];
        switch (o->gate) {
        case HYQ_RX: case HYQ_RY: case HYQ_RZ: rc = qn_rot(&b, o->gate, q0, -1, 0, 0, &o->a[0], 1.0); break;
        case HYQ_RZZ: rc = qn_rot(&b, HYQ_RZZ, q0, q1, 0, 0, &o->a[0], 1.0); break;
        case HYQ_PAULI_ROT: rc = qn_rot(&b, HYQ_PAULI_ROT, q0, q1, o->x, o->z, &o->a[0], 1.0); break;
        case HYQ_PRX: /* RZ(-a1); RX(a0); RZ(+a1) */
            rc = qn_rot(&b, HYQ_RZ, q0, -1, 0, 0, &o->a[1], -1.0);
            if (rc == HYQ_OK) rc = qn_rot(&b, HYQ_RX, q0, -1, 0, 0, &o->a[0], 1.0);
            if (rc == HYQ_OK) rc = qn_rot(&b, HYQ_RZ, q0, -1, 0, 0, &o->a[1], 1.0);
            break;
        case HYQ_U3: /* RZ(a2); RY(a0); RZ(a1) */
            rc = qn_rot(&b, HYQ_RZ, q0, -1, 0, 0, &o->a[2], 1.0);
            if (rc == HYQ_OK) rc = qn_rot(&b, HYQ_RY, q0, -1, 0, 0, &o->a[0], 1.0);
            if (rc == HYQ_OK) rc = qn_rot(&b, HYQ_RZ, q0, -1, 0, 0, &o->a[1], 1.0);
            break;
        default: {
            hyq_op c = *o;
            qn_scrub(&c);
            if (c.gate != HYQ_PAULI_ROT) { c.x = 0; c.z = 0; }
            rc = qn_push_op(&b, &c);
        }
        }
    }
    if (rc == HYQ_OK) {
        hyq_circuit lc;
        lc.id = 1; lc.nqubits = A->nqubits; lc.nparams = (int32_t)b.nocc; lc.nops = b.n; lc.ops = b.ops;
        if (b.nocc > (size_t)INT32_MAX - 1) rc = HYQ_E_ARG;
        else rc = hyq_owned_circuit_new(&lc, &s->low);
    }
    if (rc == HYQ_OK) { /* ASAP times */
        size_t u = 0;
        tm = (size_t *)malloc((b.n ? b.n : 1) * sizeof(size_t));
        if (!tm) rc = HYQ_E_MEMORY;
        for (i = 0; i < 64; ++i) last[i] = 0;
        for (i = 0; rc == HYQ_OK && i < b.n; ++i) {
            const uint64_t m = qn_support(&b.ops[i]);
            size_t t = 0; int q;
            for (q = 0; q < 64; ++q) if (((m >> q) & 1) && last[q] > t) t = last[q];
            tm[i] = t + 1;
            for (q = 0; q < 64; ++q) if ((m >> q) & 1) last[q] = t + 1;
            if (b.ops[i].a[0].param >= 0 && hyq__ex_nangles(b.ops[i].gate) == 1) b.occ[u++].t = t + 1;
        }
    }
    if (rc < 0) { free(b.ops); free(b.occ); free(tm); return rc; }
    s->occ = b.occ; s->U = b.nocc;
    *times_out = tm; *ops_out = b.ops; *nops_out = b.n;
    return HYQ_OK;
}

/* ================================================================== overlap circuits */
static int qn_concat_adj(const hyq_circuit *L, hyq_owned_circuit **out) {
    hyq_owned_circuit *adj = NULL;
    const hyq_circuit *Ad;
    hyq_op *ops;
    size_t i;
    int a, rc;
    hyq_circuit c;
    if ((rc = hyq_prim_adjoint_new(L, &adj)) < 0) return rc;
    Ad = hyq_owned_circuit_get(adj);
    ops = (hyq_op *)malloc((L->nops + Ad->nops + 1) * sizeof(hyq_op));
    if (!ops) { hyq_owned_circuit_destroy(adj); return HYQ_E_MEMORY; }
    if (L->nops) memcpy(ops, L->ops, L->nops * sizeof(hyq_op));
    for (i = 0; i < Ad->nops; ++i) {
        hyq_op *o = &ops[L->nops + i];
        *o = Ad->ops[i];
        for (a = 0; a < 3; ++a) if (o->a[a].param >= 0) o->a[a].param += L->nparams;
    }
    c.id = 1; c.nqubits = L->nqubits; c.nparams = 2 * L->nparams; c.nops = L->nops + Ad->nops; c.ops = ops;
    rc = hyq_owned_circuit_new(&c, out);
    free(ops);
    hyq_owned_circuit_destroy(adj);
    return rc;
}

static int qn_overlap_setup(qn_t *s) {
    const hyq_circuit *L = hyq_owned_circuit_get(s->low);
    const int32_t n = s->nq;
    size_t m, nt;
    int rc;
    if (s->mode == 1) {
        if (s->mshots == 0 && n > 12) return HYQ_E_ARG;
        if ((rc = qn_concat_adj(L, &s->ovc)) < 0) return rc;
        if (s->mshots > 0) { s->ov_counts = 1; return HYQ_OK; }
        nt = (size_t)1 << n;
        s->ovterms = (hyq_pauli *)malloc(nt * sizeof(hyq_pauli));
        if (!s->ovterms) return HYQ_E_MEMORY;
        for (m = 0; m < nt; ++m) { s->ovterms[m].x = 0; s->ovterms[m].z = (uint64_t)m; s->ovterms[m].coeff = 1.0 / (double)nt; }
    } else if (s->mode == 2) {
        if (n > 31 || (s->mshots == 0 && n > 6)) return HYQ_E_ARG;
        if ((rc = hyq_prim_destructive_swap_new(L, L, &s->ovc)) < 0) return rc;
        if (s->mshots > 0) { s->ov_counts = 1; return HYQ_OK; }
        nt = (size_t)1 << (2 * n);
        s->ovterms = (hyq_pauli *)malloc(nt * sizeof(hyq_pauli));
        if (!s->ovterms) return HYQ_E_MEMORY;
        for (m = 0; m < nt; ++m) {
            uint64_t z = 0; double c = 1.0 / (double)((size_t)1 << n); size_t r = m; int32_t q;
            for (q = 0; q < n; ++q, r >>= 2) {
                const size_t d = r & 3;
                if (d == 1) z |= 1ULL << q;
                else if (d == 2) z |= 1ULL << (n + q);
                else if (d == 3) { z |= (1ULL << q) | (1ULL << (n + q)); c = -c; }
            }
            s->ovterms[m].x = 0; s->ovterms[m].z = z; s->ovterms[m].coeff = c;
        }
    } else if (s->mode == 3) {
        if (2 * n + 1 > HYQ_PRIM_MAX_QUBITS) return HYQ_E_ARG;
        if ((rc = hyq_prim_swap_test_new(L, L, &s->ovc)) < 0) return rc;
        nt = 1;
        s->ovterms = (hyq_pauli *)malloc(sizeof(hyq_pauli));
        if (!s->ovterms) return HYQ_E_MEMORY;
        s->ovterms[0].x = 0; s->ovterms[0].z = 1ULL << (2 * n); s->ovterms[0].coeff = 1.0;
    } else return HYQ_E_ARG;
    s->ovobs.nterms = nt; s->ovobs.terms = s->ovterms;
    return HYQ_OK;
}

static const hyq_result qn_no_result;

static int qn_overlap_value(const qn_t *s, const hyq_result *r, double *F) {
    if (r->status < 0) return r->status;
    if (!s->ov_counts) {
        if (!hyq__ex_result_ok(r, 1, s->mshots > 0)) return HYQ_E_NUMERIC;
        *F = r->mean[0];
        return HYQ_OK;
    }
    { /* Traps #19 / #31: validate the whole COUNTS reply before reading it; a malformed one is a backend fault */
        const unsigned nbits = (s->mode == 2) ? 2u * (unsigned)s->nq : (unsigned)s->nq;
        const uint64_t km = nbits >= 64 ? ~0ULL : ((1ULL << nbits) - 1ULL);
        size_t q; uint64_t tot = 0, c0 = 0;
        if (r->nkeys == 0 || !r->keys || !r->counts) return HYQ_E_BACKEND;
        for (q = 0; q < r->nkeys; ++q) {
            if ((r->keys[q] & ~km) != 0) return HYQ_E_BACKEND;
            if (q > 0 && !(r->keys[q] > r->keys[q - 1])) return HYQ_E_BACKEND;
            if (r->counts[q] == 0 || r->counts[q] > UINT64_MAX - tot) return HYQ_E_BACKEND;
            tot += r->counts[q];
            if (r->keys[q] == 0) c0 = r->counts[q];
        }
        if (tot != s->mshots) return HYQ_E_BACKEND;
        if (s->mode == 2) {
            double v = 0.0;
            return hyq_prim_destructive_swap_parity(s->nq, r->nkeys, r->keys, r->counts, F, &v) < 0 ? HYQ_E_BACKEND : HYQ_OK;
        }
        *F = (double)c0 / (double)tot;
        return HYQ_OK;
    }
}

/* ================================================================== BLOCK_DIAG layers */
static int qn_blocks_setup(qn_t *s, const size_t *tm, const hyq_op *lops, size_t nlops) {
    size_t u, b, i, nterm = 0, tmax = 0;
    size_t *cnt;
    int rc = HYQ_OK;
    for (u = 0; u < s->U; ++u) if (s->occ[u].t > tmax) tmax = s->occ[u].t;
    cnt = (size_t *)calloc(tmax + 2, sizeof(size_t));
    if (!cnt) return HYQ_E_MEMORY;
    for (u = 0; u < s->U; ++u) cnt[s->occ[u].t]++;
    for (i = 0; i <= tmax; ++i) if (cnt[i]) s->nblk++;
    s->blk_start = (size_t *)calloc(s->nblk + 1, sizeof(size_t));
    s->blk_occ = (size_t *)malloc((s->U ? s->U : 1) * sizeof(size_t));
    s->blk_pre = (hyq_owned_circuit **)calloc(s->nblk ? s->nblk : 1, sizeof(*s->blk_pre));
    s->blk_tail = (hyq_owned_circuit **)calloc(s->nblk ? s->nblk : 1, sizeof(*s->blk_tail));
    s->blk_soff = (size_t *)calloc(s->nblk ? s->nblk : 1, sizeof(size_t));
    s->blk_cnt = (size_t *)calloc(s->nblk ? s->nblk : 1, sizeof(size_t));
    if (!s->blk_start || !s->blk_occ || !s->blk_pre || !s->blk_tail || !s->blk_soff || !s->blk_cnt) { free(cnt); return HYQ_E_MEMORY; }
    {   /* block b <-> b-th time with occurrences; occurrences in index order */
        size_t pos = 0;
        b = 0;
        for (i = 0; i <= tmax; ++i) {
            if (!cnt[i]) continue;
            s->blk_start[b] = pos;
            for (u = 0; u < s->U; ++u) if (s->occ[u].t == i) s->blk_occ[pos++] = u;
            ++b;
        }
        s->blk_start[s->nblk] = pos;
    }
    for (b = 0; b < s->nblk; ++b) { const size_t m = s->blk_start[b + 1] - s->blk_start[b]; nterm += m + m * (m - 1) / 2; }
    s->blk_terms = (hyq_pauli *)malloc((nterm ? nterm : 1) * sizeof(hyq_pauli));
    s->blk_single = (hyq_observable *)malloc((nterm ? nterm : 1) * sizeof(hyq_observable));
    if (!s->blk_terms || !s->blk_single) { free(cnt); return HYQ_E_MEMORY; }
    for (i = 0; i < nterm; ++i) { s->blk_single[i].nterms = 1; s->blk_single[i].terms = &s->blk_terms[i]; }
    {
        hyq_op *pre = (hyq_op *)malloc((nlops ? nlops : 1) * sizeof(hyq_op));
        size_t tp = 0;
        if (!pre) { free(cnt); return HYQ_E_MEMORY; }
        for (b = 0; b < s->nblk && rc == HYQ_OK; ++b) {
            const size_t b0 = s->blk_start[b], m = s->blk_start[b + 1] - b0, t = s->occ[s->blk_occ[b0]].t;
            size_t np = 0, a, c;
            uint64_t gx = 0, gz = 0;
            hyq_circuit pc;
            for (i = 0; i < nlops; ++i) if (tm[i] < t) pre[np++] = lops[i];
            pc.id = 1; pc.nqubits = s->nq; pc.nparams = (int32_t)s->U; pc.nops = np; pc.ops = pre;
            if ((rc = hyq_owned_circuit_new(&pc, &s->blk_pre[b])) < 0) break;
            s->blk_soff[b] = tp; s->blk_cnt[b] = m + m * (m - 1) / 2;
            for (a = 0; a < m; ++a) { gx |= s->occ[s->blk_occ[b0 + a]].x; gz |= s->occ[s->blk_occ[b0 + a]].z; }
            for (a = 0; a < m; ++a) {
                const qn_occ *oa = &s->occ[s->blk_occ[b0 + a]];
                hyq_pauli *pp = &s->blk_terms[tp++];
                pp->x = s->mshots ? 0 : oa->x; pp->z = s->mshots ? (oa->x | oa->z) : oa->z; pp->coeff = 1.0;
            }
            for (a = 0; a < m; ++a)
                for (c = a + 1; c < m; ++c) {
                    const qn_occ *oa = &s->occ[s->blk_occ[b0 + a]], *oc = &s->occ[s->blk_occ[b0 + c]];
                    hyq_pauli *pp = &s->blk_terms[tp++];
                    pp->x = s->mshots ? 0 : (oa->x | oc->x);
                    pp->z = s->mshots ? (oa->x | oa->z | oc->x | oc->z) : (oa->z | oc->z);
                    pp->coeff = 1.0;
                }
            if (s->mshots && (rc = hyq__ex_tail(s->nq, gx, gz, -1, 0, &s->blk_tail[b])) < 0) break;
        }
        free(pre);
    }
    free(cnt);
    return rc;
}

/* ================================================================== requests */
static void qn_thu(const qn_t *s, const double *th, double *thu) {
    size_t u;
    for (u = 0; u < s->U; ++u) thu[u] = s->occ[u].s * th[s->occ[u].p] + s->occ[u].b;
}

/* items per iteration */
static size_t qn_nitems(const qn_t *s) {
    const size_t ne = hyq__ex_hplan_nitems(&s->hp), U = s->U;
    size_t n = ne * (1 + 2 * U);
    if (s->metric == HYQ_METRIC_BLOCK_DIAG) n += s->nblk;
    else if (s->metric == HYQ_METRIC_DIAG) n += U;
    else n += U + 2 * U * (U > 0 ? U - 1 : 0);
    return n;
}

static size_t qn_nthetas(const qn_t *s) { /* theta~ vectors (U each) and overlap pairs (2U each) */
    const size_t U = s->U;
    size_t v = (1 + 2 * U) * U;
    if (s->metric == HYQ_METRIC_DIAG) v += U * 2 * U;
    else if (s->metric == HYQ_METRIC_FULL) v += (U + 2 * U * (U > 0 ? U - 1 : 0)) * 2 * U;
    return v + 1;
}

static hyq_item *qn_ov_item(qn_t *s, hyq_item *I, const double *th2) {
    memset(I, 0, sizeof(*I));
    I->circuit = hyq_owned_circuit_get(s->ovc); I->theta = th2; I->fold = 1;
    if (s->ov_counts) { I->kind = HYQ_COUNTS; I->shots = s->mshots; }
    else { I->kind = HYQ_AVERAGES; I->shots = s->mshots; I->nobs = 1; I->obs = &s->ovobs; }
    return I + 1;
}

static int qn_build(qn_t *s) {
    const size_t U = s->U, ne = hyq__ex_hplan_nitems(&s->hp), ni = qn_nitems(s), nt = qn_nthetas(s);
    const hyq_circuit *L = hyq_owned_circuit_get(s->low);
    hyq_item *I;
    double *tp;
    size_t u, v, b;
    /* at least one slot each, so U == 0 with H = c0 I never offsets a NULL pointer */
    if (!s->items || ni > s->icap) {
        const size_t cap = ni ? ni : 1;
        hyq_item *p = (hyq_item *)realloc(s->items, cap * sizeof(hyq_item));
        if (!p) return HYQ_E_MEMORY;
        s->items = p; s->icap = cap;
    }
    if (!s->ithetas || nt > s->ithcap) {
        const size_t cap = nt ? nt : 1;
        double *p = (double *)realloc(s->ithetas, cap * sizeof(double));
        if (!p) return HYQ_E_MEMORY;
        s->ithetas = p; s->ithcap = cap;
    }
    qn_thu(s, s->th_try, s->thu);
    for (u = 0; u < U; ++u) if (!isfinite(s->thu[u])) return HYQ_E_NUMERIC; /* Trap #48 */
    if (!hyq__ex_angles_finite(L, s->thu)) return HYQ_E_NUMERIC;
    I = s->items; tp = s->ithetas;
    memcpy(tp, s->thu, U * sizeof(double));
    hyq__ex_hplan_fill(&s->hp, I, L, tp); I += ne; tp += U;
    for (u = 0; u < U; ++u) { /* parameter shift +-pi/2 */
        int sg;
        for (sg = 0; sg < 2; ++sg) {
            memcpy(tp, s->thu, U * sizeof(double));
            tp[u] += sg ? -0.5 * QN_PI : 0.5 * QN_PI;
            hyq__ex_hplan_fill(&s->hp, I, L, tp); I += ne; tp += U;
        }
    }
    if (s->metric == HYQ_METRIC_BLOCK_DIAG) {
        for (b = 0; b < s->nblk; ++b) {
            memset(I, 0, sizeof(*I));
            I->circuit = hyq_owned_circuit_get(s->blk_pre[b]); I->theta = s->ithetas; I->fold = 1; I->kind = HYQ_AVERAGES;
            I->tail = s->blk_tail[b] ? hyq_owned_circuit_get(s->blk_tail[b]) : NULL;
            I->shots = s->mshots; I->nobs = s->blk_cnt[b]; I->obs = s->blk_single + s->blk_soff[b];
            ++I;
        }
    } else {
        for (u = 0; u < U; ++u) { /* F(theta~, theta~ + pi e_u) */
            memcpy(tp, s->thu, U * sizeof(double)); memcpy(tp + U, s->thu, U * sizeof(double));
            tp[U + u] += QN_PI;
            I = qn_ov_item(s, I, tp); tp += 2 * U;
        }
        if (s->metric == HYQ_METRIC_FULL)
            for (u = 0; u < U; ++u)
                for (v = u + 1; v < U; ++v) {
                    int c;
                    for (c = 0; c < 4; ++c) { /* ++ +- -+ -- */
                        memcpy(tp, s->thu, U * sizeof(double)); memcpy(tp + U, s->thu, U * sizeof(double));
                        tp[U + u] += (c < 2 ? 0.5 : -0.5) * QN_PI;
                        tp[U + v] += (c % 2 == 0 ? 0.5 : -0.5) * QN_PI;
                        I = qn_ov_item(s, I, tp); tp += 2 * U;
                    }
                }
    }
    s->nitems = (size_t)(I - s->items);
    s->req.id = ++s->req_id; s->req.nitems = s->nitems; s->req.items = s->items;
    s->awaiting = 1;
    return HYQ_OK;
}

/* ================================================================== linear algebra */
static void qn_jacobi(size_t n, double *a, double *v) { /* real symmetric: a -> diag, v columns = eigenvectors */
    size_t p, q, k;
    int sweep;
    for (p = 0; p < n * n; ++p) v[p] = 0.0;
    for (p = 0; p < n; ++p) v[p * n + p] = 1.0;
    for (sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0, fro = 0.0;
        for (p = 0; p < n; ++p) for (q = 0; q < n; ++q) { fro += a[p * n + q] * a[p * n + q]; if (p != q) off += a[p * n + q] * a[p * n + q]; }
        if (!(off > 1e-32 * fro)) break;
        for (p = 0; p + 1 < n; ++p)
            for (q = p + 1; q < n; ++q) {
                double th, c, sn;
                const double apq = a[p * n + q];
                if (!(fabs(apq) > 1e-300)) continue;
                th = 0.5 * atan2(2.0 * apq, a[q * n + q] - a[p * n + p]);
                c = cos(th); sn = sin(th);
                for (k = 0; k < n; ++k) { const double x = a[k * n + p], y = a[k * n + q]; a[k * n + p] = c * x - sn * y; a[k * n + q] = sn * x + c * y; }
                for (k = 0; k < n; ++k) { const double x = a[p * n + k], y = a[q * n + k]; a[p * n + k] = c * x - sn * y; a[q * n + k] = sn * x + c * y; }
                for (k = 0; k < n; ++k) { const double x = v[k * n + p], y = v[k * n + q]; v[k * n + p] = c * x - sn * y; v[k * n + q] = sn * x + c * y; }
                a[p * n + q] = a[q * n + p] = 0.0;
            }
    }
}

/* delta = -alpha (g_PSD + lambda I)^-1 grad */
static int qn_solve(qn_t *s, double alpha) {
    const size_t P = (size_t)s->P;
    double *a = (double *)malloc(P * P * sizeof(double)), *V = (double *)malloc(P * P * sizeof(double));
    double *w = (double *)malloc(P * sizeof(double));
    double mx = 0.0;
    size_t i, j, k;
    if (!a || !V || !w) { free(a); free(V); free(w); return HYQ_E_MEMORY; }
    for (i = 0; i < P; ++i)
        for (j = 0; j < P; ++j) {
            const double x = 0.5 * s->g[i * P + j] + 0.5 * s->g[j * P + i];
            a[i * P + j] = x;
            if (!isfinite(x)) { free(a); free(V); free(w); return HYQ_E_NUMERIC; }
            if (fabs(x) > mx) mx = fabs(x);
        }
    if (mx > 0.0) {
        for (i = 0; i < P * P; ++i) a[i] /= mx;
        qn_jacobi(P, a, V);
    } else {
        for (i = 0; i < P * P; ++i) { a[i] = 0.0; V[i] = 0.0; }
        for (i = 0; i < P; ++i) V[i * P + i] = 1.0;
    }
    for (k = 0; k < P; ++k) { /* w = V^T grad / (mu + lambda) */
        double mu = a[k * P + k] * mx, d = 0.0;
        if (s->clip && mu < 0.0) mu = 0.0;
        for (i = 0; i < P; ++i) d += V[i * P + k] * s->grad[i];
        w[k] = d / (mu + s->lambda);
    }
    for (i = 0; i < P; ++i) {
        double d = 0.0;
        for (k = 0; k < P; ++k) d += V[i * P + k] * w[k];
        s->delta[i] = -alpha * d;
        if (!isfinite(s->delta[i])) { free(a); free(V); free(w); return HYQ_E_NUMERIC; }
    }
    free(a); free(V); free(w);
    return HYQ_OK;
}

/* ================================================================== alg slots */
static int qn_prepare_try(qn_t *s) {
    size_t i;
    const double f = ldexp(1.0, -s->bt);
    for (i = 0; i < (size_t)s->P; ++i) {
        s->th_try[i] = s->th[i] + f * s->delta[i];
        if (!isfinite(s->th_try[i])) return HYQ_E_NUMERIC;
    }
    return HYQ_OK;
}

static int qn_next(void *self, const hyq_request **out) {
    qn_t *s = (qn_t *)self;
    int rc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == QN_FAILED) return s->status;
    if (s->phase == QN_DONE) return HYQ_DONE;
    if (!s->awaiting) {
        if ((rc = qn_build(s)) < 0) return qn_fail(s, rc, rc == HYQ_E_NUMERIC ? "non-finite parameter or bound angle (Trap #48)" : "out of memory");
    }
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static int qn_feed(void *self, const hyq_reply *rep) {
    qn_t *s = (qn_t *)self;
    const size_t U = s->U, P = (size_t)s->P, ne = hyq__ex_hplan_nitems(&s->hp);
    const hyq_result *R;
    double E, V, *gu = NULL, *gt = NULL;
    size_t u, v, i, b, it;
    int rc;
    char msg[200];
    if (s->phase == QN_FAILED) return s->status;
    if (!s->awaiting) return qn_fail(s, HYQ_E_ARG, "feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->nitems || (rep->nitems && !rep->results))
        return qn_fail(s, HYQ_E_ARG, "reply does not match the outstanding request");
    for (it = 0; it < rep->nitems; ++it)
        if (rep->results[it].status < 0) {
            snprintf(msg, sizeof(msg), "backend item %lu failed with status %d", (unsigned long)it, (int)rep->results[it].status);
            return qn_fail(s, rep->results[it].status, msg);
        }
    s->awaiting = 0;
    R = rep->nitems ? rep->results : &qn_no_result; /* an empty reply has results == NULL: never offset it */
    if ((rc = hyq__ex_hplan_sum(&s->hp, R, &E, &V, &s->flags)) < 0) return qn_fail(s, rc, "missing or non-finite energy");
    R += ne;
    /* monotonic guard: reject and halve before using the rest of the batch */
    if (s->mono && s->have_cur && E > s->E_cur && s->bt < s->max_bt) {
        s->bt++;
        if ((rc = qn_prepare_try(s)) < 0) return qn_fail(s, rc, "non-finite parameters");
        return HYQ_OK;
    }
    gu = (double *)calloc(U ? U : 1, sizeof(double));
    gt = (double *)calloc(U > 0 ? U * U : 1, sizeof(double));
    if (!gu || !gt) { free(gu); free(gt); return qn_fail(s, HYQ_E_MEMORY, "out of memory"); }
    for (u = 0; u < U; ++u) {
        double Ep, Em;
        if ((rc = hyq__ex_hplan_sum(&s->hp, R, &Ep, &V, &s->flags)) < 0) goto bad_energy;
        R += ne;
        if ((rc = hyq__ex_hplan_sum(&s->hp, R, &Em, &V, &s->flags)) < 0) goto bad_energy;
        R += ne;
        gu[u] = 0.5 * (Ep - Em);
    }
    if (s->metric == HYQ_METRIC_BLOCK_DIAG) {
        for (b = 0; b < s->nblk; ++b, ++R) {
            const size_t b0 = s->blk_start[b], m = s->blk_start[b + 1] - b0;
            size_t a, c, pos;
            if (!hyq__ex_result_ok(R, s->blk_cnt[b], s->mshots > 0)) { rc = HYQ_E_NUMERIC; goto bad_metric; }
            s->flags |= R->flags;
            for (a = 0; a < m; ++a) {
                const double pa = R->mean[a];
                gt[s->blk_occ[b0 + a] * U + s->blk_occ[b0 + a]] = 0.25 * (1.0 - pa * pa);
            }
            pos = m;
            for (a = 0; a < m; ++a)
                for (c = a + 1; c < m; ++c, ++pos) {
                    const size_t ua = s->blk_occ[b0 + a], uc = s->blk_occ[b0 + c];
                    const double x = 0.25 * (R->mean[pos] - R->mean[a] * R->mean[c]);
                    gt[ua * U + uc] = x; gt[uc * U + ua] = x;
                }
        }
    } else {
        for (u = 0; u < U; ++u, ++R) {
            double F;
            if ((rc = qn_overlap_value(s, R, &F)) < 0) goto bad_metric;
            s->flags |= R->flags;
            gt[u * U + u] = 0.25 * (1.0 - F);
        }
        if (s->metric == HYQ_METRIC_FULL)
            for (u = 0; u < U; ++u)
                for (v = u + 1; v < U; ++v) {
                    double F4[4], x;
                    int c;
                    for (c = 0; c < 4; ++c, ++R) {
                        if ((rc = qn_overlap_value(s, R, &F4[c])) < 0) goto bad_metric;
                        s->flags |= R->flags;
                    }
                    x = -0.125 * (F4[0] - F4[1] - F4[2] + F4[3]);
                    gt[u * U + v] = x; gt[v * U + u] = x;
                }
    }
    /* chain rule to theta */
    for (i = 0; i < P; ++i) s->grad[i] = 0.0;
    for (i = 0; i < P * P; ++i) s->g[i] = 0.0;
    for (u = 0; u < U; ++u) s->grad[s->occ[u].p] += s->occ[u].s * gu[u];
    for (u = 0; u < U; ++u)
        for (v = 0; v < U; ++v)
            if (gt[u * U + v] != 0.0) s->g[(size_t)s->occ[u].p * P + (size_t)s->occ[v].p] += s->occ[u].s * s->occ[v].s * gt[u * U + v];
    free(gu); free(gt);
    s->ginf = 0.0;
    for (i = 0; i < P; ++i) {
        if (!isfinite(s->grad[i])) return qn_fail(s, HYQ_E_NUMERIC, "non-finite gradient");
        if (fabs(s->grad[i]) > s->ginf) s->ginf = fabs(s->grad[i]);
    }
    /* accept theta_try */
    memcpy(s->th, s->th_try, P * sizeof(double));
    s->E_cur = E; s->have_cur = 1; s->bt = 0;
    if (s->ntraj == s->tcap) {
        size_t nc = s->tcap ? 2 * s->tcap : 64;
        double *p = (double *)realloc(s->traj, nc * sizeof(double));
        if (!p) return qn_fail(s, HYQ_E_MEMORY, "out of memory");
        s->traj = p; s->tcap = nc;
    }
    s->traj[s->ntraj++] = E;
    if (s->ginf <= s->gtol || s->k >= s->max_steps) { s->phase = QN_DONE; return HYQ_OK; }
    if ((rc = qn_solve(s, s->kind == QN_QNG ? s->eta : 0.5 * s->eta)) < 0) return qn_fail(s, rc, "metric solve failed (non-finite metric or step)");
    s->k++;
    if ((rc = qn_prepare_try(s)) < 0) return qn_fail(s, rc, "non-finite parameters after the step (Trap #48)");
    return HYQ_OK;
bad_energy:
    free(gu); free(gt);
    return qn_fail(s, rc, "missing or non-finite shifted energy");
bad_metric:
    free(gu); free(gt);
    return qn_fail(s, rc, "missing or invalid metric estimate");
}

static int qn_report(void *self, hyq_report *out) {
    qn_t *s = (qn_t *)self;
    if (!out) return HYQ_E_ARG;
    if (s->phase == QN_FAILED) return s->status;
    s->vals[0] = s->have_cur ? s->E_cur : NAN; /* no energy before the first feed, as hyq_vqe */
    memcpy(s->vals + 1, s->th, (size_t)s->P * sizeof(double));
    s->rep.nvalues = 1 + (size_t)s->P; s->rep.values = s->vals;
    s->rep.converged = s->phase == QN_DONE && (s->kind == QN_VARQITE || s->ginf <= s->gtol) ? 1 : 0;
    s->rep.flags = s->flags;
    s->rep.error = s->ginf;
    s->rep.problem_size = s->rep.quantum_size = 1ULL << s->nq;
    *out = s->rep;
    return HYQ_OK;
}

static const char *qn_error(void *self) {
    const qn_t *s = (const qn_t *)self;
    return !s ? "hyq_qng: NULL handle" : s->err[0] ? s->err : "hyq_qng: no error";
}

static void qn_destroy(void *self) {
    qn_t *s = (qn_t *)self;
    size_t b;
    if (!s) return;
    hyq_owned_circuit_destroy(s->low);
    hyq_owned_circuit_destroy(s->ovc);
    if (s->blk_pre) for (b = 0; b < s->nblk; ++b) hyq_owned_circuit_destroy(s->blk_pre[b]);
    if (s->blk_tail) for (b = 0; b < s->nblk; ++b) hyq_owned_circuit_destroy(s->blk_tail[b]);
    hyq__ex_hplan_free(&s->hp);
    free(s->occ); free(s->ovterms); free(s->blk_start); free(s->blk_occ); free(s->blk_pre); free(s->blk_tail);
    free(s->blk_terms); free(s->blk_single); free(s->blk_soff); free(s->blk_cnt); free(s->th); free(s->th_try); free(s->delta); free(s->grad); free(s->g);
    free(s->thu); free(s->traj); free(s->items); free(s->ithetas); free(s->vals);
    free(s);
}

/* ================================================================== construction */
void hyq_qng_options_init(hyq_qng_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->metric_kind = HYQ_METRIC_BLOCK_DIAG; o->overlap_mode = 1; o->group_commuting = 1; o->clip_psd = 1;
    o->enforce_monotonic = 0; o->max_backtracks = 4; o->max_steps = 100; o->step_size = 0.1; o->reg_lambda = 1e-3;
    o->grad_tol = 1e-6; o->shots_per_group = 0; o->metric_shots = 0; o->seed = 0;
}

void hyq_varqite_options_init(hyq_qng_options *o) {
    if (!o) return;
    hyq_qng_options_init(o);
    o->metric_kind = HYQ_METRIC_FULL; o->step_size = 0.05;
}

static int qn_obs_ok(const hyq_observable *o, uint64_t qm) {
    size_t k;
    if (!o || o->nterms == 0 || !o->terms) return 0;
    for (k = 0; k < o->nterms; ++k)
        if (((o->terms[k].x | o->terms[k].z) & ~qm) != 0 || !isfinite(o->terms[k].coeff)) return 0;
    return 1;
}

static hyq_alg *qn_new(int kind, const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0,
                       const hyq_qng_options *o) {
    qn_t *s;
    hyq_owned_circuit *A0 = NULL;
    const hyq_circuit *A;
    size_t *tm = NULL, nl = 0, i, P;
    hyq_op *lops = NULL;
    if (!ansatz || !H || !theta0 || !o || o->struct_size != sizeof(hyq_qng_options)) return NULL;
    if (o->metric_kind < 1 || o->metric_kind > 3 || o->overlap_mode < 1 || o->overlap_mode > 3) return NULL;
    if ((o->group_commuting != 0 && o->group_commuting != 1) || (o->clip_psd != 0 && o->clip_psd != 1) ||
        (o->enforce_monotonic != 0 && o->enforce_monotonic != 1) || o->max_backtracks < 0 || o->max_backtracks > 60) return NULL;
    if (o->max_steps < 1 || !(isfinite(o->step_size) && o->step_size > 0.0) || !(isfinite(o->reg_lambda) && o->reg_lambda >= 1e-12) ||
        !(isfinite(o->grad_tol) && o->grad_tol >= 0.0)) return NULL;
    if (hyq_owned_circuit_new(ansatz, &A0) < 0 || !A0) return NULL;
    A = hyq_owned_circuit_get(A0);
    if (A->nparams < 1 || A->nqubits < 1 || A->nqubits > HYQ_PRIM_MAX_QUBITS || !qn_obs_ok(H, (1ULL << A->nqubits) - 1ULL)) {
        hyq_owned_circuit_destroy(A0); return NULL;
    }
    P = (size_t)A->nparams;
    for (i = 0; i < P; ++i) if (!isfinite(theta0[i])) { hyq_owned_circuit_destroy(A0); return NULL; }
    if (!hyq__ex_angles_finite(A, theta0)) { hyq_owned_circuit_destroy(A0); return NULL; }
    s = (qn_t *)calloc(1, sizeof(qn_t));
    if (!s) { hyq_owned_circuit_destroy(A0); return NULL; }
    s->kind = kind; s->nq = A->nqubits; s->P = A->nparams;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = qn_next; s->base.feed = qn_feed; s->base.report = qn_report; s->base.error = qn_error; s->base.destroy = qn_destroy;
    s->metric = o->metric_kind; s->mode = o->overlap_mode; s->clip = o->clip_psd; s->mono = o->enforce_monotonic;
    s->max_bt = o->enforce_monotonic ? o->max_backtracks : 0; s->max_steps = o->max_steps; s->eta = o->step_size;
    s->lambda = o->reg_lambda; s->gtol = o->grad_tol; s->shots = o->shots_per_group;
    s->mshots = o->metric_shots ? o->metric_shots : o->shots_per_group;
    if (qn_lower(s, A, &tm, &lops, &nl) < 0) goto fail;
    if (hyq__ex_hplan_init(&s->hp, H, s->nq, o->group_commuting, o->shots_per_group, 1) < 0) goto fail;
    if (s->metric == HYQ_METRIC_BLOCK_DIAG) { if (s->U > 0 && qn_blocks_setup(s, tm, lops, nl) < 0) goto fail; }
    else if (s->U > 0 && qn_overlap_setup(s) < 0) goto fail;
    s->th = (double *)malloc(P * sizeof(double)); s->th_try = (double *)malloc(P * sizeof(double));
    s->delta = (double *)calloc(P, sizeof(double)); s->grad = (double *)calloc(P, sizeof(double));
    s->g = (double *)calloc(P * P, sizeof(double)); s->thu = (double *)calloc(s->U ? s->U : 1, sizeof(double));
    s->vals = (double *)calloc(P + 1, sizeof(double));
    if (!s->th || !s->th_try || !s->delta || !s->grad || !s->g || !s->thu || !s->vals) goto fail;
    memcpy(s->th, theta0, P * sizeof(double)); memcpy(s->th_try, theta0, P * sizeof(double));
    s->phase = QN_RUN;
    free(tm); free(lops);
    hyq_owned_circuit_destroy(A0);
    return &s->base;
fail:
    free(tm); free(lops);
    hyq_owned_circuit_destroy(A0);
    qn_destroy(s);
    return NULL;
}

hyq_alg *hyq_qng_new(const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0, const hyq_qng_options *o) {
    return qn_new(QN_QNG, ansatz, H, theta0, o);
}

hyq_alg *hyq_varqite_new(const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0, const hyq_qng_options *o) {
    return qn_new(QN_VARQITE, ansatz, H, theta0, o);
}

int hyq_qng_trajectory(const hyq_alg *alg, size_t *nsteps_out, const double **energies_out) {
    const qn_t *s;
    if (!alg || alg->next != qn_next || !alg->self || !nsteps_out || !energies_out) return HYQ_E_ARG;
    s = (const qn_t *)alg->self;
    *nsteps_out = s->ntraj; *energies_out = s->traj;
    return HYQ_OK;
}

int hyq__qng_last(const hyq_alg *alg, size_t *nparams_out, const double **metric_out, const double **grad_out) {
    const qn_t *s;
    if (!alg || alg->next != qn_next || !alg->self || !nparams_out || !metric_out || !grad_out) return HYQ_E_ARG;
    s = (const qn_t *)alg->self;
    *nparams_out = (size_t)s->P; *metric_out = s->g; *grad_out = s->grad;
    return HYQ_OK;
}
