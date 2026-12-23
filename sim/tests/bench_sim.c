/* sim/tests/bench_sim.c - PTM_PAULI walltime vs fold on a 12-qubit line (twirled Clifford 2Q layers).
   Usage: bench_sim [nqubits=12] [layers=8] [nthreads=0]. Prints fused op counts, passes and seconds per fold. */
#define _POSIX_C_SOURCE 199309L
#include "hyq/sim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int hyq_sim__debug_counts(const hyq_backend *b, int32_t out[4]);

#define MAXQ 14
#define MAXOPS 20000
static int32_t G[MAXOPS], Q0[MAXOPS], Q1[MAXOPS], AB[MAXOPS], PTR[MAXOPS + 1], IDX[1], LAY[MAXQ];
static uint32_t FL[MAXOPS];
static double ID[2 * MAXOPS], OFF[MAXOPS];
static hyq_native NAT;

static int is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR; }
static int cb(void *self, const hyq_circuit *b, const hyq_circuit *t, int32_t fold, uint64_t inst, const hyq_native **out) {
    size_t i, n = 0; int32_t na = 0, r, k;
    (void)self; (void)t; (void)inst;
    PTR[0] = 0;
    for (i = 0; i < b->nops; ++i) {
        const hyq_op *o = &b->ops[i];
        int reps = is2q(o->gate) ? fold : 1;
        for (r = 0; r < reps; ++r) {
            G[n] = o->gate; Q0[n] = o->q[0]; Q1[n] = is2q(o->gate) ? o->q[1] : -1;
            FL[n] = is2q(o->gate) ? HYQ_OP_FLAG_TWIRL_2Q | (r ? HYQ_OP_FLAG_FOLDED : 0u) : 0u;
            ID[2 * n] = ID[2 * n + 1] = 0.0;
            AB[n] = -1;
            if (o->gate == HYQ_RZ) { AB[n] = na; OFF[na] = o->a[0].shift; ++na; PTR[na] = 0; }
            ++n;
        }
    }
    for (k = 0; k < b->nqubits; ++k) LAY[k] = k;
    NAT.nphysical = b->nqubits; NAT.nlogical = b->nqubits; NAT.nparams = 0; NAT.nangles = na; NAT.nops = n;
    NAT.gate = G; NAT.q0 = Q0; NAT.q1 = Q1; NAT.ang_base = AB; NAT.op_flags = FL; NAT.idle_before = ID;
    NAT.ptr = PTR; NAT.idx = IDX; NAT.coef = OFF; NAT.off = OFF; NAT.layout = LAY;
    *out = &NAT;
    return HYQ_OK;
}

static double now(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec; }

int main(int argc, char **argv) {
    int n = argc > 1 ? atoi(argv[1]) : 12, layers = argc > 2 ? atoi(argv[2]) : 8, nt = argc > 3 ? atoi(argv[3]) : 0, l, q, f;
    double T1[MAXQ], T2[MAXQ], e1[MAXQ], t1[MAXQ], ro[MAXQ], e2[MAXQ], t2[MAXQ];
    int32_t pairs[2 * MAXQ];
    hyq_hardware hw; hyq_sim_options o; hyq_backend *b; hyq_op ops[4096]; size_t no = 0; hyq_circuit c;
    hyq_pauli zz = {0, 3, 1.0}; hyq_observable ob = {1, &zz};
    if (n < 2 || n > MAXQ) return 2;
    for (q = 0; q < n; ++q) { T1[q] = 100; T2[q] = 80; e1[q] = 3e-4; t1[q] = 0.035; ro[q] = 0.01; }
    for (q = 0; q + 1 < n; ++q) { pairs[2 * q] = q; pairs[2 * q + 1] = q + 1; e2[q] = 8e-3; t2[q] = 0.3; }
    memset(&hw, 0, sizeof(hw));
    hw.nqubits = n; hw.npairs = n - 1; hw.native_mask = (1u << HYQ_CZ) | (1u << HYQ_SX) | (1u << HYQ_RZ) | (1u << HYQ_X); hw.virtual_rz = 1;
    hw.T1 = T1; hw.T2 = T2; hw.eps1 = e1; hw.t1 = t1; hw.ro_u = ro; hw.ro_d = ro; hw.pairs = pairs; hw.eps2 = e2; hw.t2 = t2;
    for (l = 0; l < layers; ++l) {
        for (q = 0; q < n; ++q) { memset(&ops[no], 0, sizeof(hyq_op)); ops[no].gate = HYQ_SX; ops[no].q[0] = q; ++no;
            memset(&ops[no], 0, sizeof(hyq_op)); ops[no].gate = HYQ_RZ; ops[no].q[0] = q; ops[no].a[0].param = -1; ops[no].a[0].shift = 0.1 * (q + l); ++no; }
        for (q = l & 1; q + 1 < n; q += 2) { memset(&ops[no], 0, sizeof(hyq_op)); ops[no].gate = HYQ_CZ; ops[no].q[0] = q; ops[no].q[1] = q + 1; ++no; }
    }
    c.id = 1; c.nqubits = n; c.nparams = 0; c.nops = no; c.ops = ops;
    hyq_sim_options_init(&o); o.nthreads = nt;
    b = hyq_sim_noisy_new(&hw, &o, cb, NULL, 1);
    if (!b) { printf("noisy_new failed\n"); return 1; }
    for (f = 1; f <= 5; f += 2) {
        hyq_item it; hyq_request rq; const hyq_reply *rp; double t0, t; int32_t dc[4]; int s;
        memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it.circuit = &c; it.kind = HYQ_AVERAGES; it.fold = f; it.nobs = 1; it.obs = &ob; rq.id = (uint64_t)f; rq.nitems = 1; rq.items = &it;
        s = b->run(b->self, &rq, &rp); /* warm: compile + cache */
        t0 = now(); s = b->run(b->self, &rq, &rp); t = now() - t0;
        hyq_sim__debug_counts(b, dc);
        printf("PTM_PAULI n=%d layers=%d fold=%d: status=%d native2q=%llu fused kind1=%d kind2=%d kind3=%d passes=%d  %.3f s  <Z0Z1>=%.6f\n",
               n, layers, f, s, (unsigned long long)rp->cost.two_qubit_gates, dc[0], dc[1], dc[2], dc[3], t, rp->results[0].mean[0]);
    }
    b->destroy(b->self);
    return 0;
}
