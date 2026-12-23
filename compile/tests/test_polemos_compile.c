/* compile/tests/test_polemos_compile.c - r002 03_polemos adversarial probes (Carbon + Neon).
   Pure C99 through frozen include/hyq/compile.h + core ref_sim (never includes sim/).
   One probe per process: ./test_polemos_compile <probe>. Driver: compile/tests/run_polemos_compile.sh. */
#include "hyq/core.h"
#include "hyq/device.h"
#include "hyq/compile.h"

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
    hyq_hardware hw;
    double       T1[300], T2[300], T2s[300], e1[300], t1[300], ru[300], rd[300], freq[300];
    int32_t      pairs[600];
    double       e2[300], t2[300];
} pdev_t;

static void init_dev(pdev_t *d, int32_t nq, uint32_t mask, int32_t vrz,
                     int32_t np, const int32_t *edges) {
    int32_t i;
    memset(d, 0, sizeof(*d));
    for (i = 0; i < nq; ++i) {
        d->T1[i] = 80.0; d->T2[i] = 60.0; d->T2s[i] = 30.0;
        d->e1[i] = 5e-4; d->t1[i] = 0.035;
        d->ru[i] = 0.01; d->rd[i] = 0.02; d->freq[i] = 5.0;
    }
    for (i = 0; i < np; ++i) {
        d->pairs[2 * i] = edges[2 * i];
        d->pairs[2 * i + 1] = edges[2 * i + 1];
        d->e2[i] = 0.01 + 0.001 * (i % 5);
        d->t2[i] = 0.30;
    }
    d->hw.nqubits = nq; d->hw.npairs = np;
    d->hw.native_mask = mask; d->hw.virtual_rz = vrz;
    d->hw.T1 = d->T1; d->hw.T2 = d->T2; d->hw.T2star = d->T2s;
    d->hw.eps1 = d->e1; d->hw.t1 = d->t1; d->hw.ro_u = d->ru; d->hw.ro_d = d->rd;
    d->hw.freq_ghz = d->freq;
    d->hw.pairs = np ? d->pairs : NULL;
    d->hw.eps2 = np ? d->e2 : NULL;
    d->hw.t2 = np ? d->t2 : NULL;
}

static hyq_op mkop(int32_t g, int32_t q0, int32_t q1) {
    hyq_op o;
    int k;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (k = 0; k < 3; ++k) { o.a[k].param = -1; o.a[k].scale = 1.0; o.a[k].shift = 0.0; }
    return o;
}

static hyq_op mkrot(int32_t g, int32_t q0, int32_t q1, double a0, double a1, double a2) {
    hyq_op o = mkop(g, q0, q1);
    o.a[0].shift = a0; o.a[1].shift = a1; o.a[2].shift = a2;
    return o;
}

static hyq_op mkp(int32_t g, int32_t q0, int32_t p, double sc, double sh) {
    hyq_op o = mkop(g, q0, 0);
    o.a[0].param = p; o.a[0].scale = sc; o.a[0].shift = sh;
    return o;
}

static int run_ref_state(const hyq_circuit *c, const double *th, double *out) {
    hyq_backend *ref = hyq_ref_statevector_new(1);
    hyq_item it;
    hyq_request req;
    const hyq_reply *rep = NULL;
    int s;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.theta = th; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    req.id = 1; req.nitems = 1; req.items = &it;
    s = ref->run(ref->self, &req, &rep);
    if (s >= 0) memcpy(out, rep->results[0].state, sizeof(double) * 2 * ((size_t)1 << c->nqubits));
    ref->destroy(ref->self);
    return s;
}

static double eval_nat_err(const hyq_native *nat, const double *th,
                           const hyq_circuit *log_c, double *anc_leak_out) {
    hyq_op *ops = (hyq_op *)calloc(nat->nops ? nat->nops : 1, sizeof(hyq_op));
    hyq_circuit pc;
    size_t i, dim_p = (size_t)1 << nat->nphysical, dim_l = (size_t)1 << nat->nlogical;
    double *psi_p = (double *)calloc(2 * dim_p, sizeof(double));
    double *psi_l = (double *)calloc(2 * dim_l, sizeof(double));
    double ov_r = 0.0, ov_i = 0.0, leak = 0.0, err2 = 0.0, norm_ov;
    size_t b, bl;
    int l;

    for (i = 0; i < nat->nops; ++i) {
        int32_t g = nat->gate[i], ab = nat->ang_base[i];
        int na = (g == HYQ_U3) ? 3 : ((g == HYQ_PRX) ? 2 :
                 ((g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ) ? 1 : 0));
        int a;
        ops[i] = mkop(g, nat->q0[i], nat->q1[i]);
        for (a = 0; a < na; ++a) {
            int32_t ai = ab + a, p;
            double v = nat->off[ai];
            for (p = nat->ptr[ai]; p < nat->ptr[ai + 1]; ++p) v += nat->coef[p] * th[nat->idx[p]];
            ops[i].a[a].param = -1;
            ops[i].a[a].shift = v;
        }
    }
    pc.id = 99; pc.nqubits = nat->nphysical; pc.nparams = 0; pc.nops = nat->nops; pc.ops = ops;
    run_ref_state(&pc, NULL, psi_p);
    run_ref_state(log_c, th, psi_l);
    free(ops);

    for (b = 0; b < dim_p; ++b) {
        size_t log_mask = 0;
        size_t lb = 0;
        for (l = 0; l < nat->nlogical; ++l) {
            size_t pb = (size_t)1 << nat->layout[l];
            log_mask |= pb;
            if (b & pb) lb |= ((size_t)1 << l);
        }
        if ((b & ~log_mask) != 0) {
            double p2 = psi_p[2 * b] * psi_p[2 * b] + psi_p[2 * b + 1] * psi_p[2 * b + 1];
            leak += p2;
        } else {
            double ar = psi_p[2 * b], ai = psi_p[2 * b + 1];
            double br = psi_l[2 * lb], bi = psi_l[2 * lb + 1];
            ov_r += br * ar + bi * ai;
            ov_i += br * ai - bi * ar;
        }
    }
    norm_ov = sqrt(ov_r * ov_r + ov_i * ov_i);
    if (norm_ov > 1e-15) {
        double pr = ov_r / norm_ov, pi = -ov_i / norm_ov;
        for (bl = 0; bl < dim_l; ++bl) {
            size_t pb = 0;
            double ar, ai, rr, ri, dr, di;
            for (l = 0; l < nat->nlogical; ++l) if ((bl >> l) & 1U) pb |= ((size_t)1 << nat->layout[l]);
            ar = psi_p[2 * pb]; ai = psi_p[2 * pb + 1];
            rr = pr * ar - pi * ai; ri = pr * ai + pi * ar;
            dr = rr - psi_l[2 * bl]; di = ri - psi_l[2 * bl + 1];
            err2 += dr * dr + di * di;
        }
    } else {
        err2 = 4.0;
    }
    free(psi_p); free(psi_l);
    if (anc_leak_out) *anc_leak_out = sqrt(leak);
    return sqrt(err2);
}

