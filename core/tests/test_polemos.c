/* core/tests/test_polemos.c - r001 03_polemos adversarial probes (Claude Opus Hitman).
   One probe per process:  ./test_polemos <probe>   (no argument lists probes).
   Exit 0 = contract HOLDS, exit 1 = BUG exposed, crash/abort = BUG exposed (memory / UB).
   Driver: core/tests/run_polemos.sh (UBSan -fno-sanitize-recover + macOS Guard Malloc). */
#include "hyq/core.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HOLDS(...) do { printf("HOLDS: " __VA_ARGS__); printf("\n"); return 0; } while (0)
#define BUG(...)   do { printf("BUG: "   __VA_ARGS__); printf("\n"); return 1; } while (0)

static const char *g_log = "build/polemos_probe.log";

/* ------------------------------------------------------------------ helpers */
static hyq_op mkop(int32_t g, int32_t q0, int32_t q1) {
    hyq_op op;
    int k;
    memset(&op, 0, sizeof(op));
    op.gate = g;
    op.q[0] = q0;
    op.q[1] = q1;
    for (k = 0; k < 3; ++k) { op.a[k].param = -1; op.a[k].scale = 1.0; op.a[k].shift = 0.0; }
    return op;
}
static hyq_op mkrot(int32_t g, int32_t q0, int32_t q1, double a0, double a1, double a2) {
    hyq_op op = mkop(g, q0, q1);
    op.a[0].shift = a0; op.a[1].shift = a1; op.a[2].shift = a2;
    return op;
}
static hyq_circuit mkcirc(uint64_t id, int32_t nq, const hyq_op *ops, size_t nops) {
    hyq_circuit c;
    c.id = id; c.nqubits = nq; c.nparams = 0; c.nops = nops; c.ops = ops;
    return c;
}
static hyq_item mkitem(const hyq_circuit *c, int32_t kind, uint64_t shots, size_t nobs, const hyq_observable *obs) {
    hyq_item it;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.theta = NULL; it.tail = NULL; it.kind = kind; it.fold = 1;
    it.shots = shots; it.nobs = nobs; it.obs = obs;
    return it;
}
static void kill_backend(hyq_backend *b) { if (b) b->destroy(b->self); }

/* Run circuit on ref sim, return EXACT_STATE copy (re,im interleaved) in out[2*dim]. */
static int exact_state(const hyq_op *ops, size_t nops, int32_t nq, double *out) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    hyq_circuit c = mkcirc(1, nq, ops, nops);
    hyq_item it = mkitem(&c, HYQ_EXACT_STATE, 0, 0, NULL);
    hyq_request req; const hyq_reply *rep = NULL;
    int s;
    req.id = 1; req.nitems = 1; req.items = &it;
    s = ref->run(ref->self, &req, &rep);
    if (s >= 0) memcpy(out, rep->results[0].state, sizeof(double) * 2 * ((size_t)1 << nq));
    kill_backend(ref);
    return s;
}

/* ------------------------------------------------------------- mock backend */
enum { MOCK_CONST = 0, MOCK_FAIL_NULL, MOCK_EXP, MOCK_ASYM, MOCK_SPECIAL };

typedef struct {
    hyq_backend base;
    int         mode;
    int         calls;
    double      seconds;
    hyq_reply   rep;
    hyq_result  res[64];
    double      buf[4096];
} mock_t;

static const double k_special[6] = {
    0x1p-1074,                 /* smallest subnormal   */
    0x1.fffffffffffffp-1023,   /* largest subnormal    */
    -0.0,
    DBL_MAX,
    -HUGE_VAL,
    0x1.0000000000001p+0       /* 1 + ulp              */
};

static int mock_run(void *self, const hyq_request *req, const hyq_reply **out) {
    mock_t *m = (mock_t *)self;
    size_t i, o, used = 0;
    uint64_t shots = 0;
    m->calls++;
    if (req->nitems > 64) return HYQ_E_ARG;
    for (i = 0; i < req->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        hyq_result *r = &m->res[i];
        double x = (double)it->fold;
        memset(r, 0, sizeof(*r));
        shots += it->shots;
        if (m->mode == MOCK_FAIL_NULL) { r->status = HYQ_E_NUMERIC; continue; }
        r->mean = m->buf + used;
        r->var = m->buf + used + it->nobs;
        for (o = 0; o < it->nobs; ++o) {
            double y = 0.5, v = 1e-4;
            if (m->mode == MOCK_EXP) y = exp(-0.1 * x);
            else if (m->mode == MOCK_ASYM) y = 0.2 + 0.7 * exp(-0.3 * x);
            else if (m->mode == MOCK_SPECIAL) { y = k_special[o % 6]; v = -k_special[(o + 1) % 6]; }
            m->buf[used + o] = y;
            m->buf[used + it->nobs + o] = v;
        }
        used += 2 * it->nobs;
        r->status = HYQ_OK;
    }
    m->rep.request_id = req->id;
    m->rep.nitems = req->nitems;
    m->rep.results = m->res;
    m->rep.cost.circuits = req->nitems;
    m->rep.cost.shots = shots;
    m->rep.cost.two_qubit_gates = 0;
    m->rep.cost.seconds = m->seconds;
    *out = &m->rep;
    return HYQ_OK;
}
static const char *mock_err(void *self) { (void)self; return "mock"; }
static void mock_destroy(void *self) { free(self); }
static hyq_backend *mock_new(int mode) {
    mock_t *m = (mock_t *)calloc(1, sizeof(mock_t));
    m->mode = mode;
    m->base.abi = HYQ_ABI; m->base.self = m;
    m->base.run = mock_run; m->base.error = mock_err; m->base.destroy = mock_destroy;
    return &m->base;
}

/* --------------------------------------------------------------- mock alg */
typedef struct {
    hyq_alg     base;
    hyq_request req;
    int         remaining;
    int         fed;
} malg_t;
static int malg_next(void *self, const hyq_request **out) {
    malg_t *a = (malg_t *)self;
    if (a->remaining <= 0) return HYQ_DONE;
    a->remaining--;
    a->req.id++;
    *out = &a->req;
    return HYQ_NEED_DATA;
}
static int malg_feed(void *self, const hyq_reply *rep) { (void)rep; ((malg_t *)self)->fed++; return HYQ_OK; }
static void malg_init(malg_t *a, const hyq_item *items, size_t n, int reps) {
    memset(a, 0, sizeof(*a));
    a->base.abi = HYQ_ABI; a->base.self = a;
    a->base.next = malg_next; a->base.feed = malg_feed;
    a->req.id = 100; a->req.nitems = n; a->req.items = items;
    a->remaining = reps;
}

/* ================================================================= PROBES */

/* hyq_run: uint64 shot sum wraps -> budget guard bypassed. */
static int p_run_shots_overflow(void) {
    hyq_backend *mk = mock_new(MOCK_CONST);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item items[2];
    hyq_budget bud = {0, 1000, 0.0};
    hyq_cost tot; malg_t a; int s, calls;
    items[0] = mkitem(&c, HYQ_AVERAGES, UINT64_MAX, 1, &ob);
    items[1] = mkitem(&c, HYQ_AVERAGES, 2, 1, &ob);
    malg_init(&a, items, 2, 1);
    s = hyq_run(&a.base, mk, &bud, &tot);
    calls = ((mock_t *)mk->self)->calls;
    kill_backend(mk);
    if (calls > 0) BUG("shots UINT64_MAX+2 wrapped to 1 <= max_shots=1000; backend dispatched (status %d)", s);
    HOLDS("overflowing shot sum refused (status %d)", s);
}

