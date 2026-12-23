/* core/tests/test_core.c - Phase 0 C99 acceptance test suite for libhyq_core. */
#include "hyq/core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ASSERT_TRUE(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); \
        return 1; \
    } \
} while (0)

#define ASSERT_NEAR(a, b, tol, msg) do { \
    double _da = (a), _db = (b); \
    if (fabs(_da - _db) > (tol)) { \
        fprintf(stderr, "FAIL [%s:%d]: %s (%.15g vs %.15g, diff=%.3e > %.3e)\n", \
                __FILE__, __LINE__, msg, _da, _db, fabs(_da - _db), (double)(tol)); \
        return 1; \
    } \
} while (0)

/* --- Mock stateful multi-step algorithm to test hyq_run, budget, record, and partial replay --- */
typedef struct {
    hyq_alg        base;
    int            step;
    int            max_steps;
    double         theta;
    double         history[16];
    uint32_t       flags;
    hyq_op         ops[3];
    hyq_circuit    circ;
    hyq_pauli      pauli;
    hyq_observable obs;
    hyq_item       item;
    hyq_request    req;
} toy_alg_t;

static int toy_next(void *self, const hyq_request **out) {
    toy_alg_t *a = (toy_alg_t *)self;
    if (a->step >= a->max_steps) return HYQ_DONE;
    a->req.id = (uint64_t)(100 + a->step);
    a->req.nitems = 1;
    a->req.items = &a->item;
    *out = &a->req;
    return HYQ_NEED_DATA;
}

static int toy_feed(void *self, const hyq_reply *rep) {
    toy_alg_t *a = (toy_alg_t *)self;
    double m = rep->results[0].mean[0];
    a->history[a->step] = m;
    a->flags |= rep->results[0].flags;
    /* Deterministic parameter update driven by measured expectation */
    a->theta += 0.35 * (m + 0.25);
    a->step++;
    return HYQ_OK;
}

static int toy_report(void *self, hyq_report *out) {
    toy_alg_t *a = (toy_alg_t *)self;
    out->converged = (a->step == a->max_steps);
    out->flags = a->flags;
    out->nvalues = (size_t)a->step;
    out->values = a->history;
    out->error = (a->step > 0) ? fabs(a->history[a->step - 1] + 1.0) : 1.0;
    out->problem_size = 4;
    out->quantum_size = 4;
    return HYQ_OK;
}

static const char *toy_err(void *self) { (void)self; return ""; }

static void toy_init(toy_alg_t *a, int max_steps, uint64_t shots) {
    memset(a, 0, sizeof(*a));
    a->max_steps = max_steps;
    a->theta = 0.7;
    /* RY(theta) on q0, CX(0 -> 1), RZ(0.3) on q1 */
    a->ops[0].gate = HYQ_RY; a->ops[0].q[0] = 0; a->ops[0].a[0].param = 0; a->ops[0].a[0].scale = 1.0;
    a->ops[1].gate = HYQ_CX; a->ops[1].q[0] = 0; a->ops[1].q[1] = 1;
    a->ops[2].gate = HYQ_RZ; a->ops[2].q[0] = 1; a->ops[2].a[0].param = -1; a->ops[2].a[0].shift = 0.3;

    a->circ.id = 1;
    a->circ.nqubits = 2;
    a->circ.nparams = 1;
    a->circ.nops = 3;
    a->circ.ops = a->ops;

    a->pauli.x = 0;
    a->pauli.z = 3; /* Z0 Z1 */
    a->pauli.coeff = 1.0;
    a->obs.nterms = 1;
    a->obs.terms = &a->pauli;

    a->item.circuit = &a->circ;
    a->item.theta = &a->theta;
    a->item.kind = HYQ_AVERAGES;
    a->item.fold = 1;
    a->item.shots = shots;
    a->item.nobs = 1;
    a->item.obs = &a->obs;

    a->base.abi = HYQ_ABI;
    a->base.self = a;
    a->base.next = toy_next;
    a->base.feed = toy_feed;
    a->base.report = toy_report;
    a->base.error = toy_err;
}

/* --- Mock bad-ID backend --- */
typedef struct {
    hyq_backend base;
    int         calls;
    hyq_result  res;
    double      m, v;
    hyq_reply   rep;
} bad_id_backend_t;

