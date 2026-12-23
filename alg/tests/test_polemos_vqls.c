/* alg/tests/test_polemos_vqls.c - r005 03_polemos adversarial probe (Carbon + Neon, pure C99). */
#include "hyq/alg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
static long g_checks = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct {
    hyq_backend base;
    int mode; /* 0: zeros, 1: huge finite 1e200, 2: >1 values, 3: status<0, 4: NULL mean, 5: NaN, 6: Inf, 7: NULL var */
    double buf[256];
    hyq_result res[256];
    hyq_reply rep;
    char err[64];
} adv_be_t;

static int adv_run(void *self, const hyq_request *req, const hyq_reply **out) {
    adv_be_t *b = (adv_be_t *)self;
    size_t i, j;
    if (!req || req->nitems > 256) return HYQ_E_BACKEND;
    b->rep.request_id = req->id;
    b->rep.nitems = req->nitems;
    b->rep.results = b->res;
    memset(&b->rep.cost, 0, sizeof(b->rep.cost));
    b->rep.cost.circuits = req->nitems;
    for (i = 0; i < 256; ++i) b->buf[i] = 0.0;
    for (i = 0; i < req->nitems; ++i) {
        size_t nobs = req->items[i].nobs;
        if (nobs > 256) return HYQ_E_BACKEND;
        b->res[i].status = HYQ_OK;
        b->res[i].flags = HYQ_FLAG_EXACT;
        b->res[i].mean = b->buf;
        b->res[i].var = b->buf;
        b->res[i].nkeys = 0;
        b->res[i].keys = NULL;
        b->res[i].counts = NULL;
        b->res[i].state = NULL;
        if (b->mode == 1) for (j = 0; j < nobs; ++j) b->buf[j] = 1e200;
        if (b->mode == 2) for (j = 0; j < nobs; ++j) b->buf[j] = (j & 1) ? -2.5 : 2.5;
        if (b->mode == 7) b->res[i].var = NULL;
        if (b->mode == 3 && i == req->nitems - 1) {
            b->res[i].status = HYQ_E_MEMORY;
            b->res[i].mean = NULL;
            b->res[i].var = NULL;
        }
        if (b->mode == 4 && i == 0) b->res[i].mean = NULL;
        if (b->mode == 5 && i == 0) b->buf[0] = NAN;
        if (b->mode == 6 && i == 0) b->buf[0] = INFINITY;
    }
    *out = &b->rep;
    return HYQ_OK;
}

static const char *adv_err(void *self) { return ((adv_be_t *)self)->err; }
static void adv_destroy(void *self) { (void)self; }

static void init_adv(adv_be_t *b, int mode) {
    memset(b, 0, sizeof(*b));
    b->base.abi = HYQ_ABI;
    b->base.self = b;
    b->base.run = adv_run;
    b->base.error = adv_err;
    b->base.destroy = adv_destroy;
    b->mode = mode;
}

/* Bug #1 reproducer: column norm overflow (+Inf) passes !(cj > 0.0) at vqls.c:461 */
static void probe_col_norm_overflow(hyq_backend *ref) {
    size_t rp[3] = {0, 1, 3};
    int32_t ci[3] = {0, 0, 1};
    double val[3] = {1.5e308, 1.5e308, 1.0};
    double b[2] = {1.0, 1.0};
    hyq_csr csr = {2, 2, rp, ci, val};
    hyq_vqls_options o;
    hyq_alg *a;
    hyq_vqls_options_init(&o);
    a = hyq_vqls_new(&csr, b, &o);
    if (a) {
        hyq_report rep;
        int rc = hyq_run(a, ref, NULL, NULL);
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            printf("  BUG1 observed: rc=%d x=[%.3e, %.3e] err=%.3e\n", rc, rep.values[0], rep.values[1], rep.error);
        }
        a->destroy(a->self);
    }
    CHECK(a == NULL, "BUG1: column norm +Inf must be rejected (!isfinite(cj) at vqls.c:461)");
}

