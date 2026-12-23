/* sim/tests/test_polemos_sim.c - r003 03_polemos adversarial probes (Carbon + Neon).
   Pure C99 through frozen include/hyq/sim.h + mock hyq_compile_fn (never includes compile/).
   One probe per process: ./test_polemos_sim <probe>. Driver: sim/tests/run_polemos_sim.sh. */
#include "hyq/core.h"
#include "hyq/device.h"
#include "hyq/sim.h"

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HOLDS(...) do { printf("HOLDS: " __VA_ARGS__); printf("\n"); return 0; } while (0)
#define BUG(...)   do { printf("BUG: "   __VA_ARGS__); printf("\n"); return 1; } while (0)
#define BIT(g)     (1u << (g))
#define PI         3.14159265358979323846

typedef struct {
    hyq_native nat;
    int        calls;
    int        fail_after;
    uint64_t   insts[16];
    int        ninst;
    int        mutate_n2q;
    hyq_native alt;
} mock_comp_t;

static int mock_compile_cb(void *self, const hyq_circuit *body, const hyq_circuit *tail,
                           int32_t fold, uint64_t twirl_instance, const hyq_native **out) {
    mock_comp_t *m = (mock_comp_t *)self;
    (void)body; (void)tail; (void)fold;
    if (m->ninst < 16) m->insts[m->ninst++] = twirl_instance;
    m->calls++;
    if (m->fail_after > 0 && m->calls > m->fail_after) return HYQ_E_BACKEND;
    if (m->mutate_n2q && twirl_instance != m->insts[0]) { *out = &m->alt; return HYQ_OK; }
    *out = &m->nat;
    return HYQ_OK;
}

static void kill_b(hyq_backend *b) { if (b) b->destroy(b->self); }

static void init_1q_hw(hyq_hardware *hw, double *T1, double *T2, double *T2s,
                      double *eps1, double *t1, double *ru, double *rd, double *freq) {
    memset(hw, 0, sizeof(*hw));
    hw->nqubits = 1;
    hw->native_mask = BIT(HYQ_X) | BIT(HYQ_RX) | BIT(HYQ_RZ) | BIT(HYQ_H);
    hw->virtual_rz = 1;
    hw->T1 = T1; hw->T2 = T2; hw->T2star = T2s;
    hw->eps1 = eps1; hw->t1 = t1; hw->ro_u = ru; hw->ro_d = rd; hw->freq_ghz = freq;
}