/* hyq_run: pre-check counts nitems, but ZNE bills nitems*nfolds -> budget overshoot. */
static int p_run_zne_budget_overshoot(void) {
    hyq_backend *ref = hyq_ref_statevector_new(7);
    int32_t folds[3] = {1, 3, 5};
    hyq_backend *z = hyq_zne_new(ref, folds, 3, HYQ_ZNE_RICHARDSON);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli x0 = {1, 0, 1.0};
    hyq_observable ob = {1, &x0};
    hyq_item items[2];
    hyq_budget bud = {4, 0, 0.0};
    hyq_cost tot; malg_t a; int s;
    items[0] = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    items[1] = items[0];
    malg_init(&a, items, 2, 1);
    s = hyq_run(&a.base, z, &bud, &tot);
    kill_backend(z); kill_backend(ref);
    if (tot.circuits > bud.max_circuits)
        BUG("max_circuits=4 but hyq_run returned %d with total.circuits=%llu (pre-check saw 2 items, zne billed 6)",
            s, (unsigned long long)tot.circuits);
    HOLDS("budget respected through zne (total.circuits=%llu, status %d)", (unsigned long long)tot.circuits, s);
}

/* hyq_run: NaN cost.seconds disables max_seconds forever. */
static int p_run_nan_seconds(void) {
    hyq_backend *mk = mock_new(MOCK_CONST);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 0, NULL);
    hyq_budget bud = {0, 0, 1.0};
    hyq_cost tot; malg_t a; int s, calls;
    ((mock_t *)mk->self)->seconds = NAN;
    malg_init(&a, &it, 1, 5);
    s = hyq_run(&a.base, mk, &bud, &tot);
    calls = ((mock_t *)mk->self)->calls;
    kill_backend(mk);
    if (calls == 5 && s == HYQ_OK) BUG("backend reported cost.seconds=NaN; max_seconds=1.0 never tripped, %d/5 requests ran, HYQ_OK", calls);
    HOLDS("NaN seconds rejected (calls=%d status=%d)", calls, s);
}

/* record: logs r->mean of a FAILED item (status<0, mean==NULL) -> NULL deref. */
static int p_record_failed_item(void) {
    hyq_backend *mk = mock_new(MOCK_FAIL_NULL);
    hyq_backend *rec = hyq_record_new(mk, g_log);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    req.id = 5; req.nitems = 1; req.items = &it;
    s = rec->run(rec->self, &req, &rep);   /* crashes here if bug present */
    kill_backend(rec); kill_backend(mk);
    HOLDS("record survived failed item (status %d)", s);
}

/* replay: hostile nobs = 2^63 makes 2*nobs wrap to 0 -> write through NULL / past buffer. */
static int p_replay_hostile_nobs(void) {
    FILE *fp = fopen(g_log, "w");
    hyq_backend *rp; hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    fprintf(fp, "HYQ_LOG_V2\nREQ 7 1 1 0 0 0x0p+0\nITEM 1 0 0 9223372036854775808 0 0\nMEAN");
    { int k; for (k = 0; k < 600; ++k) fprintf(fp, " 0x1p+0"); }
    fprintf(fp, "\n");
    fclose(fp);
    rp = hyq_replay_new(g_log, NULL);
    req.id = 7; req.nitems = 1; req.items = &it;
    s = rp->run(rp->self, &req, &rep);     /* crashes here if bug present */
    kill_backend(rp);
    if (s == HYQ_OK) BUG("hostile log with nobs=2^63 accepted with HYQ_OK");
    HOLDS("hostile nobs rejected (status %d)", s);
}

/* replay: logged nobs=1 replayed against live nobs=3 -> HYQ_OK with 2 phantom means. */
static int p_replay_shape_mismatch(void) {
    hyq_backend *mk = mock_new(MOCK_CONST);
    hyq_backend *rec = hyq_record_new(mk, g_log), *rp;
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob[3] = {{1, &z0}, {1, &z0}, {1, &z0}};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    req.id = 9; req.nitems = 1; req.items = &it;
    rec->run(rec->self, &req, &rep);
    kill_backend(rec); kill_backend(mk);
    rp = hyq_replay_new(g_log, NULL);
    it.nobs = 3;                           /* live request now asks for 3 observables */
    s = rp->run(rp->self, &req, &rep);
    kill_backend(rp);
    if (s == HYQ_OK) BUG("replay returned HYQ_OK for live nobs=3 although log holds nobs=1 (means[1..2] are foreign buffer data)");
    HOLDS("shape mismatch rejected (status %d)", s);
}

/* record+replay: subnormals, -0.0, DBL_MAX, -inf, 1+ulp must survive %a bit-exactly. */
static int p_record_replay_special_floats(void) {
    hyq_backend *mk = mock_new(MOCK_SPECIAL);
    hyq_backend *rec = hyq_record_new(mk, g_log), *rp;
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob[6] = {{1, &z0}, {1, &z0}, {1, &z0}, {1, &z0}, {1, &z0}, {1, &z0}};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 6, ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    double want_m[6], want_v[6];
    req.id = 11; req.nitems = 1; req.items = &it;
    rec->run(rec->self, &req, &rep);
    memcpy(want_m, rep->results[0].mean, sizeof(want_m));
    memcpy(want_v, rep->results[0].var, sizeof(want_v));
    kill_backend(rec); kill_backend(mk);
    rp = hyq_replay_new(g_log, NULL);
    s = rp->run(rp->self, &req, &rep);
    if (s < 0) { kill_backend(rp); BUG("replay of special floats failed: status %d", s); }
    if (memcmp(want_m, rep->results[0].mean, sizeof(want_m)) || memcmp(want_v, rep->results[0].var, sizeof(want_v))) {
        kill_backend(rp); BUG("special floats not bit-exact through %%a record/replay");
    }
    kill_backend(rp);
    HOLDS("subnormal / -0.0 / DBL_MAX / -inf / 1+ulp bit-exact through %%a log");
}

/* ref: observable term on qubit 5 of a 2-qubit circuit silently becomes identity. */
static int p_ref_obs_out_of_range(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    hyq_op op = mkop(HYQ_X, 0, 0);
    hyq_circuit c = mkcirc(1, 2, &op, 1);
    hyq_pauli z5 = {0, 1ULL << 5, 1.0};
    hyq_observable ob = {1, &z5};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    req.id = 1; req.nitems = 1; req.items = &it;
    s = ref->run(ref->self, &req, &rep);
    if (s >= 0) {
        double v = rep->results[0].mean[0];
        kill_backend(ref);
        BUG("<Z_5> on a 2-qubit circuit returned HYQ_OK with value %.3f (masked to identity)", v);
    }
    kill_backend(ref);
    HOLDS("out-of-range observable rejected (status %d)", s);
}