static int bad_id_run(void *self, const hyq_request *req, const hyq_reply **out) {
    bad_id_backend_t *b = (bad_id_backend_t *)self;
    b->calls++;
    b->m = 0.0; b->v = 0.0;
    memset(&b->res, 0, sizeof(b->res));
    b->res.mean = &b->m; b->res.var = &b->v;
    memset(&b->rep, 0, sizeof(b->rep));
    b->rep.request_id = req->id + 999; /* wrong ID! */
    b->rep.nitems = req->nitems;
    b->rep.results = &b->res;
    *out = &b->rep;
    return HYQ_OK;
}

/* --- Mock fold-dependent noisy backend for ZNE & asymmetric readout backend for readout_fix --- */
typedef struct {
    hyq_backend base;
    int         exp_mode; /* 0: quadratic, 1: pure exp, 2: shifted exp */
    double      true_val;
    double      noise_rate;
    hyq_result *results;
    double     *buf;
    hyq_reply   rep;
} poly_noise_backend_t;

static int poly_noise_run(void *self, const hyq_request *req, const hyq_reply **out) {
    poly_noise_backend_t *b = (poly_noise_backend_t *)self;
    size_t i;
    free(b->results);
    free(b->buf);
    b->results = (hyq_result *)calloc(req->nitems, sizeof(hyq_result));
    b->buf = (double *)calloc(2 * req->nitems, sizeof(double));
    for (i = 0; i < req->nitems; ++i) {
        double lam = (double)req->items[i].fold * b->noise_rate;
        if (b->exp_mode == 1) {
            b->buf[2 * i] = b->true_val * exp(-lam);
        } else if (b->exp_mode == 2) {
            b->buf[2 * i] = -0.25 + (b->true_val + 0.25) * exp(-lam);
        } else {
            b->buf[2 * i] = b->true_val - 1.5 * lam + 0.4 * lam * lam;
        }
        b->buf[2 * i + 1] = 1e-4;
        b->results[i].status = HYQ_OK;
        b->results[i].mean = &b->buf[2 * i];
        b->results[i].var = &b->buf[2 * i + 1];
    }
    b->rep.request_id = req->id;
    b->rep.nitems = req->nitems;
    b->rep.results = b->results;
    b->rep.cost.circuits = req->nitems;
    *out = &b->rep;
    return HYQ_OK;
}

typedef struct {
    hyq_backend  base;
    hyq_backend *inner;
    double       u[2], d[2];
    hyq_result   res;
    double      *buf;
    hyq_reply    rep;
} ro_corrupt_backend_t;

static int ro_corrupt_run(void *self, const hyq_request *req, const hyq_reply **out) {
    ro_corrupt_backend_t *b = (ro_corrupt_backend_t *)self;
    /* Simulates exact asymmetric readout corruption on Z0 (s0 Z0 + b0 I), Z1 (s1 Z1 + b1 I), and Z0 Z1 */
    const hyq_reply *exact = NULL;
    hyq_pauli pz0 = {0, 1, 1.0}, pz1 = {0, 2, 1.0}, pzz = {0, 3, 1.0};
    hyq_observable base_obs[3];
    hyq_item base_it = req->items[0];
    hyq_request base_req;
    double ez0, ez1, ezz, mz0, mz1, mzz;
    double s0 = 1.0 - b->u[0] - b->d[0], sh0 = b->d[0] - b->u[0];
    double s1 = 1.0 - b->u[1] - b->d[1], sh1 = b->d[1] - b->u[1];
    size_t o;

    base_obs[0].nterms = 1; base_obs[0].terms = &pz0;
    base_obs[1].nterms = 1; base_obs[1].terms = &pz1;
    base_obs[2].nterms = 1; base_obs[2].terms = &pzz;
    base_it.nobs = 3;
    base_it.obs = base_obs;
    base_it.shots = 0;
    base_req.id = req->id;
    base_req.nitems = 1;
    base_req.items = &base_it;
    b->inner->run(b->inner->self, &base_req, &exact);

    ez0 = exact->results[0].mean[0];
    ez1 = exact->results[0].mean[1];
    ezz = exact->results[0].mean[2];
    mz0 = s0 * ez0 + sh0;
    mz1 = s1 * ez1 + sh1;
    mzz = (s0 * s1) * ezz + (s0 * sh1) * ez0 + (sh0 * s1) * ez1 + (sh0 * sh1);

    free(b->buf);
    b->buf = (double *)calloc(2 * req->items[0].nobs, sizeof(double));
    for (o = 0; o < req->items[0].nobs; ++o) {
        uint64_t z = req->items[0].obs[o].terms[0].z;
        double val = (z == 1) ? mz0 : ((z == 2) ? mz1 : mzz);
        b->buf[o] = val;
        b->buf[req->items[0].nobs + o] = 1e-5;
    }
    memset(&b->res, 0, sizeof(b->res));
    b->res.mean = b->buf;
    b->res.var = b->buf + req->items[0].nobs;
    b->rep.request_id = req->id;
    b->rep.nitems = 1;
    b->rep.results = &b->res;
    *out = &b->rep;
    return HYQ_OK;
}

