/* sim/tests/bench_superop.c - r013 HYQ_SIM_SUPEROP_2N performance kill gates (optimized build; C99, frozen ABI only).
   Gate P1: 10Q, ~120-gate noisy circuit, request = {HYQ_COUNTS 10000 shots, HYQ_AVERAGES shots 0}: SUPEROP_2N
            (fuse_superops 1, cache_block_qubits 6) >= 4x faster than unfused DENSITY_MAT (1 warmup + median of hot
            repeats, engines interleaved round by round). Reported at the default thread count AND at nthreads = 1.
   Gate P2: 12Q noisy circuit, twirl_samples 0, folds interleaved round by round (drift hits every fold equally):
            fused t_med(fold 5) / t_med(fold 1) <= 1.60 at the default thread count AND at nthreads = 1; the unfused
            contrast (fuse_superops 0) >= 2.5 is gated at nthreads = 1, where t5/t1 measures the per-op cost that folding
            multiplies. With many OpenMP threads that in-cache work is spread over the team while the per-pass memory
            traffic (block load/store, Hermitian mirror) is not, so the multi-thread unfused ratio is reported only.
   Gate P3: bitwise HYQ_COUNTS / HYQ_AVERAGES self-determinism across nthreads {1, 2, 4} and repeats at 10Q.
   Usage: bench_superop [reps=5] [--13q]   (--13q adds a 1 GiB 13-qubit smoke run with cache_block_qubits = 10) */
#define _POSIX_C_SOURCE 200112L
#include "hyq/sim.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int hyq_sim__debug_counts(const hyq_backend *b, int32_t out[4]);

#define PI 3.14159265358979323846
#define LMAX 14
#define CAP 40000
static int g_fail = 0;
#define GATE(c, ...) do { if (!(c)) { ++g_fail; printf("GATE FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rs = 0x2545f4914f6cdd1dULL;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static int irand(int n) { return (int)(rnd() % (uint64_t)n); }
static int is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int nang(int32_t g) { return (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ) ? 1 : 0; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }

