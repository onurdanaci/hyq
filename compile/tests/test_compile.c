/* compile/tests/test_compile.c - r002 kill gate for libhyq_compile.
   Every compiled + rebound hyq_native is executed on the core reference statevector over nphysical qubits and
   compared (global-phase aligned) with the uncompiled logical circuit through hyq_native::layout. */
#include "hyq/compile.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846
#define NLOG 4
#define NPAR 3
#define MAXP 8

static int g_fail = 0;
static long g_checks = 0;
static double g_worst = 0.0, g_worst_anc = 0.0;
#define CHECK(cond, ...) do { ++g_checks; if (!(cond)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ------------------------------------------------------------------ rng */
static uint64_t rs = 0x243f6a8885a308d3ULL;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static int irand(int n) { return (int)(rnd() % (uint64_t)n); }

/* ------------------------------------------------------------------ topologies */
typedef struct {
    const char *name;
    int32_t nq, npairs; uint32_t mask;
    int32_t pairs[2 * 16];
    double t1[MAXP], eps1[MAXP], eps2[16], t2[16];
    hyq_hardware hw;
} topo;

#define B(g) (1u << (g))
static void topo_init(topo *t) {
    int i;
    memset(&t->hw, 0, sizeof(t->hw));
    snprintf(t->hw.device_name, sizeof(t->hw.device_name), "%s", t->name);
    for (i = 0; i < t->nq; ++i) { t->t1[i] = 0.035 + 0.001 * i; t->eps1[i] = 2e-4; }
    for (i = 0; i < t->npairs; ++i) { t->t2[i] = 0.30 + 0.02 * i; t->eps2[i] = 0.004 + 0.003 * (i % 4); }
    t->hw.nqubits = t->nq; t->hw.npairs = t->npairs; t->hw.native_mask = t->mask; t->hw.virtual_rz = 1;
    t->hw.t1 = t->t1; t->hw.eps1 = t->eps1; t->hw.pairs = t->pairs; t->hw.eps2 = t->eps2; t->hw.t2 = t->t2;
}

static topo T_HERON, T_EAGLE, T_OURENSE, T_IQM;
static void topo_set(topo *t, const char *name, int32_t nq, uint32_t mask, const int32_t *pairs, int32_t npairs) {
    memset(t, 0, sizeof(*t));
    t->name = name; t->nq = nq; t->npairs = npairs; t->mask = mask;
    memcpy(t->pairs, pairs, sizeof(int32_t) * 2 * (size_t)npairs);
    topo_init(t);
}
static void topos_build(void) {
    static const int32_t heron[] = {0, 1, 2, 1, 2, 3, 4, 3, 3, 5, 5, 4};   /* CZ: one-way listed edges */
    static const int32_t eagle[] = {1, 0, 1, 2, 3, 2, 2, 4, 4, 5, 3, 4};   /* ECR: directed, mixed orientation */
    static const int32_t ourense[] = {0, 1, 1, 2, 3, 1, 3, 4};             /* CX: directed T shape */
    topo_set(&T_HERON, "synthetic_heron", 6, B(HYQ_CZ) | B(HYQ_RZZ) | B(HYQ_SX) | B(HYQ_RZ) | B(HYQ_X), heron, 6);
    topo_set(&T_EAGLE, "synthetic_eagle", 6, B(HYQ_ECR) | B(HYQ_SX) | B(HYQ_RZ) | B(HYQ_X), eagle, 6);
    topo_set(&T_OURENSE, "synthetic_ourense", 5, B(HYQ_CX) | B(HYQ_U3) | B(HYQ_SX) | B(HYQ_RZ) | B(HYQ_X), ourense, 4);
    { static const int32_t iqm[] = {1, 0, 1, 2, 3, 2, 3, 4};               /* CZ + PRX (+ virtual RZ): IQM-style star/line */
      topo_set(&T_IQM, "synthetic_iqm_prx", 5, B(HYQ_CZ) | B(HYQ_PRX) | B(HYQ_RZ), iqm, 4); }
}
#define NTOPO 4
static topo *TOPOS[NTOPO] = {&T_HERON, &T_EAGLE, &T_OURENSE, &T_IQM};

/* ------------------------------------------------------------------ reference execution */
static hyq_backend *g_ref;

static int exact_state(const hyq_circuit *c, const double *theta, double *out /* 2*2^n */) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; int s;
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it.circuit = c; it.theta = theta; it.kind = HYQ_EXACT_STATE; it.fold = 1; it.shots = 0;
    rq.id = 1; rq.nitems = 1; rq.items = &it;
    s = g_ref->run(g_ref->self, &rq, &rp);
    if (s < 0 || !rp || rp->nitems != 1 || rp->results[0].status < 0 || !rp->results[0].state) return -1;
    memcpy(out, rp->results[0].state, sizeof(double) * 2 * ((size_t)1 << c->nqubits));
    return 0;
}

static double eval_angle(const hyq_native *n, int32_t ai, const double *theta) {
    double v = n->off[ai]; int32_t t;
    for (t = n->ptr[ai]; t < n->ptr[ai + 1]; ++t) v += n->coef[t] * theta[n->idx[t]];
    return v;
}
static int gate_nang(int32_t g) {
    return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ) ? 1 : 0;
}