/* ref: PAULI_ROT with support beyond nqubits silently becomes a global phase. */
static int p_ref_paulirot_out_of_range(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    hyq_op op = mkrot(HYQ_PAULI_ROT, 0, 0, 1.0, 0, 0);
    hyq_circuit c;
    hyq_item it;
    hyq_request req; const hyq_reply *rep = NULL; int s;
    op.x = 1ULL << 5;
    c = mkcirc(1, 2, &op, 1);
    it = mkitem(&c, HYQ_EXACT_STATE, 0, 0, NULL);
    req.id = 1; req.nitems = 1; req.items = &it;
    s = ref->run(ref->self, &req, &rep);
    kill_backend(ref);
    if (s >= 0) BUG("PAULI_ROT(X_5) on 2-qubit circuit returned HYQ_OK (acted as global phase)");
    HOLDS("out-of-range PAULI_ROT rejected (status %d)", s);
}

/* ref: COUNTS shots*8 overflows the malloc size -> heap overflow while drawing. */
static int p_ref_counts_shots_overflow(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_item it = mkitem(&c, HYQ_COUNTS, (1ULL << 61) + 1, 0, NULL);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    req.id = 1; req.nitems = 1; req.items = &it;
    s = ref->run(ref->self, &req, &rep);   /* crashes here if bug present */
    kill_backend(ref);
    if (s >= 0) BUG("COUNTS with 2^61+1 shots returned HYQ_OK");
    HOLDS("absurd shot count refused (status %d)", s);
}

/* ECR against Qiskit's published matrix (basis index = q0 + 2*q1). */
static int p_ecr_vs_qiskit(void) {
    const double r = 0.70710678118654752440;
    /* Qiskit ECR = 1/sqrt2 [[0,1,0,i],[1,0,-i,0],[0,i,0,1],[-i,0,1,0]]: M[row][col] = (re, im) */
    const double M[4][4][2] = {
        {{0, 0}, {1, 0}, {0, 0}, {0, 1}},
        {{1, 0}, {0, 0}, {0, -1}, {0, 0}},
        {{0, 0}, {0, 1}, {0, 0}, {1, 0}},
        {{0, -1}, {0, 0}, {1, 0}, {0, 0}}};
    int j, k;
    double worst = 0.0;
    for (j = 0; j < 4; ++j) {
        hyq_op ops[3]; size_t n = 0; double st[8];
        if (j & 1) ops[n++] = mkop(HYQ_X, 0, 0);
        if (j & 2) ops[n++] = mkop(HYQ_X, 1, 0);
        ops[n++] = mkop(HYQ_ECR, 0, 1);
        if (exact_state(ops, n, 2, st) < 0) BUG("ECR run failed");
        for (k = 0; k < 4; ++k) {
            double dr = fabs(st[2 * k] - r * M[k][j][0]), di = fabs(st[2 * k + 1] - r * M[k][j][1]);
            if (dr > worst) worst = dr;
            if (di > worst) worst = di;
        }
    }
    if (worst > 1e-14) BUG("HYQ_ECR(q0=0,q1=1) differs from Qiskit ECR by %.3e", worst);
    HOLDS("HYQ_ECR(0,1) == Qiskit ECR exactly (max |diff| %.1e)", worst);
}

/* U3 == RZ(phi) RY(theta) RZ(lam) exactly; == Qiskit U3 up to e^{-i(phi+lam)/2}; PRX == RZ RX RZ. */
static int p_u3_prx_conventions(void) {
    const double th = 0.7, ph = -1.3, la = 2.1;
    double worst = 0.0;
    int j, k;
    for (j = 0; j < 2; ++j) {
        hyq_op a[2], b[4]; size_t na = 0, nb = 0;
        double sa[4], sb[4], qr, qi, gr = cos(-0.5 * (ph + la)), gi = sin(-0.5 * (ph + la));
        if (j) { a[na++] = mkop(HYQ_X, 0, 0); b[nb++] = mkop(HYQ_X, 0, 0); }
        a[na++] = mkrot(HYQ_U3, 0, 0, th, ph, la);
        b[nb++] = mkrot(HYQ_RZ, 0, 0, la, 0, 0);
        b[nb++] = mkrot(HYQ_RY, 0, 0, th, 0, 0);
        b[nb++] = mkrot(HYQ_RZ, 0, 0, ph, 0, 0);
        exact_state(a, na, 1, sa);
        exact_state(b, nb, 1, sb);
        for (k = 0; k < 4; ++k) if (fabs(sa[k] - sb[k]) > worst) worst = fabs(sa[k] - sb[k]);
        /* Qiskit U(th,ph,la) column j:  j=0: (c, e^{i ph} s);  j=1: (-e^{i la} s, e^{i(ph+la)} c) */
        for (k = 0; k < 2; ++k) {
            double c = cos(0.5 * th), s = sin(0.5 * th);
            double ur, ui;
            if (j == 0) { ur = k ? cos(ph) * s : c;  ui = k ? sin(ph) * s : 0.0; }
            else        { ur = k ? cos(ph + la) * c : -cos(la) * s; ui = k ? sin(ph + la) * c : -sin(la) * s; }
            qr = gr * ur - gi * ui; qi = gr * ui + gi * ur;
            if (fabs(sa[2 * k] - qr) > worst) worst = fabs(sa[2 * k] - qr);
            if (fabs(sa[2 * k + 1] - qi) > worst) worst = fabs(sa[2 * k + 1] - qi);
        }
    }
    for (j = 0; j < 2; ++j) {
        hyq_op a[2], b[4]; size_t na = 0, nb = 0; double sa[4], sb[4];
        if (j) { a[na++] = mkop(HYQ_X, 0, 0); b[nb++] = mkop(HYQ_X, 0, 0); }
        a[na++] = mkrot(HYQ_PRX, 0, 0, th, ph, 0);
        b[nb++] = mkrot(HYQ_RZ, 0, 0, -ph, 0, 0);
        b[nb++] = mkrot(HYQ_RX, 0, 0, th, 0, 0);
        b[nb++] = mkrot(HYQ_RZ, 0, 0, ph, 0, 0);
        exact_state(a, na, 1, sa);
        exact_state(b, nb, 1, sb);
        for (k = 0; k < 4; ++k) if (fabs(sa[k] - sb[k]) > worst) worst = fabs(sa[k] - sb[k]);
    }
    if (worst > 1e-14) BUG("U3/PRX convention mismatch %.3e", worst);
    HOLDS("U3 == RZ.RY.RZ (exact) == Qiskit U3 * e^{-i(phi+lam)/2}; PRX == RZ.RX.RZ (max |diff| %.1e)", worst);
}