/* ------------------------------------------------------------------ linear-chain device + identity-layout folding mock */
static double T1[LMAX], T2[LMAX], T2s[LMAX], E1[LMAX], D1[LMAX], RU[LMAX], RD[LMAX], FQ[LMAX], E2[LMAX], D2[LMAX];
static int32_t PAIRS[2 * LMAX];
static hyq_hardware HW;
static void lin_build(int n) {
    int i;
    memset(&HW, 0, sizeof(HW));
    for (i = 0; i < n; ++i) {
        T1[i] = 60.0 + 9.0 * i; T2[i] = 1.3 * T1[i] - 2.0 * i; T2s[i] = 0.7 * T2[i]; D1[i] = 0.05 + 0.005 * i; E1[i] = 8e-4 + 1e-4 * i;
        RU[i] = 0.01 + 0.002 * i; RD[i] = 0.02 - 0.001 * i; FQ[i] = 4.9 + 0.05 * i;
    }
    for (i = 0; i + 1 < n; ++i) { PAIRS[2 * i] = (i & 1) ? i + 1 : i; PAIRS[2 * i + 1] = (i & 1) ? i : i + 1; D2[i] = 0.3 + 0.01 * i; E2[i] = 8e-3 + 5e-4 * i; }
    snprintf(HW.device_name, sizeof(HW.device_name), "synthetic_line%d", n);
    HW.nqubits = n; HW.npairs = n - 1; HW.native_mask = 0x1ffffu; HW.virtual_rz = 1; HW.temperature_k = 0.05; HW.freq_ghz = FQ;
    HW.T1 = T1; HW.T2 = T2; HW.T2star = T2s; HW.eps1 = E1; HW.t1 = D1; HW.ro_u = RU; HW.ro_d = RD; HW.pairs = PAIRS; HW.eps2 = E2; HW.t2 = D2;
}
static int32_t G[CAP], Q0[CAP], Q1[CAP], AB[CAP], PTR[CAP + 1], LAY[LMAX];
static uint32_t FL[CAP];
static double IDL[2 * CAP], OFF[CAP];
static hyq_native NAT;
static size_t NOPS; static int32_t NANG;
static void emit(int32_t g, int32_t q0, int32_t q1, double a, uint32_t fl, double idl) {
    size_t i = NOPS++;
    G[i] = g; Q0[i] = q0; Q1[i] = q1; FL[i] = fl; IDL[2 * i] = idl; IDL[2 * i + 1] = is2q(g) ? 0.7 * idl : 0.0; AB[i] = -1;
    if (nang(g)) { AB[i] = NANG; OFF[NANG] = a; ++NANG; PTR[NANG] = 0; }
}
static int cb(void *self, const hyq_circuit *b, const hyq_circuit *t, int32_t fold, uint64_t inst, const hyq_native **out) {
    size_t i; int r, k;
    (void)self; (void)t; (void)inst;
    NOPS = 0; NANG = 0; PTR[0] = 0;
    for (i = 0; i < b->nops; ++i) {
        const hyq_op *o = &b->ops[i];
        const int32_t g = o->gate, q1 = is2q(g) ? o->q[1] : -1;
        const double a = o->a[0].shift;
        const uint32_t fl = ((is2q(g) && g != HYQ_RZZ) ? HYQ_OP_FLAG_TWIRL_2Q : 0u) | ((i % 3 == 1) ? HYQ_OP_FLAG_DD_PULSE : 0u);
        if (NOPS + (size_t)fold > CAP) return HYQ_E_MEMORY;
        emit(g, o->q[0], q1, a, fl, 0.03 * (double)(i % 4));
        if (fold > 1 && g != HYQ_RZ)
            for (r = 0; r < (fold - 1) / 2; ++r) {
                if (g == HYQ_SX) emit(HYQ_RX, o->q[0], q1, -PI / 2, fl | HYQ_OP_FLAG_FOLDED, 0.0);
                else emit(g, o->q[0], q1, nang(g) ? -a : a, fl | HYQ_OP_FLAG_FOLDED, 0.0);
                emit(g, o->q[0], q1, a, fl | HYQ_OP_FLAG_FOLDED, 0.0);
            }
    }
    for (k = 0; k < b->nqubits; ++k) LAY[k] = k;
    memset(&NAT, 0, sizeof(NAT));
    NAT.nphysical = b->nqubits; NAT.nlogical = b->nqubits; NAT.nparams = 0; NAT.nangles = NANG; NAT.nops = NOPS;
    NAT.gate = G; NAT.q0 = Q0; NAT.q1 = Q1; NAT.ang_base = AB; NAT.op_flags = FL; NAT.idle_before = IDL; NAT.ptr = PTR; NAT.off = OFF;
    NAT.layout = LAY;
    *out = &NAT;
    return HYQ_OK;
}
/* layered nearest-neighbour circuit: alternating brick layers of {CX, CZ, ECR, RZZ} with {SX, RZ, X, H, RX, RY} on every wire */
static size_t circ(hyq_op *ops, int ngates, int nq) {
    static const int32_t g1[6] = {HYQ_SX, HYQ_RZ, HYQ_X, HYQ_H, HYQ_RX, HYQ_RY}, g2[4] = {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_RZZ};
    size_t n = 0; int layer = 0, q;
    while ((int)n < ngates) {
        for (q = 0; q < nq && (int)n < ngates; ++q) {
            hyq_op o; memset(&o, 0, sizeof(o));
            o.gate = g1[irand(6)]; o.q[0] = q; o.a[0].param = -1; o.a[1].param = -1; o.a[2].param = -1; o.a[0].shift = urand() * 2 * PI - PI;
            ops[n++] = o;
        }
        for (q = layer & 1; q + 1 < nq && (int)n < ngates; q += 2) {
            hyq_op o; memset(&o, 0, sizeof(o));
            o.gate = g2[irand(4)]; o.a[0].param = -1; o.a[1].param = -1; o.a[2].param = -1; o.a[0].shift = urand() * 2 * PI - PI;
            if (irand(2)) { o.q[0] = q; o.q[1] = q + 1; } else { o.q[0] = q + 1; o.q[1] = q; }
            ops[n++] = o;
        }
        ++layer;
    }
    return n;
}