/* compiled + bound native -> phys state; returns max err vs logical psi, ancilla leak via *anc */
static double compare(const hyq_native *n, const double *theta, const double *psi_log, double *anc) {
    hyq_op *ops = (hyq_op *)calloc(n->nops + 1, sizeof(hyq_op));
    hyq_circuit pc; size_t i, dimp = (size_t)1 << n->nphysical, diml = (size_t)1 << n->nlogical, b;
    double *phi = (double *)malloc(sizeof(double) * 2 * dimp), err = 0.0, leak = 0.0, best = -1, pr, pi_;
    size_t piv = 0;
    for (i = 0; i < n->nops; ++i) {
        int k, na = gate_nang(n->gate[i]);
        ops[i].gate = n->gate[i]; ops[i].q[0] = n->q0[i]; ops[i].q[1] = n->q1[i] < 0 ? 0 : n->q1[i];
        for (k = 0; k < 3; ++k) { ops[i].a[k].param = -1; ops[i].a[k].scale = 0.0; ops[i].a[k].shift = 0.0; }
        for (k = 0; k < na; ++k) ops[i].a[k].shift = eval_angle(n, n->ang_base[i] + k, theta);
    }
    pc.id = 777; pc.nqubits = n->nphysical; pc.nparams = 0; pc.nops = n->nops; pc.ops = ops;
    if (exact_state(&pc, NULL, phi) < 0) { free(ops); free(phi); *anc = 1.0; return 1.0; }
    /* leak: total prob on physical bases not in the image of the layout map */
    {
        double inimg = 0.0;
        for (b = 0; b < diml; ++b) {
            size_t pb = 0; int32_t k;
            for (k = 0; k < n->nlogical; ++k) if ((b >> k) & 1u) pb |= (size_t)1 << n->layout[k];
            inimg += phi[2 * pb] * phi[2 * pb] + phi[2 * pb + 1] * phi[2 * pb + 1];
        }
        leak = fabs(1.0 - inimg);
    }
    for (b = 0; b < diml; ++b) { double m = psi_log[2 * b] * psi_log[2 * b] + psi_log[2 * b + 1] * psi_log[2 * b + 1]; if (m > best) { best = m; piv = b; } }
    {
        size_t pb = 0; int32_t k; double ar, ai, br = psi_log[2 * piv], bi = psi_log[2 * piv + 1], nn;
        for (k = 0; k < n->nlogical; ++k) if ((piv >> k) & 1u) pb |= (size_t)1 << n->layout[k];
        ar = phi[2 * pb]; ai = phi[2 * pb + 1];
        /* phase = a * conj(b) / |a conj(b)| */
        pr = ar * br + ai * bi; pi_ = ai * br - ar * bi; nn = sqrt(pr * pr + pi_ * pi_);
        if (nn < 1e-300) { pr = 1; pi_ = 0; } else { pr /= nn; pi_ /= nn; }
    }
    for (b = 0; b < diml; ++b) {
        size_t pb = 0; int32_t k; double er, ei, d;
        for (k = 0; k < n->nlogical; ++k) if ((b >> k) & 1u) pb |= (size_t)1 << n->layout[k];
        er = pr * psi_log[2 * b] - pi_ * psi_log[2 * b + 1];
        ei = pr * psi_log[2 * b + 1] + pi_ * psi_log[2 * b];
        d = hypot(phi[2 * pb] - er, phi[2 * pb + 1] - ei);
        if (d > err) err = d;
    }
    free(ops); free(phi);
    *anc = leak;
    return err;
}

/* ------------------------------------------------------------------ circuit generators */
static hyq_angle ang(int32_t param, double scale, double shift) { hyq_angle a; a.param = param; a.reserved = 0; a.scale = scale; a.shift = shift; return a; }
static hyq_angle rang(void) {
    int p = irand(NPAR + 1) - 1;
    return ang(p, p >= 0 ? (urand() * 3.0 - 1.5) : 0.0, urand() * 2 * PI - PI);
}
static hyq_op mk1(int32_t g, int32_t q) { hyq_op o; memset(&o, 0, sizeof(o)); o.gate = g; o.q[0] = q; o.q[1] = 0; o.a[0] = o.a[1] = o.a[2] = ang(-1, 0, 0); return o; }
static hyq_op mk2(int32_t g, int32_t a, int32_t b) { hyq_op o = mk1(g, a); o.q[1] = b; return o; }

static size_t random_body(hyq_op *ops, int depth) {
    size_t n = 0; int i;
    for (i = 0; i < depth; ++i) {
        int32_t g = irand(18), a = irand(NLOG), b = (a + 1 + irand(NLOG - 1)) % NLOG;
        hyq_op o = (g >= HYQ_CX && g <= HYQ_RZZ) ? mk2(g, a, b) : mk1(g, a);
        if (g == HYQ_PAULI_ROT) { do { o.x = rnd() & 15u; o.z = rnd() & 15u; } while ((o.x | o.z) == 0); }
        o.a[0] = rang(); o.a[1] = rang(); o.a[2] = rang();
        ops[n++] = o;
    }
    return n;
}

/* prep: computational basis b, plus optional random Clifford dressing (H, S) */
static size_t prep_ops(hyq_op *ops, unsigned b, int clifford) {
    size_t n = 0; int q;
    for (q = 0; q < NLOG; ++q) if ((b >> q) & 1u) ops[n++] = mk1(HYQ_X, q);
    if (clifford) for (q = 0; q < NLOG; ++q) {
        int k = irand(4);
        if (k >= 1) ops[n++] = mk1(HYQ_H, q);
        if (k >= 2) ops[n++] = mk1(HYQ_S, q);
        if (k == 3) ops[n++] = mk1(HYQ_H, q);
    }
    return n;
}

/* ------------------------------------------------------------------ sweeps */
static int count_nonvirtual(const hyq_native *n, size_t *n2q) {
    size_t i; int c = 0; *n2q = 0;
    for (i = 0; i < n->nops; ++i) {
        if (n->gate[i] == HYQ_RZ) continue;
        ++c;
        if (n->q1[i] >= 0) ++*n2q;
    }
    return c;
}

static int edge_ok(const topo *t, int32_t a, int32_t b) {
    int i;
    for (i = 0; i < t->npairs; ++i) if (t->pairs[2 * i] == a && t->pairs[2 * i + 1] == b) return 1;
    return 0;
}