static int test_budget_and_bad_id(void) {
    toy_alg_t alg;
    hyq_budget bud = {3, 0, 0.0}; /* allow at most 3 circuits; alg wants 6 */
    hyq_cost cost;
    hyq_backend *sim = hyq_ref_statevector_new(42);
    int s;

    toy_init(&alg, 6, 100);
    s = hyq_run(&alg.base, sim, &bud, &cost);
    ASSERT_TRUE(s == HYQ_E_BUDGET, "budget must stop run with HYQ_E_BUDGET");
    ASSERT_TRUE(cost.circuits == 3, "budget must stop BEFORE the 4th request executes");
    ASSERT_TRUE(alg.step == 3, "algorithm must have fed exactly 3 replies");

    /* Shot budget test */
    toy_init(&alg, 6, 250);
    bud.max_circuits = 0;
    bud.max_shots = 600; /* 2 requests = 500 shots ok; 3rd request (750) must be refused before running */
    s = hyq_run(&alg.base, sim, &bud, &cost);
    ASSERT_TRUE(s == HYQ_E_BUDGET && cost.shots == 500 && alg.step == 2,
                "shot budget must stop before exceeding max_shots");

    /* Bad request_id test */
    {
        bad_id_backend_t bad;
        memset(&bad, 0, sizeof(bad));
        bad.base.abi = HYQ_ABI;
        bad.base.self = &bad;
        bad.base.run = bad_id_run;
        toy_init(&alg, 2, 0);
        s = hyq_run(&alg.base, &bad.base, NULL, &cost);
        ASSERT_TRUE(s == HYQ_E_BACKEND && bad.calls == 1 && alg.step == 0,
                    "mismatched reply request_id must be refused immediately");
    }

    sim->destroy(sim->self);
    return 0;
}

static int test_record_and_partial_replay(void) {
    const char *log_file = "/tmp/hyq_phase0_replay_test.log";
    toy_alg_t full_alg, part_alg, resumed_alg;
    hyq_cost full_cost, resumed_cost;
    hyq_backend *sim1 = hyq_ref_statevector_new(20261223ULL);
    hyq_backend *sim2 = hyq_ref_statevector_new(20261223ULL);
    hyq_backend *sim3 = hyq_ref_statevector_new(20261223ULL);
    hyq_backend *rec = NULL;
    hyq_backend *rep = NULL;
    int s;

    /* 1. Uninterrupted 6-step run */
    toy_init(&full_alg, 6, 512);
    s = hyq_run(&full_alg.base, sim1, NULL, &full_cost);
    ASSERT_TRUE(s == HYQ_OK && full_alg.step == 6, "full run succeeded");

    /* 2. Interrupted run after 4 steps logged to disk */
    toy_init(&part_alg, 4, 512);
    rec = hyq_record_new(sim2, log_file);
    ASSERT_TRUE(rec != NULL, "record wrapper created");
    s = hyq_run(&part_alg.base, rec, NULL, NULL);
    ASSERT_TRUE(s == HYQ_OK && part_alg.step == 4, "partial recorded run succeeded");
    rec->destroy(rec->self);

    /* 3. Resume 6-step run from 4-step log + fallback live backend */
    toy_init(&resumed_alg, 6, 512);
    rep = hyq_replay_new(log_file, sim3);
    ASSERT_TRUE(rep != NULL, "replay wrapper opened log");
    s = hyq_run(&resumed_alg.base, rep, NULL, &resumed_cost);
    ASSERT_TRUE(s == HYQ_OK && resumed_alg.step == 6, "resumed run completed all 6 steps");
    ASSERT_TRUE(memcmp(full_alg.history, resumed_alg.history, 6 * sizeof(double)) == 0,
                "resumed trajectory must match uninterrupted trajectory BIT FOR BIT");

    rep->destroy(rep->self);
    sim1->destroy(sim1->self);
    sim2->destroy(sim2->self);
    sim3->destroy(sim3->self);
    remove(log_file);
    return 0;
}