/* P01: Kraus cancellation in DENSITY_MAT at T2 == 2*T1 blows Tr(rho) to 2.25. */
static int p01_kraus_t2_eq_2t1(void) {
    double T1 = 1.0, T2 = 2.5, T2s = 2.5, eps1 = 1e-12, t1 = 0.0, ru = 0.0, rd = 0.0, freq = 5.0;
    double idle[2] = {3.0 * ldexp(1.0, -50), 0.0};
    int32_t gate[1] = {HYQ_X}, q0[1] = {0}, q1[1] = {0}, ab[1] = {-1}, lay[1] = {0};
    uint32_t fl[1] = {0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_backend *bp, *bd;
    hyq_circuit c = {1, 1, 0, 0, NULL};
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = {&c, NULL, NULL, HYQ_AVERAGES, 1, 0, 1, &ob};
    hyq_request req = {1, 1, &it};
    const hyq_reply *rp = NULL, *rdm = NULL;
    double vp, vd;

    init_1q_hw(&hw, &T1, &T2, &T2s, &eps1, &t1, &ru, &rd, &freq);
    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 1; mc.nat.nlogical = 1; mc.nat.nops = 1;
    mc.nat.gate = gate; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.idle_before = idle; mc.nat.layout = lay;

    hyq_sim_options_init(&opts);
    opts.cp_policy = HYQ_CP_CLIP_AER;
    opts.method = HYQ_SIM_PTM_PAULI;
    bp = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    opts.method = HYQ_SIM_DENSITY_MAT;
    bd = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    if (!bp || !bd) { kill_b(bp); kill_b(bd); BUG("sim_new returned NULL"); }
    if (bp->run(bp->self, &req, &rp) != HYQ_OK || bd->run(bd->self, &req, &rdm) != HYQ_OK) {
        char em1[128], em2[128];
        snprintf(em1, sizeof(em1), "%s", bp->error(bp->self));
        snprintf(em2, sizeof(em2), "%s", bd->error(bd->self));
        kill_b(bp); kill_b(bd); BUG("run failed: ptm='%s' dm='%s'", em1, em2);
    }
    vp = rp->results[0].mean[0]; vd = rdm->results[0].mean[0];
    kill_b(bp); kill_b(bd);
    if (fabs(vd) > 1.0 + 1e-12 || fabs(vp - vd) > 1e-12)
        BUG("T2=2*T1 Kraus blow-up: PTM=<Z>=%.15g, DM=<Z>=%.15g, diff=%.3e", vp, vd, fabs(vp - vd));
    HOLDS("T2=2*T1 Kraus stable (PTM=%.12g DM=%.12g)", vp, vd);
}

/* P02: Over-rotation denom(1.0) <= 0 (div-by-zero UBSan, CLIP_AER -7, unphysical p>1, RESCALE false -7). */
static int p02_overrot_neg_zero_denom(void) {
    double T1 = 2.0, T2 = 1.0, T2s = 1.0, eps1 = 0.01, t1 = 2.0 * log(2.0), ru = 0.0, rd = 0.0, freq = 5.0;
    int32_t gate[1] = {HYQ_X}, q0[1] = {0}, q1[1] = {0}, ab[1] = {-1}, lay[1] = {0};
    uint32_t fl[1] = {0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_backend *b;
    hyq_circuit c = {1, 1, 0, 0, NULL};
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = {&c, NULL, NULL, HYQ_AVERAGES, 1, 0, 1, &ob};
    hyq_request req = {1, 1, &it};
    const hyq_reply *rep = NULL;
    int rc;

    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 1; mc.nat.nlogical = 1; mc.nat.nops = 1;
    mc.nat.gate = gate; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.layout = lay;

    /* (a) denom == 0.0 (UBSan float-divide-by-zero if unguarded) */
    init_1q_hw(&hw, &T1, &T2, &T2s, &eps1, &t1, &ru, &rd, &freq);
    hyq_sim_options_init(&opts);
    opts.method = HYQ_SIM_PTM_PAULI; opts.cp_policy = HYQ_CP_CLIP_AER;
    opts.overrot_axis = HYQ_OVERROT_Z; opts.overrot_angle_rad = acos(-1.0);
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    rc = b ? b->run(b->self, &req, &rep) : -99;
    kill_b(b);
    if (rc != HYQ_OK) BUG("(a) denom==0 CP_CLIP_AER returned %d (expected HYQ_OK)", rc);

    /* (b) denom < 0 under CP_CLIP_AER */
    T2 = 1.001; T2s = 1.001;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    rc = b ? b->run(b->self, &req, &rep) : -99;
    kill_b(b);
    if (rc != HYQ_OK) BUG("(b) denom<0 CP_CLIP_AER returned %d (expected HYQ_OK)", rc);

    /* (c) unphysical p > 1 accepted under CP_STRICT */
    T1 = 50.0; T2 = 50.0; T2s = 50.0; t1 = 0.05; eps1 = 0.45;
    opts.cp_policy = HYQ_CP_STRICT; opts.overrot_axis = HYQ_OVERROT_XY; opts.overrot_angle_rad = PI;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    rc = b ? b->run(b->self, &req, &rep) : -99;
    kill_b(b);
    if (rc != HYQ_E_CALIBRATION) BUG("(c) CP_STRICT accepted eps1=0.45 < eps_floor=0.665 (p>1), rc=%d", rc);

    /* (d) non-monotone denom(kap) under CP_RESCALE_TIME */
    T1 = 2.0; T2 = 0.3; T2s = 0.3; t1 = 1.0; eps1 = (3.0 - 0.62) / 6.0;
    opts.cp_policy = HYQ_CP_RESCALE_TIME; opts.overrot_axis = HYQ_OVERROT_Z; opts.overrot_angle_rad = acos(-0.3);
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    rc = b ? b->run(b->self, &req, &rep) : -99;
    kill_b(b);
    if (rc != HYQ_OK) BUG("(d) reachable RESCALE_TIME returned %d", rc);

    HOLDS("overrot denom<=0 and non-monotone rescale OK");
}

/* P03: twirl_samples > 0 underbills cost, skips quote check on smp>=1, freezes inst across req.id. */
static int p03_twirl_samples_honesty_cost(void) {
    double T1[2] = {100, 100}, T2[2] = {100, 100}, e1[2] = {1e-3, 1e-3}, t1[2] = {0.03, 0.03};
    double ru[2] = {0, 0}, rd[2] = {0, 0}, e2[1] = {1e-2}, t2[1] = {0.3};
    int32_t pairs[2] = {0, 1};
    int32_t g[6] = {HYQ_CX, HYQ_CX, HYQ_CX, HYQ_CX, HYQ_CX, HYQ_CX};
    int32_t q0[6] = {0, 0, 0, 0, 0, 0}, q1[6] = {1, 1, 1, 1, 1, 1}, ab[6] = {-1,-1,-1,-1,-1,-1};
    uint32_t fl[6] = {HYQ_OP_FLAG_TWIRL_2Q, HYQ_OP_FLAG_TWIRL_2Q, HYQ_OP_FLAG_TWIRL_2Q,
                      HYQ_OP_FLAG_TWIRL_2Q, HYQ_OP_FLAG_TWIRL_2Q, HYQ_OP_FLAG_TWIRL_2Q};
    int32_t lay[2] = {0, 1};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_backend *b;
    hyq_circuit c = {1, 2, 0, 0, NULL};
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = {&c, NULL, NULL, HYQ_AVERAGES, 3, 0, 1, &ob};
    hyq_request req = {1, 1, &it};
    hyq_cost qc;
    const hyq_reply *rep = NULL;
    uint64_t r1[4];
    int i, same = 1;

    memset(&hw, 0, sizeof(hw));
    hw.nqubits = 2; hw.npairs = 1; hw.native_mask = BIT(HYQ_CX) | BIT(HYQ_RZ);
    hw.T1 = T1; hw.T2 = T2; hw.eps1 = e1; hw.t1 = t1; hw.ro_u = ru; hw.ro_d = rd;
    hw.pairs = pairs; hw.eps2 = e2; hw.t2 = t2;
    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 2; mc.nat.nlogical = 2; mc.nat.nops = 6;
    mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.layout = lay;

    hyq_sim_options_init(&opts);
    opts.method = HYQ_SIM_PTM_PAULI; opts.twirl_samples = 5;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 42);
    if (b->quote(b->self, &req, &qc) != HYQ_OK || b->run(b->self, &req, &rep) != HYQ_OK) {
        char em[128]; snprintf(em, sizeof(em), "%s", b->error(b->self));
        kill_b(b); BUG("twirl_samples=5 failed: %s", em);
    }
    if (qc.circuits != 5 || qc.two_qubit_gates != 30) {
        unsigned long long rc_c = (unsigned long long)rep->cost.circuits;
        unsigned long long rc_2 = (unsigned long long)rep->cost.two_qubit_gates;
        kill_b(b);
        BUG("twirl_samples=5 underbilled: quote=%llu circ / %llu 2Q, run=%llu circ / %llu 2Q (want 5 / 30)",
            (unsigned long long)qc.circuits, (unsigned long long)qc.two_qubit_gates, rc_c, rc_2);
    }
    kill_b(b);

    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 2; mc.nat.nlogical = 2; mc.nat.nops = 6;
    mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.layout = lay;
    opts.twirl_samples = 4;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 42);
    b->run(b->self, &req, &rep);
    for (i = 0; i < 4; ++i) r1[i] = mc.insts[i];
    mc.ninst = 0;
    req.id = 2;
    b->run(b->self, &req, &rep);
    for (i = 0; i < 4; ++i) if (mc.insts[i] != r1[i]) same = 0;
    kill_b(b);
    if (same) BUG("twirl_samples reused identical twirl_instance across req.id 1 vs 2");
    HOLDS("twirl_samples cost and req.id refresh OK");
}