static void sweep_state(void) {
    int ti, opt, fi, tw, pt, ci, rep;
    static const int32_t folds[3] = {1, 3, 5};
    hyq_op body_ops[256], logic_ops[64];
    double *psi = (double *)malloc(sizeof(double) * 2 * (1u << NLOG));
    long runs = 0;
    for (ti = 0; ti < NTOPO; ++ti) for (pt = 0; pt < 2; ++pt) for (opt = 0; opt <= 3; ++opt) {
        topo *t = TOPOS[ti]; hyq_compile_options o; hyq_compiler *c;
        hyq_compile_options_init(&o);
        o.opt_level = opt; o.pauli_twirl_2q = pt; o.seed = 1234u + (uint64_t)ti; o.noise_aware = opt & 1;
        o.dd_kind = (opt + pt) % 3; o.dd_min_idle_us = 0.05; o.fold_one_qubit = (opt != 2);
        c = hyq_compiler_new(&t->hw, &o);
        CHECK(c != NULL, "compiler_new %s opt=%d pt=%d", t->name, opt, pt);
        if (!c) continue;
        for (ci = 0; ci < 4; ++ci) {
            size_t nl = random_body(logic_ops, 10 + 6 * ci);
            for (rep = 0; rep < (1 << NLOG) + 4; ++rep) {
                unsigned bstate = (unsigned)(rep & ((1 << NLOG) - 1));
                int cliff = rep >= (1 << NLOG);
                size_t np = prep_ops(body_ops, bstate, cliff), nb;
                hyq_circuit body; int32_t layout0[NLOG]; int have_layout = 0;
                memcpy(body_ops + np, logic_ops, nl * sizeof(hyq_op)); nb = np + nl;
                body.id = 1000u * (uint64_t)ci + (uint64_t)rep + 1; body.nqubits = NLOG; body.nparams = NPAR; body.nops = nb; body.ops = body_ops;
                for (fi = 0; fi < 3; ++fi) for (tw = 0; tw < 3; ++tw) {
                    const hyq_native *nat = NULL; int s, k, th; size_t i;
                    if (!pt && tw > 0) continue;
                    s = hyq_compiler_run(c, &body, NULL, folds[fi], (uint64_t)tw, &nat);
                    CHECK(s == HYQ_OK && nat, "run %s opt=%d pt=%d fold=%d tw=%d: %d %s", t->name, opt, pt, folds[fi], tw, s, hyq_compiler_error(c));
                    if (s != HYQ_OK || !nat) continue;
                    ++runs;
                    if (!have_layout) { memcpy(layout0, nat->layout, sizeof(layout0)); have_layout = 1; }
                    else CHECK(memcmp(layout0, nat->layout, sizeof(layout0)) == 0, "layout varies with fold/twirl (%s)", t->name);
                    for (i = 0; i < nat->nops; ++i) {
                        CHECK(nat->gate[i] != HYQ_PAULI_ROT, "PAULI_ROT in hyq_native");
                        CHECK(nat->gate[i] >= 0 && nat->gate[i] < 17 && ((t->mask >> nat->gate[i]) & 1u), "non-native gate %d on %s", nat->gate[i], t->name);
                        if (nat->q1[i] >= 0) CHECK(edge_ok(t, nat->q0[i], nat->q1[i]), "2Q op (%d,%d) not a directed edge of %s", nat->q0[i], nat->q1[i], t->name);
                        if (pt) CHECK(nat->gate[i] != HYQ_RZZ, "RZZ survived pauli_twirl_2q");
                        if (pt && nat->q1[i] >= 0) CHECK(nat->op_flags[i] & HYQ_OP_FLAG_TWIRL_2Q, "untagged Clifford 2Q under twirl");
                    }
                    for (th = 0; th < 2; ++th) {
                        double theta[NPAR], err, anc;
                        for (k = 0; k < NPAR; ++k) theta[k] = th == 0 ? 0.1 + 0.37 * k : urand() * 8.0 - 4.0;
                        if (exact_state(&body, theta, psi) < 0) { CHECK(0, "logical ref failed"); continue; }
                        err = compare(nat, theta, psi, &anc);
                        if (err > g_worst) g_worst = err;
                        if (anc > g_worst_anc) g_worst_anc = anc;
                        CHECK(err <= 1e-10, "state err %.3e %s opt=%d pt=%d fold=%d tw=%d ci=%d rep=%d", err, t->name, opt, pt, folds[fi], tw, ci, rep);
                        CHECK(anc <= 1e-12, "ancilla leak %.3e %s", anc, t->name);
                    }
                }
            }
        }
        hyq_compiler_destroy(c);
    }
    free(psi);
    printf("state sweep: %ld compiles, worst |dpsi| = %.3e, worst ancilla leak = %.3e\n", runs, g_worst, g_worst_anc);
}

static void test_fold_counts(void) {
    int ti, ci, f1q;
    hyq_op ops[64];
    for (ti = 0; ti < NTOPO; ++ti) for (f1q = 0; f1q < 2; ++f1q) for (ci = 0; ci < 6; ++ci) {
        topo *t = TOPOS[ti]; hyq_compile_options o; hyq_compiler *c; hyq_circuit body;
        const hyq_native *n = NULL; size_t q2[3]; int nv[3], fi, k; size_t nf[3];
        static const int32_t folds[3] = {1, 3, 5};
        hyq_compile_options_init(&o); o.opt_level = 1 + ci % 3; o.fold_one_qubit = f1q; o.pauli_twirl_2q = ci & 1;
        c = hyq_compiler_new(&t->hw, &o);
        body.id = 50 + (uint64_t)ci; body.nqubits = NLOG; body.nparams = NPAR; body.nops = random_body(ops, 20); body.ops = ops;
        for (fi = 0; fi < 3; ++fi) {
            int s = hyq_compiler_run(c, &body, NULL, folds[fi], 0, &n);
            CHECK(s == HYQ_OK, "fold run");
            if (s != HYQ_OK) break;
            nv[fi] = count_nonvirtual(n, &q2[fi]);
            nf[fi] = 0;
            for (k = 0; k < (int)n->nops; ++k) if (n->op_flags[k] & HYQ_OP_FLAG_FOLDED) ++nf[fi];
        }
        for (fi = 1; fi < 3; ++fi) {
            CHECK(q2[fi] == (size_t)folds[fi] * q2[0], "%s fold=%d: 2Q count %zu != %d x %zu", t->name, folds[fi], q2[fi], folds[fi], q2[0]);
            if (f1q) CHECK(nv[fi] == folds[fi] * nv[0], "%s fold=%d: native count %d != %d x %d", t->name, folds[fi], nv[fi], folds[fi], nv[0]);
            CHECK(nf[fi] > 0, "no FOLDED tags at fold=%d", folds[fi]);
        }
        CHECK(nf[0] == 0, "FOLDED tag at fold=1");
        if (ci == 0 && f1q == 1)
            printf("fold counts %-18s opt=%d: non-virtual %d/%d/%d, 2Q %zu/%zu/%zu (fold 1/3/5)\n", t->name, o.opt_level, nv[0], nv[1], nv[2], q2[0], q2[1], q2[2]);
        hyq_compiler_destroy(c);
    }
}