/* PAULI_ROT(Y_0) == RY and PAULI_ROT(Z_0 Z_1) == RZZ on a generic state. */
static int p_pauli_rot_signs(void) {
    const double t = 0.913;
    hyq_op prep[3], a[4], b[4];
    double sa[8], sb[8], worst = 0.0;
    int k;
    prep[0] = mkrot(HYQ_RX, 0, 0, 0.3, 0, 0);
    prep[1] = mkrot(HYQ_RZ, 0, 0, 0.4, 0, 0);
    prep[2] = mkop(HYQ_H, 1, 0);
    memcpy(a, prep, sizeof(prep)); memcpy(b, prep, sizeof(prep));
    a[3] = mkrot(HYQ_PAULI_ROT, 0, 0, t, 0, 0); a[3].x = 1; a[3].z = 1;
    b[3] = mkrot(HYQ_RY, 0, 0, t, 0, 0);
    exact_state(a, 4, 2, sa); exact_state(b, 4, 2, sb);
    for (k = 0; k < 8; ++k) if (fabs(sa[k] - sb[k]) > worst) worst = fabs(sa[k] - sb[k]);
    a[3] = mkrot(HYQ_PAULI_ROT, 0, 0, t, 0, 0); a[3].x = 0; a[3].z = 3;
    b[3] = mkrot(HYQ_RZZ, 0, 1, t, 0, 0);
    exact_state(a, 4, 2, sa); exact_state(b, 4, 2, sb);
    for (k = 0; k < 8; ++k) if (fabs(sa[k] - sb[k]) > worst) worst = fabs(sa[k] - sb[k]);
    if (worst > 1e-14) BUG("PAULI_ROT sign/Y convention mismatch %.3e", worst);
    HOLDS("PAULI_ROT(Y0)==RY, PAULI_ROT(Z0Z1)==RZZ (max |diff| %.1e)", worst);
}

/* zne: item.fold * folds[f] is int32 signed overflow (UB) before any validation. */
static int p_zne_fold_overflow(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    int32_t folds[3] = {1, 3, 5};
    hyq_backend *z = hyq_zne_new(ref, folds, 3, HYQ_ZNE_RICHARDSON);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli x0 = {1, 0, 1.0};
    hyq_observable ob = {1, &x0};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    it.fold = 1431655765;                  /* odd; *3 overflows int32 */
    req.id = 1; req.nitems = 1; req.items = &it;
    s = z->run(z->self, &req, &rep);       /* UBSan aborts here if bug present */
    kill_backend(z); kill_backend(ref);
    if (s >= 0) BUG("fold overflow accepted with HYQ_OK");
    HOLDS("fold overflow rejected (status %d)", s);
}

static int zne_mock_value(int mode, const int32_t *folds, size_t n, int32_t kind, double *mean, double *var) {
    hyq_backend *mk = mock_new(mode);
    hyq_backend *z = hyq_zne_new(mk, folds, n, kind);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli x0 = {1, 0, 1.0};
    hyq_observable ob = {1, &x0};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    if (!z) { kill_backend(mk); return HYQ_E_ARG; }
    req.id = 1; req.nitems = 1; req.items = &it;
    s = z->run(z->self, &req, &rep);
    if (s >= 0) { *mean = rep->results[0].mean[0]; *var = rep->results[0].var[0]; }
    kill_backend(z); kill_backend(mk);
    return s;
}

/* zne EXPONENTIAL: exact exp data must extrapolate to 1 for ANY fold ordering. */
static int p_zne_exp_fold_order(void) {
    int32_t up[3] = {1, 3, 5}, down[3] = {5, 3, 1};
    double m_up = 0, m_dn = 0, v;
    zne_mock_value(MOCK_EXP, up, 3, HYQ_ZNE_EXPONENTIAL, &m_up, &v);
    zne_mock_value(MOCK_EXP, down, 3, HYQ_ZNE_EXPONENTIAL, &m_dn, &v);
    if (fabs(m_up - 1.0) > 1e-12) BUG("EXPONENTIAL ascending folds: %.15f != 1", m_up);
    if (fabs(m_dn - 1.0) > 1e-9)
        BUG("EXPONENTIAL with folds {5,3,1} silently fell back to linear fit: %.6f (ascending gives %.15f), HYQ_OK, no flag", m_dn, m_up);
    HOLDS("EXPONENTIAL order-invariant (%.15f, %.15f)", m_up, m_dn);
}

/* zne EXP_ASYMPTOTIC is documented 3-point; nfolds=4 must be refused, not silently linear. */
static int p_zne_asym_nfolds4(void) {
    int32_t f3[3] = {1, 3, 5}, f4[4] = {1, 3, 5, 7};
    double m3 = 0, m4 = 0, v; int s3, s4;
    s3 = zne_mock_value(MOCK_ASYM, f3, 3, HYQ_ZNE_EXP_ASYMPTOTIC, &m3, &v);
    s4 = zne_mock_value(MOCK_ASYM, f4, 4, HYQ_ZNE_EXP_ASYMPTOTIC, &m4, &v);
    if (s3 < 0 || fabs(m3 - 0.9) > 1e-10) BUG("EXP_ASYMPTOTIC 3-point wrong: %.15f (status %d)", m3, s3);
    if (s4 >= 0 && fabs(m4 - 0.9) > 1e-6)
        BUG("EXP_ASYMPTOTIC with 4 folds accepted, silently used linear fit: %.6f vs exact 0.9 (3-point gives %.12f)", m4, m3);
    HOLDS("EXP_ASYMPTOTIC guarded (3pt %.12f, 4pt status %d)", m3, s4);
}

/* zne Richardson variance: var = sum w_f^2 var_f with w = (15, -10, 3)/8. */
static int p_zne_variance(void) {
    int32_t f[3] = {1, 3, 5};
    double m = 0, v = 0, want = 1e-4 * (225.0 + 100.0 + 9.0) / 64.0;
    zne_mock_value(MOCK_EXP, f, 3, HYQ_ZNE_RICHARDSON, &m, &v);
    if (fabs(v - want) > 1e-18) BUG("Richardson variance %.6e != %.6e", v, want);
    HOLDS("Richardson variance propagation exact (%.6e)", v);
}

/* readout_fix: term on a qubit >= nqubits is truncated -> Z_2 read as identity. */
static int p_readout_out_of_range(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    double u[2] = {0.02, 0.02}, d[2] = {0.05, 0.05};
    hyq_backend *ro = hyq_readout_fix_new(ref, u, d, 2);
    hyq_op op = mkop(HYQ_X, 2, 0);
    hyq_circuit c = mkcirc(1, 3, &op, 1);
    hyq_pauli z2 = {0, 4, 1.0};
    hyq_observable ob = {1, &z2};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    req.id = 1; req.nitems = 1; req.items = &it;
    s = ro->run(ro->self, &req, &rep);
    if (s >= 0) {
        double v = rep->results[0].mean[0];
        kill_backend(ro); kill_backend(ref);
        if (fabs(v - (-1.0)) > 1e-12) BUG("readout_fix(nqubits=2): <Z_2> on |100> returned %.3f with HYQ_OK (true -1)", v);
        HOLDS("value correct");
    }
    kill_backend(ro); kill_backend(ref);
    HOLDS("out-of-range readout term rejected (status %d)", s);
}

/* readout_fix: inner item failed (status<0, mean NULL) -> NULL deref. */
static int p_readout_failed_subitem(void) {
    hyq_backend *mk = mock_new(MOCK_FAIL_NULL);
    double u[1] = {0.02}, d[1] = {0.05};
    hyq_backend *ro = hyq_readout_fix_new(mk, u, d, 1);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    req.id = 1; req.nitems = 1; req.items = &it;
    s = ro->run(ro->self, &req, &rep);     /* crashes here if bug present */
    if (s >= 0 && rep->results[0].status >= 0) { kill_backend(ro); kill_backend(mk); BUG("failed inner item reported HYQ_OK"); }
    kill_backend(ro); kill_backend(mk);
    HOLDS("failed inner item propagated (status %d)", s);
}