static int test_zne_and_readout_fix(void) {
    /* 1. 3-fold Richardson ZNE recovers exact polynomial zero-noise limit */
    poly_noise_backend_t pnb;
    int32_t folds[3] = {1, 3, 5};
    hyq_backend *zne = NULL;
    hyq_pauli p = {0, 1, 1.0};
    hyq_observable obs = {1, &p};
    hyq_circuit dummy_c = {1, 1, 0, 0, NULL};
    hyq_item it;
    hyq_request req;
    const hyq_reply *rep = NULL;
    int s;

    memset(&pnb, 0, sizeof(pnb));
    pnb.base.abi = HYQ_ABI;
    pnb.base.self = &pnb;
    pnb.base.run = poly_noise_run;
    pnb.true_val = -0.8125;
    pnb.noise_rate = 0.04;

    zne = hyq_zne_new(&pnb.base, folds, 3, HYQ_ZNE_RICHARDSON);
    ASSERT_TRUE(zne != NULL, "zne created");

    memset(&it, 0, sizeof(it));
    it.circuit = &dummy_c;
    it.kind = HYQ_AVERAGES;
    it.fold = 1;
    it.shots = 1000;
    it.nobs = 1;
    it.obs = &obs;
    req.id = 7;
    req.nitems = 1;
    req.items = &it;

    s = zne->run(zne->self, &req, &rep);
    ASSERT_TRUE(s == HYQ_OK, "zne averages succeeded");
    ASSERT_TRUE((rep->results[0].flags & HYQ_FLAG_MITIGATED) != 0, "zne sets HYQ_FLAG_MITIGATED");
    ASSERT_NEAR(rep->results[0].mean[0], pnb.true_val, 1e-12, "3-point Richardson exact on quadratic noise");

    /* ZNE must refuse HYQ_COUNTS when fold > 1 */
    it.kind = HYQ_COUNTS;
    s = zne->run(zne->self, &req, &rep);
    ASSERT_TRUE(s == HYQ_E_UNSUPPORTED, "zne must refuse HYQ_COUNTS with fold > 1");
    zne->destroy(zne->self);

    /* Exponential ZNE: log-linear (twirled Pauli -> 0) and 3-point asymptotic (shifted <H>) */
    {
        hyq_backend *zne_exp = hyq_zne_new(&pnb.base, folds, 3, HYQ_ZNE_EXPONENTIAL);
        hyq_backend *zne_asy = hyq_zne_new(&pnb.base, folds, 3, HYQ_ZNE_EXP_ASYMPTOTIC);
        ASSERT_TRUE(zne_exp != NULL && zne_asy != NULL, "exponential zne wrappers created");
        it.kind = HYQ_AVERAGES;

        pnb.exp_mode = 1;
        ASSERT_TRUE(zne_exp->run(zne_exp->self, &req, &rep) == HYQ_OK, "pure exp zne ran");
        ASSERT_NEAR(rep->results[0].mean[0], pnb.true_val, 1e-12,
                    "HYQ_ZNE_EXPONENTIAL exact on twirled Pauli exponential decay");

        pnb.exp_mode = 2;
        ASSERT_TRUE(zne_asy->run(zne_asy->self, &req, &rep) == HYQ_OK, "asymptotic exp zne ran");
        ASSERT_NEAR(rep->results[0].mean[0], pnb.true_val, 1e-11,
                    "HYQ_ZNE_EXP_ASYMPTOTIC exact on shifted exponential decay");

        zne_exp->destroy(zne_exp->self);
        zne_asy->destroy(zne_asy->self);
    }
    free(pnb.results);
    free(pnb.buf);

    /* 2. Asymmetric 2-qubit readout_fix exact inversion */
    {
        hyq_backend *ref = hyq_ref_statevector_new(99);
        ro_corrupt_backend_t roc;
        hyq_backend *ro_fix = NULL;
        hyq_op ops[3];
        hyq_circuit c2;
        hyq_pauli terms[2] = {{0, 3, 1.2}, {0, 1, -0.5}}; /* 1.2 Z0 Z1 - 0.5 Z0 */
        hyq_observable h_obs = {2, terms};
        const hyq_reply *exact_rep = NULL, *mit_rep = NULL;

        memset(ops, 0, sizeof(ops));
        ops[0].gate = HYQ_RY; ops[0].q[0] = 0; ops[0].a[0].param = -1; ops[0].a[0].shift = 0.9;
        ops[1].gate = HYQ_RY; ops[1].q[0] = 1; ops[1].a[0].param = -1; ops[1].a[0].shift = -0.4;
        ops[2].gate = HYQ_CZ; ops[2].q[0] = 0; ops[2].q[1] = 1;
        c2.id = 2; c2.nqubits = 2; c2.nparams = 0; c2.nops = 3; c2.ops = ops;

        memset(&roc, 0, sizeof(roc));
        roc.base.abi = HYQ_ABI; roc.base.self = &roc; roc.base.run = ro_corrupt_run;
        roc.inner = ref;
        roc.u[0] = 0.03; roc.d[0] = 0.08; /* asymmetric! */
        roc.u[1] = 0.05; roc.d[1] = 0.02;

        ro_fix = hyq_readout_fix_new(&roc.base, roc.u, roc.d, 2);
        ASSERT_TRUE(ro_fix != NULL, "readout_fix created");

        memset(&it, 0, sizeof(it));
        it.circuit = &c2; it.kind = HYQ_AVERAGES; it.fold = 1; it.shots = 0; it.nobs = 1; it.obs = &h_obs;
        req.id = 11; req.nitems = 1; req.items = &it;

        double exact_mean;
        ASSERT_TRUE(ref->run(ref->self, &req, &exact_rep) == HYQ_OK, "exact ref ran");
        exact_mean = exact_rep->results[0].mean[0]; /* copy before next ref->run per core.h lifetime contract */
        ASSERT_TRUE(ro_fix->run(ro_fix->self, &req, &mit_rep) == HYQ_OK, "readout_fix ran");
        ASSERT_TRUE((mit_rep->results[0].flags & HYQ_FLAG_MITIGATED) != 0, "readout_fix sets HYQ_FLAG_MITIGATED");
        ASSERT_NEAR(mit_rep->results[0].mean[0], exact_mean, 1e-12,
                    "asymmetric 2-qubit readout_fix recovers exact expectation");
        ASSERT_TRUE(mit_rep->results[0].var[0] > 1e-5, "readout_fix inflates variance");

        ro_fix->destroy(ro_fix->self);
        free(roc.buf);
        ref->destroy(ref->self);
    }
    return 0;
}

