/* sim/tests/bench_gpu.c - r021a G5: honest GPU vs CPU benchmarks (hot medians, wall clock of backend->run).
 * Device: the r014 bench_traj line device (heron-like rates, CORRELATED_DEPOL, exact 2Q twirl, idles + DD tags, readout
 * on) and its brick circuits (a 1Q layer on every wire, alternating nearest-neighbour CX / CZ / ECR / RZZ layers);
 * the mock compiler folds every 2Q gate (G G^-1 pairs) for fold > 1.
 *   NATIVE_SV   noiseless, 10 n gates, AVERAGES (n Z + ZZ): n = 6..26 GPU, CPU (single-threaded engine) to 22.
 *               Gates: 22Q speedup >= 8.0x, 26Q GPU < 2.5 s.
 *   PTM_PAULI   noiseless n = 6..13 and noisy twirled n = 6..13, AVERAGES. Gates: 12Q noisy >= 1.8x vs the CPU engine
 *               at its default thread count; 13Q noiseless (clean) >= 1.8x.
 *   SUPEROP_2N  noisy twirled n = 6..13, AVERAGES + COUNTS. Gates: 12Q >= 1.8x vs CPU; >= 15x vs DENSITY_MAT at 11Q
 *               (the largest DENSITY_MAT size); GPU t(fold 5) / t(fold 1) <= 1.60 at 12Q.
 *   TRAJECTORIES 60-gate brick, COUNTS: n = 6..24 at 128 shots; 18Q at 1024 shots. Gates: 18Q 1024 shots >= 1.8x vs
 *               CPU at its default thread count; 18Q 128 shots GPU < 0.50 s.
 * A CPU column is skipped (shown as "-") once its previous size took more than 20 s. Exit status 1 if any gate fails.
 * Usage: bench_gpu [reps=5] [sv26]   (sv26: only the 26Q NATIVE_SV workload, for nsys / ncu profiling) */
#define _POSIX_C_SOURCE 200809L
#include "hyq/gpu.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PI 3.14159265358979323846
#define LMAX 26
#define CAP 8192
static int g_fail = 0, g_reps = 5;
#define GATE(c, ...) do { printf((c) ? "  GATE PASS: " : "  GATE FAIL: "); printf(__VA_ARGS__); printf("\n"); if (!(c)) ++g_fail; } while (0)

static uint64_t rs = 0x2545f4914f6cdd1dULL;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static int irand(int n) { return (int)(rnd() % (uint64_t)n); }
static int is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int nang(int32_t g) { return (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ) ? 1 : 0; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }

/* ------------------------------------------------------------------ line device + identity-layout folding mock */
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
static size_t NOPS; static int32_t NA;
static void emit(int32_t g, int32_t q0, int32_t q1, double a, uint32_t fl, double i0, double i1) {
    const size_t i = NOPS++;
    G[i] = g; Q0[i] = q0; Q1[i] = q1; AB[i] = -1; FL[i] = fl; IDL[2 * i] = i0; IDL[2 * i + 1] = i1;
    if (nang(g)) { AB[i] = NA; OFF[NA] = a; ++NA; PTR[NA] = 0; }
}
static int cb(void *self, const hyq_circuit *b, const hyq_circuit *t, int32_t fold, uint64_t inst, const hyq_native **out) {
    size_t i; int k, r;
    (void)self; (void)t; (void)inst;
    NOPS = 0; NA = 0; PTR[0] = 0;
    for (i = 0; i < b->nops; ++i) {
        const hyq_op *o = &b->ops[i];
        const int32_t g = o->gate, q1 = is2q(g) ? o->q[1] : -1;
        const uint32_t fl = ((is2q(g) && g != HYQ_RZZ) ? HYQ_OP_FLAG_TWIRL_2Q : 0u) | ((i % 3 == 1) ? HYQ_OP_FLAG_DD_PULSE : 0u);
        if (NOPS + (size_t)fold + 1 > CAP) return HYQ_E_BUDGET;
        emit(g, o->q[0], q1, o->a[0].shift, fl, 0.02 * (double)(i % 4), is2q(g) ? 0.014 * (double)(i % 4) : 0.0);
        if (fold > 1 && is2q(g))
            for (r = 0; r < (fold - 1) / 2; ++r) {
                emit(g, o->q[0], q1, g == HYQ_RZZ ? -o->a[0].shift : o->a[0].shift, fl | HYQ_OP_FLAG_FOLDED, 0, 0);
                emit(g, o->q[0], q1, o->a[0].shift, fl | HYQ_OP_FLAG_FOLDED, 0, 0);
            }
    }
    for (k = 0; k < b->nqubits; ++k) LAY[k] = k;
    memset(&NAT, 0, sizeof(NAT));
    NAT.nphysical = HW.nqubits; NAT.nlogical = b->nqubits; NAT.nparams = 0; NAT.nangles = NA; NAT.nops = NOPS;
    NAT.gate = G; NAT.q0 = Q0; NAT.q1 = Q1; NAT.ang_base = AB; NAT.op_flags = FL; NAT.idle_before = IDL; NAT.ptr = PTR; NAT.off = OFF;
    NAT.layout = LAY;
    *out = &NAT;
    return HYQ_OK;
}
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
static hyq_pauli TERMS[64];
static hyq_observable OBS[64];
static int build_obs(int nq) {
    int j, n = 0;
    for (j = 0; j < nq && n < 64; ++j, ++n) { TERMS[n].x = 0; TERMS[n].z = 1ull << j; TERMS[n].coeff = 1.0; }
    for (j = 0; j + 1 < nq && n < 64; j += 3, ++n) { TERMS[n].x = 0; TERMS[n].z = 3ull << j; TERMS[n].coeff = 0.5; }
    for (j = 0; j < n; ++j) { OBS[j].nterms = 1; OBS[j].terms = &TERMS[j]; }
    return n;
}