/* readout_fix: NaN calibration accepted -> NaN means with HYQ_OK. */
static int p_readout_nan_cal(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    double u[1], d[1] = {0.05};
    hyq_backend *ro;
    u[0] = NAN;
    ro = hyq_readout_fix_new(ref, u, d, 1);
    if (ro) {
        hyq_op op = mkop(HYQ_H, 0, 0);
        hyq_circuit c = mkcirc(1, 1, &op, 1);
        hyq_pauli z0 = {0, 1, 1.0};
        hyq_observable ob = {1, &z0};
        hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
        hyq_request req; const hyq_reply *rep = NULL; int s;
        req.id = 1; req.nitems = 1; req.items = &it;
        s = ro->run(ro->self, &req, &rep);
        if (s >= 0 && isnan(rep->results[0].mean[0])) {
            kill_backend(ro); kill_backend(ref);
            BUG("readout_fix_new accepted ro_u=NaN; run returned NaN mean with HYQ_OK");
        }
        kill_backend(ro);
    }
    kill_backend(ref);
    HOLDS("NaN calibration refused");
}

/* ref: shot-sampled non-diagonal term is binomial draw on exact <P> => SYNTHETIC_SHOTS. */
static int p_ref_synthetic_flag(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli x0 = {1, 0, 1.0};
    hyq_observable ob = {1, &x0};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 100, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; uint32_t fl;
    req.id = 1; req.nitems = 1; req.items = &it;
    ref->run(ref->self, &req, &rep);
    fl = rep->results[0].flags;
    kill_backend(ref);
    if (!(fl & HYQ_FLAG_SYNTHETIC_SHOTS))
        BUG("<X0> with shots=100 is a binomial draw on analytic <X0> but flags=0x%x lack HYQ_FLAG_SYNTHETIC_SHOTS", fl);
    HOLDS("synthetic flag set");
}

/* nitems = 0 through every wrapper + record/replay. */
static int p_empty_batch_all_wrappers(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    int32_t folds[2] = {1, 3};
    double u[1] = {0.01}, d[1] = {0.02};
    hyq_backend *z = hyq_zne_new(ref, folds, 2, HYQ_ZNE_LINEAR);
    hyq_backend *ro = hyq_readout_fix_new(z, u, d, 1);
    hyq_backend *rec = hyq_record_new(ro, g_log), *rp;
    hyq_request req; const hyq_reply *rep = NULL; int s1, s2;
    req.id = 3; req.nitems = 0; req.items = NULL;
    s1 = rec->run(rec->self, &req, &rep);
    kill_backend(rec);
    rp = hyq_replay_new(g_log, NULL);
    s2 = rp->run(rp->self, &req, &rep);
    if (s1 < 0 || s2 < 0 || rep->nitems != 0) {
        kill_backend(rp); kill_backend(ro); kill_backend(z); kill_backend(ref);
        BUG("empty batch failed: record %d replay %d", s1, s2);
    }
    kill_backend(rp); kill_backend(ro); kill_backend(z); kill_backend(ref);
    HOLDS("0-item batch OK through record(readout_fix(zne(ref))) and replay");
}

/* Repeated runs with growing/shrinking batches: stale interior pointers after realloc. */
static int p_multi_run_realloc_stress(void) {
    hyq_backend *ref = hyq_ref_statevector_new(3);
    int32_t folds[3] = {1, 3, 5};
    double u[4] = {0.01, 0.03, 0.0, 0.02}, d[4] = {0.02, 0.01, 0.0, 0.05};
    hyq_backend *z = hyq_zne_new(ref, folds, 3, HYQ_ZNE_RICHARDSON);
    hyq_backend *ro = hyq_readout_fix_new(z, u, d, 4);
    hyq_op ops[4];
    hyq_circuit c;
    hyq_pauli terms[3] = {{0, 3, 0.7}, {5, 0, -0.4}, {0, 15, 0.25}};
    hyq_observable obs[3] = {{3, terms}, {1, terms + 1}, {1, terms + 2}};
    hyq_item items[40];
    int r;
    ops[0] = mkop(HYQ_H, 0, 0); ops[1] = mkop(HYQ_CX, 0, 1);
    ops[2] = mkrot(HYQ_RY, 2, 0, 0.3, 0, 0); ops[3] = mkop(HYQ_ECR, 2, 3);
    c = mkcirc(1, 4, ops, 4);
    for (r = 0; r < 300; ++r) {
        size_t n = (r % 3 == 0) ? 40 : (size_t)(1 + r % 7), i;
        hyq_request req; const hyq_reply *rep = NULL; int s;
        for (i = 0; i < n; ++i) items[i] = mkitem(&c, HYQ_AVERAGES, (r & 1) ? 64 : 0, 1 + (i % 3), obs);
        req.id = (uint64_t)r; req.nitems = n; req.items = items;
        s = ro->run(ro->self, &req, &rep);
        if (s < 0) { BUG("stress run %d failed %d", r, s); }
        for (i = 0; i < n; ++i) {
            size_t o;
            for (o = 0; o < items[i].nobs; ++o)
                if (!isfinite(rep->results[i].mean[o]) || !isfinite(rep->results[i].var[o])) BUG("non-finite result at run %d", r);
        }
    }
    kill_backend(ro); kill_backend(z); kill_backend(ref);
    HOLDS("300 alternating-size runs through readout_fix(zne(ref)) clean");
}

/* 16-qubit capacity boundary + 17-qubit refusal. */
static int p_capacity_16q(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    hyq_op ops[16];
    hyq_circuit c16, c17;
    hyq_item it;
    hyq_request req; const hyq_reply *rep = NULL; int s16, s17, q;
    uint64_t sum = 0; size_t k;
    for (q = 0; q < 16; ++q) ops[q] = mkop(HYQ_H, q, 0);
    c16 = mkcirc(1, 16, ops, 16);
    c17 = mkcirc(2, 17, ops, 16);
    it = mkitem(&c16, HYQ_COUNTS, 5000, 0, NULL);
    req.id = 1; req.nitems = 1; req.items = &it;
    s16 = ref->run(ref->self, &req, &rep);
    if (s16 >= 0) for (k = 0; k < rep->results[0].nkeys; ++k) sum += rep->results[0].counts[k];
    it.circuit = &c17;
    s17 = ref->run(ref->self, &req, &rep);
    kill_backend(ref);
    if (s16 < 0 || sum != 5000 || s17 != HYQ_E_UNSUPPORTED) BUG("16q %d (sum %llu) / 17q %d", s16, (unsigned long long)sum, s17);
    HOLDS("16q COUNTS sum==shots; 17q -> HYQ_E_UNSUPPORTED");
}

/* ============================================ WAVE 2: re-strike probes */