/* Bug #2 reproducers: vq_finish_pass overflow yields HYQ_OK with NaN/Inf at vqls.c:214-218 */
static void probe_finish_pass_overflow(hyq_backend *ref) {
    size_t rp[3] = {0, 1, 2};
    int32_t ci[2] = {0, 1};
    double val_sub[2] = {1e-310, 1.0};
    double b_sub[2] = {1e-310, 1.0};
    double val_nrm[2] = {3e-308, 1.0};
    double b_nrm[2] = {100.0, 1.0};
    hyq_csr csr_sub = {2, 2, rp, ci, val_sub};
    hyq_csr csr_nrm = {2, 2, rp, ci, val_nrm};
    hyq_vqls_options o;
    uint64_t seed;
    int sub_clean = 1, nrm_clean = 1, nrm_ref_clean = 1;

    for (seed = 1; seed <= 16; ++seed) {
        hyq_alg *a;
        hyq_report rep;
        int rc;
        hyq_vqls_options_init(&o);
        o.max_iters = 0;
        o.seed = seed;
        a = hyq_vqls_new(&csr_sub, b_sub, &o);
        if (a) {
            rc = hyq_run(a, ref, NULL, NULL);
            if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
                if (!isfinite(rep.values[0]) || !isfinite(rep.values[1]) || !isfinite(rep.error)) {
                    if (sub_clean) printf("  BUG2a observed (seed=%lu): rc=%d x=[%.3e, %.3e] err=%.3e\n",
                                          (unsigned long)seed, rc, rep.values[0], rep.values[1], rep.error);
                    sub_clean = 0;
                }
            }
            a->destroy(a->self);
        }
        a = hyq_vqls_new(&csr_nrm, b_nrm, &o);
        if (a) {
            rc = hyq_run(a, ref, NULL, NULL);
            if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
                if (!isfinite(rep.values[0]) || !isfinite(rep.values[1]) || !isfinite(rep.error)) {
                    if (nrm_clean) printf("  BUG2b observed (seed=%lu): rc=%d x=[%.3e, %.3e] err=%.3e\n",
                                          (unsigned long)seed, rc, rep.values[0], rep.values[1], rep.error);
                    nrm_clean = 0;
                }
            }
            a->destroy(a->self);
        }
        o.refine_passes = 2;
        a = hyq_vqls_new(&csr_nrm, b_nrm, &o);
        if (a) {
            rc = hyq_run(a, ref, NULL, NULL);
            if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
                if (!isfinite(rep.values[0]) || !isfinite(rep.values[1]) || !isfinite(rep.error)) {
                    if (nrm_ref_clean) printf("  BUG2c observed (seed=%lu): rc=%d x=[%.3e, %.3e] err=%.3e\n",
                                              (unsigned long)seed, rc, rep.values[0], rep.values[1], rep.error);
                    nrm_ref_clean = 0;
                }
            }
            a->destroy(a->self);
        }
    }
    CHECK(sub_clean, "BUG2a: y[j]=v/c overflow must not return HYQ_OK with NaN");
    CHECK(nrm_clean, "BUG2b: normal-double a*y[j] overflow must not return HYQ_OK with Inf/NaN");
    CHECK(nrm_ref_clean, "BUG2c: refined normal-double overflow must not return HYQ_OK with Inf/NaN");
}