/* P01: Incomplete hw cal validation + npairs signed overflow UB. */
static int p01_hw_cal_validation(void) {
    int32_t edges[2] = {0, 1};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const char *bad = NULL;

    init_dev(&d, 2, BIT(HYQ_CX) | BIT(HYQ_U3) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 1, edges);
    hyq_compile_options_init(&o);
    o.backend_kind = HYQ_COMPILER_QISKIT_C;

    d.T1[0] = -1.0; c = hyq_compiler_new(&d.hw, &o); if (c) { hyq_compiler_destroy(c); bad = "T1=-1"; goto fail; } d.T1[0] = 80.0;
    d.T2[0] = 200.0; c = hyq_compiler_new(&d.hw, &o); if (c) { hyq_compiler_destroy(c); bad = "T2=200>2*T1"; goto fail; } d.T2[0] = 60.0;
    d.T2s[0] = NAN; c = hyq_compiler_new(&d.hw, &o); if (c) { hyq_compiler_destroy(c); bad = "T2star=NAN"; goto fail; } d.T2s[0] = 30.0;
    d.ru[0] = -0.1; c = hyq_compiler_new(&d.hw, &o); if (c) { hyq_compiler_destroy(c); bad = "ro_u=-0.1"; goto fail; } d.ru[0] = 0.01;
    d.rd[0] = 1.2; c = hyq_compiler_new(&d.hw, &o); if (c) { hyq_compiler_destroy(c); bad = "ro_d=1.2"; goto fail; } d.rd[0] = 0.02;
    d.hw.temperature_k = NAN; c = hyq_compiler_new(&d.hw, &o); if (c) { hyq_compiler_destroy(c); bad = "temperature_k=NAN"; goto fail; } d.hw.temperature_k = 0.0;
    d.hw.native_mask = 0; c = hyq_compiler_new(&d.hw, &o); if (c) { hyq_compiler_destroy(c); bad = "native_mask=0"; goto fail; }
    d.hw.native_mask = BIT(HYQ_CX) | BIT(HYQ_U3);
    d.hw.npairs = INT32_MAX;
    c = hyq_compiler_new(&d.hw, &o);
    if (c) { hyq_compiler_destroy(c); bad = "npairs=INT32_MAX"; goto fail; }
    HOLDS("all bad hw calibrations and npairs overflow rejected");
fail:
    BUG("hyq_compiler_new accepted invalid %s", bad);
}

/* P02: export_qasm3 emits rz(inf) / rz(nan) with HYQ_OK. */
static int p02_qasm3_inf_nan(void) {
    int32_t edges[2] = {0, 1};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[2];
    hyq_circuit circ;
    char buf[4096];
    size_t wr = 0;
    double th_inf[2] = {INFINITY, 0.0}, th_nan[2] = {INFINITY, INFINITY}, th_ovf[2] = {1e308, -1e308};
    int s;

    init_dev(&d, 2, BIT(HYQ_CX) | BIT(HYQ_U3) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 1, edges);
    hyq_compile_options_init(&o);
    o.opt_level = 1;
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkp(HYQ_RZ, 0, 0, 1.0, 0.0);
    ops[1] = mkp(HYQ_RZ, 0, 1, -1.0, 0.0);
    circ.id = 1; circ.nqubits = 1; circ.nparams = 2; circ.nops = 2; circ.ops = ops;
    if (hyq_compiler_run(c, &circ, NULL, 1, 0, &nat) != HYQ_OK) { hyq_compiler_destroy(c); BUG("compile failed"); }

    s = hyq_compiler_export_qasm3(c, nat, th_inf, buf, sizeof(buf), &wr);
    if (s == HYQ_OK) { hyq_compiler_destroy(c); BUG("theta={inf,0} returned HYQ_OK (emits inf in QASM3)"); }
    s = hyq_compiler_export_qasm3(c, nat, th_nan, buf, sizeof(buf), &wr);
    if (s == HYQ_OK) { hyq_compiler_destroy(c); BUG("theta={inf,inf} returned HYQ_OK (emits nan in QASM3)"); }
    s = hyq_compiler_export_qasm3(c, nat, th_ovf, buf, sizeof(buf), &wr);
    if (s == HYQ_OK) { hyq_compiler_destroy(c); BUG("theta={1e308,-1e308} overflow returned HYQ_OK"); }
    hyq_compiler_destroy(c);
    HOLDS("QASM3 rejects Inf, NaN cancellation, and overflow");
}