/* Mock with tunable data for ZNE: y(fold) per mode + additive perturbation g_pert[fold]. */
enum { M2_POLY = 0, M2_ASYM, M2_CROSS, M2_SLOW };
static double g_pert[16];
static int    g_m2_mode;
static int m2_run(void *self, const hyq_request *req, const hyq_reply **out) {
    mock_t *m = (mock_t *)self;
    size_t i, o, used = 0;
    uint64_t shots = 0;
    m->calls++;
    if (req->nitems > 64) return HYQ_E_ARG;
    for (i = 0; i < req->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        hyq_result *r = &m->res[i];
        double x = (double)it->fold, y;
        memset(r, 0, sizeof(*r));
        shots += it->shots;
        if (g_m2_mode == M2_POLY) y = 1.0 + 0.1 * x + 0.01 * x * x;
        else if (g_m2_mode == M2_ASYM) y = 0.2 + 0.7 * exp(-0.3 * x);
        else if (g_m2_mode == M2_CROSS) y = 0.3 - 0.1 * x;
        else y = 0.2 + 0.7 * exp(-1e-5 * x);
        if (it->fold >= 0 && it->fold < 16) y += g_pert[it->fold];
        r->mean = m->buf + used;
        r->var = m->buf + used + it->nobs;
        for (o = 0; o < it->nobs; ++o) { m->buf[used + o] = y; m->buf[used + it->nobs + o] = 1e-4; }
        used += 2 * it->nobs;
    }
    m->rep.request_id = req->id; m->rep.nitems = req->nitems; m->rep.results = m->res;
    m->rep.cost.circuits = req->nitems; m->rep.cost.shots = shots;
    m->rep.cost.two_qubit_gates = 0; m->rep.cost.seconds = 0.0;
    *out = &m->rep;
    return HYQ_OK;
}
static int zne_m2(int mode, const int32_t *folds, size_t n, int32_t kind, double *mean, double *var, uint32_t *flags) {
    hyq_backend *mk = mock_new(MOCK_CONST), *z;
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli x0 = {1, 0, 1.0};
    hyq_observable ob = {1, &x0};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; int s;
    mk->run = m2_run;
    g_m2_mode = mode;
    z = hyq_zne_new(mk, folds, n, kind);
    if (!z) { kill_backend(mk); return HYQ_E_ARG; }
    req.id = 1; req.nitems = 1; req.items = &it;
    s = z->run(z->self, &req, &rep);
    if (s >= 0) { *mean = rep->results[0].mean[0]; *var = rep->results[0].var[0]; *flags = rep->results[0].flags; }
    kill_backend(z); kill_backend(mk);
    return s;
}

static int quote_of(hyq_backend *b, const hyq_request *req, hyq_cost *q) {
    size_t i;
    memset(q, 0, sizeof(*q));
    if (b->quote) return b->quote(b->self, req, q);
    q->circuits = req->nitems;
    for (i = 0; i < req->nitems; ++i) q->shots += req->items[i].shots;
    return HYQ_OK;
}

/* quote() must equal the billed cost (circuits, shots) through every wrapper chain, or H1 is hollow. */
static int p_quote_equals_cost(void) {
    hyq_op ops[4], tops[2];
    hyq_circuit c, tail;
    hyq_pauli zz = {0, 3, 0.5}, xz[2] = {{1, 2, 0.3}, {4, 0, -0.2}}, y2 = {4, 4, 0.7}, z0 = {0, 1, 1.0};
    hyq_observable obs[3];
    hyq_item items[5];
    hyq_request req;
    int32_t folds[3] = {1, 3, 5};
    double u[3] = {0.02, 0.03, 0.01}, d[3] = {0.05, 0.01, 0.04};
    int chain, bad = 0;
    char msg[512] = "";
    ops[0] = mkop(HYQ_H, 0, 0); ops[1] = mkop(HYQ_CX, 0, 1);
    ops[2] = mkrot(HYQ_RY, 2, 0, 0.4, 0, 0); ops[3] = mkop(HYQ_ECR, 1, 2);
    tops[0] = mkop(HYQ_H, 1, 0); tops[1] = mkop(HYQ_SDG, 2, 0);
    c = mkcirc(1, 3, ops, 4);
    tail = mkcirc(2, 3, tops, 2);
    obs[0].nterms = 1; obs[0].terms = &zz;
    obs[1].nterms = 2; obs[1].terms = xz;
    obs[2].nterms = 1; obs[2].terms = &y2;
    items[0] = mkitem(&c, HYQ_AVERAGES, 500, 3, obs);
    items[1] = mkitem(&c, HYQ_AVERAGES, 0, 2, obs);
    items[2] = mkitem(&c, HYQ_AVERAGES, 300, 1, obs + 1); items[2].tail = &tail;
    items[3] = mkitem(&c, HYQ_AVERAGES, 200, 1, obs);    items[3].tail = &tail;
    items[4] = mkitem(&c, HYQ_AVERAGES, 64, 1, obs + 2);
    (void)z0;
    req.id = 77; req.nitems = 5; req.items = items;
    for (chain = 0; chain < 7; ++chain) {
        hyq_backend *ref = hyq_ref_statevector_new(9), *a = NULL, *b2 = NULL, *top = NULL, *rp = NULL;
        const hyq_reply *rep = NULL; hyq_cost q; int sq, sr;
        const char *name[7] = {"ref", "zne(ref)", "ro(ref)", "ro(zne(ref))", "zne(ro(ref))", "rec(ro(zne(ref)))", "replay"};
        switch (chain) {
            case 0: top = ref; break;
            case 1: top = a = hyq_zne_new(ref, folds, 3, HYQ_ZNE_RICHARDSON); break;
            case 2: top = a = hyq_readout_fix_new(ref, u, d, 3); break;
            case 3: a = hyq_zne_new(ref, folds, 3, HYQ_ZNE_RICHARDSON); top = b2 = hyq_readout_fix_new(a, u, d, 3); break;
            case 4: a = hyq_readout_fix_new(ref, u, d, 3); top = b2 = hyq_zne_new(a, folds, 3, HYQ_ZNE_EXPONENTIAL); break;
            case 5: case 6:
                a = hyq_zne_new(ref, folds, 3, HYQ_ZNE_RICHARDSON); b2 = hyq_readout_fix_new(a, u, d, 3);
                top = hyq_record_new(b2, g_log); break;
        }
        if (chain == 6) {               /* record once, then quote+run on replay without fallback */
            top->run(top->self, &req, &rep);
            kill_backend(top);
            top = rp = hyq_replay_new(g_log, NULL);
        }
        sq = quote_of(top, &req, &q);
        sr = top->run(top->self, &req, &rep);
        if (sq < 0 || sr < 0) {
            bad = 1; snprintf(msg + strlen(msg), sizeof(msg) - strlen(msg), "[%s quote %d run %d] ", name[chain], sq, sr);
        } else if (q.circuits != rep->cost.circuits || q.shots != rep->cost.shots) {
            bad = 1;
            snprintf(msg + strlen(msg), sizeof(msg) - strlen(msg), "[%s quote %llu/%llu vs billed %llu/%llu] ", name[chain],
                     (unsigned long long)q.circuits, (unsigned long long)q.shots,
                     (unsigned long long)rep->cost.circuits, (unsigned long long)rep->cost.shots);
        }
        if (chain == 5) kill_backend(top);
        if (rp) kill_backend(rp);
        if (b2) kill_backend(b2);
        if (a) kill_backend(a);
        kill_backend(ref);
    }
    if (bad) BUG("quote != billed cost (circuits/shots): %s", msg);
    HOLDS("quote == billed circuits & shots across 7 chains (ref, zne, ro, ro.zne, zne.ro, record, replay)");
}

