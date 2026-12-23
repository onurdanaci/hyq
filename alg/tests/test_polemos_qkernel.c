/* test_polemos_qkernel.c - 03_polemos adversarial C99 probe for r009 hyq_qkernel.
   Compiles cleanly with: -std=c99 -pedantic -Wall -Wextra -Werror */
#include "hyq/alg.h"
#include "hyq/core.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define P_PI 3.14159265358979323846

static int g_hold = 0;
static int g_broken = 0;

static void probe(int cond, const char *tag, const char *detail) {
    if (cond) {
        ++g_hold;
    } else {
        ++g_broken;
        printf("BROKEN [%s]: %s\n", tag, detail ? detail : "");
    }
}

typedef struct {
    double re;
    double im;
} cpx_t;

static int popc64(uint64_t v) {
    int c = 0;
    while (v) {
        v &= v - 1ULL;
        ++c;
    }
    return c;
}

static uint64_t g_seed = 0x9009C0FFEE12345ULL;
static double next_u(void) {
    uint64_t z = (g_seed += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    z = z ^ (z >> 31);
    return 2.0 * ((double)(z >> 11) / 9007199254740992.0) - 1.0;
}

/* Exact n_train-length heap allocation so ASan immediately traps any read of y_optional[m >= n_train] */
static double *alloc_y_exact(const double *src, size_t n_train) {
    double *p = (double *)malloc((n_train ? n_train : 1) * sizeof(double));
    if (p && n_train > 0) {
        memcpy(p, src, n_train * sizeof(double));
    }
    return p;
}

static hyq_op op_mk(int32_t g, int32_t q0, int32_t q1, double shift) {
    hyq_op o;
    int a;
    memset(&o, 0, sizeof(o));
    o.gate = g;
    o.q[0] = q0;
    o.q[1] = q1;
    for (a = 0; a < 3; ++a) {
        o.a[a].param = -1;
        o.a[a].scale = 0.0;
        o.a[a].shift = 0.0;
    }
    o.a[0].shift = shift;
    return o;
}

static hyq_op op_par(hyq_op o, int slot, int32_t param, double scale, double shift) {
    o.a[slot].param = param;
    o.a[slot].scale = scale;
    o.a[slot].shift = shift;
    return o;
}

static int exact_psi(hyq_backend *be, const hyq_circuit *fm, const double *theta, cpx_t *psi) {
    hyq_item it;
    hyq_request rq;
    const hyq_reply *rp = NULL;
    size_t i;
    const size_t dim = (size_t)1 << fm->nqubits;
    memset(&it, 0, sizeof(it));
    it.circuit = fm;
    it.theta = theta;
    it.kind = HYQ_EXACT_STATE;
    it.fold = 1;
    rq.id = 9101;
    rq.nitems = 1;
    rq.items = &it;
    if (be->run(be->self, &rq, &rp) != HYQ_OK || !rp || !rp->results || rp->results[0].status < 0 || !rp->results[0].state) {
        return -1;
    }
    for (i = 0; i < dim; ++i) {
        psi[i].re = rp->results[0].state[2 * i];
        psi[i].im = rp->results[0].state[2 * i + 1];
    }
    return 0;
}

static double overlap_sq(const cpx_t *a, const cpx_t *b, size_t dim) {
    double re = 0.0;
    double im = 0.0;
    size_t i;
    for (i = 0; i < dim; ++i) {
        re += a[i].re * b[i].re + a[i].im * b[i].im;
        im += a[i].re * b[i].im - a[i].im * b[i].re;
    }
    return re * re + im * im;
}

static double pauli_ev(const cpx_t *psi, size_t dim, uint64_t x, uint64_t z) {
    const int ny = popc64(x & z) & 3;
    double acc = 0.0;
    size_t b;
    for (b = 0; b < dim; ++b) {
        const double sg = (popc64(z & (uint64_t)b) & 1) ? -1.0 : 1.0;
        const cpx_t u = psi[b ^ (size_t)x];
        const cpx_t v = psi[b];
        const double re = u.re * v.re + u.im * v.im;
        const double im = u.re * v.im - u.im * v.re;
        if (ny == 0) {
            acc += sg * re;
        } else if (ny == 1) {
            acc -= sg * im;
        } else if (ny == 2) {
            acc -= sg * re;
        } else {
            acc += sg * im;
        }
    }
    return acc;
}

/* Feature maps exercising all 18 gates including 3-param U3, 2-param PRX, SX, ECR, RZZ, 3Q PAULI_ROT */
static hyq_op g_ops_all3[24];
static hyq_op g_ops_sw2[16];
static hyq_op g_ops_sw1[8];
static hyq_op g_ops_11[16];
static hyq_circuit g_fm_all3;
static hyq_circuit g_fm_sw2;
static hyq_circuit g_fm_sw1;
static hyq_circuit g_fm_11;

static void init_feature_maps(void) {
    size_t w = 0;
    int q;
    /* 3Q, 3 features: every gate kind + 3-param U3 + 2-param PRX + X0 Y1 Z2 PAULI_ROT */
    g_ops_all3[w++] = op_mk(HYQ_H, 0, -1, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_H, 1, -1, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_SX, 2, -1, 0.0);
    g_ops_all3[w++] = op_par(op_mk(HYQ_RX, 0, -1, 0.0), 0, 0, 0.9, 0.15);
    g_ops_all3[w++] = op_par(op_mk(HYQ_RY, 1, -1, 0.0), 0, 1, -1.1, 0.2);
    g_ops_all3[w++] = op_par(op_mk(HYQ_RZ, 2, -1, 0.0), 0, 2, 0.75, -0.1);
    g_ops_all3[w++] = op_mk(HYQ_CX, 0, 1, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_CZ, 1, 2, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_ECR, 0, 2, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_SWAP, 1, 2, 0.0);
    g_ops_all3[w++] = op_par(op_mk(HYQ_RZZ, 0, 1, 0.0), 0, 1, 0.65, -0.3);
    {
        hyq_op o = op_par(op_mk(HYQ_PAULI_ROT, 0, -1, 0.0), 0, 2, 0.85, 0.12);
        o.x = 3ULL; /* X on q0, Y on q1, Z on q2 */
        o.z = 6ULL;
        g_ops_all3[w++] = o;
    }
    {
        hyq_op o = op_mk(HYQ_PRX, 0, -1, 0.0);
        o = op_par(o, 0, 1, 1.25, -0.2);
        o = op_par(o, 1, 2, -0.6, 0.35);
        g_ops_all3[w++] = o;
    }
    {
        hyq_op o = op_mk(HYQ_U3, 1, -1, 0.0);
        o = op_par(o, 0, 0, 1.1, 0.05);
        o = op_par(o, 1, 1, -0.8, 0.25);
        o = op_par(o, 2, 2, 0.95, -0.4); /* parametric lambda too! */
        g_ops_all3[w++] = o;
    }
    g_ops_all3[w++] = op_mk(HYQ_S, 0, -1, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_SDG, 1, -1, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_X, 2, -1, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_Y, 0, -1, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_Z, 1, -1, 0.0);
    g_ops_all3[w++] = op_mk(HYQ_SX, 0, -1, 0.0);
    g_fm_all3.id = 8101;
    g_fm_all3.nqubits = 3;
    g_fm_all3.nparams = 3;
    g_fm_all3.nops = w;
    g_fm_all3.ops = g_ops_all3;

    /* 2Q, 3 features for SWAP_CLASSIFIER: H, SX, 3-param U3, 2-param PRX, ECR, RZZ, PAULI_ROT (X-pivot & Y-pivot), S, SDG */
    w = 0;
    g_ops_sw2[w++] = op_mk(HYQ_H, 0, -1, 0.0);
    g_ops_sw2[w++] = op_mk(HYQ_SX, 1, -1, 0.0);
    {
        hyq_op o = op_mk(HYQ_U3, 0, -1, 0.0);
        o = op_par(o, 0, 0, 1.1, 0.1);
        o = op_par(o, 1, 1, -0.7, 0.2);
        o = op_par(o, 2, 2, 0.9, -0.3);
        g_ops_sw2[w++] = o;
    }
    {
        hyq_op o = op_mk(HYQ_PRX, 1, -1, 0.0);
        o = op_par(o, 0, 2, 1.2, -0.15);
        o = op_par(o, 1, 0, 0.6, 0.25);
        g_ops_sw2[w++] = o;
    }
    g_ops_sw2[w++] = op_mk(HYQ_ECR, 0, 1, 0.0);
    g_ops_sw2[w++] = op_par(op_mk(HYQ_RZZ, 0, 1, 0.0), 0, 1, 0.8, 0.1);
    {
        hyq_op o = op_par(op_mk(HYQ_PAULI_ROT, 0, -1, 0.0), 0, 0, 0.5, -0.2);
        o.x = 1ULL; /* X0 Z1 -> lowest bit has X -> CZ flip */
        o.z = 2ULL;
        g_ops_sw2[w++] = o;
    }
    {
        hyq_op o = op_par(op_mk(HYQ_PAULI_ROT, 0, -1, 0.0), 0, 2, -0.6, 0.1);
        o.x = 3ULL; /* Y0 X1 -> lowest bit has Y -> CX flip */
        o.z = 1ULL;
        g_ops_sw2[w++] = o;
    }
    g_ops_sw2[w++] = op_mk(HYQ_S, 0, -1, 0.0);
    g_ops_sw2[w++] = op_mk(HYQ_SDG, 1, -1, 0.0);
    g_fm_sw2.id = 8102;
    g_fm_sw2.nqubits = 2;
    g_fm_sw2.nparams = 3;
    g_fm_sw2.nops = w;
    g_fm_sw2.ops = g_ops_sw2;

    /* 1Q, 2 features: H, 2-param PRX, U3, SX, RZ */
    w = 0;
    g_ops_sw1[w++] = op_mk(HYQ_H, 0, -1, 0.0);
    {
        hyq_op o = op_mk(HYQ_PRX, 0, -1, 0.0);
        o = op_par(o, 0, 0, 1.3, 0.1);
        o = op_par(o, 1, 1, -0.8, 0.2);
        g_ops_sw1[w++] = o;
    }
    {
        hyq_op o = op_mk(HYQ_U3, 0, -1, 0.0);
        o = op_par(o, 0, 1, 0.9, -0.1);
        o = op_par(o, 1, 0, 1.1, 0.3);
        o.a[2].shift = -0.25;
        g_ops_sw1[w++] = o;
    }
    g_ops_sw1[w++] = op_mk(HYQ_SX, 0, -1, 0.0);
    g_ops_sw1[w++] = op_par(op_mk(HYQ_RZ, 0, -1, 0.0), 0, 1, 0.7, 0.0);
    g_fm_sw1.id = 8103;
    g_fm_sw1.nqubits = 1;
    g_fm_sw1.nparams = 2;
    g_fm_sw1.nops = w;
    g_fm_sw1.ops = g_ops_sw1;

    /* 11Q, 2 features for COUNTS fallback */
    w = 0;
    for (q = 0; q < 11; ++q) {
        g_ops_11[w++] = op_par(op_mk(HYQ_RY, q, -1, 0.0), 0, q & 1, 0.2, 0.0);
    }
    g_ops_11[w++] = op_mk(HYQ_CX, 0, 1, 0.0);
    g_fm_11.id = 8104;
    g_fm_11.nqubits = 11;
    g_fm_11.nparams = 2;
    g_fm_11.nops = w;
    g_fm_11.ops = g_ops_11;
}

/* =========================================================================
   1. HYQ_KERNEL_FIDELITY probes (including BLOCKER-1 N=1 & BLOCKER-2 UB)
   ========================================================================= */
static void probe_fidelity(hyq_backend *be) {
    double X[7 * 3];
    cpx_t psi[5][8];
    hyq_qkernel_options o;
    hyq_alg *a;
    const hyq_request *rq = NULL;
    hyq_report rep;
    size_t i, j;
    int copies;

    for (i = 0; i < 21; ++i) {
        X[i] = next_u();
    }
    for (i = 0; i < 5; ++i) {
        exact_psi(be, &g_fm_all3, X + 3 * i, psi[i]);
    }

    for (copies = 1; copies <= 3; copies += 2) {
        double max_err = 0.0;
        double diag_err = 0.0;
        int rc;
        hyq_qkernel_options_init(&o);
        o.kernel_kind = HYQ_KERNEL_FIDELITY;
        o.task_kind = HYQ_KERNEL_TASK_GRAM_ONLY;
        o.fidelity_copies = copies;
        o.clip_psd = 0;
        a = hyq_qkernel_new(&g_fm_all3, X, 5, 3, NULL, &o);
        rc = a ? hyq_run(a, be, NULL, NULL) : -99;
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && rep.nvalues == 25) {
            for (i = 0; i < 5; ++i) {
                diag_err = fmax(diag_err, fabs(rep.values[i * 5 + i] - 1.0));
                for (j = 0; j < 5; ++j) {
                    const double ex = pow(overlap_sq(psi[i], psi[j], 8), (double)copies);
                    max_err = fmax(max_err, fabs(rep.values[i * 5 + j] - ex));
                }
            }
            probe(max_err <= 1e-12 && diag_err == 0.0 && (rep.flags & HYQ_FLAG_EXACT) != 0,
                  "fidelity.adjoints_3q_all18", "3Q all-18-gate + 3-param U3 fidelity Gram exact");
        } else {
            probe(0, "fidelity.adjoints_3q_all18", "hyq_run failed on 3Q all-18-gate map");
        }
        if (a) {
            a->destroy(a->self);
        }
    }

    /* Skip test-vs-test pairs in KRR & SVM + exact n_train heap allocation for ASan */
    {
        const double y_src[3] = {1.0, -1.0, 1.0};
        double *y_heap = alloc_y_exact(y_src, 3);
        hyq_qkernel_options_init(&o);
        o.kernel_kind = HYQ_KERNEL_FIDELITY;
        o.task_kind = HYQ_KERNEL_TASK_SVM;
        o.n_train = 3;
        a = hyq_qkernel_new(&g_fm_all3, X, 7, 3, y_heap, &o);
        probe(a != NULL && a->next(a->self, &rq) == HYQ_NEED_DATA && rq->nitems == 3 + 12,
              "fidelity.skip_test_test_pairs", "expected M(M-1)/2 + (N-M)M = 15 items for N=7, M=3");
        if (a) {
            probe(hyq_run(a, be, NULL, NULL) == HYQ_OK, "fidelity.asan_exact_y_svm", "SVM run with exact M-double heap y");
            a->destroy(a->self);
        }
        free(y_heap);
    }

    /* clamp(p_0, 0, 1)^copies */
    {
        hyq_reply rp;
        hyq_result res[3];
        double m0 = 1.4, m1 = -0.3, m2 = 0.5;
        memset(&rp, 0, sizeof(rp));
        memset(res, 0, sizeof(res));
        hyq_qkernel_options_init(&o);
        o.fidelity_copies = 2;
        o.clip_psd = 0;
        a = hyq_qkernel_new(&g_fm_all3, X, 3, 3, NULL, &o);
        if (a && a->next(a->self, &rq) == HYQ_NEED_DATA && rq->nitems == 3) {
            res[0].mean = &m0;
            res[1].mean = &m1;
            res[2].mean = &m2;
            rp.request_id = rq->id;
            rp.nitems = 3;
            rp.results = res;
            probe(a->feed(a->self, &rp) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK &&
                      fabs(rep.values[1] - 1.0) <= 1e-15 && fabs(rep.values[2] - 0.0) <= 1e-15 &&
                      fabs(rep.values[5] - 0.25) <= 1e-15,
                  "fidelity.clamp_power", "clamp(p0, 0, 1)^2 must map {1.4, -0.3, 0.5} -> {1.0, 0.0, 0.25}");
        } else {
            probe(0, "fidelity.clamp_power", "failed to build 3-sample FIDELITY request");
        }
        if (a) {
            a->destroy(a->self);
        }
    }

    /* n_q = 11 HYQ_COUNTS fallback & Trap #31 malformed reply rejections */
    {
        double X11[6] = {0.1, -0.2, 0.3, 0.4, -0.5, 0.2};
        int mode;
        hyq_qkernel_options_init(&o);
        o.shots_per_entry = 0;
        probe(hyq_qkernel_new(&g_fm_11, X11, 3, 2, NULL, &o) == NULL,
              "fidelity.nq11_shots0_rejected", "n_q > 10 with shots == 0 must return NULL");

        for (mode = 0; mode < 7; ++mode) {
            hyq_reply rp;
            hyq_result res[3];
            uint64_t keys[3][2];
            uint64_t cnts[3][2];
            int k, rc;
            int expect = (mode < 6) ? HYQ_E_BACKEND : HYQ_DONE;
            memset(&rp, 0, sizeof(rp));
            memset(res, 0, sizeof(res));
            for (k = 0; k < 3; ++k) {
                keys[k][0] = 0ULL;
                keys[k][1] = 7ULL;
                cnts[k][0] = 45ULL;
                cnts[k][1] = 55ULL;
                res[k].nkeys = 2;
                res[k].keys = keys[k];
                res[k].counts = cnts[k];
            }
            if (mode == 0) {
                res[1].nkeys = 0;
            } else if (mode == 1) {
                res[1].keys = NULL;
            } else if (mode == 2) {
                res[1].counts = NULL;
            } else if (mode == 3) {
                keys[1][1] = 1ULL << 11;
            } else if (mode == 4) {
                cnts[1][0] = UINT64_MAX;
                cnts[1][1] = 101ULL;
            } else if (mode == 5) {
                cnts[1][0] = 44ULL;
            }
            o.shots_per_entry = 100;
            o.clip_psd = 0;
            a = hyq_qkernel_new(&g_fm_11, X11, 3, 2, NULL, &o);
            if (!a || a->next(a->self, &rq) != HYQ_NEED_DATA) {
                probe(0, "fidelity.trap31_counts", "failed to construct 11Q COUNTS request");
                if (a) {
                    a->destroy(a->self);
                }
                continue;
            }
            rp.request_id = rq->id;
            rp.nitems = 3;
            rp.results = res;
            rc = a->feed(a->self, &rp);
            if (mode < 6) {
                probe(rc == expect, "fidelity.trap31_counts", "Trap #31 invalid COUNTS payload must return HYQ_E_BACKEND");
            } else {
                probe(rc == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK && fabs(rep.values[1] - 0.45) <= 1e-15,
                      "fidelity.trap31_counts_valid", "COUNTS key==0 frequency reconstruction");
            }
            a->destroy(a->self);
        }
    }

    /* [BLOCKER-1] nsamples == 1 in HYQ_KERNEL_FIDELITY (GRAM_ONLY and KRR) reads uninitialized s->K[0] */
    {
        double *dirty[16];
        double X1[2] = {0.25, -0.35};
        const double y1_src[1] = {2.0};
        double *y1_heap;
        int d, rc;
        char msg[128];

        for (d = 0; d < 16; ++d) {
            dirty[d] = (double *)malloc(sizeof(double));
            if (dirty[d]) {
                *dirty[d] = 777.0;
            }
        }
        for (d = 0; d < 16; ++d) {
            free(dirty[d]);
        }
        hyq_qkernel_options_init(&o);
        o.kernel_kind = HYQ_KERNEL_FIDELITY;
        o.task_kind = HYQ_KERNEL_TASK_GRAM_ONLY;
        o.clip_psd = 0;
        a = hyq_qkernel_new(&g_fm_sw1, X1, 1, 2, NULL, &o);
        rc = a ? hyq_run(a, be, NULL, NULL) : -99;
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && rep.nvalues == 1) {
            snprintf(msg, sizeof(msg), "N=1 FIDELITY GRAM expected K[0]=1.0, got %.6g (err=%.6g)", rep.values[0], rep.error);
            probe(fabs(rep.values[0] - 1.0) <= 1e-12 && fabs(rep.error) <= 1e-12, "fidelity.blocker1_n1_gram", msg);
        } else {
            probe(0, "fidelity.blocker1_n1_gram", "N=1 FIDELITY GRAM failed");
        }
        if (a) {
            a->destroy(a->self);
        }

        for (d = 0; d < 16; ++d) {
            dirty[d] = (double *)malloc(sizeof(double));
            if (dirty[d]) {
                *dirty[d] = 777.0;
            }
        }
        for (d = 0; d < 16; ++d) {
            free(dirty[d]);
        }
        y1_heap = alloc_y_exact(y1_src, 1);
        hyq_qkernel_options_init(&o);
        o.kernel_kind = HYQ_KERNEL_FIDELITY;
        o.task_kind = HYQ_KERNEL_TASK_KRR;
        o.n_train = 1;
        o.reg_lambda = 1.0;
        o.clip_psd = 0;
        a = hyq_qkernel_new(&g_fm_sw1, X1, 1, 2, y1_heap, &o);
        rc = a ? hyq_run(a, be, NULL, NULL) : -99;
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && rep.nvalues == 1) {
            snprintf(msg, sizeof(msg), "N=1 FIDELITY KRR expected pred=1.0 err=1.0, got pred=%.6g err=%.6g", rep.values[0], rep.error);
            probe(fabs(rep.values[0] - 1.0) <= 1e-12 && fabs(rep.error - 1.0) <= 1e-12, "fidelity.blocker1_n1_krr", msg);
        } else {
            probe(0, "fidelity.blocker1_n1_krr", "N=1 FIDELITY KRR failed");
        }
        if (a) {
            a->destroy(a->self);
        }
        free(y1_heap);
    }

    /* [BLOCKER-2] Unused hyq_op.a[1].param = INT32_MAX on 0-angle HYQ_H triggers signed int32_t overflow UB in qk_adjoint */
    {
        hyq_op hop = op_mk(HYQ_H, 0, -1, 0.0);
        hyq_circuit hcirc;
        double X2[4] = {0.1, 0.2, 0.3, 0.4};
        hop.a[1].param = INT32_MAX;
        hcirc.id = 8199;
        hcirc.nqubits = 1;
        hcirc.nparams = 2;
        hcirc.nops = 1;
        hcirc.ops = &hop;
        hyq_qkernel_options_init(&o);
        o.kernel_kind = HYQ_KERNEL_FIDELITY;
        a = hyq_qkernel_new(&hcirc, X2, 2, 2, NULL, &o);
        if (a && a->next(a->self, &rq) == HYQ_NEED_DATA && rq->items[0].circuit->nops == 2) {
            const int32_t adj_p1 = rq->items[0].circuit->ops[1].a[1].param;
            char msg[128];
            snprintf(msg, sizeof(msg), "unused HYQ_H a[1].param=INT32_MAX overflowed to %ld in qk_adjoint", (long)adj_p1);
            probe(adj_p1 == INT32_MAX || adj_p1 == -1, "fidelity.blocker2_unused_angle_ub", msg);
        } else {
            probe(0, "fidelity.blocker2_unused_angle_ub", "failed to build 1-op HYQ_H FIDELITY request");
        }
        if (a) {
            a->destroy(a->self);
        }
    }
}

