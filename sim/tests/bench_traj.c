/* sim/tests/bench_traj.c - r014 HYQ_SIM_TRAJECTORIES execution gate (C99, frozen ABI only).
   Gate T1: 18-qubit line device, ~60-gate noisy brick circuit (CORRELATED_DEPOL, exact 2Q twirl, idles + DD tags,
            readout on), one HYQ_COUNTS request of 128 shots = 128 trajectories completes in < 2.0 s wall (median of
            reps, after 1 warmup) at the default thread count. Built optimized (bench-traj) and under sanitizers
            (bench-traj-asan / bench-traj-ubsan): the gate holds in every build.
   Gate T2: the same request plus a QWC HYQ_AVERAGES request is bitwise identical at nthreads 1 and the default.
   Also reported: the HYQ_AVERAGES (12 Z + 6 ZZ, QWC) time and the per-trajectory cost.
   Usage: bench_traj [reps=3] [--nq N]   (N in 2..24, default 18; the T1 gate applies at N = 18 only;
   N >= 21 exercises the default-thread memory cap) */
#define _POSIX_C_SOURCE 200112L
#include "hyq/sim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PI 3.14159265358979323846
#define LMAX 24
#define CAP 4096
static int g_fail = 0;
#define GATE(c, ...) do { if (!(c)) { ++g_fail; printf("GATE FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rs = 0x2545f4914f6cdd1dULL;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static int irand(int n) { return (int)(rnd() % (uint64_t)n); }
static int is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int nang(int32_t g) { return (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ) ? 1 : 0; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }

/* ------------------------------------------------------------------ line device (heron-like rates) + identity-layout mock */
static double T1[LMAX], T2[LMAX], T2s[LMAX], E1[LMAX], D1[LMAX], RU[LMAX], RD[LMAX], FQ[LMAX], E2[LMAX], D2[LMAX];
static int32_t PAIRS[2 * LMAX];
static hyq_hardware HW;
static void lin_build(int n) {
    int i;
    memset(&HW, 0, sizeof(HW));
    for (i = 0; i < n; ++i) {
        T1[i] = 180.0 + 9.0 * i; T2[i] = 1.2 * T1[i] - 2.0 * i; T2s[i] = 0.7 * T2[i]; D1[i] = 0.036; E1[i] = 3e-4 + 2e-5 * i;
        RU[i] = 0.008 + 0.0004 * i; RD[i] = 0.015 - 0.0002 * i; FQ[i] = 4.9 + 0.02 * i;
    }
    for (i = 0; i + 1 < n; ++i) { PAIRS[2 * i] = (i & 1) ? i + 1 : i; PAIRS[2 * i + 1] = (i & 1) ? i : i + 1; D2[i] = 0.068; E2[i] = 3e-3 + 1e-4 * i; }
    snprintf(HW.device_name, sizeof(HW.device_name), "synthetic_line%d", n);
    HW.nqubits = n; HW.npairs = n - 1; HW.native_mask = 0x1ffffu; HW.virtual_rz = 1; HW.temperature_k = 0.05; HW.freq_ghz = FQ;
    HW.T1 = T1; HW.T2 = T2; HW.T2star = T2s; HW.eps1 = E1; HW.t1 = D1; HW.ro_u = RU; HW.ro_d = RD; HW.pairs = PAIRS; HW.eps2 = E2; HW.t2 = D2;
}
static int32_t G[CAP], Q0[CAP], Q1[CAP], AB[CAP], PTR[CAP + 1], LAY[LMAX];
static uint32_t FL[CAP];
static double IDL[2 * CAP], OFF[CAP];
static hyq_native NAT;
static int cb(void *self, const hyq_circuit *b, const hyq_circuit *t, int32_t fold, uint64_t inst, const hyq_native **out) {
    size_t i; int k; int32_t na = 0;
    (void)self; (void)t; (void)inst;
    if (fold != 1 || b->nops > CAP) return HYQ_E_UNSUPPORTED;
    PTR[0] = 0;
    for (i = 0; i < b->nops; ++i) {
        const hyq_op *o = &b->ops[i];
        const int32_t g = o->gate;
        G[i] = g; Q0[i] = o->q[0]; Q1[i] = is2q(g) ? o->q[1] : -1; AB[i] = -1;
        FL[i] = ((is2q(g) && g != HYQ_RZZ) ? HYQ_OP_FLAG_TWIRL_2Q : 0u) | ((i % 3 == 1) ? HYQ_OP_FLAG_DD_PULSE : 0u);
        IDL[2 * i] = 0.02 * (double)(i % 4); IDL[2 * i + 1] = is2q(g) ? 0.014 * (double)(i % 4) : 0.0;
        if (nang(g)) { AB[i] = na; OFF[na] = o->a[0].shift; ++na; PTR[na] = 0; }
    }
    for (k = 0; k < b->nqubits; ++k) LAY[k] = k;
    memset(&NAT, 0, sizeof(NAT));
    NAT.nphysical = b->nqubits; NAT.nlogical = b->nqubits; NAT.nparams = 0; NAT.nangles = na; NAT.nops = b->nops;
    NAT.gate = G; NAT.q0 = Q0; NAT.q1 = Q1; NAT.ang_base = AB; NAT.op_flags = FL; NAT.idle_before = IDL; NAT.ptr = PTR; NAT.off = OFF;
    NAT.layout = LAY;
    *out = &NAT;
    return HYQ_OK;
}
/* brick circuit: a 1Q layer on every wire, then alternating nearest-neighbour 2Q layers, until ngates */
static size_t circ(hyq_op *ops, int ngates, int nq) {
    static const int32_t g1[6] = {HYQ_SX, HYQ_RZ, HYQ_X, HYQ_H, HYQ_RX, HYQ_RY}, g2[4] = {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_RZZ};
    size_t n = 0; int layer = 0, q;
    while ((int)n < ngates) {
        if (layer % 2 == 0)
            for (q = 0; q < nq && (int)n < ngates; ++q) {
                hyq_op o; memset(&o, 0, sizeof(o));
                o.gate = g1[irand(6)]; o.q[0] = q; o.a[0].param = -1; o.a[1].param = -1; o.a[2].param = -1; o.a[0].shift = urand() * 2 * PI - PI;
                ops[n++] = o;
            }
        for (q = (layer / 2) & 1; q + 1 < nq && (int)n < ngates; q += 2) {
            hyq_op o; memset(&o, 0, sizeof(o));
            o.gate = g2[irand(4)]; o.a[0].param = -1; o.a[1].param = -1; o.a[2].param = -1; o.a[0].shift = urand() * 2 * PI - PI;
            if (irand(2)) { o.q[0] = q; o.q[1] = q + 1; } else { o.q[0] = q + 1; o.q[1] = q; }
            ops[n++] = o;
        }
        ++layer;
    }
    return n;
}
static hyq_pauli TERMS[48];
static hyq_observable OBS[48];
static int build_obs(int nq) {
    int j, n = 0;
    for (j = 0; j < nq && n < 48; ++j, ++n) { TERMS[n].x = 0; TERMS[n].z = 1ull << j; TERMS[n].coeff = 1.0; }
    for (j = 0; j + 1 < nq && n < 48; j += 3, ++n) { TERMS[n].x = 0; TERMS[n].z = 3ull << j; TERMS[n].coeff = 0.5; }
    for (j = 0; j < n; ++j) { OBS[j].nterms = 1; OBS[j].terms = &TERMS[j]; }
    return n;
}
static hyq_backend *mk(int nthreads) {
    hyq_sim_options o; hyq_sim_options_init(&o);
    o.method = HYQ_SIM_TRAJECTORIES; o.cp_policy = HYQ_CP_CLIP_AER; o.nthreads = nthreads;
    return hyq_sim_noisy_new(&HW, &o, cb, NULL, 2026);
}
static double run_req(hyq_backend *b, const hyq_request *rq, const hyq_reply **rp) {
    const double t0 = now();
    const int st = b->run(b->self, rq, rp);
    const double dt = now() - t0;
    if (st < 0) { printf("run failed %d: %s\n", st, b->error(b->self)); exit(2); }
    return dt;
}
static int cmpd(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static double median(double *v, int n) { qsort(v, (size_t)n, sizeof(double), cmpd); return n & 1 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]); }