/* P04: huge shots (2^61+1) quote==HYQ_OK then run throws std::length_error -> HYQ_E_BACKEND. */
static int p04_huge_shots_quote_vs_run(void) {
    double T1 = 100.0, T2 = 100.0, e1 = 1e-3, t1 = 0.03, ru = 0.0, rd = 0.0;
    int32_t g[1] = {HYQ_H}, q0[1] = {0}, q1[1] = {0}, ab[1] = {-1}, lay[1] = {0};
    uint32_t fl[1] = {0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_backend *b;
    hyq_circuit c = {1, 1, 0, 0, NULL};
    hyq_item it = {&c, NULL, NULL, HYQ_COUNTS, 1, (1ULL << 61) + 1, 0, NULL};
    hyq_request req = {1, 1, &it};
    hyq_cost qc;
    const hyq_reply *rep = NULL;
    int sq, sr;

    init_1q_hw(&hw, &T1, &T2, &T2, &e1, &t1, &ru, &rd, NULL);
    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 1; mc.nat.nlogical = 1; mc.nat.nops = 1;
    mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.layout = lay;
    hyq_sim_options_init(&opts);
    opts.method = HYQ_SIM_PTM_PAULI;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    sq = b->quote(b->self, &req, &qc);
    sr = b->run(b->self, &req, &rep);
    if (sq == HYQ_OK && sr != HYQ_OK) {
        char em[128];
        snprintf(em, sizeof(em), "%s", b->error(b->self));
        kill_b(b);
        BUG("quote() returned HYQ_OK on shots=2^61+1, then run() returned %d (%s)", sr, em);
    }
    kill_b(b);
    HOLDS("huge shots handled consistently (quote %d, run %d)", sq, sr);
}

/* P05: Malformed CSR ptr[] (heap OOB read) & duplicate layout[] (negative WHT prob). */
static int p05_malformed_csr_and_layout(void) {
    double T1[2] = {100, 100}, T2[2] = {100, 100}, e1[2] = {1e-3, 1e-3}, t1[2] = {0.03, 0.03};
    double ru[2] = {0, 0}, rd[2] = {0, 0};
    int32_t g[1] = {HYQ_RX}, q0[1] = {0}, q1[1] = {0}, ab[1] = {0}, lay[2] = {0, 0};
    int32_t ptr[3] = {0, 16, 0}, idx[1] = {0};
    double off[2] = {0.0, 0.0}, coef[1] = {1.0};
    uint32_t fl[1] = {0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_backend *b;
    hyq_circuit c = {1, 2, 1, 0, NULL};
    double th[1] = {0.5};
    hyq_item it = {&c, th, NULL, HYQ_COUNTS, 1, 100, 0, NULL};
    hyq_request req = {1, 1, &it};
    const hyq_reply *rep = NULL;
    int rc;

    memset(&hw, 0, sizeof(hw));
    hw.nqubits = 2; hw.native_mask = BIT(HYQ_RX) | BIT(HYQ_H);
    hw.T1 = T1; hw.T2 = T2; hw.eps1 = e1; hw.t1 = t1; hw.ro_u = ru; hw.ro_d = rd;

    /* (a) malformed non-monotone ptr[] = {0, 16, 0} */
    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 2; mc.nat.nlogical = 2; mc.nat.nparams = 1; mc.nat.nangles = 2; mc.nat.nops = 1;
    mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.ptr = ptr; mc.nat.idx = idx; mc.nat.coef = coef; mc.nat.off = off; mc.nat.layout = lay;
    lay[1] = 1;
    hyq_sim_options_init(&opts);
    opts.method = HYQ_SIM_PTM_PAULI;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    rc = b->run(b->self, &req, &rep);
    if (rc >= 0) { kill_b(b); BUG("(a) malformed CSR ptr={0,16,0} accepted with rc=%d", rc); }
    if (rc != HYQ_E_BACKEND) {
        char em[128]; snprintf(em, sizeof(em), "%s", b->error(b->self));
        kill_b(b); BUG("(a) unexpected rc=%d (%s)", rc, em);
    }
    kill_b(b);

    /* (b) duplicate layout = {0, 0} */
    g[0] = HYQ_H; ab[0] = -1; lay[0] = 0; lay[1] = 0;
    mc.nat.nangles = 0; mc.nat.ptr = NULL; mc.nat.off = NULL;
    c.id = 2;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    rc = b->run(b->self, &req, &rep);
    if (rc >= 0) { kill_b(b); BUG("(b) duplicate layout={0,0} accepted with rc=%d (corrupts WHT probs)", rc); }
    kill_b(b);
    HOLDS("malformed CSR and duplicate layout rejected");
}

/* P06: Non-finite hyq_angle shift/scale & temperature_k silently accepted with HYQ_OK. */
static int p06_nonfinite_angle_and_temp(void) {
    hyq_backend *sv = hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, 1, 1);
    hyq_op op;
    hyq_circuit c;
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    double th = 0.0;
    hyq_item it;
    hyq_request req;
    const hyq_reply *rep = NULL;
    int rc;

    memset(&op, 0, sizeof(op));
    op.gate = HYQ_RX; op.q[0] = 0; op.a[0].param = -1; op.a[0].shift = NAN;
    c.id = 1; c.nqubits = 1; c.nparams = 1; c.nops = 1; c.ops = &op;
    memset(&it, 0, sizeof(it));
    it.circuit = &c; it.theta = &th; it.kind = HYQ_AVERAGES; it.fold = 1; it.nobs = 1; it.obs = &ob;
    req.id = 1; req.nitems = 1; req.items = &it;
    rc = sv->run(sv->self, &req, &rep);
    if (rc == HYQ_OK) {
        double mv = rep->results[0].mean[0];
        kill_b(sv);
        BUG("(a) HYQ_RX shift=NAN returned HYQ_OK (mean=%g)", mv);
    }
    kill_b(sv);

    {
        double T1 = 100, T2 = 100, e1 = 1e-3, t1 = 0.03, ru = 0, rd = 0, freq = 5.0;
        hyq_hardware hw;
        hyq_sim_options opts;
        mock_comp_t mc;
        hyq_backend *b;
        hyq_op op2;
        init_1q_hw(&hw, &T1, &T2, &T2, &e1, &t1, &ru, &rd, &freq);
        hw.temperature_k = NAN;
        memset(&mc, 0, sizeof(mc));
        hyq_sim_options_init(&opts);
        opts.method = HYQ_SIM_PTM_PAULI;
        b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
        if (b) {
            int32_t g[1] = {HYQ_X}, q0[1] = {0}, q1[1] = {0}, ab[1] = {-1}, lay[1] = {0};
            uint32_t fl[1] = {0};
            mc.nat.nphysical = 1; mc.nat.nlogical = 1; mc.nat.nops = 1;
            mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
            mc.nat.op_flags = fl; mc.nat.layout = lay;
            memset(&op2, 0, sizeof(op2)); op2.gate = HYQ_X; op2.q[0] = 0;
            c.nops = 1; c.ops = &op2; it.shots = 0;
            rc = b->run(b->self, &req, &rep);
            kill_b(b);
            if (rc == HYQ_OK) BUG("(b) temperature_k=NAN silently returned HYQ_OK");
        }
    }
    HOLDS("non-finite angle and temperature_k rejected");
}

/* P07: Independent closed-form anchor (finite-T sign, DEPOL-THERMAL diff, non-CP DIRECT_PTM). */
static int p07_first_principles_anchor(void) {
    double T1 = 10.0, T2 = 12.0, e1 = 0.05, t1 = 0.5, ru = 0.0, rd = 0.0, freq = 5.0;
    double a = exp(-t1 / T1), b_v = exp(-t1 / T2), s = a + 2.0 * b_v;
    double lam = 3.0 * (1.0 - 2.0 * e1) / s, p = 1.0 - lam;
    double pe = 1.0 / (1.0 + exp(0.047992430733662212 * freq / 0.060));
    double want_diff = p * (1.0 - a) * (1.0 - 2.0 * pe);
    int32_t g[1] = {HYQ_X}, q0[1] = {0}, q1[1] = {0}, ab[1] = {-1}, lay[1] = {0};
    uint32_t fl[1] = {0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_backend *bd1, *bt1;
    hyq_circuit c = {1, 1, 0, 0, NULL};
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = {&c, NULL, NULL, HYQ_AVERAGES, 1, 0, 1, &ob};
    hyq_request req = {1, 1, &it};
    const hyq_reply *r1 = NULL, *r2 = NULL;
    double diff;

    init_1q_hw(&hw, &T1, &T2, &T2, &e1, &t1, &ru, &rd, &freq);
    hw.temperature_k = 0.060;
    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 1; mc.nat.nlogical = 1; mc.nat.nops = 1;
    mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.layout = lay;
    hyq_sim_options_init(&opts);
    opts.method = HYQ_SIM_PTM_PAULI; opts.noise_order = HYQ_NOISE_DEPOL_FIRST;
    bd1 = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    opts.noise_order = HYQ_NOISE_THERMAL_FIRST;
    bt1 = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    if (bd1->run(bd1->self, &req, &r1) != HYQ_OK || bt1->run(bt1->self, &req, &r2) != HYQ_OK) {
        char e1m[128], e2m[128];
        snprintf(e1m, sizeof(e1m), "%s", bd1->error(bd1->self));
        snprintf(e2m, sizeof(e2m), "%s", bt1->error(bt1->self));
        kill_b(bd1); kill_b(bt1);
        BUG("p07 run failed: '%s' / '%s'", e1m, e2m);
    }
    diff = r1->results[0].mean[0] - r2->results[0].mean[0];
    kill_b(bd1); kill_b(bt1);
    /* After X on |0> -> |1>, DEPOL_FIRST minus THERMAL_FIRST = p*(1-a)*(1-2*pe) */
    if (fabs(diff - want_diff) > 1e-13)
        BUG("DEPOL_FIRST - THERMAL_FIRST = %.15g vs closed-form %.15g", diff, want_diff);

    /* Non-CP Transpose PTM diag(1,1,-1,1) must fail with HYQ_E_CALIBRATION naming Q0 */
    {
        double gst[16] = {1,0,0,0, 0,1,0,0, 0,0,-1,0, 0,0,0,1};
        hw.gst_ptm1 = gst;
        opts.noise_order = HYQ_NOISE_DIRECT_PTM;
        bd1 = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
        if (!bd1 || bd1->run(bd1->self, &req, &r1) != HYQ_E_CALIBRATION || !strstr(bd1->error(bd1->self), "Q0")) {
            kill_b(bd1);
            BUG("non-CP transpose DIRECT_PTM did not return HYQ_E_CALIBRATION naming Q0");
        }
        kill_b(bd1);
    }
    HOLDS("closed-form DEPOL-THERMAL diff %.3e & non-CP Q0 check OK", diff);
}

/* P08: Reversed CX fusion, interior idle, mixed twirl, RZZ CSR rebind. */
static int p08_fusion_and_rzz_rebind(void) {
    double T1[2] = {50, 50}, T2[2] = {40, 40}, e1[2] = {1e-3, 2e-3}, t1[2] = {0.03, 0.03};
    double ru[2] = {0.01, 0.02}, rd[2] = {0.03, 0.01}, e2[2] = {1e-2, 1.5e-2}, t2[2] = {0.3, 0.35};
    int32_t pairs[4] = {0, 1, 1, 0};
    int32_t g[3] = {HYQ_CX, HYQ_CX, HYQ_RZZ};
    int32_t q0[3] = {0, 1, 0}, q1[3] = {1, 0, 1}, ab[3] = {-1, -1, 0};
    uint32_t fl[3] = {HYQ_OP_FLAG_TWIRL_2Q, 0, 0};
    double idle[6] = {0, 0, 0.1, 0, 0, 0.05};
    int32_t ptr[2] = {0, 2}, idx[2] = {0, 1};
    double coef[2] = {1.0, -2.0}, off[1] = {0.25};
    int32_t lay[2] = {1, 0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_backend *bp, *bd;
    hyq_circuit c = {5, 2, 2, 0, NULL};
    double th1[2] = {PI / 4.0, 0.0}, th2[2] = {0.13, -0.29};
    hyq_pauli pz = {0, 3, 1.0}, px = {3, 0, 1.0};
    hyq_observable obs[2] = {{1, &pz}, {1, &px}};
    hyq_item it = {&c, th1, NULL, HYQ_AVERAGES, 1, 0, 2, obs};
    hyq_request req = {1, 1, &it};
    const hyq_reply *rp = NULL, *rdm = NULL;
    double worst = 0.0;
    int t, o;

    memset(&hw, 0, sizeof(hw));
    hw.nqubits = 2; hw.npairs = 2; hw.native_mask = BIT(HYQ_CX) | BIT(HYQ_RZZ);
    hw.T1 = T1; hw.T2 = T2; hw.eps1 = e1; hw.t1 = t1; hw.ro_u = ru; hw.ro_d = rd;
    hw.pairs = pairs; hw.eps2 = e2; hw.t2 = t2;
    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 2; mc.nat.nlogical = 2; mc.nat.nparams = 2; mc.nat.nangles = 1; mc.nat.nops = 3;
    mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.idle_before = idle; mc.nat.ptr = ptr;
    mc.nat.idx = idx; mc.nat.coef = coef; mc.nat.off = off; mc.nat.layout = lay;

    hyq_sim_options_init(&opts);
    opts.method = HYQ_SIM_PTM_PAULI;
    bp = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    opts.method = HYQ_SIM_DENSITY_MAT;
    bd = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    for (t = 0; t < 2; ++t) {
        it.theta = t ? th2 : th1;
        req.id = (uint64_t)(t + 1);
        bp->run(bp->self, &req, &rp);
        bd->run(bd->self, &req, &rdm);
        for (o = 0; o < 2; ++o) {
            double d = fabs(rp->results[0].mean[o] - rdm->results[0].mean[o]);
            if (d > worst) worst = d;
        }
    }
    kill_b(bp); kill_b(bd);
    if (mc.calls != 2) BUG("expected 2 compile calls (1 PTM + 1 DM), got %d", mc.calls);
    if (worst > 1e-12) BUG("fusion/RZZ rebind worst diff %.3e", worst);
    HOLDS("reversed CX + idle + RZZ CSR rebind diff %.2e (1 compile/backend)", worst);
}

/* P09: 9Q physical, 5 active, untouched spectator with readout, cache_block_qubits sweep. */
static int p09_spectators_and_cache_blocks(void) {
    double T1[9], T2[9], e1[9], t1[9], ru[9], rd[9], e2[2] = {0.01, 0.012}, t2[2] = {0.3, 0.3};
    int32_t pairs[4] = {8, 5, 1, 6};
    int32_t g[3] = {HYQ_H, HYQ_CX, HYQ_CX};
    int32_t q0[3] = {8, 8, 1}, q1[3] = {0, 5, 6}, ab[3] = {-1, -1, -1}, lay[3] = {8, 2, 5};
    uint32_t fl[3] = {0, 0, 0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_circuit c = {1, 3, 0, 0, NULL};
    hyq_pauli pz = {0, 7, 1.0};
    hyq_observable ob = {1, &pz};
    hyq_item it = {&c, NULL, NULL, HYQ_AVERAGES, 1, 0, 1, &ob};
    hyq_request req = {1, 1, &it};
    const hyq_reply *rp = NULL, *rdm = NULL;
    hyq_backend *bd, *bp;
    double ref_v, worst = 0.0;
    int i, ks[5] = {1, 2, 3, 5, 10};

    for (i = 0; i < 9; ++i) {
        T1[i] = 50.0; T2[i] = 40.0; e1[i] = 1e-3; t1[i] = 0.03;
        ru[i] = 0.01 + 0.002 * i; rd[i] = 0.02 + 0.001 * i;
    }
    memset(&hw, 0, sizeof(hw));
    hw.nqubits = 9; hw.npairs = 2; hw.native_mask = BIT(HYQ_H) | BIT(HYQ_CX);
    hw.T1 = T1; hw.T2 = T2; hw.eps1 = e1; hw.t1 = t1; hw.ro_u = ru; hw.ro_d = rd;
    hw.pairs = pairs; hw.eps2 = e2; hw.t2 = t2;
    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 9; mc.nat.nlogical = 3; mc.nat.nops = 3;
    mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.idle_before = NULL; mc.nat.layout = lay;

    hyq_sim_options_init(&opts);
    opts.method = HYQ_SIM_DENSITY_MAT;
    bd = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    bd->run(bd->self, &req, &rdm);
    ref_v = rdm->results[0].mean[0];
    kill_b(bd);

    for (i = 0; i < 5; ++i) {
        double d;
        opts.method = HYQ_SIM_PTM_PAULI;
        opts.cache_block_qubits = ks[i];
        opts.nthreads = (i % 2) ? 4 : 1;
        bp = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
        if (!bp || bp->run(bp->self, &req, &rp) != HYQ_OK) { kill_b(bp); BUG("k=%d failed", ks[i]); }
        d = fabs(rp->results[0].mean[0] - ref_v);
        if (d > worst) worst = d;
        kill_b(bp);
    }
    if (worst > 1e-12) BUG("spectator/cache_block worst diff %.3e", worst);
    HOLDS("9Q spectator + k={1,2,3,5,10} diff %.2e", worst);
}

/* P10: Catastrophic cancellation in diagonal variance on 1e8*I + Z0. */
static int p10_var_cancel_and_sv_share(void) {
    hyq_backend *sv = hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, 1, 7);
    hyq_op op;
    hyq_circuit c;
    hyq_pauli terms[2] = {{0, 0, 1e8}, {0, 1, 1.0}};
    hyq_observable ob = {2, terms};
    hyq_item it;
    hyq_request req;
    const hyq_reply *rep = NULL;
    double var, want = 1.0 / 4096.0;

    memset(&op, 0, sizeof(op));
    op.gate = HYQ_H; op.q[0] = 0;
    c.id = 1; c.nqubits = 1; c.nparams = 0; c.nops = 1; c.ops = &op;
    memset(&it, 0, sizeof(it));
    it.circuit = &c; it.kind = HYQ_AVERAGES; it.fold = 1; it.shots = 4096; it.nobs = 1; it.obs = &ob;
    req.id = 1; req.nitems = 1; req.items = &it;
    sv->run(sv->self, &req, &rep);
    var = rep->results[0].var[0];
    kill_b(sv);
    if (!(var > 0.5 * want && var < 2.0 * want))
        BUG("diagonal variance cancelled on 1e8*I + Z0: got %.6e (want ~%.6e)", var, want);
    HOLDS("diagonal variance accurate (%.3e vs %.3e)", var, want);
}

/* P11: relax_params expm1(+tau*(2/t2 - 1/T1)) overflow -> NaN state (370us) & 1.8e-2 trace loss (400us). */
static int p11_kraus_dephasing_overflow_nan(void) {
    double T1 = 100.0, T2 = 20.0, T2s = 1.0, eps1 = 1e-3, t1 = 0.0, ru = 0.0, rd = 0.0, freq = 5.0;
    double taus[2] = {370.0, 400.0};
    int32_t gate[2] = {HYQ_X, HYQ_Z}, q0[2] = {0, 0}, q1[2] = {0, 0}, ab[2] = {-1, -1}, lay[1] = {0};
    uint32_t fl[2] = {0, 0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_circuit c = {1, 1, 0, 0, NULL};
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = {&c, NULL, NULL, HYQ_AVERAGES, 1, 0, 1, &ob};
    hyq_request req = {1, 1, &it};
    int k;

    init_1q_hw(&hw, &T1, &T2, &T2s, &eps1, &t1, &ru, &rd, &freq);
    for (k = 0; k < 2; ++k) {
        double idle[4] = {0.0, 0.0, 0.0, 0.0};
        hyq_backend *bp, *bd;
        const hyq_reply *rp = NULL, *rdm = NULL;
        double vp, vd;
        idle[2] = taus[k];
        memset(&mc, 0, sizeof(mc));
        mc.nat.nphysical = 1; mc.nat.nlogical = 1; mc.nat.nops = 2;
        mc.nat.gate = gate; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
        mc.nat.op_flags = fl; mc.nat.idle_before = idle; mc.nat.layout = lay;
        hyq_sim_options_init(&opts);
        opts.method = HYQ_SIM_PTM_PAULI;
        bp = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
        opts.method = HYQ_SIM_DENSITY_MAT;
        bd = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
        if (!bp || !bd || bp->run(bp->self, &req, &rp) != HYQ_OK || bd->run(bd->self, &req, &rdm) != HYQ_OK) {
            kill_b(bp); kill_b(bd); BUG("run failed at tau=%g", taus[k]);
        }
        vp = rp->results[0].mean[0]; vd = rdm->results[0].mean[0];
        kill_b(bp); kill_b(bd);
        if (!isfinite(vd) || fabs(vp - vd) > 1e-12)
            BUG("tau=%g dephasing Kraus broken: PTM=%.15g DM=%.15g diff=%.3e", taus[k], vp, vd, fabs(vp - vd));
    }
    HOLDS("long dephasing idle (370us, 400us) finite and PTM==DM <= 1e-12");
}

/* P12: Signed 32-bit overflow in get_plan (ang_base[i] = INT32_MAX) -> UBSan abort / OOB Segfault. */
static int p12_native_ang_base_int32_overflow(void) {
    double T1 = 100.0, T2 = 100.0, e1 = 1e-3, t1 = 0.03, ru = 0.0, rd = 0.0;
    int32_t g[1] = {HYQ_RX}, q0[1] = {0}, q1[1] = {0}, ab[1] = {INT32_MAX}, lay[1] = {0};
    int32_t ptr[2] = {0, 0};
    double off[1] = {0.5};
    uint32_t fl[1] = {0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_backend *b;
    hyq_circuit c = {1, 1, 0, 0, NULL};
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = {&c, NULL, NULL, HYQ_AVERAGES, 1, 0, 1, &ob};
    hyq_request req = {1, 1, &it};
    const hyq_reply *rep = NULL;
    int rc;

    init_1q_hw(&hw, &T1, &T2, &T2, &e1, &t1, &ru, &rd, NULL);
    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 1; mc.nat.nlogical = 1; mc.nat.nangles = 1; mc.nat.nops = 1;
    mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.ptr = ptr; mc.nat.off = off; mc.nat.layout = lay;
    hyq_sim_options_init(&opts);
    opts.method = HYQ_SIM_PTM_PAULI;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    rc = b->run(b->self, &req, &rep);
    kill_b(b);
    if (rc != HYQ_E_BACKEND) BUG("ang_base=INT32_MAX returned %d (expected HYQ_E_BACKEND)", rc);
    HOLDS("ang_base=INT32_MAX cleanly rejected without overflow");
}

/* P13: 2Q calibrate() div-by-zero UBSan & 0/0=NaN silent poisoning when s0==0 or s1==0. */
static int p13_2q_long_gate_divzero_nan(void) {
    double T1[2] = {1.0, 1.0}, T2[2] = {1.0, 1.0}, e1[2] = {1e-3, 1e-3}, t1[2] = {0.01, 0.01};
    double ru[2] = {0.0, 0.0}, rd[2] = {0.0, 0.0}, e2[1] = {0.01}, t2[1] = {1000.0};
    int32_t pairs[2] = {0, 1}, g[1] = {HYQ_CX}, q0[1] = {0}, q1[1] = {1}, ab[1] = {-1}, lay[2] = {0, 1};
    uint32_t fl[1] = {0};
    hyq_hardware hw;
    mock_comp_t mc;
    hyq_sim_options opts;
    hyq_backend *b, *bd;
    hyq_circuit c = {1, 2, 0, 0, NULL};
    hyq_pauli z0 = {0, 1, 1.0};
    hyq_observable ob = {1, &z0};
    hyq_item it = {&c, NULL, NULL, HYQ_AVERAGES, 1, 0, 1, &ob};
    hyq_request req = {1, 1, &it};
    const hyq_reply *rep = NULL, *rdm = NULL;
    int rc;

    memset(&hw, 0, sizeof(hw));
    hw.nqubits = 2; hw.npairs = 1; hw.native_mask = BIT(HYQ_CX);
    hw.T1 = T1; hw.T2 = T2; hw.eps1 = e1; hw.t1 = t1; hw.ro_u = ru; hw.ro_d = rd;
    hw.pairs = pairs; hw.eps2 = e2; hw.t2 = t2;
    memset(&mc, 0, sizeof(mc));
    mc.nat.nphysical = 2; mc.nat.nlogical = 2; mc.nat.nops = 1;
    mc.nat.gate = g; mc.nat.q0 = q0; mc.nat.q1 = q1; mc.nat.ang_base = ab;
    mc.nat.op_flags = fl; mc.nat.layout = lay;

    /* (a) CORRELATED_DEPOL s0=s1=0 under CP_CLIP_AER (Clang UBSan float-divide-by-zero if unguarded) */
    hyq_sim_options_init(&opts);
    opts.method = HYQ_SIM_PTM_PAULI; opts.two_q_noise_model = HYQ_2Q_CORRELATED_DEPOL;
    opts.cp_policy = HYQ_CP_CLIP_AER;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    rc = b ? b->run(b->self, &req, &rep) : -99;
    if (rc != HYQ_OK || !isfinite(rep->results[0].mean[0])) { kill_b(b); BUG("(a) CORRELATED s0=s1=0 CLIP_AER failed rc=%d", rc); }
    kill_b(b);

    /* (b) LOCAL_DEPOL s0=s1=0 under CP_STRICT (0/0=NaN bypassed bounds and returned HYQ_OK with NaN!) */
    opts.two_q_noise_model = HYQ_2Q_LOCAL_DEPOL; opts.cp_policy = HYQ_CP_STRICT;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    rc = b ? b->run(b->self, &req, &rep) : -99;
    kill_b(b);
    if (rc != HYQ_E_CALIBRATION) BUG("(b) LOCAL_DEPOL s0=s1=0 CP_STRICT returned %d instead of -7", rc);

    /* (c) LOCAL_DEPOL asymmetric s0>2, s1==0 (reachable, not sub-floor: qa=0 -> 0/0=NaN in standard quadratic!) */
    T1[0] = 1000.0; T2[0] = 1000.0; T1[1] = 0.5; T2[1] = 0.5; e1[1] = 0.02; t2[0] = 500.0; e2[0] = 0.70;
    b = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    opts.method = HYQ_SIM_DENSITY_MAT;
    bd = hyq_sim_noisy_new(&hw, &opts, mock_compile_cb, &mc, 1);
    if (!b || !bd || b->run(b->self, &req, &rep) != HYQ_OK || bd->run(bd->self, &req, &rdm) != HYQ_OK) {
        kill_b(b); kill_b(bd); BUG("(c) asymmetric LOCAL_DEPOL reachable case failed");
    }
    if (!isfinite(rep->results[0].mean[0]) || fabs(rep->results[0].mean[0] - rdm->results[0].mean[0]) > 1e-12) {
        double vp = rep->results[0].mean[0], vd = rdm->results[0].mean[0];
        kill_b(b); kill_b(bd); BUG("(c) asymmetric LOCAL_DEPOL s1==0 NaN/mismatch: PTM=%g DM=%g", vp, vd);
    }
    kill_b(b); kill_b(bd);
    HOLDS("2Q long-gate s0=0 / s1=0 div-by-zero and Citardauq root OK");
}

typedef struct { const char *name; int (*fn)(void); } probe_t;
static const probe_t k_probes[] = {
    {"P01_kraus_t2_eq_2t1", p01_kraus_t2_eq_2t1},
    {"P02_overrot_neg_zero_denom", p02_overrot_neg_zero_denom},
    {"P03_twirl_samples_honesty_cost", p03_twirl_samples_honesty_cost},
    {"P04_huge_shots_quote_vs_run", p04_huge_shots_quote_vs_run},
    {"P05_malformed_csr_and_layout", p05_malformed_csr_and_layout},
    {"P06_nonfinite_angle_and_temp", p06_nonfinite_angle_and_temp},
    {"P07_first_principles_anchor", p07_first_principles_anchor},
    {"P08_fusion_and_rzz_rebind", p08_fusion_and_rzz_rebind},
    {"P09_spectators_and_cache_blocks", p09_spectators_and_cache_blocks},
    {"P10_var_cancel_and_sv_share", p10_var_cancel_and_sv_share},
    {"P11_kraus_dephasing_overflow_nan", p11_kraus_dephasing_overflow_nan},
    {"P12_native_ang_base_int32_overflow", p12_native_ang_base_int32_overflow},
    {"P13_2q_long_gate_divzero_nan", p13_2q_long_gate_divzero_nan}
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