static hyq_pauli TERMS[24];
static hyq_observable OBS[24];
static void build_obs(int nq) {
    int j;
    for (j = 0; j < 24; ++j) {
        TERMS[j].x = j < 12 ? 0 : rnd() & ((1u << nq) - 1); TERMS[j].z = j < 12 ? (uint64_t)1 << (j % nq) : rnd() & ((1u << nq) - 1);
        TERMS[j].coeff = 1.0; OBS[j].nterms = 1; OBS[j].terms = &TERMS[j];
    }
}
static hyq_backend *mk(int method, int fuse, int k, int nthreads) {
    hyq_sim_options o; hyq_sim_options_init(&o);
    o.method = method; o.cp_policy = HYQ_CP_CLIP_AER; o.fuse_superops = fuse; o.cache_block_qubits = k; o.nthreads = nthreads;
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
    int reps = 5, big = 0, a, r, f;
    hyq_op ops[512]; hyq_circuit c; hyq_item it[2]; hyq_request rq; const hyq_reply *rp;
    for (a = 1; a < argc; ++a) { if (!strcmp(argv[a], "--13q")) big = 1; else reps = atoi(argv[a]); }
    if (reps < 5) reps = 5;

    /* ---------------- P1: 10Q speedup */
    {
        double ts[64], tt[64], td[64], md, ms, mt; hyq_backend *bs, *bt, *bd; int32_t dc[4];
        lin_build(10); build_obs(10);
        c.id = 10; c.nqubits = 10; c.nparams = 0; c.ops = ops; c.nops = circ(ops, 120, 10);
        memset(it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it[0].circuit = &c; it[0].kind = HYQ_COUNTS; it[0].fold = 1; it[0].shots = 10000;
        it[1] = it[0]; it[1].kind = HYQ_AVERAGES; it[1].shots = 0; it[1].nobs = 24; it[1].obs = OBS;
        rq.id = 1; rq.nitems = 2; rq.items = it;
        bs = mk(HYQ_SIM_SUPEROP_2N, 1, 6, 0); bt = mk(HYQ_SIM_SUPEROP_2N, 1, 6, 1); bd = mk(HYQ_SIM_DENSITY_MAT, 0, 6, 0);
        if (!bs || !bt || !bd) { printf("backend creation failed\n"); return 2; }
        run_req(bs, &rq, &rp); run_req(bt, &rq, &rp); run_req(bd, &rq, &rp);  /* warmup */
        hyq_sim__debug_counts(bs, dc);
        printf("P1 10Q circuit: %zu logical gates, %zu native ops; SUPEROP_2N plan: 1-rail=%d 2-rail=%d 2-rail nnz=%d passes=%d\n",
               c.nops, NOPS, dc[0], dc[1], dc[2], dc[3]);
        for (r = 0; r < reps; ++r) { ts[r] = run_req(bs, &rq, &rp); tt[r] = run_req(bt, &rq, &rp); td[r] = run_req(bd, &rq, &rp); }
        ms = median(ts, reps); mt = median(tt, reps); md = median(td, reps);
        printf("P1 10Q {COUNTS 10000, AVERAGES 0}: DENSITY_MAT t_med = %.4f s; SUPEROP_2N t_med = %.4f s (default threads) / %.4f s (nthreads 1)\n", md, ms, mt);
        printf("P1 speedup: %.2fx (default threads), %.2fx (nthreads 1)  [gate >= 4x]\n", md / ms, md / mt);
        GATE(md / ms >= 4.0, "10Q speedup %.2fx < 4x", md / ms);
        GATE(md / mt >= 4.0, "10Q single-thread speedup %.2fx < 4x", md / mt);
        /* ---------------- P3: determinism across nthreads {1, 2, 4} and repeats */
        {
            hyq_backend *b2 = mk(HYQ_SIM_SUPEROP_2N, 1, 6, 2), *b4 = mk(HYQ_SIM_SUPEROP_2N, 1, 6, 4);
            uint64_t k1[1024], c1[1024]; double m1[24], v1[24]; size_t nk, i; int ok = 1, t;
            run_req(bt, &rq, &rp);
            nk = rp->results[0].nkeys; if (nk > 1024) nk = 1024;
            memcpy(k1, rp->results[0].keys, nk * 8); memcpy(c1, rp->results[0].counts, nk * 8);
            memcpy(m1, rp->results[1].mean, sizeof(m1)); memcpy(v1, rp->results[1].var, sizeof(v1));
            for (t = 0; t < 4; ++t) {
                hyq_backend *b = t == 0 ? b2 : t == 1 ? b4 : t == 2 ? bs : bt;
                run_req(b, &rq, &rp);
                if (rp->results[0].nkeys != nk || memcmp(rp->results[0].keys, k1, nk * 8) || memcmp(rp->results[0].counts, c1, nk * 8) ||
                    memcmp(rp->results[1].mean, m1, sizeof(m1)) || memcmp(rp->results[1].var, v1, sizeof(v1))) ok = 0;
            }
            for (i = 0; i < 24; ++i) if (!isfinite(m1[i])) ok = 0;
            printf("P3 10Q HYQ_COUNTS (%zu keys) + HYQ_AVERAGES bitwise across nthreads {1, 2, 4, default} and repeats: %s\n", nk, ok ? "yes" : "NO");
            GATE(ok, "10Q nthreads determinism");
            b2->destroy(b2->self); b4->destroy(b4->self);
        }
        bs->destroy(bs->self); bt->destroy(bt->self); bd->destroy(bd->self);
    }

    /* ---------------- P2: 12Q fold scaling (fused vs unfused), default threads and nthreads = 1 */
    {
        static const int folds[3] = {1, 3, 5};
        double t[2][3][64], med[2][3]; int fu, tv; hyq_backend *b[2]; int32_t dc[2][3][4]; size_t nn[3];
        lin_build(12); build_obs(12);
        c.id = 12; c.nqubits = 12; c.nparams = 0; c.ops = ops; c.nops = circ(ops, 72, 12);
        memset(it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it[0].circuit = &c; it[0].kind = HYQ_AVERAGES; it[0].shots = 0; it[0].nobs = 24; it[0].obs = OBS;
        rq.id = 2; rq.nitems = 1; rq.items = it;
        for (tv = 0; tv < 2; ++tv) {
            const char *tn = tv ? "nthreads 1" : "default threads";
            b[0] = mk(HYQ_SIM_SUPEROP_2N, 0, 6, tv); b[1] = mk(HYQ_SIM_SUPEROP_2N, 1, 6, tv);
            if (!b[0] || !b[1]) { printf("backend creation failed\n"); return 2; }
            for (fu = 0; fu < 2; ++fu) for (f = 0; f < 3; ++f) { it[0].fold = folds[f]; run_req(b[fu], &rq, &rp); hyq_sim__debug_counts(b[fu], dc[fu][f]); nn[f] = NOPS; }
            for (r = 0; r < reps; ++r) for (fu = 1; fu >= 0; --fu) for (f = 0; f < 3; ++f) { it[0].fold = folds[f]; t[fu][f][r] = run_req(b[fu], &rq, &rp); }
            for (fu = 0; fu < 2; ++fu) for (f = 0; f < 3; ++f) med[fu][f] = median(t[fu][f], reps);
            for (fu = 1; fu >= 0; --fu) {
                printf("P2 12Q %s %s: ", fu ? "fused  " : "unfused", tn);
                for (f = 0; f < 3; ++f) printf("fold %d t_med %.3f s (native %zu, 1-rail %d, 2-rail %d, passes %d)%s", folds[f], med[fu][f], nn[f], dc[fu][f][0], dc[fu][f][1], dc[fu][f][3], f < 2 ? "; " : "\n");
            }
            printf("P2 t5/t1 (%s): fused %.3f [gate <= 1.60], unfused %.3f %s\n", tn, med[1][2] / med[1][0], med[0][2] / med[0][0],
                   tv ? "[gate >= 2.5]" : "[reported; contrast gated at nthreads 1]");
            GATE(med[1][2] / med[1][0] <= 1.60, "12Q fused fold scaling (%s) %.3f > 1.60", tn, med[1][2] / med[1][0]);
            if (tv) GATE(med[0][2] / med[0][0] >= 2.5, "12Q unfused fold scaling (nthreads 1) %.3f < 2.5", med[0][2] / med[0][0]);
            b[0]->destroy(b[0]->self); b[1]->destroy(b[1]->self);
        }
    }

    /* ---------------- optional 13Q smoke (MAX_SUPEROP_Q, 1 GiB state, cache_block_qubits = 10 clamped to 7) */
    if (big) {
        hyq_backend *b; double dt;
        lin_build(13); build_obs(12);
        c.id = 13; c.nqubits = 13; c.nparams = 0; c.ops = ops; c.nops = circ(ops, 60, 13);
        memset(it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it[0].circuit = &c; it[0].kind = HYQ_COUNTS; it[0].fold = 3; it[0].shots = 4096;
        rq.id = 3; rq.nitems = 1; rq.items = it;
        b = mk(HYQ_SIM_SUPEROP_2N, 1, 10, 0);
        dt = run_req(b, &rq, &rp);
        printf("13Q smoke (cache_block_qubits 10, fold 3, 4096 shots): %.2f s, %zu distinct outcomes\n", dt, rp->results[0].nkeys);
        GATE(rp->results[0].nkeys > 1, "13Q smoke produced no outcomes");
        b->destroy(b->self);
    }
#ifdef _OPENMP
    printf("OpenMP: on\n");
#endif
    if (g_fail) printf("R013 PERF GATES: FAIL (%d)\n", g_fail);
    else printf("R013 PERF GATES: PASS\n");
    return g_fail ? 1 : 0;
}