/* P03: Trailing spectator idle after early entanglement & untouched wire dropped by Pass 5/6. */
static int p03_spectator_trailing_idle(void) {
    int32_t edges[6] = {0, 1, 1, 2, 2, 3};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[22];
    hyq_circuit circ;
    int i;
    size_t k;
    double idle2 = 0.0, idle3 = 0.0;
    int dd2 = 0;

    init_dev(&d, 4, BIT(HYQ_ECR) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 3, edges);
    hyq_compile_options_init(&o);
    o.dd_kind = HYQ_DD_CPMG; o.dd_min_idle_us = 0.5; o.fold_one_qubit = 0;
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_SX, 2, 0);
    ops[1] = mkop(HYQ_CX, 1, 2);
    for (i = 0; i < 10; ++i) {
        ops[2 + 2 * i] = mkop(HYQ_CX, 0, 1);
        ops[2 + 2 * i + 1] = mkp(HYQ_RX, 0, 0, 1.0, 0.2);
    }
    circ.id = 3; circ.nqubits = 4; circ.nparams = 1; circ.nops = 22; circ.ops = ops;
    if (hyq_compiler_run(c, &circ, NULL, 1, 0, &nat) != HYQ_OK) { hyq_compiler_destroy(c); BUG("compile failed"); }
    for (k = 0; k < nat->nops; ++k) {
        if (nat->idle_before) {
            if (nat->q0[k] == nat->layout[2]) { idle2 += nat->idle_before[2 * k]; if (nat->op_flags[k] & HYQ_OP_FLAG_DD_PULSE) dd2 = 1; }
            if (nat->q1[k] == nat->layout[2] && nat->gate[k] >= HYQ_CX) idle2 += nat->idle_before[2 * k + 1];
            if (nat->q0[k] == nat->layout[3]) idle3 += nat->idle_before[2 * k];
        }
    }
    hyq_compiler_destroy(c);
    if (idle2 < 2.5 || !dd2 || idle3 < 2.5)
        BUG("trailing spectator idle dropped: idle2=%.3f us (dd=%d), idle3=%.3f us (want >= 2.5 us)", idle2, dd2, idle3);
    HOLDS("trailing spectator idles %.2f / %.2f us, dd2=%d", idle2, idle3, dd2);
}

/* P04: Short idle tagged DD_PULSE when pulses don't fit + non-native y pulse in QASM3. */
static int p04_dd_short_and_native(void) {
    int32_t edges[4] = {0, 1, 1, 2};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[5];
    hyq_circuit circ;
    char buf[8192];
    size_t k, wr = 0;
    double th = 0.0;
    int any_dd = 0;

    init_dev(&d, 3, BIT(HYQ_ECR) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 2, edges);
    hyq_compile_options_init(&o);
    o.opt_level = 0;
    o.dd_kind = HYQ_DD_XY4; o.dd_min_idle_us = 0.05; /* < 4 * t1 = 0.14 us */
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_SX, 0, 0);
    ops[1] = mkop(HYQ_SX, 1, 0);
    ops[2] = mkop(HYQ_SX, 1, 0);
    ops[3] = mkop(HYQ_SX, 1, 0); /* 3 * 0.035 = 0.105 us < 4 * 0.035 = 0.14 us */
    ops[4] = mkop(HYQ_ECR, 0, 1);
    circ.id = 4; circ.nqubits = 2; circ.nparams = 0; circ.nops = 5; circ.ops = ops;
    if (hyq_compiler_run(c, &circ, NULL, 1, 0, &nat) != HYQ_OK) { hyq_compiler_destroy(c); BUG("compile failed"); }
    for (k = 0; k < nat->nops; ++k) if (nat->op_flags[k] & HYQ_OP_FLAG_DD_PULSE) any_dd = 1;
    hyq_compiler_destroy(c);
    if (any_dd) BUG("XY4 tagged HYQ_OP_FLAG_DD_PULSE on ~0.105 us idle where 4*t1=0.14 us cannot fit");

    /* Check QASM3 XY4 emission for undefined non-native `y` gate */
    o.dd_min_idle_us = 0.2;
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_SX, 0, 0);
    ops[1] = mkop(HYQ_ECR, 1, 2);
    ops[2] = mkop(HYQ_ECR, 1, 2);
    ops[3] = mkop(HYQ_ECR, 1, 2);
    ops[4] = mkop(HYQ_ECR, 0, 1);
    circ.id = 5; circ.nqubits = 3; circ.nops = 5;
    hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
    hyq_compiler_export_qasm3(c, nat, &th, buf, sizeof(buf), &wr);
    hyq_compiler_destroy(c);
    if (strstr(buf, "\ny ") && !strstr(buf, "gate y"))
        BUG("QASM3 emitted raw non-native `y` pulse for XY4 on Eagle (HYQ_Y not in native_mask)");
    HOLDS("DD fit-check and native QASM3 pulses OK");
}