static void test_errors(void) {
    topo *t = &T_HERON; hyq_compile_options o; hyq_compiler *c; hyq_hardware hw;
    hyq_op ops[4]; hyq_circuit body, tail; const hyq_native *n = NULL; int32_t badpairs[2] = {0, 9};
    double badt[MAXP]; int i;
    hyq_compile_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.backend_kind == HYQ_COMPILER_QISKIT_C, "options_init");
    hyq_compile_options_init(NULL);
    CHECK(hyq_compiler_new(NULL, &o) == NULL, "NULL hw");
    CHECK(hyq_compiler_new(&t->hw, NULL) == NULL, "NULL opts");
    o.struct_size = 8; CHECK(hyq_compiler_new(&t->hw, &o) == NULL, "struct_size"); hyq_compile_options_init(&o);
    o.opt_level = 4; CHECK(hyq_compiler_new(&t->hw, &o) == NULL, "opt_level 4"); o.opt_level = -1; CHECK(hyq_compiler_new(&t->hw, &o) == NULL, "opt_level -1");
    hyq_compile_options_init(&o);
    o.backend_kind = HYQ_COMPILER_TKET_CPP; CHECK(hyq_compiler_new(&t->hw, &o) == NULL, "TKET returns NULL"); hyq_compile_options_init(&o);
    hw = t->hw; hw.nqubits = 0; CHECK(hyq_compiler_new(&hw, &o) == NULL, "nqubits 0");
    hw = t->hw; hw.native_mask |= 1u << HYQ_PAULI_ROT; CHECK(hyq_compiler_new(&hw, &o) == NULL, "mask bit 17");
    hw = t->hw; hw.native_mask |= 1u << 20; CHECK(hyq_compiler_new(&hw, &o) == NULL, "mask bit 20");
    hw = t->hw; hw.pairs = badpairs; hw.npairs = 1; CHECK(hyq_compiler_new(&hw, &o) == NULL, "pair out of range");
    for (i = 0; i < MAXP; ++i) badt[i] = t->t1[i];
    badt[2] = -1.0; hw = t->hw; hw.t1 = badt; CHECK(hyq_compiler_new(&hw, &o) == NULL, "negative t1");
    badt[2] = NAN; CHECK(hyq_compiler_new(&hw, &o) == NULL, "NaN t1");
    for (i = 0; i < MAXP; ++i) badt[i] = t->eps2[i];
    badt[1] = NAN; hw = t->hw; hw.eps2 = badt; CHECK(hyq_compiler_new(&hw, &o) == NULL, "NaN eps2");

    c = hyq_compiler_new(&t->hw, &o);
    CHECK(c != NULL, "new ok");
    ops[0] = mk2(HYQ_CX, 0, 1); ops[1] = mk1(HYQ_RZ, 1); ops[1].a[0] = ang(0, 1.0, 0.0);
    body.id = 9; body.nqubits = 2; body.nparams = 1; body.nops = 2; body.ops = ops;
    CHECK(hyq_compiler_run(c, NULL, NULL, 1, 0, &n) == HYQ_E_ARG, "NULL body");
    CHECK(hyq_compiler_run(c, &body, NULL, 1, 0, NULL) == HYQ_E_ARG, "NULL out");
    CHECK(hyq_compiler_run(c, &body, NULL, 2, 0, &n) == HYQ_E_ARG, "even fold");
    CHECK(hyq_compiler_run(c, &body, NULL, 0, 0, &n) == HYQ_E_ARG, "fold 0");
    CHECK(hyq_compiler_run(c, &body, NULL, -3, 0, &n) == HYQ_E_ARG, "fold -3");
    body.nqubits = 7; CHECK(hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_E_ARG, "nqubits > hw"); body.nqubits = 2;
    ops[0].q[1] = 2; CHECK(hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_E_ARG, "qubit out of range"); ops[0].q[1] = 1;
    ops[0].q[1] = -1; CHECK(hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_E_ARG, "qubit negative"); ops[0].q[1] = 1;
    ops[1].a[0].param = 1; CHECK(hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_E_ARG, "param >= nparams"); ops[1].a[0].param = 0;
    ops[2] = mk1(HYQ_PAULI_ROT, 0); ops[2].x = 4; body.nops = 3;
    CHECK(hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_E_ARG, "PAULI_ROT bit >= nqubits");
    ops[2].x = 0; ops[2].z = 1ULL << 63; CHECK(hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_E_ARG, "PAULI_ROT bit 63");
    body.nops = 2;
    ops[3] = mk1(HYQ_H, 0); tail.id = 77; tail.nqubits = 2; tail.nparams = 1; tail.nops = 1; tail.ops = &ops[3];
    CHECK(hyq_compiler_run(c, &body, &tail, 1, 0, &n) == HYQ_E_ARG, "tail with nparams");
    tail.nparams = 0; tail.nqubits = 3; CHECK(hyq_compiler_run(c, &body, &tail, 1, 0, &n) == HYQ_E_ARG, "tail nqubits mismatch");
    tail.nqubits = 2; CHECK(hyq_compiler_run(c, &body, &tail, 1, 0, &n) == HYQ_OK, "valid tail");
    CHECK(hyq_compiler_error(c) != NULL && hyq_compiler_error(NULL) != NULL, "error strings");
    hyq_compiler_destroy(c);
    hyq_compiler_destroy(NULL);

    /* twirl requires a native Clifford entangler even when RZZ is native */
    hw = t->hw; hw.native_mask = B(HYQ_RZZ) | B(HYQ_SX) | B(HYQ_RZ) | B(HYQ_X);
    o.pauli_twirl_2q = 1; c = hyq_compiler_new(&hw, &o);
    ops[0] = mk2(HYQ_RZZ, 0, 1); ops[0].a[0] = ang(0, 1.0, 0.2); body.nops = 1;
    CHECK(c && hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_E_UNSUPPORTED, "twirl w/o Clifford 2Q must be UNSUPPORTED");
    o.pauli_twirl_2q = 0; hyq_compiler_destroy(c); c = hyq_compiler_new(&hw, &o);
    CHECK(c && hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_OK && n->nops == 1 && n->gate[0] == HYQ_RZZ, "native RZZ kept without twirl");
    hyq_compiler_destroy(c);
}

