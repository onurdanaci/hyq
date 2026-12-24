/* polemos_r013_probes.c - cold 03_polemos adversarial probes for HYQ_SIM_SUPEROP_2N */
#include "hyq/sim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0, g_chk = 0;
#define PCHK(c, ...) do { ++g_chk; if (!(c)) { ++g_fail; printf("FAIL [%d]: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Build strictly CPTP, non-unital, coherent 1Q PTM: R = R_X(alpha) * R_udc(u, d, c) */
static void make_cptp_ptm1(double R[16], double alpha, double u, double d, double c) {
    double ca = cos(alpha), sa = sin(alpha);
    double U[16] = {0}, X[16] = {0};
    int i, j, k;
    U[0] = 1.0; U[5] = c; U[10] = c; U[12] = d - u; U[15] = 1.0 - u - d;
    X[0] = 1.0; X[5] = 1.0; X[10] = ca; X[11] = -sa; X[14] = sa; X[15] = ca;
    for (i = 0; i < 4; ++i)
        for (j = 0; j < 4; ++j) {
            double s = 0.0;
            for (k = 0; k < 4; ++k) s += X[i * 4 + k] * U[k * 4 + j];
            R[i * 4 + j] = s;
        }
}

/* Pauli-basis Kronecker product: wire 0 is low base-4 digit */
static void kron4(double R2[256], const double A[16], const double B[16]) {
    int a0, a1, b0, b1;
    for (a1 = 0; a1 < 4; ++a1)
        for (a0 = 0; a0 < 4; ++a0)
            for (b1 = 0; b1 < 4; ++b1)
                for (b0 = 0; b0 < 4; ++b0)
                    R2[(a0 + 4 * a1) * 16 + (b0 + 4 * b1)] = A[a0 * 4 + b0] * B[a1 * 4 + b1];
}

typedef struct { hyq_native nat; } pnat_t;
static int pcb(void *self, const hyq_circuit *b, const hyq_circuit *t, int32_t fold, uint64_t inst, const hyq_native **out) {
    (void)b; (void)t; (void)fold; (void)inst;
    *out = &((pnat_t *)self)->nat;
    return HYQ_OK;
}

static int eval_obs(hyq_backend *b, const hyq_circuit *c, const hyq_observable *obs, size_t nobs, double *out) {
    hyq_item it;
    hyq_request rq;
    const hyq_reply *rp = NULL;
    int rc;
    memset(&it, 0, sizeof(it));
    memset(&rq, 0, sizeof(rq));
    it.circuit = c;
    it.kind = HYQ_AVERAGES;
    it.fold = 1;
    it.nobs = nobs;
    it.obs = obs;
    rq.id = 77;
    rq.nitems = 1;
    rq.items = &it;
    rc = b->run(b->self, &rq, &rp);
    if (rc == HYQ_OK) memcpy(out, rp->results[0].mean, nobs * sizeof(double));
    return rc;
}