static void probe_constructor_and_ansatz(hyq_backend *ref) {
    size_t rp1[2] = {0, 1};
    int32_t ci1[1] = {0};
    double v1[1] = {2.0}, b1[1] = {4.0};
    hyq_csr c1 = {1, 1, rp1, ci1, v1};
    hyq_vqls_options o;
    hyq_alg *a;
    const hyq_request *rq = NULL;
    hyq_report rep;

    size_t rp2[3] = {0, 1, 2};
    int32_t ci2[2] = {0, 1};
    double v2[2] = {1.0, 1.0}, b2[2] = {1.0, 1.0}, b2_inf[2] = {-INFINITY, 1.0};
    hyq_csr c2 = {2, 2, rp2, ci2, v2};
    hyq_vqls_options_init(&o);
    o.tol = INFINITY; CHECK(hyq_vqls_new(&c2, b2, &o) == NULL, "tol=Inf rejected");
    hyq_vqls_options_init(&o);
    o.gn_damping = -1.0; CHECK(hyq_vqls_new(&c2, b2, &o) == NULL, "gn_damping<0 rejected");
    hyq_vqls_options_init(&o);
    o.purify_state = -1; CHECK(hyq_vqls_new(&c2, b2, &o) == NULL, "purify_state=-1 rejected");
    hyq_vqls_options_init(&o);
    o.ansatz_bonds = 0x7fffffff;
    {
        size_t rp3[4] = {0, 1, 2, 3};
        int32_t ci3[3] = {0, 1, 2};
        double v3[3] = {1.0, 1.0, 1.0}, b3[3] = {1.0, 1.0, 1.0};
        hyq_csr c3 = {3, 3, rp3, ci3, v3};
        a = hyq_vqls_new(&c3, b3, &o);
        CHECK(a == NULL, "huge ansatz_bonds rejected on N=3");
        if (a) a->destroy(a->self);
    }
    hyq_vqls_options_init(&o);
    CHECK(hyq_vqls_new(&c2, b2_inf, &o) == NULL, "b=-Inf rejected");

    {
        size_t rpd[3] = {0, 2, 3};
        int32_t cid[3] = {0, 0, 1};
        double vd[3] = {1e308, -1e308, 1.0};
        hyq_csr cd = {2, 2, rpd, cid, vd};
        hyq_vqls_options_init(&o);
        CHECK(hyq_vqls_new(&cd, b2, &o) == NULL, "duplicate cancel to zero col rejected when b!=0");
    }
    hyq_vqls_options_init(&o);
    o.ansatz_bonds = 5;
    o.shots_per_setting = 200;
    a = hyq_vqls_new(&c1, b1, &o);
    CHECK(a != NULL, "N=1 ansatz_bonds=5 accepted (forces B=0)");
    if (a) {
        CHECK(a->next(a->self, &rq) == HYQ_NEED_DATA && rq && rq->items[0].circuit->nparams == 1 && rq->items[0].circuit->nops == 1,
              "N=1 forced B=0 -> nparams=1, nops=1");
        CHECK(hyq_run(a, ref, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK &&
              !(rep.flags & HYQ_FLAG_EXACT) && !(rep.flags & HYQ_FLAG_SYNTHETIC_SHOTS) && fabs(rep.values[0] - 2.0) < 0.25,
              "N=1 sampled run sane");
        a->destroy(a->self);
    }
    {
        size_t rp64[65], i;
        int32_t ci64[64];
        double v64[64], b64[64];
        hyq_csr c64;
        for (i = 0; i < 64; ++i) { rp64[i] = i; ci64[i] = (int32_t)i; v64[i] = 1.0; b64[i] = 1.0; }
        rp64[64] = 64;
        c64.nrows = 64; c64.ncols = 64; c64.row_ptr = rp64; c64.col_ind = ci64; c64.values = v64;
        hyq_vqls_options_init(&o);
        a = hyq_vqls_new(&c64, b64, &o);
        CHECK(a != NULL, "N=64 accepted");
        if (a && a->next(a->self, &rq) == HYQ_NEED_DATA && rq) {
            const hyq_circuit *c = rq->items[0].circuit;
            size_t m, k;
            int zok = 1;
            CHECK(c->nqubits == 6 && c->nparams == 76 && c->nops == 111 && rq->nitems == 64, "6Q B=35 layout");
            for (m = 0; m < rq->nitems; ++m)
                for (k = 0; k < rq->items[m].nobs; ++k)
                    zok &= rq->items[m].obs[k].terms[0].x == 0 && rq->items[m].obs[k].terms[0].z != 0 && rq->items[m].obs[k].terms[0].z < 64;
            CHECK(zok, "6Q Trap #19 Pauli mask bounds");
        }
        if (a) a->destroy(a->self);
    }
}

static void probe_feed_and_sm(hyq_backend *ref) {
    size_t rp[3] = {0, 2, 4};
    int32_t ci[4] = {0, 1, 0, 1};
    double val[4] = {2.0, 0.5, -0.3, 1.5}, b[2] = {1.0, -1.0}, bz[2] = {0.0, 0.0};
    hyq_csr csr = {2, 2, rp, ci, val};
    hyq_vqls_options o;
    hyq_alg *a;
    const hyq_request *rq1 = NULL, *rq2 = NULL;
    const hyq_reply *rep = NULL;
    hyq_reply bad;
    hyq_report rpt;
    adv_be_t adv;
    int rc, pur;

    hyq_vqls_options_init(&o);
    a = hyq_vqls_new(&csr, b, &o);
    CHECK(a != NULL, "sm setup");
    if (a) {
        CHECK(a->next(a->self, NULL) == HYQ_E_ARG, "next(NULL) -> HYQ_E_ARG");
        CHECK(a->report(a->self, NULL) == HYQ_E_ARG, "report(NULL) -> HYQ_E_ARG");
        CHECK(a->report(a->self, &rpt) == HYQ_OK && rpt.problem_size == 2 && rpt.quantum_size == 2, "mid-run report ok");
        CHECK(a->next(a->self, &rq1) == HYQ_NEED_DATA && a->next(a->self, &rq2) == HYQ_NEED_DATA && rq1 == rq2 && rq1->id == rq2->id, "next() idempotent");
        memset(&bad, 0, sizeof(bad));
        bad.request_id = rq1->id; bad.nitems = rq1->nitems + 1; bad.results = NULL;
        CHECK(a->feed(a->self, &bad) == HYQ_E_ARG && a->next(a->self, &rq2) == HYQ_E_ARG, "wrong nitems sticky HYQ_E_ARG");
        a->destroy(a->self);
    }
    a = hyq_vqls_new(&csr, b, &o);
    memset(&bad, 0, sizeof(bad));
    CHECK(a && a->feed(a->self, &bad) == HYQ_E_ARG, "feed before next -> HYQ_E_ARG");
    if (a) a->destroy(a->self);
    a = hyq_vqls_new(&csr, bz, &o);
    CHECK(a && a->feed(a->self, &bad) == HYQ_E_ARG, "feed after PH_DONE -> HYQ_E_ARG");
    if (a) a->destroy(a->self);
    a = hyq_vqls_new(&csr, b, &o);
    if (a && a->next(a->self, &rq1) == HYQ_NEED_DATA) {
        bad.request_id = rq1->id; bad.nitems = rq1->nitems; bad.results = NULL;
        CHECK(a->feed(a->self, &bad) == HYQ_E_ARG, "NULL results -> HYQ_E_ARG");
    }
    if (a) a->destroy(a->self);
    {
        static const int modes[5] = {3, 4, 5, 6, 7};
        static const int wants[5] = {HYQ_E_MEMORY, HYQ_E_BACKEND, HYQ_E_NUMERIC, HYQ_E_NUMERIC, HYQ_OK};
        size_t t;
        for (t = 0; t < 5; ++t) {
            init_adv(&adv, modes[t]);
            a = hyq_vqls_new(&csr, b, &o);
            rc = (a && a->next(a->self, &rq1) == HYQ_NEED_DATA && adv.base.run(adv.base.self, rq1, &rep) == HYQ_OK) ? a->feed(a->self, rep) : -99;
            CHECK(rc == wants[t], "adv mode %d got %d want %d", modes[t], rc, wants[t]);
            if (a) a->destroy(a->self);
        }
    }
    for (pur = 0; pur <= 1; ++pur) {
        int m;
        for (m = 0; m <= 2; ++m) {
            init_adv(&adv, m);
            hyq_vqls_options_init(&o);
            o.purify_state = pur;
            o.max_iters = 2;
            a = hyq_vqls_new(&csr, b, &o);
            rc = a ? hyq_run(a, &adv.base, NULL, NULL) : -99;
            CHECK(rc == HYQ_OK && a->report(a->self, &rpt) == HYQ_OK && isfinite(rpt.error) && isfinite(rpt.values[0]) && isfinite(rpt.values[1]),
                  "purify=%d adv mode=%d stays finite (rc=%d)", pur, m, rc);
            if (a) a->destroy(a->self);
        }
    }
    {
        int32_t folds[3] = {1, 3, 5};
        double ro[1] = {0.0};
        hyq_backend *zn = hyq_zne_new(ref, folds, 3, HYQ_ZNE_RICHARDSON);
        hyq_backend *rf = zn ? hyq_readout_fix_new(zn, ro, ro, 1) : NULL;
        hyq_vqls_options_init(&o);
        a = hyq_vqls_new(&csr, b, &o);
        rc = (a && rf) ? hyq_run(a, rf, NULL, NULL) : -99;
        CHECK(rc == HYQ_OK && a->report(a->self, &rpt) == HYQ_OK && (rpt.flags & HYQ_FLAG_MITIGATED) && rpt.error <= 1e-5,
              "readout_fix(zne(ref)) err=%.3e", rc == HYQ_OK ? rpt.error : -1.0);
        if (a) a->destroy(a->self);
        if (rf) rf->destroy(rf->self);
        if (zn) zn->destroy(zn->self);
    }
}

int main(void) {
    hyq_backend *ref = hyq_ref_statevector_new(7);
    if (!ref) { printf("FAIL: ref backend\n"); return 1; }
    probe_col_norm_overflow(ref);
    probe_finish_pass_overflow(ref);
    probe_constructor_and_ansatz(ref);
    probe_feed_and_sm(ref);
    ref->destroy(ref->self);
    printf("polemos vqls checks: %ld, failures: %d\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