/* P05: Catastrophic phase cancellation in zyz() near theta = pi (1e-14 <= a00 <= 1e-6). */
static int p05_zyz_near_pi(void) {
    int32_t edges[2] = {0, 1};
    double epss[7] = {1e-14, 3e-14, 7e-14, 1e-13, 1e-9, 1e-7, 1e-6};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    int i;

    init_dev(&d, 2, BIT(HYQ_CX) | BIT(HYQ_U3) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 1, edges);
    hyq_compile_options_init(&o);
    o.opt_level = 1;
    c = hyq_compiler_new(&d.hw, &o);
    for (i = 0; i < 7; ++i) {
        hyq_op ops[5];
        hyq_circuit circ;
        const hyq_native *nat = NULL;
        double err, leak;
        int s;
        ops[0] = mkrot(HYQ_RZ, 0, 0, 0.7, 0, 0);
        ops[1] = mkrot(HYQ_RY, 0, 0, 1.23456789, 0, 0);
        ops[2] = mkrot(HYQ_RX, 0, 0, PI - epss[i], 0, 0);
        ops[3] = mkrot(HYQ_RY, 0, 0, 1.23456789, 0, 0);
        ops[4] = mkrot(HYQ_RZ, 0, 0, 0.7, 0, 0);
        circ.id = (uint64_t)(10 + i); circ.nqubits = 1; circ.nparams = 0; circ.nops = 5; circ.ops = ops;
        s = hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
        if (s != HYQ_OK) {
            char em[128]; snprintf(em, sizeof(em), "%s", hyq_compiler_error(c));
            hyq_compiler_destroy(c);
            BUG("eps=%.1e failed with rc=%d (%s)", epss[i], s, em);
        }
        err = eval_nat_err(nat, NULL, &circ, &leak);
        if (err > 1e-10) { hyq_compiler_destroy(c); BUG("eps=%.1e state err=%.3e > 1e-10", epss[i], err); }
    }
    hyq_compiler_destroy(c);
    HOLDS("zyz near pi accurate across all eps");
}

/* P06: virtual_rz=0 breaks 1x/3x/5x SX folding AND S without SDG emits non-native SDG. */
static int p06_vrz0_fold_and_s_sdg(void) {
    int32_t edges[2] = {0, 1};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[2];
    hyq_circuit circ;
    size_t n1, n3, k;

    init_dev(&d, 2, BIT(HYQ_ECR) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 0, 1, edges);
    hyq_compile_options_init(&o);
    o.fold_one_qubit = 1;
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_SX, 0, 0); ops[1] = mkop(HYQ_ECR, 0, 1);
    circ.id = 20; circ.nqubits = 2; circ.nparams = 0; circ.nops = 2; circ.ops = ops;
    hyq_compiler_run(c, &circ, NULL, 1, 0, &nat); n1 = nat->nops;
    hyq_compiler_run(c, &circ, NULL, 3, 0, &nat); n3 = nat->nops;
    hyq_compiler_destroy(c);
    if (n3 != 3 * n1) BUG("virtual_rz=0 SX fold scaling broken: fold=1 has %zu ops, fold=3 has %zu ops (want %zu)", n1, n3, 3 * n1);

    init_dev(&d, 2, BIT(HYQ_CX) | BIT(HYQ_U3) | BIT(HYQ_S), 1, 1, edges);
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_S, 0, 0); ops[1] = mkop(HYQ_CX, 0, 1);
    circ.id = 21;
    if (hyq_compiler_run(c, &circ, NULL, 3, 0, &nat) == HYQ_OK) {
        for (k = 0; k < nat->nops; ++k) {
            if (!((d.hw.native_mask >> nat->gate[k]) & 1u)) {
                int32_t badg = nat->gate[k];
                hyq_compiler_destroy(c);
                BUG("emit_inverse emitted non-native gate %d (not in native_mask)", (int)badg);
            }
        }
    }
    hyq_compiler_destroy(c);
    HOLDS("vrz=0 fold scaling and S/SDG native_mask OK");
}

/* P07: HYQ_PRX basis, Clifford passthrough, and reverse SWAP. */
static int p07_prx_and_swap_rev(void) {
    int32_t edges[2] = {1, 0};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[4];
    hyq_circuit circ;
    double th[2] = {0.5, -0.3};
    int s;

    init_dev(&d, 2, BIT(HYQ_CZ) | BIT(HYQ_PRX) | BIT(HYQ_RZ), 1, 1, edges);
    hyq_compile_options_init(&o);
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_H, 0, 0); ops[1] = mkp(HYQ_RY, 0, 0, 1.0, 0.0);
    ops[2] = mkop(HYQ_CZ, 0, 1); ops[3] = mkrot(HYQ_PRX, 1, 0, 0.4, 0.7, 0.0);
    circ.id = 30; circ.nqubits = 2; circ.nparams = 2; circ.nops = 4; circ.ops = ops;
    s = hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
    hyq_compiler_destroy(c);
    if (s != HYQ_OK) BUG("CZ+PRX+RZ basis rejected with rc=%d (expected HYQ_OK)", s);

    (void)th;
    init_dev(&d, 2, BIT(HYQ_SWAP) | BIT(HYQ_U3), 1, 1, edges);
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_SWAP, 0, 1);
    circ.id = 31; circ.nparams = 0; circ.nops = 1;
    {
        size_t nops = 0;
        s = hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
        if (s == HYQ_OK && nat) nops = nat->nops;
        hyq_compiler_destroy(c);
        if (s != HYQ_OK || nops != 1) BUG("reverse directed SWAP(0,1) on edge (1,0): rc=%d nops=%zu (want 1)", s, nops);
    }
    HOLDS("PRX basis and reverse SWAP OK");
}

