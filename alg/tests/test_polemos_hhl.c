/* test_polemos_hhl.c - r008 03_polemos adversarial probe for hyq_hhl.
   Pure C99 (-std=c99 -pedantic -Wall -Wextra -Werror); zero device.h/compile.h/sim.h includes. */
#include "hyq/alg.h"
#include "hyq/core.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PM_PI 3.14159265358979323846
#define PM_DMAX 16

static int g_hold = 0;
static int g_broken = 0;

#define PROBE(cond, ...)                                                       \
    do {                                                                       \
        if (cond) {                                                            \
            ++g_hold;                                                          \
        } else {                                                               \
            ++g_broken;                                                        \
            printf("BROKEN [line %d]: ", __LINE__);                            \
            printf(__VA_ARGS__);                                               \
            printf("\n");                                                      \
        }                                                                      \
    } while (0)

typedef struct {
    double re;
    double im;
} pm_cpx;

static int pm_popc(uint64_t v) {
    int c = 0;
    while (v) {
        v &= v - 1ULL;
        ++c;
    }
    return c;
}

static int pm_ctz(uint64_t v) {
    int c = 0;
    if (!v) return 64;
    while (!(v & 1ULL)) {
        v >>= 1;
        ++c;
    }
    return c;
}

static hyq_op pm_op(int32_t g, int32_t q0, int32_t q1, double shift) {
    hyq_op o;
    int a;
    memset(&o, 0, sizeof(o));
    o.gate = g;
    o.q[0] = q0;
    o.q[1] = q1;
    for (a = 0; a < 3; ++a) o.a[a].param = -1;
    o.a[0].shift = shift;
    return o;
}

static void pm_dense_A(int ns, size_t nt, const hyq_pauli *terms, pm_cpx *A) {
    const size_t d = (size_t)1 << ns;
    size_t i, b;
    memset(A, 0, PM_DMAX * PM_DMAX * sizeof(pm_cpx));
    for (i = 0; i < nt; ++i) {
        const uint64_t x = terms[i].x, z = terms[i].z;
        const int ny = pm_popc(x & z) & 3;
        for (b = 0; b < d; ++b) {
            const double c = (pm_popc(z & (uint64_t)b) & 1) ? -terms[i].coeff : terms[i].coeff;
            const size_t row = (size_t)((uint64_t)b ^ x);
            pm_cpx *e = &A[row * PM_DMAX + b];
            switch (ny) {
            case 0: e->re += c; break;
            case 1: e->im += c; break;
            case 2: e->re -= c; break;
            default: e->im -= c; break;
            }
        }
    }
}

static int pm_bstate(hyq_backend *be, const hyq_circuit *b_circ, pm_cpx *b_out) {
    hyq_item it;
    hyq_request rq;
    const hyq_reply *rp = NULL;
    const size_t d = (size_t)1 << b_circ->nqubits;
    size_t i;
    memset(&it, 0, sizeof(it));
    it.circuit = b_circ;
    it.kind = HYQ_EXACT_STATE;
    it.fold = 1;
    rq.id = 7701ULL;
    rq.nitems = 1;
    rq.items = &it;
    if (be->run(be->self, &rq, &rp) != HYQ_OK || !rp || rp->results[0].status < 0) return -1;
    for (i = 0; i < d; ++i) {
        b_out[i].re = rp->results[0].state[2 * i];
        b_out[i].im = rp->results[0].state[2 * i + 1];
    }
    return 0;
}

static int pm_csolve(const pm_cpx *A, const pm_cpx *b, pm_cpx *x, size_t d) {
    pm_cpx M[PM_DMAX][PM_DMAX + 1];
    size_t i, j, k;
    for (i = 0; i < d; ++i) {
        for (j = 0; j < d; ++j) M[i][j] = A[i * PM_DMAX + j];
        M[i][d] = b[i];
    }
    for (k = 0; k < d; ++k) {
        size_t p = k;
        double best = hypot(M[k][k].re, M[k][k].im);
        for (i = k + 1; i < d; ++i) {
            const double cur = hypot(M[i][k].re, M[i][k].im);
            if (cur > best) {
                best = cur;
                p = i;
            }
        }
        if (best < 1e-14) return -1;
        if (p != k) {
            for (j = 0; j <= d; ++j) {
                const pm_cpx tmp = M[k][j];
                M[k][j] = M[p][j];
                M[p][j] = tmp;
            }
        }
        for (i = k + 1; i < d; ++i) {
            const double den = M[k][k].re * M[k][k].re + M[k][k].im * M[k][k].im;
            const double fr = (M[i][k].re * M[k][k].re + M[i][k].im * M[k][k].im) / den;
            const double fi = (M[i][k].im * M[k][k].re - M[i][k].re * M[k][k].im) / den;
            for (j = k; j <= d; ++j) {
                M[i][j].re -= fr * M[k][j].re - fi * M[k][j].im;
                M[i][j].im -= fr * M[k][j].im + fi * M[k][j].re;
            }
        }
    }
    for (k = d; k-- > 0;) {
        pm_cpx s = M[k][d];
        double den;
        for (j = k + 1; j < d; ++j) {
            s.re -= M[k][j].re * x[j].re - M[k][j].im * x[j].im;
            s.im -= M[k][j].re * x[j].im + M[k][j].im * x[j].re;
        }
        den = M[k][k].re * M[k][k].re + M[k][k].im * M[k][k].im;
        x[k].re = (s.re * M[k][k].re + s.im * M[k][k].im) / den;
        x[k].im = (s.im * M[k][k].re - s.re * M[k][k].im) / den;
    }
    return 0;
}

static double pm_vec_norm2(const pm_cpx *v, size_t d) {
    double s = 0.0;
    size_t i;
    for (i = 0; i < d; ++i) s += v[i].re * v[i].re + v[i].im * v[i].im;
    return s;
}

static double pm_fidelity(const pm_cpx *u, const pm_cpx *v, size_t d) {
    double nu = pm_vec_norm2(u, d), nv = pm_vec_norm2(v, d);
    double ir = 0.0, ii = 0.0;
    size_t i;
    if (!(nu > 0.0) || !(nv > 0.0)) return 0.0;
    for (i = 0; i < d; ++i) {
        ir += u[i].re * v[i].re + u[i].im * v[i].im;
        ii += u[i].re * v[i].im - u[i].im * v[i].re;
    }
    return (ir * ir + ii * ii) / (nu * nv);
}