/* tail runs: body + tail executed against logical body;tail */
static void test_tail(void) {
    topo *t = &T_EAGLE; hyq_compile_options o; hyq_compiler *c; hyq_op ops[64], tops[8], all[72];
    hyq_circuit body, tail, joint; const hyq_native *n; double theta[NPAR] = {0.3, -1.1, 2.2}, psi[2 << NLOG], err, anc;
    size_t nb; int q;
    hyq_compile_options_init(&o); o.opt_level = 3;
    c = hyq_compiler_new(&t->hw, &o);
    nb = random_body(ops, 24);
    for (q = 0; q < NLOG; ++q) tops[q] = mk1(q & 1 ? HYQ_H : HYQ_SDG, q);
    tops[NLOG] = mk1(HYQ_H, 0);
    body.id = 4242; body.nqubits = NLOG; body.nparams = NPAR; body.nops = nb; body.ops = ops;
    tail.id = 99; tail.nqubits = NLOG; tail.nparams = 0; tail.nops = NLOG + 1; tail.ops = tops;
    memcpy(all, ops, nb * sizeof(hyq_op)); memcpy(all + nb, tops, (NLOG + 1) * sizeof(hyq_op));
    joint.id = 1; joint.nqubits = NLOG; joint.nparams = NPAR; joint.nops = nb + NLOG + 1; joint.ops = all;
    CHECK(hyq_compiler_run(c, &body, &tail, 3, 0, &n) == HYQ_OK, "tail run");
    exact_state(&joint, theta, psi);
    err = compare(n, theta, psi, &anc);
    CHECK(err <= 1e-10 && anc <= 1e-12, "tail state err %.3e", err);
    hyq_compiler_destroy(c);
}

static int count_sub(const char *s, const char *pat) { int k = 0; const char *p = s; while ((p = strstr(p, pat)) != NULL) { ++k; ++p; } return k; }

static void test_qasm_dd(void) {
    topo *t = &T_EAGLE; hyq_compile_options o; hyq_compiler *c; hyq_op ops[64]; hyq_circuit body;
    const hyq_native *n; size_t w = 0, w2 = 0, i; char *buf; double theta[1] = {0.7}, nan_th[1] = {NAN};
    int k, ndd = 0, dk;
    /* idle-heavy: q2 interacts at start and end, q0/q1 run many 2Q gates in between */
    size_t nb = 0;
    ops[nb++] = mk1(HYQ_SX, 2);
    ops[nb++] = mk2(HYQ_CX, 1, 2);  /* q2 entangled early, then idles mid-circuit (ALAP) */
    for (k = 0; k < 10; ++k) { ops[nb++] = mk2(HYQ_CX, 0, 1); ops[nb] = mk1(HYQ_RX, 0); ops[nb].a[0] = ang(0, 1.0, 0.1 * k); ++nb; }
    ops[nb++] = mk2(HYQ_CX, 1, 2);
    ops[nb++] = mk1(HYQ_SX, 2);
    body.id = 31337; body.nqubits = 3; body.nparams = 1; body.nops = nb; body.ops = ops;
    for (dk = HYQ_DD_NONE; dk <= HYQ_DD_XY4; ++dk) {
        hyq_compile_options_init(&o); o.dd_kind = dk; o.dd_min_idle_us = 0.5; o.opt_level = 2;
        c = hyq_compiler_new(&t->hw, &o);
        CHECK(c && hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_OK, "dd run");
        ndd = 0;
        for (i = 0; i < n->nops; ++i) {
            CHECK(n->idle_before[2 * i] >= 0.0 && n->idle_before[2 * i + 1] >= 0.0, "negative idle");
            if (n->op_flags[i] & HYQ_OP_FLAG_DD_PULSE) ++ndd;
        }
        if (dk == HYQ_DD_NONE) CHECK(ndd == 0, "DD tag with dd_kind NONE"); else CHECK(ndd > 0, "no DD tag on idle window (kind %d)", dk);
        CHECK(hyq_compiler_export_qasm3(c, n, theta, NULL, 0, &w) == HYQ_OK && w > 0, "sizing query");
        CHECK(hyq_compiler_export_qasm3(c, n, NULL, NULL, 0, &w2) == HYQ_E_ARG, "NULL theta");
        CHECK(hyq_compiler_export_qasm3(c, n, nan_th, NULL, 0, &w2) == HYQ_E_ARG, "NaN theta");
        CHECK(hyq_compiler_export_qasm3(c, n, theta, NULL, 0, NULL) == HYQ_E_ARG, "NULL written");
        buf = (char *)malloc(w + 1);
        CHECK(hyq_compiler_export_qasm3(c, n, theta, buf, w, &w2) == HYQ_E_MEMORY, "buf_cap == len must be E_MEMORY");
        CHECK(hyq_compiler_export_qasm3(c, n, theta, buf, w + 1, &w2) == HYQ_OK && w2 == w && strlen(buf) == w, "export");
        CHECK(strncmp(buf, "OPENQASM 3.0;", 13) == 0, "header");
        CHECK(count_sub(buf, "measure") == 3, "3 measurements");
        CHECK(count_sub(buf, "gate ecr") == 1, "ecr defined");
        CHECK(strstr(buf, "delay[") != NULL, "delays emitted");
        if (dk == HYQ_DD_CPMG) CHECK(count_sub(buf, "\nx q[") >= 2, "CPMG pulses");
        /* Heron has no native Y: XY4 Y pulses are rz(-pi/2); x; rz(pi/2) (polemos P04), never a raw y */
        if (dk == HYQ_DD_XY4) CHECK(count_sub(buf, "\nx q[") >= 4 && count_sub(buf, "\ny q[") == 0, "XY4 pulses native-only");
        if (dk == HYQ_DD_XY4) printf("--- QASM3 sample (XY4, %zu bytes) ---\n%.600s...\n", w, buf);
        free(buf);
        hyq_compiler_destroy(c);
    }
}