/* hyq_run must stop exactly at the budget edge through replay whose log is shorter than the run (fallback). */
static int p_replay_quote_boundary(void) {
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli x0 = {1, 0, 1.0};
    hyq_observable ob = {1, &x0};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 100, 1, &ob);
    int32_t folds[3] = {1, 3, 5};
    hyq_budget bud;
    hyq_cost tot; malg_t a; int s1, s2, s3;
    uint64_t fb_calls;
    /* record 2 steps of zne(ref): 300 shots per step */
    {
        hyq_backend *ref = hyq_ref_statevector_new(5), *z = hyq_zne_new(ref, folds, 3, HYQ_ZNE_RICHARDSON);
        hyq_backend *rec = hyq_record_new(z, g_log);
        malg_init(&a, &it, 1, 2);
        s1 = hyq_run(&a.base, rec, NULL, &tot);
        kill_backend(rec); kill_backend(z); kill_backend(ref);
    }
    /* replay 4 steps (2 logged + 2 fallback) with max_shots = 1199 (< 4*300): must stop BEFORE step 4 */
    {
        hyq_backend *mk = mock_new(MOCK_CONST), *z = hyq_zne_new(mk, folds, 3, HYQ_ZNE_RICHARDSON);
        hyq_backend *rp = hyq_replay_new(g_log, z);
        bud.max_circuits = 0; bud.max_shots = 1199; bud.max_seconds = 0.0;
        malg_init(&a, &it, 1, 4);
        s2 = hyq_run(&a.base, rp, &bud, &tot);
        fb_calls = (uint64_t)((mock_t *)mk->self)->calls;
        kill_backend(rp);
        /* exact edge 1200 must complete all 4 */
        rp = hyq_replay_new(g_log, z);
        bud.max_shots = 1200;
        malg_init(&a, &it, 1, 4);
        s3 = hyq_run(&a.base, rp, &bud, &tot);
        kill_backend(rp); kill_backend(z); kill_backend(mk);
    }
    if (s1 != HYQ_OK) BUG("recording failed %d", s1);
    if (s2 != HYQ_E_BUDGET || fb_calls != 1) BUG("max_shots=1199: status %d, fallback calls %llu (want E_BUDGET after 1 fallback step)", s2, (unsigned long long)fb_calls);
    if (s3 != HYQ_OK || tot.shots != 1200) BUG("max_shots=1200 exact edge: status %d shots %llu", s3, (unsigned long long)tot.shots);
    HOLDS("replay->fallback boundary exact: 1199 stops before step 4 (1 fallback call), 1200 completes");
}

/* Lying quote: backend quotes 0 circuits, bills 6. hyq_run should detect contract breach. */
static int lie_quote(void *self, const hyq_request *req, hyq_cost *out) {
    (void)self; (void)req; memset(out, 0, sizeof(*out)); return HYQ_OK;
}
static int p_run_lying_quote(void) {
    hyq_backend *mk = mock_new(MOCK_CONST);
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 0, NULL);
    hyq_budget bud = {1, 0, 0.0};
    hyq_cost tot; malg_t a; int s;
    hyq_item items[6];
    int k;
    for (k = 0; k < 6; ++k) items[k] = it;
    mk->quote = lie_quote;
    malg_init(&a, items, 6, 1);
    s = hyq_run(&a.base, mk, &bud, &tot);
    kill_backend(mk);
    if (s == HYQ_OK && tot.circuits > bud.max_circuits)
        BUG("backend quoted 0 but billed %llu > max_circuits=1; hyq_run returned HYQ_OK (quote breach undetected)", (unsigned long long)tot.circuits);
    HOLDS("quote breach detected (status %d)", s);
}

/* Unsorted folds: Richardson on exact quadratic must still give y(0)=1. */
static int p_zne_unsorted_richardson(void) {
    int32_t f[3] = {5, 1, 3};
    double m = 0, v = 0; uint32_t fl = 0; int s;
    memset(g_pert, 0, sizeof(g_pert));
    s = zne_m2(M2_POLY, f, 3, HYQ_ZNE_RICHARDSON, &m, &v, &fl);
    if (s < 0 || fabs(m - 1.0) > 1e-12) BUG("Richardson folds {5,1,3} on quadratic: %.15f (status %d)", m, s);
    HOLDS("unsorted folds Richardson exact (%.15f)", m);
}

/* Exponential on sign-crossing data must fall back AND say so. */
static int p_zne_fallback_flag(void) {
    int32_t f[3] = {1, 3, 5};
    double m = 0, v = 0; uint32_t fl = 0; int s;
    memset(g_pert, 0, sizeof(g_pert));
    s = zne_m2(M2_CROSS, f, 3, HYQ_ZNE_EXPONENTIAL, &m, &v, &fl);
    if (s < 0) BUG("status %d", s);
    if (!(fl & HYQ_FLAG_ZNE_FALLBACK)) BUG("EXPONENTIAL on sign-crossing data returned %.6f without HYQ_FLAG_ZNE_FALLBACK (flags 0x%x)", m, fl);
    if (fabs(m - 0.3) > 1e-12) BUG("linear fallback on exactly linear data gave %.15f != 0.3", m);
    HOLDS("fallback flagged, linear value exact (%.15f)", m);
}

/* Prony analytic variance vs central finite-difference Jacobian. */
static int p_prony_variance_numeric(void) {
    int32_t f[3] = {1, 3, 5};
    double m0 = 0, v0 = 0, vn = 0, h = 1e-6, mp, mm, vv; uint32_t fl;
    int k;
    memset(g_pert, 0, sizeof(g_pert));
    if (zne_m2(M2_ASYM, f, 3, HYQ_ZNE_EXP_ASYMPTOTIC, &m0, &v0, &fl) < 0) BUG("base run failed");
    for (k = 0; k < 3; ++k) {
        g_pert[f[k]] = h;  zne_m2(M2_ASYM, f, 3, HYQ_ZNE_EXP_ASYMPTOTIC, &mp, &vv, &fl);
        g_pert[f[k]] = -h; zne_m2(M2_ASYM, f, 3, HYQ_ZNE_EXP_ASYMPTOTIC, &mm, &vv, &fl);
        g_pert[f[k]] = 0.0;
        vn += ((mp - mm) / (2 * h)) * ((mp - mm) / (2 * h)) * 1e-4;
    }
    if (fabs(m0 - 0.9) > 1e-10) BUG("Prony mean %.15f != 0.9", m0);
    if (fabs(v0 - vn) > 1e-5 * vn) BUG("Prony analytic var %.10e vs numeric %.10e (rel %.2e)", v0, vn, fabs(v0 - vn) / vn);
    HOLDS("Prony var analytic %.8e == numeric %.8e (rel %.1e)", v0, vn, fabs(v0 - vn) / vn);
}