static int test_ref_sim_gates_and_sampling(void) {
    /* Exercise U3, PRX, SX, ECR, RZZ, PAULI_ROT, tail sharing, and chi-squared counts */
    hyq_backend *sim = hyq_ref_statevector_new(1337ULL);
    hyq_op ops[7];
    hyq_circuit body, tail_x;
    hyq_op tail_op;
    double theta[2] = {0.65, -1.10};
    hyq_item items[3];
    hyq_request req;
    const hyq_reply *rep = NULL;
    size_t k;
    double norm2 = 0.0;

    memset(ops, 0, sizeof(ops));
    ops[0].gate = HYQ_SX;  ops[0].q[0] = 0;
    ops[1].gate = HYQ_U3;  ops[1].q[0] = 1;
    ops[1].a[0].param = 0; ops[1].a[0].scale = 1.0;
    ops[1].a[1].param = 1; ops[1].a[1].scale = 0.5;
    ops[1].a[2].param = -1; ops[1].a[2].shift = 0.25;
    ops[2].gate = HYQ_PRX; ops[2].q[0] = 2;
    ops[2].a[0].param = 1; ops[2].a[0].scale = -1.0;
    ops[2].a[1].param = -1; ops[2].a[1].shift = 0.4;
    ops[3].gate = HYQ_ECR; ops[3].q[0] = 0; ops[3].q[1] = 1;
    ops[4].gate = HYQ_RZZ; ops[4].q[0] = 1; ops[4].q[1] = 2;
    ops[4].a[0].param = 0; ops[4].a[0].scale = 1.2;
    ops[5].gate = HYQ_PAULI_ROT;
    ops[5].a[0].param = -1; ops[5].a[0].shift = 0.5;
    ops[5].x = 5; /* X0 X2 */
    ops[5].z = 3; /* Z0 Z1 -> Y0 Z1 X2 */
    ops[6].gate = HYQ_SWAP; ops[6].q[0] = 0; ops[6].q[1] = 2;

    body.id = 10; body.nqubits = 3; body.nparams = 2; body.nops = 7; body.ops = ops;

    memset(&tail_op, 0, sizeof(tail_op));
    tail_op.gate = HYQ_H; tail_op.q[0] = 0;
    tail_x.id = 11; tail_x.nqubits = 3; tail_x.nparams = 0; tail_x.nops = 1; tail_x.ops = &tail_op;

    memset(items, 0, sizeof(items));
    items[0].circuit = &body; items[0].theta = theta; items[0].kind = HYQ_EXACT_STATE; items[0].fold = 1;
    items[1].circuit = &body; items[1].theta = theta; items[1].kind = HYQ_COUNTS; items[1].fold = 1; items[1].shots = 40000;
    items[2].circuit = &body; items[2].theta = theta; items[2].tail = &tail_x; items[2].kind = HYQ_COUNTS; items[2].fold = 1; items[2].shots = 1000;

    req.id = 55; req.nitems = 3; req.items = items;
    ASSERT_TRUE(sim->run(sim->self, &req, &rep) == HYQ_OK, "3-item multi-gate request ran");

    /* Unitarity check: ||psi||^2 == 1 */
    for (k = 0; k < 8; ++k) {
        double r = rep->results[0].state[2 * k], m = rep->results[0].state[2 * k + 1];
        norm2 += r * r + m * m;
    }
    ASSERT_NEAR(norm2, 1.0, 1e-13, "all 1Q/2Q/PAULI_ROT/ECR/U3/RZZ gates preserve unitarity");

    /* Tail body-sharing billing check: body has 5 two-qubit equivalents (ECR, RZZ, 3Q PAULI_ROT=2, SWAP); evolved ONCE across 3 adjacent items! */
    ASSERT_TRUE(rep->cost.two_qubit_gates == 5, "adjacent items sharing (circuit, theta) evolve body once");

    /* Chi-squared goodness-of-fit test on 40,000 sampled bitstrings */
    {
        uint64_t obs_cnt[8] = {0, 0, 0, 0, 0, 0, 0, 0}, sum_cnt = 0;
        double chi2 = 0.0;
        int df = -1;
        for (k = 0; k < rep->results[1].nkeys; ++k) {
            if (k > 0) ASSERT_TRUE(rep->results[1].keys[k] > rep->results[1].keys[k - 1], "keys strictly ascending");
            obs_cnt[rep->results[1].keys[k]] = rep->results[1].counts[k];
            sum_cnt += rep->results[1].counts[k];
        }
        ASSERT_TRUE(sum_cnt == 40000, "counts sum to shots");
        for (k = 0; k < 8; ++k) {
            double r = rep->results[0].state[2 * k], m = rep->results[0].state[2 * k + 1];
            double p = r * r + m * m;
            double exp_c = 40000.0 * p;
            if (exp_c >= 20.0) {
                double diff = (double)obs_cnt[k] - exp_c;
                chi2 += (diff * diff) / exp_c;
                df++;
            }
        }
        /* For df <= 7, chi2 < 28 corresponds to p > 2e-4 */
        ASSERT_TRUE(df >= 1 && chi2 < 28.0, "sampled bitstrings pass chi-squared goodness-of-fit");
    }

    sim->destroy(sim->self);
    return 0;
}

