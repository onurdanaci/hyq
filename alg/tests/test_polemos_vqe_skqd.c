/* alg/tests/test_polemos_vqe_skqd.c - r006 03_polemos adversarial probe (Carbon + Neon, pure C99).
   Covers: 1Q Y tail (SDG then H), request layouts, Trap #20, VQE var==NULL / E,V overflow /
   opt->best error & NaN th_best, SKQD Trotter 2*tau*c_t / duplicate terms / out-of-range keys /
   counts validation / Lanczos tiny-scale breakdown / Jacobi & residual scaling / angle overflow.
   Define -DPOLEMOS_TEST_NULL_ERROR to additionally reproduce error(NULL) dereference. */
#include "hyq/alg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
static long g_checks = 0;
#define PCHECK(c, msg) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, (msg)); } } while (0)

static hyq_op mk1(int32_t g, int32_t q, int32_t param, double shift) {
    hyq_op o;
    int k;
    memset(&o, 0, sizeof(o));
    o.gate = g;
    o.q[0] = q;
    for (k = 0; k < 3; ++k) o.a[k].param = -1;
    if (param >= 0) {
        o.a[0].param = param;
        o.a[0].scale = 1.0;
    }
    o.a[0].shift = shift;
    return o;
}

typedef struct {
    hyq_opt base;
    int np, asked, fail_tell, fail_best, nan_best, told;
    size_t ask_npts;
    double x[4], best_x[4], last_e, last_v;
} mopt_t;

static int mopt_ask(void *self, size_t *npts, const double **pts) {
    mopt_t *m = (mopt_t *)self;
    if (!m->asked) {
        m->asked = 1;
        *npts = m->ask_npts;
        *pts = m->x;
        return HYQ_NEED_DATA;
    }
    *npts = 0;
    *pts = NULL;
    return HYQ_DONE;
}
static int mopt_tell(void *self, const double *vals, const double *vars) {
    mopt_t *m = (mopt_t *)self;
    m->told = 1;
    m->last_e = vals[0];
    m->last_v = vars ? vars[0] : -1.0;
    return m->fail_tell ? HYQ_E_BUDGET : HYQ_OK;
}
static int mopt_best(void *self, double *xo, double *vo) {
    mopt_t *m = (mopt_t *)self;
    int i;
    if (m->fail_best) return HYQ_E_ARG;
    for (i = 0; i < m->np; ++i) xo[i] = m->nan_best ? NAN : m->best_x[i];
    *vo = m->last_e;
    return HYQ_OK;
}
static const char *mopt_err(void *self) { (void)self; return "mopt"; }
static void mopt_destroy(void *self) { (void)self; }
static void mopt_init(mopt_t *m, int np, size_t ask_npts) {
    memset(m, 0, sizeof(*m));
    m->base.abi = HYQ_ABI;
    m->base.self = m;
    m->base.ask = mopt_ask;
    m->base.tell = mopt_tell;
    m->base.best = mopt_best;
    m->base.error = mopt_err;
    m->base.destroy = mopt_destroy;
    m->np = np;
    m->ask_npts = ask_npts;
}

typedef struct {
    hyq_backend base;
    hyq_backend *inner;
    int seen;
    size_t nitems;
    int32_t kind, fold;
    uint64_t shots;
    size_t tail_nops[4];
    int32_t tail_g[4][4];
    uint64_t obs_x[4], obs_z[4];
    size_t circ_nops[4];
    int32_t rot_gate, rot_param;
    double rot_shift;
    const double *pt[4];
    int ptr_same_01;
} spy_t;