static void probe_direct_ptm_and_mirror_swap(void) {
    double T1[3] = {80.0, 90.0, 70.0}, T2[3] = {100.0, 110.0, 95.0}, T2s[3] = {60.0, 70.0, 50.0};
    double t1[3] = {0.04, 0.04, 0.04}, ru[3] = {0.015, 0.02, 0.01}, rd[3] = {0.025, 0.01, 0.03};
    double t2[2] = {0.30, 0.35}, gst1[48], gst2[512];
    int32_t pairs[4] = {2, 0, 1, 2};
    hyq_hardware hw;
    hyq_pauli terms[64];
    hyq_observable obs[64];
    int i;

    make_cptp_ptm1(gst1 + 0,  0.25, 0.03, 0.09, 0.85);
    make_cptp_ptm1(gst1 + 16, -0.19, 0.05, 0.07, 0.82);
    make_cptp_ptm1(gst1 + 32, 0.31, 0.02, 0.08, 0.87);
    kron4(gst2 + 0,   gst1 + 32, gst1 + 0);
    kron4(gst2 + 256, gst1 + 16, gst1 + 32);

    for (i = 0; i < 64; ++i) {
        int q;
        uint64_t x = 0, z = 0;
        for (q = 0; q < 3; ++q) {
            int d = (i >> (2 * q)) & 3;
            if (d == 1 || d == 2) x |= (uint64_t)1 << q;
            if (d == 2 || d == 3) z |= (uint64_t)1 << q;
        }
        terms[i].x = x; terms[i].z = z; terms[i].coeff = 1.0;
        obs[i].nterms = 1; obs[i].terms = &terms[i];
    }

    {
        int32_t g[3] = {HYQ_H, HYQ_SX, HYQ_RY}, q0[3] = {0, 0, 0}, q1[3] = {-1, -1, -1}, ab[3] = {-1, -1, 0};
        int32_t ptr[2] = {0, 0}, lay[1] = {0};
        uint32_t fl[3] = {0, HYQ_OP_FLAG_DD_PULSE, 0};
        double idl[6] = {0.0, 0.0, 0.05, 0.0, 0.02, 0.0}, off[1] = {0.73};
        pnat_t pn;
        hyq_sim_options o;
        hyq_circuit c;
        int nops_case;

        memset(&hw, 0, sizeof(hw));
        hw.nqubits = 1; hw.native_mask = 0x1ffffu; hw.virtual_rz = 1;
        hw.T1 = T1; hw.T2 = T2; hw.T2star = T2s; hw.t1 = t1; hw.ro_u = ru; hw.ro_d = rd; hw.gst_ptm1 = gst1;

        for (nops_case = 0; nops_case < 2; ++nops_case) {
            hyq_backend *bs, *bd, *bp;
            double ms[4], md[4], mp[4];
            memset(&pn, 0, sizeof(pn));
            pn.nat.nphysical = 1; pn.nat.nlogical = 1; pn.nat.nangles = nops_case ? 1 : 0;
            pn.nat.nops = nops_case ? 3 : 0;
            pn.nat.gate = g; pn.nat.q0 = q0; pn.nat.q1 = q1; pn.nat.ang_base = ab;
            pn.nat.op_flags = fl; pn.nat.idle_before = idl; pn.nat.ptr = ptr; pn.nat.off = off; pn.nat.layout = lay;
            memset(&c, 0, sizeof(c)); c.id = (uint64_t)(10 + nops_case); c.nqubits = 1;

            hyq_sim_options_init(&o);
            o.noise_order = HYQ_NOISE_DIRECT_PTM; o.cache_block_qubits = 1;
            o.method = HYQ_SIM_SUPEROP_2N; bs = hyq_sim_noisy_new(&hw, &o, pcb, &pn, 11);
            o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&hw, &o, pcb, &pn, 11);
            o.method = HYQ_SIM_PTM_PAULI;   bp = hyq_sim_noisy_new(&hw, &o, pcb, &pn, 11);
            PCHK(bs && bd && bp, "1Q DIRECT_PTM backends");
            PCHK(eval_obs(bs, &c, obs, 4, ms) == 0 && eval_obs(bd, &c, obs, 4, md) == 0 && eval_obs(bp, &c, obs, 4, mp) == 0, "1Q run");
            for (i = 0; i < 4; ++i) {
                PCHK(fabs(ms[i] - md[i]) <= 1e-13 && fabs(ms[i] - mp[i]) <= 1e-13,
                     "1Q nops=%d obs=%d |S-DM|=%.3e |S-PTM|=%.3e", pn.nat.nops ? 3 : 0, i, fabs(ms[i] - md[i]), fabs(ms[i] - mp[i]));
            }
            bs->destroy(bs->self); bd->destroy(bd->self); bp->destroy(bp->self);
        }
    }

    {
        int32_t g[7] = {HYQ_H, HYQ_SX, HYQ_CX, HYQ_CX, HYQ_ECR, HYQ_CX, HYQ_RZZ};
        int32_t q0[7] = {0, 1, 0, 2, 0, 2, 1}, q1[7] = {-1, -1, 2, 0, 2, 1, 2}, ab[7] = {-1, -1, -1, -1, -1, -1, 0};
        int32_t ptr[2] = {0, 0}, lay[3] = {2, 0, 1};
        uint32_t fl[7] = {0, 0, 0, 0, HYQ_OP_FLAG_TWIRL_2Q, 0, 0};
        double idl[14] = {0};
        double off[1] = {-0.63};
        pnat_t pn;
        hyq_sim_options o;
        hyq_circuit c;
        int fuse;

        memset(&hw, 0, sizeof(hw));
        hw.nqubits = 3; hw.npairs = 2; hw.native_mask = 0x1ffffu; hw.virtual_rz = 1;
        hw.T1 = T1; hw.T2 = T2; hw.T2star = T2s; hw.t1 = t1; hw.ro_u = ru; hw.ro_d = rd;
        hw.pairs = pairs; hw.t2 = t2; hw.gst_ptm1 = gst1; hw.gst_ptm2 = gst2;

        memset(&pn, 0, sizeof(pn));
        pn.nat.nphysical = 3; pn.nat.nlogical = 3; pn.nat.nangles = 1; pn.nat.nops = 7;
        pn.nat.gate = g; pn.nat.q0 = q0; pn.nat.q1 = q1; pn.nat.ang_base = ab;
        pn.nat.op_flags = fl; pn.nat.idle_before = idl; pn.nat.ptr = ptr; pn.nat.off = off; pn.nat.layout = lay;
        memset(&c, 0, sizeof(c)); c.id = 33; c.nqubits = 3;

        for (fuse = 0; fuse < 2; ++fuse) {
            hyq_backend *bs, *bd, *bp;
            double ms[64], md[64], mp[64], wd = 0.0, wp = 0.0;
            hyq_sim_options_init(&o);
            o.noise_order = HYQ_NOISE_DIRECT_PTM; o.cache_block_qubits = 2; o.fuse_superops = fuse;
            o.method = HYQ_SIM_SUPEROP_2N; bs = hyq_sim_noisy_new(&hw, &o, pcb, &pn, 19);
            o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&hw, &o, pcb, &pn, 19);
            o.method = HYQ_SIM_PTM_PAULI;   bp = hyq_sim_noisy_new(&hw, &o, pcb, &pn, 19);
            PCHK(bs && bd && bp, "3Q DIRECT_PTM backends");
            PCHK(eval_obs(bs, &c, obs, 64, ms) == 0 && eval_obs(bd, &c, obs, 64, md) == 0 && eval_obs(bp, &c, obs, 64, mp) == 0, "3Q run");
            for (i = 0; i < 64; ++i) {
                double ed = fabs(ms[i] - md[i]), ep = fabs(ms[i] - mp[i]);
                if (ed > wd) wd = ed;
                if (ep > wp) wp = ep;
            }
            PCHK(wd <= 1e-12 && wp <= 1e-12, "3Q k=2 non-contig mirror + rev DIRECT_PTM (fuse=%d): |S-DM|=%.3e |S-PTM|=%.3e", fuse, wd, wp);
            bs->destroy(bs->self); bd->destroy(bd->self); bp->destroy(bp->self);
        }
    }
}