static int test_restrike_regressions(void) {
    /* 1. record(zne(ref)) enforces pre-request budget via delegated quote() */
    {
        const char *log_file = "/tmp/hyq_restrike_quote_test.log";
        hyq_backend *ref = hyq_ref_statevector_new(7);
        int32_t folds[3] = {1, 3, 5};
        hyq_backend *zne = hyq_zne_new(ref, folds, 3, HYQ_ZNE_RICHARDSON);
        hyq_backend *rec = hyq_record_new(zne, log_file);
        toy_alg_t alg;
        hyq_budget bud = {5, 0, 0.0}; /* 1 item * 3 folds = 3 ok; 2nd step = 6 > 5 must stop */
        hyq_cost cost;
        int s;

        ASSERT_TRUE(rec != NULL && zne != NULL, "record(zne(ref)) created");
        toy_init(&alg, 4, 0);
        s = hyq_run(&alg.base, rec, &bud, &cost);
        ASSERT_TRUE(s == HYQ_E_BUDGET, "record(zne) budget must stop with HYQ_E_BUDGET");
        ASSERT_TRUE(cost.circuits == 3 && alg.step == 1,
                    "record(zne) must execute exactly 1 step (3 circuits) before refusing step 2");
        rec->destroy(rec->self);

        /* 2. replay under hyq_budget hits exact boundary on logged AND fallback steps via peek quote */
        {
            hyq_backend *ref2 = hyq_ref_statevector_new(7);
            hyq_backend *zne2 = hyq_zne_new(ref2, folds, 3, HYQ_ZNE_RICHARDSON);
            hyq_backend *rep = hyq_replay_new(log_file, zne2);
            hyq_cost cost2;
            ASSERT_TRUE(rep != NULL, "replay(zne2) created");
            toy_init(&alg, 4, 0);
            s = hyq_run(&alg.base, rep, &bud, &cost2);
            ASSERT_TRUE(s == HYQ_E_BUDGET, "replay(zne) budget must stop with HYQ_E_BUDGET");
            ASSERT_TRUE(cost2.circuits == 3 && alg.step == 1,
                        "replay(zne) peek quote must match recorded run budget boundary");
            rep->destroy(rep->self);
            zne2->destroy(zne2->self);
            ref2->destroy(ref2->self);
        }

        zne->destroy(zne->self);
        ref->destroy(ref->self);
        remove(log_file);
    }

    /* 3. HYQ_FLAG_ZNE_FALLBACK set on non-monotonic EXPONENTIAL data, NOT on exact decay / constant */
    {
        poly_noise_backend_t pnb;
        int32_t folds[3] = {1, 3, 5};
        hyq_backend *zne_exp, *zne_asy;
        hyq_pauli p = {0, 1, 1.0};
        hyq_observable obs = {1, &p};
        hyq_circuit dummy_c = {1, 1, 0, 0, NULL};
        hyq_item it;
        hyq_request req;
        const hyq_reply *rep = NULL;

        memset(&pnb, 0, sizeof(pnb));
        pnb.base.abi = HYQ_ABI; pnb.base.self = &pnb; pnb.base.run = poly_noise_run;
        pnb.true_val = 0.8; pnb.noise_rate = 0.1;

        memset(&it, 0, sizeof(it));
        it.circuit = &dummy_c; it.kind = HYQ_AVERAGES; it.fold = 1; it.shots = 0; it.nobs = 1; it.obs = &obs;
        req.id = 21; req.nitems = 1; req.items = &it;

        /* Exact exponential decay -> NO fallback flag */
        zne_exp = hyq_zne_new(&pnb.base, folds, 3, HYQ_ZNE_EXPONENTIAL);
        pnb.exp_mode = 1;
        ASSERT_TRUE(zne_exp->run(zne_exp->self, &req, &rep) == HYQ_OK, "exact exp ran");
        ASSERT_TRUE((rep->results[0].flags & HYQ_FLAG_ZNE_FALLBACK) == 0,
                    "exact EXPONENTIAL decay must NOT set HYQ_FLAG_ZNE_FALLBACK");

        /* Quadratic increasing / non-monotonic curve with negative true_val -> triggers fallback flag */
        pnb.exp_mode = 0;
        pnb.true_val = 0.05;
        pnb.noise_rate = 0.25; /* fold 1: -0.30, fold 3: -0.85, fold 5: -1.20 -> sign ok but magnitude grows */
        ASSERT_TRUE(zne_exp->run(zne_exp->self, &req, &rep) == HYQ_OK, "non-monotonic exp ran");
        ASSERT_TRUE((rep->results[0].flags & HYQ_FLAG_ZNE_FALLBACK) != 0,
                    "EXPONENTIAL fallback must set HYQ_FLAG_ZNE_FALLBACK");
        zne_exp->destroy(zne_exp->self);

        /* Constant noiseless data (noise_rate = 0) on EXP_ASYMPTOTIC -> exact, NO fallback flag */
        zne_asy = hyq_zne_new(&pnb.base, folds, 3, HYQ_ZNE_EXP_ASYMPTOTIC);
        pnb.exp_mode = 2; pnb.true_val = 0.6; pnb.noise_rate = 0.0;
        ASSERT_TRUE(zne_asy->run(zne_asy->self, &req, &rep) == HYQ_OK, "constant asym ran");
        ASSERT_NEAR(rep->results[0].mean[0], 0.6, 1e-14, "constant EXP_ASYMPTOTIC preserves exact value");
        ASSERT_TRUE((rep->results[0].flags & HYQ_FLAG_ZNE_FALLBACK) == 0,
                    "constant EXP_ASYMPTOTIC must NOT set HYQ_FLAG_ZNE_FALLBACK");

        /* Small |d1| (~9e-9) Prony analytical Jacobian variance must be strictly > 0 and accurate
           (old finite-difference eps=1e-7 flipped sign of dp2 and silently returned var=0.0). */
        pnb.exp_mode = 2; pnb.true_val = -0.25 + 1e-7; pnb.noise_rate = 0.05;
        ASSERT_TRUE(zne_asy->run(zne_asy->self, &req, &rep) == HYQ_OK, "tiny-d1 asym ran");
        ASSERT_TRUE((rep->results[0].flags & HYQ_FLAG_ZNE_FALLBACK) == 0,
                    "tiny-d1 EXP_ASYMPTOTIC uses analytical Prony branch");
        ASSERT_NEAR(rep->results[0].mean[0], pnb.true_val, 1e-10, "tiny-d1 EXP_ASYMPTOTIC recovers true value");
        ASSERT_TRUE(rep->results[0].var[0] > 1e-4,
                    "tiny-d1 EXP_ASYMPTOTIC analytical variance must be non-zero (fixes old FD bug)");
        zne_asy->destroy(zne_asy->self);
        free(pnb.results);
        free(pnb.buf);
    }

    /* 4. readout_fix(ref_sim) quote == run exact cost.shots on all-Z (1x) and non-diagonal (3x) */
    {
        hyq_backend *ref = hyq_ref_statevector_new(123);
        double u[3] = {0.02, 0.03, 0.01}, d[3] = {0.04, 0.01, 0.02};
        hyq_backend *ro = hyq_readout_fix_new(ref, u, d, 3);
        hyq_op ops[2];
        hyq_circuit c;
        hyq_pauli pz = {0, 3, 1.0};      /* Z0 Z1 */
        hyq_pauli px = {5, 0, 1.0};      /* X0 X2 -> expands to X0, X2, X0 X2 (3 terms) */
        hyq_observable oz = {1, &pz};
        hyq_observable ox = {1, &px};
        hyq_item it;
        hyq_request req;
        hyq_cost qc;
        const hyq_reply *rep = NULL;

        memset(ops, 0, sizeof(ops));
        ops[0].gate = HYQ_H; ops[0].q[0] = 0;
        ops[1].gate = HYQ_CX; ops[1].q[0] = 0; ops[1].q[1] = 2;
        c.id = 42; c.nqubits = 3; c.nparams = 0; c.nops = 2; c.ops = ops;

        memset(&it, 0, sizeof(it));
        it.circuit = &c; it.kind = HYQ_AVERAGES; it.fold = 1; it.shots = 200; it.nobs = 1; it.obs = &oz;
        req.id = 31; req.nitems = 1; req.items = &it;
        ASSERT_TRUE(ro->quote(ro->self, &req, &qc) == HYQ_OK, "ro quote all-Z ok");
        ASSERT_TRUE(ro->run(ro->self, &req, &rep) == HYQ_OK, "ro run all-Z ok");
        ASSERT_TRUE(qc.shots == 200 && rep->cost.shots == 200,
                    "all-Z readout_fix(ref_sim) shares single Z-basis batch (1x shots)");
        ASSERT_TRUE((rep->results[0].flags & HYQ_FLAG_SYNTHETIC_SHOTS) == 0,
                    "all-Z shot draws must NOT set HYQ_FLAG_SYNTHETIC_SHOTS");

        it.obs = &ox;
        req.id = 32;
        ASSERT_TRUE(ro->quote(ro->self, &req, &qc) == HYQ_OK, "ro quote non-diag ok");
        ASSERT_TRUE(ro->run(ro->self, &req, &rep) == HYQ_OK, "ro run non-diag ok");
        ASSERT_TRUE(qc.shots == 600 && rep->cost.shots == 600,
                    "non-diagonal X0 X2 readout_fix(ref_sim) quote == run == 3 * shots");
        ASSERT_TRUE((rep->results[0].flags & HYQ_FLAG_SYNTHETIC_SHOTS) != 0,
                    "non-diagonal Bernoulli shot draws MUST set HYQ_FLAG_SYNTHETIC_SHOTS");

        ro->destroy(ro->self);
        ref->destroy(ref->self);
    }

    /* 5. R2: HYQ_ABI == 3 and stale abi == 2 backend rejected by hyq_run */
    {
        hyq_backend *ref = hyq_ref_statevector_new(1);
        toy_alg_t alg;
        hyq_cost cost;
        ASSERT_TRUE(HYQ_ABI == 3, "HYQ_ABI must be 3 after quote/twirl_instance layout changes");
        ref->abi = 2;
        toy_init(&alg, 1, 0);
        ASSERT_TRUE(hyq_run(&alg.base, ref, NULL, &cost) == HYQ_E_ARG,
                    "hyq_run must reject stale HYQ_ABI=2 backend with HYQ_E_ARG");
        ref->destroy(ref->self);
    }
    return 0;
}

int main(void) {
    if (test_budget_and_bad_id() != 0) return 1;
    if (test_record_and_partial_replay() != 0) return 1;
    if (test_zne_and_readout_fix() != 0) return 1;
    if (test_ref_sim_gates_and_sampling() != 0) return 1;
    if (test_restrike_regressions() != 0) return 1;
    printf("libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.\n");
    return 0;
}