static int spy_run(void *self, const hyq_request *req, const hyq_reply **out) {
    spy_t *s = (spy_t *)self;
    size_t i, j;
    s->seen = 1;
    s->nitems = req->nitems;
    if (req->nitems > 0) {
        s->kind = req->items[0].kind;
        s->fold = req->items[0].fold;
        s->shots = req->items[0].shots;
        for (i = 0; i < req->nitems && i < 4; ++i) {
            const hyq_item *it = &req->items[i];
            s->circ_nops[i] = it->circuit ? it->circuit->nops : 0;
            s->pt[i] = it->theta;
            if (it->tail) {
                s->tail_nops[i] = it->tail->nops;
                for (j = 0; j < it->tail->nops && j < 4; ++j) s->tail_g[i][j] = it->tail->ops[j].gate;
            } else {
                s->tail_nops[i] = 0;
            }
            if (it->obs && it->obs->nterms > 0) {
                s->obs_x[i] = it->obs->terms[0].x;
                s->obs_z[i] = it->obs->terms[0].z;
            }
        }
        if (req->nitems >= 2) s->ptr_same_01 = (s->pt[0] == s->pt[1]);
        if (req->nitems >= 2 && req->items[1].circuit && req->items[1].circuit->nops > 1) {
            const hyq_op *op = &req->items[1].circuit->ops[1];
            s->rot_gate = op->gate;
            s->rot_param = op->a[0].param;
            s->rot_shift = op->a[0].shift;
        }
    }
    return s->inner->run(s->inner->self, req, out);
}
static const char *spy_err(void *self) { (void)self; return "spy"; }
static void spy_destroy(void *self) { (void)self; }
static void spy_init(spy_t *s, hyq_backend *inner) {
    memset(s, 0, sizeof(*s));
    s->base.abi = HYQ_ABI;
    s->base.self = s;
    s->base.run = spy_run;
    s->base.error = spy_err;
    s->base.destroy = spy_destroy;
    s->inner = inner;
}

static hyq_reply mk_reply(uint64_t id, size_t n, hyq_result *res) {
    hyq_reply rp;
    memset(&rp, 0, sizeof(rp));
    rp.request_id = id;
    rp.nitems = n;
    rp.results = res;
    return rp;
}

static void test_vqe_single_y_and_layouts(hyq_backend *be) {
    hyq_op rops[1];
    hyq_circuit c;
    hyq_pauli t[2];
    hyq_observable H;
    hyq_vqe_options o;
    mopt_t m;
    spy_t sp;
    hyq_alg *a;
    hyq_report rep;
    hyq_cost cost;
    int rc;

    rops[0] = mk1(HYQ_RX, 0, -1, -1.5707963267948966);
    c.id = 1; c.nqubits = 1; c.nparams = 0; c.nops = 1; c.ops = rops;
    t[0].x = 1; t[0].z = 1; t[0].coeff = 1.0;
    H.nterms = 1; H.terms = t;

    hyq_vqe_options_init(&o);
    o.shots_per_group = 4000;
    o.group_commuting = 1;
    mopt_init(&m, 0, 1);
    spy_init(&sp, be);
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    PCHECK(a != NULL, "vqe 1Q Y new");
    rc = a ? hyq_run(a, &sp.base, NULL, &cost) : -99;
    PCHECK(rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK, "vqe 1Q Y run ok");
    PCHECK(sp.kind == HYQ_AVERAGES && sp.fold == 1 && sp.shots == 4000, "vqe mode/fold/shots");
    PCHECK(sp.tail_nops[0] == 2 && sp.tail_g[0][0] == HYQ_SDG && sp.tail_g[0][1] == HYQ_H, "vqe Y tail is [SDG, H]");
    PCHECK(sp.obs_x[0] == 0 && sp.obs_z[0] == 1, "vqe rotated Y obs is diagonal Z");
    PCHECK(fabs(rep.values[0] - 1.0) <= 0.05 && !(rep.flags & HYQ_FLAG_SYNTHETIC_SHOTS), "vqe <+i|Y|+i> == +1");
    PCHECK(rep.nvalues == 1 && rep.problem_size == 2 && rep.quantum_size == 2, "vqe 1Q report dims");
    if (a) a->destroy(a->self);

    t[0].x = 1; t[0].z = 0; t[0].coeff = 1.0;
    t[1].x = 0; t[1].z = 1; t[1].coeff = 1.0;
    H.nterms = 2;
    c.nparams = 1;
    mopt_init(&m, 1, 2);
    spy_init(&sp, be);
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    rc = a ? hyq_run(a, &sp.base, NULL, &cost) : -99;
    PCHECK(rc == HYQ_OK && sp.nitems == 4 && sp.ptr_same_01 == 1 && sp.pt[2] == sp.pt[3] && sp.pt[0] != sp.pt[2], "vqe 2 cliques contiguous per point");
    PCHECK(sp.tail_nops[0] == 0 || sp.tail_nops[1] == 0, "vqe all-Z clique has NULL tail");
    if (a) a->destroy(a->self);
}