/* ------------------------------------------------------------------ timing */
static hyq_op OPS[CAP];
static hyq_circuit C;
static hyq_item IT;
static hyq_request RQ;
static void set_req(int nq, int ngates, int kind, uint64_t shots, int32_t fold) {
    const int nobs = build_obs(nq);
    C.id = 100 + (uint64_t)nq; C.nqubits = nq; C.nparams = 0; C.ops = OPS; C.nops = circ(OPS, ngates, nq);
    memset(&IT, 0, sizeof(IT)); memset(&RQ, 0, sizeof(RQ));
    IT.circuit = &C; IT.kind = kind; IT.fold = fold; IT.shots = shots;
    if (kind == HYQ_AVERAGES) { IT.nobs = (size_t)nobs; IT.obs = OBS; }
    RQ.id = 7; RQ.nitems = 1; RQ.items = &IT;
}
static int cmpd(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
/* one warm-up (plan cache, device buffers), then the median of `reps`; a warm-up over 5 s is the only sample */
static double timed(hyq_backend *b, int reps) {
    double t[16], t0; int i; const hyq_reply *rp;
    t0 = now();
    if (b->run(b->self, &RQ, &rp) < 0) { printf("run failed: %s\n", b->error(b->self)); exit(2); }
    t[0] = now() - t0;
    if (t[0] > 5.0) return t[0];
    for (i = 0; i < reps; ++i) {
        t0 = now();
        if (b->run(b->self, &RQ, &rp) < 0) { printf("run failed: %s\n", b->error(b->self)); exit(2); }
        t[i] = now() - t0;
    }
    qsort(t, (size_t)reps, sizeof(double), cmpd);
    return t[reps / 2];
}
static hyq_backend *noisy(int method, int gpu) {
    hyq_sim_options o; hyq_sim_options_init(&o);
    o.method = method; o.cp_policy = HYQ_CP_CLIP_AER;
    return gpu ? hyq_sim_gpu_noisy_new(&HW, &o, cb, NULL, 0, 2026) : hyq_sim_noisy_new(&HW, &o, cb, NULL, 2026);
}
static void row(const char *eng, int n, double tg, double tc, const char *note) {
    if (tc > 0) printf("  %-13s %2d  GPU %9.4f s   CPU %9.4f s   speedup %7.2fx  %s\n", eng, n, tg, tc, tc / tg, note);
    else printf("  %-13s %2d  GPU %9.4f s   CPU         -     speedup       -   %s\n", eng, n, tg, note);
}

int main(int argc, char **argv) {
    hyq_gpu_info inf; int n; double sv22 = 0, sv26 = 0, ptm12 = 0, ptm13 = 0, so12 = 0, dm11 = 0, f15 = 0, tj18 = 0, tj128 = 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 1) g_reps = atoi(argv[1]);
    if (g_reps < 1 || g_reps > 16) { printf("usage: bench_gpu [reps 1..16]\n"); return 2; }
    memset(&inf, 0, sizeof(inf));
    if (!hyq_gpu_available() || hyq_gpu_query(0, &inf) != HYQ_OK) { printf("bench_gpu: no CUDA device in this build - nothing to measure\n"); return 0; }
    printf("bench_gpu: %s (sm_%d%d, %.0f MiB), hot medians of %d after 1 warm-up\n", inf.name, inf.compute_major, inf.compute_minor,
           (double)inf.total_vram_bytes / 1048576.0, g_reps);

    if (argc > 2 && strcmp(argv[2], "sv26") == 0) {  /* profiling hook: the 26Q SV workload alone (nsys / ncu) */
        hyq_backend *bg = hyq_sim_gpu_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 1);
        set_req(26, 260, HYQ_AVERAGES, 0, 1);
        printf("NATIVE_SV 26Q GPU only: %.4f s\n", timed(bg, g_reps));
        bg->destroy(bg->self);
        return 0;
    }
    /* ---------------- NATIVE_SV */
    printf("NATIVE_SV noiseless, brick 10n gates, AVERAGES (n Z + ZZ); CPU = single-threaded statevector engine\n");
    {
        double last_c = 0;
        for (n = 6; n <= 26; ++n) {
            hyq_backend *bg = hyq_sim_gpu_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 1), *bc = NULL; double tg, tc = 0;
            set_req(n, 10 * n, HYQ_AVERAGES, 0, 1);
            tg = timed(bg, g_reps);
            if (n <= 22 && last_c < 20.0) { bc = hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 1); tc = timed(bc, n >= 20 ? 1 : g_reps); last_c = tc; }
            row("NATIVE_SV", n, tg, tc, "");
            if (n == 22) sv22 = tc > 0 ? tc / tg : 0;
            if (n == 26) sv26 = tg;
            bg->destroy(bg->self); if (bc) bc->destroy(bc->self);
        }
    }
    /* ---------------- PTM_PAULI noiseless */
    printf("PTM_PAULI noiseless, brick 10n gates, AVERAGES; CPU = default OpenMP threads\n");
    for (n = 6; n <= 13; ++n) {
        hyq_backend *bg = hyq_sim_gpu_noiseless_new(HYQ_SIM_PTM_PAULI, 0, 1), *bc = hyq_sim_noiseless_new(HYQ_SIM_PTM_PAULI, 0, 1); double tg, tc;
        set_req(n, 10 * n, HYQ_AVERAGES, 0, 1);
        tg = timed(bg, g_reps); tc = timed(bc, n >= 12 ? 3 : g_reps);
        row("PTM clean", n, tg, tc, "");
        if (n == 13) ptm13 = tc / tg;
        bg->destroy(bg->self); bc->destroy(bc->self);
    }
    /* ---------------- PTM_PAULI noisy twirled */
    printf("PTM_PAULI noisy (exact 2Q twirl, idles, DD, readout), brick 10n gates, AVERAGES; CPU = default threads\n");
    {
        double last_c = 0;
        for (n = 6; n <= 13; ++n) {
            hyq_backend *bg, *bc = NULL; double tg, tc = 0;
            lin_build(n);
            bg = noisy(HYQ_SIM_PTM_PAULI, 1);
            set_req(n, 10 * n, HYQ_AVERAGES, 0, 1);
            tg = timed(bg, g_reps);
            if (last_c < 20.0) { bc = noisy(HYQ_SIM_PTM_PAULI, 0); tc = timed(bc, n >= 12 ? 3 : g_reps); last_c = tc; }
            row("PTM noisy", n, tg, tc, "");
            if (n == 12) ptm12 = tc > 0 ? tc / tg : 0;
            bg->destroy(bg->self); if (bc) bc->destroy(bc->self);
        }
    }
    /* ---------------- SUPEROP_2N noisy twirled */
    printf("SUPEROP_2N noisy (exact 2Q twirl), brick 10n gates, COUNTS 4096; CPU = default threads; DENSITY_MAT (CPU) to 11Q\n");
    {
        double last_c = 0, last_d = 0;
        for (n = 6; n <= 13; ++n) {
            hyq_backend *bg, *bc = NULL, *bd = NULL; double tg, tc = 0, td = 0; char note[64] = "";
            lin_build(n);
            bg = noisy(HYQ_SIM_SUPEROP_2N, 1);
            set_req(n, 10 * n, HYQ_COUNTS, 4096, 1);
            tg = timed(bg, g_reps);
            if (last_c < 20.0) { bc = noisy(HYQ_SIM_SUPEROP_2N, 0); tc = timed(bc, n >= 12 ? 3 : g_reps); last_c = tc; }
            if (n <= 11 && last_d < 20.0) { bd = noisy(HYQ_SIM_DENSITY_MAT, 0); td = timed(bd, n >= 10 ? 1 : 3); last_d = td; snprintf(note, sizeof(note), "DENSITY_MAT %.3f s (%.1fx)", td, td / tg); }
            row("SUPEROP noisy", n, tg, tc, note);
            if (n == 12) so12 = tc > 0 ? tc / tg : 0;
            if (n == 11) dm11 = td > 0 ? td / tg : 0;
            if (n == 12) {  /* fold scaling on the GPU, folds interleaved round by round */
                double t1[16], t5[16]; int r; const hyq_reply *rp;
                for (r = 0; r < g_reps; ++r) {
                    double t0;
                    IT.fold = 1; t0 = now(); bg->run(bg->self, &RQ, &rp); t1[r] = now() - t0;
                    IT.fold = 5; t0 = now(); bg->run(bg->self, &RQ, &rp); t5[r] = now() - t0;
                }
                qsort(t1, (size_t)g_reps, sizeof(double), cmpd); qsort(t5, (size_t)g_reps, sizeof(double), cmpd);
                f15 = t5[g_reps / 2] / t1[g_reps / 2];
                printf("  SUPEROP noisy 12  GPU fold 5 %.4f s / fold 1 %.4f s = %.3f\n", t5[g_reps / 2], t1[g_reps / 2], f15);
                IT.fold = 1;
            }
            bg->destroy(bg->self); if (bc) bc->destroy(bc->self); if (bd) bd->destroy(bd->self);
        }
    }
    /* ---------------- TRAJECTORIES */
    printf("TRAJECTORIES noisy, 60-gate brick (r014 bench_traj circuit), COUNTS; CPU = default threads\n");
    {
        double last_c = 0;
        for (n = 6; n <= 24; ++n) {
            hyq_backend *bg, *bc = NULL; double tg, tc = 0;
            lin_build(n);
            bg = noisy(HYQ_SIM_TRAJECTORIES, 1);
            set_req(n, 60, HYQ_COUNTS, 128, 1);
            tg = timed(bg, g_reps);
            if (last_c < 20.0) { bc = noisy(HYQ_SIM_TRAJECTORIES, 0); tc = timed(bc, n >= 20 ? 1 : g_reps); last_c = tc; }
            row("TRAJ 128", n, tg, tc, "");
            if (n == 18) {
                tj128 = tg;
                IT.shots = 1024;
                {
                    const double g1 = timed(bg, 3), c1 = bc ? timed(bc, 3) : 0;
                    row("TRAJ 1024", 18, g1, c1, "");
                    tj18 = c1 > 0 ? c1 / g1 : 0;
                }
                IT.shots = 128;
            }
            bg->destroy(bg->self); if (bc) bc->destroy(bc->self);
        }
    }
    printf("G5 gates:\n");
    GATE(sv22 >= 8.0, "NATIVE_SV 22Q speedup %.2fx >= 8.0x", sv22);
    GATE(sv26 > 0 && sv26 < 2.5, "NATIVE_SV 26Q GPU %.3f s < 2.5 s", sv26);
    GATE(ptm12 >= 1.8, "PTM_PAULI 12Q noisy twirled speedup %.2fx >= 1.8x", ptm12);
    GATE(ptm13 >= 1.8, "PTM_PAULI 13Q clean speedup %.2fx >= 1.8x", ptm13);
    GATE(so12 >= 1.8, "SUPEROP_2N 12Q noisy twirled speedup %.2fx >= 1.8x", so12);
    GATE(dm11 >= 15.0, "SUPEROP_2N GPU vs DENSITY_MAT at 11Q (largest DM size) %.1fx >= 15x", dm11);
    GATE(f15 > 0 && f15 <= 1.60, "SUPEROP_2N 12Q GPU t(fold 5) / t(fold 1) = %.3f <= 1.60", f15);
    GATE(tj18 >= 1.8, "TRAJECTORIES 18Q 1024 shots speedup %.2fx >= 1.8x", tj18);
    GATE(tj128 > 0 && tj128 < 0.50, "TRAJECTORIES 18Q 128 shots GPU %.3f s < 0.50 s", tj128);
    if (g_fail) printf("R021A G5 BENCH: FAIL (%d gate(s))\n", g_fail);
    else printf("R021A G5 BENCH: PASS\n");
    return g_fail ? 1 : 0;
}