/* pass 1 must not depend on seed/fold/twirl for layout; twirl instances must differ */
static void test_twirl_keys(void) {
    topo *t = &T_HERON; hyq_compile_options o; hyq_compiler *c; hyq_op ops[64]; hyq_circuit body;
    const hyq_native *n; size_t nb = random_body(ops, 30), n1, n2, i; int32_t g1[512]; int diff = 0, same;
    hyq_compile_options_init(&o); o.pauli_twirl_2q = 1; o.seed = 7;
    c = hyq_compiler_new(&t->hw, &o);
    body.id = 5; body.nqubits = NLOG; body.nparams = NPAR; body.nops = nb; body.ops = ops;
    hyq_compiler_run(c, &body, NULL, 1, 1, &n); n1 = n->nops; for (i = 0; i < n1 && i < 512; ++i) g1[i] = n->gate[i];
    hyq_compiler_run(c, &body, NULL, 1, 1, &n); n2 = n->nops;
    same = n1 == n2; for (i = 0; same && i < n1 && i < 512; ++i) same = g1[i] == n->gate[i];
    CHECK(same, "twirl not deterministic for fixed key");
    for (i = 2; i < 12; ++i) { hyq_compiler_run(c, &body, NULL, 1, i, &n); if (n->nops != n1) diff = 1; }
    CHECK(diff, "twirl instances never change the dressing");
    hyq_compiler_destroy(c);
}

/* Pass 1 cache must key on content, not only on circuit id */
static void test_cache_content(void) {
    topo *t = &T_OURENSE; hyq_compile_options o; hyq_compiler *c; hyq_op ops[64]; hyq_circuit body;
    const hyq_native *n; double theta[NPAR] = {0.4, 0.9, -0.3}, psi[2 << NLOG], err, anc; int r;
    hyq_compile_options_init(&o); o.opt_level = 2;
    c = hyq_compiler_new(&t->hw, &o);
    body.id = 8080; body.nqubits = NLOG; body.nparams = NPAR; body.ops = ops; body.nops = random_body(ops, 16);
    for (r = 0; r < 3; ++r) {
        if (r > 0) { ops[r] = mk2(HYQ_CX, 3, 0); ops[r + 4] = mk1(HYQ_RY, 2); ops[r + 4].a[0] = ang(1, 0.5 * r, 0.3); }
        CHECK(hyq_compiler_run(c, &body, NULL, 1, 0, &n) == HYQ_OK, "cache run");
        exact_state(&body, theta, psi);
        err = compare(n, theta, psi, &anc);
        CHECK(err <= 1e-10 && anc <= 1e-12, "stale Pass 1 cache on mutated body with reused id (err %.3e)", err);
    }
    hyq_compiler_destroy(c);
}

/* native variants (r002 polemos P07): reverse-edge native SWAP; PRX without RZ for constant 1Q gates */
static void test_native_variants(void) {
    static const int32_t rev[] = {1, 0}, line[] = {0, 1};
    topo t; hyq_compile_options o; hyq_compiler *c; const hyq_native *n = NULL; hyq_circuit circ; hyq_op ops[6];
    double psi[2 * 4], anc = 0.0, err; int k;
    memset(ops, 0, sizeof(ops));
    for (k = 0; k < 6; ++k) { int j; for (j = 0; j < 3; ++j) ops[k].a[j].param = -1; }
    hyq_compile_options_init(&o); o.opt_level = 1;
    topo_set(&t, "swap_rev", 2, B(HYQ_SWAP) | B(HYQ_U3), rev, 1);
    c = hyq_compiler_new(&t.hw, &o);
    ops[0].gate = HYQ_SWAP; ops[0].q[0] = 0; ops[0].q[1] = 1;
    circ.id = 7001; circ.nqubits = 2; circ.nparams = 0; circ.nops = 1; circ.ops = ops;
    CHECK(c && hyq_compiler_run(c, &circ, NULL, 1, 0, &n) == HYQ_OK && n->nops == 1 && n->gate[0] == HYQ_SWAP &&
          n->q0[0] == 1 && n->q1[0] == 0, "native SWAP on reverse edge is one op");
    hyq_compiler_destroy(c);
    /* CZ + PRX only (no RZ): constant H, S, RZ(0.3), RX(0.2) on q0, CZ, H on q1 */
    topo_set(&t, "prx_only", 2, B(HYQ_CZ) | B(HYQ_PRX), line, 1);
    c = hyq_compiler_new(&t.hw, &o);
    ops[0].gate = HYQ_H; ops[0].q[0] = 0;
    ops[1].gate = HYQ_S; ops[1].q[0] = 0;
    ops[2].gate = HYQ_RZ; ops[2].q[0] = 0; ops[2].a[0].shift = 0.3;
    ops[3].gate = HYQ_RX; ops[3].q[0] = 0; ops[3].a[0].shift = 0.2;
    ops[4].gate = HYQ_CZ; ops[4].q[0] = 0; ops[4].q[1] = 1;
    ops[5].gate = HYQ_H; ops[5].q[0] = 1;
    circ.id = 7002; circ.nops = 6;
    CHECK(c && hyq_compiler_run(c, &circ, NULL, 1, 0, &n) == HYQ_OK, "CZ+PRX (no RZ) compiles constant 1Q gates");
    if (c && n && exact_state(&circ, NULL, psi) == HYQ_OK) {
        size_t i; int only = 1;
        for (i = 0; i < n->nops; ++i) only &= n->gate[i] == HYQ_PRX || n->gate[i] == HYQ_CZ;
        err = compare(n, NULL, psi, &anc);
        CHECK(only && err < 1e-12 && anc < 1e-12, "PRX-only lowering exact (err %.2e, native-only %d)", err, only);
    }
    hyq_compiler_destroy(c);
}