static void test_vqe_feed_defects(void) {
    hyq_op op0 = mk1(HYQ_RY, 0, 0, 0.0);
    hyq_circuit c;
    hyq_pauli t[2];
    hyq_observable H;
    hyq_vqe_options o;
    mopt_t m;
    hyq_alg *a;
    const hyq_request *rq = NULL;
    hyq_result res[2];
    hyq_reply rp;
    double mu[2] = {0.0, 0.0}, va[2] = {0.0, 0.0};
    int rc;

    c.id = 2; c.nqubits = 1; c.nparams = 1; c.nops = 1; c.ops = &op0;
    t[0].x = 0; t[0].z = 1; t[0].coeff = 1.0;
    H.nterms = 1; H.terms = t;

    hyq_vqe_options_init(&o);
    mopt_init(&m, 1, 1);
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? a->feed(a->self, NULL) : -99;
    PCHECK(rc == HYQ_E_ARG, "vqe feed(NULL) -> HYQ_E_ARG");
    if (a) a->destroy(a->self);

    o.shots_per_group = 100;
    mopt_init(&m, 1, 1);
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    memset(res, 0, sizeof(res));
    res[0].status = HYQ_OK; res[0].mean = &mu[0]; res[0].var = NULL;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc < 0, "[DEFECT V1] vqe feed with var==NULL under shots>0 must fail");
    if (a) a->destroy(a->self);

    t[0].x = 0; t[0].z = 0; t[0].coeff = 1e308;
    t[1].x = 0; t[1].z = 1; t[1].coeff = 1.0;
    H.nterms = 2;
    hyq_vqe_options_init(&o);
    mopt_init(&m, 1, 1);
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    mu[0] = 1e308; va[0] = 0.0;
    memset(res, 0, sizeof(res));
    res[0].status = HYQ_OK; res[0].mean = &mu[0]; res[0].var = &va[0];
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_E_NUMERIC && !m.told, "[DEFECT V2] vqe E[p] sum overflow to Inf must fail before opt->tell");
    if (a) a->destroy(a->self);

    t[0].x = 1; t[0].z = 0; t[0].coeff = 1.0;
    t[1].x = 0; t[1].z = 1; t[1].coeff = 1.0;
    o.shots_per_group = 100;
    mopt_init(&m, 1, 1);
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    mu[0] = 0.0; va[0] = 1e308;
    memset(res, 0, sizeof(res));
    res[0].status = HYQ_OK; res[0].mean = &mu[0]; res[0].var = &va[0];
    res[1] = res[0];
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_E_NUMERIC && !m.told, "[DEFECT V2b] vqe V[p] sum overflow to Inf must fail before opt->tell");
    if (a) a->destroy(a->self);

    res[0].flags = HYQ_FLAG_NOISELESS;
    res[1].status = HYQ_E_BACKEND; res[1].mean = NULL; res[1].var = NULL;
    mopt_init(&m, 1, 1);
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_E_BACKEND, "vqe Trap #20 status<0 on item 1");
    if (a) a->destroy(a->self);

    va[0] = -1e-9; res[1] = res[0];
    mopt_init(&m, 1, 1);
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_E_NUMERIC, "vqe negative var -> HYQ_E_NUMERIC");
    if (a) a->destroy(a->self);

    va[0] = 0.0;
    mopt_init(&m, 1, 1); m.fail_tell = 1;
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_E_BUDGET, "vqe opt->tell error propagated");
    if (a) a->destroy(a->self);

    H.nterms = 1; t[0].x = 0; t[0].z = 1; t[0].coeff = 1.0;
    hyq_vqe_options_init(&o);
    mopt_init(&m, 1, 1); m.fail_best = 1;
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
        rp = mk_reply(rq->id, rq->nitems, res);
        if (a->feed(a->self, &rp) == HYQ_OK) rc = a->next(a->self, &rq);
    }
    PCHECK(rc < 0, "[DEFECT V3] vqe opt->best failure when has_best==1 must propagate");
    if (a) a->destroy(a->self);

    mopt_init(&m, 1, 1); m.nan_best = 1;
    a = hyq_vqe_new(&c, &H, &m.base, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
        rp = mk_reply(rq->id, rq->nitems, res);
        if (a->feed(a->self, &rp) == HYQ_OK) rc = a->next(a->self, &rq);
    }
    PCHECK(rc < 0, "[DEFECT V3b] vqe NaN from opt->best must be rejected");
    if (a) a->destroy(a->self);
}

