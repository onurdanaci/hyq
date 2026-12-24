/* Adversarial r014 Polemos probe (C99, frozen public ABI only): reproduces BLOCKER-01 & BLOCKER-02. */
#include "hyq/sim.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int32_t gate[64], q0[64], q1[64], ab[64], ptr[65], lay[4];
    uint32_t fl[64];
    double idl[128], off[64];
    double rz_idle;
    hyq_native nat;
} p_mock_t;

static int is2q_g(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int nang_g(int32_t g) { return (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ) ? 1 : 0; }

static int p_cb(void *self, const hyq_circuit *b, const hyq_circuit *t, int32_t fold, uint64_t inst, const hyq_native **out) {
    p_mock_t *m = (p_mock_t *)self;
    size_t i; int k; int32_t na = 0;
    (void)t; (void)fold; (void)inst;
    m->ptr[0] = 0;
    for (i = 0; i < b->nops; ++i) {
        const hyq_op *o = &b->ops[i];
        m->gate[i] = o->gate; m->q0[i] = o->q[0]; m->q1[i] = is2q_g(o->gate) ? o->q[1] : -1;
        m->fl[i] = 0; m->ab[i] = -1;
        m->idl[2 * i] = (o->gate == HYQ_RZ) ? m->rz_idle : 0.0;
        m->idl[2 * i + 1] = 0.0;
        if (nang_g(o->gate)) { m->ab[i] = na; m->off[na] = o->a[0].shift; ++na; m->ptr[na] = 0; }
    }
    for (k = 0; k < b->nqubits; ++k) m->lay[k] = k;
    memset(&m->nat, 0, sizeof(m->nat));
    m->nat.nphysical = b->nqubits; m->nat.nlogical = b->nqubits; m->nat.nparams = 0;
    m->nat.nangles = na; m->nat.nops = b->nops;
    m->nat.gate = m->gate; m->nat.q0 = m->q0; m->nat.q1 = m->q1; m->nat.ang_base = m->ab;
    m->nat.op_flags = m->fl; m->nat.idle_before = m->idl; m->nat.ptr = m->ptr; m->nat.off = m->off;
    m->nat.layout = m->lay;
    *out = &m->nat;
    return HYQ_OK;
}

static hyq_op mk_op(int32_t g, int32_t q0, int32_t q1) {
    hyq_op o; memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    o.a[0].param = -1; o.a[1].param = -1; o.a[2].param = -1;
    return o;
}

int main(void) {
    int fails = 0;
    const uint64_t SH = 20000;

    /* ---- P1: BLOCKER-01 (tj_chan unflushed jump on Bell |Phi+> under T1 relaxation) ---- */
    {
        double T1[2] = {1.0, 1.0}, T2[2] = {2.0, 2.0}, d1[2] = {0.0, 0.0}, e1[2] = {0.0, 0.0};
        double ru[2] = {0.0, 0.0}, rd[2] = {0.0, 0.0}, d2[1] = {0.0}, e2[1] = {0.0};
        int32_t pairs[2] = {0, 1};
        hyq_hardware hw; hyq_sim_options o; p_mock_t m;
        hyq_op ops[4]; hyq_circuit c;
        hyq_pauli pz = {0, 3, 1.0}, px = {3, 0, 1.0};
        hyq_observable obs[2] = {{1, &pz}, {1, &px}};
        hyq_item it; hyq_request rq; const hyq_reply *rp = NULL;
        hyq_backend *bd, *bt;
        double ref_zz, qwc_zz, qwc_sd, bern_zz, bern_sd, p00 = 0.0;
        size_t k;

        memset(&hw, 0, sizeof(hw)); memset(&m, 0, sizeof(m));
        m.rz_idle = log(2.0);
        hw.nqubits = 2; hw.npairs = 1; hw.native_mask = 0x1ffffu; hw.virtual_rz = 1;
        hw.T1 = T1; hw.T2 = T2; hw.T2star = T2; hw.t1 = d1; hw.eps1 = e1;
        hw.ro_u = ru; hw.ro_d = rd; hw.pairs = pairs; hw.t2 = d2; hw.eps2 = e2;

        ops[0] = mk_op(HYQ_H, 0, 0);
        ops[1] = mk_op(HYQ_CX, 0, 1);
        ops[2] = mk_op(HYQ_RZ, 0, 0);
        ops[3] = mk_op(HYQ_RZ, 1, 0);
        c.id = 101; c.nqubits = 2; c.nparams = 0; c.nops = 4; c.ops = ops;

        hyq_sim_options_init(&o);
        o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&hw, &o, p_cb, &m, 11);
        o.method = HYQ_SIM_TRAJECTORIES; bt = hyq_sim_noisy_new(&hw, &o, p_cb, &m, 12);

        memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it.circuit = &c; it.kind = HYQ_AVERAGES; it.fold = 1; it.shots = 0; it.nobs = 1; it.obs = obs;
        rq.id = 1; rq.nitems = 1; rq.items = &it;
        bd->run(bd->self, &rq, &rp); ref_zz = rp->results[0].mean[0];

        it.shots = SH; rq.id = 2;
        bt->run(bt->self, &rq, &rp); qwc_zz = rp->results[0].mean[0]; qwc_sd = sqrt(rp->results[0].var[0]);

        it.nobs = 2; rq.id = 3;
        bt->run(bt->self, &rq, &rp); bern_zz = rp->results[0].mean[0]; bern_sd = sqrt(rp->results[0].var[0]);

        it.kind = HYQ_COUNTS; it.nobs = 0; it.obs = NULL; rq.id = 4;
        bt->run(bt->self, &rq, &rp);
        for (k = 0; k < rp->results[0].nkeys; ++k)
            if (rp->results[0].keys[k] == 0) p00 = (double)rp->results[0].counts[k] / (double)SH;

        printf("[P1 tj_chan Bell T1] DM <ZZ>=%.5f | TRAJ QWC=%.5f (sd=%.4f) | Bern=%.5f (sd=%.4f) | P(00)=%.5f (exact 0.62500)\n",
               ref_zz, qwc_zz, qwc_sd, bern_zz, bern_sd, p00);
        if (fabs(qwc_zz - ref_zz) > 4.0 * qwc_sd || fabs(bern_zz - ref_zz) > 4.0 * bern_sd || fabs(p00 - 0.625) > 0.02) {
            printf("  -> P1 FAIL (unflushed non-unitary 1Q Kraus jump in tj_chan)\n");
            ++fails;
        }
        bd->destroy(bd->self); bt->destroy(bt->self);
    }

    /* ---- P2: BLOCKER-01 (multi-layer dead ||psi||^2==0 trace loss in analytic_shots == 1) ---- */
    {
        double T1[2] = {1.0, 1.0}, T2[2] = {2.0, 2.0}, d1[2] = {0.0, 0.0}, e1[2] = {0.35, 0.35};
        double ru[2] = {0.0, 0.0}, rd[2] = {0.0, 0.0}, d2[1] = {0.0}, e2[1] = {0.0};
        int32_t pairs[2] = {0, 1};
        hyq_hardware hw; hyq_sim_options o; p_mock_t m;
        hyq_op ops[7]; hyq_circuit c;
        hyq_pauli pz0 = {0, 1, 1.0}; hyq_observable ob = {1, &pz0};
        hyq_item it; hyq_request rq; const hyq_reply *rp = NULL;
        hyq_backend *bd, *ba;
        double ref_z0, an_z0, an_sd;

        memset(&hw, 0, sizeof(hw)); memset(&m, 0, sizeof(m));
        m.rz_idle = 12.0;
        hw.nqubits = 2; hw.npairs = 1; hw.native_mask = 0x1ffffu; hw.virtual_rz = 1;
        hw.T1 = T1; hw.T2 = T2; hw.T2star = T2; hw.t1 = d1; hw.eps1 = e1;
        hw.ro_u = ru; hw.ro_d = rd; hw.pairs = pairs; hw.t2 = d2; hw.eps2 = e2;

        ops[0] = mk_op(HYQ_H, 0, 0);
        ops[1] = mk_op(HYQ_X, 1, 0);
        ops[2] = mk_op(HYQ_CX, 0, 1);
        ops[3] = mk_op(HYQ_Z, 0, 0);
        ops[4] = mk_op(HYQ_Z, 1, 0);
        ops[5] = mk_op(HYQ_CX, 0, 1);
        ops[6] = mk_op(HYQ_RZ, 0, 0);
        c.id = 102; c.nqubits = 2; c.nparams = 0; c.nops = 7; c.ops = ops;

        hyq_sim_options_init(&o);
        o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&hw, &o, p_cb, &m, 21);
        o.method = HYQ_SIM_TRAJECTORIES; o.analytic_shots = 1; ba = hyq_sim_noisy_new(&hw, &o, p_cb, &m, 22);

        memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it.circuit = &c; it.kind = HYQ_AVERAGES; it.fold = 1; it.shots = 0; it.nobs = 1; it.obs = &ob;
        rq.id = 1; rq.nitems = 1; rq.items = &it;
        bd->run(bd->self, &rq, &rp); ref_z0 = rp->results[0].mean[0];

        it.shots = SH; rq.id = 2;
        ba->run(ba->self, &rq, &rp); an_z0 = rp->results[0].mean[0]; an_sd = sqrt(rp->results[0].var[0]);

        printf("[P2 analytic_shots trace loss] DM <Z0>=%.5f | TRAJ analytic <Z0>=%.5f (sd=%.5f)\n", ref_z0, an_z0, an_sd);
        if (fabs(an_z0 - ref_z0) > (4.0 * an_sd > 0.015 ? 4.0 * an_sd : 0.015)) {
            printf("  -> P2 FAIL (ensemble trace loss from dead ||psi||^2==0 trajectories)\n");
            ++fails;
        }
        bd->destroy(bd->self); ba->destroy(ba->self);
    }

    /* ---- P3: BLOCKER-01 (tj_kraus d==2 unflushed 1Q DIRECT_PTM jump) ---- */
    {
        double T1[2] = {100.0, 100.0}, T2[2] = {100.0, 100.0}, d1[2] = {0.1, 0.1};
        double ru[2] = {0.0, 0.0}, rd[2] = {0.0, 0.0}, d2[1] = {0.1};
        double g1[32] = {0}, g2[256] = {0};
        int32_t pairs[2] = {0, 1};
        hyq_hardware hw; hyq_sim_options o; p_mock_t m;
        hyq_op ops[4]; hyq_circuit c;
        hyq_pauli pz = {0, 3, 1.0}; hyq_observable ob = {1, &pz};
        hyq_item it; hyq_request rq; const hyq_reply *rp = NULL;
        hyq_backend *bd, *bt;
        double ref_zz, got_zz, got_sd;
        int q, i;

        for (q = 0; q < 2; ++q) {
            double *R = g1 + 16 * q;
            R[0] = 1.0; R[5] = sqrt(0.5); R[10] = sqrt(0.5); R[12] = 0.5; R[15] = 0.5;
        }
        for (i = 0; i < 16; ++i) g2[i * 17] = 1.0;

        memset(&hw, 0, sizeof(hw)); memset(&m, 0, sizeof(m));
        hw.nqubits = 2; hw.npairs = 1; hw.native_mask = 0x1ffffu; hw.virtual_rz = 1;
        hw.T1 = T1; hw.T2 = T2; hw.t1 = d1; hw.ro_u = ru; hw.ro_d = rd;
        hw.pairs = pairs; hw.t2 = d2; hw.gst_ptm1 = g1; hw.gst_ptm2 = g2;

        ops[0] = mk_op(HYQ_H, 0, 0);
        ops[1] = mk_op(HYQ_CX, 0, 1);
        ops[2] = mk_op(HYQ_X, 0, 0);
        ops[3] = mk_op(HYQ_X, 1, 0);
        c.id = 103; c.nqubits = 2; c.nparams = 0; c.nops = 4; c.ops = ops;

        hyq_sim_options_init(&o); o.noise_order = HYQ_NOISE_DIRECT_PTM;
        o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&hw, &o, p_cb, &m, 31);
        o.method = HYQ_SIM_TRAJECTORIES; bt = hyq_sim_noisy_new(&hw, &o, p_cb, &m, 32);

        memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it.circuit = &c; it.kind = HYQ_AVERAGES; it.fold = 1; it.shots = 0; it.nobs = 1; it.obs = &ob;
        rq.id = 1; rq.nitems = 1; rq.items = &it;
        bd->run(bd->self, &rq, &rp); ref_zz = rp->results[0].mean[0];

        it.shots = SH; rq.id = 2;
        bt->run(bt->self, &rq, &rp); got_zz = rp->results[0].mean[0]; got_sd = sqrt(rp->results[0].var[0]);

        printf("[P3 tj_kraus 1Q DIRECT_PTM] DM <ZZ>=%.5f | TRAJ <ZZ>=%.5f (sd=%.4f)\n", ref_zz, got_zz, got_sd);
        if (fabs(got_zz - ref_zz) > 4.0 * got_sd) {
            printf("  -> P3 FAIL (unflushed non-unitary 1Q DIRECT_PTM jump in tj_kraus)\n");
            ++fails;
        }
        bd->destroy(bd->self); bt->destroy(bt->self);
    }

    /* ---- P4: BLOCKER-02 (Trap #33 subnormal complex Jacobi non-unitarity on 1Q DIRECT_PTM) ---- */
    {
        const double tmin = DBL_MIN * DBL_EPSILON;
        double T1[1] = {100.0}, T2[1] = {100.0}, d1[1] = {0.1}, ru[1] = {0.0}, rd[1] = {0.0};
        double g1[16] = {
            1.0,       0.0,   0.0,  0.0,
            2 * tmin,  0.90,  0.05, 0.0,
           -2 * tmin, -0.05,  0.90, 0.0,
            0.0,       0.0,   0.0,  0.95
        };
        hyq_hardware hw; hyq_sim_options o; p_mock_t m;
        hyq_op ops[16]; hyq_circuit c;
        hyq_pauli px0 = {1, 0, 1.0}; hyq_observable ob = {1, &px0};
        hyq_item it; hyq_request rq; const hyq_reply *rp = NULL;
        hyq_backend *bd, *bt;
        double ref_x, got_x, got_sd;
        int i;

        memset(&hw, 0, sizeof(hw)); memset(&m, 0, sizeof(m));
        hw.nqubits = 1; hw.npairs = 0; hw.native_mask = 0x1ffffu; hw.virtual_rz = 1;
        hw.T1 = T1; hw.T2 = T2; hw.t1 = d1; hw.ro_u = ru; hw.ro_d = rd; hw.gst_ptm1 = g1;

        ops[0] = mk_op(HYQ_H, 0, 0);
        for (i = 1; i < 16; ++i) ops[i] = mk_op(HYQ_X, 0, 0);
        c.id = 104; c.nqubits = 1; c.nparams = 0; c.nops = 16; c.ops = ops;

        hyq_sim_options_init(&o); o.noise_order = HYQ_NOISE_DIRECT_PTM;
        o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&hw, &o, p_cb, &m, 41);
        o.method = HYQ_SIM_TRAJECTORIES; bt = hyq_sim_noisy_new(&hw, &o, p_cb, &m, 42);

        memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it.circuit = &c; it.kind = HYQ_AVERAGES; it.fold = 1; it.shots = 0; it.nobs = 1; it.obs = &ob;
        rq.id = 1; rq.nitems = 1; rq.items = &it;
        bd->run(bd->self, &rq, &rp); ref_x = rp->results[0].mean[0];

        it.shots = SH; rq.id = 2;
        bt->run(bt->self, &rq, &rp); got_x = rp->results[0].mean[0]; got_sd = sqrt(rp->results[0].var[0]);

        printf("[P4 Trap #33 subnormal Jacobi 1Q DIRECT_PTM] DM <X0>=%.5f | TRAJ <X0>=%.5f (sd=%.4f)\n", ref_x, got_x, got_sd);
        if (fabs(got_x - ref_x) > 4.0 * got_sd) {
            printf("  -> P4 FAIL (Trap #33 subnormal complex Jacobi non-unitarity in herm_eig)\n");
            ++fails;
        }
        bd->destroy(bd->self); bt->destroy(bt->self);
    }

    printf("POLEMOS R014 PROBE: %s (%d/4 failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