static void probe_noiseless_edges_and_soclean_boundary(void) {
    hyq_backend *sv = hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 7);
    hyq_backend *so = hyq_sim_noiseless_new(HYQ_SIM_SUPEROP_2N, 2, 7);
    hyq_pauli y0 = {1, 1, 1.0}, z6 = {0, 64, 1.0}, x3z5 = {8, 32, 1.0};
    hyq_observable obs[3];
    obs[0].nterms = 1; obs[0].terms = &y0;
    obs[1].nterms = 1; obs[1].terms = &z6;
    obs[2].nterms = 1; obs[2].terms = &x3z5;
    PCHK(sv && so, "noiseless backends");

    {
        hyq_op ops[10];
        hyq_circuit c;
        double a[3], b[3];
        int i;
        memset(ops, 0, sizeof(ops));
        for (i = 0; i < 7; ++i) { ops[i].gate = HYQ_RY; ops[i].q[0] = i; ops[i].a[0].param = -1; ops[i].a[0].shift = 0.21 * (i + 1); }
        ops[7].gate = HYQ_PAULI_ROT; ops[7].x = 0; ops[7].z = 0; ops[7].a[0].param = -1; ops[7].a[0].shift = 1.234;
        ops[8].gate = HYQ_PAULI_ROT; ops[8].x = 0x55; ops[8].z = 0x33; ops[8].a[0].param = -1; ops[8].a[0].shift = -0.87;
        ops[9].gate = HYQ_CX; ops[9].q[0] = 6; ops[9].q[1] = 0;
        memset(&c, 0, sizeof(c)); c.id = 701; c.nqubits = 7; c.nops = 10; c.ops = ops;
        PCHK(eval_obs(sv, &c, obs, 3, a) == 0 && eval_obs(so, &c, obs, 3, b) == 0, "7Q PAULI_ROT run");
        for (i = 0; i < 3; ++i) PCHK(fabs(a[i] - b[i]) <= 1e-13, "7Q obs %d |SV-SO|=%.3e", i, fabs(a[i] - b[i]));
    }

    {
        enum { M = 4000 };
        hyq_op *ops = (hyq_op *)calloc((size_t)(2 * M + 1), sizeof(hyq_op));
        hyq_circuit c;
        double a[1], b[1];
        int i;
        PCHK(ops != NULL, "alloc ops");
        if (ops) {
            ops[0].gate = HYQ_H; ops[0].q[0] = 0;
            for (i = 0; i < M; ++i) {
                ops[1 + i].gate = HYQ_RZ; ops[1 + i].q[0] = 0; ops[1 + i].a[0].param = -1; ops[1 + i].a[0].shift = 9e-16;
            }
            memset(&c, 0, sizeof(c)); c.id = 702; c.nqubits = 2; c.nops = (size_t)(M + 1); c.ops = ops;
            PCHK(eval_obs(sv, &c, obs, 1, a) == 0 && eval_obs(so, &c, obs, 1, b) == 0, "fused tiny RZ run");
            PCHK(fabs(a[0] - b[0]) <= 1e-14, "fused RZ(9e-16)^4000 |SV-SO|=%.3e (SV=%.3e SO=%.3e)", fabs(a[0] - b[0]), a[0], b[0]);

            for (i = 0; i < M; ++i) {
                ops[1 + 2 * i].gate = HYQ_RZ; ops[1 + 2 * i].q[0] = 0; ops[1 + 2 * i].a[0].param = -1; ops[1 + 2 * i].a[0].shift = 9e-16;
                ops[2 + 2 * i].gate = HYQ_CZ; ops[2 + 2 * i].q[0] = 0; ops[2 + 2 * i].q[1] = 1;
            }
            c.id = 703; c.nops = (size_t)(2 * 500 + 1);
            PCHK(eval_obs(sv, &c, obs, 1, a) == 0 && eval_obs(so, &c, obs, 1, b) == 0 && fabs(a[0] - b[0]) <= 1e-12,
                 "500-step unfused RZ(9e-16) within 1e-12: |SV-SO|=%.3e", fabs(a[0] - b[0]));
            c.id = 704; c.nops = (size_t)(2 * M + 1);
            eval_obs(sv, &c, obs, 1, a); eval_obs(so, &c, obs, 1, b);
            printf("[MEDIUM-1 diagnostic] 4000-step unfused [RZ(9e-16), CZ]: SV <Y0>=%.3e vs SO <Y0>=%.3e (|diff|=%.3e from so_clean tol=1e-15*mx)\n",
                   a[0], b[0], fabs(a[0] - b[0]));
            free(ops);
        }
    }
    sv->destroy(sv->self);
    so->destroy(so->self);
}

int main(void) {
    probe_direct_ptm_and_mirror_swap();
    probe_noiseless_edges_and_soclean_boundary();
    printf("polemos_r013_probes: %d checks, %d failures -> %s\n", g_chk, g_fail, g_fail ? "FAIL" : "PASS");
    return g_fail ? 1 : 0;
}