/* long routes (r002 polemos P11): CX(0, 265) on a 300-qubit line needs a 266-node path (old fixed path[256]) */
static void test_long_route(void) {
    static int32_t pairs[2 * 299]; static double t1[300], e1[300], e2[299], t2[299];
    hyq_hardware hw; hyq_compile_options o; hyq_compiler *c; const hyq_native *n = NULL; hyq_circuit circ; hyq_op op;
    int i, ok = 1; size_t k;
    memset(&hw, 0, sizeof(hw)); memset(&op, 0, sizeof(op));
    for (i = 0; i < 300; ++i) { t1[i] = 0.035; e1[i] = 2e-4; }
    for (i = 0; i < 299; ++i) { pairs[2 * i] = i; pairs[2 * i + 1] = i + 1; e2[i] = 0.01; t2[i] = 0.3; }
    hw.nqubits = 300; hw.npairs = 299; hw.native_mask = B(HYQ_CX) | B(HYQ_SX) | B(HYQ_RZ) | B(HYQ_X); hw.virtual_rz = 1;
    hw.t1 = t1; hw.eps1 = e1; hw.pairs = pairs; hw.eps2 = e2; hw.t2 = t2;
    hyq_compile_options_init(&o);
    c = hyq_compiler_new(&hw, &o);
    CHECK(c != NULL, "300q line compiler");
    op.gate = HYQ_CX; op.q[0] = 0; op.q[1] = 265; op.a[0].param = op.a[1].param = op.a[2].param = -1;
    circ.id = 7100; circ.nqubits = 270; circ.nparams = 0; circ.nops = 1; circ.ops = &op;
    CHECK(c && hyq_compiler_run(c, &circ, NULL, 1, 0, &n) == HYQ_OK, "CX(0,265) on 300q line routes");
    if (c && n) {
        for (k = 0; k < n->nops; ++k) if (n->gate[k] == HYQ_CX && abs(n->q0[k] - n->q1[k]) != 1) ok = 0;
        CHECK(ok && abs(n->layout[0] - n->layout[265]) <= 265, "every routed CX is on a line edge");
    }
    hyq_compiler_destroy(c);
}

/* unroutable programs (r002 polemos #9) are HYQ_E_UNSUPPORTED on both Pass-1 paths: an interaction chain of 3 on
   two disconnected 2-qubit components, and any 2Q gate with npairs == 0 */
static void test_unroutable(void) {
    static const int32_t two[] = {0, 1, 2, 3};
    topo t; hyq_compile_options o; hyq_compiler *c; const hyq_native *n = NULL; hyq_circuit circ; hyq_op ops[2];
    int k, j;
    memset(ops, 0, sizeof(ops));
    for (k = 0; k < 2; ++k) for (j = 0; j < 3; ++j) ops[k].a[j].param = -1;
    ops[0].gate = HYQ_CX; ops[0].q[0] = 0; ops[0].q[1] = 1;
    ops[1].gate = HYQ_CX; ops[1].q[0] = 1; ops[1].q[1] = 2;
    hyq_compile_options_init(&o);
    topo_set(&t, "split", 4, B(HYQ_CX) | B(HYQ_SX) | B(HYQ_RZ) | B(HYQ_X), two, 2);
    c = hyq_compiler_new(&t.hw, &o);
    circ.id = 7200; circ.nqubits = 4; circ.nparams = 0; circ.nops = 2; circ.ops = ops;
    CHECK(c && hyq_compiler_run(c, &circ, NULL, 1, 0, &n) == HYQ_E_UNSUPPORTED, "3-chain on split 2+2 map is UNSUPPORTED");
    hyq_compiler_destroy(c);
    topo_set(&t, "nopairs", 3, B(HYQ_CX) | B(HYQ_SX) | B(HYQ_RZ) | B(HYQ_X), two, 0);
    c = hyq_compiler_new(&t.hw, &o);
    circ.id = 7201; circ.nqubits = 3; circ.nops = 1;
    CHECK(c && hyq_compiler_run(c, &circ, NULL, 1, 0, &n) == HYQ_E_UNSUPPORTED, "2Q gate with npairs == 0 is UNSUPPORTED");
    hyq_compiler_destroy(c);
}