int main(int argc, char **argv) {
    int reps = 3, nq = 18, i, r, nobs;
    static hyq_op ops[CAP];
    hyq_circuit c; hyq_item it[2]; hyq_request rq; const hyq_reply *rp;
    hyq_backend *bd, *b1;
    double tc[16], ta[16];
    static uint64_t k0[256], n0[256]; static double m0[48], v0[48]; size_t nk0; int same;
    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--nq") && i + 1 < argc) nq = atoi(argv[++i]);
        else reps = atoi(argv[i]);
    }
    if (reps < 1 || reps > 16 || nq < 2 || nq > LMAX) { printf("usage: bench_traj [reps 1..16] [--nq 2..24]\n"); return 2; }
    lin_build(nq); nobs = build_obs(nq);
    c.id = 1; c.nqubits = nq; c.nparams = 0; c.ops = ops; c.nops = circ(ops, 60, nq);
    memset(it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it[0].circuit = &c; it[0].kind = HYQ_COUNTS; it[0].fold = 1; it[0].shots = 128;
    it[1].circuit = &c; it[1].kind = HYQ_AVERAGES; it[1].fold = 1; it[1].shots = 128; it[1].nobs = (size_t)nobs; it[1].obs = OBS;
    rq.id = 5; rq.items = it;
    bd = mk(0); b1 = mk(1);
    if (!bd || !b1) { printf("noisy_new(TRAJECTORIES) failed\n"); return 2; }
    rq.nitems = 1; run_req(bd, &rq, &rp);  /* warmup (compile + plan cache) */
    for (r = 0; r < reps; ++r) {
        rq.nitems = 1; tc[r] = run_req(bd, &rq, &rp);
        rq.items = it + 1; ta[r] = run_req(bd, &rq, &rp); rq.items = it;
    }
    {
        const double mc = median(tc, reps), ma = median(ta, reps);
        printf("T1 %dQ, %d gates (%s), 128 trajectories, default threads: COUNTS median %.3f s (%.2f ms/trajectory), QWC AVERAGES (%d obs) median %.3f s\n",
               nq, (int)c.nops, "CORRELATED_DEPOL, exact twirl, idles, readout", mc, 1e3 * mc / 128.0, nobs, ma);
        if (nq == 18) GATE(mc < 2.0, "%dQ 128-trajectory COUNTS took %.3f s >= 2.0 s", nq, mc);  /* other sizes: reported only */
    }
    /* T2: nthreads 1 vs default, bitwise */
    rq.nitems = 2; run_req(bd, &rq, &rp);
    nk0 = rp->results[0].nkeys;
    if (nk0 > 256) nk0 = 256;
    memcpy(k0, rp->results[0].keys, nk0 * sizeof(uint64_t)); memcpy(n0, rp->results[0].counts, nk0 * sizeof(uint64_t));
    memcpy(m0, rp->results[1].mean, (size_t)nobs * sizeof(double)); memcpy(v0, rp->results[1].var, (size_t)nobs * sizeof(double));
    {
        const double t1 = run_req(b1, &rq, &rp);
        same = rp->results[0].nkeys == nk0 && !memcmp(k0, rp->results[0].keys, nk0 * sizeof(uint64_t)) &&
               !memcmp(n0, rp->results[0].counts, nk0 * sizeof(uint64_t)) && !memcmp(m0, rp->results[1].mean, (size_t)nobs * sizeof(double)) &&
               !memcmp(v0, rp->results[1].var, (size_t)nobs * sizeof(double));
        printf("T2 nthreads 1 vs default: COUNTS + AVERAGES bitwise %s (nthreads 1: %.3f s for both items)\n", same ? "identical" : "DIFFERENT", t1);
        GATE(same, "nthreads 1 vs default differ");
    }
    printf("<Z0> = %.4f +- %.4f, distinct COUNTS keys = %d\n", m0[0], v0[0] > 0 ? __builtin_sqrt(v0[0]) : 0.0, (int)nk0);
    bd->destroy(bd->self); b1->destroy(b1->self);
    printf(g_fail ? "R014 TRAJECTORIES BENCH: FAIL\n" : "R014 TRAJECTORIES BENCH: PASS\n");
    return g_fail ? 1 : 0;
}