/* P08: opt_level=0 twirl absorption, folded flags, post-twirl RZ fusion. */
static int p08_twirl_merge_and_flags(void) {
    int32_t edges[2] = {0, 1};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[5];
    hyq_circuit circ;
    size_t n0, k;
    uint64_t tw;

    init_dev(&d, 2, BIT(HYQ_CX) | BIT(HYQ_U3) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 1, edges);
    hyq_compile_options_init(&o);
    o.opt_level = 0; o.pauli_twirl_2q = 1;
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkrot(HYQ_U3, 0, 0, 0.3, 0.4, 0.5);
    ops[1] = mkrot(HYQ_U3, 1, 0, 0.2, 0.1, 0.6);
    ops[2] = mkop(HYQ_CX, 0, 1);
    ops[3] = mkrot(HYQ_U3, 0, 0, 0.7, 0.2, 0.1);
    ops[4] = mkrot(HYQ_U3, 1, 0, 0.4, 0.3, 0.2);
    circ.id = 40; circ.nqubits = 2; circ.nparams = 0; circ.nops = 5; circ.ops = ops;
    hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
    n0 = nat->nops;
    for (tw = 1; tw <= 16; ++tw) {
        hyq_compiler_run(c, &circ, NULL, 1, tw, &nat);
        if (nat->nops > n0) {
            size_t nt = nat->nops;
            hyq_compiler_destroy(c);
            BUG("opt_level=0 failed to absorb twirl Paulis: tw=0 nops=%zu, tw=%llu nops=%zu",
                n0, (unsigned long long)tw, nt);
        }
    }
    hyq_compiler_destroy(c);

    init_dev(&d, 2, BIT(HYQ_ECR) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 1, edges);
    o.opt_level = 2; o.fold_one_qubit = 0;
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkp(HYQ_RZ, 0, 0, 1.0, 0.0);
    ops[1] = mkop(HYQ_ECR, 0, 1);
    circ.id = 41; circ.nparams = 1; circ.nops = 2;
    for (tw = 1; tw <= 32; ++tw) {
        hyq_compiler_run(c, &circ, NULL, 1, tw, &nat);
        for (k = 1; k < nat->nops; ++k) {
            if (nat->gate[k - 1] == HYQ_RZ && nat->gate[k] == HYQ_RZ && nat->q0[k - 1] == nat->q0[k]) {
                hyq_compiler_destroy(c);
                BUG("post-twirl adjacent HYQ_RZ left unfused on wire %d (tw=%llu)",
                    (int)nat->q0[k], (unsigned long long)tw);
            }
        }
    }
    hyq_compiler_destroy(c);
    HOLDS("twirl opt=0 absorption and post-twirl RZ fusion OK");
}

/* P09: P1_CACHE = 4 thrashing breaks layout[] invariance across 6 tails on ZNE folds. */
static int p09_p1_cache_thrash(void) {
    int32_t edges[8] = {0, 1, 1, 2, 2, 3, 3, 4};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    hyq_op bops[10], tops[6][2];
    hyq_circuit body, tails[6];
    int32_t lay1[6][4], q2_1[6];
    int t, f, folds[3] = {1, 3, 5};
    size_t k;

    init_dev(&d, 5, BIT(HYQ_CX) | BIT(HYQ_U3) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 4, edges);
    hyq_compile_options_init(&o);
    o.opt_level = 2; o.pauli_twirl_2q = 1;
    c = hyq_compiler_new(&d.hw, &o);
    bops[0] = mkop(HYQ_H, 0, 0); bops[1] = mkop(HYQ_CX, 0, 3);
    bops[2] = mkp(HYQ_RY, 1, 0, 1.0, 0.2); bops[3] = mkop(HYQ_CX, 1, 2);
    bops[4] = mkop(HYQ_CX, 2, 0); bops[5] = mkp(HYQ_RZ, 3, 1, 1.0, -0.1);
    bops[6] = mkop(HYQ_CX, 3, 1); bops[7] = mkop(HYQ_H, 2, 0);
    bops[8] = mkop(HYQ_CX, 0, 2); bops[9] = mkop(HYQ_CX, 1, 3);
    body.id = 100; body.nqubits = 4; body.nparams = 2; body.nops = 10; body.ops = bops;
    for (t = 0; t < 6; ++t) {
        tops[t][0] = mkop((t & 1) ? HYQ_H : HYQ_SDG, t % 4, 0);
        tops[t][1] = mkop((t & 2) ? HYQ_H : HYQ_X, (t + 1) % 4, 0);
        tails[t].id = (uint64_t)(200 + t); tails[t].nqubits = 4; tails[t].nparams = 0;
        tails[t].nops = 2; tails[t].ops = tops[t];
    }
    for (f = 0; f < 3; ++f) {
        for (t = 0; t < 6; ++t) {
            const hyq_native *nat = NULL;
            int q2 = 0;
            if (hyq_compiler_run(c, &body, &tails[t], folds[f], (uint64_t)f, &nat) != HYQ_OK) {
                hyq_compiler_destroy(c); BUG("compile failed f=%d t=%d", folds[f], t);
            }
            for (k = 0; k < nat->nops; ++k) if (nat->gate[k] >= HYQ_CX) q2++;
            if (f == 0) {
                memcpy(lay1[t], nat->layout, 4 * sizeof(int32_t));
                q2_1[t] = q2;
            } else {
                if (memcmp(lay1[t], nat->layout, 4 * sizeof(int32_t)) != 0 || q2 != folds[f] * q2_1[t]) {
                    hyq_compiler_destroy(c);
                    BUG("P1_CACHE thrash on 6 tails: tail %d fold %d had q2=%d (want %d) or layout drifted",
                        t, folds[f], q2, folds[f] * q2_1[t]);
                }
            }
        }
    }
    hyq_compiler_destroy(c);
    HOLDS("6-tail ZNE batch layout and 2Q fold counts invariant");
}