/* =========================================================================
   2. HYQ_KERNEL_PROJECTED probes (layout, exactness, overflow/NaN resilience)
   ========================================================================= */
static void probe_projected(hyq_backend *be) {
    double X[5 * 3];
    double v[5][9];
    cpx_t psi[8];
    hyq_qkernel_options o;
    hyq_alg *a;
    const hyq_request *rq = NULL;
    hyq_report rep;
    size_t i, j, q;

    for (i = 0; i < 15; ++i) {
        X[i] = next_u();
    }
    for (i = 0; i < 5; ++i) {
        exact_psi(be, &g_fm_all3, X + 3 * i, psi);
        for (q = 0; q < 3; ++q) {
            v[i][q] = pauli_ev(psi, 8, 1ULL << q, 0ULL);
            v[i][3 + q] = pauli_ev(psi, 8, 1ULL << q, 1ULL << q);
            v[i][6 + q] = pauli_ev(psi, 8, 0ULL, 1ULL << q);
        }
    }

    hyq_qkernel_options_init(&o);
    o.kernel_kind = HYQ_KERNEL_PROJECTED;
    o.task_kind = HYQ_KERNEL_TASK_GRAM_ONLY;
    o.rbf_gamma = 0.85;
    o.clip_psd = 0;
    a = hyq_qkernel_new(&g_fm_all3, X, 5, 3, NULL, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
        int layout_ok = (rq->nitems == 15);
        for (i = 0; i < 5 && layout_ok; ++i) {
            const hyq_item *it = &rq->items[3 * i];
            layout_ok = (it[0].circuit == it[1].circuit && it[1].circuit == it[2].circuit &&
                         it[0].theta == it[1].theta && it[1].theta == it[2].theta &&
                         it[0].kind == HYQ_AVERAGES && it[1].kind == HYQ_AVERAGES && it[2].kind == HYQ_AVERAGES &&
                         it[0].tail != NULL && it[0].tail->nops == 3 && it[0].tail->ops[0].gate == HYQ_H &&
                         it[1].tail != NULL && it[1].tail->nops == 6 && it[1].tail->ops[0].gate == HYQ_SDG &&
                         it[1].tail->ops[1].gate == HYQ_H && it[2].tail == NULL && it[0].nobs == 3);
        }
        probe(layout_ok, "projected.adjacent_3tails", "3 adjacent AVERAGES items sharing (circuit, theta) with H / SDG;H / NULL tails");
    } else {
        probe(0, "projected.adjacent_3tails", "failed to emit PROJECTED request");
    }
    if (a) {
        double max_err = 0.0;
        if (hyq_run(a, be, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && rep.nvalues == 25) {
            for (i = 0; i < 5; ++i) {
                for (j = 0; j < 5; ++j) {
                    double d2 = 0.0;
                    for (q = 0; q < 9; ++q) {
                        const double dv = v[i][q] - v[j][q];
                        d2 += dv * dv;
                    }
                    max_err = fmax(max_err, fabs(rep.values[i * 5 + j] - exp(-0.85 * d2)));
                }
            }
            probe(max_err <= 1e-12, "projected.gram_exact", "PROJECTED Gram matches exact statevector <X,Y,Z> RBF");
        } else {
            probe(0, "projected.gram_exact", "hyq_run failed on PROJECTED Gram");
        }
        a->destroy(a->self);
    }

    /* Extreme rbf_gamma = 1e300 on duplicate + distinct points, and dv^2 -> +Inf mock means */
    {
        double Xd[6] = {0.3, -0.4, 0.3, -0.4, -0.9, 0.8};
        hyq_qkernel_options_init(&o);
        o.kernel_kind = HYQ_KERNEL_PROJECTED;
        o.rbf_gamma = 1e300;
        o.clip_psd = 0;
        a = hyq_qkernel_new(&g_fm_sw1, Xd, 3, 2, NULL, &o);
        if (a && hyq_run(a, be, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            probe(fabs(rep.values[1] - 1.0) <= 1e-15 && fabs(rep.values[2] - 0.0) <= 1e-15 && isfinite(rep.error),
                  "projected.extreme_gamma_no_nan", "gamma=1e300 gives K=1 on identical rows and K=0 on distinct rows");
        } else {
            probe(0, "projected.extreme_gamma_no_nan", "gamma=1e300 failed");
        }
        if (a) {
            a->destroy(a->self);
        }
    }
    {
        double X2[4] = {0.1, 0.2, -0.3, 0.4};
        double pos_big = 1e200, neg_big = -1e200;
        hyq_reply rp;
        hyq_result res[6];
        int t;
        memset(&rp, 0, sizeof(rp));
        memset(res, 0, sizeof(res));
        hyq_qkernel_options_init(&o);
        o.kernel_kind = HYQ_KERNEL_PROJECTED;
        o.rbf_gamma = 2.0;
        o.clip_psd = 0;
        a = hyq_qkernel_new(&g_fm_sw1, X2, 2, 2, NULL, &o);
        if (a && a->next(a->self, &rq) == HYQ_NEED_DATA && rq->nitems == 6) {
            for (t = 0; t < 3; ++t) {
                res[t].mean = &pos_big;
                res[3 + t].mean = &neg_big;
            }
            rp.request_id = rq->id;
            rp.nitems = 6;
            rp.results = res;
            probe(a->feed(a->self, &rp) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK &&
                      rep.values[0] == 1.0 && rep.values[1] == 0.0,
                  "projected.dv2_overflow_clean", "dv^2 = +Inf maps cleanly via exp(-Inf) = 0.0 without NaN");
        } else {
            probe(0, "projected.dv2_overflow_clean", "failed to emit 2-sample PROJECTED request");
        }
        if (a) {
            a->destroy(a->self);
        }
    }
}

/* =========================================================================
   3. HYQ_KERNEL_SWAP_CLASSIFIER + HELSTROM (Blank et al.) & MEDIUM-2 var NaN
   ========================================================================= */
static void run_helstrom_check(hyq_backend *be, const char *tag, const hyq_circuit *fm, size_t M, size_t N,
                               int nc, const double *ysrc, const double *w, size_t expect_nq) {
    double X[16 * 3];
    cpx_t psi[16][8];
    double *y_heap = alloc_y_exact(ysrc, M);
    hyq_qkernel_options o;
    hyq_alg *a;
    const hyq_request *rq = NULL;
    hyq_report rep;
    const size_t nf = (size_t)fm->nparams;
    const size_t dim = (size_t)1 << fm->nqubits;
    const size_t off = (M < N) ? M : 0;
    const size_t nout = (M < N) ? (N - M) : M;
    size_t i, m, t;
    int layout_ok = 0;

    for (i = 0; i < N * nf; ++i) {
        X[i] = next_u();
    }
    for (i = 0; i < N; ++i) {
        exact_psi(be, fm, X + i * nf, psi[i]);
    }
    hyq_qkernel_options_init(&o);
    o.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER;
    o.task_kind = HYQ_KERNEL_TASK_HELSTROM;
    o.fidelity_copies = nc;
    o.n_train = M;
    o.sample_weights = w;
    a = hyq_qkernel_new(fm, X, N, nf, y_heap, &o);
    if (a && a->next(a->self, &rq) == HYQ_NEED_DATA && rq->nitems == nout) {
        const hyq_circuit *c = rq->items[0].circuit;
        const hyq_observable *ob = rq->items[0].obs;
        const uint64_t want_z = 1ULL | (1ULL << (expect_nq - 1));
        size_t n_pi4 = 0;
        for (i = 0; i < c->nops; ++i) {
            if (c->ops[i].gate == HYQ_RZ && c->ops[i].a[0].param < 0 &&
                fabs(fabs(c->ops[i].a[0].shift) - (P_PI / 4.0)) <= 1e-15) {
                ++n_pi4;
            }
        }
        layout_ok = ((size_t)c->nqubits == expect_nq && rq->items[0].nobs == 1 && ob->nterms == 1 &&
                     ob->terms[0].x == 0ULL && ob->terms[0].z == want_z && ob->terms[0].coeff == 1.0 &&
                     n_pi4 >= (size_t)(7 * nc * fm->nqubits));
    }
    if (a && layout_ok && hyq_run(a, be, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && rep.nvalues == nout) {
        double max_diff = 0.0;
        for (t = 0; t < nout; ++t) {
            double ex = 0.0;
            for (m = 0; m < M; ++m) {
                const double wm = w ? w[m] : (1.0 / (double)M);
                ex += wm * ysrc[m] * pow(overlap_sq(psi[m], psi[off + t], dim), (double)nc);
            }
            max_diff = fmax(max_diff, fabs(rep.values[t] - ex));
        }
        probe(max_diff <= 1e-12 && rep.error == 0.0, tag, "Blank et al. Helstrom <Z_anc Z_label> exact contrast a=1.0");
    } else {
        probe(0, tag, "Helstrom run or circuit/observable layout failed");
    }
    if (a) {
        a->destroy(a->self);
    }
    free(y_heap);
}

static void probe_helstrom(hyq_backend *be) {
    static const double y1_pos[1] = {1.0};
    static const double y1_neg[1] = {-1.0};
    static const double y2_allp[2] = {1.0, 1.0};
    static const double y2_alln[2] = {-1.0, -1.0};
    static const double y3_allp[3] = {1.0, 1.0, 1.0};
    static const double y3_alln[3] = {-1.0, -1.0, -1.0};
    static const double y5_mix[5] = {-1.0, 1.0, 1.0, -1.0, -1.0};
    static const double w5_zeros[5] = {0.0, 0.35, 0.0, 0.0, 0.65};

    /* M = 1 (k_idx = 1, padded slot w_1 = 0), both +1 and -1 */
    run_helstrom_check(be, "helstrom.M1_pos", &g_fm_sw1, 1, 4, 1, y1_pos, NULL, 5);
    run_helstrom_check(be, "helstrom.M1_neg", &g_fm_sw1, 1, 4, 1, y1_neg, NULL, 5);
    /* M = 2 all +1 and all -1 (5Q) */
    run_helstrom_check(be, "helstrom.M2_all_pos", &g_fm_sw1, 2, 5, 1, y2_allp, NULL, 5);
    run_helstrom_check(be, "helstrom.M2_all_neg", &g_fm_sw1, 2, 5, 1, y2_alln, NULL, 5);
    /* M = 3 (k_idx = 2, H -> UCR_Z -> H path) all +1 and all -1 (8Q) */
    run_helstrom_check(be, "helstrom.M3_all_pos", &g_fm_sw2, 3, 6, 1, y3_allp, NULL, 8);
    run_helstrom_check(be, "helstrom.M3_all_neg", &g_fm_sw2, 3, 6, 1, y3_alln, NULL, 8);
    /* M = 5 (k_idx = 3), n_q = 2, n_c = 2 (13Q), interior zero weights w_m = 0, 3-param U3 / PRX / RZZ / PAULI_ROT / SX / ECR */
    run_helstrom_check(be, "helstrom.M5_nc2_zero_weights_13Q", &g_fm_sw2, 5, 8, 2, y5_mix, w5_zeros, 13);

    /* Qubit cap: 16Q accepted, 17Q rejected */
    {
        double X[6 * 3];
        hyq_qkernel_options o;
        hyq_alg *a16, *a17;
        size_t i;
        for (i = 0; i < 18; ++i) {
            X[i] = 0.1 * (double)i;
        }
        hyq_qkernel_options_init(&o);
        o.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER;
        o.task_kind = HYQ_KERNEL_TASK_HELSTROM;
        o.fidelity_copies = 3;
        o.n_train = 3; /* 1 + 2 + 6 + 6 + 1 = 16 qubits */
        a16 = hyq_qkernel_new(&g_fm_sw2, X, 4, 3, y3_allp, &o);
        o.n_train = 5; /* 1 + 3 + 6 + 6 + 1 = 17 qubits */
        a17 = hyq_qkernel_new(&g_fm_sw2, X, 6, 3, y5_mix, &o);
        probe(a16 != NULL && a17 == NULL, "helstrom.qubit_cap_16", "16Q accepted, 17Q rejected");
        if (a16) {
            a16->destroy(a16->self);
        }
        if (a17) {
            a17->destroy(a17->self);
        }
    }

    /* [MEDIUM-2] Corrupt backend variance (NaN, negative, +Inf) in HELSTROM must NOT return HYQ_DONE */
    {
        double X[3 * 2] = {0.1, 0.2, -0.3, 0.4, 0.5, -0.1};
        const double y2[2] = {1.0, -1.0};
        const double bad_vars[3] = {NAN, -0.25, HUGE_VAL};
        int vcase;
        for (vcase = 0; vcase < 3; ++vcase) {
            hyq_qkernel_options o;
            hyq_alg *a;
            const hyq_request *rq = NULL;
            hyq_reply rp;
            hyq_result res;
            double mu = 0.25;
            double vr = bad_vars[vcase];
            memset(&rp, 0, sizeof(rp));
            memset(&res, 0, sizeof(res));
            hyq_qkernel_options_init(&o);
            o.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER;
            o.task_kind = HYQ_KERNEL_TASK_HELSTROM;
            o.n_train = 2;
            o.shots_per_entry = 100;
            a = hyq_qkernel_new(&g_fm_sw1, X, 3, 2, y2, &o);
            if (a && a->next(a->self, &rq) == HYQ_NEED_DATA && rq->nitems == 1) {
                int rc;
                char msg[96];
                res.mean = &mu;
                res.var = &vr;
                rp.request_id = rq->id;
                rp.nitems = 1;
                rp.results = &res;
                rc = a->feed(a->self, &rp);
                snprintf(msg, sizeof(msg), "corrupt r->var[0]=%.4g returned rc=%d instead of < 0", vr, rc);
                probe(rc < 0, "helstrom.medium2_bad_variance", msg);
            } else {
                probe(0, "helstrom.medium2_bad_variance", "failed to emit HELSTROM shot request");
            }
            if (a) {
                a->destroy(a->self);
            }
        }
    }
}

/* =========================================================================
   4. Validation, Deep-Copy Poison/Free, Trap #20, Flags & MEDIUM-3 Circuit ID
   ========================================================================= */
static void probe_validation_and_lifecycle(hyq_backend *be) {
    double X[8] = {0.1, 0.2, -0.3, 0.4, 0.5, -0.6, 0.7, 0.8};
    const double yv[2] = {1.0, -1.0};
    hyq_qkernel_options o, b;
    hyq_circuit fc;
    int ok = 1;

    hyq_qkernel_options_init(NULL);
    hyq_qkernel_options_init(&o);

    /* Full (kernel_kind, task_kind) matrix & parameter guards */
    ok = ok && (hyq_qkernel_new(NULL, X, 4, 2, NULL, &o) == NULL);
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, NULL, 4, 2, NULL, &o) == NULL);
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, NULL, NULL) == NULL);
    b = o; b.struct_size = sizeof(o) - 1;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, NULL, &b) == NULL);
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 0, 2, NULL, &o) == NULL);
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 0, NULL, &o) == NULL);
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 1, NULL, &o) == NULL);
    fc = g_fm_sw1; fc.nqubits = 0;
    ok = ok && (hyq_qkernel_new(&fc, X, 4, 2, NULL, &o) == NULL);
    fc = g_fm_sw1; fc.nqubits = 63;
    ok = ok && (hyq_qkernel_new(&fc, X, 4, 2, NULL, &o) == NULL);
    b = o; b.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER; b.task_kind = HYQ_KERNEL_TASK_GRAM_ONLY;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, NULL, &b) == NULL);
    b = o; b.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER; b.task_kind = HYQ_KERNEL_TASK_KRR; b.n_train = 2;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, yv, &b) == NULL);
    b = o; b.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER; b.task_kind = HYQ_KERNEL_TASK_SVM; b.n_train = 2;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, yv, &b) == NULL);
    b = o; b.kernel_kind = HYQ_KERNEL_FIDELITY; b.task_kind = HYQ_KERNEL_TASK_HELSTROM; b.n_train = 2;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, yv, &b) == NULL);
    b = o; b.kernel_kind = HYQ_KERNEL_PROJECTED; b.task_kind = HYQ_KERNEL_TASK_HELSTROM; b.n_train = 2;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, yv, &b) == NULL);
    b = o; b.fidelity_copies = 0;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, NULL, &b) == NULL);
    b = o; b.clip_psd = -1;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, NULL, &b) == NULL);
    b = o; b.kernel_kind = HYQ_KERNEL_PROJECTED; b.rbf_gamma = -0.5;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, NULL, &b) == NULL);
    b = o; b.kernel_kind = HYQ_KERNEL_PROJECTED; b.rbf_gamma = HUGE_VAL;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, NULL, &b) == NULL);
    b = o; b.task_kind = HYQ_KERNEL_TASK_KRR; b.n_train = 2; b.reg_lambda = 0.0;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, yv, &b) == NULL);
    b = o; b.task_kind = HYQ_KERNEL_TASK_SVM; b.n_train = 2; b.reg_lambda = HUGE_VAL;
    ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, yv, &b) == NULL);
    {
        const double w_neg[2] = {-1e-9, 1.0 + 1e-9};
        const double w_sum[2] = {0.5, 0.5 + 2e-6};
        const double w_nan[2] = {0.5, NAN};
        const double y_bad[2] = {1.0, 1.0 + 1e-7};
        b = o; b.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER; b.task_kind = HYQ_KERNEL_TASK_HELSTROM; b.n_train = 2;
        b.sample_weights = w_neg;
        ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, yv, &b) == NULL);
        b.sample_weights = w_sum;
        ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, yv, &b) == NULL);
        b.sample_weights = w_nan;
        ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, yv, &b) == NULL);
        b.sample_weights = NULL;
        ok = ok && (hyq_qkernel_new(&g_fm_sw1, X, 4, 2, y_bad, &b) == NULL);
    }
    probe(ok, "validation.matrix_and_bounds", "exhaustive validation rules");

    /* Deep-copy poison + free before hyq_run */
    {
        double *Xh = (double *)malloc(6 * sizeof(double));
        double *yh = (double *)malloc(2 * sizeof(double));
        double *wh = (double *)malloc(2 * sizeof(double));
        hyq_op *oh = (hyq_op *)malloc(g_fm_sw1.nops * sizeof(hyq_op));
        hyq_circuit *ch = (hyq_circuit *)malloc(sizeof(hyq_circuit));
        double X_ref[6] = {0.2, -0.4, -0.7, 0.3, 0.5, 0.1};
        cpx_t p0[2], p1[2], p2[2];
        hyq_alg *a;
        hyq_report rep;
        size_t i;

        memcpy(Xh, X_ref, sizeof(X_ref));
        yh[0] = 1.0; yh[1] = -1.0;
        wh[0] = 0.25; wh[1] = 0.75;
        memcpy(oh, g_fm_sw1.ops, g_fm_sw1.nops * sizeof(hyq_op));
        *ch = g_fm_sw1;
        ch->ops = oh;

        hyq_qkernel_options_init(&b);
        b.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER;
        b.task_kind = HYQ_KERNEL_TASK_HELSTROM;
        b.n_train = 2;
        b.sample_weights = wh;
        a = hyq_qkernel_new(ch, Xh, 3, 2, yh, &b);

        for (i = 0; i < 6; ++i) {
            Xh[i] = NAN;
        }
        yh[0] = NAN; yh[1] = NAN;
        wh[0] = NAN; wh[1] = NAN;
        memset(oh, 0x7f, g_fm_sw1.nops * sizeof(hyq_op));
        memset(ch, 0x7f, sizeof(hyq_circuit));
        free(Xh); free(yh); free(wh); free(oh); free(ch);

        exact_psi(be, &g_fm_sw1, X_ref, p0);
        exact_psi(be, &g_fm_sw1, X_ref + 2, p1);
        exact_psi(be, &g_fm_sw1, X_ref + 4, p2);
        if (a && hyq_run(a, be, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            const double ex = 0.25 * overlap_sq(p0, p2, 2) - 0.75 * overlap_sq(p1, p2, 2);
            probe(fabs(rep.values[0] - ex) <= 1e-12, "lifecycle.deep_copy_poison_free", "deep copy survives poisoning and freeing caller buffers");
        } else {
            probe(0, "lifecycle.deep_copy_poison_free", "run failed after freeing caller buffers");
        }
        if (a) {
            a->destroy(a->self);
        }
    }

    /* Trap #20 status < 0 with NULL payloads, error(NULL), destroy(NULL), flags OR-ing */
    {
        hyq_alg *a = hyq_qkernel_new(&g_fm_sw1, X, 3, 2, NULL, &o);
        const hyq_request *rq = NULL;
        hyq_reply rp;
        hyq_result res[3];
        hyq_report rep;
        double m = 0.5;
        int null_ok = 0;
        if (a) {
            null_ok = (a->error(NULL) != NULL && a->next(NULL, &rq) == HYQ_E_ARG &&
                       a->feed(NULL, NULL) == HYQ_E_ARG && a->report(NULL, &rep) == HYQ_E_ARG);
            a->destroy(NULL);
        }
        probe(null_ok, "lifecycle.null_vtable_guards", "error(NULL), destroy(NULL), next/feed/report(NULL)");
        if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
            memset(&rp, 0, sizeof(rp));
            memset(res, 0, sizeof(res));
            res[0].mean = &m;
            res[1].status = HYQ_E_CALIBRATION; /* NULL mean/var/keys/counts/state */
            res[2].mean = NULL;
            rp.request_id = rq->id;
            rp.nitems = 3;
            rp.results = res;
            probe(a->feed(a->self, &rp) == HYQ_E_CALIBRATION && a->report(a->self, &rep) == HYQ_E_CALIBRATION,
                  "lifecycle.trap20_failed_item_null_payload", "status < 0 checked before dereferencing payload pointers");
        } else {
            probe(0, "lifecycle.trap20_failed_item_null_payload", "failed to start request");
        }
        if (a) {
            a->destroy(a->self);
        }

        a = hyq_qkernel_new(&g_fm_sw1, X, 3, 2, NULL, &o);
        if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
            memset(&rp, 0, sizeof(rp));
            memset(res, 0, sizeof(res));
            res[0].mean = &m; res[0].flags = HYQ_FLAG_NOISELESS;
            res[1].mean = &m; res[1].flags = HYQ_FLAG_MITIGATED;
            res[2].mean = &m; res[2].flags = HYQ_FLAG_ZNE_FALLBACK;
            rp.request_id = rq->id;
            rp.nitems = 3;
            rp.results = res;
            probe(a->feed(a->self, &rp) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK &&
                      rep.flags == (HYQ_FLAG_NOISELESS | HYQ_FLAG_MITIGATED | HYQ_FLAG_ZNE_FALLBACK),
                  "lifecycle.flags_bitwise_or", "report.flags is bitwise OR across all items");
        } else {
            probe(0, "lifecycle.flags_bitwise_or", "failed to start flags request");
        }
        if (a) {
            a->destroy(a->self);
        }
    }

    /* [MEDIUM-3] Sequential create/destroy/create with distinct circuits must produce non-zero, non-colliding circuit.id */
    {
        const double y_a[2] = {1.0, -1.0};
        const double y_b[2] = {-1.0, 1.0};
        int rep_i;
        int collided = 0;
        int zero_id = 0;
        hyq_qkernel_options_init(&b);
        b.kernel_kind = HYQ_KERNEL_SWAP_CLASSIFIER;
        b.task_kind = HYQ_KERNEL_TASK_HELSTROM;
        b.n_train = 2;
        for (rep_i = 0; rep_i < 4; ++rep_i) {
            uint64_t id1 = 0, id2 = 0;
            const hyq_request *rq = NULL;
            hyq_alg *a1 = hyq_qkernel_new(&g_fm_sw1, X, 3, 2, y_a, &b);
            if (a1 && a1->next(a1->self, &rq) == HYQ_NEED_DATA) {
                id1 = rq->items[0].circuit->id;
            }
            if (a1) {
                a1->destroy(a1->self);
            }
            {
                hyq_op rx_op = op_par(op_mk(HYQ_RX, 0, -1, 0.0), 0, 0, 1.0, 0.5);
                hyq_circuit fm_alt;
                hyq_alg *a2;
                fm_alt.id = 9999;
                fm_alt.nqubits = 1;
                fm_alt.nparams = 2;
                fm_alt.nops = 1;
                fm_alt.ops = &rx_op;
                a2 = hyq_qkernel_new(&fm_alt, X, 3, 2, y_b, &b);
                if (a2 && a2->next(a2->self, &rq) == HYQ_NEED_DATA) {
                    id2 = rq->items[0].circuit->id;
                }
                if (a2) {
                    a2->destroy(a2->self);
                }
            }
            if (id1 == 0 || id2 == 0) {
                zero_id = 1;
            }
            if (id1 == id2) {
                collided = 1;
            }
        }
        probe(!zero_id && !collided, "lifecycle.medium3_circuit_id_reuse_collision",
              "distinct circuits across create/destroy/create emitted identical hyq_circuit.id");
    }
}