/* Near-degenerate Prony (r ~ 1): either accurate or flagged fallback, never silent garbage. */
static int p_prony_near_one(void) {
    int32_t f[3] = {1, 3, 5};
    double m = 0, v = 0; uint32_t fl = 0; int s;
    memset(g_pert, 0, sizeof(g_pert));
    s = zne_m2(M2_SLOW, f, 3, HYQ_ZNE_EXP_ASYMPTOTIC, &m, &v, &fl);
    if (s < 0) HOLDS("near-degenerate refused (status %d)", s);
    if (!isfinite(m) || !isfinite(v)) BUG("non-finite Prony result m=%g v=%g", m, v);
    if (!(fl & HYQ_FLAG_ZNE_FALLBACK) && fabs(m - 0.9) > 1e-6) BUG("r~1: silent result %.9f (exact 0.9), no fallback flag", m);
    HOLDS("r~1 handled: %.12f flags 0x%x var %.3e", m, fl, v);
}

/* record a FAILED item, replay it: status stays < 0, payload NULL, no crash. */
static int p_replay_failed_item(void) {
    hyq_backend *mk = mock_new(MOCK_FAIL_NULL);
    hyq_backend *rec = hyq_record_new(mk, g_log), *rp;
    hyq_op op = mkop(HYQ_H, 0, 0);
    hyq_circuit c = mkcirc(1, 1, &op, 1);
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = mkitem(&c, HYQ_AVERAGES, 0, 1, &ob);
    hyq_request req; const hyq_reply *rep = NULL; int s; int32_t st;
    req.id = 21; req.nitems = 1; req.items = &it;
    rec->run(rec->self, &req, &rep);
    kill_backend(rec); kill_backend(mk);
    rp = hyq_replay_new(g_log, NULL);
    s = rp->run(rp->self, &req, &rep);
    st = (s >= 0) ? rep->results[0].status : 0;
    kill_backend(rp);
    if (s >= 0 && st >= 0) BUG("recorded failure replayed as success (item status %d)", (int)st);
    HOLDS("failed item round-trips as failure (call %d, item %d)", s, (int)st);
}

/* COUNTS: keys strictly ascending, sum==shots, keyed determinism across req ids; shot cap. */
static int p_ref_counts_keyed(void) {
    hyq_backend *ref = hyq_ref_statevector_new(42);
    hyq_op ops[3];
    hyq_circuit c;
    hyq_item it;
    hyq_request req; const hyq_reply *rep = NULL;
    uint64_t k1[16], c1[16], sum = 0; size_t n1, k; int same = 1, s;
    ops[0] = mkop(HYQ_H, 0, 0); ops[1] = mkrot(HYQ_RY, 1, 0, 1.1, 0, 0); ops[2] = mkop(HYQ_CX, 1, 2);
    c = mkcirc(1, 3, ops, 3);
    it = mkitem(&c, HYQ_COUNTS, 4096, 0, NULL);
    req.id = 1; req.nitems = 1; req.items = &it;
    ref->run(ref->self, &req, &rep);
    n1 = rep->results[0].nkeys;
    for (k = 0; k < n1; ++k) {
        k1[k] = rep->results[0].keys[k]; c1[k] = rep->results[0].counts[k]; sum += c1[k];
        if (k && k1[k] <= k1[k - 1]) { kill_backend(ref); BUG("keys not strictly ascending"); }
        if (c1[k] == 0) { kill_backend(ref); BUG("zero-count key emitted"); }
    }
    if (sum != 4096) { kill_backend(ref); BUG("sum %llu != 4096", (unsigned long long)sum); }
    ref->run(ref->self, &req, &rep);           /* same id: identical */
    for (k = 0; k < n1; ++k) if (rep->results[0].keys[k] != k1[k] || rep->results[0].counts[k] != c1[k]) same = 0;
    if (!same || rep->results[0].nkeys != n1) { kill_backend(ref); BUG("same request id not reproducible"); }
    req.id = 2; ref->run(ref->self, &req, &rep); /* new id: must differ */
    same = (rep->results[0].nkeys == n1);
    for (k = 0; same && k < n1; ++k) if (rep->results[0].counts[k] != c1[k]) same = 0;
    if (same) { kill_backend(ref); BUG("request id 1 and 2 produced identical histograms (trap 8)"); }
    it.shots = (1ULL << 30) + 1;
    s = ref->run(ref->self, &req, &rep);
    kill_backend(ref);
    if (s >= 0) BUG("shots 2^30+1 accepted despite HYQ_REF_MAX_SHOTS");
    HOLDS("COUNTS ascending, sum==shots, keyed by req id; 2^30+1 shots refused (%d)", s);
}

/* =================================================================== main */
typedef struct { const char *name; int (*fn)(void); } probe_t;
static const probe_t k_probes[] = {
    {"run_shots_overflow", p_run_shots_overflow},
    {"run_zne_budget_overshoot", p_run_zne_budget_overshoot},
    {"run_nan_seconds", p_run_nan_seconds},
    {"record_failed_item", p_record_failed_item},
    {"replay_hostile_nobs", p_replay_hostile_nobs},
    {"replay_shape_mismatch", p_replay_shape_mismatch},
    {"record_replay_special_floats", p_record_replay_special_floats},
    {"ref_obs_out_of_range", p_ref_obs_out_of_range},
    {"ref_paulirot_out_of_range", p_ref_paulirot_out_of_range},
    {"ref_counts_shots_overflow", p_ref_counts_shots_overflow},
    {"ecr_vs_qiskit", p_ecr_vs_qiskit},
    {"u3_prx_conventions", p_u3_prx_conventions},
    {"pauli_rot_signs", p_pauli_rot_signs},
    {"zne_fold_overflow", p_zne_fold_overflow},
    {"zne_exp_fold_order", p_zne_exp_fold_order},
    {"zne_asym_nfolds4", p_zne_asym_nfolds4},
    {"zne_variance", p_zne_variance},
    {"readout_out_of_range", p_readout_out_of_range},
    {"readout_failed_subitem", p_readout_failed_subitem},
    {"readout_nan_cal", p_readout_nan_cal},
    {"ref_synthetic_flag", p_ref_synthetic_flag},
    {"empty_batch_all_wrappers", p_empty_batch_all_wrappers},
    {"multi_run_realloc_stress", p_multi_run_realloc_stress},
    {"capacity_16q", p_capacity_16q},
    /* wave 2 (re-strike) */
    {"quote_equals_cost", p_quote_equals_cost},
    {"replay_quote_boundary", p_replay_quote_boundary},
    {"run_lying_quote", p_run_lying_quote},
    {"zne_unsorted_richardson", p_zne_unsorted_richardson},
    {"zne_fallback_flag", p_zne_fallback_flag},
    {"prony_variance_numeric", p_prony_variance_numeric},
    {"prony_near_one", p_prony_near_one},
    {"replay_failed_item", p_replay_failed_item},
    {"ref_counts_keyed", p_ref_counts_keyed}
};

int main(int argc, char **argv) {
    size_t i, n = sizeof(k_probes) / sizeof(k_probes[0]);
    if (argc < 2) {
        for (i = 0; i < n; ++i) printf("%s\n", k_probes[i].name);
        return 0;
    }
    for (i = 0; i < n; ++i) {
        if (strcmp(argv[1], k_probes[i].name) == 0) return k_probes[i].fn();
    }
    fprintf(stderr, "unknown probe %s\n", argv[1]);
    return 2;
}