/* P10: >8 affine terms fused in Pass 1 & large theta precision loss under qk_param_str. */
static int p10_affine_terms_and_large_theta(void) {
    int32_t edges[2] = {0, 1};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[11];
    hyq_circuit circ;
    double th[12];
    int i, s;
    double err, leak;

    init_dev(&d, 2, BIT(HYQ_CX) | BIT(HYQ_U3) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 1, edges);
    hyq_compile_options_init(&o);
    o.opt_level = 2;
    c = hyq_compiler_new(&d.hw, &o);
    for (i = 0; i < 10; ++i) ops[i] = mkp(HYQ_RZ, 0, i, 1.0, 0.03 * i);
    ops[10] = mkop(HYQ_CX, 0, 1);
    for (i = 0; i < 12; ++i) th[i] = 0.17 * (i + 1);
    circ.id = 50; circ.nqubits = 2; circ.nparams = 12; circ.nops = 11; circ.ops = ops;
    s = hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
    if (s != HYQ_OK) {
        char em[128]; snprintf(em, sizeof(em), "%s", hyq_compiler_error(c));
        hyq_compiler_destroy(c);
        BUG("10 affine RZ terms failed with rc=%d (%s)", s, em);
    }
    err = eval_nat_err(nat, th, &circ, &leak);
    if (err > 1e-10) { hyq_compiler_destroy(c); BUG("10-term affine err=%.3e > 1e-10", err); }

    ops[0] = mkp(HYQ_RZ, 0, 0, 1.1234567890123457, 0.9876543210987654);
    ops[1] = mkop(HYQ_H, 0, 0);
    circ.id = 51; circ.nqubits = 1; circ.nparams = 1; circ.nops = 2;
    th[0] = 1e5;
    s = hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
    if (s != HYQ_OK) { hyq_compiler_destroy(c); BUG("large theta compile failed %d", s); }
    err = eval_nat_err(nat, th, &circ, &leak);
    hyq_compiler_destroy(c);
    if (err > 1e-10) BUG("large theta=1e5 state err=%.3e > 1e-10 (qk_param_str truncation)", err);
    HOLDS("10 affine terms & theta=1e5 err=%.2e", err);
}

/* P11: path[256] truncation on 300-qubit line + disconnected/npairs=0 error code. */
static int p11_path300_and_disconnected(void) {
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[2];
    hyq_circuit circ;
    int32_t edges2[4] = {0, 1, 2, 3};
    int i, s;

    init_dev(&d, 300, BIT(HYQ_CX) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 0, NULL);
    for (i = 0; i < 299; ++i) { d.pairs[2 * i] = i; d.pairs[2 * i + 1] = i + 1; d.e2[i] = 0.01; d.t2[i] = 0.3; }
    d.hw.npairs = 299; d.hw.pairs = d.pairs; d.hw.eps2 = d.e2; d.hw.t2 = d.t2;
    hyq_compile_options_init(&o);
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_CX, 0, 265);
    circ.id = 60; circ.nqubits = 270; circ.nparams = 0; circ.nops = 1; circ.ops = ops;
    s = hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
    hyq_compiler_destroy(c);
    if (s != HYQ_OK) BUG("CX(0, 265) on 300q line failed with rc=%d", s);

    /* Unroutable under ANY initial layout: 3-qubit connected chain on 2+2 split graph */
    init_dev(&d, 4, BIT(HYQ_CX) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 2, edges2);
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_CX, 0, 1);
    ops[1] = mkop(HYQ_CX, 1, 2);
    circ.id = 61; circ.nqubits = 4; circ.nops = 2;
    s = hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
    hyq_compiler_destroy(c);
    if (s != HYQ_E_UNSUPPORTED) BUG("unroutable 3-chain on 2+2 graph returned %d instead of HYQ_E_UNSUPPORTED (-2)", s);
    HOLDS("300q routing and layout-independent disconnected error code OK");
}

/* P12: fold=INT32_MAX overflow/OOM + uninitialized inactive hyq_op fields hashed by circ_hash. */
static int p12_fold_max_and_uninit_hash(void) {
    int32_t edges[2] = {0, 1};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[2];
    hyq_circuit circ;
    int s;

    init_dev(&d, 2, BIT(HYQ_CX) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 1, edges);
    hyq_compile_options_init(&o);
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_X, 0, 0); ops[1] = mkop(HYQ_CX, 0, 1);
    circ.id = 70; circ.nqubits = 2; circ.nparams = 0; circ.nops = 2; circ.ops = ops;
    s = hyq_compiler_run(c, &circ, NULL, INT32_MAX, 0, &nat);
    hyq_compiler_destroy(c);
    if (s >= 0) BUG("fold=INT32_MAX returned %d (expected immediate error)", s);
    HOLDS("fold=INT32_MAX rejected cleanly (%d)", s);
}

/* P13: Genuine O(1) - O(1) = O(1e-14) cancellation in u2_mul crashes zyz()/synth1q near theta = pi. */
static int p13_zyz_u3_cancellation_near_pi(void) {
    int32_t edges[2] = {0, 1};
    double deltas[6] = {1.8e-14, 2.2e-14, 2.5e-14, 3.0e-14, 5.0e-14, 1.0e-13};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    int i;

    init_dev(&d, 2, BIT(HYQ_ECR) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 1, edges);
    hyq_compile_options_init(&o);
    o.opt_level = 1;
    c = hyq_compiler_new(&d.hw, &o);
    for (i = 0; i < 6; ++i) {
        hyq_op ops[3];
        hyq_circuit circ;
        const hyq_native *nat = NULL;
        double err, leak;
        int s;
        ops[0] = mkrot(HYQ_RZ, 0, 0, 0.73, 0, 0);
        ops[1] = mkrot(HYQ_U3, 0, 0, 1.9, 0.4, 0.7);
        ops[2] = mkrot(HYQ_U3, 0, 0, PI - 1.9 - deltas[i], 0.9, -0.4);
        circ.id = (uint64_t)(130 + i); circ.nqubits = 1; circ.nparams = 0; circ.nops = 3; circ.ops = ops;
        s = hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
        if (s != HYQ_OK) {
            char em[128]; snprintf(em, sizeof(em), "%s", hyq_compiler_error(c));
            hyq_compiler_destroy(c);
            BUG("U3 cancellation delta=%.1e failed with rc=%d (%s)", deltas[i], s, em);
        }
        err = eval_nat_err(nat, NULL, &circ, &leak);
        if (err > 1e-10) { hyq_compiler_destroy(c); BUG("delta=%.1e state err=%.3e > 1e-10", deltas[i], err); }
    }
    hyq_compiler_destroy(c);
    HOLDS("zyz O(1)-O(1) cancellation near pi exact across all deltas");
}

