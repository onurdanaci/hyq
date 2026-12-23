/* test_polemos_rtqkls.c - 03_polemos adversarial red-team probe suite for hyq_rtqkls (r007).
   Compiles cleanly under -std=c99 -pedantic -Wall -Wextra -Werror. */
#include "hyq/alg.h"
#include "hyq/core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_hold = 0;
static int g_broken = 0;

#define PROBE(cond, ...) do { \
    if (cond) { \
        ++g_hold; \
    } else { \
        ++g_broken; \
        printf("BROKEN %s:%d: ", __FILE__, __LINE__); \
        printf(__VA_ARGS__); \
        printf("\n"); \
    } \
} while (0)

typedef struct { double re, im; } cpx_t;

static uint64_t g_rng = 0x701E4050007ULL;
static uint64_t prng_u64(void) {
    uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static double prng_u01(void) { return (double)(prng_u64() >> 11) / 9007199254740992.0; }
static double prng_norm(void) {
    double u = prng_u01(), v = prng_u01();
    if (u < 1e-300) u = 1e-300;
    return sqrt(-2.0 * log(u)) * cos(6.28318530717958647692 * v);
}

static int popc64(uint64_t v) {
    int c = 0;
    while (v) { v &= v - 1ULL; ++c; }
    return c;
}

static hyq_op mk_op(int32_t g, int32_t q0, int32_t q1, double shift) {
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

static hyq_op mk_rot(uint64_t x, uint64_t z, double shift) {
    hyq_op o = mk_op(HYQ_PAULI_ROT, 0, -1, shift);
    o.x = x;
    o.z = z;
    return o;
}

static void apply_pauli_vec(int32_t n, const hyq_pauli *terms, size_t nterms,
                            const cpx_t *x, cpx_t *y) {
    const size_t dim = (size_t)1 << n;
    size_t b, i;
    for (b = 0; b < dim; ++b) { y[b].re = 0.0; y[b].im = 0.0; }
    for (i = 0; i < nterms; ++i) {
        const uint64_t tx = terms[i].x, tz = terms[i].z;
        const int ny = popc64(tx & tz) & 3;
        const double cf = terms[i].coeff;
        for (b = 0; b < dim; ++b) {
            const int sg = popc64(tz & (uint64_t)b) & 1;
            const size_t a = (size_t)((uint64_t)b ^ tx);
            const double c = sg ? -cf : cf;
            double pr = 0.0, pi = 0.0;
            if (ny == 0) pr = c;
            else if (ny == 1) pi = c;
            else if (ny == 2) pr = -c;
            else pi = -c;
            y[a].re += pr * x[b].re - pi * x[b].im;
            y[a].im += pr * x[b].im + pi * x[b].re;
        }
    }
}

static double vec_norm(const cpx_t *v, size_t dim) {
    double mx = 0.0, s = 0.0;
    size_t i;
    for (i = 0; i < dim; ++i) {
        const double ar = fabs(v[i].re), ai = fabs(v[i].im);
        if (ar > mx) mx = ar;
        if (ai > mx) mx = ai;
    }
    if (!(mx > 0.0) || !isfinite(mx)) return mx;
    for (i = 0; i < dim; ++i) {
        const double r = v[i].re / mx, im = v[i].im / mx;
        s += r * r + im * im;
    }
    return mx * sqrt(s);
}

static cpx_t vec_dot(const cpx_t *u, const cpx_t *v, size_t dim) {
    cpx_t acc;
    size_t i;
    acc.re = 0.0;
    acc.im = 0.0;
    for (i = 0; i < dim; ++i) {
        acc.re += u[i].re * v[i].re + u[i].im * v[i].im;
        acc.im += u[i].re * v[i].im - u[i].im * v[i].re;
    }
    return acc;
}

static int cmp_pauli_xz(const void *a, const void *b) {
    const hyq_pauli *p = (const hyq_pauli *)a, *q = (const hyq_pauli *)b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return 0;
}

static size_t merge_nonid_terms(const hyq_observable *A, hyq_pauli *out, double *c0_out) {
    hyq_pauli tmp[64];
    size_t i, k = 0, m = 0;
    double c0 = 0.0;
    memcpy(tmp, A->terms, A->nterms * sizeof(hyq_pauli));
    qsort(tmp, A->nterms, sizeof(hyq_pauli), cmp_pauli_xz);
    for (i = 0; i < A->nterms; ++i) {
        if (k > 0 && tmp[k - 1].x == tmp[i].x && tmp[k - 1].z == tmp[i].z) {
            tmp[k - 1].coeff += tmp[i].coeff;
        } else {
            tmp[k++] = tmp[i];
        }
    }
    for (i = 0; i < k; ++i) {
        if ((tmp[i].x | tmp[i].z) == 0) {
            c0 = tmp[i].coeff;
        } else if (fabs(tmp[i].coeff) > 0.0) {
            out[m++] = tmp[i];
        }
    }
    *c0_out = c0;
    return m;
}

/* Rebuilds psi_k = U_1^k |b> on n <= 4 qubits via HYQ_EXACT_STATE (palindromic slices + c0 phase). */
static int build_krylov_basis(hyq_backend *be, int32_t n, const hyq_observable *A,
                              const hyq_circuit *b_prep, int32_t K, int32_t steps,
                              double dt, cpx_t psi[][16]) {
    const size_t dim = (size_t)1 << n;
    hyq_pauli tt[64];
    double c0 = 0.0;
    const size_t m = merge_nonid_terms(A, tt, &c0);
    const double tau = dt / (double)steps;
    const size_t max_ops = b_prep->nops + (size_t)K * (size_t)steps * (m ? m : 1) + 4;
    hyq_op *ops = (hyq_op *)malloc(max_ops * sizeof(hyq_op));
    int32_t k, s;
    if (!ops) return -1;
    for (k = 0; k < K; ++k) {
        hyq_circuit c;
        hyq_item it;
        hyq_request rq;
        const hyq_reply *rp = NULL;
        size_t w = 0, i;
        double ph, cr, ci;
        for (i = 0; i < b_prep->nops; ++i) ops[w++] = b_prep->ops[i];
        for (s = 0; s < k * steps; ++s) {
            const int odd = (int)((s % steps) & 1);
            for (i = 0; i < m; ++i) {
                const size_t idx = odd ? (m - 1 - i) : i;
                ops[w++] = mk_rot(tt[idx].x, tt[idx].z, 2.0 * tau * tt[idx].coeff);
            }
        }
        c.id = 0x50000ULL + (uint64_t)k;
        c.nqubits = n;
        c.nparams = 0;
        c.nops = w;
        c.ops = ops;
        memset(&it, 0, sizeof(it));
        it.circuit = &c;
        it.kind = HYQ_EXACT_STATE;
        it.fold = 1;
        rq.id = 0x9000ULL + (uint64_t)k;
        rq.nitems = 1;
        rq.items = &it;
        if (be->run(be->self, &rq, &rp) != HYQ_OK || !rp || rp->results[0].status < 0) {
            free(ops);
            return -1;
        }
        ph = (k == 0) ? 0.0 : -(double)k * dt * c0;
        cr = cos(ph);
        ci = sin(ph);
        for (i = 0; i < dim; ++i) {
            const double vr = rp->results[0].state[2 * i];
            const double vi = rp->results[0].state[2 * i + 1];
            psi[k][i].re = cr * vr - ci * vi;
            psi[k][i].im = cr * vi + ci * vr;
        }
    }
    free(ops);
    return 0;
}

static int eval_true_residual(hyq_backend *be, int32_t n, const hyq_observable *A,
                              const hyq_circuit *b_prep, int32_t K, int32_t steps,
                              double dt, const hyq_report *rep, double *out_res) {
    const size_t dim = (size_t)1 << n;
    cpx_t psi[12][16];
    cpx_t x[16], Ax[16];
    int32_t k;
    size_t i;
    if (K > 12 || n > 4) return -1;
    if (build_krylov_basis(be, n, A, b_prep, K, steps, dt, psi) != 0) return -1;
    for (i = 0; i < dim; ++i) { x[i].re = 0.0; x[i].im = 0.0; }
    for (k = 0; k < K; ++k) {
        const double cr = rep->values[2 * (size_t)k];
        const double ci = rep->values[2 * (size_t)k + 1];
        for (i = 0; i < dim; ++i) {
            x[i].re += cr * psi[k][i].re - ci * psi[k][i].im;
            x[i].im += cr * psi[k][i].im + ci * psi[k][i].re;
        }
    }
    apply_pauli_vec(n, A->terms, A->nterms, x, Ax);
    for (i = 0; i < dim; ++i) {
        Ax[i].re -= psi[0][i].re;
        Ax[i].im -= psi[0][i].im;
    }
    *out_res = vec_norm(Ax, dim) / vec_norm(psi[0], dim);
    return 0;
}

static double ls_subspace_resid(cpx_t cols[][16], size_t ncol, size_t dim, const cpx_t *b) {
    cpx_t Q[12][16];
    cpx_t res[16];
    size_t r = 0, c, l, i, pass;
    for (c = 0; c < ncol; ++c) {
        cpx_t v[16];
        const double n0 = vec_norm(cols[c], dim);
        double nv;
        memcpy(v, cols[c], dim * sizeof(cpx_t));
        for (pass = 0; pass < 2; ++pass) {
            for (l = 0; l < r; ++l) {
                const cpx_t p = vec_dot(Q[l], v, dim);
                for (i = 0; i < dim; ++i) {
                    v[i].re -= p.re * Q[l][i].re - p.im * Q[l][i].im;
                    v[i].im -= p.re * Q[l][i].im + p.im * Q[l][i].re;
                }
            }
        }
        nv = vec_norm(v, dim);
        if (!(nv > 1e-10 * n0)) continue;
        for (i = 0; i < dim; ++i) { Q[r][i].re = v[i].re / nv; Q[r][i].im = v[i].im / nv; }
        ++r;
    }
    memcpy(res, b, dim * sizeof(cpx_t));
    for (pass = 0; pass < 2; ++pass) {
        for (l = 0; l < r; ++l) {
            const cpx_t p = vec_dot(Q[l], res, dim);
            for (i = 0; i < dim; ++i) {
                res[i].re -= p.re * Q[l][i].re - p.im * Q[l][i].im;
                res[i].im -= p.re * Q[l][i].im + p.im * Q[l][i].re;
            }
        }
    }
    return vec_norm(res, dim);
}

/* =========================================================================
   1. Semigroup Hadamard-Test Math (palindromic slices, c0 RZ, Toeplitz, overflow)
   ========================================================================= */
static void probe_semigroup_and_hadamard(hyq_backend *be) {
    /* Non-commuting 3Q indefinite Hermitian A with c0 = -1.35 != 0 and complex |b> */
    const hyq_pauli terms[6] = {
        {0x0, 0x0, -1.35}, /* c0 I */
        {0x0, 0x1,  0.55}, /* Z0 */
        {0x2, 0x0, -0.40}, /* X1 */
        {0x4, 0x4,  0.30}, /* Y2 */
        {0x3, 0x0,  0.25}, /* X0 X1 */
        {0x1, 0x5, -0.35}  /* Y0 Z2 */
    };
    hyq_op bops[7];
    hyq_circuit b;
    hyq_observable A;
    int32_t steps;

    bops[0] = mk_op(HYQ_RY, 0, -1, 0.65);
    bops[1] = mk_op(HYQ_RY, 1, -1, -1.05);
    bops[2] = mk_op(HYQ_SX, 2, -1, 0.0);
    bops[3] = mk_op(HYQ_CX, 0, 1, 0.0);
    bops[4] = mk_op(HYQ_CZ, 1, 2, 0.0);
    bops[5] = mk_op(HYQ_RZ, 0, -1, 0.45);
    bops[6] = mk_op(HYQ_RZ, 2, -1, -0.75);
    b.id = 11; b.nqubits = 3; b.nparams = 0; b.nops = 7; b.ops = bops;
    A.nterms = 6; A.terms = terms;

    /* Test both odd and even trotter_steps = 1, 2, 3, 4: verify every Hadamard-test pair (j, k)
       matches exact <psi_j | O | psi_k> (O = I, A, A^2), including c0 RZ phase and +X/+Y signs. */
    for (steps = 1; steps <= 4; ++steps) {
        hyq_rtqkls_options o;
        hyq_alg *alg;
        const hyq_request *rq = NULL;
        const hyq_reply *rp = NULL;
        hyq_report rep;
        cpx_t psi[4][16], Apsi[4][16], A2psi[4][16];
        double max_ov_err = 0.0, true_res = 99.0;
        size_t p = 0;
        int j, k, ok_ov;

        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 4;
        o.trotter_steps = steps;
        o.dt = 0.42;
        o.svd_reg_cutoff = 1e-10;
        ok_ov = (build_krylov_basis(be, 3, &A, &b, 4, steps, o.dt, psi) == 0);
        for (k = 0; k < 4; ++k) {
            apply_pauli_vec(3, terms, 6, psi[k], Apsi[k]);
            apply_pauli_vec(3, terms, 6, Apsi[k], A2psi[k]);
        }
        alg = hyq_rtqkls_new(&A, &b, &o);
        PROBE(alg != NULL && ok_ov, "steps=%d construct", (int)steps);
        if (!alg) continue;
        if (alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq &&
            be->run(be->self, rq, &rp) == HYQ_OK && rp) {
            /* Compute m0 = sum_{(x,z)} of commuting products landing on I: for distinct orthogonal Paulis, m0 = sum c_t^2 */
            double m0 = 0.0;
            size_t ti;
            for (ti = 0; ti < 6; ++ti) m0 += terms[ti].coeff * terms[ti].coeff;
            for (j = 0; j < 4; ++j) {
                for (k = j; k < 4; ++k) {
                    const double *mu = rp->results[p].mean;
                    const double sr = (j == k) ? 1.0 : mu[0];
                    const double si = (j == k) ? 0.0 : mu[1];
                    const double hr = -1.35 * sr + mu[2];
                    const double hi = (j == k) ? 0.0 : (-1.35 * si + mu[3]);
                    const double mr = m0 * sr + mu[4];
                    const double mi = (j == k) ? 0.0 : (m0 * si + mu[5]);
                    const cpx_t es = vec_dot(psi[j], psi[k], 8);
                    const cpx_t eh = vec_dot(psi[j], Apsi[k], 8);
                    const cpx_t em = vec_dot(psi[j], A2psi[k], 8);
                    const double d1 = hypot(sr - es.re, si - es.im);
                    const double d2 = hypot(hr - eh.re, hi - eh.im);
                    const double d3 = hypot(mr - em.re, mi - em.im);
                    if (d1 > max_ov_err) max_ov_err = d1;
                    if (d2 > max_ov_err) max_ov_err = d2;
                    if (d3 > max_ov_err) max_ov_err = d3;
                    ++p;
                }
            }
            PROBE(max_ov_err <= 1e-12,
                  "steps=%d Hadamard-test S/H/M vs exact <psi_j|O|psi_k> max err %.3e",
                  (int)steps, max_ov_err);
            PROBE(alg->feed(alg->self, rp) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
                  eval_true_residual(be, 3, &A, &b, 4, steps, o.dt, &rep, &true_res) == 0 &&
                  fabs(rep.error - true_res) <= 1e-10,
                  "steps=%d report.error %.3e vs true_res %.3e", (int)steps, rep.error, true_res);
        } else {
            PROBE(0, "steps=%d run failed", (int)steps);
        }
        alg->destroy(alg->self);
    }

    /* Non-diagonal commuting operator (X0X1, Y0Y1, Z0Z1 all commute!): Toeplitz == full */
    {
        const hyq_pauli cterms[4] = {
            {0x0, 0x0,  1.80}, /* I */
            {0x3, 0x0,  0.50}, /* X0 X1 */
            {0x3, 0x3, -0.40}, /* Y0 Y1 */
            {0x0, 0x3,  0.30}  /* Z0 Z1 */
        };
        hyq_observable Ac;
        hyq_rtqkls_options o0, o1;
        hyq_alg *a0, *a1;
        hyq_report r0, r1;
        double tr0 = 99.0, tr1 = 99.0;
        Ac.nterms = 4; Ac.terms = cterms;
        hyq_rtqkls_options_init(&o0);
        o0.krylov_dim = 4; o0.trotter_steps = 3; o0.dt = 0.55; o0.svd_reg_cutoff = 1e-10;
        o1 = o0; o1.assume_toeplitz = 1;
        a0 = hyq_rtqkls_new(&Ac, &b, &o0);
        a1 = hyq_rtqkls_new(&Ac, &b, &o1);
        PROBE(a0 && a1 && hyq_run(a0, be, NULL, NULL) == HYQ_OK && hyq_run(a1, be, NULL, NULL) == HYQ_OK &&
              a0->report(a0->self, &r0) == HYQ_OK && a1->report(a1->self, &r1) == HYQ_OK &&
              eval_true_residual(be, 3, &Ac, &b, 4, 3, 0.55, &r0, &tr0) == 0 &&
              eval_true_residual(be, 3, &Ac, &b, 4, 3, 0.55, &r1, &tr1) == 0 &&
              fabs(tr0 - tr1) <= 1e-11 && fabs(r1.error - tr1) <= 1e-11,
              "non-Z commuting stabilizer A: Toeplitz %.3e vs full %.3e (rep %.3e)", tr1, tr0, r1.error);
        if (a0) a0->destroy(a0->self);
        if (a1) a1->destroy(a1->self);
    }

    /* Continuous-time check: c_k from trotter_steps=16 also solves continuous exp(-i k dt A)|b> (approximated at steps=256) */
    {
        hyq_rtqkls_options o;
        hyq_alg *alg;
        hyq_report rep;
        double tr_trot = 99.0, tr_cont = 99.0;
        const hyq_pauli spd3[6] = {
            {0x0, 0x0, 2.60}, {0x0, 0x1, 0.45}, {0x2, 0x0, 0.35},
            {0x4, 0x4, 0.25}, {0x3, 0x0, 0.20}, {0x0, 0x6, 0.30}
        };
        hyq_observable Aspd;
        Aspd.nterms = 6; Aspd.terms = spd3;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 6; o.trotter_steps = 16; o.dt = 0.7; o.svd_reg_cutoff = 1e-4;
        alg = hyq_rtqkls_new(&Aspd, &b, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
              eval_true_residual(be, 3, &Aspd, &b, 6, 16, 0.7, &rep, &tr_trot) == 0 &&
              eval_true_residual(be, 3, &Aspd, &b, 6, 256, 0.7, &rep, &tr_cont) == 0 &&
              tr_trot <= 0.03 && tr_cont <= 0.03,
              "continuous-time basis residual %.3e vs Trotter basis %.3e", tr_cont, tr_trot);
        if (alg) alg->destroy(alg->self);
    }

    /* Finding 4 probe: uncontrolled Trotter angle 2 * tau * c_t = 3e308 overflows in both full and Toeplitz mode */
    {
        const hyq_pauli z0 = {0x0, 0x1, 1.0};
        hyq_op h0 = mk_op(HYQ_H, 0, -1, 0.0);
        hyq_circuit b1;
        hyq_observable Az;
        hyq_rtqkls_options o;
        hyq_alg *af, *at;
        b1.id = 1; b1.nqubits = 1; b1.nparams = 0; b1.nops = 1; b1.ops = &h0;
        Az.nterms = 1; Az.terms = &z0;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 2; o.trotter_steps = 1; o.dt = 1.5e308;
        o.assume_toeplitz = 0;
        af = hyq_rtqkls_new(&Az, &b1, &o);
        PROBE(af == NULL, "full mode rejects 2*tau*c overflow (dt=1.5e308, c=1)");
        if (af) af->destroy(af->self);
        o.assume_toeplitz = 1;
        at = hyq_rtqkls_new(&Az, &b1, &o);
        PROBE(at == NULL, "Toeplitz mode must also reject 2*tau*c overflow (dt=1.5e308, c=1)");
        if (at) at->destroy(at->self);
    }
}

/* =========================================================================
   2. A^2 Pauli Product Table, Pure Identity, Zero Operator & Term Explosion
   ========================================================================= */
static void probe_pauli_algebra_and_special_A(hyq_backend *be) {
    /* Exercises eta = -1 ((X0X1)(Y0Y1) = -Z0Z1), eta = +1 ((X0Z1)(Z0X1) = +Y0Y1),
       anti-commuting cancellation ({X0X1, Y1} = 0), and duplicate merging (0.6 + 0.2 on X0X1). */
    const hyq_pauli t_alg[7] = {
        {0x0, 0x0,  3.20}, /* I */
        {0x3, 0x0,  0.60}, /* X0 X1 (dup 1) */
        {0x3, 0x0,  0.20}, /* X0 X1 (dup 2 -> 0.80) */
        {0x3, 0x3, -0.50}, /* Y0 Y1: commutes with X0X1, eta = -1 -> +0.80 Z0Z1 in A^2 */
        {0x1, 0x2,  0.40}, /* X0 Z1 */
        {0x2, 0x1,  0.30}, /* Z0 X1: commutes with X0Z1, eta = +1 -> +0.24 Y0Y1 in A^2 */
        {0x2, 0x2,  0.45}  /* Y1: anti-commutes with X0X1 and Z0X1 */
    };
    hyq_op bops[4];
    hyq_circuit b;
    hyq_observable A;
    hyq_rtqkls_options o;
    hyq_alg *alg;
    hyq_report rep;
    double true_res = 99.0;

    bops[0] = mk_op(HYQ_RY, 0, -1, 0.9);
    bops[1] = mk_op(HYQ_RY, 1, -1, -0.6);
    bops[2] = mk_op(HYQ_CX, 0, 1, 0.0);
    bops[3] = mk_op(HYQ_RZ, 1, -1, 1.1);
    b.id = 21; b.nqubits = 2; b.nparams = 0; b.nops = 4; b.ops = bops;
    A.nterms = 7; A.terms = t_alg;
    hyq_rtqkls_options_init(&o);
    o.krylov_dim = 4; o.trotter_steps = 4; o.dt = 0.35; o.svd_reg_cutoff = 1e-10;
    alg = hyq_rtqkls_new(&A, &b, &o);
    PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
          eval_true_residual(be, 2, &A, &b, 4, 4, 0.35, &rep, &true_res) == 0 &&
          fabs(rep.error - true_res) <= 1e-11,
          "A^2 Pauli sign table & cancellation: rep.error %.3e vs dense true_res %.3e", rep.error, true_res);
    if (alg) alg->destroy(alg->self);

    /* Pure identity A = -2.5 I (negative c0, exact and shots > 0) */
    {
        const hyq_pauli id_term = {0x0, 0x0, -2.5};
        hyq_observable Aid;
        Aid.nterms = 1; Aid.terms = &id_term;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 3;
        alg = hyq_rtqkls_new(&Aid, &b, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
              eval_true_residual(be, 2, &Aid, &b, 3, 2, 0.25, &rep, &true_res) == 0 &&
              true_res <= 1e-12 && rep.error <= 1e-12,
              "A = -2.5 I exact: true_res %.3e, rep.error %.3e", true_res, rep.error);
        if (alg) alg->destroy(alg->self);

        o.shots_per_circuit = 30000;
        alg = hyq_rtqkls_new(&Aid, &b, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
              !(rep.flags & HYQ_FLAG_SYNTHETIC_SHOTS) && !(rep.flags & HYQ_FLAG_EXACT) &&
              eval_true_residual(be, 2, &Aid, &b, 3, 2, 0.25, &rep, &true_res) == 0 &&
              true_res <= 0.05,
              "A = -2.5 I shots: true_res %.3e, flags 0x%x", true_res, rep.flags);
        if (alg) alg->destroy(alg->self);
    }

    /* Zero operator A = 0: explicit 0.0 coeff and cancelling duplicate terms */
    {
        const hyq_pauli z_explicit = {0x0, 0x1, 0.0};
        const hyq_pauli z_cancel[2] = {{0x1, 0x0, 1.25}, {0x1, 0x0, -1.25}};
        hyq_observable Az;
        int pass;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 2;
        for (pass = 0; pass < 2; ++pass) {
            int rc;
            Az.nterms = (pass == 0) ? 1 : 2;
            Az.terms = (pass == 0) ? &z_explicit : z_cancel;
            alg = hyq_rtqkls_new(&Az, &b, &o);
            if (!alg) {
                PROBE(1, "A = 0 rejected at construct");
            } else {
                rc = hyq_run(alg, be, NULL, NULL);
                PROBE(rc == HYQ_E_NUMERIC && strlen(alg->error(alg->self)) > 0,
                      "A = 0 (pass %d) -> HYQ_E_NUMERIC (%d)", pass, rc);
                alg->destroy(alg->self);
            }
        }
    }

    /* Duplicate merge overflow (1e308 + 1e308 -> +Inf) and A^2 term explosion (7000^2 = 4.9e7 > 4e7) */
    {
        const hyq_pauli ov_dup[2] = {{0x0, 0x1, 1e308}, {0x0, 0x1, 1e308}};
        hyq_observable Aov;
        hyq_pauli *many = (hyq_pauli *)malloc(7000 * sizeof(hyq_pauli));
        hyq_circuit b14;
        size_t i;
        Aov.nterms = 2; Aov.terms = ov_dup;
        hyq_rtqkls_options_init(&o);
        alg = hyq_rtqkls_new(&Aov, &b, &o);
        PROBE(alg == NULL, "duplicate merge overflow (1e308 + 1e308) -> NULL");
        if (alg) alg->destroy(alg->self);

        if (many) {
            for (i = 0; i < 7000; ++i) { many[i].x = 0; many[i].z = (uint64_t)(i + 1); many[i].coeff = 1e-4; }
            memset(&b14, 0, sizeof(b14));
            b14.id = 99; b14.nqubits = 14; b14.nparams = 0; b14.nops = 0; b14.ops = NULL;
            Aov.nterms = 7000; Aov.terms = many;
            alg = hyq_rtqkls_new(&Aov, &b14, &o);
            PROBE(alg == NULL, "A^2 term explosion (7000^2 > 4e7) -> NULL");
            if (alg) alg->destroy(alg->self);
            free(many);
        }
    }
}

/* =========================================================================
   3. QWC Shot Sampling, Basis Tails, Trap #20, Flags & Random Control
   ========================================================================= */
static void probe_qwc_shots_and_faults(hyq_backend *be) {
    /* 3Q SPD with X, Y, Z terms (kappa ~ 2.6, fast 80k-shot gate + equal-K random control) */
    const hyq_pauli terms[5] = {
        {0x0, 0x0, 2.20},
        {0x0, 0x1, 0.45},
        {0x2, 0x0, 0.35},
        {0x4, 0x4, 0.25},
        {0x0, 0x6, 0.20}
    };
    hyq_op bops[5];
    hyq_circuit b;
    hyq_observable A;
    hyq_rtqkls_options o;
    hyq_alg *alg;
    const hyq_request *rq = NULL;

    bops[0] = mk_op(HYQ_RY, 0, -1, 0.8);
    bops[1] = mk_op(HYQ_RY, 1, -1, -1.2);
    bops[2] = mk_op(HYQ_RY, 2, -1, 0.5);
    bops[3] = mk_op(HYQ_CX, 0, 1, 0.0);
    bops[4] = mk_op(HYQ_RZ, 1, -1, 0.7);
    b.id = 31; b.nqubits = 3; b.nparams = 0; b.nops = 5; b.ops = bops;
    A.nterms = 5; A.terms = terms;

    hyq_rtqkls_options_init(&o);
    o.krylov_dim = 3;
    o.trotter_steps = 8;
    o.dt = 0.9;
    o.svd_reg_cutoff = 1e-3;
    o.shots_per_circuit = 80000;

    alg = hyq_rtqkls_new(&A, &b, &o);
    if (alg && alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq) {
        const uint64_t ab = 1ULL << 3;
        const size_t npair = 6, per = rq->nitems / npair, C = per / 2;
        size_t p, c, part, oi, ti;
        int layout_ok = (rq->nitems > 0 && rq->nitems % (2 * npair) == 0 && C >= 2);
        hyq_cost cost;
        hyq_report rep;
        double true_res = 99.0, ctl_res = 0.0;
        cpx_t psi[12][16];
        int d;

        for (p = 0; p < npair && layout_ok; ++p) {
            const hyq_circuit *body = rq->items[p * per].circuit;
            const double *th = rq->items[p * per].theta;
            for (c = 0; c < C; ++c) {
                for (part = 0; part < 2; ++part) {
                    const hyq_item *it = &rq->items[p * per + 2 * c + part];
                    const hyq_circuit *tl = it->tail;
                    if (it->circuit != body || it->theta != th || it->kind != HYQ_AVERAGES ||
                        it->fold != 1 || it->shots != 80000 || it->nobs != 3 || !tl || tl->id == 0) {
                        layout_ok = 0;
                    } else {
                        /* X_anc x I rides in clique 0 (coeff 1.0) and is 0.0 in cliques c > 0 */
                        const double exp_s_coeff = (c == 0) ? 1.0 : 0.0;
                        if (it->obs[0].nterms != 1 || it->obs[0].terms[0].z != ab ||
                            fabs(it->obs[0].terms[0].coeff - exp_s_coeff) > 1e-15) {
                            layout_ok = 0;
                        }
                        for (oi = 0; oi < 3; ++oi) {
                            for (ti = 0; ti < it->obs[oi].nterms; ++ti) {
                                if (it->obs[oi].terms[ti].x != 0 ||
                                    (it->obs[oi].terms[ti].z & ab) == 0) {
                                    layout_ok = 0;
                                }
                            }
                        }
                    }
                }
            }
        }
        PROBE(layout_ok, "QWC shot layout: fold=1, shared body, diagonal Z_anc*Z_supp, X_anc*I in clique 0");
        PROBE(hyq_run(alg, be, NULL, &cost) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
              !(rep.flags & HYQ_FLAG_SYNTHETIC_SHOTS) && !(rep.flags & HYQ_FLAG_EXACT) &&
              cost.shots == (uint64_t)rq->nitems * 80000ULL &&
              eval_true_residual(be, 3, &A, &b, 3, 8, 0.9, &rep, &true_res) == 0 &&
              true_res <= 0.03 && isfinite(rep.error) && rep.error >= 0.0,
              "QWC shot solve: true_res %.3e, rep.error %.3e, flags 0x%x", true_res, rep.error, rep.flags);

        if (build_krylov_basis(be, 3, &A, &b, 3, 8, 0.9, psi) == 0) {
            for (d = 0; d < 20; ++d) {
                cpx_t ctl[12][16], v[16];
                int k;
                size_t i;
                for (k = 0; k < 3; ++k) {
                    if (k == 0) memcpy(v, psi[0], 8 * sizeof(cpx_t));
                    else for (i = 0; i < 8; ++i) { v[i].re = prng_norm(); v[i].im = prng_norm(); }
                    apply_pauli_vec(3, terms, 5, v, ctl[k]);
                }
                ctl_res += ls_subspace_resid(ctl, 3, 8, psi[0]) / 20.0;
            }
            PROBE(ctl_res >= 5.0 * true_res,
                  "Honesty Rule #2 equal-K random control %.3e >= 5x * %.3e (%.1fx)",
                  ctl_res, true_res, ctl_res / true_res);
        }
    } else {
        PROBE(0, "QWC shot construct/next failed");
    }
    if (alg) alg->destroy(alg->self);

    /* Trap #20 (status < 0 with NULL payload), !mean, Inf/-Inf/NaN mean, and flags OR-ing */
    {
        hyq_result res[3];
        double mu[3][6];
        hyq_reply rp;
        hyq_report rep;
        size_t i, j;

        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 2; /* 3 pairs in exact full mode */
        for (i = 0; i < 3; ++i) for (j = 0; j < 6; ++j) mu[i][j] = 0.0;
        memset(res, 0, sizeof(res));
        for (i = 0; i < 3; ++i) { res[i].status = HYQ_OK; res[i].mean = mu[i]; }

        /* Trap #20: status < 0 with all payload pointers NULL */
        res[2].status = HYQ_E_CALIBRATION;
        res[2].mean = NULL;
        alg = hyq_rtqkls_new(&A, &b, &o);
        if (alg && alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq) {
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id; rp.nitems = rq->nitems; rp.results = res;
            PROBE(alg->feed(alg->self, &rp) == HYQ_E_CALIBRATION &&
                  alg->next(alg->self, &rq) == HYQ_E_CALIBRATION &&
                  alg->report(alg->self, &rep) == HYQ_E_CALIBRATION,
                  "Trap #20 status < 0 with NULL payload propagates sticky HYQ_E_CALIBRATION");
        } else PROBE(0, "Trap #20 setup");
        if (alg) alg->destroy(alg->self);

        /* status == HYQ_OK with NULL mean -> HYQ_E_BACKEND */
        res[2].status = HYQ_OK;
        res[2].mean = NULL;
        alg = hyq_rtqkls_new(&A, &b, &o);
        if (alg && alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq) {
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id; rp.nitems = rq->nitems; rp.results = res;
            PROBE(alg->feed(alg->self, &rp) == HYQ_E_BACKEND, "NULL mean -> HYQ_E_BACKEND");
        } else PROBE(0, "NULL mean setup");
        if (alg) alg->destroy(alg->self);

        /* +Inf and -Inf in mean -> HYQ_E_NUMERIC */
        res[2].mean = mu[2];
        mu[1][2] = INFINITY;
        alg = hyq_rtqkls_new(&A, &b, &o);
        if (alg && alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq) {
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id; rp.nitems = rq->nitems; rp.results = res;
            PROBE(alg->feed(alg->self, &rp) == HYQ_E_NUMERIC, "+Inf mean -> HYQ_E_NUMERIC");
        } else PROBE(0, "+Inf mean setup");
        if (alg) alg->destroy(alg->self);

        mu[1][2] = -INFINITY;
        alg = hyq_rtqkls_new(&A, &b, &o);
        if (alg && alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq) {
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id; rp.nitems = rq->nitems; rp.results = res;
            PROBE(alg->feed(alg->self, &rp) == HYQ_E_NUMERIC, "-Inf mean -> HYQ_E_NUMERIC");
        } else PROBE(0, "-Inf mean setup");
        if (alg) alg->destroy(alg->self);

        /* res->flags bitwise OR across items */
        mu[1][2] = 0.0;
        res[0].flags = HYQ_FLAG_NOISELESS;
        res[1].flags = HYQ_FLAG_MITIGATED;
        res[2].flags = HYQ_FLAG_ZNE_FALLBACK;
        alg = hyq_rtqkls_new(&A, &b, &o);
        if (alg && alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq) {
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id; rp.nitems = rq->nitems; rp.results = res;
            PROBE(alg->feed(alg->self, &rp) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
                  rep.flags == (HYQ_FLAG_NOISELESS | HYQ_FLAG_MITIGATED | HYQ_FLAG_ZNE_FALLBACK),
                  "report.flags bitwise OR (0x%x)", rep.flags);
        } else PROBE(0, "flags OR setup");
        if (alg) alg->destroy(alg->self);
    }
}

/* =========================================================================
   4. Jacobi, S-Whitening, Trap #30 Scales, NaN Residual, Indefinite & Cutoffs
   ========================================================================= */
static void probe_jacobi_whitening_and_scales(hyq_backend *be) {
    hyq_op h0 = mk_op(HYQ_H, 0, -1, 0.0);
    hyq_circuit b_plus, b_zero1, b_zero2;
    hyq_rtqkls_options o;
    hyq_alg *alg;
    hyq_report rep;
    double true_res = 99.0;

    b_plus.id = 41; b_plus.nqubits = 1; b_plus.nparams = 0; b_plus.nops = 1; b_plus.ops = &h0;
    b_zero1.id = 42; b_zero1.nqubits = 1; b_zero1.nparams = 0; b_zero1.nops = 0; b_zero1.ops = NULL;
    b_zero2.id = 43; b_zero2.nqubits = 2; b_zero2.nparams = 0; b_zero2.nops = 0; b_zero2.ops = NULL;

    /* Finding 1a (Trap #30): ||A|| = 1e-200 */
    {
        const hyq_pauli t_tiny[2] = {{0x0, 0x0, 2e-200}, {0x0, 0x1, 1e-200}};
        hyq_observable At;
        At.nterms = 2; At.terms = t_tiny;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 2; o.trotter_steps = 2; o.dt = 0.8e200; o.svd_reg_cutoff = 1e-6;
        alg = hyq_rtqkls_new(&At, &b_plus, &o);
        PROBE(alg != NULL && hyq_run(alg, be, NULL, NULL) == HYQ_OK &&
              alg->report(alg->self, &rep) == HYQ_OK &&
              eval_true_residual(be, 1, &At, &b_plus, 2, 2, 0.8e200, &rep, &true_res) == 0 &&
              true_res <= 1e-6 && fabs(rep.error - true_res) <= 1e-6,
              "Trap #30 scale ||A|| = 1e-200: alg=%p, true_res=%.3e", (void *)alg, true_res);
        if (alg) alg->destroy(alg->self);
    }

    /* Finding 1b (Trap #30): ||A|| = 1e200 */
    {
        const hyq_pauli t_huge[2] = {{0x0, 0x0, 2e200}, {0x0, 0x1, 1e200}};
        hyq_observable Ah;
        true_res = 99.0;
        Ah.nterms = 2; Ah.terms = t_huge;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 2; o.trotter_steps = 2; o.dt = 0.8e-200; o.svd_reg_cutoff = 1e-6;
        alg = hyq_rtqkls_new(&Ah, &b_plus, &o);
        PROBE(alg != NULL && hyq_run(alg, be, NULL, NULL) == HYQ_OK &&
              alg->report(alg->self, &rep) == HYQ_OK &&
              eval_true_residual(be, 1, &Ah, &b_plus, 2, 2, 0.8e-200, &rep, &true_res) == 0 &&
              true_res <= 1e-6 && fabs(rep.error - true_res) <= 1e-6,
              "Trap #30 scale ||A|| = 1e200: alg=%p, true_res=%.3e", (void *)alg, true_res);
        if (alg) alg->destroy(alg->self);
    }

    /* Finding 1c (Trap #30): ||A|| = 1e308 (all inputs, angles, and outputs are 53-bit normal doubles) */
    {
        const hyq_pauli t_max = {0x0, 0x1, 1e308};
        hyq_observable Am;
        true_res = 99.0;
        Am.nterms = 1; Am.terms = &t_max;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 2; o.trotter_steps = 1; o.dt = 3e-308; o.svd_reg_cutoff = 1e-6;
        alg = hyq_rtqkls_new(&Am, &b_plus, &o);
        PROBE(alg != NULL && hyq_run(alg, be, NULL, NULL) == HYQ_OK &&
              alg->report(alg->self, &rep) == HYQ_OK &&
              eval_true_residual(be, 1, &Am, &b_plus, 2, 1, 3e-308, &rep, &true_res) == 0 &&
              true_res <= 1e-10 && fabs(rep.error - true_res) <= 1e-10,
              "Trap #30 scale ||A|| = 1e308: alg=%p, true_res=%.3e", (void *)alg, true_res);
        if (alg) alg->destroy(alg->self);
    }

    /* Finding 1d (Trap #30): wide dynamic range 1e300 + 1e-300 */
    {
        const hyq_pauli t_wide[2] = {{0x0, 0x0, 1e300}, {0x0, 0x1, 1e-300}};
        hyq_observable Aw;
        true_res = 99.0;
        Aw.nterms = 2; Aw.terms = t_wide;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 1; o.trotter_steps = 1; o.dt = 1e-300; o.svd_reg_cutoff = 1e-6;
        alg = hyq_rtqkls_new(&Aw, &b_plus, &o);
        PROBE(alg != NULL && hyq_run(alg, be, NULL, NULL) == HYQ_OK &&
              alg->report(alg->self, &rep) == HYQ_OK &&
              eval_true_residual(be, 1, &Aw, &b_plus, 1, 1, 1e-300, &rep, &true_res) == 0 &&
              true_res <= 1e-12 && rep.error <= 1e-12,
              "Trap #30 scale 1e300 + 1e-300: alg=%p, true_res=%.3e", (void *)alg, true_res);
        if (alg) alg->destroy(alg->self);
    }

    /* Finding 2: fmax(0.0, NaN) == 0.0 swallowing (+Inf) - 2*(+Inf) + 1 = NaN in residual */
    {
        const hyq_pauli z0 = {0x0, 0x1, 1.0};
        hyq_observable Az;
        const hyq_request *rq = NULL;
        const double mu[6] = {1.0, 0.0, 1e160, 0.0, 0.0, 0.0};
        hyq_result res;
        hyq_reply rp;
        int rc = -99;
        Az.nterms = 1; Az.terms = &z0;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 1;
        alg = hyq_rtqkls_new(&Az, &b_zero1, &o);
        if (alg && alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq) {
            memset(&res, 0, sizeof(res));
            res.status = HYQ_OK; res.mean = mu;
            memset(&rp, 0, sizeof(rp));
            rp.request_id = rq->id; rp.nitems = 1; rp.results = &res;
            rc = alg->feed(alg->self, &rp);
        }
        PROBE(rc == HYQ_E_NUMERIC,
              "NaN/overflowing c^H M c - 2 Re(c^H h0) + 1 must return HYQ_E_NUMERIC, got %d", rc);
        if (alg) alg->destroy(alg->self);
    }

    /* Rank-deficient S: A = Z0 on eigenstate |0> with K = 4 (rank-1 overlap matrix S) */
    {
        const hyq_pauli z0 = {0x0, 0x1, 1.0};
        hyq_observable Az;
        true_res = 99.0;
        Az.nterms = 1; Az.terms = &z0;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 4; o.dt = 0.6;
        alg = hyq_rtqkls_new(&Az, &b_zero1, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
              eval_true_residual(be, 1, &Az, &b_zero1, 4, 2, 0.6, &rep, &true_res) == 0 &&
              true_res <= 1e-12 && rep.error <= 1e-12,
              "rank-1 overlap S (K=4 collinear eigenstates): true_res %.3e, rep.error %.3e", true_res, rep.error);
        if (alg) alg->destroy(alg->self);
    }

    /* Indefinite A = Z0 on |+> (<+|Z0|+> = 0): K = 1 gives c = 0, resid = 1.0; K = 2 gives |->, resid = 0 */
    {
        const hyq_pauli z0 = {0x0, 0x1, 1.0};
        hyq_observable Az;
        Az.nterms = 1; Az.terms = &z0;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 1;
        alg = hyq_rtqkls_new(&Az, &b_plus, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
              rep.nvalues == 2 && hypot(rep.values[0], rep.values[1]) <= 1e-12 &&
              fabs(rep.error - 1.0) <= 1e-12,
              "indefinite A=Z0 on |+> (K=1): c=(%.2e,%.2e), rep.error=%.6f",
              rep.values[0], rep.values[1], rep.error);
        if (alg) alg->destroy(alg->self);

        true_res = 99.0;
        o.krylov_dim = 2; o.dt = 0.5;
        alg = hyq_rtqkls_new(&Az, &b_plus, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
              eval_true_residual(be, 1, &Az, &b_plus, 2, 2, 0.5, &rep, &true_res) == 0 &&
              true_res <= 1e-12 && rep.error <= 1e-12,
              "indefinite A=Z0 on |+> (K=2): true_res %.3e, rep.error %.3e", true_res, rep.error);
        if (alg) alg->destroy(alg->self);
    }

    /* W^H M W == 0 (|b> = |00> in ker(Z0 - Z1)) -> HYQ_E_NUMERIC */
    {
        const hyq_pauli t_ker[2] = {{0x0, 0x1, 1.0}, {0x0, 0x2, -1.0}};
        hyq_observable Ak;
        Ak.nterms = 2; Ak.terms = t_ker;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 2;
        alg = hyq_rtqkls_new(&Ak, &b_zero2, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_E_NUMERIC,
              "|b> in ker(A) (W^H M W = 0) -> HYQ_E_NUMERIC");
        if (alg) alg->destroy(alg->self);
    }

    /* svd_reg_cutoff = 1.0 and > 1.0 -> no surviving S mode -> HYQ_E_NUMERIC */
    {
        const hyq_pauli t_spd[2] = {{0x0, 0x0, 2.0}, {0x0, 0x1, 0.5}};
        hyq_observable As;
        As.nterms = 2; As.terms = t_spd;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 2; o.svd_reg_cutoff = 1.0;
        alg = hyq_rtqkls_new(&As, &b_plus, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_E_NUMERIC, "svd_reg_cutoff = 1.0 -> HYQ_E_NUMERIC");
        if (alg) alg->destroy(alg->self);

        o.svd_reg_cutoff = 2.5;
        alg = hyq_rtqkls_new(&As, &b_plus, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_E_NUMERIC, "svd_reg_cutoff = 2.5 -> HYQ_E_NUMERIC");
        if (alg) alg->destroy(alg->self);
    }

    /* Finding 3: svd_reg_cutoff = 0.0 on well-conditioned S (kappa(S)=6.45) with kappa(A) = 3.33e6 */
    {
        const hyq_pauli t_kappa[2] = {
            {0x0, 0x0, 0.5 * (1.0 + 3e-7)},
            {0x0, 0x1, 0.5 * (1.0 - 3e-7)}
        };
        hyq_observable Ak;
        true_res = 99.0;
        Ak.nterms = 2; Ak.terms = t_kappa;
        hyq_rtqkls_options_init(&o);
        o.krylov_dim = 2; o.trotter_steps = 1; o.dt = 1.5; o.svd_reg_cutoff = 0.0;
        alg = hyq_rtqkls_new(&Ak, &b_plus, &o);
        PROBE(alg && hyq_run(alg, be, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
              eval_true_residual(be, 1, &Ak, &b_plus, 2, 1, 1.5, &rep, &true_res) == 0 &&
              true_res <= 0.02,
              "svd_reg_cutoff=0.0 on kappa(A)=3.3e6 must threshold W^H M W at 0, got true_res %.4f", true_res);
        if (alg) alg->destroy(alg->self);
    }
}

/* =========================================================================
   5. ABI & C99 Hygiene: Validations, n=62, Deep Copy, IDs, State Machine
   ========================================================================= */
static void probe_abi_and_hygiene(hyq_backend *be) {
    const hyq_pauli valid_t[2] = {{0x0, 0x0, 2.0}, {0x0, 0x1, 0.5}};
    hyq_op valid_op = mk_op(HYQ_RY, 0, -1, 0.7);
    hyq_observable A, Abad;
    hyq_circuit b, bbad;
    hyq_rtqkls_options o, obad;
    hyq_alg *alg;

    A.nterms = 2; A.terms = valid_t;
    b.id = 51; b.nqubits = 2; b.nparams = 0; b.nops = 1; b.ops = &valid_op;
    hyq_rtqkls_options_init(NULL); /* must not crash */
    hyq_rtqkls_options_init(&o);

    /* NULL & struct_size */
    PROBE(hyq_rtqkls_new(NULL, &b, &o) == NULL &&
          hyq_rtqkls_new(&A, NULL, &o) == NULL &&
          hyq_rtqkls_new(&A, &b, NULL) == NULL, "NULL top-level pointers");
    obad = o; obad.struct_size = 0;
    PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "struct_size = 0");
    obad = o; obad.struct_size = sizeof(o) - 1;
    PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "struct_size = sizeof - 1");
    obad = o; obad.struct_size = sizeof(o) + 8;
    PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "struct_size = sizeof + 8");

    /* nqubits bounds & nparams */
    bbad = b; bbad.nqubits = -1; PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "n = -1");
    bbad = b; bbad.nqubits = 0;  PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "n = 0");
    bbad = b; bbad.nqubits = 63; PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "n = 63");
    bbad = b; bbad.nqubits = 64; PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "n = 64");
    bbad = b; bbad.nparams = 1;  PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "nparams = 1");
    bbad = b; bbad.nparams = -1; PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "nparams = -1");
    bbad = b; bbad.nops = 1; bbad.ops = NULL; PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "nops > 0 && !ops");

    /* n = 62 max boundary: bit 61 valid, bit 62 rejected, 63-qubit request + synthetic feed + problem_size == 2^62 */
    {
        const hyq_pauli t62_ok[2] = {{0x0, 0x0, 2.0}, {0x0, 1ULL << 61, 0.5}};
        const hyq_pauli t62_bad = {0x0, 1ULL << 62, 0.5};
        hyq_op op62_ok = mk_op(HYQ_H, 61, -1, 0.0);
        hyq_op op62_bad = mk_op(HYQ_H, 62, -1, 0.0);
        hyq_observable A62;
        hyq_circuit b62;
        const hyq_request *rq = NULL;
        const double mu[6] = {1.0, 0.0, 0.0, 0.0, 0.25, 0.0};
        hyq_result res;
        hyq_reply rp;
        hyq_report rep;

        A62.nterms = 2; A62.terms = t62_ok;
        b62.id = 62; b62.nqubits = 62; b62.nparams = 0; b62.nops = 1; b62.ops = &op62_ok;
        obad = o; obad.krylov_dim = 1;
        alg = hyq_rtqkls_new(&A62, &b62, &obad);
        if (alg && alg->next(alg->self, &rq) == HYQ_NEED_DATA && rq &&
            rq->items[0].circuit->nqubits == 63 &&
            rq->items[0].obs[0].terms[0].x == (1ULL << 62)) {
            memset(&res, 0, sizeof(res)); res.status = HYQ_OK; res.mean = mu;
            memset(&rp, 0, sizeof(rp)); rp.request_id = rq->id; rp.nitems = 1; rp.results = &res;
            PROBE(alg->feed(alg->self, &rp) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
                  rep.problem_size == (1ULL << 62) && rep.quantum_size == (1ULL << 62),
                  "n = 62 (63Q ancilla=62) end-to-end solve & problem_size = 2^62");
        } else PROBE(0, "n = 62 construct/next");
        if (alg) alg->destroy(alg->self);

        A62.nterms = 1; A62.terms = &t62_bad;
        PROBE(hyq_rtqkls_new(&A62, &b62, &obad) == NULL, "n = 62 rejects bit 62 in A_pauli");
        A62.nterms = 2; A62.terms = t62_ok;
        b62.ops = &op62_bad;
        PROBE(hyq_rtqkls_new(&A62, &b62, &obad) == NULL, "n = 62 rejects qubit 62 in b_prep");
    }

    /* A_pauli and options validation */
    Abad.nterms = 0; Abad.terms = valid_t; PROBE(hyq_rtqkls_new(&Abad, &b, &o) == NULL, "nterms = 0");
    Abad.nterms = 1; Abad.terms = NULL;    PROBE(hyq_rtqkls_new(&Abad, &b, &o) == NULL, "terms = NULL");
    {
        hyq_pauli pt = {1ULL << 63, 0, 1.0};
        Abad.nterms = 1; Abad.terms = &pt;
        PROBE(hyq_rtqkls_new(&Abad, &b, &o) == NULL, "A_pauli bit 63");
        pt.x = 1; pt.coeff = -INFINITY;
        PROBE(hyq_rtqkls_new(&Abad, &b, &o) == NULL, "A_pauli -Inf coeff");
    }
    obad = o; obad.krylov_dim = -1;       PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "krylov_dim < 0");
    obad = o; obad.krylov_dim = 4097;     PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "krylov_dim > 4096");
    obad = o; obad.trotter_steps = -3;    PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "trotter_steps < 0");
    obad = o; obad.dt = -0.0;             PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "dt = -0.0");
    obad = o; obad.dt = -INFINITY;        PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "dt = -Inf");
    obad = o; obad.svd_reg_cutoff = INFINITY;  PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "cutoff = +Inf");
    obad = o; obad.svd_reg_cutoff = -INFINITY; PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "cutoff = -Inf");
    obad = o; obad.assume_toeplitz = -1;  PROBE(hyq_rtqkls_new(&A, &b, &obad) == NULL, "assume_toeplitz = -1");

    /* b_prep gate / param / qubit validation (1Q, 2Q, PRX, U3, PAULI_ROT) */
    {
        hyq_op op;
        bbad = b; bbad.ops = &op; bbad.nops = 1;
        op = mk_op(-1, 0, -1, 0.0);               PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "gate = -1");
        op = mk_op(18, 0, -1, 0.0);               PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "gate = 18");
        op = mk_op(HYQ_H, -1, -1, 0.0);           PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "q[0] = -1");
        op = mk_op(HYQ_H, 2, -1, 0.0);            PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "q[0] == n");
        op = mk_op(HYQ_CX, 0, -1, 0.0);           PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "2Q q[1] = -1");
        op = mk_op(HYQ_CX, 0, 2, 0.0);            PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "2Q q[1] == n");
        op = mk_op(HYQ_CX, 1, 1, 0.0);            PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "2Q q[1] == q[0]");
        op = mk_op(HYQ_PRX, 0, -1, 0.2); op.a[1].param = 0;
        PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "PRX a[1].param >= 0");
        op = mk_op(HYQ_U3, 0, -1, 0.2); op.a[2].param = 1;
        PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "U3 a[2].param >= 0");
        op = mk_op(HYQ_U3, 0, -1, 0.2); op.a[2].shift = NAN;
        PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "U3 a[2].shift = NaN");
        op = mk_op(HYQ_RY, 0, -1, 0.2); op.a[0].scale = INFINITY;
        PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "RY a[0].scale = Inf");
        op = mk_rot(0, 0, 0.3);
        PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "PAULI_ROT (x|z) == 0");
        op = mk_rot(0x4, 0, 0.3);
        PROBE(hyq_rtqkls_new(&A, &bbad, &o) == NULL, "PAULI_ROT bit >= n");
    }

    /* Deep copy: mutate and free caller's A_pauli, b_prep, and opts after hyq_rtqkls_new */
    {
        hyq_pauli *ht = (hyq_pauli *)malloc(2 * sizeof(hyq_pauli));
        hyq_op *ho = (hyq_op *)malloc(2 * sizeof(hyq_op));
        hyq_observable A1, A2;
        hyq_circuit b1, b2;
        hyq_rtqkls_options o1, o2;
        hyq_alg *a1, *a2;
        hyq_report r1, r2;

        if (ht && ho) {
            const hyq_pauli ref_t[2] = {{0x0, 0x0, 2.3}, {0x1, 0x2, -0.45}};
            hyq_op ref_o[2];
            ref_o[0] = mk_op(HYQ_RY, 0, -1, 0.75);
            ref_o[1] = mk_op(HYQ_CX, 0, 1, 0.0);
            memcpy(ht, ref_t, sizeof(ref_t));
            memcpy(ho, ref_o, sizeof(ref_o));
            A1.nterms = 2; A1.terms = ht;
            b1.id = 71; b1.nqubits = 2; b1.nparams = 0; b1.nops = 2; b1.ops = ho;
            hyq_rtqkls_options_init(&o1);
            o1.krylov_dim = 3; o1.shots_per_circuit = 5000; o1.seed = 42;
            o2 = o1;
            A2.nterms = 2; A2.terms = ref_t;
            b2 = b1; b2.ops = ref_o;

            a1 = hyq_rtqkls_new(&A1, &b1, &o1);
            /* Mutate and free caller buffers before running a1! */
            ht[0].coeff = NAN; ht[1].x = 999999ULL;
            ho[0].gate = 999; ho[1].q[0] = -77;
            free(ht); free(ho);
            A1.nterms = 0; A1.terms = NULL;
            b1.nqubits = 0; b1.ops = NULL;
            o1.krylov_dim = 0; o1.dt = -99.0; o1.shots_per_circuit = 0;

            a2 = hyq_rtqkls_new(&A2, &b2, &o2);
            PROBE(a1 && a2 && hyq_run(a1, be, NULL, NULL) == HYQ_OK &&
                  hyq_run(a2, be, NULL, NULL) == HYQ_OK &&
                  a1->report(a1->self, &r1) == HYQ_OK && a2->report(a2->self, &r2) == HYQ_OK &&
                  r1.nvalues == r2.nvalues &&
                  memcmp(r1.values, r2.values, r1.nvalues * sizeof(double)) == 0 &&
                  fabs(r1.error - r2.error) <= 0.0,
                  "deep copy: freeing & corrupting caller buffers after *_new leaves output bitwise equal");
            if (a1) a1->destroy(a1->self);
            if (a2) a2->destroy(a2->self);
        } else {
            free(ht); free(ho);
            PROBE(0, "deep copy malloc");
        }
    }

    /* Non-zero unique circuit/tail IDs + error(NULL) + destroy(NULL) + state-machine transitions */
    {
        hyq_rtqkls_options os;
        hyq_alg *a1;
        const hyq_request *rq1 = NULL, *rq2 = NULL;
        hyq_report rep;
        hyq_reply dummy_rp;
        size_t i, j;
        int ids_ok = 1;

        hyq_rtqkls_options_init(&os);
        os.krylov_dim = 3; os.shots_per_circuit = 100;
        a1 = hyq_rtqkls_new(&A, &b, &os);
        if (a1) {
#ifndef POLEMOS_SKIP_NULL_ERROR
            const char *enull = a1->error(NULL);
            PROBE(enull != NULL && strlen(enull) > 0, "error(NULL) returns non-empty string");
#endif
            a1->destroy(NULL); /* must be a safe no-op */
            PROBE(a1->next(NULL, &rq1) == HYQ_E_ARG && a1->next(a1->self, NULL) == HYQ_E_ARG &&
                  a1->feed(NULL, NULL) == HYQ_E_ARG &&
                  a1->report(NULL, &rep) == HYQ_E_ARG && a1->report(a1->self, NULL) == HYQ_E_ARG,
                  "NULL vtable arg checks");
            /* report() before next() fails non-fatally without breaking subsequent run */
            PROBE(a1->report(a1->self, &rep) == HYQ_E_ARG, "report() before solve -> HYQ_E_ARG");
            PROBE(a1->next(a1->self, &rq1) == HYQ_NEED_DATA && rq1 != NULL &&
                  a1->next(a1->self, &rq2) == HYQ_NEED_DATA && rq2 == rq1 &&
                  a1->report(a1->self, &rep) == HYQ_E_ARG,
                  "idempotent next() and report() while awaiting feed -> HYQ_E_ARG");
            for (i = 0; i < rq1->nitems; ++i) {
                if (rq1->items[i].circuit->id == 0 || rq1->items[i].tail->id == 0 ||
                    rq1->items[i].circuit->id == rq1->items[i].tail->id) {
                    ids_ok = 0;
                }
                for (j = i + 1; j < rq1->nitems; ++j) {
                    if (rq1->items[i].circuit != rq1->items[j].circuit &&
                        rq1->items[i].circuit->id == rq1->items[j].circuit->id) {
                        ids_ok = 0;
                    }
                    if (rq1->items[i].tail != rq1->items[j].tail &&
                        rq1->items[i].tail->id == rq1->items[j].tail->id) {
                        ids_ok = 0;
                    }
                }
            }
            PROBE(ids_ok, "all body and tail circuit IDs are non-zero and unique");
            PROBE(hyq_run(a1, be, NULL, NULL) == HYQ_OK &&
                  a1->next(a1->self, &rq2) == HYQ_DONE && rq2 == NULL &&
                  a1->report(a1->self, &rep) == HYQ_OK,
                  "post-solve next() == HYQ_DONE (*out == NULL) and report() == HYQ_OK");
            memset(&dummy_rp, 0, sizeof(dummy_rp));
            PROBE(a1->feed(a1->self, &dummy_rp) == HYQ_E_ARG,
                  "extra feed() after HYQ_DONE -> HYQ_E_ARG");
            a1->destroy(a1->self);
        } else {
            PROBE(0, "hygiene instance construct");
        }
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(17);
    if (!be) {
        printf("BROKEN: hyq_ref_statevector_new failed\n");
        printf("polemos rtqkls: 0 hold, 1 broken\n");
        return 1;
    }
    probe_semigroup_and_hadamard(be);
    probe_pauli_algebra_and_special_A(be);
    probe_qwc_shots_and_faults(be);
    probe_jacobi_whitening_and_scales(be);
    probe_abi_and_hygiene(be);
    be->destroy(be->self);
    printf("polemos rtqkls: %d hold, %d broken\n", g_hold, g_broken);
    return g_broken == 0 ? 0 : 1;
}