/* =========================================================================
   5. Classical Solvers: PSD Clip, Indefinite QR, Single-Class SVM,
      BLOCKER-3 (Trap #30 scale), BLOCKER-4 (SMO lambda), BLOCKER-5 (KRR rank)
   ========================================================================= */
static void probe_classical_solvers(hyq_backend *be) {
    hyq_qkernel_options o;
    hyq_alg *a;
    hyq_report rep;

    /* Single-class degenerate SVM (all +1, all -1, and n_train == 1 with N = 3) */
    {
        double X6[12] = {0.1, 0.2, -0.4, 0.5, 0.7, -0.3, -0.2, -0.8, 0.4, 0.1, -0.6, 0.3};
        const double y_allp[4] = {1.0, 1.0, 1.0, 1.0};
        const double y_alln[4] = {-1.0, -1.0, -1.0, -1.0};
        double *yp = alloc_y_exact(y_allp, 4);
        double *yn = alloc_y_exact(y_alln, 4);
        double *y1 = alloc_y_exact(y_allp, 1);
        int ok = 1;

        hyq_qkernel_options_init(&o);
        o.task_kind = HYQ_KERNEL_TASK_SVM;
        o.n_train = 4;
        a = hyq_qkernel_new(&g_fm_sw1, X6, 6, 2, yp, &o);
        ok = ok && (a && hyq_run(a, be, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK &&
                    rep.error == 0.0 && rep.values[0] > 0.0 && rep.values[1] > 0.0);
        if (a) {
            a->destroy(a->self);
        }

        a = hyq_qkernel_new(&g_fm_sw1, X6, 6, 2, yn, &o);
        ok = ok && (a && hyq_run(a, be, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK &&
                    rep.error == 0.0 && rep.values[0] < 0.0 && rep.values[1] < 0.0);
        if (a) {
            a->destroy(a->self);
        }

        o.n_train = 1;
        a = hyq_qkernel_new(&g_fm_sw1, X6, 3, 2, y1, &o);
        ok = ok && (a && hyq_run(a, be, NULL, NULL) == HYQ_OK && a->report(a->self, &rep) == HYQ_OK &&
                    rep.error == 0.0 && rep.values[0] > 0.0 && rep.values[1] > 0.0);
        if (a) {
            a->destroy(a->self);
        }
        free(yp); free(yn); free(y1);
        probe(ok, "solvers.svm_degenerate_single_class", "SVM all +1, all -1, and n_train=1 (N=3)");
    }

    /* Indefinite Gram matrix PSD clip & KRR Householder QR fallback */
    {
        /* K = [[1, 0.9, 0], [0.9, 1, 0.9], [0, 0.9, 1]], lambda_min = 1 - 0.9*sqrt(2) */
        double X3[6] = {0.1, 0.2, 0.3, 0.4, 0.5, 0.6};
        double p01 = 0.9, p02 = 0.0, p12 = 0.9;
        const double want_err = 0.9 * sqrt(2.0) - 1.0;
        const hyq_request *rq = NULL;
        hyq_reply rp;
        hyq_result res[3];
        memset(&rp, 0, sizeof(rp));
        memset(res, 0, sizeof(res));
        res[0].mean = &p01; /* (1,0) */
        res[1].mean = &p02; /* (2,0) */
        res[2].mean = &p12; /* (2,1) */

        hyq_qkernel_options_init(&o);
        o.clip_psd = 1;
        a = hyq_qkernel_new(&g_fm_sw1, X3, 3, 2, NULL, &o);
        if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
            rp.request_id = rq->id;
            rp.nitems = 3;
            rp.results = res;
            if (a->feed(a->self, &rp) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK) {
                /* Check quad form [1, -sqrt(2), 1] K_clip [1, -sqrt(2), 1]^T >= -1e-12 */
                const double u[3] = {1.0, -sqrt(2.0), 1.0};
                double qf = 0.0;
                int r1, r2;
                for (r1 = 0; r1 < 3; ++r1) {
                    for (r2 = 0; r2 < 3; ++r2) {
                        qf += u[r1] * rep.values[r1 * 3 + r2] * u[r2];
                    }
                }
                probe(fabs(rep.error - want_err) <= 1e-12 && qf >= -1e-12,
                      "solvers.psd_clip_indefinite", "PSD clip projects negative eigenvalue to 0 and reports raw -lambda_min");
            } else {
                probe(0, "solvers.psd_clip_indefinite", "feed/report failed");
            }
        } else {
            probe(0, "solvers.psd_clip_indefinite", "construct failed");
        }
        if (a) {
            a->destroy(a->self);
        }

        /* Indefinite non-singular KRR (clip_psd = 0, lam = 0.1 -> eigenvalues -0.1728, 1.1, 2.3728) via QR */
        {
            const double y3[3] = {1.0, -0.5, 2.0};
            hyq_qkernel_options_init(&o);
            o.task_kind = HYQ_KERNEL_TASK_KRR;
            o.n_train = 3;
            o.reg_lambda = 0.1;
            o.clip_psd = 0;
            a = hyq_qkernel_new(&g_fm_sw1, X3, 3, 2, y3, &o);
            if (a && a->next(a->self, &rq) == HYQ_NEED_DATA) {
                rp.request_id = rq->id;
                rp.nitems = 3;
                rp.results = res;
                probe(a->feed(a->self, &rp) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK && isfinite(rep.error),
                      "solvers.krr_indefinite_qr_fallback", "Householder QR solves indefinite K_tr + 0.1 I");
            } else {
                probe(0, "solvers.krr_indefinite_qr_fallback", "construct failed");
            }
            if (a) {
                a->destroy(a->self);
            }
        }
    }

    /* [BLOCKER-3] Trap #30 scale safety in KRR train RMSE: |y| = 1e200 overflow & |y| = 1e-200 underflow */
    {
        double X3[6] = {0.1, 0.2, -0.8, 0.7, 0.1, 0.2};
        const double y_hi_src[2] = {1e200, -1e200};
        const double y_lo_src[2] = {1e-200, -1e-200};
        double *y_hi = alloc_y_exact(y_hi_src, 2);
        double *y_lo = alloc_y_exact(y_lo_src, 2);
        int rc;
        char msg[128];

        hyq_qkernel_options_init(&o);
        o.task_kind = HYQ_KERNEL_TASK_KRR;
        o.n_train = 2;
        o.reg_lambda = 1.0;
        a = hyq_qkernel_new(&g_fm_sw1, X3, 3, 2, y_hi, &o);
        rc = a ? hyq_run(a, be, NULL, NULL) : -99;
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            probe(isfinite(rep.values[0]) && isfinite(rep.error) && rep.error > 1e198,
                  "solvers.blocker3_krr_rmse_overflow", "KRR |y|=1e200 finite RMSE");
        } else {
            snprintf(msg, sizeof(msg), "KRR |y|=1e200 failed with rc=%d due to unscaled (f - y)^2 overflow", rc);
            probe(0, "solvers.blocker3_krr_rmse_overflow", msg);
        }
        if (a) {
            a->destroy(a->self);
        }

        a = hyq_qkernel_new(&g_fm_sw1, X3, 3, 2, y_lo, &o);
        rc = a ? hyq_run(a, be, NULL, NULL) : -99;
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            snprintf(msg, sizeof(msg), "KRR |y|=1e-200 underflowed train RMSE to %.6g (expected ~5e-201 > 0)", rep.error);
            probe(rep.error > 1e-202, "solvers.blocker3_krr_rmse_underflow", msg);
        } else {
            probe(0, "solvers.blocker3_krr_rmse_underflow", "KRR |y|=1e-200 failed");
        }
        if (a) {
            a->destroy(a->self);
        }
        free(y_hi);
        free(y_lo);
    }

    /* [BLOCKER-4a] Dual SMO SVM reg_lambda = 1e-20 (C = 5e19) qc <= 0 stall -> unconverged f(x)=0 with converged=1 */
    {
        double X4[8] = {0.2, 0.3, 0.2, 0.3, -0.6, -0.6, -0.6, -0.6};
        const double y3_src[3] = {1.0, -1.0, 1.0};
        double *y3 = alloc_y_exact(y3_src, 3);
        int rc;
        char msg[128];

        hyq_qkernel_options_init(&o);
        o.task_kind = HYQ_KERNEL_TASK_SVM;
        o.n_train = 3;
        o.reg_lambda = 1e-20;
        a = hyq_qkernel_new(&g_fm_sw1, X4, 4, 2, y3, &o);
        rc = a ? hyq_run(a, be, NULL, NULL) : -99;
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            snprintf(msg, sizeof(msg), "SMO reg_lambda=1e-20 returned f(x3)=%.6g, train_err=%.6g (expected +1.0, 0.333333)",
                     rep.values[0], rep.error);
            probe(rep.values[0] > 0.5 && fabs(rep.error - (1.0 / 3.0)) < 1e-6, "solvers.blocker4a_smo_small_lambda_stall", msg);
        } else {
            probe(0, "solvers.blocker4a_smo_small_lambda_stall", "SMO reg_lambda=1e-20 failed");
        }
        if (a) {
            a->destroy(a->self);
        }
        free(y3);
    }

    /* [BLOCKER-4b] Dual SMO SVM reg_lambda = 1e308: 2.0 * reg_lambda overflows to +Inf -> C = 0 instead of 5e-309 */
    {
        hyq_op ry_op = op_par(op_mk(HYQ_RY, 0, -1, 0.0), 0, 0, 1.0, 0.0);
        hyq_circuit fm_ry;
        double X_orth[4] = {0.0, P_PI, 0.0, P_PI}; /* |0> and |1>: K_01 == 0.0 */
        const double y2_src[2] = {1.0, -1.0};
        double *y2 = alloc_y_exact(y2_src, 2);
        int rc;
        char msg[128];

        fm_ry.id = 8205;
        fm_ry.nqubits = 1;
        fm_ry.nparams = 1;
        fm_ry.nops = 1;
        fm_ry.ops = &ry_op;
        hyq_qkernel_options_init(&o);
        o.task_kind = HYQ_KERNEL_TASK_SVM;
        o.n_train = 2;
        o.reg_lambda = 1e308;
        a = hyq_qkernel_new(&fm_ry, X_orth, 4, 1, y2, &o);
        rc = a ? hyq_run(a, be, NULL, NULL) : -99;
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            snprintf(msg, sizeof(msg), "SMO reg_lambda=1e308 collapsed C=0: margins=(%.3e, %.3e) err=%.3f",
                     rep.values[0], rep.values[1], rep.error);
            probe(rep.values[0] > 0.0 && rep.values[1] < 0.0 && rep.error == 0.0,
                  "solvers.blocker4b_smo_large_lambda_underflow", msg);
        } else {
            probe(0, "solvers.blocker4b_smo_large_lambda_underflow", "SMO reg_lambda=1e308 failed");
        }
        if (a) {
            a->destroy(a->self);
        }
        free(y2);
    }

    /* [BLOCKER-5a/5b] KRR loses reg_lambda = 1e-19 in (1.0 + reg_lambda == 1.0) & lacks QR rank guard */
    {
        double X_dup[6] = {0.3, -0.4, 0.3, -0.4, 0.3, -0.4};
        const double y_dup_src[2] = {1.0, 2.0};
        double *y_dup = alloc_y_exact(y_dup_src, 2);
        int rc;
        char msg[128];

        hyq_qkernel_options_init(&o);
        o.task_kind = HYQ_KERNEL_TASK_KRR;
        o.n_train = 2;
        o.reg_lambda = 1e-19;
        o.clip_psd = 0;
        a = hyq_qkernel_new(&g_fm_sw1, X_dup, 3, 2, y_dup, &o);
        rc = a ? hyq_run(a, be, NULL, NULL) : -99;
        if (rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            snprintf(msg, sizeof(msg), "duplicate-row KRR lam=1e-19 expected pred=1.5 err=0.5, got pred=%.6g err=%.6g",
                     rep.values[0], rep.error);
            probe(fabs(rep.values[0] - 1.5) < 1e-8 && fabs(rep.error - 0.5) < 1e-8,
                  "solvers.blocker5a_krr_dup_small_lambda", msg);
        } else {
            snprintf(msg, sizeof(msg), "duplicate-row KRR lam=1e-19 failed with rc=%d instead of pred=1.5", rc);
            probe(0, "solvers.blocker5a_krr_dup_small_lambda", msg);
        }
        if (a) {
            a->destroy(a->self);
        }
        free(y_dup);
    }
    {
        /* 5 distinct points on 1Q Bloch sphere inherently have rank(K_tr) <= 4 < 5 */
        double X5[12] = {-0.9, -0.7, -0.3, 0.8, 0.2, -0.4, 0.7, 0.5, 0.9, -0.9, -0.1, 0.3};
        const double y5_src[5] = {1.0, -1.0, 2.0, -2.0, 3.0};
        double *y5 = alloc_y_exact(y5_src, 5);
        hyq_alg *a_ref;
        hyq_report rep_ref;
        int rc_ref, rc_tiny;
        char msg[128];

        hyq_qkernel_options_init(&o);
        o.task_kind = HYQ_KERNEL_TASK_KRR;
        o.n_train = 5;
        o.clip_psd = 0;
        o.reg_lambda = 1e-9;
        a_ref = hyq_qkernel_new(&g_fm_sw1, X5, 6, 2, y5, &o);
        rc_ref = a_ref ? hyq_run(a_ref, be, NULL, NULL) : -99;

        o.reg_lambda = 1e-19;
        a = hyq_qkernel_new(&g_fm_sw1, X5, 6, 2, y5, &o);
        rc_tiny = a ? hyq_run(a, be, NULL, NULL) : -99;

        if (rc_ref == HYQ_OK && a_ref->report(a_ref->self, &rep_ref) == HYQ_OK &&
            rc_tiny == HYQ_OK && a->report(a->self, &rep) == HYQ_OK) {
            snprintf(msg, sizeof(msg), "1Q rank-4 M=5 KRR lam=1e-19 pred=%.6g err=%.6g vs limit pred=%.6g err=%.6g",
                     rep.values[0], rep.error, rep_ref.values[0], rep_ref.error);
            probe(fabs(rep.values[0] - rep_ref.values[0]) < 1e-5 && fabs(rep.error - rep_ref.error) < 1e-5,
                  "solvers.blocker5b_krr_rank4_bloch_blowup", msg);
        } else {
            snprintf(msg, sizeof(msg), "1Q rank-4 M=5 KRR lam=1e-19 failed (rc_tiny=%d, rc_ref=%d)", rc_tiny, rc_ref);
            probe(0, "solvers.blocker5b_krr_rank4_bloch_blowup", msg);
        }
        if (a_ref) {
            a_ref->destroy(a_ref->self);
        }
        if (a) {
            a->destroy(a->self);
        }
        free(y5);
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(17);
    if (!be) {
        printf("BROKEN [init]: hyq_ref_statevector_new returned NULL\n");
        printf("polemos qkernel: 0 hold, 1 broken\n");
        return 1;
    }
    init_feature_maps();
    probe_fidelity(be);
    probe_projected(be);
    probe_helstrom(be);
    probe_validation_and_lifecycle(be);
    probe_classical_solvers(be);
    be->destroy(be->self);
    printf("polemos qkernel: %d hold, %d broken\n", g_hold, g_broken);
    return g_broken == 0 ? 0 : 1;
}