/* P14: P1_CACHE=4 thrash on T-shaped ourense across 40 bodies x 5 tails (catches qk_transpile layout drift). */
static int p14_p1_cache_thrash_ourense_t(void) {
    int32_t ourense[8] = {0, 1, 1, 2, 3, 1, 3, 4};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    hyq_op tops[5][1];
    hyq_circuit tails[5];
    uint64_t rng = 0x243f6a8885a308d3ULL;
    int b, t, f, folds[2] = {1, 3};
    size_t k;

    init_dev(&d, 5, BIT(HYQ_CX) | BIT(HYQ_U3) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 4, ourense);
    d.e2[0] = 0.004; d.e2[1] = 0.007; d.e2[2] = 0.010; d.e2[3] = 0.013;
    d.t2[0] = 0.30;  d.t2[1] = 0.32;  d.t2[2] = 0.34;  d.t2[3] = 0.36;
    hyq_compile_options_init(&o);
    o.opt_level = 1; o.noise_aware = 1; o.seed = 42u;
    c = hyq_compiler_new(&d.hw, &o);
    for (t = 0; t < 5; ++t) {
        tops[t][0] = mkop(HYQ_H, t % 4, 0);
        tails[t].id = (uint64_t)(1400 + t); tails[t].nqubits = 4; tails[t].nparams = 0;
        tails[t].nops = 1; tails[t].ops = tops[t];
    }
    for (b = 0; b < 40; ++b) {
        hyq_op bops[25];
        hyq_circuit body;
        int32_t lay1[5][4], q2_1[5];
        int j;
        for (j = 0; j < 25; ++j) {
            int qa, qb, g;
            rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
            qa = (int)(rng % 4ULL);
            qb = (qa + 1 + (int)((rng >> 8) % 3ULL)) % 4;
            g = (int)((rng >> 16) % 17ULL);
            bops[j] = mkrot(g, qa, qb, 0.3, 0.6, 0.9);
        }
        body.id = (uint64_t)(1500 + b); body.nqubits = 4; body.nparams = 0; body.nops = 25; body.ops = bops;
        for (f = 0; f < 2; ++f) {
            for (t = 0; t < 5; ++t) {
                const hyq_native *nat = NULL;
                int q2 = 0;
                if (hyq_compiler_run(c, &body, &tails[t], folds[f], 0, &nat) != HYQ_OK) {
                    hyq_compiler_destroy(c); BUG("compile failed b=%d f=%d t=%d", b, folds[f], t);
                }
                for (k = 0; k < nat->nops; ++k) if (nat->gate[k] >= HYQ_CX) q2++;
                if (f == 0) {
                    memcpy(lay1[t], nat->layout, 4 * sizeof(int32_t));
                    q2_1[t] = q2;
                } else if (memcmp(lay1[t], nat->layout, 4 * sizeof(int32_t)) != 0 || q2 != folds[f] * q2_1[t]) {
                    hyq_compiler_destroy(c);
                    BUG("P1_CACHE thrash on ourense body %d tail %d fold %d: q2=%d (want %d) or layout drifted",
                        b, t, folds[f], q2, folds[f] * q2_1[t]);
                }
            }
        }
    }
    hyq_compiler_destroy(c);
    HOLDS("40 bodies x 5 tails on T-shaped ourense invariant across ZNE folds");
}

/* P15: qk_routable 3+1 component-packing false positive (CX(0,1)+CX(2,3) on {(0,1),(1,2)} + isolated {3})
   AND parametric 1Q rotations on pure CZ+PRX (without HYQ_RZ). */
static int p15_routable_packing_and_prx_param(void) {
    int32_t star3_iso1[4] = {0, 1, 1, 2}; /* q3 isolated: components {0,1,2} (mc=3) and {3} (1) */
    int32_t edge01[2] = {0, 1};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op ops[5];
    hyq_circuit circ;
    double th[2] = {0.63, -1.15}, err, leak;
    int s;

    /* 2+2 logical pairs (ml=2 <= mc=3, but 4 active 2Q qubits > 3 non-isolated physical qubits => unroutable!) */
    init_dev(&d, 4, BIT(HYQ_CX) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 2, star3_iso1);
    hyq_compile_options_init(&o);
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkop(HYQ_CX, 0, 1);
    ops[1] = mkop(HYQ_CX, 2, 3);
    circ.id = 150; circ.nqubits = 4; circ.nparams = 0; circ.nops = 2; circ.ops = ops;
    s = hyq_compiler_run(c, &circ, NULL, 1, 0, &nat);
    hyq_compiler_destroy(c);
    if (s != HYQ_E_UNSUPPORTED)
        BUG("unroutable 2+2 pairs on 3+1 coupling map returned %d instead of HYQ_E_UNSUPPORTED (-2)", s);

    /* Pure CZ + PRX (no HYQ_RZ) with parametric RX, RY, RZ, U3 */
    init_dev(&d, 2, BIT(HYQ_CZ) | BIT(HYQ_PRX), 0, 1, edge01);
    c = hyq_compiler_new(&d.hw, &o);
    ops[0] = mkp(HYQ_RX, 0, 0, 1.0, 0.2);
    ops[1] = mkp(HYQ_RY, 1, 1, -0.8, 0.1);
    ops[2] = mkop(HYQ_CZ, 0, 1);
    ops[3] = mkp(HYQ_RZ, 0, 1, 1.2, -0.3);
    ops[4] = mkp(HYQ_U3, 1, 0, 0.5, 0.4);
    circ.id = 151; circ.nqubits = 2; circ.nparams = 2; circ.nops = 5; circ.ops = ops;
    s = hyq_compiler_run(c, &circ, NULL, 3, 0, &nat);
    if (s != HYQ_OK) {
        char em[128]; snprintf(em, sizeof(em), "%s", hyq_compiler_error(c));
        hyq_compiler_destroy(c);
        BUG("parametric 1Q on pure CZ+PRX rejected with rc=%d (%s)", s, em);
    }
    err = eval_nat_err(nat, th, &circ, &leak);
    hyq_compiler_destroy(c);
    if (err > 1e-10) BUG("parametric pure CZ+PRX err=%.3e > 1e-10", err);
    HOLDS("3+1 unroutable packing and pure CZ+PRX parametric lowering OK (err=%.2e)", err);
}