/* 1. Forward QPE, QFT_m^dag, signed two's-complement UCR_Y, QPE^dag uncomputation */
static void probe_qpe_and_ucry_exactness(hyq_backend *be) {
    /* 2Q operator with split identity, split Z0, and cancelling duplicate X0X1 pair */
    hyq_pauli terms[7];
    hyq_observable A;
    hyq_op bops[3];
    hyq_circuit b_prep;
    hyq_hhl_options o;
    hyq_alg *alg;
    const hyq_request *rq = NULL;

    terms[0].x = 0; terms[0].z = 0; terms[0].coeff = 0.75;
    terms[1].x = 3; terms[1].z = 0; terms[1].coeff = +0.90; /* cancels terms[5] */
    terms[2].x = 0; terms[2].z = 1; terms[2].coeff = 0.20;
    terms[3].x = 1; terms[3].z = 2; terms[3].coeff = -0.35;
    terms[4].x = 0; terms[4].z = 0; terms[4].coeff = 0.75;  /* merged c0 = 1.50 */
    terms[5].x = 3; terms[5].z = 0; terms[5].coeff = -0.90; /* merged = 0.0 -> dropped */
    terms[6].x = 0; terms[6].z = 1; terms[6].coeff = 0.30;  /* merged Z0 = 0.50 */
    A.nterms = 7;
    A.terms = terms;

    bops[0] = pm_op(HYQ_RY, 0, -1, 0.8);
    bops[1] = pm_op(HYQ_RY, 1, -1, 0.5);
    bops[2] = pm_op(HYQ_CX, 0, 1, 0.0);
    memset(&b_prep, 0, sizeof(b_prep));
    b_prep.id = 9101ULL;
    b_prep.nqubits = 2;
    b_prep.nparams = 0;
    b_prep.nops = 3;
    b_prep.ops = bops;

    hyq_hhl_options_init(&o);
    o.clock_qubits = 3;
    o.trotter_steps = 4;
    o.evolution_time = 0.8;
    o.inv_scale_c = 0.4;
    o.shots = 0;

    alg = hyq_hhl_new(&A, &b_prep, &o);
    PROBE(alg != NULL, "2Q duplicate/cancelling merge construct");
    if (alg) {
        PROBE(alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq != NULL && rq->nitems == 1, "next emits 1 AVERAGES item");
        if (rq && rq->nitems == 1) {
            const hyq_circuit *c = rq->items[0].circuit;
            /* MT = 2 non-identity terms: (0,1)->0.50 and (1,2)->-0.35; m = 3, steps = 4:
               nF = 3 + 4 * 7 * 2 * 2 + 3 + 1 + 15 + 3 = 137; UCR_Y = 16; nb = 3 => 293 ops */
            const size_t nb = 3, nF = 137, nucr = 16;
            const double tau = 0.8 / 4.0;
            size_t idx = nb;
            int j, l, ok_h = 1, ok_trot = 1, ok_qft = 1, ok_ucr = 1, ok_adj = 1;

            PROBE(c->nqubits == 6 && c->nops == nb + 2 * nF + nucr,
                  "cancelling Pauli pair dropped cleanly: got %lu ops expected %lu",
                  (unsigned long)c->nops, (unsigned long)(nb + 2 * nF + nucr));
            for (j = 0; j < 3; ++j, ++idx) {
                ok_h &= (c->ops[idx].gate == HYQ_H && c->ops[idx].q[0] == 2 + j);
            }
            PROBE(ok_h, "clock H gates on c_0..c_2");

            for (j = 0; j < 3; ++j) {
                const uint64_t cb = 1ULL << (2 + j);
                const size_t reps = (size_t)1 << j;
                size_t r, st;
                for (r = 0; r < reps; ++r) {
                    for (st = 0; st < 4; ++st) {
                        const uint64_t x0 = (st & 1) ? 1ULL : 0ULL;
                        const uint64_t z0 = (st & 1) ? 2ULL : 1ULL;
                        const double c_first = (st & 1) ? -0.35 : 0.50;
                        const uint64_t x1 = (st & 1) ? 0ULL : 1ULL;
                        const uint64_t z1 = (st & 1) ? 1ULL : 2ULL;
                        const double c_second = (st & 1) ? 0.50 : -0.35;
                        ok_trot &= (c->ops[idx].gate == HYQ_PAULI_ROT && c->ops[idx].x == x0 && c->ops[idx].z == z0 &&
                                    fabs(c->ops[idx].a[0].shift + tau * c_first) < 1e-15);
                        ++idx;
                        ok_trot &= (c->ops[idx].gate == HYQ_PAULI_ROT && c->ops[idx].x == x0 && c->ops[idx].z == (z0 | cb) &&
                                    fabs(c->ops[idx].a[0].shift - tau * c_first) < 1e-15);
                        ++idx;
                        ok_trot &= (c->ops[idx].gate == HYQ_PAULI_ROT && c->ops[idx].x == x1 && c->ops[idx].z == z1 &&
                                    fabs(c->ops[idx].a[0].shift + tau * c_second) < 1e-15);
                        ++idx;
                        ok_trot &= (c->ops[idx].gate == HYQ_PAULI_ROT && c->ops[idx].x == x1 && c->ops[idx].z == (z1 | cb) &&
                                    fabs(c->ops[idx].a[0].shift - tau * c_second) < 1e-15);
                        ++idx;
                    }
                }
                ok_trot &= (c->ops[idx].gate == HYQ_RZ && c->ops[idx].q[0] == 2 + j &&
                            fabs(c->ops[idx].a[0].shift - ldexp(0.8 * 1.50, j)) < 1e-15);
                ++idx;
            }
            PROBE(ok_trot, "palindromic 2nd-order slices + uniform tau + RZ(+2^j t0 c0)");

            /* QFT_3^dag: SWAP(c_0, c_2), then j=0..2: CP(-pi/2^(j-l)) 5-gate + H(c_j) */
            ok_qft &= (c->ops[idx].gate == HYQ_SWAP && c->ops[idx].q[0] == 2 && c->ops[idx].q[1] == 4);
            ++idx;
            for (j = 0; j < 3; ++j) {
                for (l = 0; l < j; ++l) {
                    const double th = -PM_PI / ldexp(1.0, j - l);
                    ok_qft &= (c->ops[idx + 0].gate == HYQ_RZ && c->ops[idx + 0].q[0] == 2 + l && fabs(c->ops[idx + 0].a[0].shift - 0.5 * th) < 1e-15);
                    ok_qft &= (c->ops[idx + 1].gate == HYQ_RZ && c->ops[idx + 1].q[0] == 2 + j && fabs(c->ops[idx + 1].a[0].shift - 0.5 * th) < 1e-15);
                    ok_qft &= (c->ops[idx + 2].gate == HYQ_CX && c->ops[idx + 2].q[0] == 2 + l && c->ops[idx + 2].q[1] == 2 + j);
                    ok_qft &= (c->ops[idx + 3].gate == HYQ_RZ && c->ops[idx + 3].q[0] == 2 + j && fabs(c->ops[idx + 3].a[0].shift + 0.5 * th) < 1e-15);
                    ok_qft &= (c->ops[idx + 4].gate == HYQ_CX && c->ops[idx + 4].q[0] == 2 + l && c->ops[idx + 4].q[1] == 2 + j);
                    idx += 5;
                }
                ok_qft &= (c->ops[idx].gate == HYQ_H && c->ops[idx].q[0] == 2 + j);
                ++idx;
            }
            PROBE(ok_qft && idx == nb + nF, "QFT_3^dag SWAP + 5-gate CP(-pi/2^(j-l)) + H ordering");

            /* Zero-Toffoli Gray-code UCR_Y */
            {
                size_t r, k;
                for (r = 0; r < 8; ++r) {
                    const uint64_t g = (uint64_t)r ^ ((uint64_t)r >> 1);
                    const uint64_t gn = (r + 1 < 8) ? (((uint64_t)(r + 1)) ^ (((uint64_t)(r + 1)) >> 1)) : 0ULL;
                    const int db = pm_ctz(g ^ gn);
                    ok_ucr &= (db >= 0 && db < 3);
                    ok_ucr &= (c->ops[idx + 2 * r].gate == HYQ_RY && c->ops[idx + 2 * r].q[0] == 5);
                    ok_ucr &= (c->ops[idx + 2 * r + 1].gate == HYQ_CX && c->ops[idx + 2 * r + 1].q[0] == 2 + db &&
                               c->ops[idx + 2 * r + 1].q[1] == 5);
                }
                for (k = 0; k < 8; ++k) {
                    const int ks = (k <= 4) ? (int)k : (int)k - 8;
                    double th = 0.0, net = 0.0;
                    if (ks != 0) {
                        double rr = 0.4 / (2.0 * PM_PI * (double)ks / (8.0 * 0.8));
                        if (rr > 1.0) rr = 1.0;
                        if (rr < -1.0) rr = -1.0;
                        th = 2.0 * asin(rr);
                    }
                    for (r = 0; r < 8; ++r) {
                        const uint64_t g = (uint64_t)r ^ ((uint64_t)r >> 1);
                        const double sgn = (pm_popc((uint64_t)k & g) & 1) ? -1.0 : 1.0;
                        net += sgn * c->ops[idx + 2 * r].a[0].shift;
                    }
                    ok_ucr &= (fabs(net - th) < 1e-12);
                }
                PROBE(ok_ucr, "Gray-code UCR_Y zero-Toffoli structure & exact signed Walsh angles");
            }

            /* Exact QPE^dag adjoint */
            {
                size_t i;
                for (i = 0; i < nF; ++i) {
                    const hyq_op *fw = &c->ops[nb + i];
                    const hyq_op *bw = &c->ops[nb + nF + nucr + nF - 1 - i];
                    const int neg = (fw->gate == HYQ_RZ || fw->gate == HYQ_PAULI_ROT || fw->gate == HYQ_RY);
                    ok_adj &= (fw->gate == bw->gate && fw->q[0] == bw->q[0] && fw->q[1] == bw->q[1] &&
                               fw->x == bw->x && fw->z == bw->z &&
                               fabs(bw->a[0].shift - (neg ? -fw->a[0].shift : fw->a[0].shift)) < 1e-15);
                }
                PROBE(ok_adj, "QPE^dag is exact reverse-order adjoint of QPE");
            }
        }
        alg->destroy(alg->self);
    }

    /* m = 12 maximum clock width: verify signed boundary k = 2048 (+2^11) vs k = 2049 (-2047) */
    {
        hyq_pauli p1;
        hyq_observable A1;
        hyq_op bo1;
        hyq_circuit b1;
        hyq_hhl_options o12;
        hyq_alg *a12;
        const hyq_request *rq12 = NULL;

        p1.x = 0; p1.z = 1; p1.coeff = 1.0;
        A1.nterms = 1; A1.terms = &p1;
        bo1 = pm_op(HYQ_RY, 0, -1, 0.7);
        memset(&b1, 0, sizeof(b1));
        b1.id = 9102ULL; b1.nqubits = 1; b1.nops = 1; b1.ops = &bo1;

        hyq_hhl_options_init(&o12);
        o12.clock_qubits = 12;
        o12.trotter_steps = 1;
        o12.evolution_time = 2.0 * PM_PI / 4096.0;
        o12.inv_scale_c = 1.0;
        o12.shots = 0;
        a12 = hyq_hhl_new(&A1, &b1, &o12);
        PROBE(a12 != NULL, "m = 12 (n_tot = 14) construct succeeds");
        if (a12) {
            if (a12->next(a12->self, &rq12) == HYQ_NEED_DATA && rq12) {
                const hyq_circuit *c = rq12->items[0].circuit;
                /* nF = 12 + 1*4095*2*1 + 0 + 6 + 330 + 12 = 8550; UCR_Y = 8192; nb = 1 */
                const size_t ucr_off = 1 + 8550;
                static const size_t ks_test[5] = {0, 1, 2048, 2049, 4095};
                int t_ok = (c->nqubits == 14 && c->nops == 1 + 2 * 8550 + 8192);
                size_t ti, r;
                for (ti = 0; ti < 5 && t_ok; ++ti) {
                    const size_t k = ks_test[ti];
                    const double ks = (k <= 2048) ? (double)k : (double)k - 4096.0;
                    const double th = (k == 0) ? 0.0 : 2.0 * asin(1.0 / ks);
                    double net = 0.0;
                    for (r = 0; r < 4096; ++r) {
                        const uint64_t g = (uint64_t)r ^ ((uint64_t)r >> 1);
                        net += ((pm_popc((uint64_t)k & g) & 1) ? -1.0 : 1.0) * c->ops[ucr_off + 2 * r].a[0].shift;
                    }
                    t_ok &= (fabs(net - th) < 1e-11);
                }
                PROBE(t_ok, "m = 12 Walsh-Gray UCR_Y exact at k = 0, 1, 2048 (+2^11), 2049 (-2047), 4095 (-1)");
            }
            a12->destroy(a12->self);
        }
    }

    /* Boundary k == 2^(m-1) (+2) & negative k == 3 (-1) at m = 2 + clock uncomputation purity + singular theta_0 = 0 */
    {
        /* A = 0.5 I + 1.5 Z0 => eigenvalues +2 (k=2 == 2^(m-1)) and -1 (k=3 -> k_s=-1) */
        hyq_pauli pz[2];
        hyq_observable Az;
        hyq_op bz[2];
        hyq_circuit bzc;
        hyq_hhl_options oz;
        hyq_alg *az;
        const hyq_request *rqz = NULL;
        hyq_report rep;

        pz[0].x = 0; pz[0].z = 0; pz[0].coeff = 0.5;
        pz[1].x = 0; pz[1].z = 1; pz[1].coeff = 1.5;
        Az.nterms = 2; Az.terms = pz;
        bz[0] = pm_op(HYQ_RY, 0, -1, 1.2);
        bz[1] = pm_op(HYQ_RZ, 0, -1, 0.6);
        memset(&bzc, 0, sizeof(bzc));
        bzc.id = 9103ULL; bzc.nqubits = 1; bzc.nops = 2; bzc.ops = bz;

        hyq_hhl_options_init(&oz);
        oz.clock_qubits = 2;
        oz.trotter_steps = 1;
        oz.evolution_time = 2.0 * PM_PI / 4.0;
        oz.inv_scale_c = 1.0;
        oz.shots = 0;

        az = hyq_hhl_new(&Az, &bzc, &oz);
        PROBE(az != NULL, "boundary {+2, -1} m=2 construct");
        if (az) {
            /* Check clock register returns to |00> with error < 1e-24 via EXACT_STATE on the emitted body */
            if (az->next(az->self, &rqz) == HYQ_NEED_DATA && rqz) {
                hyq_item si;
                hyq_request srq;
                const hyq_reply *srp = NULL;
                memset(&si, 0, sizeof(si));
                si.circuit = rqz->items[0].circuit;
                si.kind = HYQ_EXACT_STATE;
                si.fold = 1;
                srq.id = 7702ULL; srq.nitems = 1; srq.items = &si;
                if (be->run(be->self, &srq, &srp) == HYQ_OK && srp && srp->results[0].status >= 0) {
                    double leak = 0.0;
                    size_t s;
                    for (s = 0; s < 16; ++s) {
                        if (((s >> 1) & 3U) != 0U) {
                            const double re = srp->results[0].state[2 * s];
                            const double im = srp->results[0].state[2 * s + 1];
                            leak += re * re + im * im;
                        }
                    }
                    PROBE(leak < 1e-24, "clock register uncomputes to |00> cleanly (leak = %.3e)", leak);
                }
            }
            PROBE(hyq_run(az, be, NULL, NULL) == HYQ_OK && az->report(az->self, &rep) == HYQ_OK,
                  "boundary {+2, -1} m=2 run");
            {
                pm_cpx Am[PM_DMAX * PM_DMAX], bv[2], xe[2], xh[2];
                pm_dense_A(1, 2, pz, Am);
                pm_bstate(be, &bzc, bv);
                pm_csolve(Am, bv, xe, 2);
                xh[0].re = rep.values[1]; xh[0].im = rep.values[2];
                xh[1].re = rep.values[3]; xh[1].im = rep.values[4];
                PROBE(pm_fidelity(xe, xh, 2) >= 1.0 - 1e-12 && fabs(rep.values[0] - pm_vec_norm2(xe, 2)) < 1e-12,
                      "k == 2^(m-1) (+2) & negative (-1) exact fidelity %.12f p_succ %.12f",
                      pm_fidelity(xe, xh, 2), rep.values[0]);
            }
            az->destroy(az->self);
        }

        /* Singular A = I - Z0 = diag(0, 2): theta_0 = 0 filters |0> nullspace on |+>, fails E_NUMERIC on |0> */
        pz[0].x = 0; pz[0].z = 0; pz[0].coeff = 1.0;
        pz[1].x = 0; pz[1].z = 1; pz[1].coeff = -1.0;
        oz.clock_qubits = 1;
        oz.evolution_time = PM_PI / 2.0; /* m=1: lam_1 = pi / t0 = 2.0 */
        oz.inv_scale_c = 2.0;
        bz[0] = pm_op(HYQ_H, 0, -1, 0.0);
        bzc.nops = 1;
        az = hyq_hhl_new(&Az, &bzc, &oz);
        PROBE(az != NULL, "m = 1 singular pseudoinverse construct");
        if (az) {
            PROBE(hyq_run(az, be, NULL, NULL) == HYQ_OK && az->report(az->self, &rep) == HYQ_OK &&
                  fabs(rep.values[0] - 0.5) < 1e-12 && fabs(rep.values[3] - 1.0) < 1e-12,
                  "m = 1 theta_0 = 0 projects onto |1> with p_succ = 0.5 (got %.12f)", rep.values[0]);
            az->destroy(az->self);
        }
        /* |b> = |0> in ker(A) -> p_succ = 0 -> HYQ_E_NUMERIC in both exact and COUNTS modes */
        bzc.nops = 0;
        bzc.ops = NULL;
        az = hyq_hhl_new(&Az, &bzc, &oz);
        if (az) {
            PROBE(hyq_run(az, be, NULL, NULL) == HYQ_E_NUMERIC, "b in ker(A) exact mode -> HYQ_E_NUMERIC");
            az->destroy(az->self);
        }
        oz.shots = 200;
        az = hyq_hhl_new(&Az, &bzc, &oz);
        if (az) {
            PROBE(hyq_run(az, be, NULL, NULL) == HYQ_E_NUMERIC, "b in ker(A) COUNTS mode -> HYQ_E_NUMERIC");
            az->destroy(az->self);
        }

        /* Pure identity A = 2 I (MT == 0) with moderate trotter_steps = 500 */
        pz[0].x = 0; pz[0].z = 0; pz[0].coeff = 2.0;
        Az.nterms = 1;
        bzc.nops = 2; bzc.ops = bz;
        bz[0] = pm_op(HYQ_RY, 0, -1, 0.9);
        bz[1] = pm_op(HYQ_RZ, 0, -1, -0.7);
        oz.shots = 0;
        oz.trotter_steps = 500;
        az = hyq_hhl_new(&Az, &bzc, &oz);
        if (az) {
            pm_cpx bv[2], xh[2];
            pm_bstate(be, &bzc, bv);
            PROBE(hyq_run(az, be, NULL, NULL) == HYQ_OK && az->report(az->self, &rep) == HYQ_OK, "pure identity MT=0 run");
            xh[0].re = rep.values[1]; xh[0].im = rep.values[2];
            xh[1].re = rep.values[3]; xh[1].im = rep.values[4];
            PROBE(pm_fidelity(bv, xh, 2) >= 1.0 - 1e-12 && fabs(rep.values[0] - 1.0) < 1e-12,
                  "pure identity A = 2 I exact solution");
            az->destroy(az->self);
        }
    }
}