/* r002 re-audit Wave-2 (P14, P15): parametric PRX-only lowering, component packing, Pass-1 cache with many tails */
static void test_wave2(void) {
    static const int32_t line[] = {0, 1}, map31[] = {0, 1, 1, 2}, map22[] = {0, 1, 2, 3};
    topo t; hyq_compile_options o; hyq_compiler *c; const hyq_native *n = NULL; hyq_circuit circ; hyq_op ops[8];
    double psi[2 * 4], th[2], anc, err; int k, j, lvl, fold, rep;
    const uint64_t rs_saved = rs; /* keep the downstream sweep's random stream unchanged */
    /* (1) CZ + PRX without RZ: parametric RZ / RY / U3 / RX lowered exactly (old: HYQ_E_UNSUPPORTED) */
    memset(ops, 0, sizeof(ops));
    for (k = 0; k < 8; ++k) for (j = 0; j < 3; ++j) ops[k].a[j] = ang(-1, 0, 0);
    ops[0].gate = HYQ_RZ; ops[0].q[0] = 0; ops[0].a[0] = ang(0, 1.0, 0.0);
    ops[1].gate = HYQ_RY; ops[1].q[0] = 0; ops[1].a[0] = ang(1, 1.3, 0.2);
    ops[2].gate = HYQ_U3; ops[2].q[0] = 1; ops[2].a[0] = ang(0, 1.0, 0.0); ops[2].a[1] = ang(1, 1.0, 0.0); ops[2].a[2] = ang(0, -1.0, 0.4);
    ops[3].gate = HYQ_CZ; ops[3].q[0] = 0; ops[3].q[1] = 1;
    ops[4].gate = HYQ_RX; ops[4].q[0] = 1; ops[4].a[0] = ang(1, -0.7, 0.0);
    ops[5].gate = HYQ_RZZ; ops[5].q[0] = 1; ops[5].q[1] = 0; ops[5].a[0] = ang(0, 2.0, -0.1);
    ops[6].gate = HYQ_H; ops[6].q[0] = 1;
    circ.id = 7300; circ.nqubits = 2; circ.nparams = 2; circ.nops = 7; circ.ops = ops;
    topo_set(&t, "prx_only_param", 2, B(HYQ_CZ) | B(HYQ_PRX), line, 1);
    for (lvl = 0; lvl <= 3; ++lvl) for (fold = 1; fold <= 3; fold += 2) {
        hyq_compile_options_init(&o); o.opt_level = lvl;
        c = hyq_compiler_new(&t.hw, &o);
        for (rep = 0; rep < 4; ++rep) {
            int rc, only = 1; size_t i;
            th[0] = urand() * 6.0 - 3.0; th[1] = urand() * 6.0 - 3.0;
            rc = c ? hyq_compiler_run(c, &circ, NULL, fold, 0, &n) : -99;
            CHECK(rc == HYQ_OK, "CZ+PRX parametric 1Q compiles (opt %d fold %d rc %d)", lvl, fold, rc);
            if (rc != HYQ_OK || exact_state(&circ, th, psi) != HYQ_OK) break;
            for (i = 0; i < n->nops; ++i) only &= n->gate[i] == HYQ_PRX || n->gate[i] == HYQ_CZ;
            anc = 0.0; err = compare(n, th, psi, &anc);
            CHECK(only && err < 1e-12 && anc < 1e-12, "CZ+PRX parametric exact (opt %d fold %d err %.2e native-only %d)", lvl, fold, err, only);
        }
        hyq_compiler_destroy(c);
    }
    /* (2) component packing: 2+2 logical pairs cannot sit on a 3+1 map; 3-chain on 3+1 and 2+2 on 2+2 can */
    memset(ops, 0, sizeof(ops));
    for (k = 0; k < 8; ++k) for (j = 0; j < 3; ++j) ops[k].a[j] = ang(-1, 0, 0);
    ops[0].gate = HYQ_CX; ops[0].q[0] = 0; ops[0].q[1] = 1;
    ops[1].gate = HYQ_CX; ops[1].q[0] = 2; ops[1].q[1] = 3;
    circ.id = 7310; circ.nqubits = 4; circ.nparams = 0; circ.nops = 2; circ.ops = ops;
    hyq_compile_options_init(&o);
    topo_set(&t, "map31", 4, B(HYQ_CX) | B(HYQ_SX) | B(HYQ_RZ) | B(HYQ_X), map31, 2);
    c = hyq_compiler_new(&t.hw, &o);
    CHECK(c && hyq_compiler_run(c, &circ, NULL, 1, 0, &n) == HYQ_E_UNSUPPORTED, "2+2 pairs on a 3+1 map are UNSUPPORTED");
    ops[1].q[0] = 1; ops[1].q[1] = 2; circ.id = 7311;
    CHECK(c && hyq_compiler_run(c, &circ, NULL, 1, 0, &n) == HYQ_OK, "3-chain on a 3+1 map routes");
    hyq_compiler_destroy(c);
    topo_set(&t, "map22", 4, B(HYQ_CX) | B(HYQ_SX) | B(HYQ_RZ) | B(HYQ_X), map22, 2);
    c = hyq_compiler_new(&t.hw, &o);
    ops[1].q[0] = 2; ops[1].q[1] = 3; circ.id = 7312;
    CHECK(c && hyq_compiler_run(c, &circ, NULL, 1, 0, &n) == HYQ_OK, "2+2 pairs on a 2+2 map route");
    hyq_compiler_destroy(c);
    /* (3) Pass-1 cache: 10 tails per body, folds interleaved fold-major (a 4-entry FIFO evicted every tail) */
    {
        enum { NT = 10 };
        hyq_op body[4], tails[NT][1]; hyq_circuit tc[NT]; int32_t lay[NT][5]; int f;
        memset(body, 0, sizeof(body));
        for (k = 0; k < 4; ++k) for (j = 0; j < 3; ++j) body[k].a[j] = ang(-1, 0, 0);
        body[0].gate = HYQ_CX; body[0].q[0] = 0; body[0].q[1] = 4;
        body[1].gate = HYQ_CX; body[1].q[0] = 1; body[1].q[1] = 3;
        body[2].gate = HYQ_CX; body[2].q[0] = 2; body[2].q[1] = 0;
        body[3].gate = HYQ_CX; body[3].q[0] = 4; body[3].q[1] = 1;
        circ.id = 7320; circ.nqubits = 5; circ.nparams = 0; circ.nops = 4; circ.ops = body;
        for (k = 0; k < NT; ++k) {
            tails[k][0] = mk1(k & 1 ? HYQ_H : HYQ_SX, k % 5);
            tc[k].id = 7400 + (uint64_t)k; tc[k].nqubits = 5; tc[k].nparams = 0; tc[k].nops = 1; tc[k].ops = tails[k];
        }
        hyq_compile_options_init(&o);
        c = hyq_compiler_new(&T_OURENSE.hw, &o);
        for (f = 0; f < 3; ++f) for (k = 0; k < NT; ++k) {
            const int rc = c ? hyq_compiler_run(c, &circ, &tc[k], 2 * f + 1, 0, &n) : -99;
            CHECK(rc == HYQ_OK, "cache: body + tail %d fold %d rc %d", k, 2 * f + 1, rc);
            if (rc != HYQ_OK) continue;
            for (j = 0; j < 5; ++j) {
                if (f == 0) lay[k][j] = n->layout[j];
                else CHECK(n->layout[j] == lay[k][j], "cache: tail %d fold %d layout[%d] %d drifted from %d", k, 2 * f + 1, j, n->layout[j], lay[k][j]);
            }
        }
        hyq_compiler_destroy(c);
    }
    rs = rs_saved;
}

int main(void) {
    topos_build();
#ifdef HYQ_HAVE_QISKIT_C
    printf("pass1: Qiskit C qk_transpile (HYQ_HAVE_QISKIT_C=1)\n");
#else
    printf("pass1: built-in C99 router (HYQ_HAVE_QISKIT_C undefined)\n");
#endif
    g_ref = hyq_ref_statevector_new(1);
    if (!g_ref) { printf("FAIL: hyq_ref_statevector_new\n"); return 1; }
    test_errors();
    test_fold_counts();
    test_tail();
    test_qasm_dd();
    test_twirl_keys();
    test_cache_content();
    test_native_variants();
    test_long_route();
    test_unroutable();
    test_wave2();
    sweep_state();
    g_ref->destroy(g_ref->self);
    printf("compile checks: %ld, failures: %d\n", g_checks, g_fail);
    if (g_fail) { printf("R002 KILL GATE: FAIL\n"); return 1; }
    printf("R002 KILL GATE: PASS\n");
    return 0;
}