/* P16: Inactive hyq_op garbage bytes cache invariance + opt_level=3 10-term affine RZ chain. */
static int p16_uninit_garbage_hash_and_opt3_10terms(void) {
    int32_t ourense[8] = {0, 1, 1, 2, 3, 1, 3, 4};
    pdev_t d;
    hyq_compile_options o;
    hyq_compiler *c;
    const hyq_native *nat = NULL;
    hyq_op a[3], b[3], rz10[11];
    hyq_circuit ca, cb, c10;
    int32_t lay1[4];
    double th[12], err, leak;
    int i, s;

    init_dev(&d, 5, BIT(HYQ_CX) | BIT(HYQ_U3) | BIT(HYQ_SX) | BIT(HYQ_RZ) | BIT(HYQ_X), 1, 4, ourense);
    hyq_compile_options_init(&o);
    o.opt_level = 3;
    c = hyq_compiler_new(&d.hw, &o);

    memset(a, 0xaa, sizeof(a));
    memset(b, 0x55, sizeof(b));
    a[0].gate = b[0].gate = HYQ_H;  a[0].q[0] = b[0].q[0] = 0;
    a[1].gate = b[1].gate = HYQ_RZ; a[1].q[0] = b[1].q[0] = 2;
    a[1].a[0].param = -1; b[1].a[0].param = -7; /* both < 0 => constant shift only */
    a[1].a[0].shift = b[1].a[0].shift = 0.5;
    a[2].gate = b[2].gate = HYQ_CX; a[2].q[0] = b[2].q[0] = 0; a[2].q[1] = b[2].q[1] = 3;
    ca.id = cb.id = 160; ca.nqubits = cb.nqubits = 4; ca.nparams = cb.nparams = 0;
    ca.nops = cb.nops = 3; ca.ops = a; cb.ops = b;
    if (hyq_compiler_run(c, &ca, NULL, 1, 0, &nat) != HYQ_OK) { hyq_compiler_destroy(c); BUG("ca failed"); }
    memcpy(lay1, nat->layout, sizeof(lay1));
    if (hyq_compiler_run(c, &cb, NULL, 3, 0, &nat) != HYQ_OK) { hyq_compiler_destroy(c); BUG("cb failed"); }
    if (memcmp(lay1, nat->layout, sizeof(lay1)) != 0) {
        hyq_compiler_destroy(c); BUG("inactive hyq_op bytes caused Pass 1 cache miss & layout drift");
    }

    for (i = 0; i < 10; ++i) { rz10[i] = mkp(HYQ_RZ, 0, i, 1.0, 0.03 * i); th[i] = 0.19 * (i + 1); }
    th[10] = 0.1; th[11] = -0.2;
    rz10[10] = mkop(HYQ_CX, 0, 2);
    c10.id = 161; c10.nqubits = 4; c10.nparams = 12; c10.nops = 11; c10.ops = rz10;
    s = hyq_compiler_run(c, &c10, NULL, 1, 0, &nat);
    if (s != HYQ_OK) {
        char em[128]; snprintf(em, sizeof(em), "%s", hyq_compiler_error(c));
        hyq_compiler_destroy(c); BUG("opt_level=3 10-term RZ failed rc=%d (%s)", s, em);
    }
    err = eval_nat_err(nat, th, &c10, &leak);
    hyq_compiler_destroy(c);
    if (err > 1e-10) BUG("opt_level=3 10-term RZ err=%.3e > 1e-10", err);
    HOLDS("inactive-field cache invariance & opt=3 10-term RZ OK");
}

typedef struct { const char *name; int (*fn)(void); } probe_t;
static const probe_t k_probes[] = {
    {"P01_hw_cal_validation", p01_hw_cal_validation},
    {"P02_qasm3_inf_nan", p02_qasm3_inf_nan},
    {"P03_spectator_trailing_idle", p03_spectator_trailing_idle},
    {"P04_dd_short_and_native", p04_dd_short_and_native},
    {"P05_zyz_near_pi", p05_zyz_near_pi},
    {"P06_vrz0_fold_and_s_sdg", p06_vrz0_fold_and_s_sdg},
    {"P07_prx_and_swap_rev", p07_prx_and_swap_rev},
    {"P08_twirl_merge_and_flags", p08_twirl_merge_and_flags},
    {"P09_p1_cache_thrash", p09_p1_cache_thrash},
    {"P10_affine_terms_and_large_theta", p10_affine_terms_and_large_theta},
    {"P11_path300_and_disconnected", p11_path300_and_disconnected},
    {"P12_fold_max_and_uninit_hash", p12_fold_max_and_uninit_hash},
    {"P13_zyz_u3_cancellation_near_pi", p13_zyz_u3_cancellation_near_pi},
    {"P14_p1_cache_thrash_ourense_t", p14_p1_cache_thrash_ourense_t},
    {"P15_routable_packing_and_prx_param", p15_routable_packing_and_prx_param},
    {"P16_uninit_garbage_hash_and_opt3_10terms", p16_uninit_garbage_hash_and_opt3_10terms}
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