/* Build n_sys = 2, 3, 4 non-commuting complex Hermitian operator with explicit Y terms and spectrum in {-3,-2,-1,2,3,4} */
static size_t pm_build_complex_indef(int ns, hyq_pauli *out) {
    /* D = 0.5 I + 2.5 Z~_0 + 0.5 Z~_1 Z~_2 (+ 0.5 Z~_2 Z~_3 for ns=4) or (0.5 Z~_1 for ns=2),
       where even q uses cos(f) Z_q + sin(f) X_q and odd q uses cos(f) Z_q + sin(f) Y_q */
    static const double ang[4] = {0.5, 0.65, 0.4, 0.7};
    size_t n = 0;
    uint64_t xq[4][2], zq[4][2];
    double cq[4][2];
    int q, a, b;

    for (q = 0; q < ns; ++q) {
        xq[q][0] = 0ULL;
        zq[q][0] = 1ULL << q;
        cq[q][0] = cos(ang[q]);
        xq[q][1] = 1ULL << q;
        zq[q][1] = (q & 1) ? (1ULL << q) : 0ULL; /* odd q -> Y_q, even q -> X_q */
        cq[q][1] = sin(ang[q]);
    }
    out[n].x = 0; out[n].z = 0; out[n].coeff = 0.5; ++n;
    for (a = 0; a < 2; ++a) {
        out[n].x = xq[0][a]; out[n].z = zq[0][a]; out[n].coeff = 2.5 * cq[0][a]; ++n;
    }
    if (ns == 2) {
        for (a = 0; a < 2; ++a) {
            out[n].x = xq[1][a]; out[n].z = zq[1][a]; out[n].coeff = 1.0 * cq[1][a]; ++n;
        }
    } else {
        for (a = 0; a < 2; ++a) {
            for (b = 0; b < 2; ++b) {
                out[n].x = xq[1][a] | xq[2][b];
                out[n].z = zq[1][a] | zq[2][b];
                out[n].coeff = 0.5 * cq[1][a] * cq[2][b];
                ++n;
            }
        }
        if (ns == 3) {
            for (a = 0; a < 2; ++a) {
                out[n].x = xq[2][a]; out[n].z = zq[2][a]; out[n].coeff = 0.5 * cq[2][a]; ++n;
            }
        } else {
            for (a = 0; a < 2; ++a) {
                for (b = 0; b < 2; ++b) {
                    out[n].x = xq[2][a] | xq[3][b];
                    out[n].z = zq[2][a] | zq[3][b];
                    out[n].coeff = 0.5 * cq[2][a] * cq[3][b];
                    ++n;
                }
            }
        }
    }
    return n;
}