static void test_skqd_trotter_and_defects(hyq_backend *be) {
    hyq_op x0 = mk1(HYQ_X, 0, -1, 0.0);
    hyq_circuit ref;
    hyq_pauli t[8];
    hyq_observable H;
    hyq_skqd_options o;
    hyq_alg *a;
    hyq_report rep;
    hyq_cost cost;
    spy_t sp;
    const hyq_request *rq = NULL;
    hyq_result res[2];
    hyq_reply rp;
    uint64_t keys[128], cnts[128];
    int rc, i;

    ref.id = 0; ref.nqubits = 2; ref.nparams = 0; ref.nops = 1; ref.ops = &x0;
    t[0].x = 0; t[0].z = 0; t[0].coeff = 1.5;
    t[1].x = 3; t[1].z = 2; t[1].coeff = 0.5;
    t[2].x = 3; t[2].z = 1; t[2].coeff = -0.5;
    H.nterms = 3; H.terms = t;
    hyq_skqd_options_init(&o);
    o.krylov_dim = 3; o.trotter_steps = 2; o.dt = 0.5; o.shots_per_step = 500; o.seed = 9;
    spy_init(&sp, be);
    a = hyq_skqd_new(&H, &ref, &o);
    rc = a ? hyq_run(a, &sp.base, NULL, &cost) : -99;
    PCHECK(rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK, "skqd shifted chiral ok");
    PCHECK(sp.nitems == 3 && sp.kind == HYQ_COUNTS && sp.fold == 1, "skqd batch kind/fold");
    PCHECK(sp.circ_nops[0] == 1 && sp.circ_nops[1] == 5 && sp.circ_nops[2] == 9, "skqd k-slice prefix lengths (id skipped)");
    PCHECK(sp.rot_gate == HYQ_PAULI_ROT && sp.rot_param == -1 && fabs(sp.rot_shift - 0.25) <= 1e-15, "skqd PAULI_ROT shift == 2*tau*c");
    PCHECK(fabs(rep.values[0] - 0.5) <= 1e-12 && rep.error <= 1e-12, "skqd shifted chiral E==0.5");
    if (a) a->destroy(a->self);

    ref.nqubits = 1; ref.nops = 0; ref.ops = NULL;
    t[0].x = 1; t[0].z = 0; t[0].coeff = 0.5;
    t[1].x = 1; t[1].z = 0; t[1].coeff = 0.5;
    H.nterms = 2;
    hyq_skqd_options_init(&o);
    o.krylov_dim = 2; o.shots_per_step = 200; o.dt = 0.8;
    a = hyq_skqd_new(&H, &ref, &o);
    rc = a ? hyq_run(a, be, NULL, &cost) : -99;
    PCHECK(rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && fabs(rep.values[0] + 1.0) <= 1e-12 && rep.error <= 1e-12, "skqd duplicate non-id terms");
    if (a) a->destroy(a->self);

    ref.nqubits = 7; ref.nops = 0; ref.ops = NULL;
    for (i = 0; i < 7; ++i) { t[i].x = 0; t[i].z = 1ULL << i; t[i].coeff = -1e-13; }
    H.nterms = 7;
    for (i = 0; i < 128; ++i) { keys[i] = (uint64_t)i; cnts[i] = 1; }
    hyq_skqd_options_init(&o);
    o.krylov_dim = 1; o.shots_per_step = 128; o.seed = 3;
    a = hyq_skqd_new(&H, &ref, &o);
    memset(res, 0, sizeof(res));
    res[0].status = HYQ_OK; res[0].nkeys = 128; res[0].keys = keys; res[0].counts = cnts;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && fabs(rep.values[0] + 7e-13) <= 1e-15,
           "[DEFECT S1] skqd Lanczos tiny-scale H=-1e-13*sum(Z) must reach -7e-13");
    if (a) a->destroy(a->self);

    ref.nqubits = 1; ref.nops = 0; ref.ops = NULL;
    t[0].x = 1; t[0].z = 0; t[0].coeff = 1e160;
    H.nterms = 1;
    keys[0] = 0; keys[1] = 1; cnts[0] = 50; cnts[1] = 50;
    hyq_skqd_options_init(&o);
    o.krylov_dim = 1; o.shots_per_step = 100;
    a = hyq_skqd_new(&H, &ref, &o);
    res[0].nkeys = 2;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && isfinite(rep.values[0]) && fabs(rep.values[0] + 1e160) <= 1e148,
           "[DEFECT S2] skqd 1e160 X0 must not overflow Jacobi/residual");
    if (a) a->destroy(a->self);

    t[0].coeff = 1e-200;
    cnts[0] = 100;
    a = hyq_skqd_new(&H, &ref, &o);
    res[0].nkeys = 1;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && rep.error >= 0.9e-200 && rep.error <= 1.1e-200,
           "[DEFECT S2b] skqd residual 1e-200 must not underflow to 0.0");
    if (a) a->destroy(a->self);

    t[0].coeff = 1.0;
    a = hyq_skqd_new(&H, &ref, &o);
    res[0].nkeys = 2; res[0].keys = keys; res[0].counts = NULL;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc < 0, "[DEFECT S3] skqd feed with counts==NULL must fail");
    if (a) a->destroy(a->self);

    a = hyq_skqd_new(&H, &ref, &o);
    res[0].nkeys = 0; res[0].keys = NULL; res[0].counts = NULL;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc < 0, "[DEFECT S3b] skqd feed with nkeys==0 under shots>0 must fail");
    if (a) a->destroy(a->self);

    a = hyq_skqd_new(&H, &ref, &o);
    cnts[0] = 1; cnts[1] = 1;
    res[0].nkeys = 2; res[0].keys = keys; res[0].counts = cnts;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc < 0, "[DEFECT S3c] skqd feed with sum(counts)!=shots must fail");
    if (a) a->destroy(a->self);

    a = hyq_skqd_new(&H, &ref, &o);
    keys[0] = 2; cnts[0] = 100;
    res[0].nkeys = 1; res[0].keys = keys; res[0].counts = cnts;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_E_BACKEND, "skqd out-of-range key b >= (1<<nq) rejected as HYQ_E_BACKEND");
    if (a) a->destroy(a->self);

    o.krylov_dim = 2;
    a = hyq_skqd_new(&H, &ref, &o);
    keys[0] = 0; cnts[0] = 100;
    res[0].status = HYQ_OK; res[0].nkeys = 1; res[0].keys = keys; res[0].counts = cnts;
    res[1].status = HYQ_E_BACKEND; res[1].nkeys = 0; res[1].keys = NULL; res[1].counts = NULL;
    rc = (a && a->next(a->self, &rq) == HYQ_NEED_DATA) ? (rp = mk_reply(rq->id, rq->nitems, res), a->feed(a->self, &rp)) : -99;
    PCHECK(rc == HYQ_E_BACKEND, "skqd Trap #20 status<0 on item 1");
    if (a) a->destroy(a->self);

    hyq_skqd_options_init(&o);
    o.krylov_dim = 2; o.trotter_steps = 1; o.dt = 1e308; o.shots_per_step = 100;
    t[0].x = 1; t[0].z = 0; t[0].coeff = 10.0;
    a = hyq_skqd_new(&H, &ref, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
        const hyq_op *rot = &rq->items[1].circuit->ops[0];
        PCHECK(isfinite(rot->a[0].shift), "[DEFECT S4] skqd PAULI_ROT shift overflowed to Inf");
    } else {
        PCHECK(a == NULL, "[DEFECT S4] skqd rejected overflowing dt*coeff");
    }
    if (a) a->destroy(a->self);

    a = hyq_skqd_new(&H, &ref, &o);
    if (a) {
        a->destroy(NULL);
#ifdef POLEMOS_TEST_NULL_ERROR
        PCHECK(a->error(NULL) != NULL, "[DEFECT S5] skqd error(NULL) safe");
#endif
        a->destroy(a->self);
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(17);
    if (!be) { printf("FAIL: hyq_ref_statevector_new\n"); return 1; }
    test_vqe_single_y_and_layouts(be);
    test_vqe_feed_defects();
    test_skqd_trotter_and_defects(be);
    be->destroy(be->self);
    printf("polemos vqe+skqd checks: %ld, failures: %d\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
