/* alg/tests/test_cut.c - r027a kill gates for include/hyq/cut.h on the reference statevector oracle (<= 16 qubits):
   G1 (multi-cut / multi-block CPM parity, dedup, mux routing / quote / partial spend, covariance-aware shot variance),
   G2 / G2' (0-Toffoli cut-local Hadamard counts, budget cap, CTRL_BOTH matrix elements), G3.1-G3.3 (forging parity,
   185-term blocked benchmark at theta*, shot hygiene), G4.1-G4.2 (Murris CX counterexamples, PSD detector), G5
   (8Q K = 4 plateau benchmark: vanilla / Sub / Sign / Homotopy), G8 (scale invariance, traps, hostile replies).
   The TEST forms dense statevectors from EXACT_STATE replies to judge the library; the library never does. */
#include "hyq/cut.h"
#include "../src/cut_internal.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { if (cond) { ++g_pass; } else { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NOTE(...) do { printf("  note: "); printf(__VA_ARGS__); printf("\n"); } while (0)
#define PI 3.14159265358979323846

/* ================================================================== rng */
static uint64_t g_rng = 0x1234567ULL;
static uint64_t rnext(void) {
    uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static double runif(void) { return (double)(rnext() >> 11) * (1.0 / 9007199254740992.0); }
static int rint_(int n) { return (int)(rnext() % (uint64_t)n); }
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

/* ================================================================== circuit building */
typedef struct { hyq_op o[1024]; size_t n; int32_t np; } cb_t;
static hyq_op *cb_push(cb_t *c, int32_t g, int32_t q0, int32_t q1) {
    hyq_op *o = &c->o[c->n++];
    int r;
    memset(o, 0, sizeof(*o));
    o->gate = g; o->q[0] = q0; o->q[1] = q1;
    for (r = 0; r < 3; ++r) o->a[r].param = -1;
    return o;
}
static void cb_rot(cb_t *c, int32_t g, int32_t q0, int32_t q1) { hyq_op *o = cb_push(c, g, q0, q1); o->a[0].param = c->np++; o->a[0].scale = 1.0; }
static void cb_prot(cb_t *c, uint64_t x, uint64_t z, int param) {
    hyq_op *o = cb_push(c, HYQ_PAULI_ROT, 0, -1);
    int q = 0;
    while (!(((x | z) >> q) & 1ULL)) ++q;
    o->q[0] = q; o->x = x; o->z = z;
    if (param) { o->a[0].param = c->np++; o->a[0].scale = 1.0; } else o->a[0].shift = 0.7;
}
static hyq_circuit cb_circ(const cb_t *c, int32_t n) { hyq_circuit h; h.id = 77; h.nqubits = n; h.nparams = c->np; h.nops = c->n; h.ops = c->o; return h; }

static void rand_1q(cb_t *c, int32_t q) {
    static const int32_t fixed[] = {HYQ_H, HYQ_S, HYQ_SX, HYQ_X, HYQ_SDG};
    const int t = rint_(5);
    if (t < 3) cb_rot(c, t == 0 ? HYQ_RX : (t == 1 ? HYQ_RY : HYQ_RZ), q, -1);
    else if (t == 3) { hyq_op *o = cb_push(c, HYQ_U3, q, -1); int r; for (r = 0; r < 3; ++r) { o->a[r].param = c->np++; o->a[r].scale = 1.0; } }
    else cb_push(c, fixed[rint_(5)], q, -1);
}
static void rand_2q_in(cb_t *c, int32_t a, int32_t b) {
    static const int32_t g2[] = {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP, HYQ_RZZ};
    const int32_t g = g2[rint_(5)];
    if (rint_(2)) { int32_t t = a; a = b; b = t; }
    if (g == HYQ_RZZ) cb_rot(c, g, a, b); else cb_push(c, g, a, b);
}
static int32_t pick_in(const int32_t *qb, int32_t n, int32_t blk) {
    int32_t q, cnt = 0, w;
    for (q = 0; q < n; ++q) if (qb[q] == blk) ++cnt;
    w = rint_(cnt);
    for (q = 0; q < n; ++q) if (qb[q] == blk && w-- == 0) return q;
    return -1;
}
/* random circuit with exactly ncut cross-block ops of gate type cg (PAULI_ROT spans min(K, 3) blocks) */
static void rand_cut_circuit(cb_t *c, int32_t n, const int32_t *qb, int32_t K, int32_t cg, int ncut) {
    int32_t q, k, layer, cut = 0;
    c->n = 0; c->np = 0;
    for (layer = 0; layer < ncut + 1; ++layer) {
        for (q = 0; q < n; ++q) rand_1q(c, q);
        for (k = 0; k < K; ++k) {
            const int32_t a = pick_in(qb, n, k), b = pick_in(qb, n, k);
            if (a != b) rand_2q_in(c, a, b);
        }
        if (cut < ncut) {
            const int32_t b0 = rint_(K);
            int32_t b1 = rint_(K - 1);
            if (b1 >= b0) ++b1;
            if (cg == HYQ_PAULI_ROT) {
                uint64_t x = 0, z = 0;
                int32_t nb = K >= 3 ? 3 : 2, used = 0, t;
                for (t = 0; t < K && used < nb; ++t) {
                    const int32_t blk = (b0 + t) % K, qq = pick_in(qb, n, blk), pp = 1 + rint_(3);
                    if (pp & 1) x |= 1ULL << qq;
                    if (pp & 2) z |= 1ULL << qq;
                    ++used;
                }
                cb_prot(c, x, z, 1);
            } else {
                const int32_t a = pick_in(qb, n, b0), b = pick_in(qb, n, b1);
                if (cg == HYQ_RZZ) cb_rot(c, cg, a, b); else cb_push(c, cg, a, b);
            }
            ++cut;
        }
    }
    for (q = 0; q < n; ++q) rand_1q(c, q);
}

static void rand_obs(hyq_pauli *t, size_t M, int32_t n) {
    size_t m;
    int32_t q;
    for (m = 0; m < M; ++m) {
        t[m].x = t[m].z = 0;
        for (q = 0; q < n; ++q) {
            const int p = m == 0 ? 1 + rint_(3) : rint_(4);
            if (p & 1) t[m].x |= 1ULL << q;
            if (p & 2) t[m].z |= 1ULL << q;
        }
        t[m].coeff = 2.0 * runif() - 1.0;
    }
}

/* ================================================================== wrapper backends */
typedef struct {
    hyq_backend base;
    hyq_backend *inner;
    size_t runs, items;
    int32_t max_width;
    int saw_zero_shot, bad_tail;
    size_t two_q_total;
    int fail_mode;           /* 1: fail every run */
    uint64_t seen[4096];
    size_t nseen;
    char err[128];
} rec_t;
static int is_2q(const hyq_op *o) {
    if (o->gate == HYQ_PAULI_ROT) return popc(o->x | o->z) >= 2;
    return o->gate == HYQ_CX || o->gate == HYQ_CZ || o->gate == HYQ_ECR || o->gate == HYQ_SWAP || o->gate == HYQ_RZZ;
}
static size_t count_2q(const hyq_circuit *c) { size_t i, n = 0; for (i = 0; i < c->nops; ++i) n += (size_t)is_2q(&c->ops[i]); return n; }
static int rec_run(void *self, const hyq_request *req, const hyq_reply **out) {
    rec_t *r = (rec_t *)self;
    size_t i;
    if (r->fail_mode) { snprintf(r->err, sizeof(r->err), "injected failure"); return HYQ_E_BACKEND; }
    r->runs++;
    for (i = 0; i < req->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        r->items++;
        if (it->circuit->nqubits > r->max_width) r->max_width = it->circuit->nqubits;
        if ((it->kind == HYQ_AVERAGES || it->kind == HYQ_COUNTS) && it->shots == 0) r->saw_zero_shot = 1;
        if (it->tail && it->tail->nqubits != it->circuit->nqubits) r->bad_tail = 1;
        if (r->nseen < 4096 && (r->nseen == 0 || r->seen[r->nseen - 1] != it->circuit->id)) { r->seen[r->nseen++] = it->circuit->id; r->two_q_total += count_2q(it->circuit); }
    }
    return r->inner->run(r->inner->self, req, out);
}
static const char *rec_error(void *self) { rec_t *r = (rec_t *)self; return r->fail_mode ? r->err : r->inner->error(r->inner->self); }
static void rec_destroy(void *self) { (void)self; }
static int rec_quote(void *self, const hyq_request *req, hyq_cost *out) {
    rec_t *r = (rec_t *)self;
    size_t i;
    memset(out, 0, sizeof(*out));
    out->circuits = req->nitems;
    for (i = 0; i < req->nitems; ++i) out->shots += req->items[i].shots ? req->items[i].shots : 1;
    (void)r;
    return HYQ_OK;
}
static void rec_init(rec_t *r, hyq_backend *inner) {
    memset(r, 0, sizeof(*r));
    r->inner = inner;
    r->base.abi = HYQ_ABI; r->base.self = r; r->base.run = rec_run; r->base.error = rec_error; r->base.destroy = rec_destroy;
    r->base.quote = rec_quote;
}
static void rec_reset(rec_t *r) { hyq_backend *in = r->inner; rec_init(r, in); }

/* ================================================================== dense helpers */
static int exact_state(hyq_backend *b, const hyq_circuit *c, const double *th, double *psi) {
    hyq_item it;
    hyq_request req;
    const hyq_reply *rep;
    static uint64_t id = 900000;
    int rc;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.theta = th; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    req.id = ++id; req.nitems = 1; req.items = &it;
    if ((rc = b->run(b->self, &req, &rep)) < 0 || rep->results[0].status < 0) return rc < 0 ? rc : rep->results[0].status;
    memcpy(psi, rep->results[0].state, 2 * ((size_t)1 << c->nqubits) * sizeof(double));
    return HYQ_OK;
}
/* <a|O|b> (n qubits) */
static void dense_me(int32_t n, const double *a, const double *b, const hyq_pauli *t, size_t M, double *re, double *im) {
    const size_t d = (size_t)1 << n;
    size_t m, i;
    *re = *im = 0.0;
    for (m = 0; m < M; ++m) {
        const uint64_t x = t[m].x, z = t[m].z;
        const int ph = popc(x & z) & 3;
        double sr = 0.0, si = 0.0;
        for (i = 0; i < d; ++i) { /* (P b)[i] = i^ph (-1)^{popc((i^x)&z)} b[i^x] */
            const size_t j = i ^ (size_t)x;
            double br = b[2 * j], bi = b[2 * j + 1], pr, pi;
            if (popc((uint64_t)j & z) & 1) { br = -br; bi = -bi; }
            if (ph == 0) { pr = br; pi = bi; } else if (ph == 1) { pr = -bi; pi = br; } else if (ph == 2) { pr = -br; pi = -bi; } else { pr = bi; pi = -br; }
            sr += a[2 * i] * pr + a[2 * i + 1] * pi; si += a[2 * i] * pi - a[2 * i + 1] * pr;
        }
        *re += t[m].coeff * sr; *im += t[m].coeff * si;
    }
}
static double exact_expect(hyq_backend *b, const hyq_circuit *c, const double *th, const hyq_pauli *t, size_t M) {
    double *psi = (double *)malloc(2 * ((size_t)1 << c->nqubits) * sizeof(double)), re, im;
    exact_state(b, c, th, psi);
    dense_me(c->nqubits, psi, psi, t, M, &re, &im);
    free(psi);
    return re;
}
static void rand_theta(double *th, int32_t np) { int32_t i; for (i = 0; i < np; ++i) th[i] = 2.0 * PI * runif() - PI; }

/* ================================================================== G1 */
static void test_g1_parity(void) {
    static const int32_t gates[6] = {HYQ_CZ, HYQ_CX, HYQ_RZZ, HYQ_ECR, HYQ_SWAP, HYQ_PAULI_ROT};
    static const char *gname[6] = {"CZ", "CX", "RZZ", "ECR", "SWAP", "PAULI_ROT"};
    static const int32_t parts[3][8] = {{0, 0, 0, 0, 1, 1, 1, 1}, {0, 0, 0, 1, 1, 1, 2, 2}, {0, 0, 1, 1, 2, 2, 3, 3}};
    hyq_backend *ref = hyq_ref_statevector_new(11);
    hyq_backend *inner[4];
    rec_t rec, recs[4];
    double worst = 0.0, worst_dd = 0.0, worst_mux = 0.0;
    int gi, kc, pk, cnt_ok = 1, tails_ok = 1, groups_ok = 1, i;
    for (i = 0; i < 4; ++i) { inner[i] = hyq_ref_statevector_new(100 + (uint64_t)i); rec_init(&recs[i], inner[i]); }
    rec_init(&rec, ref);
    for (gi = 0; gi < 6; ++gi)
        for (kc = 1; kc <= 4; ++kc)
            for (pk = 0; pk < 3; ++pk) {
                const int32_t K = pk + 2;
                cb_t *cb = (cb_t *)calloc(1, sizeof(cb_t));
                hyq_circuit c;
                hyq_cut_plan *plan = NULL;
                hyq_cut_plan_info info;
                hyq_cut_options o, o0;
                hyq_cut_eval_result r1, r0, rm;
                hyq_pauli terms[6];
                hyq_observable O;
                hyq_backend *mux = NULL, *mb[4];
                double th[256], ex;
                int rc, b;
                rand_cut_circuit(cb, 8, parts[pk], K, gates[gi], kc);
                c = cb_circ(cb, 8);
                rand_theta(th, c.nparams);
                rand_obs(terms, 6, 8);
                O.nterms = 6; O.terms = terms;
                rc = hyq_cut_plan_new(&c, K, parts[pk], &plan);
                CHECK(rc == HYQ_OK, "plan %s k=%d K=%d rc=%d", gname[gi], kc, K, rc);
                if (rc < 0) { free(cb); continue; }
                hyq_cut_plan_inspect(plan, &info, NULL, NULL);
                CHECK(info.ncut_ops == (size_t)kc, "%s k=%d K=%d: ncut_ops %lu", gname[gi], kc, K, (unsigned long)info.ncut_ops);
                hyq_cut_options_init(&o);
                o.max_cut_terms = (size_t)1 << 17;
                o0 = o; o0.deduplicate_local = 0;
                ex = exact_expect(ref, &c, th, terms, 6);
                rec_reset(&rec);
                rc = hyq_cut_eval_observable(plan, &O, th, &rec.base, &o, &r1);
                CHECK(rc == HYQ_OK, "eval %s k=%d K=%d rc=%d", gname[gi], kc, K, rc);
                if (rc == HYQ_OK) {
                    const double e = fabs(r1.value - ex);
                    if (e > worst) worst = e;
                    CHECK(e <= 1e-12, "%s k=%d K=%d: |E_cut - E_uncut| = %.3e (cut %.15f uncut %.15f)", gname[gi], kc, K, e, r1.value, ex);
                    if (r1.subcircuits_run != info.deduplicated_subcircuits) { cnt_ok = 0; NOTE("%s k=%d K=%d: subcircuits %lu vs formula %lu", gname[gi], kc, K, (unsigned long)r1.subcircuits_run, (unsigned long)info.deduplicated_subcircuits); }
                    CHECK(r1.terms_evaluated == (size_t)(info.total_branches * info.total_branches), "terms");
                    CHECK(r1.variational_safe == 1 && fabs(r1.trace_m - 1.0) == 0.0, "CPM trace/safety");
                }
                if (info.total_branches <= 16) { /* dedup off is |I| K bodies: keep it to T <= 16 */
                    rc = hyq_cut_eval_observable(plan, &O, th, ref, &o0, &r0);
                    CHECK(rc == HYQ_OK, "dedup0 rc=%d", rc);
                    if (rc == HYQ_OK) {
                        const double e = fabs(r0.value - r1.value);
                        if (e > worst_dd) worst_dd = e;
                        CHECK(e <= 1e-14 * (1.0 + fabs(r1.value)), "%s k=%d K=%d: dedup on/off %.3e", gname[gi], kc, K, e);
                    }
                }
                for (b = 0; b < K; ++b) { rec_reset(&recs[b]); mb[b] = &recs[b].base; }
                mux = hyq_cut_mux_backend_new(mb, (size_t)K, NULL, HYQ_CUT_MUX_BODY_ROUND_ROBIN);
                rc = mux ? hyq_cut_eval_observable(plan, &O, th, mux, &o, &rm) : HYQ_E_MEMORY;
                CHECK(rc == HYQ_OK, "mux eval rc=%d", rc);
                if (rc == HYQ_OK) {
                    const double e = fabs(rm.value - ex);
                    size_t s1, s2;
                    int b1, b2;
                    if (e > worst_mux) worst_mux = e;
                    CHECK(e <= 1e-12, "%s k=%d K=%d mux: %.3e", gname[gi], kc, K, e);
                    for (b1 = 0; b1 < K; ++b1) for (b2 = b1 + 1; b2 < K; ++b2) /* no body routed to two backends */
                        for (s1 = 0; s1 < recs[b1].nseen; ++s1) for (s2 = 0; s2 < recs[b2].nseen; ++s2)
                            if (recs[b1].seen[s1] == recs[b2].seen[s2]) groups_ok = 0;
                }
                if (mux) mux->destroy(mux->self);
                if (kc == 2 && pk == 1) { /* shot-mode tails are exact width */
                    hyq_cut_options os = o;
                    hyq_cut_eval_result rs;
                    os.shots_per_group = 64;
                    rec_reset(&rec);
                    rc = hyq_cut_eval_observable(plan, &O, th, &rec.base, &os, &rs);
                    CHECK(rc == HYQ_OK && !rec.saw_zero_shot, "shot eval rc=%d", rc);
                    if (rec.bad_tail) tails_ok = 0;
                }
                hyq_cut_plan_destroy(plan);
                free(cb);
            }
    CHECK(cnt_ok, "G1: deduplicated sub-circuit count == sum_k T_k (T_k + 1) / 2 in every case");
    CHECK(tails_ok, "G1: every tail has tail->nqubits == circuit->nqubits");
    CHECK(groups_ok, "G1: mux never splits a body group across inner backends");
    printf("G1 parity: 6 gate types x k=1..4 x K=2,3,4: worst |cut - uncut| = %.3e, mux %.3e, dedup on/off %.3e\n", worst, worst_mux, worst_dd);
    for (i = 0; i < 4; ++i) inner[i]->destroy(inner[i]->self);
    ref->destroy(ref->self);
}


/* G1: mux atomic summed quote -> HYQ_E_BUDGET before any inner run; mid-batch failure reports partial spend */
static void test_g1_mux(void) {
    static const int32_t qb[4] = {0, 0, 1, 1};
    hyq_backend *in0 = hyq_ref_statevector_new(5), *in1 = hyq_ref_statevector_new(6);
    rec_t r0, r1;
    hyq_backend *mb[2], *mux;
    cb_t *cb = (cb_t *)calloc(1, sizeof(cb_t));
    hyq_circuit c;
    hyq_cut_plan *plan = NULL;
    hyq_pauli terms[3];
    hyq_observable O;
    hyq_cut_eval_result r;
    hyq_cut_options o;
    hyq_spsa_options so;
    hyq_opt *opt;
    hyq_alg *alg;
    hyq_budget bud;
    hyq_cost tot;
    double th[64];
    int rc;
    rec_init(&r0, in0); rec_init(&r1, in1);
    mb[0] = &r0.base; mb[1] = &r1.base;
    rand_cut_circuit(cb, 4, qb, 2, HYQ_CX, 1);
    c = cb_circ(cb, 4);
    rand_theta(th, c.nparams);
    rand_obs(terms, 3, 4);
    O.nterms = 3; O.terms = terms;
    hyq_cut_plan_new(&c, 2, qb, &plan);
    hyq_cut_options_init(&o);
    mux = hyq_cut_mux_backend_new(mb, 2, NULL, HYQ_CUT_MUX_BODY_ROUND_ROBIN);
    CHECK(mux && mux->quote, "mux created with quote()");
    { /* quote == sum of inner quotes on the exact split */
        hyq_item it[3];
        hyq_request req;
        hyq_cost q;
        memset(it, 0, sizeof(it));
        it[0].circuit = &c; it[0].theta = th; it[0].kind = HYQ_AVERAGES; it[0].fold = 1; it[0].shots = 10;
        it[1] = it[0];
        it[2] = it[0]; it[2].fold = 3; it[2].shots = 7;
        req.id = 3; req.nitems = 3; req.items = it;
        rc = mux->quote(mux->self, &req, &q);
        CHECK(rc == HYQ_OK && q.circuits == 3 && q.shots == 27, "mux quote circuits %llu shots %llu", (unsigned long long)q.circuits, (unsigned long long)q.shots);
    }
    hyq_spsa_options_init(&so); so.max_evals = 6;
    opt = hyq_spsa_new((size_t)c.nparams, th, &so);
    alg = hyq_cut_vqe_new(plan, &O, opt, &o);
    CHECK(alg != NULL, "cut vqe created");
    memset(&bud, 0, sizeof(bud)); bud.max_circuits = 1;
    memset(&tot, 0, sizeof(tot));
    rc = alg ? hyq_run(alg, mux, &bud, &tot) : HYQ_E_MEMORY;
    CHECK(rc == HYQ_E_BUDGET && r0.runs == 0 && r1.runs == 0, "G1: summed quote rejects atomically (rc=%d, inner runs %lu/%lu)", rc, (unsigned long)r0.runs, (unsigned long)r1.runs);
    if (alg) alg->destroy(alg->self);
    opt->destroy(opt->self);
    r1.fail_mode = 1;
    rc = hyq_cut_eval_observable(plan, &O, th, mux, &o, &r);
    CHECK(rc < 0 && r0.runs == 1 && strstr(mux->error(mux->self), "partial spend circuits=") != NULL,
          "G1: mid-batch failure reports partial spend (rc=%d): %s", rc, mux->error(mux->self));
    NOTE("mux error: %.160s", mux->error(mux->self));
    mux->destroy(mux->self);
    { /* tightest fit routes 5-qubit Hadamard bodies only to the wide backend */
        int32_t mq[2] = {2, 3};
        rec_reset(&r0); rec_reset(&r1);
        mux = hyq_cut_mux_backend_new(mb, 2, mq, HYQ_CUT_MUX_BODY_TIGHTEST_FIT);
        rc = hyq_cut_eval_observable(plan, &O, th, mux, &o, &r);
        CHECK(rc == HYQ_OK && r0.max_width <= 2 && r1.max_width <= 3 && r0.runs == 1 && r1.runs == 1,
              "tightest-fit routing (rc=%d widths %d/%d)", rc, r0.max_width, r1.max_width);
        mux->destroy(mux->self);
    }
    hyq_cut_plan_destroy(plan);
    in0->destroy(in0->self); in1->destroy(in1->self);
    free(cb);
}

/* G1: covariance-aware shot variance vs empirical variance over >= 128 seeds */
static void test_g1_variance(void) {
    static const int32_t qb[4] = {0, 0, 1, 1};
    hyq_backend *ref = hyq_ref_statevector_new(21);
    cb_t *cb = (cb_t *)calloc(1, sizeof(cb_t));
    hyq_circuit c;
    hyq_cut_plan *plan = NULL;
    hyq_pauli terms[4];
    hyq_observable O;
    hyq_cut_options o;
    double th[64], s = 0.0, s2 = 0.0, sv = 0.0, ex, ratio, mean, empv;
    const int R = 192;
    int i, ok = 1;
    rand_cut_circuit(cb, 4, qb, 2, HYQ_CX, 2);
    c = cb_circ(cb, 4);
    rand_theta(th, c.nparams);
    rand_obs(terms, 4, 4);
    O.nterms = 4; O.terms = terms;
    hyq_cut_plan_new(&c, 2, qb, &plan);
    ex = exact_expect(ref, &c, th, terms, 4);
    hyq_cut_options_init(&o);
    o.shots_per_group = 4000;
    for (i = 0; i < R; ++i) {
        hyq_cut_eval_result r;
        o.seed = 1000 + (uint64_t)i;
        if (hyq_cut_eval_observable(plan, &O, th, ref, &o, &r) < 0) { ok = 0; break; }
        s += r.value; s2 += r.value * r.value; sv += r.variance;
    }
    mean = s / R; empv = (s2 - R * mean * mean) / (R - 1); ratio = (sv / R) / empv;
    CHECK(ok && ratio >= 0.65 && ratio <= 1.45, "G1: reported / empirical variance = %.3f over %d seeds", ratio, R);
    CHECK(fabs(mean - ex) <= 3.5 * sqrt(empv / R), "G1: shot estimator unbiased (mean %.6f exact %.6f, se %.2e)", mean, ex, sqrt(empv / R));
    printf("G1 variance: reported/empirical = %.3f (R = %d, shots/group = 4000), mean - exact = %.2e (se %.2e)\n", ratio, R, mean - ex, sqrt(empv / R));
    hyq_cut_plan_destroy(plan);
    ref->destroy(ref->self);
    free(cb);
}

/* ================================================================== G2 / G2' */
static void test_g2(void) {
    static const int32_t qb[8] = {0, 0, 1, 1, 2, 2, 3, 3};
    hyq_backend *ref = hyq_ref_statevector_new(31);
    rec_t rec;
    cb_t *cb = (cb_t *)calloc(1, sizeof(cb_t));
    hyq_circuit c;
    hyq_cut_plan *plan = NULL;
    hyq_cut_plan_info info;
    double th[256];
    size_t bi, bj, internal[4] = {0, 0, 0, 0}, i;
    int32_t k, ok = 1, checked = 0;
    rec_init(&rec, ref);
    /* internal CX / CZ in every block, bridges CX(1,2), CZ(3,4), RZZ(5,6), a 3-block PAULI_ROT, ECR(7,0) */
    for (k = 0; k < 4; ++k) { cb_rot(cb, HYQ_RY, 2 * k, -1); cb_rot(cb, HYQ_RX, 2 * k + 1, -1); cb_push(cb, HYQ_CX, 2 * k, 2 * k + 1); cb_push(cb, HYQ_CZ, 2 * k + 1, 2 * k); }
    cb_push(cb, HYQ_CX, 1, 2); cb_push(cb, HYQ_CZ, 3, 4); cb_rot(cb, HYQ_RZZ, 5, 6);
    cb_prot(cb, (1ULL << 0) | (1ULL << 3), (1ULL << 3) | (1ULL << 5), 1);
    cb_push(cb, HYQ_ECR, 7, 0);
    for (k = 0; k < 4; ++k) cb_push(cb, HYQ_CX, 2 * k + 1, 2 * k);
    c = cb_circ(cb, 8);
    rand_theta(th, c.nparams);
    hyq_cut_plan_new(&c, 4, qb, &plan);
    hyq_cut_plan_inspect(plan, &info, NULL, NULL);
    for (i = 0; i < cb->n; ++i) {
        const hyq_op *o = &cb->o[i];
        uint64_t sup = o->gate == HYQ_PAULI_ROT ? (o->x | o->z) : ((1ULL << o->q[0]) | (is_2q(o) ? (1ULL << o->q[1]) : 0));
        int32_t q, b0 = -1, multi = 0;
        for (q = 0; q < 8; ++q) if (sup & (1ULL << q)) { if (b0 < 0) b0 = qb[q]; else if (qb[q] != b0) multi = 1; }
        if (!multi && is_2q(o)) internal[b0]++;
    }
    for (bi = 0; bi < info.total_branches; ++bi)
        for (bj = 0; bj < info.total_branches; ++bj)
            for (k = 0; k < 4; ++k) {
                hyq_owned_circuit *sc = NULL;
                size_t expect = internal[k], g, cg = 0;
                uint64_t si = 1, sj = 1;
                if (hyq_cut_plan_subcircuit_new(plan, k, bi, bj, HYQ_PRIM_REAL, &sc) < 0) {
                    /* a == b with IMAG is the only refusal; REAL never fails */
                    ok = 0; continue;
                }
                for (g = 0; g < cb->n; ++g) { /* walk the cut ops in order; global strides */
                    const hyq_op *o = &cb->o[g];
                    uint64_t sup = o->gate == HYQ_PAULI_ROT ? (o->x | o->z) : ((1ULL << o->q[0]) | (is_2q(o) ? (1ULL << o->q[1]) : 0));
                    int32_t q, b0 = -1, multi = 0, wires = 0;
                    const uint64_t S = o->gate == HYQ_SWAP ? 4 : 2;
                    for (q = 0; q < 8; ++q) if (sup & (1ULL << q)) { if (b0 < 0) b0 = qb[q]; else if (qb[q] != b0) multi = 1; }
                    if (!multi) continue;
                    for (q = 0; q < 8; ++q) if ((sup & (1ULL << q)) && qb[q] == k) ++wires;
                    if (wires && ((bi / si) % S) != ((bj / sj) % S)) expect += (size_t)wires;
                    si *= S; sj *= S; ++cg;
                }
                if (count_2q(hyq_owned_circuit_get(sc)) != expect) { ok = 0; NOTE("block %d (%lu,%lu): 2Q %lu expect %lu", k, (unsigned long)bi, (unsigned long)bj, (unsigned long)count_2q(hyq_owned_circuit_get(sc)), (unsigned long)expect); }
                ++checked;
                (void)cg;
                hyq_owned_circuit_destroy(sc);
            }
    CHECK(ok, "G2: cut-local Hadamard 2Q count == N_internal + sum_{differing g} |supp_Bk(g)| (0 Toffolis) over %d sub-circuits", checked);
    printf("G2: %d sub-circuits (T = %llu, K = 4) match the exact 0-Toffoli 2Q formula\n", checked, (unsigned long long)info.total_branches);
    hyq_cut_plan_destroy(plan);
    { /* k_cuts = 6 rank-2 cuts: T^2 = 4096 > 1024 -> HYQ_E_BUDGET with 0 backend calls */
        static const int32_t q2[4] = {0, 0, 1, 1};
        cb_t *c6 = (cb_t *)calloc(1, sizeof(cb_t));
        hyq_circuit cc;
        hyq_pauli t[1];
        hyq_observable O;
        hyq_cut_eval_result r;
        hyq_cut_plan *p6 = NULL;
        int rc;
        for (k = 0; k < 6; ++k) { cb_rot(c6, HYQ_RY, 1, -1); cb_push(c6, HYQ_CX, 1, 2); }
        cc = cb_circ(c6, 4);
        t[0].x = 0; t[0].z = 0xF; t[0].coeff = 1.0;
        O.nterms = 1; O.terms = t;
        hyq_cut_plan_new(&cc, 2, q2, &p6);
        rec_reset(&rec);
        rc = hyq_cut_eval_observable(p6, &O, th, &rec.base, NULL, &r);
        CHECK(rc == HYQ_E_BUDGET && rec.runs == 0, "G2: k_cuts = 6 -> HYQ_E_BUDGET (rc=%d) with %lu backend calls", rc, (unsigned long)rec.runs);
        hyq_cut_plan_destroy(p6);
        free(c6);
    }
    ref->destroy(ref->self);
    free(cb);
}

/* pinned branch contract (cut.h H5): cut ops ascending, mixed-radix little-endian; global branch whose block-k
   projection is the local index a (other digits 0) */
static uint64_t global_of_local(const cb_t *cb, const int32_t *qb, int32_t n, int32_t k, uint64_t a) {
    uint64_t gstride = 1, out = 0;
    size_t i;
    for (i = 0; i < cb->n; ++i) {
        const hyq_op *o = &cb->o[i];
        const uint64_t sup = o->gate == HYQ_PAULI_ROT ? (o->x | o->z) : ((1ULL << o->q[0]) | (is_2q(o) ? (1ULL << o->q[1]) : 0));
        const uint64_t S = o->gate == HYQ_SWAP ? 4 : 2;
        int32_t q, b0 = -1, multi = 0, touches = 0;
        for (q = 0; q < n; ++q) if (sup & (1ULL << q)) { if (b0 < 0) b0 = qb[q]; else if (qb[q] != b0) multi = 1; if (qb[q] == k) touches = 1; }
        if (!multi) continue;
        if (touches) { out += (a % S) * gstride; a /= S; }
        gstride *= S;
    }
    return out;
}

static size_t ctrl_cost(int32_t gate) {
    cb_t cb;
    hyq_circuit c;
    hyq_owned_circuit *oc = NULL;
    size_t n;
    memset(&cb, 0, sizeof(cb));
    if (gate == HYQ_RX || gate == HYQ_RY || gate == HYQ_RZ) cb_rot(&cb, gate, 0, -1);
    else if (gate == HYQ_RZZ) cb_rot(&cb, gate, 0, 1);
    else if (gate == HYQ_CX || gate == HYQ_CZ) cb_push(&cb, gate, 0, 1);
    else cb_push(&cb, gate, 0, -1);
    c = cb_circ(&cb, 2);
    if (hyq_prim_controlled_new(&c, &oc) < 0) return 999;
    n = count_2q(hyq_owned_circuit_get(oc));
    hyq_owned_circuit_destroy(oc);
    return n;
}

static void test_g2p(void) {
    static const int32_t qb[8] = {0, 0, 0, 1, 1, 1, 2, 2};
    hyq_backend *ref = hyq_ref_statevector_new(41);
    rec_t rec;
    cb_t *ca = (cb_t *)calloc(1, sizeof(cb_t)), *cbb = (cb_t *)calloc(1, sizeof(cb_t));
    hyq_circuit A, B;
    hyq_cut_plan *pa = NULL, *pb = NULL;
    hyq_cut_plan_info ia, ib;
    hyq_cut_eval_result r;
    hyq_pauli terms[5];
    hyq_observable O;
    double tha[256], thb[256], *sa, *sb, re, im, worst = 0.0;
    size_t expect = 0, got = 0, s;
    int rep, rc;
    uint64_t bka[3], bkb[3];
    int32_t k;
    rec_init(&rec, ref);
    CHECK(ctrl_cost(HYQ_CX) == 6 && ctrl_cost(HYQ_CZ) == 6, "G2': controlled CX / CZ cost 6 2Q gates (%lu / %lu)", (unsigned long)ctrl_cost(HYQ_CX), (unsigned long)ctrl_cost(HYQ_CZ));
    CHECK(ctrl_cost(HYQ_RX) == 2 && ctrl_cost(HYQ_RY) == 2 && ctrl_cost(HYQ_RZ) == 2, "G2': controlled RX/RY/RZ cost 2");
    CHECK(ctrl_cost(HYQ_S) == 1 && ctrl_cost(HYQ_SDG) == 1, "G2': controlled S / SDG cost 1");
    NOTE("controlled RZZ lowers to %lu multi-qubit rotations (primitives.h: P(+a/2) then (Z_c P)(-a/2))", (unsigned long)ctrl_cost(HYQ_RZZ));
    sa = (double *)malloc(2 * 256 * sizeof(double)); sb = (double *)malloc(2 * 256 * sizeof(double));
    for (rep = 0; rep < 4; ++rep) {
        rand_cut_circuit(ca, 8, qb, 3, rep % 2 ? HYQ_CZ : HYQ_RZZ, 2);
        rand_cut_circuit(cbb, 8, qb, 3, rep % 2 ? HYQ_CX : HYQ_PAULI_ROT, 1 + rep % 2);
        A = cb_circ(ca, 8); B = cb_circ(cbb, 8);
        rand_theta(tha, A.nparams); rand_theta(thb, B.nparams);
        rand_obs(terms, 5, 8);
        O.nterms = 5; O.terms = terms;
        hyq_cut_plan_new(&A, 3, qb, &pa); hyq_cut_plan_new(&B, 3, qb, &pb);
        hyq_cut_plan_inspect(pa, &ia, NULL, bka); hyq_cut_plan_inspect(pb, &ib, NULL, bkb);
        rec_reset(&rec);
        rc = hyq_cut_eval_matrix_element(pa, tha, pb, thb, &O, &rec.base, NULL, &r);
        exact_state(ref, &A, tha, sa); exact_state(ref, &B, thb, sb);
        dense_me(8, sa, sb, terms, 5, &re, &im);
        CHECK(rc == HYQ_OK && fabs(r.value - re) <= 1e-12 && fabs(r.value_im - im) <= 1e-12,
              "G2': matrix element rep %d rc=%d (%.3e, %.3e)", rep, rc, fabs(r.value - re), fabs(r.value_im - im));
        if (fabs(r.value - re) > worst) worst = fabs(r.value - re);
        if (fabs(r.value_im - im) > worst) worst = fabs(r.value_im - im);
        CHECK(rec.max_width <= ia.max_block_qubits + 1, "G2': width %d <= max n_k + 1 = %d", rec.max_width, ia.max_block_qubits + 1);
        /* CTRL_BOTH body 2Q count: sum over distinct (k, a, b) of cost(C(A_a)) + cost(C(B_b)) */
        expect = 0; got = 0;
        for (k = 0; k < 3; ++k) {
            uint64_t a, b;
            for (a = 0; a < bka[k]; ++a)
                for (b = 0; b < bkb[k]; ++b) {
                    hyq_owned_circuit *xa = NULL, *xb = NULL, *ca2 = NULL, *cb2 = NULL;
                    hyq_cut_plan_subcircuit_new(pa, k, (size_t)global_of_local(ca, qb, 8, k, a), (size_t)global_of_local(ca, qb, 8, k, a), HYQ_PRIM_BODY_ONLY, &xa);
                    hyq_cut_plan_subcircuit_new(pb, k, (size_t)global_of_local(cbb, qb, 8, k, b), (size_t)global_of_local(cbb, qb, 8, k, b), HYQ_PRIM_BODY_ONLY, &xb);
                    if (xa && xb && hyq_prim_controlled_new(hyq_owned_circuit_get(xa), &ca2) == HYQ_OK &&
                        hyq_prim_controlled_new(hyq_owned_circuit_get(xb), &cb2) == HYQ_OK)
                        expect += count_2q(hyq_owned_circuit_get(ca2)) + count_2q(hyq_owned_circuit_get(cb2));
                    hyq_owned_circuit_destroy(xa); hyq_owned_circuit_destroy(xb); hyq_owned_circuit_destroy(ca2); hyq_owned_circuit_destroy(cb2);
                }
        }
        got = rec.two_q_total; (void)s;
        CHECK(got == expect, "G2': CTRL_BOTH 2Q count %lu == sum of controlled block costs %lu", (unsigned long)got, (unsigned long)expect);
        hyq_cut_plan_destroy(pa); hyq_cut_plan_destroy(pb);
    }
    printf("G2': cross-circuit matrix elements match dense <a|O|b> to %.3e, width <= max n_k + 1, CTRL_BOTH 2Q counts exact\n", worst);
    free(sa); free(sb); free(ca); free(cbb);
    ref->destroy(ref->self);
}

/* ================================================================== G4 */
static void test_g4(void) {
    static const int32_t qb[2] = {0, 1};
    hyq_backend *ref = hyq_ref_statevector_new(51);
    hyq_pauli zz[1] = {{0, 3, 1.0}}, opr[4] = {{0, 3, 1.0}, {0, 1, 1.0}, {0, 2, 1.0}, {0, 0, 1.0}};
    hyq_observable OZZ = {1, zz}, OP = {4, opr};
    hyq_cut_options o;
    hyq_cut_eval_result r;
    hyq_cut_psd_report pr;
    cb_t cb;
    hyq_circuit c;
    hyq_cut_plan *plan = NULL;
    double th[8];
    int rc, i, inrange = 1;
    hyq_cut_options_init(&o);
    /* G4.1: |0>|1> (X(1)), CX(0,1), SPM_CROSS */
    memset(&cb, 0, sizeof(cb));
    cb_push(&cb, HYQ_X, 1, -1); cb_push(&cb, HYQ_CX, 0, 1);
    c = cb_circ(&cb, 2);
    hyq_cut_plan_new(&c, 2, qb, &plan);
    o.model = HYQ_CUT_MODEL_SPM_CROSS;
    rc = hyq_cut_eval_observable(plan, &OP, NULL, ref, &o, &r);
    CHECK(rc == HYQ_OK && fabs(r.value + 2.0) <= 1e-12 && r.variational_safe == 0, "G4.1: SPM_CROSS <(Z+I)x(Z+I)> = %.15f (rc=%d)", r.value, rc);
    CHECK(fabs(r.trace_m) <= 1e-14, "G4.1: Tr(M) = %.3e", r.trace_m);
    rc = hyq_cut_check_trace_psd(plan, NULL, ref, &o, 0.0, &pr);
    CHECK(rc == HYQ_OK && pr.is_psd == 0 && fabs(pr.trace_m) <= 1e-14 && fabs(pr.min_eigval + 0.5) <= 1e-12 && pr.gram_clipped == 0 &&
          pr.algebraic_psd == 0 && pr.gram_dim == 2,
          "G4.1: psd rc=%d is_psd=%d trace=%.3e min=%.15f clipped=%d", rc, pr.is_psd, pr.trace_m, pr.min_eigval, pr.gram_clipped);
    printf("G4.1: SPM_CROSS <(Z+I)x(Z+I)> = %.15f, Tr(M) = %.1e, lambda_min = %.15f, max = %.15f\n", r.value, pr.trace_m, pr.min_eigval, pr.max_eigval);
    hyq_cut_plan_destroy(plan);
    for (i = 0; i < 50; ++i) { /* <Z x Z> stays in [-1, 1] on random product inputs */
        memset(&cb, 0, sizeof(cb));
        { hyq_op *u = cb_push(&cb, HYQ_U3, 0, -1); int a; for (a = 0; a < 3; ++a) { u->a[a].param = cb.np++; u->a[a].scale = 1.0; } }
        { hyq_op *u = cb_push(&cb, HYQ_U3, 1, -1); int a; for (a = 0; a < 3; ++a) { u->a[a].param = cb.np++; u->a[a].scale = 1.0; } }
        cb_push(&cb, HYQ_CX, 0, 1);
        c = cb_circ(&cb, 2);
        rand_theta(th, c.nparams);
        hyq_cut_plan_new(&c, 2, qb, &plan);
        if (hyq_cut_eval_observable(plan, &OZZ, th, ref, &o, &r) < 0 || r.value < -1.0 - 1e-12 || r.value > 1.0 + 1e-12) inrange = 0;
        hyq_cut_plan_destroy(plan);
    }
    CHECK(inrange, "G4.1: SPM_CROSS <Z x Z> in [-1, 1] over 50 random product inputs");
    /* G4.2: |1> x RX(atan(1/2) - pi)|0>, SPM_CUSTOM {(0,0), (0,1), (1,0)} */
    {
        static const size_t pi_[3] = {0, 0, 1}, pj_[3] = {0, 1, 0};
        const double s5 = sqrt(5.0);
        hyq_op *rx;
        memset(&cb, 0, sizeof(cb));
        cb_push(&cb, HYQ_X, 0, -1);
        rx = cb_push(&cb, HYQ_RX, 1, -1); rx->a[0].shift = atan(0.5) - PI;
        cb_push(&cb, HYQ_CX, 0, 1);
        c = cb_circ(&cb, 2);
        hyq_cut_plan_new(&c, 2, qb, &plan);
        o.model = HYQ_CUT_MODEL_SPM_CUSTOM; o.ncustom_pairs = 3; o.custom_pair_i = pi_; o.custom_pair_j = pj_;
        rc = hyq_cut_check_trace_psd(plan, NULL, ref, &o, 0.0, &pr);
        CHECK(rc == HYQ_OK && pr.is_psd == 0 && fabs(pr.min_eigval - (1.0 - s5) / 4.0) <= 1e-12 && fabs(pr.max_eigval - (1.0 + s5) / 4.0) <= 1e-12,
              "G4.2: custom psd rc=%d is_psd=%d min=%.15f max=%.15f", rc, pr.is_psd, pr.min_eigval, pr.max_eigval);
        rc = hyq_cut_eval_observable(plan, &OZZ, NULL, ref, &o, &r);
        CHECK(rc == HYQ_OK && fabs(r.value + s5 / 2.0) <= 1e-12 && r.variational_safe == 0, "G4.2: unnormalized <ZZ> = %.15f", r.value);
        o.norm_mode = HYQ_CUT_NORM_TRACE;
        rc = hyq_cut_eval_observable(plan, &OZZ, NULL, ref, &o, &r);
        CHECK(rc == HYQ_OK && fabs(r.value + s5) <= 1e-12 && fabs(r.trace_m - 0.5) <= 1e-12, "G4.2: normalized <ZZ>/Tr = %.15f (Tr %.15f)", r.value, r.trace_m);
        printf("G4.2: SPM_CUSTOM lambda = [%.15f, %.15f], <ZZ> = %.15f, <ZZ>/Tr(M) = %.15f\n", pr.min_eigval, pr.max_eigval, -s5 / 2.0 + (r.value + s5) * 0.0, r.value);
        o.norm_mode = HYQ_CUT_NORM_NONE;
        o.model = HYQ_CUT_MODEL_SPM_DIAG; o.ncustom_pairs = 0; o.custom_pair_i = o.custom_pair_j = NULL;
        rc = hyq_cut_check_trace_psd(plan, NULL, ref, &o, 0.0, &pr);
        CHECK(rc == HYQ_OK && pr.is_psd == 1 && pr.algebraic_psd == 1, "G4.2: SPM_DIAG is_psd=%d algebraic=%d", pr.is_psd, pr.algebraic_psd);
        hyq_cut_plan_destroy(plan);
    }
    { /* shot-noisy boundary: |0> x |+> makes v_0 || v_1 (rank-1 Gram) */
        int ok = 1, j, clipped = 0;
        double gmin = 1.0;
        memset(&cb, 0, sizeof(cb));
        cb_push(&cb, HYQ_H, 1, -1); cb_push(&cb, HYQ_CX, 0, 1);
        c = cb_circ(&cb, 2);
        hyq_cut_plan_new(&c, 2, qb, &plan);
        hyq_cut_options_init(&o);
        o.model = HYQ_CUT_MODEL_SPM_DIAG; o.shots_per_group = 2000;
        for (j = 0; j < 8; ++j) {
            o.seed = 77 + (uint64_t)j;
            rc = hyq_cut_check_trace_psd(plan, NULL, ref, &o, 0.0, &pr);
            if (rc != HYQ_OK || pr.is_psd != -1 || pr.gram_dim != 2) ok = 0;
            clipped += pr.gram_clipped;
            if (pr.gram_min_eigval < gmin) gmin = pr.gram_min_eigval;
        }
        CHECK(ok, "G4.2: shot-noisy rank-deficient Gram -> is_psd == -1 (last rc=%d is_psd=%d)", rc, pr.is_psd);
        printf("G4.2 shots: is_psd = -1 on 8/8 seeds, gram_min_eigval (unclipped) min = %.3e, gram_clipped total = %d\n", gmin, clipped);
        o.shots_per_group = 0;
        rc = hyq_cut_check_trace_psd(plan, NULL, ref, &o, 0.0, &pr);
        CHECK(rc == HYQ_OK && pr.is_psd == 1 && fabs(pr.min_eigval) <= 1e-12, "exact rank-deficient DIAG: is_psd %d min %.3e", pr.is_psd, pr.min_eigval);
        hyq_cut_plan_destroy(plan);
    }
    ref->destroy(ref->self);
}

/* ================================================================== G3 (forging) */
static const hyq_pauli H185[185] = {
    {0u, 0u, -72.9613028678617}, {0u, 1u, 0.2194225518509743}, {0u, 2u, 0.1654388177357788}, {0u, 3u, 0.13785057344631882},
    {0u, 4u, -0.18106520383333985}, {0u, 5u, 0.12514486293234015}, {0u, 6u, 0.1201128198566818}, {0u, 8u, -0.2261971392723014},
    {0u, 9u, 0.11460041701767161}, {0u, 10u, 0.13484890755044504}, {0u, 12u, 0.11275481229901868}, {0u, 16u, 0.2194225518509744},
    {0u, 17u, 0.15828462671893895}, {0u, 18u, 0.14965638015522573}, {0u, 20u, 0.14287675724618842}, {0u, 24u, 0.1527141431859963},
    {0u, 32u, 0.16543881773577884}, {0u, 33u, 0.14965638015522575}, {0u, 34u, 0.19574884436858492}, {0u, 36u, 0.13726532126786273},
    {0u, 40u, 0.1520872116236608}, {0u, 48u, 0.13785057344631876}, {0u, 64u, -0.18106520383334002}, {0u, 65u, 0.1428767572461884},
    {0u, 66u, 0.13726532126786267}, {0u, 68u, 0.1492851128571154}, {0u, 72u, 0.1415880929978378}, {0u, 80u, 0.12514486293234003},
    {0u, 96u, 0.12011281985668187}, {0u, 128u, -0.22619713927230167}, {0u, 129u, 0.15271414318599624}, {0u, 130u, 0.15208721162366085},
    {0u, 132u, 0.14158809299783776}, {0u, 136u, 0.154905663588278}, {0u, 144u, 0.11460041701767162}, {0u, 160u, 0.1348489075504451},
    {0u, 192u, 0.11275481229901874}, {6u, 0u, 0.012706012174653555}, {6u, 1u, 0.017950073026973427}, {6u, 6u, 0.012706012174653555},
    {6u, 7u, 0.017950073026973427}, {6u, 8u, 0.024853083516613125}, {6u, 14u, 0.024853083516613125}, {6u, 16u, 0.010805153760351727},
    {6u, 22u, 0.010805153760351727}, {6u, 32u, 0.030323021091777855}, {6u, 38u, 0.030323021091777855}, {6u, 64u, 0.011141401460262214},
    {6u, 70u, 0.011141401460262214}, {6u, 128u, 0.010377750727654757}, {6u, 134u, 0.010377750727654757}, {9u, 2u, 0.02561446101391359},
    {9u, 4u, 0.039443046350573926}, {9u, 6u, 0.04367318364269325}, {9u, 11u, 0.02561446101391359}, {9u, 13u, 0.039443046350573926},
    {9u, 15u, 0.04367318364269325}, {9u, 22u, 0.022606632576754486}, {9u, 31u, 0.022606632576754486}, {9u, 38u, 0.04002770555609035},
    {9u, 47u, 0.04002770555609035}, {9u, 70u, 0.009481700017766645}, {9u, 79u, 0.009481700017766645}, {9u, 134u, 0.02330803980899578},
    {9u, 143u, 0.02330803980899578}, {15u, 0u, -0.00769363291885191}, {15u, 3u, 0.0007965163054014729}, {15u, 6u, -0.008490149224253379},
    {15u, 9u, -0.008490149224253379}, {15u, 12u, 0.0007965163054014729}, {15u, 15u, -0.00769363291885191}, {51u, 0u, 0.011805806708906939},
    {51u, 3u, 0.011805806708906939}, {51u, 48u, 0.011805806708906939}, {51u, 51u, 0.011805806708906939}, {53u, 2u, 0.007144919266621702},
    {53u, 7u, 0.007144919266621702}, {53u, 50u, 0.007144919266621702}, {53u, 55u, 0.007144919266621702}, {58u, 4u, -0.0005846592055164275},
    {58u, 14u, -0.0005846592055164275}, {58u, 52u, -0.0005846592055164275}, {58u, 62u, -0.0005846592055164275}, {60u, 0u, 0.011900690483440422},
    {60u, 12u, 0.011900690483440422}, {60u, 48u, 0.011900690483440422}, {60u, 60u, 0.011900690483440422}, {83u, 32u, 0.007144919266621702},
    {83u, 35u, 0.007144919266621702}, {83u, 112u, 0.007144919266621702}, {83u, 115u, 0.007144919266621702}, {85u, 34u, 0.017731894313848078},
    {85u, 39u, 0.017731894313848078}, {85u, 114u, 0.017731894313848078}, {85u, 119u, 0.017731894313848078}, {90u, 36u, 0.011104174178038951},
    {90u, 46u, 0.011104174178038951}, {90u, 116u, 0.011104174178038951}, {90u, 126u, 0.011104174178038951}, {92u, 32u, 0.01613276099614694},
    {92u, 44u, 0.01613276099614694}, {92u, 112u, 0.01613276099614694}, {92u, 124u, 0.01613276099614694}, {96u, 0u, 0.012706012174653553},
    {96u, 1u, 0.010805153760351727}, {96u, 2u, 0.030323021091777855}, {96u, 4u, 0.011141401460262212}, {96u, 8u, 0.010377750727654757},
    {96u, 16u, 0.017950073026973427}, {96u, 96u, 0.012706012174653553}, {96u, 97u, 0.010805153760351727}, {96u, 98u, 0.030323021091777855},
    {96u, 100u, 0.011141401460262212}, {96u, 104u, 0.010377750727654757}, {96u, 112u, 0.017950073026973427}, {96u, 128u, 0.024853083516613125},
    {96u, 224u, 0.024853083516613125}, {102u, 0u, 0.017152501411181}, {102u, 6u, 0.017152501411181}, {102u, 96u, 0.017152501411181},
    {102u, 102u, 0.017152501411181}, {105u, 6u, 0.01959432340229233}, {105u, 15u, 0.01959432340229233}, {105u, 102u, 0.01959432340229233},
    {105u, 111u, 0.01959432340229233}, {144u, 32u, 0.02561446101391359}, {144u, 64u, 0.03944304635057393}, {144u, 96u, 0.04367318364269325},
    {144u, 97u, 0.022606632576754486}, {144u, 98u, 0.04002770555609036}, {144u, 100u, 0.009481700017766645}, {144u, 104u, 0.023308039808995776},
    {144u, 176u, 0.02561446101391359}, {144u, 208u, 0.03944304635057393}, {144u, 240u, 0.04367318364269325}, {144u, 241u, 0.022606632576754486},
    {144u, 242u, 0.04002770555609036}, {144u, 244u, 0.009481700017766645}, {144u, 248u, 0.023308039808995776}, {150u, 96u, 0.01959432340229233},
    {150u, 102u, 0.01959432340229233}, {150u, 240u, 0.01959432340229233}, {150u, 246u, 0.01959432340229233}, {153u, 102u, 0.03811372616832473},
    {153u, 111u, 0.03811372616832473}, {153u, 246u, 0.03811372616832473}, {153u, 255u, 0.03811372616832473}, {163u, 64u, -0.0005846592055164275},
    {163u, 67u, -0.0005846592055164275}, {163u, 224u, -0.0005846592055164275}, {163u, 227u, -0.0005846592055164275}, {165u, 66u, 0.011104174178038951},
    {165u, 71u, 0.011104174178038951}, {165u, 226u, 0.011104174178038951}, {165u, 231u, 0.011104174178038951}, {170u, 68u, 0.017238304073215707},
    {170u, 78u, 0.017238304073215707}, {170u, 228u, 0.017238304073215707}, {170u, 238u, 0.017238304073215707}, {172u, 64u, 0.014475332788958366},
    {172u, 76u, 0.014475332788958366}, {172u, 224u, 0.014475332788958366}, {172u, 236u, 0.014475332788958366}, {195u, 0u, 0.011900690483440422},
    {195u, 3u, 0.011900690483440422}, {195u, 192u, 0.011900690483440422}, {195u, 195u, 0.011900690483440422}, {197u, 2u, 0.01613276099614694},
    {197u, 7u, 0.01613276099614694}, {197u, 194u, 0.01613276099614694}, {197u, 199u, 0.01613276099614694}, {202u, 4u, 0.014475332788958366},
    {202u, 14u, 0.014475332788958366}, {202u, 196u, 0.014475332788958366}, {202u, 206u, 0.014475332788958366}, {204u, 0u, 0.02883328069881906},
    {204u, 12u, 0.02883328069881906}, {204u, 192u, 0.02883328069881906}, {204u, 204u, 0.02883328069881906}, {240u, 0u, -0.00769363291885191},
    {240u, 48u, 0.0007965163054014729}, {240u, 96u, -0.008490149224253379}, {240u, 144u, -0.008490149224253379}, {240u, 192u, 0.0007965163054014729},
    {240u, 240u, -0.00769363291885191},
};
static const double THETA_STAR[9] = {-3.0951754953203565, 0.18331811109935986, -0.0007024401970903565, 1.6339218543354903,
    1.7049527651222056, -0.00030034015030068787, -1.2331063935524826, 2.815607005296471, 0.036722066706049036};
#define E_FORGED_NUMPY (-74.9941185709548)   /* scipy/numpy dense optimum at THETA_STAR (p027 review G3.2 row) */
#define E_FCI_REF (-74.99542976690043)

/* dense forged energy (test side): Psi = sum_n lam_n (U|bA_n>) (x) (V|bB_n>), sector A = low N bits */
static double dense_forged(hyq_backend *ref, const hyq_circuit *U, const double *thU, const hyq_circuit *V, const double *thV,
                           const uint64_t *bA, const uint64_t *bB, size_t k, const double *lam, const hyq_pauli *t, size_t M, int jacobi,
                           double *lam_out) {
    const int32_t N = U->nqubits;
    const size_t d = (size_t)1 << N, D = d * d;
    double *pa = (double *)calloc(2 * d * k, sizeof(double)), *pb = (double *)calloc(2 * d * k, sizeof(double));
    double *Psi = (double *)calloc(2 * D * k, sizeof(double)), *h = (double *)calloc(k * k, sizeof(double)), E = 0.0, lm[64];
    size_t n, m, a, b;
    for (n = 0; n < k; ++n) {
        hyq_owned_circuit *ca = NULL, *cb2 = NULL;
        hyq_forge_prep_phi_circuit_new(N, bA[n], bA[n], 0, U, &ca);
        hyq_forge_prep_phi_circuit_new(N, bB[n], bB[n], 0, V, &cb2);
        exact_state(ref, hyq_owned_circuit_get(ca), thU, pa + 2 * d * n);
        exact_state(ref, hyq_owned_circuit_get(cb2), thV, pb + 2 * d * n);
        hyq_owned_circuit_destroy(ca); hyq_owned_circuit_destroy(cb2);
        for (b = 0; b < d; ++b) for (a = 0; a < d; ++a) {
            const double ar = pa[2 * d * n + 2 * a], ai = pa[2 * d * n + 2 * a + 1], br = pb[2 * d * n + 2 * b], bi = pb[2 * d * n + 2 * b + 1];
            Psi[2 * D * n + 2 * (a + d * b)] = ar * br - ai * bi; Psi[2 * D * n + 2 * (a + d * b) + 1] = ar * bi + ai * br;
        }
    }
    for (n = 0; n < k; ++n) for (m = 0; m < k; ++m) { double re, im; dense_me(2 * N, Psi + 2 * D * n, Psi + 2 * D * m, t, M, &re, &im); h[n * k + m] = re; }
    if (jacobi) { hyq_forge_solve_lambdas_jacobi(k, h, &E, lm); lam = lm; }
    E = 0.0;
    for (n = 0; n < k; ++n) for (m = 0; m < k; ++m) E += lam[n] * lam[m] * h[n * k + m];
    if (lam_out) memcpy(lam_out, lam, k * sizeof(double));
    free(pa); free(pb); free(Psi); free(h);
    return E;
}

static void real_u(cb_t *cb) { /* real orthogonal 4Q circuit (up to global phase) */
    int32_t q, l;
    cb->n = 0; cb->np = 0;
    for (l = 0; l < 2; ++l) {
        for (q = 0; q < 4; ++q) cb_rot(cb, HYQ_RY, q, -1);
        cb_push(cb, HYQ_CX, 0, 1); cb_push(cb, HYQ_CZ, 1, 2); cb_push(cb, HYQ_CX, 3, 2);
        cb_prot(cb, (1ULL << 0) | (1ULL << 3), 1ULL << 3, 1);                 /* X0 Y3: odd Y -> real */
        cb_prot(cb, (1ULL << 1) | (1ULL << 2), (1ULL << 1) | (1ULL << 0), 1); /* Y1 X2 Z0 */
        cb_push(cb, HYQ_H, 2, -1); cb_push(cb, HYQ_SWAP, 0, 3);
    }
}

static void forge_obs(hyq_pauli *t, size_t M) {
    size_t m;
    rand_obs(t, M, 8);
    /* pin the Heisenberg cases: identical, anticommuting, commuting-distinct sector pairs and single-sector terms */
    t[1].x = 0x3u | (0x3u << 4); t[1].z = 0x1u | (0x1u << 4);   /* O1 == O2 (Y0 X1) */
    t[2].x = 0x1u | (0x2u << 4); t[2].z = 0x0u | (0x1u << 4);   /* X0 (x) Z0 X1: anticommuting? (X0 vs Z0X1) */
    t[3].x = 0x1u | (0x1u << 4); t[3].z = 0x2u | (0x2u << 4);   /* X0 Z1 (x) X0 Z1 == identical */
    t[4].x = 0x5u; t[4].z = 0x0u;                               /* single sector A */
    t[5].x = 0; t[5].z = 0x9u << 4;                             /* single sector B */
    t[6].x = 0; t[6].z = 0;                                     /* constant */
    t[7].x = 0x3u | (0x1u << 4); t[7].z = 0x2u | (0x3u << 4);   /* commuting distinct candidate */
    for (m = 0; m < M; ++m) if (t[m].coeff == 0.0) t[m].coeff = 0.3;
}

static void test_g3_parity(void) {
    hyq_backend *ref = hyq_ref_statevector_new(61);
    cb_t *cu = (cb_t *)calloc(1, sizeof(cb_t)), *cv = (cb_t *)calloc(1, sizeof(cb_t));
    hyq_circuit U, V;
    static const uint64_t bits[3] = {0x3, 0x5, 0xA}, bitsB[3] = {0x6, 0x9, 0xC}, dup[3] = {0x3, 0x5, 0x3};
    hyq_pauli t[16];
    hyq_observable H = {16, t};
    hyq_forge_options o;
    hyq_forge_eval_result r;
    double thU[64], thV[64], lam[3] = {0.8, -0.5, 0.33}, ln, ed, worst = 0.0, lj[3], ldense[3], l1s[2] = {0.0, 0.0};
    int rc, mode, skip;
    real_u(cu);
    U = cb_circ(cu, 4);
    rand_theta(thU, U.nparams);
    forge_obs(t, 16);
    ln = sqrt(lam[0] * lam[0] + lam[1] * lam[1] + lam[2] * lam[2]);
    lam[0] /= ln; lam[1] /= ln; lam[2] /= ln;
    ed = dense_forged(ref, &U, thU, &U, thU, bits, bits, 3, lam, t, 16, 0, NULL);
    for (skip = 0; skip < 2; ++skip)
        for (mode = 0; mode < 3; ++mode) {
            hyq_forge_options_init(&o);
            o.lambda_mode = HYQ_FORGE_LAMBDA_FIXED; o.fixed_lambdas = lam; o.skip_pauli_symmetries = skip;
            if (mode == 1) o.prep_kind = HYQ_FORGE_PREP_PRODUCT;
            if (mode == 2) o.picture = HYQ_FORGE_PICTURE_HEISENBERG;
            rc = hyq_forge_eval_energy(&U, NULL, thU, NULL, bits, NULL, 3, &H, ref, &o, &r, NULL, NULL);
            CHECK(rc == HYQ_OK && fabs(r.energy - ed) <= 1e-12, "G3.1 real FIXED mode %d skip %d: rc=%d |dE| = %.3e", mode, skip, rc, fabs(r.energy - ed));
            if (rc == HYQ_OK && fabs(r.energy - ed) > worst) worst = fabs(r.energy - ed);
            if (mode == 0) l1s[skip] = r.sampling_l1_overhead;
            NOTE("mode %d skip %d: unique_subcircuits = %lu, ||mu||_1 = %.4f", mode, skip, (unsigned long)r.unique_subcircuits, r.sampling_l1_overhead);
        }
    ed = dense_forged(ref, &U, thU, &U, thU, bits, bits, 3, NULL, t, 16, 1, ldense);
    for (mode = 0; mode < 3; ++mode) {
        hyq_forge_options_init(&o);
        if (mode == 1) o.prep_kind = HYQ_FORGE_PREP_PRODUCT;
        if (mode == 2) o.picture = HYQ_FORGE_PICTURE_HEISENBERG;
        rc = hyq_forge_eval_energy(&U, NULL, thU, NULL, bits, NULL, 3, &H, ref, &o, &r, lj, NULL);
        CHECK(rc == HYQ_OK && fabs(r.energy - ed) <= 1e-12 && fabs(lj[0] - ldense[0]) <= 1e-10, "G3.1 JACOBI mode %d: rc=%d |dE| = %.3e", mode, rc, fabs(r.energy - ed));
        CHECK(!(r.flags & HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS), "exact mode never flags the winner's curse");
        if (rc == HYQ_OK && fabs(r.energy - ed) > worst) worst = fabs(r.energy - ed);
    }
    /* complex asymmetric U != V with distinct bitstrings_B (H3) */
    {
        int32_t q;
        cv->n = 0; cv->np = 0;
        for (q = 0; q < 4; ++q) { rand_1q(cv, q); rand_1q(cv, q); }
        cb_push(cv, HYQ_ECR, 0, 1); cb_rot(cv, HYQ_RZZ, 2, 3); cb_push(cv, HYQ_CX, 1, 2);
        for (q = 0; q < 4; ++q) rand_1q(cv, q);
        V = cb_circ(cv, 4);
        rand_theta(thV, V.nparams);
        ed = dense_forged(ref, &U, thU, &V, thV, bits, bitsB, 3, lam, t, 16, 0, NULL);
        for (mode = 0; mode < 2; ++mode) {
            hyq_forge_options_init(&o);
            o.spin_symmetric = 0; o.lambda_mode = HYQ_FORGE_LAMBDA_FIXED; o.fixed_lambdas = lam;
            if (mode == 1) o.prep_kind = HYQ_FORGE_PREP_PRODUCT;
            rc = hyq_forge_eval_energy(&U, &V, thU, thV, bits, bitsB, 3, &H, ref, &o, &r, NULL, NULL);
            CHECK(rc == HYQ_OK && fabs(r.energy - ed) <= 1e-12, "G3.1 complex U != V mode %d: rc=%d |dE| = %.3e", mode, rc, fabs(r.energy - ed));
            if (rc == HYQ_OK && fabs(r.energy - ed) > worst) worst = fabs(r.energy - ed);
        }
        hyq_forge_options_init(&o);
        o.picture = HYQ_FORGE_PICTURE_HEISENBERG;
        CHECK(hyq_forge_eval_energy(&V, NULL, thV, NULL, bits, NULL, 3, &H, ref, &o, &r, NULL, NULL) == HYQ_E_ARG, "Heisenberg rejects a complex U");
    }
    hyq_forge_options_init(&o);
    CHECK(hyq_forge_eval_energy(&U, NULL, thU, NULL, dup, NULL, 3, &H, ref, &o, &r, NULL, NULL) == HYQ_E_ARG, "G3.1/H8: duplicate bitstrings -> HYQ_E_ARG");
    CHECK(hyq_forge_eval_energy(&U, NULL, thU, NULL, bits, bitsB, 3, &H, ref, &o, &r, NULL, NULL) == HYQ_E_ARG, "G3.1/H3: bitstrings_B with spin_symmetric == 1 -> HYQ_E_ARG");
    o.spin_symmetric = 0;
    CHECK(hyq_forge_eval_energy(&U, NULL, thU, NULL, bits, dup, 3, &H, ref, &o, &r, NULL, NULL) == HYQ_E_ARG, "H8: duplicate bitstrings_B -> HYQ_E_ARG");
    CHECK(l1s[1] < l1s[0] - 1e-9, "G3.1: real-state skip lowers ||mu||_1 (%.4f -> %.4f)", l1s[0], l1s[1]);
    { /* even-Y-only sector factors: the real skip needs only mu_0/mu_2 per pair -> k + 2 C(k,2) = k^2 = 9 circuits */
        hyq_pauli te[16];
        size_t m, ne = 0;
        hyq_observable He;
        for (m = 0; m < 16; ++m)
            if ((popc(t[m].x & t[m].z & 0xFu) & 1) == 0 && (popc(t[m].x & t[m].z & 0xF0u) & 1) == 0) te[ne++] = t[m];
        He.nterms = ne; He.terms = te;
        ed = dense_forged(ref, &U, thU, &U, thU, bits, bits, 3, lam, te, ne, 0, NULL);
        hyq_forge_options_init(&o);
        o.lambda_mode = HYQ_FORGE_LAMBDA_FIXED; o.fixed_lambdas = lam;
        rc = hyq_forge_eval_energy(&U, NULL, thU, NULL, bits, NULL, 3, &He, ref, &o, &r, NULL, NULL);
        CHECK(rc == HYQ_OK && r.unique_subcircuits == 9 && fabs(r.energy - ed) <= 1e-12,
              "G3.1: even-Y real skip -> 9 circuits (got %lu), |dE| = %.3e", (unsigned long)r.unique_subcircuits, fabs(r.energy - ed));
        o.skip_pauli_symmetries = 0;
        rc = hyq_forge_eval_energy(&U, NULL, thU, NULL, bits, NULL, 3, &He, ref, &o, &r, NULL, NULL);
        CHECK(rc == HYQ_OK && r.unique_subcircuits == 15, "G3.1: no skip -> k + 4 C(k,2) = 15 circuits (got %lu)", (unsigned long)r.unique_subcircuits);
        printf("G3.1: real skip on %lu even-Y terms: 9 circuits (15 without skip)\n", (unsigned long)ne);
    }
    printf("G3.1: SCHRODINGER+ENTANGLING / +PRODUCT / HEISENBERG / complex U != V vs dense 8Q: worst |dE| = %.3e\n", worst);
    free(cu); free(cv);
    ref->destroy(ref->self);
}

static void test_g3_benchmark(void) {
    hyq_backend *ref = hyq_ref_statevector_new(71);
    hyq_owned_circuit *ans = NULL;
    static const uint64_t bits[3] = {0x3, 0x5, 0xA};
    hyq_observable H = {185, H185};
    hyq_forge_options o;
    hyq_forge_eval_result r;
    double ed, lam[3], h[9], efci;
    int rc;
    rc = hyq_forge_hop_ansatz_new(4, 3, HYQ_FORGE_HOP_EDDINS_CZ, &ans);
    CHECK(rc == HYQ_OK && hyq_owned_circuit_get(ans)->nparams == 9 && hyq_forge_hop_ansatz_nparams(4, 3, HYQ_FORGE_HOP_EDDINS_CZ) == 9, "hop ansatz 9 params");
    hyq_forge_options_init(&o);
    rc = hyq_forge_eval_energy(hyq_owned_circuit_get(ans), NULL, THETA_STAR, NULL, bits, NULL, 3, &H, ref, &o, &r, lam, h);
    ed = dense_forged(ref, hyq_owned_circuit_get(ans), THETA_STAR, hyq_owned_circuit_get(ans), THETA_STAR, bits, bits, 3, NULL, H185, 185, 1, NULL);
    { /* E_FCI from the dense 256 x 256 Hamiltonian */
        double *re = (double *)calloc(256 * 256, sizeof(double)), *im = (double *)calloc(256 * 256, sizeof(double)), w[256];
        size_t m, b;
        for (m = 0; m < 185; ++m)
            for (b = 0; b < 256; ++b) {
                const uint64_t x = H185[m].x, z = H185[m].z;
                const int ph = (popc(x & z) + 2 * (popc(b & z) & 1)) & 3;
                const size_t row = b ^ (size_t)x;
                const double c = H185[m].coeff;
                if (ph == 0) re[row * 256 + b] += c; else if (ph == 1) im[row * 256 + b] += c; else if (ph == 2) re[row * 256 + b] -= c; else im[row * 256 + b] -= c;
            }
        hyq__cu_herm_eig(256, re, im, w, NULL, NULL);
        efci = w[0];
        free(re); free(im);
    }
    CHECK(rc == HYQ_OK && fabs(r.energy - ed) <= 1e-8, "G3.2: |E_forged(theta*) - E_dense(theta*)| = %.3e", fabs(r.energy - ed));
    CHECK(fabs(r.energy - E_FORGED_NUMPY) <= 1e-8, "G3.2: matches the independent numpy optimum %.10f (got %.10f)", E_FORGED_NUMPY, r.energy);
    CHECK(fabs(efci - E_FCI_REF) <= 1e-9, "G3.2: E_FCI %.10f", efci);
    CHECK(r.unique_subcircuits == 9, "G3.2: 9 unique 4Q circuits (got %lu)", (unsigned long)r.unique_subcircuits);
    printf("G3.2: E_forged(theta*) = %.10f Ha, dense %.10f (|d| = %.2e), E_FCI = %.8f, gap |E_forged - E_FCI| = %.4f mHa, circuits = %lu, lambda = [%.6f %.6f %.6f]\n",
           r.energy, ed, fabs(r.energy - ed), efci, fabs(r.energy - efci) * 1e3, (unsigned long)r.unique_subcircuits, lam[0], lam[1], lam[2]);
    hyq_owned_circuit_destroy(ans);
    ref->destroy(ref->self);
}

static void test_g3_shots(void) {
    hyq_backend *ref = hyq_ref_statevector_new(81);
    rec_t rec;
    cb_t *cu = (cb_t *)calloc(1, sizeof(cb_t));
    hyq_circuit U;
    static const uint64_t bits[3] = {0x3, 0x5, 0xA};
    hyq_pauli t[16];
    hyq_observable H = {16, t};
    hyq_forge_options o;
    hyq_forge_eval_result r;
    double thU[64], lam[3] = {0.9999, 0.01, 0.01}, ex, s = 0.0, s2 = 0.0, sv = 0.0, mean, emp;
    const int R = 96;
    int rc, mode, i, zero_ok = 1;
    rec_init(&rec, ref);
    real_u(cu);
    U = cb_circ(cu, 4);
    rand_theta(thU, U.nparams);
    forge_obs(t, 16);
    { double n = sqrt(lam[0] * lam[0] + lam[1] * lam[1] + lam[2] * lam[2]); lam[0] /= n; lam[1] /= n; lam[2] /= n; }
    for (mode = 0; mode < 5; ++mode) { /* ENT, PRODUCT, HEISENBERG stratified (skewed), HEISENBERG copysamples, JACOBI */
        hyq_forge_options_init(&o);
        o.shots_per_group = 500;
        if (mode < 4) { o.lambda_mode = HYQ_FORGE_LAMBDA_FIXED; o.fixed_lambdas = lam; }
        if (mode == 1) o.prep_kind = HYQ_FORGE_PREP_PRODUCT;
        if (mode == 2 || mode == 3) o.picture = HYQ_FORGE_PICTURE_HEISENBERG;
        if (mode == 3) o.copysamples = 4;
        rec_reset(&rec);
        rc = hyq_forge_eval_energy(&U, NULL, thU, NULL, bits, NULL, 3, &H, &rec.base, &o, &r, NULL, NULL);
        if (rc != HYQ_OK || rec.saw_zero_shot) zero_ok = 0;
        CHECK(rc == HYQ_OK, "G3.3 mode %d rc=%d", mode, rc);
        CHECK(((r.flags & HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS) != 0) == (mode == 4), "G3.3: winner's-curse flag iff JACOBI && k > 1 && shots (mode %d)", mode);
    }
    CHECK(zero_ok, "G3.3/H7: no HYQ_AVERAGES / HYQ_COUNTS item with shots == 0 under shots_per_group > 0 (skewed lambda incl.)");
    hyq_forge_options_init(&o);
    o.lambda_mode = HYQ_FORGE_LAMBDA_FIXED; o.fixed_lambdas = lam;
    hyq_forge_eval_energy(&U, NULL, thU, NULL, bits, NULL, 3, &H, ref, &o, &r, NULL, NULL);
    ex = r.energy;
    o.picture = HYQ_FORGE_PICTURE_HEISENBERG; o.shots_per_group = 4000;
    for (i = 0; i < R; ++i) {
        o.seed = 500 + (uint64_t)i;
        rc = hyq_forge_eval_energy(&U, NULL, thU, NULL, bits, NULL, 3, &H, ref, &o, &r, NULL, NULL);
        if (rc < 0) break;
        s += r.energy; s2 += r.energy * r.energy; sv += r.energy_var;
    }
    mean = s / R; emp = (s2 - R * mean * mean) / (R - 1);
    CHECK(rc == HYQ_OK && fabs(mean - ex) <= 3.5 * sqrt(emp / R), "G3.3: stratified Heisenberg unbiased: |mean - exact| = %.3e vs 3.5 se = %.3e", fabs(mean - ex), 3.5 * sqrt(emp / R));
    printf("G3.3: 0 zero-shot items over 5 shot modes; stratified Heisenberg (lambda = 0.9999/0.01/0.01): mean - exact = %.2e, se = %.2e, reported/empirical var = %.3f\n",
           mean - ex, sqrt(emp / R), (sv / R) / emp);
    free(cu);
    ref->destroy(ref->self);
}

/* forge VQE on the 185-term benchmark: COBYLA from a perturbed theta*; report / lambdas / h consistency */
static void test_g3_forge_vqe(void) {
    hyq_backend *ref = hyq_ref_statevector_new(73);
    hyq_owned_circuit *ans = NULL;
    static const uint64_t bits[3] = {0x3, 0x5, 0xA};
    hyq_observable H = {185, H185};
    hyq_cobyla_options so;
    hyq_opt *opt;
    hyq_alg *alg;
    hyq_report rep;
    hyq_cost tot;
    hyq_forge_options fo;
    hyq_forge_eval_result fr;
    double th0[9], E0, lam[3], h[9], ln = 0.0, asym = 0.0;
    const double *lp = NULL, *hp = NULL;
    size_t kk = 0, i, j;
    int rc;
    hyq_forge_hop_ansatz_new(4, 3, HYQ_FORGE_HOP_EDDINS_CZ, &ans);
    for (i = 0; i < 9; ++i) th0[i] = THETA_STAR[i] + 0.15 * (runif() - 0.5);
    hyq_forge_options_init(&fo);
    hyq_forge_eval_energy(hyq_owned_circuit_get(ans), NULL, th0, NULL, bits, NULL, 3, &H, ref, &fo, &fr, NULL, NULL);
    E0 = fr.energy;
    hyq_cobyla_options_init(&so); so.max_evals = 400;
    opt = hyq_cobyla_new(9, th0, &so);
    alg = hyq_forge_vqe_new(hyq_owned_circuit_get(ans), NULL, bits, NULL, 3, &H, opt, NULL);
    CHECK(alg != NULL, "forge_vqe_new");
    rc = hyq_run(alg, ref, NULL, &tot);
    if (rc == HYQ_OK) rc = alg->report(alg->self, &rep);
    CHECK(rc == HYQ_OK && rep.nvalues == 1 + 3 + 9 && rep.problem_size == 256 && rep.quantum_size == 16, "forge VQE report layout (rc=%d)", rc);
    if (rc == HYQ_OK) {
        rc = hyq_forge_eval_energy(hyq_owned_circuit_get(ans), NULL, rep.values + 4, NULL, bits, NULL, 3, &H, ref, &fo, &fr, lam, h);
        CHECK(rc == HYQ_OK && fabs(fr.energy - rep.values[0]) <= 1e-10, "forge VQE: E_best == forged E(theta_best) (%.3e)", fabs(fr.energy - rep.values[0]));
        CHECK(rep.values[0] < E0 - 1e-4 && rep.values[0] >= E_FCI_REF - 1e-9, "forge VQE improves %.8f -> %.8f (variational >= E_FCI)", E0, rep.values[0]);
        for (i = 0; i < 3; ++i) { ln += rep.values[1 + i] * rep.values[1 + i]; if (fabs(fabs(rep.values[1 + i]) - fabs(lam[i])) > 1e-8) asym = 1.0; }
        CHECK(fabs(ln - 1.0) <= 1e-12 && asym == 0.0, "forge VQE: ||lambda_best||_2 = 1 and matches Jacobi at theta_best");
        rc = hyq_forge_vqe_lambdas(alg, &kk, &lp, &hp);
        asym = 0.0;
        if (rc == HYQ_OK && hp) for (i = 0; i < 3; ++i) for (j = 0; j < 3; ++j) asym += fabs(hp[i * 3 + j] - hp[j * 3 + i]);
        CHECK(rc == HYQ_OK && kk == 3 && lp && hp && asym <= 1e-14, "forge VQE lambdas accessor: k = 3, symmetric h");
        printf("G3 forge VQE (COBYLA, 400 evals, perturbed theta*): E %.8f -> %.8f Ha (E_FCI %.8f, gap %.4f mHa), backend circuits %lu\n",
               E0, rep.values[0], E_FCI_REF, (rep.values[0] - E_FCI_REF) * 1e3, (unsigned long)tot.circuits);
    }
    alg->destroy(alg->self);
    opt->destroy(opt->self);
    hyq_owned_circuit_destroy(ans);
    ref->destroy(ref->self);
}

/* ================================================================== G5 (Murris Ch. 4 plateau benchmark) */
/* 8Q, K = 4 (2+2+2+2), k_cuts = 3 (T = 8, T^2 = 64): RY(all) -> intra-block CX(0,1),(2,3),(4,5),(6,7) -> bridge
   CZ(1,2),(3,4),(5,6) -> RY on qubits {1, 3, 4, 5} (12 params, every angle initialized at pi/2 - 0.005). H = -Z^{x8}
   (global, E* = -1). Chosen from a 1024-variant scan (layer-2 mask x RY/RX x CZ/CX intra) run on Apple clang AND
   x86 gcc as the plateau case (vanilla and SUB stall) whose 10-sweep SIGN energy is rounding-insensitive.
   variant 1: bridge (3,4) is RZZ(phi) with phi a free coefficient-only parameter (class b), init 0.4;
   variant 2: variant 1 with phi frozen (param -1, shift 0.4);
   variant 3: the layer-2 angle on qubit 3 (block 1) is tied to the one on qubit 1 (block 0) (class c). */
static const int32_t G5_QB[8] = {0, 0, 1, 1, 2, 2, 3, 3};
static void g5_circuit(cb_t *cb, int v) {
    int32_t q;
    cb->n = 0; cb->np = 0;
    for (q = 0; q < 8; ++q) cb_rot(cb, HYQ_RY, q, -1);
    for (q = 0; q < 8; q += 2) cb_push(cb, HYQ_CX, q, q + 1);
    for (q = 1; q < 7; q += 2) {
        if (q == 3 && (v == 1 || v == 2)) {
            hyq_op *o = cb_push(cb, HYQ_RZZ, 3, 4);
            if (v == 1) { o->a[0].param = cb->np++; o->a[0].scale = 1.0; } else o->a[0].shift = 0.4;
        } else cb_push(cb, HYQ_CZ, q, q + 1);
    }
    for (q = 1; q < 6; ++q) {
        if (q == 2) continue;
        if (v == 3 && q == 3) { hyq_op *o = cb_push(cb, HYQ_RY, 3, -1); o->a[0].param = cb->np - 1; o->a[0].scale = 1.0; continue; }
        cb_rot(cb, HYQ_RY, q, -1);
    }
}
static void g5_theta0(const cb_t *cb, double *th, int v) {
    int32_t i;
    for (i = 0; i < cb->np; ++i) th[i] = PI / 2 - 0.005;
    if (v == 1) th[8] = 0.4;
}

static double g5_vanilla(hyq_backend *ref, const hyq_circuit *c, const double *th0, const hyq_pauli *t, int steps, double lr) {
    double th[64], g[64], tp[64];
    int32_t p, it;
    memcpy(th, th0, sizeof(double) * (size_t)c->nparams);
    for (it = 0; it < steps; ++it) {
        for (p = 0; p < c->nparams; ++p) {
            memcpy(tp, th, sizeof(double) * (size_t)c->nparams);
            tp[p] = th[p] + PI / 2; g[p] = exact_expect(ref, c, tp, t, 1);
            tp[p] = th[p] - PI / 2; g[p] = 0.5 * (g[p] - exact_expect(ref, c, tp, t, 1));
        }
        for (p = 0; p < c->nparams; ++p) th[p] -= lr * g[p];
    }
    return exact_expect(ref, c, th, t, 1);
}

static double g5_gradnorm(hyq_backend *ref, const hyq_circuit *c, const double *th, const hyq_pauli *t) {
    double tp[64], g2 = 0.0, gp;
    int32_t p;
    for (p = 0; p < c->nparams; ++p) {
        memcpy(tp, th, sizeof(double) * (size_t)c->nparams);
        tp[p] = th[p] + PI / 2; gp = exact_expect(ref, c, tp, t, 1);
        tp[p] = th[p] - PI / 2; gp = 0.5 * (gp - exact_expect(ref, c, tp, t, 1));
        g2 += gp * gp;
    }
    return sqrt(g2);
}

static int g5_block(hyq_backend *be, const hyq_cut_plan *plan, const hyq_observable *H, const double *th0, int32_t sur, int32_t sweeps,
                    int32_t polish, double *E, double *thbest, int32_t np, size_t *ntraj, double *q_calls) {
    hyq_cut_options co;
    hyq_cut_block_opt_options bo;
    hyq_alg *a;
    hyq_report rep;
    hyq_cost tot;
    int rc;
    hyq_cut_options_init(&co);
    hyq_cut_block_opt_options_init(&bo);
    bo.surrogate_kind = sur; bo.inner_opt_kind = HYQ_CUT_INNER_OPT_PSR_GD; bo.max_sweeps = sweeps; bo.inner_steps = 6;
    bo.polish_true_cost = polish; bo.ftol = 0.0;
    a = hyq_cut_block_vqe_new(plan, H, th0, &co, &bo);
    if (!a) return HYQ_E_ARG;
    memset(&tot, 0, sizeof(tot));
    rc = hyq_run(a, be, NULL, &tot);
    if (rc == HYQ_OK) rc = a->report(a->self, &rep);
    if (rc == HYQ_OK) {
        const double *Et, *tt;
        *E = rep.values[0];
        memcpy(thbest, rep.values + 1, sizeof(double) * (size_t)np);
        hyq_cut_block_vqe_trajectory(a, ntraj, &Et, &tt);
        if (q_calls) *q_calls = (double)tot.circuits;
    } else NOTE("block vqe rc=%d: %s", rc, a->error(a->self));
    a->destroy(a->self);
    return rc;
}

static void test_g5(void) {
    hyq_backend *ref = hyq_ref_statevector_new(91);
    rec_t rec;
    cb_t *cb = (cb_t *)calloc(1, sizeof(cb_t));
    hyq_circuit c;
    hyq_cut_plan *plan = NULL;
    hyq_pauli zz[1] = {{0, 0xFF, -1.0}};
    hyq_observable H = {1, zz};
    hyq_cut_plan_info info;
    double th0[64], thb[64], Ev, Es[4], Etrue[4], q[4], gsign = 0.0, Es40, thb40[64], sign_pert = 0.0;
    size_t nt;
    int rc, k;
    static const char *nm[4] = {"", "SUB", "SIGN", "HOMOTOPY"};
    g5_circuit(cb, 0);
    c = cb_circ(cb, 8);
    g5_theta0(cb, th0, 0);
    rc = hyq_cut_plan_new(&c, 4, G5_QB, &plan);
    hyq_cut_plan_inspect(plan, &info, NULL, NULL);
    CHECK(rc == HYQ_OK && info.ncut_ops == 3 && info.total_branches == 8 && info.full_cpm_terms == 64, "G5: k_cuts = 3, T = 8, T^2 = 64");
    Ev = g5_vanilla(ref, &c, th0, zz, 60, 0.3);
    CHECK(Ev > -1e-4, "G5: vanilla full-circuit PSR-GD (60 steps, lr 0.3) stalls: E = %.3e", Ev);
    for (k = 1; k <= 3; ++k) {
        rc = g5_block(ref, plan, &H, th0, k, 10, 0, &Es[k], thb, c.nparams, &nt, &q[k]);
        CHECK(rc == HYQ_OK && nt == 10, "G5 %s rc=%d sweeps=%lu", nm[k], rc, (unsigned long)nt);
        Etrue[k] = exact_expect(ref, &c, thb, zz, 1);
        CHECK(fabs(Etrue[k] - Es[k]) <= 1e-12, "G5 %s: reported E == true <H>(theta_best) (%.3e)", nm[k], fabs(Etrue[k] - Es[k]));
        if (k == 2) gsign = g5_gradnorm(ref, &c, thb, zz);
    }
    rc = g5_block(ref, plan, &H, th0, 2, 40, 0, &Es40, thb40, c.nparams, &nt, NULL);
    { /* rounding-insensitivity guard: SIGN is discontinuous; a reproducible 10-sweep energy must survive 1e-9 nudges */
        double tp[64], Ep, dmax = 0.0;
        int r;
        int32_t i;
        for (r = 0; r < 3; ++r) {
            for (i = 0; i < c.nparams; ++i) tp[i] = th0[i] + 1e-9 * (runif() - 0.5);
            if (g5_block(ref, plan, &H, tp, 2, 10, 0, &Ep, thb40, c.nparams, &nt, NULL) != HYQ_OK) dmax = 1.0;
            else if (fabs(Ep - Es[2]) > dmax) dmax = fabs(Ep - Es[2]);
        }
        CHECK(dmax <= 1e-4, "G5: SIGN 10-sweep energy is rounding-insensitive (3 x 1e-9 perturbed starts within %.2e)", dmax);
        sign_pert = dmax;
    }
    CHECK(Es[1] > -1e-4, "G5: SUB stalls on the plateau: E = %.3e", Es[1]);
    CHECK(Es[2] < -0.80 && Es[2] - (-1.0) >= 0.03, "G5: SIGN escapes at the equal 10-sweep budget (E = %.6f < -0.80) with gap %.4f >= 0.03", Es[2], Es[2] + 1.0);
    CHECK(rc == HYQ_OK && gsign >= 1e-2, "G5: SIGN 10-sweep point is not stationary for the true cost (|grad E| = %.3e)", gsign);
    CHECK(fabs(Es[3] + 1.0) <= 2e-3, "G5: HOMOTOPY converges |E - E*| = %.3e <= 2e-3", fabs(Es[3] + 1.0));
    printf("G5: 8Q K=4 k_cuts=3 T=8 plateau (E(theta0) = %.2e): vanilla %.2e, SUB %.2e, SIGN@10 %.6f (gap %.4f, perturbed spread %.1e, |grad E| %.3f), HOMOTOPY %.8f (|E-E*| %.2e); circuits/run SUB %.0f SIGN %.0f HOMOTOPY %.0f\n",
           exact_expect(ref, &c, th0, zz, 1), Ev, Es[1], Es[2], Es[2] + 1.0, sign_pert, gsign, Es[3], fabs(Es[3] + 1.0), q[1], q[2], q[3]);
    printf("G5 disclosure: SIGN@40 sweeps = %.6f -> the 10-sweep gap is a convergence lag, not a fixed-point bias (phi* != Theta* NOT reproduced)\n", Es40);
    rc = g5_block(ref, plan, &H, th0, 3, 10, 1, &Es[0], thb, c.nparams, &nt, NULL);
    CHECK(rc == HYQ_OK && fabs(Es[0] + 1.0) <= 2e-3 && fabs(exact_expect(ref, &c, thb, zz, 1) - Es[0]) <= 1e-12,
          "G5: HOMOTOPY + polish %.8f", Es[0]);
    { /* inner-optimizer coverage: ROTOSOLVE and the compass trust-region ("COBYLA" kind) under HOMOTOPY */
        static const int32_t kinds[2] = {HYQ_CUT_INNER_OPT_ROTOSOLVE, HYQ_CUT_INNER_OPT_COBYLA};
        static const char *kn[2] = {"ROTOSOLVE", "COBYLA (compass)"};
        int ki;
        for (ki = 0; ki < 2; ++ki) {
            hyq_cut_options co;
            hyq_cut_block_opt_options bo;
            hyq_alg *a;
            hyq_report rp;
            hyq_cost tt;
            hyq_cut_options_init(&co);
            hyq_cut_block_opt_options_init(&bo);
            bo.inner_opt_kind = kinds[ki]; bo.max_sweeps = 10; bo.inner_steps = 6; bo.ftol = 0.0;
            a = hyq_cut_block_vqe_new(plan, &H, th0, &co, &bo);
            rc = a ? hyq_run(a, ref, NULL, &tt) : HYQ_E_ARG;
            if (rc == HYQ_OK) rc = a->report(a->self, &rp);
            CHECK(rc == HYQ_OK && fabs(exact_expect(ref, &c, rp.values + 1, zz, 1) - rp.values[0]) <= 1e-12 && rp.values[0] < -0.5,
                  "G5 inner %s under HOMOTOPY: rc=%d E=%.8f == true <H>", kn[ki], rc, rc == HYQ_OK ? rp.values[0] : NAN);
            if (rc == HYQ_OK) printf("G5 inner %s (HOMOTOPY, 10 sweeps + polish): E = %.8f\n", kn[ki], rp.values[0]);
            if (a) a->destroy(a->self);
        }
    }
    hyq_cut_plan_destroy(plan);
    { /* class (b): coefficient-only RZZ(phi) bridge -> same quantum work as frozen phi */
        double Eb, Ef, ib, iff, thf[64];
        hyq_cut_plan *pf = NULL;
        hyq_circuit cf;
        cb_t *cbf = (cb_t *)calloc(1, sizeof(cb_t));
        rec_init(&rec, ref);
        g5_circuit(cb, 1); c = cb_circ(cb, 8); g5_theta0(cb, th0, 1);
        g5_circuit(cbf, 2); cf = cb_circ(cbf, 8); g5_theta0(cbf, thf, 2);
        hyq_cut_plan_new(&c, 4, G5_QB, &plan);
        hyq_cut_plan_new(&cf, 4, G5_QB, &pf);
        rc = g5_block(&rec.base, plan, &H, th0, 3, 10, 0, &Eb, thb, c.nparams, &nt, NULL);
        ib = (double)rec.items;
        rec_reset(&rec);
        rc |= g5_block(&rec.base, pf, &H, thf, 3, 10, 0, &Ef, thf, cf.nparams, &nt, NULL);
        iff = (double)rec.items;
        CHECK(rc == HYQ_OK && ib == iff, "G5 class (b): free coefficient-only phi costs 0 extra quantum items (%.0f vs %.0f frozen)", ib, iff);
        CHECK(fabs(thb[8] - 0.4) > 1e-3 && fabs(exact_expect(ref, &c, thb, zz, 1) - Eb) <= 1e-12, "G5 class (b): phi moved (0.4 -> %.6f) and E == true <H> (%.8f)", thb[8], Eb);
        printf("G5 class (b): RZZ(phi) bridge, phi 0.4 -> %.6f classically; backend items %.0f == %.0f with phi frozen; E %.8f (frozen %.8f)\n", thb[8], ib, iff, Eb, Ef);
        hyq_cut_plan_destroy(plan); hyq_cut_plan_destroy(pf);
        free(cbf);
    }
    { /* class (c): tied parameter across blocks 0 and 1 -> caches invalidated, reported E == true energy at every stop */
        int pol, ok = 1;
        double Et;
        g5_circuit(cb, 3); c = cb_circ(cb, 8); g5_theta0(cb, th0, 3);
        hyq_cut_plan_new(&c, 4, G5_QB, &plan);
        for (pol = 0; pol < 2; ++pol)
            for (k = 4; k <= 10; k += 3) {
                rc = g5_block(ref, plan, &H, th0, 3, k, pol, &Et, thb, c.nparams, &nt, NULL);
                if (rc != HYQ_OK || fabs(exact_expect(ref, &c, thb, zz, 1) - Et) > 1e-12) ok = 0;
            }
        CHECK(ok, "G5 class (c): tied parameter (blocks 0, 1) -> reported E == true <H>(theta) after 4/7/10 sweeps, polish 0/1");
        CHECK(fabs(thb[c.nparams - 1] - th0[c.nparams - 1]) > 1e-6, "G5 class (c): tied parameter moved (%.6f)", thb[c.nparams - 1]);
        printf("G5 class (c): tied RY(q1)=RY(q3) parameter, final E %.8f matches statevector at theta to 1e-12 (6 stops)\n", Et);
        hyq_cut_plan_destroy(plan);
    }
    free(cb);
    ref->destroy(ref->self);
}

/* ================================================================== G8 */
static double rel(double a, double b, double scale) { return fabs(a - b) / scale; }

static void test_g8_scale(void) {
    double h[25], hs[25], E0, Es, l0[5], ls[5], worst = 0.0;
    double Gre[64], Gim[64], Gsr[64], Gsi[64], At[64], Br[64], Bi[64];
    hyq__cu_spec s0, ss;
    static const double alpha[2] = {1e-250, 1e250};
    int a, i, j, m, rc0, rc1, ok = 1;
    for (i = 0; i < 5; ++i) for (j = 0; j <= i; ++j) h[i * 5 + j] = h[j * 5 + i] = 2.0 * runif() - 1.0;
    rc0 = hyq_forge_solve_lambdas_jacobi(5, h, &E0, l0);
    for (i = 0; i < 64; ++i) { Br[i] = 2.0 * runif() - 1.0; Bi[i] = 2.0 * runif() - 1.0; }
    for (i = 0; i < 8; ++i) for (j = 0; j < 8; ++j) { /* G = B B^dag (8 x 8 PSD), Atil = random symmetric +-1/0 pattern */
        double re = 0.0, im = 0.0;
        for (m = 0; m < 8; ++m) { re += Br[i * 8 + m] * Br[j * 8 + m] + Bi[i * 8 + m] * Bi[j * 8 + m]; im += Bi[i * 8 + m] * Br[j * 8 + m] - Br[i * 8 + m] * Bi[j * 8 + m]; }
        Gre[i * 8 + j] = re; Gim[i * 8 + j] = im;
        if (j <= i) At[i * 8 + j] = At[j * 8 + i] = (double)(rint_(3) - 1);
    }
    rc1 = hyq__cu_psd_spectrum(8, Gre, Gim, At, 1, &s0, NULL, NULL);
    CHECK(rc0 == HYQ_OK && rc1 == HYQ_OK, "G8 scale: base solves");
    for (a = 0; a < 2; ++a) {
        const double al = alpha[a], sc0 = fabs(s0.max_eig) > fabs(s0.min_eig) ? fabs(s0.max_eig) : fabs(s0.min_eig);
        double e;
        for (i = 0; i < 25; ++i) hs[i] = h[i] * al;
        if (hyq_forge_solve_lambdas_jacobi(5, hs, &Es, ls) != HYQ_OK) ok = 0;
        e = rel(Es / al, E0, fabs(E0)); if (e > worst) worst = e;
        for (i = 0; i < 5; ++i) { e = fabs(ls[i] - l0[i]); if (e > worst) worst = e; }
        for (i = 0; i < 64; ++i) { Gsr[i] = Gre[i] * al; Gsi[i] = Gim[i] * al; }
        if (hyq__cu_psd_spectrum(8, Gsr, Gsi, At, 1, &ss, NULL, NULL) != HYQ_OK) ok = 0;
        e = rel(ss.min_eig / al, s0.min_eig, sc0); if (e > worst) worst = e;
        e = rel(ss.max_eig / al, s0.max_eig, sc0); if (e > worst) worst = e;
        e = rel(ss.trace / al, s0.trace, sc0); if (e > worst) worst = e;
        e = rel(ss.gram_min / al, s0.gram_min, s0.gram_max); if (e > worst) worst = e;
    }
    CHECK(ok && worst <= 1e-11, "G8 scale: Jacobi lambdas / energy and T x T PSD spectrum invariant under 1e+-250 (worst rel %.3e)", worst);
    { /* end-to-end: observable and Hamiltonian rescaling through the public evaluators */
        hyq_backend *ref = hyq_ref_statevector_new(3);
        static const int32_t qb[4] = {0, 0, 1, 1};
        static const uint64_t bits[2] = {0x1, 0x2};
        cb_t *cb = (cb_t *)calloc(1, sizeof(cb_t));
        hyq_circuit c, U;
        hyq_cut_plan *plan = NULL;
        hyq_pauli t[6], ts[6], tf[8], tfs[8];
        hyq_observable O = {6, t}, Os = {6, ts}, F = {8, tf}, Fs = {8, tfs};
        hyq_cut_options co;
        hyq_cut_eval_result r0, r1;
        hyq_forge_options fo;
        hyq_forge_eval_result f0, f1;
        hyq_cut_psd_report p0;
        double th[64], w2 = 0.0;
        rand_cut_circuit(cb, 4, qb, 2, HYQ_CZ, 2);
        c = cb_circ(cb, 4);
        rand_theta(th, c.nparams);
        rand_obs(t, 6, 4);
        hyq_cut_plan_new(&c, 2, qb, &plan);
        hyq_cut_options_init(&co);
        hyq_forge_options_init(&fo);
        hyq_cut_eval_observable(plan, &O, th, ref, &co, &r0);
        real_u(cb); U = cb_circ(cb, 4);
        forge_obs(tf, 8);
        hyq_forge_eval_energy(&U, NULL, th, NULL, bits, NULL, 2, &F, ref, &fo, &f0, NULL, NULL);
        co.model = HYQ_CUT_MODEL_SPM_CROSS;
        hyq_cut_check_trace_psd(plan, th, ref, &co, 0.0, &p0);
        co.model = HYQ_CUT_MODEL_CPM;
        for (a = 0; a < 2; ++a) {
            for (i = 0; i < 6; ++i) { ts[i] = t[i]; ts[i].coeff *= alpha[a]; }
            for (i = 0; i < 8; ++i) { tfs[i] = tf[i]; tfs[i].coeff *= alpha[a]; }
            rc0 = hyq_cut_eval_observable(plan, &Os, th, ref, &co, &r1);
            rc1 = hyq_forge_eval_energy(&U, NULL, th, NULL, bits, NULL, 2, &Fs, ref, &fo, &f1, NULL, NULL);
            CHECK(rc0 == HYQ_OK && rel(r1.value / alpha[a], r0.value, fabs(r0.value) + 1e-300) <= 1e-11, "G8 scale: cut <O> x %.0e (rel %.3e)", alpha[a], rel(r1.value / alpha[a], r0.value, fabs(r0.value)));
            CHECK(rc1 == HYQ_OK && rel(f1.energy / alpha[a], f0.energy, fabs(f0.energy)) <= 1e-11, "G8 scale: forged JACOBI E x %.0e (rel %.3e)", alpha[a], rel(f1.energy / alpha[a], f0.energy, fabs(f0.energy)));
            if (rc0 == HYQ_OK && rel(r1.value / alpha[a], r0.value, fabs(r0.value)) > w2) w2 = rel(r1.value / alpha[a], r0.value, fabs(r0.value));
            if (rc1 == HYQ_OK && rel(f1.energy / alpha[a], f0.energy, fabs(f0.energy)) > w2) w2 = rel(f1.energy / alpha[a], f0.energy, fabs(f0.energy));
        }
        printf("G8 scale: Jacobi / PSD spectrum worst rel %.2e; cut <O> & forged JACOBI E under 1e+-250 worst rel %.2e\n", worst, w2);
        hyq_cut_plan_destroy(plan);
        free(cb);
        ref->destroy(ref->self);
    }
}

/* hostile reply wrapper */
typedef struct {
    hyq_backend base;
    hyq_backend *inner;
    int mode;
    hyq_reply rep;
    hyq_result res[2048];
    double mean[2048 * 8];
} host_t;
static int host_run(void *self, const hyq_request *req, const hyq_reply **out) {
    host_t *h = (host_t *)self;
    const hyq_reply *ir = NULL;
    int rc = h->inner->run(h->inner->self, req, &ir);
    if (rc < 0) return rc;
    if (ir->nitems > 2048) return HYQ_E_BACKEND;
    h->rep = *ir;
    memcpy(h->res, ir->results, ir->nitems * sizeof(hyq_result));
    h->rep.results = h->res;
    if (ir->nitems && req->items[0].kind == HYQ_AVERAGES && req->items[0].nobs <= 8 && ir->results[0].mean) {
        memcpy(h->mean, ir->results[0].mean, req->items[0].nobs * sizeof(double));
        h->res[0].mean = h->mean;
    }
    switch (h->mode) {
    case 1: h->rep.nitems--; break;
    case 2: h->rep.request_id++; break;
    case 3: h->mean[0] = NAN; break;
    case 4: h->res[0].status = HYQ_E_BACKEND; break;
    case 5: *out = NULL; return HYQ_OK;
    case 6: h->res[0].mean = NULL; break;
    case 7: h->rep.cost.seconds = -1.0; break;
    case 8: h->mean[0] = 7.0; break; /* |<P>| > 1 */
    default: break;
    }
    *out = &h->rep;
    return HYQ_OK;
}
static const char *host_error(void *self) { (void)self; return "hostile"; }
static void host_destroy(void *self) { (void)self; }

static void test_g8_traps(void) {
    hyq_backend *ref = hyq_ref_statevector_new(4);
    static const int32_t qb[4] = {0, 0, 1, 1}, qbad1[4] = {0, 0, 2, 2}, qbad2[4] = {0, 0, 0, 0}, qbad3[4] = {0, -1, 1, 1};
    static const uint64_t bits[2] = {0x1, 0x2};
    cb_t *cb = (cb_t *)calloc(1, sizeof(cb_t));
    host_t *h = (host_t *)calloc(1, sizeof(host_t));
    hyq_circuit c, U;
    hyq_cut_plan *plan = NULL, *bad = NULL;
    hyq_pauli t[4], tb[1] = {{1ULL << 4, 0, 1.0}};
    hyq_observable O = {4, t}, Ob = {1, tb};
    hyq_cut_options co;
    hyq_cut_eval_result r;
    hyq_forge_options fo;
    hyq_forge_eval_result fr;
    hyq_cut_block_opt_options bo;
    hyq_owned_circuit *sub = NULL;
    double th[64], thn[64];
    int m, rc, ok;
    rand_cut_circuit(cb, 4, qb, 2, HYQ_CZ, 2);
    c = cb_circ(cb, 4);
    rand_theta(th, c.nparams);
    memcpy(thn, th, sizeof(th)); thn[0] = NAN;
    rand_obs(t, 4, 4);
    CHECK(hyq_cut_plan_new(&c, 2, qb, &plan) == HYQ_OK, "plan");
    CHECK(hyq_cut_plan_new(&c, 2, qbad1, &bad) == HYQ_E_ARG && !bad, "G8 trap: qubit_block >= nblocks -> HYQ_E_ARG");
    CHECK(hyq_cut_plan_new(&c, 2, qbad2, &bad) == HYQ_E_ARG && !bad, "G8 trap: empty block -> HYQ_E_ARG");
    CHECK(hyq_cut_plan_new(&c, 2, qbad3, &bad) == HYQ_E_ARG && !bad, "G8 trap: negative block -> HYQ_E_ARG");
    CHECK(hyq_cut_plan_new(&c, 1, qb, &bad) == HYQ_E_ARG && !bad, "G8 trap: nblocks == 1 -> HYQ_E_ARG");
    CHECK(hyq_cut_plan_subcircuit_new(plan, 2, 0, 0, HYQ_PRIM_BODY_ONLY, &sub) == HYQ_E_ARG && !sub, "G8 trap: subcircuit block out of range");
    CHECK(hyq_cut_plan_subcircuit_new(plan, 0, 1u << 20, 0, HYQ_PRIM_BODY_ONLY, &sub) == HYQ_E_ARG && !sub, "G8 trap: subcircuit branch out of range");
    hyq_cut_options_init(&co);
    co.reserved = 1;
    CHECK(hyq_cut_eval_observable(plan, &O, th, ref, &co, &r) == HYQ_E_ARG, "G8 trap: cut options reserved != 0 -> HYQ_E_ARG");
    hyq_cut_options_init(&co); co.struct_size = 72;
    CHECK(hyq_cut_eval_observable(plan, &O, th, ref, &co, &r) == HYQ_E_ARG, "G8 trap: cut options struct_size mismatch");
    hyq_cut_options_init(&co); co.fold = 2;
    CHECK(hyq_cut_eval_observable(plan, &O, th, ref, &co, &r) == HYQ_E_ARG, "G8 trap: even fold");
    hyq_cut_options_init(&co); co.model = 9;
    CHECK(hyq_cut_eval_observable(plan, &O, th, ref, &co, &r) == HYQ_E_ARG, "G8 trap: bad model");
    hyq_cut_options_init(&co); co.model = HYQ_CUT_MODEL_SPM_CUSTOM;
    CHECK(hyq_cut_eval_observable(plan, &O, th, ref, &co, &r) == HYQ_E_ARG, "G8 trap: SPM_CUSTOM with 0 pairs");
    hyq_cut_options_init(&co);
    CHECK(hyq_cut_eval_observable(plan, &Ob, th, ref, &co, &r) == HYQ_E_ARG, "G8 trap: Pauli bit >= n -> HYQ_E_ARG (never masked)");
    CHECK(hyq_cut_eval_observable(plan, &O, thn, ref, &co, &r) == HYQ_E_NUMERIC, "G8 trap: NaN theta -> HYQ_E_NUMERIC (Trap #48)");
    { /* Trap #48: finite theta whose bound angle scale * theta overflows */
        cb_t *co2 = (cb_t *)calloc(1, sizeof(cb_t));
        hyq_circuit c2;
        hyq_cut_plan *p2 = NULL;
        double big[1] = {9e307};
        hyq_op *o;
        o = cb_push(co2, HYQ_RX, 0, -1); o->a[0].param = 0; o->a[0].scale = 2.0; co2->np = 1;
        cb_push(co2, HYQ_CZ, 1, 2);
        c2 = cb_circ(co2, 4);
        hyq_cut_plan_new(&c2, 2, qb, &p2);
        CHECK(hyq_cut_eval_observable(p2, &O, big, ref, &co, &r) == HYQ_E_NUMERIC, "G8 trap: 2 * 9e307 bound-angle overflow -> HYQ_E_NUMERIC (Trap #48)");
        hyq_cut_plan_destroy(p2);
        free(co2);
    }
    CHECK(hyq_cut_eval_observable(plan, &O, NULL, ref, &co, &r) == HYQ_E_ARG, "G8 trap: NULL theta with nparams > 0");
    CHECK(hyq_cut_eval_matrix_element(plan, th, plan, thn, &O, ref, &co, &r) == HYQ_E_NUMERIC, "G8 trap: NaN theta_b -> HYQ_E_NUMERIC");
    co.norm_mode = HYQ_CUT_NORM_TRACE;
    CHECK(hyq_cut_eval_matrix_element(plan, th, plan, th, &O, ref, &co, &r) == HYQ_E_UNSUPPORTED, "G8 trap: matrix element NORM_TRACE -> HYQ_E_UNSUPPORTED");
    hyq_cut_block_opt_options_init(&bo); bo.max_sweeps = 0;
    CHECK(hyq_cut_block_vqe_new(plan, &O, th, NULL, &bo) == NULL, "G8 trap: block opt max_sweeps 0 -> NULL");
    hyq_cut_block_opt_options_init(&bo); bo.homotopy_t_start = 1.5;
    CHECK(hyq_cut_block_vqe_new(plan, &O, th, NULL, &bo) == NULL, "G8 trap: homotopy_t_start > 1 -> NULL");
    hyq_cut_block_opt_options_init(&bo); bo.inner_lr = NAN;
    CHECK(hyq_cut_block_vqe_new(plan, &O, th, NULL, &bo) == NULL, "G8 trap: NaN inner_lr -> NULL");
    CHECK(hyq_cut_block_vqe_new(plan, &O, thn, NULL, NULL) == NULL, "G8 trap: NaN theta0 -> NULL");
    real_u(cb); U = cb_circ(cb, 4);
    {
        hyq_pauli tf[2] = {{0x11, 0x0, 1.0}, {0x0, 0x100, 1.0}};
        hyq_observable F = {1, tf}, Fb = {2, tf};
        double lz[2] = {0.0, 0.0}, lnan[2] = {NAN, 1.0};
        hyq_forge_options_init(&fo);
        CHECK(hyq_forge_eval_energy(&U, NULL, thn, NULL, bits, NULL, 2, &F, ref, &fo, &fr, NULL, NULL) == HYQ_E_NUMERIC, "G8 trap: forge NaN theta -> HYQ_E_NUMERIC");
        CHECK(hyq_forge_eval_energy(&U, NULL, th, NULL, bits, NULL, 2, &Fb, ref, &fo, &fr, NULL, NULL) == HYQ_E_ARG, "G8 trap: forge Pauli bit >= 2N");
        fo.lambda_mode = HYQ_FORGE_LAMBDA_FIXED; fo.fixed_lambdas = lz;
        CHECK(hyq_forge_eval_energy(&U, NULL, th, NULL, bits, NULL, 2, &F, ref, &fo, &fr, NULL, NULL) == HYQ_E_ARG, "G8 trap: zero-norm fixed lambdas");
        fo.fixed_lambdas = lnan;
        CHECK(hyq_forge_eval_energy(&U, NULL, th, NULL, bits, NULL, 2, &F, ref, &fo, &fr, NULL, NULL) == HYQ_E_ARG, "G8 trap: NaN fixed lambdas");
        fo.fixed_lambdas = NULL;
        CHECK(hyq_forge_eval_energy(&U, NULL, th, NULL, bits, NULL, 2, &F, ref, &fo, &fr, NULL, NULL) == HYQ_E_ARG, "G8 trap: FIXED with NULL lambdas");
        hyq_forge_options_init(&fo); fo.max_product_hamming = 0;
        CHECK(hyq_forge_eval_energy(&U, NULL, th, NULL, bits, NULL, 2, &F, ref, &fo, &fr, NULL, NULL) == HYQ_E_ARG, "G8 trap: max_product_hamming 0");
        hyq_forge_options_init(&fo); fo.struct_size = 64;
        CHECK(hyq_forge_eval_energy(&U, NULL, th, NULL, bits, NULL, 2, &F, ref, &fo, &fr, NULL, NULL) == HYQ_E_ARG, "G8 trap: forge struct_size mismatch");
        hyq_forge_options_init(&fo);
        { static const uint64_t bbig[2] = {0x1, 0x10}; CHECK(hyq_forge_eval_energy(&U, NULL, th, NULL, bbig, NULL, 2, &F, ref, &fo, &fr, NULL, NULL) == HYQ_E_ARG, "G8 trap: bitstring bit >= N"); }
        /* hostile replies */
        h->base.abi = HYQ_ABI; h->base.self = h; h->base.run = host_run; h->base.error = host_error; h->base.destroy = host_destroy; h->base.quote = NULL;
        h->inner = ref;
        ok = 1;
        for (m = 1; m <= 7; ++m) {
            h->mode = m;
            hyq_cut_options_init(&co);
            rc = hyq_cut_eval_observable(plan, &O, th, &h->base, &co, &r);
            if (rc >= 0) { ok = 0; NOTE("hostile mode %d accepted by cut eval", m); }
            rc = hyq_forge_eval_energy(&U, NULL, th, NULL, bits, NULL, 2, &F, &h->base, &fo, &fr, NULL, NULL);
            if (rc >= 0) { ok = 0; NOTE("hostile mode %d accepted by forge eval", m); }
        }
        CHECK(ok, "G8 hostile: short reply, wrong request_id, NaN mean, item status < 0, NULL reply, NULL mean, negative seconds all rejected by cut and forge evaluators");
        h->mode = 8;
        rc = hyq_cut_eval_observable(plan, &O, th, &h->base, &co, &r);
        NOTE("|<P>| = 7 reply: cut eval rc=%d (accepted by design: mitigated backends may exceed |1|, same as the rest of alg/)", rc);
        h->mode = 0;
        rc = hyq_cut_eval_observable(plan, &O, th, &h->base, &co, &r);
        CHECK(rc == HYQ_OK, "G8 hostile: pass-through wrapper accepted");
    }
    hyq_cut_plan_destroy(plan);
    free(cb); free(h);
    ref->destroy(ref->self);
}

static size_t brute_cuts(const hyq_circuit *c, int32_t K, int32_t maxb, int32_t *best) {
    int32_t a[8], q;
    size_t bestc = (size_t)-1, idx, tot = 1;
    for (q = 0; q < c->nqubits; ++q) tot *= (size_t)K;
    for (idx = 0; idx < tot; ++idx) {
        size_t v = idx, cost = 0, o;
        int32_t sz[8] = {0};
        int okp = 1;
        for (q = 0; q < c->nqubits; ++q) { a[q] = (int32_t)(v % (size_t)K); v /= (size_t)K; sz[a[q]]++; }
        for (q = 0; q < K; ++q) if (sz[q] == 0 || sz[q] > maxb) okp = 0;
        if (!okp) continue;
        for (o = 0; o < c->nops; ++o) {
            const hyq_op *op = &c->ops[o];
            uint64_t sup = op->gate == HYQ_PAULI_ROT ? (op->x | op->z) : ((1ULL << op->q[0]) | (is_2q(op) ? (1ULL << op->q[1]) : 0));
            int32_t b0 = -1, multi = 0;
            for (q = 0; q < c->nqubits; ++q) if (sup & (1ULL << q)) { if (b0 < 0) b0 = a[q]; else if (a[q] != b0) multi = 1; }
            if (multi) cost += op->gate == HYQ_SWAP ? 2 : 1;
        }
        if (cost < bestc) { bestc = cost; if (best) memcpy(best, a, sizeof(int32_t) * (size_t)c->nqubits); }
    }
    return bestc;
}

static void test_g8_partition(void) {
    cb_t *cb = (cb_t *)calloc(1, sizeof(cb_t));
    hyq_circuit c;
    int32_t qb[64], it, ok = 1, K, nopt = 0;
    size_t nc;
    hyq_cut_plan *plan = NULL;
    hyq_cut_plan_info info;
    for (it = 0; it < 40; ++it) {
        int32_t n = 4 + rint_(3), g;
        K = 2 + rint_(2);
        cb->n = 0; cb->np = 0;
        for (g = 0; g < 10; ++g) {
            int32_t q0 = rint_(n), q1 = rint_(n - 1);
            if (q1 >= q0) ++q1;
            if (g % 4 == 3) cb_push(cb, HYQ_SWAP, q0, q1); else if (g % 4 == 2) cb_rot(cb, HYQ_RZZ, q0, q1); else cb_push(cb, HYQ_CX, q0, q1);
            if (g % 3 == 0) cb_prot(cb, (1ULL << q0) | (1ULL << ((q0 + 2) % n)), 1ULL << q0, 1);
        }
        c = cb_circ(cb, n);
        {
            const int32_t maxb = (n + K - 1) / K + 1;
            const size_t bc = brute_cuts(&c, K, maxb, NULL);
            int rc = hyq_cut_auto_partition(&c, K, maxb, qb, &nc);
            size_t raw = 0, o, nops_cut = 0;
            for (o = 0; o < c.nops; ++o) {
                const hyq_op *op = &c.ops[o];
                const uint64_t sup = op->gate == HYQ_PAULI_ROT ? (op->x | op->z) : ((1ULL << op->q[0]) | (is_2q(op) ? (1ULL << op->q[1]) : 0));
                int32_t b0 = -1, mu = 0, q;
                for (q = 0; q < n; ++q) if (sup & (1ULL << q)) { if (b0 < 0) b0 = qb[q]; else if (qb[q] != b0) mu = 1; }
                if (mu) { raw += op->gate == HYQ_SWAP ? 2 : 1; ++nops_cut; }
            }
            if (rc != HYQ_OK || raw != bc || nc != nops_cut || qb[0] != 0) {
                ok = 0; NOTE("auto_partition n=%d K=%d rc=%d cost %lu brute %lu ncut_ops %lu/%lu", n, K, rc, (unsigned long)raw, (unsigned long)bc, (unsigned long)nc, (unsigned long)nops_cut);
                continue;
            }
            ++nopt;
            if (hyq_cut_plan_new(&c, K, qb, &plan) != HYQ_OK) { ok = 0; continue; }
            hyq_cut_plan_inspect(plan, &info, NULL, NULL);
            if (info.max_block_qubits > maxb) ok = 0;
            hyq_cut_plan_destroy(plan);
        }
    }
    CHECK(ok, "G8: auto_partition attains the brute-force min integer sum log2(S_g) on 40 random 4..6Q circuits (K = 2, 3), ncut_ops exact");
    cb->n = 0; cb->np = 0;
    for (it = 0; it < 29; ++it) cb_push(cb, HYQ_CX, it, it + 1);
    c = cb_circ(cb, 30);
    CHECK(hyq_cut_auto_partition(&c, 4, 10, qb, &nc) == HYQ_E_UNSUPPORTED, "G8: S(30, 4) > 2^20 -> HYQ_E_UNSUPPORTED");
    CHECK(hyq_cut_auto_partition(&c, 4, 7, qb, &nc) == HYQ_E_ARG, "G8: K * max_block_qubits < n -> HYQ_E_ARG");
    printf("G8: auto_partition optimal on %d/40 random circuits vs brute force (SWAP = 2); S(30,4) refused\n", nopt);
    free(cb);
}

static void test_g8_cut_vqe(void) {
    hyq_backend *ref = hyq_ref_statevector_new(8);
    static const int32_t qb[4] = {0, 0, 1, 1};
    cb_t *cb = (cb_t *)calloc(1, sizeof(cb_t));
    hyq_circuit c;
    hyq_cut_plan *plan = NULL;
    hyq_pauli t[1] = {{0, 0xF, -1.0}};
    hyq_observable H = {1, t};
    hyq_spsa_options so;
    hyq_opt *opt;
    hyq_alg *alg;
    hyq_report rep;
    hyq_cost tot;
    double th0[8];
    int32_t q, rc;
    for (q = 0; q < 4; ++q) cb_rot(cb, HYQ_RY, q, -1);
    cb_push(cb, HYQ_CZ, 0, 1); cb_push(cb, HYQ_CZ, 1, 2); cb_push(cb, HYQ_CZ, 2, 3);
    for (q = 0; q < 4; ++q) cb_rot(cb, HYQ_RY, q, -1);
    c = cb_circ(cb, 4);
    for (q = 0; q < 8; ++q) th0[q] = 0.6;
    hyq_cut_plan_new(&c, 2, qb, &plan);
    hyq_spsa_options_init(&so); so.max_evals = 300; so.seed = 3;
    opt = hyq_spsa_new(8, th0, &so);
    alg = hyq_cut_vqe_new(plan, &H, opt, NULL);
    CHECK(alg != NULL, "cut_vqe_new");
    rc = hyq_run(alg, ref, NULL, &tot);
    if (rc == HYQ_OK) rc = alg->report(alg->self, &rep);
    CHECK(rc == HYQ_OK && rep.nvalues == 9 && rep.values[0] < exact_expect(ref, &c, th0, t, 1) - 0.1 &&
          fabs(exact_expect(ref, &c, rep.values + 1, t, 1) - rep.values[0]) <= 1e-12 && rep.quantum_size == 8,
          "G8: cut_vqe (SPSA) smoke: E %.6f from %.6f, quantum_size %lu", rc == HYQ_OK ? rep.values[0] : NAN, exact_expect(ref, &c, th0, t, 1), rc == HYQ_OK ? (unsigned long)rep.quantum_size : 0ul);
    printf("G8: cut_vqe + SPSA (300 evals): E = %.6f (from %.6f), backend circuits %lu\n", rep.values[0], exact_expect(ref, &c, th0, t, 1), (unsigned long)tot.circuits);
    alg->destroy(alg->self);
    opt->destroy(opt->self);
    hyq_cut_plan_destroy(plan);
    free(cb);
    ref->destroy(ref->self);
}

/* ================================================================== r027a 03_polemos regressions (Carbon BLOCKER-01..03,
   MEDIUM-01..03, NIT-01, NIT-03) */
typedef struct { hyq_backend base; hyq_backend *inner; hyq_cost q; } qb_t;
static int qb_run(void *self, const hyq_request *req, const hyq_reply **out) { qb_t *b = (qb_t *)self; return b->inner->run(b->inner->self, req, out); }
static const char *qb_error(void *self) { qb_t *b = (qb_t *)self; return b->inner->error(b->inner->self); }
static void qb_destroy(void *self) { (void)self; }
static int qb_quote(void *self, const hyq_request *req, hyq_cost *out) { (void)req; *out = ((qb_t *)self)->q; return HYQ_OK; }
static void qb_init(qb_t *b, hyq_backend *inner, int with_quote) {
    memset(b, 0, sizeof(*b));
    b->inner = inner;
    b->base.abi = HYQ_ABI; b->base.self = b; b->base.run = qb_run; b->base.error = qb_error; b->base.destroy = qb_destroy;
    b->base.quote = with_quote ? qb_quote : NULL;
}
typedef struct { hyq_backend base; hyq_backend *inner; uint64_t first[256]; size_t n; } idrec_t;
static int idrec_run(void *self, const hyq_request *req, const hyq_reply **out) {
    idrec_t *r = (idrec_t *)self;
    if (req->nitems && r->n < 256) r->first[r->n++] = req->items[0].circuit->id;
    return r->inner->run(r->inner->self, req, out);
}
static const char *idrec_error(void *self) { idrec_t *r = (idrec_t *)self; return r->inner->error(r->inner->self); }

static void test_audit_mux(void) {
    hyq_backend *b0 = hyq_ref_statevector_new(3), *same[2], *mux, *nar;
    hyq_op ox, x9[9];
    hyq_circuit c0, c1, c9;
    hyq_pauli zt = {0, 1, 1.0};
    hyq_observable Z = {1, &zt};
    hyq_item it[2];
    hyq_request rq;
    hyq_cost qc;
    const hyq_reply *rp = NULL;
    int32_t mq[2] = {1, 1}, q, r;
    qb_t qa, qbb;
    hyq_backend *pair[2];
    int rc;
    memset(&ox, 0, sizeof(ox)); ox.gate = HYQ_X; ox.q[0] = 0; ox.q[1] = -1;
    for (r = 0; r < 3; ++r) ox.a[r].param = -1;
    for (q = 0; q < 9; ++q) { x9[q] = ox; x9[q].q[0] = q; }
    c0.id = 1001; c0.nqubits = 1; c0.nparams = 0; c0.nops = 0; c0.ops = &ox;
    c1 = c0; c1.id = 1002; c1.nops = 1;
    c9.id = 1009; c9.nqubits = 9; c9.nparams = 0; c9.nops = 9; c9.ops = x9;
    same[0] = same[1] = b0;
    mux = hyq_cut_mux_backend_new(same, 2, NULL, HYQ_CUT_MUX_BODY_ROUND_ROBIN);
    memset(it, 0, sizeof(it));
    it[0].circuit = &c0; it[0].kind = HYQ_AVERAGES; it[0].fold = 1; it[0].nobs = 1; it[0].obs = &Z;
    it[1] = it[0]; it[1].circuit = &c1;
    rq.id = 5; rq.nitems = 2; rq.items = it;
    rc = mux->run(mux->self, &rq, &rp);
    CHECK(rc == HYQ_OK && rp && rp->results[0].mean[0] == 1.0 && rp->results[1].mean[0] == -1.0,
          "BLOCKER-01: aliased {b0, b0} keeps item 0 <Z> = +1 (rc %d, got %g / %g)", rc, rc == 0 ? rp->results[0].mean[0] : 0.0,
          rc == 0 ? rp->results[1].mean[0] : 0.0);
    /* slot 1 asks a 9-qubit EXACT_STATE: the shared simulator grows (reallocs) its scratch after slot 0 ran */
    it[1].circuit = &c9; it[1].kind = HYQ_EXACT_STATE; it[1].nobs = 0; it[1].obs = NULL;
    rq.id = 6;
    rc = mux->run(mux->self, &rq, &rp);
    CHECK(rc == HYQ_OK && rp->results[0].mean[0] == 1.0 && rp->results[1].state && rp->results[1].state[2 * 511] == 1.0,
          "BLOCKER-01: no use-after-free across a shared-simulator realloc (rc %d)", rc);
    mux->destroy(mux->self);
    /* MEDIUM-01: over-width item -> HYQ_E_UNSUPPORTED from run and quote, 0 inner runs */
    nar = hyq_cut_mux_backend_new(same, 2, mq, HYQ_CUT_MUX_BODY_TIGHTEST_FIT);
    it[1].kind = HYQ_AVERAGES; it[1].nobs = 1; it[1].obs = &Z;
    rq.id = 7;
    CHECK(nar->run(nar->self, &rq, &rp) == HYQ_E_UNSUPPORTED && nar->quote(nar->self, &rq, &qc) == HYQ_E_UNSUPPORTED,
          "MEDIUM-01: mux over-width item -> HYQ_E_UNSUPPORTED");
    nar->destroy(nar->self);
    /* MEDIUM-02: checked quote sums, negative / non-finite inner seconds */
    it[1].circuit = &c1; it[0].shots = 10; it[1].shots = 10;
    qb_init(&qa, b0, 1); qb_init(&qbb, b0, 1);
    pair[0] = &qa.base; pair[1] = &qbb.base;
    mux = hyq_cut_mux_backend_new(pair, 2, NULL, HYQ_CUT_MUX_BODY_ROUND_ROBIN);
    qa.q.circuits = 1; qa.q.shots = UINT64_MAX - 10; qbb.q.circuits = 1; qbb.q.shots = 100;
    CHECK(mux->quote(mux->self, &rq, &qc) == HYQ_E_ARG, "MEDIUM-02: summed quote overflow refused (not saturated)");
    qa.q.shots = 10; qa.q.seconds = -5.0; qbb.q.seconds = 12.0;
    CHECK(mux->quote(mux->self, &rq, &qc) == HYQ_E_BACKEND, "MEDIUM-02: negative inner quote seconds refused");
    qa.q.seconds = NAN;
    CHECK(mux->quote(mux->self, &rq, &qc) == HYQ_E_BACKEND, "MEDIUM-02: NaN inner quote seconds refused");
    qa.q.seconds = 1.0;
    CHECK(mux->quote(mux->self, &rq, &qc) == HYQ_OK && qc.shots == 110 && qc.seconds == 13.0, "MEDIUM-02: valid quote sum");
    mux->destroy(mux->self);
    qb_init(&qa, b0, 0);
    pair[0] = &qa.base;
    mux = hyq_cut_mux_backend_new(pair, 1, NULL, HYQ_CUT_MUX_BODY_ROUND_ROBIN);
    it[0].shots = UINT64_MAX - 1; it[1].shots = 5;
    CHECK(mux->quote(mux->self, &rq, &qc) == HYQ_E_ARG, "MEDIUM-02: no-quote fallback shot overflow refused");
    mux->destroy(mux->self);
    b0->destroy(b0->self);
    printf("audit mux: aliased / shared-simulator slots deep-copied, over-width E_UNSUPPORTED, checked quotes\n");
}

static void test_audit_trap48(void) {
    hyq_backend *ref = hyq_ref_statevector_new(48);
    cb_t cb;
    hyq_circuit U, c;
    hyq_pauli ht[2] = {{0, 1, 1.0}, {0, 3, 0.5}};
    hyq_observable H = {2, ht};
    hyq_forge_options fo;
    hyq_forge_eval_result fr;
    hyq_spsa_options so;
    hyq_opt *opt;
    hyq_alg *alg;
    hyq_cost tot;
    hyq_report rep;
    hyq_cut_plan *plan = NULL;
    hyq_cut_options co;
    hyq_cut_block_opt_options bo;
    static const uint64_t b1[1] = {0};
    int32_t qb2[2] = {0, 1};
    double th = 9e307, th2[2] = {0.7, 0.7};
    size_t i;
    int rc, ok, pic;
    cb.n = 0; cb.np = 0;
    cb_rot(&cb, HYQ_RY, 0, -1); cb.o[0].a[0].scale = 2.0; /* RY(2 theta): 2 * 9e307 -> +Inf */
    U = cb_circ(&cb, 1);
    for (pic = 0; pic < 3; ++pic) {
        hyq_forge_options_init(&fo);
        if (pic > 0) fo.shots_per_group = 1000;
        if (pic == 2) fo.picture = HYQ_FORGE_PICTURE_HEISENBERG;
        rc = hyq_forge_eval_energy(&U, NULL, &th, NULL, b1, NULL, 1, &H, ref, &fo, &fr, NULL, NULL);
        CHECK(rc == HYQ_E_NUMERIC, "BLOCKER-02: forge_eval_energy RY(2 * 9e307) %s -> E_NUMERIC (rc %d)",
              pic == 0 ? "exact" : (pic == 1 ? "SCHRODINGER shots" : "HEISENBERG shots"), rc);
    }
    hyq_forge_options_init(&fo); fo.shots_per_group = 1000;
    hyq_spsa_options_init(&so); so.max_evals = 6;
    opt = hyq_spsa_new(1, &th, &so);
    alg = hyq_forge_vqe_new(&U, NULL, b1, NULL, 1, &H, opt, &fo);
    rc = alg ? hyq_run(alg, ref, NULL, &tot) : HYQ_E_MEMORY;
    CHECK(rc == HYQ_E_NUMERIC, "BLOCKER-02: forge VQE asking 9e307 -> E_NUMERIC (rc %d)", rc);
    if (alg) alg->destroy(alg->self);
    opt->destroy(opt->self);
    /* block VQE on ||H|| = 1e308 in shot mode, default options (Carbon's reproducer: CX cut, H = -1e308 Z0 Z1,
       theta0 = {0.7, 0.7}, shots 200 -> was rc 0, theta = [nan, -inf]); sweep CZ / CX x SUB / default x 3 Hamiltonians */
    {
        int v, w, strict_rc = 0, bad = 0;
        for (v = 0; v < 4; ++v)
            for (w = 0; w < 3; ++w) {
                hyq_pauli bt[2] = {{0, 3, -1e308}, {0, 1, -1e308}};
                hyq_observable BH = {(size_t)(w == 2 ? 2 : 1), bt};
                if (w == 1) bt[0].z = 1;
                cb.n = 0; cb.np = 0;
                cb_rot(&cb, HYQ_RY, 0, -1); cb_rot(&cb, HYQ_RY, 1, -1); cb_push(&cb, v & 1 ? HYQ_CX : HYQ_CZ, 0, 1);
                c = cb_circ(&cb, 2);
                plan = NULL;
                rc = hyq_cut_plan_new(&c, 2, qb2, &plan);
                hyq_cut_options_init(&co); co.shots_per_group = 200;
                hyq_cut_block_opt_options_init(&bo);
                if (v & 2) bo.surrogate_kind = HYQ_CUT_SURROGATE_SUB;
                alg = rc == HYQ_OK ? hyq_cut_block_vqe_new(plan, &BH, th2, &co, &bo) : NULL;
                rc = alg ? hyq_run(alg, ref, NULL, &tot) : HYQ_E_MEMORY;
                ok = 1;
                if (rc == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK) for (i = 0; i < rep.nvalues; ++i) if (!isfinite(rep.values[i])) ok = 0;
                if (!((rc == HYQ_E_NUMERIC) || (rc == HYQ_OK && ok))) ++bad;
                if (v == 1 && w == 0) strict_rc = rc;
                if (alg) alg->destroy(alg->self);
                hyq_cut_plan_destroy(plan);
            }
        CHECK(strict_rc == HYQ_E_NUMERIC, "BLOCKER-02: Carbon's block VQE reproducer -> E_NUMERIC (rc %d)", strict_rc);
        CHECK(bad == 0, "BLOCKER-02: block VQE ||H|| = 1e308 sweep: %d of 12 returned OK with a non-finite report", bad);
    }
    ref->destroy(ref->self);
    printf("audit Trap #48: bound-angle overflow -> HYQ_E_NUMERIC in forging (exact / shots / Heisenberg / VQE) and block VQE\n");
}

static void test_audit_psd(void) {
    hyq_backend *ref = hyq_ref_statevector_new(77);
    static const int32_t qb[4] = {0, 0, 1, 1};
    cb_t cb;
    hyq_circuit c;
    hyq_cut_plan *plan = NULL;
    hyq_cut_options o;
    hyq_cut_psd_report pr;
    double th[256];
    int k, s, viol, rc, bad = 0;
    for (k = 1; k <= 3; ++k) {
        rand_cut_circuit(&cb, 4, qb, 2, HYQ_CX, k);
        c = cb_circ(&cb, 4);
        rand_theta(th, cb.np);
        if (hyq_cut_plan_new(&c, 2, qb, &plan) != HYQ_OK) { CHECK(0, "psd plan"); continue; }
        hyq_cut_options_init(&o);
        rc = hyq_cut_check_trace_psd(plan, th, ref, &o, 0.0, &pr);
        CHECK(rc == HYQ_OK && pr.is_psd == 1 && pr.algebraic_psd == 1, "CPM exact mode is_psd 1 (k_cuts %d, rc %d)", k, rc);
        viol = 0;
        for (s = 0; s < 32; ++s) {
            hyq_cut_options_init(&o); o.shots_per_group = 4096; o.seed = (uint64_t)(1000 + s);
            rc = hyq_cut_check_trace_psd(plan, th, ref, &o, 0.0, &pr);
            if (rc != HYQ_OK) ++bad;
            else if (pr.is_psd == 0) ++viol;
        }
        CHECK(viol == 0 && bad == 0, "BLOCKER-03: CPM shot mode never reports a violation on a rank-1 pattern (k_cuts %d: %d/32 false, %d errors)", k, viol, bad);
        hyq_cut_plan_destroy(plan);
        plan = NULL;
    }
    ref->destroy(ref->self);
    printf("audit PSD: CPM k_cuts 1/2/3 x 32 shot seeds: 0 false is_psd = 0 (Jacobi roundoff floored at 1e-12 mx)\n");
}

static void test_audit_copysamples(void) {
    hyq_backend *ref = hyq_ref_statevector_new(36);
    idrec_t rec;
    cb_t cb;
    hyq_circuit U;
    static const uint64_t bits[3] = {0x0, 0x1, 0x2};
    const double lam[3] = {0.6, 0.6, 0.5291502622129181};
    hyq_pauli ht[2] = {{0, 0, -100.0}, {0, 1, 50.0}};
    hyq_observable H = {2, ht};
    hyq_forge_options fo;
    hyq_forge_eval_result fr;
    hyq_spsa_options so;
    hyq_opt *opt;
    hyq_alg *alg;
    hyq_cost tot;
    double th0[2] = {0.3, -0.2};
    size_t i, j, distinct = 0;
    int rc;
    cb.n = 0; cb.np = 0;
    cb_rot(&cb, HYQ_RY, 0, -1); cb_rot(&cb, HYQ_RY, 1, -1); cb_push(&cb, HYQ_CZ, 0, 1);
    U = cb_circ(&cb, 2);
    hyq_forge_options_init(&fo);
    fo.picture = HYQ_FORGE_PICTURE_HEISENBERG; fo.lambda_mode = HYQ_FORGE_LAMBDA_FIXED; fo.fixed_lambdas = lam;
    fo.shots_per_group = 64; fo.copysamples = 64; /* D = 1 importance draw per step */
    memset(&rec, 0, sizeof(rec));
    rec.inner = ref; rec.base.abi = HYQ_ABI; rec.base.self = &rec; rec.base.run = idrec_run; rec.base.error = idrec_error;
    rec.base.destroy = qb_destroy;
    hyq_spsa_options_init(&so); so.max_evals = 40;
    opt = hyq_spsa_new(2, th0, &so);
    alg = hyq_forge_vqe_new(&U, NULL, bits, NULL, 3, &H, opt, &fo);
    rc = alg ? hyq_run(alg, &rec.base, NULL, &tot) : HYQ_E_MEMORY;
    for (i = 0; i < rec.n; ++i) { for (j = 0; j < i; ++j) if (rec.first[j] == rec.first[i]) break; if (j == i) ++distinct; }
    CHECK(rc == HYQ_OK && rec.n >= 10 && distinct >= 2, "MEDIUM-03: forge VQE re-draws copysamples strata per step (%lu requests, %lu distinct strata, rc %d)",
          (unsigned long)rec.n, (unsigned long)distinct, rc);
    if (alg) alg->destroy(alg->self);
    opt->destroy(opt->self);
    /* NIT-01: SCHRODINGER + copysamples is refused instead of silently ignored */
    hyq_forge_options_init(&fo); fo.shots_per_group = 100; fo.copysamples = 5;
    rc = hyq_forge_eval_energy(&U, NULL, th0, NULL, bits, NULL, 3, &H, ref, &fo, &fr, NULL, NULL);
    CHECK(rc == HYQ_E_UNSUPPORTED, "NIT-01: SCHRODINGER copysamples > 0 -> HYQ_E_UNSUPPORTED (rc %d)", rc);
    ref->destroy(ref->self);
    printf("audit copysamples: %lu forge-VQE requests drew %lu distinct strata (step-keyed SM.6 draws)\n", (unsigned long)rec.n, (unsigned long)distinct);
}

static void test_audit_gaps(void) {
    hyq_backend *ref = hyq_ref_statevector_new(91);
    static const int32_t qb[4] = {0, 0, 1, 1};
    static const uint64_t bits[3] = {0x3, 0x5, 0xA};
    const double lam[3] = {0.8, -0.5, 0.33};
    cb_t cb;
    hyq_circuit c, U;
    hyq_cut_plan *plan = NULL;
    hyq_owned_circuit *sub = NULL;
    hyq_cut_options o;
    hyq_cut_eval_result r1, r0, r3;
    hyq_pauli t[8], ft[12];
    hyq_observable O = {8, t}, FH = {12, ft};
    hyq_forge_options fo;
    hyq_forge_eval_result fr;
    double th[256], tu[64], ex, mean, mvar;
    int mode, s, rc;
    rand_cut_circuit(&cb, 4, qb, 2, HYQ_CZ, 2);
    c = cb_circ(&cb, 4);
    rand_theta(th, cb.np);
    rand_obs(t, 8, 4);
    hyq_cut_plan_new(&c, 2, qb, &plan);
    rc = hyq_cut_plan_subcircuit_new(plan, 0, 0, 0, HYQ_PRIM_IMAG, &sub);
    CHECK(rc == HYQ_E_ARG && !sub, "NIT-03: subcircuit IMAG on equal local branches -> E_ARG");
    hyq_cut_options_init(&o);
    hyq_cut_eval_observable(plan, &O, th, ref, &o, &r1);
    o.group_commuting = 0;
    rc = hyq_cut_eval_observable(plan, &O, th, ref, &o, &r0);
    CHECK(rc == HYQ_OK && fabs(r0.value - r1.value) <= 1e-12, "NIT-03: group_commuting 0 == 1 (%.2e)", fabs(r0.value - r1.value));
    hyq_cut_options_init(&o); o.fold = 3;
    rc = hyq_cut_eval_observable(plan, &O, th, ref, &o, &r3);
    CHECK(rc == HYQ_OK && fabs(r3.value - r1.value) <= 1e-12 && r3.cost.two_qubit_gates == 3 * r1.cost.two_qubit_gates,
          "NIT-03: fold 3 value %.2e, 2Q billed %llu vs 3 x %llu", fabs(r3.value - r1.value),
          (unsigned long long)r3.cost.two_qubit_gates, (unsigned long long)r1.cost.two_qubit_gates);
    hyq_cut_plan_destroy(plan);
    /* shot unbiasedness (FIXED lambdas: the estimator is linear in h) for SCHRODINGER ENT / PRODUCT and HEISENBERG copysamples */
    real_u(&cb);
    U = cb_circ(&cb, 4);
    rand_theta(tu, cb.np);
    forge_obs(ft, 12);
    for (mode = 0; mode < 3; ++mode) {
        hyq_forge_options_init(&fo); fo.lambda_mode = HYQ_FORGE_LAMBDA_FIXED; fo.fixed_lambdas = lam;
        if (mode == 1) fo.prep_kind = HYQ_FORGE_PREP_PRODUCT;
        if (mode == 2) fo.picture = HYQ_FORGE_PICTURE_HEISENBERG;
        rc = hyq_forge_eval_energy(&U, NULL, tu, NULL, bits, NULL, 3, &FH, ref, &fo, &fr, NULL, NULL);
        ex = fr.energy;
        mean = mvar = 0.0;
        for (s = 0; s < 40 && rc == HYQ_OK; ++s) {
            fo.shots_per_group = 2000; fo.seed = (uint64_t)(500 + s);
            if (mode == 2) fo.copysamples = 20;
            rc = hyq_forge_eval_energy(&U, NULL, tu, NULL, bits, NULL, 3, &FH, ref, &fo, &fr, NULL, NULL);
            mean += fr.energy / 40.0; mvar += fr.energy_var / 40.0;
        }
        CHECK(rc == HYQ_OK && mvar > 0.0 && fabs(mean - ex) <= 4.5 * sqrt(mvar / 40.0),
              "NIT-03: %s shots unbiased: mean %.5f exact %.5f (%.2f sigma)", mode == 0 ? "SCHRODINGER+ENT" : (mode == 1 ? "SCHRODINGER+PRODUCT" : "HEISENBERG+copysamples"),
              mean, ex, mvar > 0.0 ? fabs(mean - ex) / sqrt(mvar / 40.0) : -1.0);
        NOTE("%s 40 seeds x 2000 shots: mean %.5f vs exact %.5f (%.2f sigma)", mode == 0 ? "SCHRODINGER+ENT" : (mode == 1 ? "SCHRODINGER+PRODUCT" : "HEISENBERG+copysamples 20"),
             mean, ex, mvar > 0.0 ? fabs(mean - ex) / sqrt(mvar / 40.0) : -1.0);
    }
    ref->destroy(ref->self);
}

int main(void) {
    test_g1_parity();
    test_g1_mux();
    test_g1_variance();
    test_g2();
    test_g2p();
    test_g4();
    test_g3_parity();
    test_g3_benchmark();
    test_g3_shots();
    test_g3_forge_vqe();
    test_g5();
    test_g8_scale();
    test_g8_traps();
    test_g8_partition();
    test_g8_cut_vqe();
    test_audit_mux();
    test_audit_trap48();
    test_audit_psd();
    test_audit_copysamples();
    test_audit_gaps();
    printf("test_cut: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