/* 2. Complex relative-phase sensitivity, n_sys = 2..4 (up to 16x16, 81 COUNTS items), and fixed-t0 off-grid convergence */
static void probe_dimensions_and_complex_phase(hyq_backend *be) {
    int ns;
    for (ns = 2; ns <= 4; ++ns) {
        hyq_pauli terms[16];
        hyq_observable A;
        hyq_op bops[12];
        hyq_circuit b_prep;
        pm_cpx Am[PM_DMAX * PM_DMAX], bv[PM_DMAX], xe[PM_DMAX], xe_conj[PM_DMAX];
        const size_t d = (size_t)1 << ns;
        size_t w = 0, i;
        int q, mode;

        A.nterms = pm_build_complex_indef(ns, terms);
        A.terms = terms;
        for (q = 0; q < ns; ++q) {
            bops[w++] = pm_op(HYQ_RY, q, -1, 0.7 + 0.25 * (double)q);
            bops[w++] = pm_op(HYQ_RZ, q, -1, 0.55 - 0.4 * (double)q);
        }
        for (q = 0; q + 1 < ns; ++q) bops[w++] = pm_op(HYQ_CX, q, q + 1, 0.0);
        bops[w++] = pm_op(HYQ_RX, 0, -1, 0.6);
        memset(&b_prep, 0, sizeof(b_prep));
        b_prep.id = 9200ULL + (uint64_t)ns;
        b_prep.nqubits = ns;
        b_prep.nops = w;
        b_prep.ops = bops;

        pm_dense_A(ns, A.nterms, terms, Am);
        PROBE(pm_bstate(be, &b_prep, bv) == 0 && pm_csolve(Am, bv, xe, d) == 0, "n_sys=%d reference solve", ns);
        for (i = 0; i < d; ++i) {
            xe_conj[i].re = xe[i].re;
            xe_conj[i].im = -xe[i].im;
        }

        for (mode = 0; mode < 2; ++mode) {
            hyq_hhl_options o;
            hyq_alg *alg;
            const hyq_request *rq = NULL;
            hyq_report rep;
            pm_cpx xh[PM_DMAX];
            size_t nset = 1, imax = 0;
            double best = -1.0, nrm2, fid, fid_conj, ps_th;

            for (q = 0; q < ns; ++q) nset *= 3;
            hyq_hhl_options_init(&o);
            o.clock_qubits = 3;
            o.trotter_steps = 12;
            o.evolution_time = 2.0 * PM_PI / 8.0;
            o.inv_scale_c = 1.0;
            o.shots = (mode == 0) ? 0ULL : 4000ULL;
            o.seed = 101ULL + (uint64_t)ns;

            alg = hyq_hhl_new(&A, &b_prep, &o);
            PROBE(alg != NULL, "n_sys=%d mode=%d construct", ns, mode);
            if (!alg) continue;
            PROBE(alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq != NULL &&
                  rq->nitems == (mode == 0 ? (size_t)1 : nset),
                  "n_sys=%d mode=%d item count %lu", ns, mode, rq ? (unsigned long)rq->nitems : 0UL);
            PROBE(hyq_run(alg, be, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK,
                  "n_sys=%d mode=%d run & report", ns, mode);
            PROBE(rep.nvalues == 1 + 2 * d && rep.converged == 1 &&
                  rep.problem_size == (uint64_t)d && rep.quantum_size == (uint64_t)d,
                  "n_sys=%d report metadata", ns);

            for (i = 0; i < d; ++i) {
                const double mag = hypot(rep.values[1 + 2 * i], rep.values[2 + 2 * i]);
                xh[i].re = rep.values[1 + 2 * i];
                xh[i].im = rep.values[2 + 2 * i];
                if (mag > best) {
                    best = mag;
                    imax = i;
                }
            }
            nrm2 = pm_vec_norm2(xh, d);
            fid = pm_fidelity(xe, xh, d);
            fid_conj = pm_fidelity(xe_conj, xh, d);
            ps_th = pm_vec_norm2(xe, d);

            PROBE(fabs(nrm2 - 1.0) < 1e-12 && xh[imax].re > 0.0 && fabs(xh[imax].im) < 1e-15,
                  "n_sys=%d mode=%d unit norm (%.15f) & real-positive max entry", ns, mode, nrm2);
            PROBE(fid >= 0.96 && fid > fid_conj + 0.15,
                  "n_sys=%d mode=%d complex-phase fidelity %.6f (conjugate %.6f)", ns, mode, fid, fid_conj);
            if (mode == 0) {
                PROBE((rep.flags & HYQ_FLAG_EXACT) != 0 && fabs(rep.values[0] - ps_th) <= 0.03 * ps_th,
                      "n_sys=%d exact flags & p_succ %.6f vs %.6f", ns, rep.values[0], ps_th);
            } else {
                const double se = sqrt(ps_th * (1.0 - ps_th) / ((double)nset * 4000.0));
                PROBE((rep.flags & (HYQ_FLAG_EXACT | HYQ_FLAG_SYNTHETIC_SHOTS)) == 0 &&
                      fabs(rep.values[0] - ps_th) <= 0.04 * ps_th + 5.0 * se,
                      "n_sys=%d COUNTS flags (0x%x) & p_succ %.6f vs %.6f", ns, rep.flags, rep.values[0], ps_th);
            }
            alg->destroy(alg->self);
        }
    }

    /* Honesty Rule #2 off-grid convergence when t0 = pi / 4 is held fixed while m refines 3 -> 6 */
    {
        hyq_pauli og[3];
        hyq_observable Aog;
        hyq_op bog[2];
        hyq_circuit bc;
        pm_cpx Am[PM_DMAX * PM_DMAX], bv[2], xe[2], x3[2], x6[2];
        hyq_hhl_options o;
        hyq_alg *a3, *a6;
        hyq_report r3, r6;
        double ps_th;

        og[0].x = 0; og[0].z = 0; og[0].coeff = 2.0;
        og[1].x = 0; og[1].z = 1; og[1].coeff = 0.7 * cos(0.4);
        og[2].x = 1; og[2].z = 0; og[2].coeff = 0.7 * sin(0.4); /* spectrum {1.3, 2.7} */
        Aog.nterms = 3; Aog.terms = og;
        bog[0] = pm_op(HYQ_RY, 0, -1, 0.9);
        bog[1] = pm_op(HYQ_RZ, 0, -1, 0.4);
        memset(&bc, 0, sizeof(bc));
        bc.id = 9299ULL; bc.nqubits = 1; bc.nops = 2; bc.ops = bog;

        pm_dense_A(1, 3, og, Am);
        pm_bstate(be, &bc, bv);
        pm_csolve(Am, bv, xe, 2);
        ps_th = pm_vec_norm2(xe, 2);

        hyq_hhl_options_init(&o);
        o.trotter_steps = 16;
        o.evolution_time = PM_PI / 4.0; /* fixed Nyquist window (-4, 4] */
        o.inv_scale_c = 1.0;
        o.shots = 0;

        o.clock_qubits = 3;
        a3 = hyq_hhl_new(&Aog, &bc, &o);
        o.clock_qubits = 6;
        a6 = hyq_hhl_new(&Aog, &bc, &o);
        if (a3 && a6 && hyq_run(a3, be, NULL, NULL) == HYQ_OK && a3->report(a3->self, &r3) == HYQ_OK &&
            hyq_run(a6, be, NULL, NULL) == HYQ_OK && a6->report(a6->self, &r6) == HYQ_OK) {
            x3[0].re = r3.values[1]; x3[0].im = r3.values[2]; x3[1].re = r3.values[3]; x3[1].im = r3.values[4]; (void)x3;
            x6[0].re = r6.values[1]; x6[0].im = r6.values[2]; x6[1].re = r6.values[3]; x6[1].im = r6.values[4];
            PROBE(pm_fidelity(xe, x6, 2) >= 0.995 &&
                  fabs(r6.values[0] - ps_th) < 0.35 * fabs(r3.values[0] - ps_th),
                  "fixed-t0 off-grid {1.3, 2.7} converges: m=3 p_succ %.5f -> m=6 p_succ %.5f (theory %.5f, fid %.6f)",
                  r3.values[0], r6.values[0], ps_th, pm_fidelity(xe, x6, 2));
        } else {
            PROBE(0, "fixed-t0 off-grid runs failed");
        }
        if (a3) a3->destroy(a3->self);
        if (a6) a6->destroy(a6->self);
    }
}

static hyq_alg *pm_make_alg(int ns, int m, uint64_t shots, const hyq_request **rq_out) {
    hyq_pauli p;
    hyq_observable A;
    hyq_op bo;
    hyq_circuit bc;
    hyq_hhl_options o;
    hyq_alg *a;

    p.x = 0; p.z = 1; p.coeff = 1.0;
    A.nterms = 1; A.terms = &p;
    bo = pm_op(HYQ_RY, 0, -1, 0.5);
    memset(&bc, 0, sizeof(bc));
    bc.id = 9300ULL + (uint64_t)ns;
    bc.nqubits = ns;
    bc.nops = 1;
    bc.ops = &bo;

    hyq_hhl_options_init(&o);
    o.clock_qubits = m;
    o.trotter_steps = 1;
    o.evolution_time = 1.0;
    o.inv_scale_c = 0.5;
    o.shots = shots;
    a = hyq_hhl_new(&A, &bc, &o);
    if (a && a->next(a->self, rq_out) != HYQ_NEED_DATA) {
        a->destroy(a->self);
        return NULL;
    }
    return a;
}

/* 3. Trap #20, Trap #31, flags OR-ing, and Trap #30 scale-safe complex Jacobi probes */
static void probe_tomography_traps_and_jacobi(void) {
    const hyq_request *rq = NULL;
    hyq_alg *a;
    hyq_reply rp;
    hyq_result res[3];
    hyq_report rep;

    /* Trap #20 & Trap #31 exhaustive COUNTS checks (n_sys = 1, m = 2 => n_tot = 4, anc = bit 3) */
    {
        uint64_t keys[3][3], cnt[3][3];
        int cs;
        for (cs = 0; cs < 12; ++cs) {
            int expect = HYQ_E_BACKEND, rc, j;
            memset(res, 0, sizeof(res));
            for (j = 0; j < 3; ++j) {
                keys[j][0] = 0x8ULL; keys[j][1] = 0x9ULL; keys[j][2] = 0x0ULL;
                cnt[j][0] = 55ULL;   cnt[j][1] = 45ULL;   cnt[j][2] = 0ULL;
                res[j].nkeys = 2;
                res[j].keys = keys[j];
                res[j].counts = cnt[j];
            }
            switch (cs) {
            case 0: /* status < 0 on middle item with NULL pointers (Trap #20) */
                res[1].status = HYQ_E_CALIBRATION;
                res[1].nkeys = 0; res[1].keys = NULL; res[1].counts = NULL;
                expect = HYQ_E_CALIBRATION;
                break;
            case 1: res[2].nkeys = 0; break;
            case 2: res[0].keys = NULL; break;
            case 3: res[2].counts = NULL; break;
            case 4: keys[1][1] = 1ULL << 4; break;  /* bit == n_tot */
            case 5: keys[0][0] = 1ULL << 63; break; /* bit 63 set */
            case 6: cnt[2][0] = UINT64_MAX; cnt[2][1] = 101ULL; break;
            case 7: cnt[1][1] = 44ULL; break;       /* sum 99 < 100 */
            case 8: cnt[1][1] = 46ULL; break;       /* sum 101 > 100 */
            case 9: /* zero-count anc==1 key when all 100 actual shots have anc==0 -> 0 survivors */
                res[1].nkeys = 3;
                keys[1][0] = 0x0ULL; cnt[1][0] = 100ULL;
                keys[1][1] = 0x8ULL; cnt[1][1] = 0ULL;
                keys[1][2] = 0x9ULL; cnt[1][2] = 0ULL;
                expect = HYQ_E_NUMERIC;
                break;
            case 10: /* benign zero-count key alongside valid survivors + distinct flags OR-ed */
                res[0].nkeys = 3;
                res[0].flags = HYQ_FLAG_MITIGATED;
                res[2].flags = HYQ_FLAG_ZNE_FALLBACK;
                expect = HYQ_DONE;
                break;
            default: /* sticky failure check on case 0 style failure */
                res[0].status = HYQ_E_BUDGET;
                res[0].keys = NULL; res[0].counts = NULL;
                expect = HYQ_E_BUDGET;
                break;
            }
            a = pm_make_alg(1, 2, 100ULL, &rq);
            PROBE(a != NULL, "COUNTS fault case %d construct", cs);
            if (!a) continue;
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id;
            rp.nitems = 3;
            rp.results = res;
            rc = a->feed(a->self, &rp);
            PROBE(rc == expect, "COUNTS case %d: got %d expected %d", cs, rc, expect);
            if (cs == 10 && rc == HYQ_DONE) {
                PROBE(a->report(a->self, &rep) == HYQ_OK &&
                      rep.flags == (HYQ_FLAG_MITIGATED | HYQ_FLAG_ZNE_FALLBACK),
                      "COUNTS flags OR-ed across settings: got 0x%x", rep.flags);
            } else if (rc < 0) {
                PROBE(a->next(a->self, &rq) == rc && a->report(a->self, &rep) == rc &&
                      a->error(a->self) != NULL && a->error(a->self)[0] != '\0',
                      "COUNTS case %d sticky error & message", cs);
            }
            a->destroy(a->self);
        }
    }

    /* AVERAGES p_succ == 1e-15 boundary -> HYQ_E_NUMERIC */
    {
        double mean[8];
        int i;
        for (i = 0; i < 8; ++i) mean[i] = 0.0;
        mean[0] = 1.0;
        mean[1] = 1.0 - 2.0e-15; /* p_succ = 0.5 * (1 - mean[1]) <= 1e-15 */
        a = pm_make_alg(1, 2, 0ULL, &rq);
        if (a) {
            memset(res, 0, sizeof(res));
            res[0].mean = mean;
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id;
            rp.nitems = 1;
            rp.results = res;
            PROBE(a->feed(a->self, &rp) == HYQ_E_NUMERIC, "AVERAGES p_succ == 1e-15 rejected with HYQ_E_NUMERIC");
            a->destroy(a->self);
        }
    }

    /* BLOCKER Probe 3.3a: Subnormal complex off-diagonal R[0,1] = mu + i*mu on physical PSD density matrices */
    {
        const double r4_mu = ldexp(1.0, -1072); /* 4 * 2^-1074 => c = rP / 4 = 2^-1074 = DBL_TRUE_MIN */
        double mean[32];
        int which;

        for (which = 0; which < 2; ++which) {
            double rP[16];
            pm_cpx v_true[4], v_got[4];
            double lmax_true;
            size_t i;

            memset(rP, 0, sizeof(rP));
            rP[0] = 1.0;
            rP[2] = 0.10;  /* X1 I  */
            rP[6] = 0.10;  /* X1 Z0 => R[0,2] = R[2,0] = 0.05 */
            rP[1] = r4_mu; /* I X0  */
            rP[5] = -r4_mu;/* I Y0  => R[0,1] = mu + i*mu, R[2,3] = mu + i*mu */

            memset(v_true, 0, sizeof(v_true));
            if (which == 0) {
                /* rho_1 > 0, Tr = 1: diag(0.05, 0.40, 0.50, 0.05), true lmax = 0.50548888 on span{|0>, |2>} */
                double a0;
                rP[4] = +0.10; rP[8] = -0.10; rP[12] = -0.80;
                lmax_true = 0.5 * (0.55 + sqrt(0.45 * 0.45 + 0.10 * 0.10));
                a0 = 0.05 / (lmax_true - 0.05);
                v_true[0].re = a0 / hypot(a0, 1.0);
                v_true[2].re = 1.0 / hypot(a0, 1.0);
            } else {
                /* rho_2 > 0, Tr = 1: diag(0.05, 0.60, 0.30, 0.05), true lmax = 0.60 on |1>, error = 0.40 */
                rP[4] = -0.30; rP[8] = +0.30; rP[12] = -0.80;
                lmax_true = 0.60;
                v_true[1].re = 1.0;
            }

            memset(mean, 0, sizeof(mean));
            mean[0] = 1.0;
            mean[1] = 0.0; /* p_succ = 0.5 => 2 * p_succ = 1.0 */
            for (i = 1; i < 16; ++i) mean[2 * i] = rP[i];

            a = pm_make_alg(2, 2, 0ULL, &rq);
            PROBE(a != NULL, "Trap #30 subnormal PSD rho_%d construct", which + 1);
            if (!a) continue;
            memset(res, 0, sizeof(res));
            res[0].mean = mean;
            res[0].flags = HYQ_FLAG_EXACT;
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id;
            rp.nitems = 1;
            rp.results = res;

            PROBE(a->feed(a->self, &rp) == HYQ_DONE && a->report(a->self, &rep) == HYQ_OK,
                  "Trap #30 subnormal PSD rho_%d feed/report", which + 1);
            for (i = 0; i < 4; ++i) {
                v_got[i].re = rep.values[1 + 2 * i];
                v_got[i].im = rep.values[2 + 2 * i];
            }
            PROBE(pm_fidelity(v_true, v_got, 4) >= 1.0 - 1e-12 &&
                  fabs(rep.error - (1.0 - lmax_true)) < 1e-12,
                  "Trap #30 subnormal PSD rho_%d unitarity: fid=%.6f (expected 1.0), error=%.6f (expected %.6f)",
                  which + 1, pm_fidelity(v_true, v_got, 4), rep.error, 1.0 - lmax_true);
            a->destroy(a->self);
        }
    }

    /* BLOCKER Probe 3.3b: Near-DBL_MAX scale invariance of hh_heig on R(S) = I/4 + S * H_1 (S = 1 vs S = 1e308) */
    {
        pm_cpx v_ref[4], v_big[4];
        int sc_idx, ok_both = 1;

        memset(v_ref, 0, sizeof(v_ref));
        memset(v_big, 0, sizeof(v_big));
        for (sc_idx = 0; sc_idx < 2; ++sc_idx) {
            const double S = (sc_idx == 0) ? 1.0 : 1.0e+308;
            double mean[32];
            size_t i;

            memset(mean, 0, sizeof(mean));
            mean[0] = 1.0;
            mean[1] = 0.0; /* 2 * p_succ = 1.0 */
            /* 5 mutually anticommuting 2Q Paulis (rP = 1.76 * S < DBL_MAX) + X1 X0 (rP = 0.32 * S):
               eigenvalues +-1.04706*S, +-0.92329*S (all < DBL_MAX; all cross-gaps >= 1.8466e308 > DBL_MAX) */
            mean[2 * 2]  = 1.76 * S; /* X1 I  */
            mean[2 * 10] = 1.76 * S; /* Y1 I  */
            mean[2 * 9]  = 1.76 * S; /* Z1 X0 */
            mean[2 * 13] = 1.76 * S; /* Z1 Y0 */
            mean[2 * 12] = 1.76 * S; /* Z1 Z0 */
            mean[2 * 3]  = 0.32 * S; /* X1 X0 */

            a = pm_make_alg(2, 2, 0ULL, &rq);
            if (!a) { ok_both = 0; break; }
            memset(res, 0, sizeof(res));
            res[0].mean = mean;
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id;
            rp.nitems = 1;
            rp.results = res;
            if (a->feed(a->self, &rp) != HYQ_DONE || a->report(a->self, &rep) != HYQ_OK) {
                ok_both = 0;
                a->destroy(a->self);
                break;
            }
            for (i = 0; i < 4; ++i) {
                if (sc_idx == 0) {
                    v_ref[i].re = rep.values[1 + 2 * i];
                    v_ref[i].im = rep.values[2 + 2 * i];
                } else {
                    v_big[i].re = rep.values[1 + 2 * i];
                    v_big[i].im = rep.values[2 + 2 * i];
                }
            }
            a->destroy(a->self);
        }
        PROBE(ok_both && pm_fidelity(v_ref, v_big, 4) >= 1.0 - 1e-10,
              "Trap #30 Jacobi scale invariance R(1) vs R(1e308): fidelity %.12f (expected 1.0)",
              ok_both ? pm_fidelity(v_ref, v_big, 4) : 0.0);
    }
}

/* 4. ABI hygiene, validation matrix, dimensionless scale invariance, deep-copy mutation & circuit IDs */
static void probe_abi_validation_and_scale(hyq_backend *be) {
    hyq_pauli p[2];
    hyq_observable A, Abad;
    hyq_op bops[2];
    hyq_circuit bc, bbad;
    hyq_hhl_options o, ob;
    hyq_alg *a;

    p[0].x = 0; p[0].z = 0; p[0].coeff = 1.5;
    p[1].x = 0; p[1].z = 1; p[1].coeff = 0.5;
    A.nterms = 2; A.terms = p;
    bops[0] = pm_op(HYQ_RY, 0, -1, 0.7);
    bops[1] = pm_op(HYQ_RZ, 1, -1, 0.3);
    memset(&bc, 0, sizeof(bc));
    bc.id = 9400ULL; bc.nqubits = 2; bc.nops = 2; bc.ops = bops;
    hyq_hhl_options_init(&o);
    o.clock_qubits = 2; o.trotter_steps = 2; o.evolution_time = 1.0; o.inv_scale_c = 0.5;

    hyq_hhl_options_init(NULL); /* safe no-op */
    PROBE(hyq_hhl_new(NULL, &bc, &o) == NULL && hyq_hhl_new(&A, NULL, &o) == NULL &&
          hyq_hhl_new(&A, &bc, NULL) == NULL, "NULL constructor pointers rejected");

    ob = o; ob.struct_size = 0; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "struct_size = 0");
    ob = o; ob.struct_size = sizeof(o) + 8; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "struct_size + 8");
    ob = o; ob.clock_qubits = -1; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "m = -1");
    ob = o; ob.clock_qubits = 0;  PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "m = 0");
    ob = o; ob.clock_qubits = 13; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "m = 13");
    ob = o; ob.trotter_steps = -3; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "steps = -3");
    ob = o; ob.trotter_steps = 0;  PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "steps = 0");
    ob = o; ob.evolution_time = -0.0; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "t0 = -0.0");
    ob = o; ob.evolution_time = -1.0; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "t0 < 0");
    ob = o; ob.evolution_time = NAN;  PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "t0 NaN");
    ob = o; ob.evolution_time = HUGE_VAL;  PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "t0 +Inf");
    ob = o; ob.evolution_time = -HUGE_VAL; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "t0 -Inf");
    ob = o; ob.inv_scale_c = -0.0; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "C = -0.0");
    ob = o; ob.inv_scale_c = -1.0; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "C < 0");
    ob = o; ob.inv_scale_c = NAN;  PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "C NaN");
    ob = o; ob.inv_scale_c = HUGE_VAL; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "C +Inf");
    ob = o; ob.evolution_time = 1.0e308; PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "2^j t0 c0 overflow");
    ob = o; ob.clock_qubits = 12; ob.trotter_steps = 1 << 20;
    PROBE(hyq_hhl_new(&A, &bc, &ob) == NULL, "2^j * trotter_steps op-budget guard");

    /* tau * c_t overflow when c0 == 0 */
    {
        hyq_pauli pt;
        pt.x = 0; pt.z = 1; pt.coeff = 1.0e308;
        Abad.nterms = 1; Abad.terms = &pt;
        ob = o; ob.clock_qubits = 1; ob.trotter_steps = 1; ob.evolution_time = 10.0;
        PROBE(hyq_hhl_new(&Abad, &bc, &ob) == NULL, "tau * c_t angle overflow with c0 = 0 rejected");
    }

    /* Bad A_pauli cases */
    Abad.nterms = 0; Abad.terms = p; PROBE(hyq_hhl_new(&Abad, &bc, &o) == NULL, "nterms = 0");
    Abad.nterms = 2; Abad.terms = NULL; PROBE(hyq_hhl_new(&Abad, &bc, &o) == NULL, "terms = NULL");
    {
        hyq_pauli bp[2];
        bp[0] = p[0]; bp[1] = p[1]; bp[1].z = 1ULL << 2;
        Abad.nterms = 2; Abad.terms = bp; PROBE(hyq_hhl_new(&Abad, &bc, &o) == NULL, "A_pauli bit == n_sys");
        bp[1].z = 1ULL << 63; PROBE(hyq_hhl_new(&Abad, &bc, &o) == NULL, "A_pauli bit 63 set");
        bp[1].z = 1; bp[1].coeff = -HUGE_VAL; PROBE(hyq_hhl_new(&Abad, &bc, &o) == NULL, "A_pauli -Inf coeff");
        bp[0].x = 1; bp[0].z = 0; bp[0].coeff = 1.0e308;
        bp[1].x = 1; bp[1].z = 0; bp[1].coeff = 1.0e308;
        PROBE(hyq_hhl_new(&Abad, &bc, &o) == NULL, "merged duplicate coeff overflow");
    }

    /* Bad b_prep cases + valid 0-op NULL-ops b_prep */
    bbad = bc; bbad.nqubits = -1; PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "n_sys = -1");
    bbad = bc; bbad.nqubits = 0;  PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "n_sys = 0");
    bbad = bc; bbad.nqubits = 5;  PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "n_sys = 5");
    bbad = bc; bbad.nparams = 1;  PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep nparams != 0");
    bbad = bc; bbad.nops = 2; bbad.ops = NULL; PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep nops > 0 && !ops");
    {
        hyq_op bo;
        bbad = bc; bbad.nops = 1; bbad.ops = &bo;
        bo = pm_op(-1, 0, -1, 0.0); PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep gate < 0");
        bo = pm_op(99, 0, -1, 0.0); PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep gate > PAULI_ROT");
        bo = pm_op(HYQ_H, -1, -1, 0.0); PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep q[0] < 0");
        bo = pm_op(HYQ_H, 2, -1, 0.0);  PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep q[0] >= n_sys");
        bo = pm_op(HYQ_CX, 0, 0, 0.0);  PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep 2Q q[1] == q[0]");
        bo = pm_op(HYQ_CZ, 0, -1, 0.0); PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep 2Q q[1] < 0");
        bo = pm_op(HYQ_ECR, 0, 2, 0.0); PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep 2Q q[1] >= n_sys");
        bo = pm_op(HYQ_PAULI_ROT, 0, -1, 0.3); bo.x = 0; bo.z = 0;
        PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep PAULI_ROT (x|z) == 0");
        bo.x = 4; PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep PAULI_ROT bit >= n_sys");
        bo = pm_op(HYQ_U3, 0, -1, 0.2); bo.a[2].shift = NAN;
        PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep U3 a[2] NaN");
        bo = pm_op(HYQ_PRX, 0, -1, 0.2); bo.a[1].scale = HUGE_VAL;
        PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep PRX a[1].scale Inf");
        bo = pm_op(HYQ_RY, 0, -1, 0.2); bo.a[0].param = 0;
        PROBE(hyq_hhl_new(&A, &bbad, &o) == NULL, "b_prep parametric angle");
    }
    bbad = bc; bbad.nops = 0; bbad.ops = NULL;
    a = hyq_hhl_new(&A, &bbad, &o);
    PROBE(a != NULL, "0-op b_prep with ops == NULL accepted");
    if (a) a->destroy(a->self);

    /* MEDIUM Probe 4.2: Dimensionless scale invariance (s * A, s * C, t0 / s) at s = 5e-308 and s = 7e307 */
    {
        static const double scales[2] = {5.0e-308, 7.0e+307};
        static const double kgrid[2]  = {2.0, 1.0}; /* m = 3: k_s = 2 (t0*A = pi/2) and k_s = 1 (t0*A = pi/4) */
        hyq_op sb[2];
        hyq_circuit sbc;
        pm_cpx bv[2], xe[2], xh[2];
        int si;

        sb[0] = pm_op(HYQ_RY, 0, -1, 0.9);
        sb[1] = pm_op(HYQ_RZ, 0, -1, 0.4);
        memset(&sbc, 0, sizeof(sbc));
        sbc.id = 9450ULL; sbc.nqubits = 1; sbc.nops = 2; sbc.ops = sb;
        pm_bstate(be, &sbc, bv);
        /* For A = s * Z0, normalized solution is Z0 |b> */
        xe[0] = bv[0];
        xe[1].re = -bv[1].re;
        xe[1].im = -bv[1].im;

        for (si = 0; si < 2; ++si) {
            const double s = scales[si];
            hyq_pauli sp;
            hyq_observable sA;
            hyq_hhl_options so;
            hyq_alg *sa;
            hyq_report srep;

            sp.x = 0; sp.z = 1; sp.coeff = s;
            sA.nterms = 1; sA.terms = &sp;
            hyq_hhl_options_init(&so);
            so.clock_qubits = 3;
            so.trotter_steps = 1;
            so.evolution_time = (2.0 * PM_PI * kgrid[si] / 8.0) / s;
            so.inv_scale_c = s;
            so.shots = 0;

            sa = hyq_hhl_new(&sA, &sbc, &so);
            PROBE(sa != NULL, "scale invariance s=%.1e (m=3) construct", s);
            if (sa) {
                PROBE(hyq_run(sa, be, NULL, NULL) == HYQ_OK && sa->report(sa->self, &srep) == HYQ_OK,
                      "scale invariance s=%.1e run", s);
                xh[0].re = srep.values[1]; xh[0].im = srep.values[2];
                xh[1].re = srep.values[3]; xh[1].im = srep.values[4];
                PROBE(pm_fidelity(xe, xh, 2) >= 1.0 - 1e-12 && fabs(srep.values[0] - 1.0) < 1e-12,
                      "scale invariance s=%.1e exact fidelity %.12f p_succ %.12f",
                      s, pm_fidelity(xe, xh, 2), srep.values[0]);
                sa->destroy(sa->self);
            }
        }
    }

    /* Deep-copy mutation & free of caller buffers immediately after hyq_hhl_new */
    {
        hyq_pauli *hp = (hyq_pauli *)malloc(2 * sizeof(hyq_pauli));
        hyq_observable *hA = (hyq_observable *)malloc(sizeof(hyq_observable));
        hyq_op *hbops = (hyq_op *)malloc(2 * sizeof(hyq_op));
        hyq_circuit *hbc = (hyq_circuit *)malloc(sizeof(hyq_circuit));
        hyq_hhl_options *ho = (hyq_hhl_options *)malloc(sizeof(hyq_hhl_options));
        hyq_alg *a_ref, *a_mut;
        hyq_report r_ref, r_mut;

        if (hp && hA && hbops && hbc && ho) {
            size_t i;
            int eq = 1;
            hp[0] = p[0]; hp[1] = p[1];
            hA->nterms = 2; hA->terms = hp;
            hbops[0] = bops[0]; hbops[1] = bops[1];
            *hbc = bc; hbc->ops = hbops;
            *ho = o; ho->clock_qubits = 2; ho->evolution_time = 2.0 * PM_PI / 4.0; ho->inv_scale_c = 1.0;

            a_ref = hyq_hhl_new(&A, &bc, ho);
            a_mut = hyq_hhl_new(hA, hbc, ho);
            /* Poison and free every caller buffer before running a_mut */
            hp[0].coeff = NAN; hp[1].x = 999ULL;
            hbops[0].gate = 999; hbops[0].a[0].shift = NAN;
            memset(hA, 0xFF, sizeof(*hA));
            memset(hbc, 0xFF, sizeof(*hbc));
            memset(ho, 0xFF, sizeof(*ho));
            free(hp); free(hA); free(hbops); free(hbc); free(ho);

            PROBE(a_ref != NULL && a_mut != NULL &&
                  hyq_run(a_ref, be, NULL, NULL) == HYQ_OK && a_ref->report(a_ref->self, &r_ref) == HYQ_OK &&
                  hyq_run(a_mut, be, NULL, NULL) == HYQ_OK && a_mut->report(a_mut->self, &r_mut) == HYQ_OK,
                  "deep-copy poisoned/freed caller buffers run");
            for (i = 0; i < r_ref.nvalues; ++i) eq &= (fabs(r_ref.values[i] - r_mut.values[i]) == 0.0);
            PROBE(eq && fabs(r_ref.error - r_mut.error) == 0.0, "deep-copy bitwise-identical output");
            if (a_ref) a_ref->destroy(a_ref->self);
            if (a_mut) a_mut->destroy(a_mut->self);
        } else {
            free(hp); free(hA); free(hbops); free(hbc); free(ho);
            PROBE(0, "deep-copy test allocation failed");
        }
    }

    /* Circuit ID non-zero uniqueness, error(NULL), destroy(NULL), repeated next(), state-machine checks */
    {
        hyq_hhl_options os;
        hyq_alg *a1, *a2;
        const hyq_request *rq1 = NULL, *rq1_again = NULL, *rq2 = NULL;
        hyq_reply bad_rp; memset(&bad_rp, 0, sizeof(bad_rp));
        hyq_report rep;

        os = o;
        os.shots = 50;
        os.seed = 42ULL;
        a1 = hyq_hhl_new(&A, &bc, &os);
        a2 = hyq_hhl_new(&A, &bc, &os);
        PROBE(a1 != NULL && a2 != NULL, "dual instance construct");
        if (a1 && a2) {
            uint64_t ids[20];
            size_t nids = 0, i, j;
            int id_ok = 1;

            a1->destroy(NULL); /* safe no-op */
            PROBE(a1->error(NULL) != NULL && a1->error(a1->self) != NULL, "error(NULL) & error(self) non-NULL");
            PROBE(a1->next(NULL, &rq1) == HYQ_E_ARG && a1->next(a1->self, NULL) == HYQ_E_ARG, "next NULL guards");
            PROBE(a1->report(NULL, &rep) == HYQ_E_ARG && a1->report(a1->self, NULL) == HYQ_E_ARG &&
                  a1->report(a1->self, &rep) == HYQ_E_ARG, "report NULL & premature guards");

            PROBE(a1->next(a1->self, &rq1) == HYQ_NEED_DATA &&
                  a1->next(a1->self, &rq1_again) == HYQ_NEED_DATA &&
                  rq1 == rq1_again && rq1->id == rq1_again->id,
                  "repeated next() before feed() is idempotent");
            PROBE(a2->next(a2->self, &rq2) == HYQ_NEED_DATA, "second instance next()");

            ids[nids++] = rq1->items[0].circuit->id;
            for (i = 0; i < rq1->nitems; ++i) {
                if (rq1->items[i].tail) ids[nids++] = rq1->items[i].tail->id;
            }
            ids[nids++] = rq2->items[0].circuit->id;
            for (i = 0; i < rq2->nitems; ++i) {
                if (rq2->items[i].tail) ids[nids++] = rq2->items[i].tail->id;
            }
            for (i = 0; i < nids; ++i) {
                if (ids[i] == 0ULL) id_ok = 0;
                for (j = i + 1; j < nids; ++j) if (ids[i] == ids[j]) id_ok = 0;
            }
            PROBE(id_ok && nids == 18, "all %lu body/tail circuit IDs non-zero & distinct across instances",
                  (unsigned long)nids);

            PROBE(a1->feed(NULL, &bad_rp) == HYQ_E_ARG && a1->feed(a1->self, NULL) == HYQ_E_ARG,
                  "feed NULL guards");
            memset(&bad_rp, 0, sizeof(bad_rp));
            bad_rp.request_id = rq2->id;
            bad_rp.nitems = rq2->nitems;
            bad_rp.results = NULL;
            PROBE(a2->feed(a2->self, &bad_rp) == HYQ_E_ARG, "feed with results == NULL rejected");
        }
        if (a1) a1->destroy(a1->self);
        if (a2) a2->destroy(a2->self);
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(17ULL);
    if (!be) {
        printf("BROKEN: hyq_ref_statevector_new returned NULL\n");
        printf("polemos hhl: 0 hold, 1 broken\n");
        return 1;
    }
    probe_qpe_and_ucry_exactness(be);
    probe_dimensions_and_complex_phase(be);
    probe_tomography_traps_and_jacobi();
    probe_abi_validation_and_scale(be);
    be->destroy(be->self);

    printf("polemos hhl: %d hold, %d broken\n", g_hold, g_broken);
    return g_broken == 0 ? 0 : 1;
}
