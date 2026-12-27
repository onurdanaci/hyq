/* alg/tests/test_grad.c - r025b kill gate: exact PSR gradients / metrics, Trap #52 shift-rule guards, Rotosolve,
   variance propagation, QN-SPSA and cross-algorithm runs. Pure C99 on the reference statevector simulator. */
#include "hyq/grad.h"
#include "hyq/alg.h"
#include "hyq/ansatz.h"
#include "hyq/adaptive.h"
#include "hyq/excited.h"
#include "../src/grad_internal.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0, g_fail = 0;
/* RCHECK: CHECK that also prints passing results (audit regressions, so run records show the values) */
#define RCHECK(cond, ...) do { if (cond) { ++g_pass; printf("  ok   "); } else { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); } printf(__VA_ARGS__); printf("\n"); } while (0)
#define CHECK(cond, ...) do { if (cond) { ++g_pass; } else { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const double PI = 3.14159265358979323846;

/* ------------------------------------------------------------------ helpers */
static uint64_t rng_state = 0x1234ABCDULL;
static uint64_t rnext(void) {
    uint64_t x = (rng_state += 0x9E3779B97F4A7C15ULL);
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL; x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}
static double runif(void) { return (double)(rnext() >> 11) * (1.0 / 9007199254740992.0); }

/* <H>(theta) exactly: one AVERAGES item, shots 0 */
static double energy(hyq_backend *B, const hyq_circuit *c, const double *th, const hyq_observable *H) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.theta = th; it.kind = HYQ_AVERAGES; it.fold = 1; it.shots = 0; it.nobs = 1; it.obs = H;
    rq.id = 7; rq.nitems = 1; rq.items = &it;
    if (B->run(B->self, &rq, &rp) < 0 || !rp || rp->results[0].status < 0) return NAN;
    return rp->results[0].mean[0];
}

/* state vector (2 * 2^n doubles) into out */
static int state(hyq_backend *B, const hyq_circuit *c, const double *th, double *out) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.theta = th; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    rq.id = 9; rq.nitems = 1; rq.items = &it;
    if (B->run(B->self, &rq, &rp) < 0 || !rp || rp->results[0].status < 0 || !rp->results[0].state) return -1;
    memcpy(out, rp->results[0].state, 2 * ((size_t)1 << c->nqubits) * sizeof(double));
    return 0;
}

/* dense real symmetric H restricted to basis states with popcount == npart (npart < 0: all); min eigenvalues */
static void jacobi_eig(size_t n, double *a, double *w) {
    size_t p, q, k; int sweep;
    for (sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0, fro = 0.0;
        for (p = 0; p < n; ++p) for (q = 0; q < n; ++q) { fro += a[p * n + q] * a[p * n + q]; if (p != q) off += a[p * n + q] * a[p * n + q]; }
        if (!(off > 1e-30 * fro)) break;
        for (p = 0; p + 1 < n; ++p) for (q = p + 1; q < n; ++q) {
            double th, c, s; const double apq = a[p * n + q];
            if (!(fabs(apq) > 1e-300)) continue;
            th = 0.5 * atan2(2.0 * apq, a[q * n + q] - a[p * n + p]); c = cos(th); s = sin(th);
            for (k = 0; k < n; ++k) { const double x = a[k * n + p], y = a[k * n + q]; a[k * n + p] = c * x - s * y; a[k * n + q] = s * x + c * y; }
            for (k = 0; k < n; ++k) { const double x = a[p * n + k], y = a[q * n + k]; a[p * n + k] = c * x - s * y; a[q * n + k] = s * x + c * y; }
            a[p * n + q] = a[q * n + p] = 0.0;
        }
    }
    for (p = 0; p < n; ++p) w[p] = a[p * n + p];
    for (p = 1; p < n; ++p) { double t = w[p]; size_t j = p; while (j > 0 && w[j - 1] > t) { w[j] = w[j - 1]; --j; } w[j] = t; }
}
static int popc(uint64_t x) { int c = 0; while (x) { x &= x - 1; ++c; } return c; }
/* eigenvalues ascending into w (size = sector dimension returned); H must be real (even #Y per term) */
static size_t exact_eigs(const hyq_observable *H, int32_t n, int npart, double *w) {
    const size_t N = (size_t)1 << n;
    size_t *idx = (size_t *)malloc(N * sizeof(size_t)), *pos = (size_t *)malloc(N * sizeof(size_t)), d = 0, b, t, i;
    double *a;
    for (b = 0; b < N; ++b) { pos[b] = (size_t)-1; if (npart < 0 || popc(b) == npart) { pos[b] = d; idx[d++] = b; } }
    a = (double *)calloc(d * d, sizeof(double));
    for (t = 0; t < H->nterms; ++t) {
        const hyq_pauli *P = &H->terms[t];
        const int ny = popc(P->x & P->z) & 3;
        const double ph = (ny == 0) ? 1.0 : (ny == 2) ? -1.0 : 0.0;
        for (i = 0; i < d; ++i) {
            const size_t bb = idx[i], b2 = bb ^ (size_t)P->x;
            double v = P->coeff * ph * ((popc(bb & P->z) & 1) ? -1.0 : 1.0);
            if (pos[b2] == (size_t)-1) continue;
            a[pos[b2] * d + i] += v;
        }
    }
    jacobi_eig(d, a, w);
    free(a); free(idx); free(pos);
    return d;
}

/* random Pauli-sum H on n qubits */
static void rand_obs(int32_t n, size_t nt, hyq_pauli *t) {
    size_t k;
    for (k = 0; k < nt; ++k) {
        uint64_t x = 0, z = 0; int32_t q;
        do {
            x = z = 0;
            for (q = 0; q < n; ++q) { const uint64_t r = rnext() & 3; if (r == 1 || r == 3) x |= 1ULL << q; if (r == 2 || r == 3) z |= 1ULL << q; }
        } while ((x | z) == 0);
        t[k].x = x; t[k].z = z; t[k].coeff = 2.0 * runif() - 1.0;
    }
}

/* TFIM: -J sum Z_i Z_{i+1} - h sum X_i (open chain) */
static size_t tfim(int32_t n, double J, double h, hyq_pauli *t) {
    size_t k = 0; int32_t q;
    for (q = 0; q + 1 < n; ++q) { t[k].x = 0; t[k].z = (1ULL << q) | (1ULL << (q + 1)); t[k].coeff = -J; ++k; }
    for (q = 0; q < n; ++q) { t[k].x = 1ULL << q; t[k].z = 0; t[k].coeff = -h; ++k; }
    return k;
}
static size_t np_ham_zz(int32_t n, hyq_pauli *t, double zz);
static size_t np_ham(int32_t n, hyq_pauli *t) { return np_ham_zz(n, t, 0.5); }
/* number-conserving XXZ-like: sum (X X + Y Y) + 0.5 Z Z on the chain + local fields */
static size_t np_ham_zz(int32_t n, hyq_pauli *t, double zz) {
    size_t k = 0; int32_t q;
    for (q = 0; q + 1 < n; ++q) {
        const uint64_t m = (1ULL << q) | (1ULL << (q + 1));
        t[k].x = m; t[k].z = 0; t[k].coeff = -1.0 + 0.1 * q; ++k;
        t[k].x = m; t[k].z = m; t[k].coeff = -1.0 + 0.1 * q; ++k;
        if (zz != 0.0) { t[k].x = 0; t[k].z = m; t[k].coeff = zz; ++k; }
    }
    for (q = 0; q < n; ++q) { t[k].x = 0; t[k].z = 1ULL << q; t[k].coeff = 0.3 * (q % 3) - 0.2; ++k; }
    return k;
}

static double max_abs_diff(const double *a, const double *b, size_t n) {
    double m = 0.0; size_t i;
    for (i = 0; i < n; ++i) if (fabs(a[i] - b[i]) > m) m = fabs(a[i] - b[i]);
    return m;
}

static double run_alg_E(hyq_alg *a, hyq_backend *B, double *theta_out, size_t P) {
    hyq_report r;
    int rc;
    if (!a) return NAN;
    rc = hyq_run(a, B, NULL, NULL);
    if (rc < 0) { printf("  run failed %d: %s\n", rc, a->error(a->self)); a->destroy(a->self); return NAN; }
    if (a->report(a->self, &r) < 0 || r.nvalues < 1 + P) { a->destroy(a->self); return NAN; }
    if (theta_out) memcpy(theta_out, r.values + 1, P * sizeof(double));
    {
        const double E = r.values[0];
        a->destroy(a->self);
        return E;
    }
}

/* hyq_vqe borrows its optimizer: run, then destroy the optimizer (LSan) */
static double run_vqe_E(const hyq_circuit *c, const hyq_observable *H, hyq_opt *o, const hyq_vqe_options *vo,
                        hyq_backend *B, double *theta_out, size_t P) {
    double E;
    if (!o) return NAN;
    E = run_alg_E(hyq_vqe_new(c, H, o, vo), B, theta_out, P);
    o->destroy(o->self);
    return E;
}

/* Ridders-extrapolated central difference of E along theta_p (Numerical Recipes dfridr: h0, con 1.4, 10 tableau rows) */
static double ridders(hyq_backend *B, const hyq_circuit *c, const double *th, const hyq_observable *H, size_t p, double h0, double *err_out) {
    double a[10][10], tp[64], hh = h0, err = 1e300, ans = NAN;
    const double con = 1.4, con2 = con * con;
    size_t P = (size_t)c->nparams; int i, j;
    memcpy(tp, th, P * sizeof(double));
    tp[p] = th[p] + hh; a[0][0] = energy(B, c, tp, H); tp[p] = th[p] - hh; a[0][0] = (a[0][0] - energy(B, c, tp, H)) / (2.0 * hh);
    for (i = 1; i < 10; ++i) {
        double fac = con2;
        hh /= con;
        tp[p] = th[p] + hh; a[0][i] = energy(B, c, tp, H); tp[p] = th[p] - hh; a[0][i] = (a[0][i] - energy(B, c, tp, H)) / (2.0 * hh);
        for (j = 1; j <= i; ++j) {
            double e;
            a[j][i] = (a[j - 1][i] * fac - a[j - 1][i - 1]) / (fac - 1.0);
            fac *= con2;
            e = fmax(fabs(a[j][i] - a[j - 1][i]), fabs(a[j][i] - a[j - 1][i - 1]));
            if (e <= err) { err = e; ans = a[j][i]; }
        }
        if (fabs(a[i][i] - a[i - 1][i - 1]) >= 2.0 * err) break;
    }
    *err_out = err;
    return ans;
}

/* ------------------------------------------------------------------ circuits for gate 1 */
typedef struct { const char *name; hyq_owned_circuit *c; } named_c;

static hyq_owned_circuit *prx_circuit(void) { /* PRX + tied, scaled, shifted parameters + RZZ + PAULI_ROT */
    hyq_op ops[10]; hyq_circuit c; hyq_owned_circuit *o = NULL; int i, a;
    memset(ops, 0, sizeof(ops));
    for (i = 0; i < 10; ++i) for (a = 0; a < 3; ++a) ops[i].a[a].param = -1;
    ops[0].gate = HYQ_PRX; ops[0].q[0] = 0; ops[0].a[0].param = 0; ops[0].a[0].scale = 1.0; ops[0].a[1].param = 1; ops[0].a[1].scale = 1.0; ops[0].a[1].shift = 0.3;
    ops[1].gate = HYQ_PRX; ops[1].q[0] = 1; ops[1].a[0].param = 2; ops[1].a[0].scale = -2.0; ops[1].a[1].param = 0; ops[1].a[1].scale = 0.5;
    ops[2].gate = HYQ_CZ; ops[2].q[0] = 0; ops[2].q[1] = 1;
    ops[3].gate = HYQ_PRX; ops[3].q[0] = 2; ops[3].a[0].param = 3; ops[3].a[0].scale = 1.0; ops[3].a[1].shift = 0.7;
    ops[4].gate = HYQ_RZZ; ops[4].q[0] = 1; ops[4].q[1] = 2; ops[4].a[0].param = 1; ops[4].a[0].scale = 1.5;
    ops[5].gate = HYQ_PAULI_ROT; ops[5].q[0] = 0; ops[5].x = 5; ops[5].z = 4; ops[5].a[0].param = 2; ops[5].a[0].scale = 1.0;
    ops[6].gate = HYQ_U3; ops[6].q[0] = 1; ops[6].a[0].param = 3; ops[6].a[0].scale = 1.0; ops[6].a[1].param = 0; ops[6].a[1].scale = 1.0; ops[6].a[2].param = 2; ops[6].a[2].scale = 3.0;
    ops[7].gate = HYQ_CX; ops[7].q[0] = 2; ops[7].q[1] = 0;
    ops[8].gate = HYQ_PRX; ops[8].q[0] = 0; ops[8].a[0].param = 1; ops[8].a[0].scale = 1.0; ops[8].a[1].param = 3; ops[8].a[1].scale = -1.0;
    ops[9].gate = HYQ_H; ops[9].q[0] = 2;
    c.id = 1; c.nqubits = 3; c.nparams = 4; c.nops = 10; c.ops = ops;
    return hyq_owned_circuit_new(&c, &o) < 0 ? NULL : o;
}

static double g_qaoa_w[4] = { 1.0, 1.41421356237309505, 0.7, 1.04719755119659775 };
static hyq_pauli g_qaoa_t[4];
static hyq_observable qaoa_cost(void) { /* irrational-weighted ring cost on 4 qubits */
    hyq_observable H; int i;
    for (i = 0; i < 4; ++i) { g_qaoa_t[i].x = 0; g_qaoa_t[i].z = (1ULL << i) | (1ULL << ((i + 1) % 4)); g_qaoa_t[i].coeff = g_qaoa_w[i]; }
    H.nterms = 4; H.terms = g_qaoa_t;
    return H;
}

/* ================================================================== gate 1: exact PSR vs FD; metric */
static void gate1(void) {
    hyq_backend *B = hyq_ref_statevector_new(1);
    named_c cs[7];
    hyq_hea_options ho; hyq_uccsd_options uo; hyq_qaoa_ansatz_options qo;
    hyq_observable Hq = qaoa_cost();
    size_t k;
    int nc = 0;
    hyq_ansatz_ry_cz_new(4, 4, 0x5, &cs[nc].c); cs[nc++].name = "RY-CZ";
    hyq_hea_options_init(&ho); ho.layers = 2; ho.rot_kind = HYQ_ROT_U3; ho.entangler_gate = HYQ_CZ;
    hyq_ansatz_hea_new(3, &ho, &cs[nc].c); cs[nc++].name = "U3-HEA";
    cs[nc].c = prx_circuit(); cs[nc++].name = "PRX+tied";
    hyq_ansatz_np_fabric_new(4, HYQ_NP_QUBIT_GIVENS, 2, 0x3, &cs[nc].c); cs[nc++].name = "NP-Givens";
    hyq_ansatz_np_fabric_new(4, HYQ_NP_SPIN_ADAPTED_QNP, 2, 0x3, &cs[nc].c); cs[nc++].name = "NP-QNP";
    hyq_uccsd_options_init(&uo); uo.n_modes = 4; uo.n_alpha = 1; uo.n_beta = 1;
    hyq_ansatz_uccsd_new(&uo, &cs[nc].c); cs[nc++].name = "UCCSD";
    hyq_qaoa_ansatz_options_init(&qo); qo.depth_p = 2;
    hyq_ansatz_qaoa_new(4, &Hq, &qo, &cs[nc].c); cs[nc++].name = "QAOA(irr.)";
    for (k = 0; k < (size_t)nc; ++k) {
        const hyq_circuit *c;
        hyq_pauli t[32]; hyq_observable H;
        double th[64], g[64], gv[64], fd[64], rd[64], err, errR, l1 = 0.0, rerr = 0.0;
        hyq_grad_eval_info info;
        size_t P, U = 0, p, u;
        hyq_param_spectrum sp[64];
        int rc;
        if (!cs[k].c) { CHECK(0, "%s: builder failed", cs[k].name); continue; }
        c = hyq_owned_circuit_get(cs[k].c);
        P = (size_t)c->nparams;
        rand_obs(c->nqubits, 8, t); H.nterms = 8 + np_ham(c->nqubits, t + 8); H.terms = t; /* + number-conserving hoppings */
        for (p = 0; p < H.nterms; ++p) l1 += fabs(t[p].coeff);
        for (p = 0; p < P; ++p) th[p] = 2.0 * PI * runif() - PI;
        rc = hyq_eval_psr_gradient(c, &H, th, B, NULL, &info, g, gv);
        CHECK(rc == HYQ_OK, "%s: eval rc %d", cs[k].name, rc);
        for (p = 0; p < P; ++p) {
            const double h = 1e-7;
            double tp[64]; memcpy(tp, th, P * sizeof(double));
            tp[p] = th[p] + h; fd[p] = energy(B, c, tp, &H);
            tp[p] = th[p] - h; fd[p] = (fd[p] - energy(B, c, tp, &H)) / (2.0 * h);
            { double e1; rd[p] = ridders(B, c, th, &H, p, 0.2, &e1); if (e1 > rerr) rerr = e1; }
        }
        err = max_abs_diff(g, fd, P);
        errR = max_abs_diff(g, rd, P);
        hyq_inspect_param_spectrum(c, sp);
        for (p = 0; p < P; ++p) U += sp[p].n_occurrences;
        for (u = 0; u < P; ++u) CHECK(gv[u] == 0.0, "%s: exact grad_var %g", cs[k].name, gv[u]);
        printf("  gate1 %-10s P=%2lu U=%3lu items=%3lu max|psr-fd(1e-7)|=%.2e (roundoff bound 8 eps l1/h = %.1e) max|psr-ridders|=%.2e (est %.0e)\n",
               cs[k].name, (unsigned long)P, (unsigned long)U, (unsigned long)info.nitems, err, 8.0 * 2.22e-16 * l1 / 1e-7, errR, rerr);
        { double gm = 0.0; for (p = 0; p < P; ++p) if (fabs(g[p]) > gm) gm = fabs(g[p]);
          printf("        max|grad| = %.3e\n", gm); CHECK(gm > 1e-3, "%s: gradient is trivially small %.3e", cs[k].name, gm); }
        CHECK(err <= 8.0 * 2.22e-16 * l1 / 1e-7, "%s: PSR vs FD(1e-7) %.3e beyond the FD roundoff bound", cs[k].name, err);
        CHECK(errR < 1e-10, "%s: PSR vs Ridders FD %.3e", cs[k].name, errR);
        CHECK(info.nitems == 1 + 2 * U, "%s: one request of 1 + 2U items (%lu)", cs[k].name, (unsigned long)info.nitems);
        CHECK(fabs(info.value - energy(B, c, th, &H)) < 1e-13, "%s: value", cs[k].name);
        CHECK(info.flags & HYQ_FLAG_EXACT, "%s: exact flag", cs[k].name);
    }
    /* Fubini-Study: FULL vs state finite differences; DIAG / BLOCK_DIAG diagonals */
    {
        const hyq_circuit *c = hyq_owned_circuit_get(cs[2].c); /* PRX+tied: chain rule over tied occurrences */
        const size_t P = (size_t)c->nparams, N = (size_t)1 << c->nqubits;
        double th[8], gF[64], gD[64], gB[64], gref[64], *psi, *dpsi;
        hyq_grad_eval_options eo; hyq_grad_eval_info info;
        size_t i, j, q;
        int m;
        psi = (double *)malloc(2 * N * sizeof(double)); dpsi = (double *)malloc(P * 2 * N * sizeof(double));
        for (i = 0; i < P; ++i) th[i] = 2.0 * runif() - 1.0;
        state(B, c, th, psi);
        for (i = 0; i < P; ++i) { /* central FD of the state, h = 1e-5 */
            double tp[8], *a = (double *)malloc(2 * N * sizeof(double)), *b = (double *)malloc(2 * N * sizeof(double));
            memcpy(tp, th, sizeof(th)); tp[i] += 1e-5; state(B, c, tp, a);
            memcpy(tp, th, sizeof(th)); tp[i] -= 1e-5; state(B, c, tp, b);
            for (q = 0; q < 2 * N; ++q) dpsi[i * 2 * N + q] = (a[q] - b[q]) / 2e-5;
            free(a); free(b);
        }
        for (i = 0; i < P; ++i) for (j = 0; j < P; ++j) { /* Re<di|dj> - Re(<di|psi><psi|dj>) */
            double re = 0.0, ai_r = 0.0, ai_i = 0.0, aj_r = 0.0, aj_i = 0.0;
            for (q = 0; q < N; ++q) {
                const double xr = dpsi[i * 2 * N + 2 * q], xi = dpsi[i * 2 * N + 2 * q + 1];
                const double yr = dpsi[j * 2 * N + 2 * q], yi = dpsi[j * 2 * N + 2 * q + 1];
                const double pr = psi[2 * q], pi_ = psi[2 * q + 1];
                re += xr * yr + xi * yi;
                ai_r += xr * pr + xi * pi_; ai_i += xr * pi_ - xi * pr;   /* <di|psi> */
                aj_r += pr * yr + pi_ * yi; aj_i += pr * yi - pi_ * yr;   /* <psi|dj> */
            }
            gref[i * P + j] = re - (ai_r * aj_r - ai_i * aj_i);
        }
        hyq_grad_eval_options_init(&eo);
        for (m = 1; m <= 3; ++m) {
            int rc;
            double *dst = m == 1 ? gD : m == 2 ? gB : gF;
            eo.metric_kind = m;
            rc = hyq_eval_fubini_study(c, th, B, &eo, &info, dst);
            CHECK(rc == HYQ_OK, "metric %d rc %d", m, rc);
        }
        {
            double eF = max_abs_diff(gF, gref, P * P), eD = 0.0, eB = 0.0;
            for (i = 0; i < P; ++i) { if (fabs(gD[i * P + i] - gF[i * P + i]) > eD) eD = fabs(gD[i * P + i] - gF[i * P + i]); }
            printf("  gate1 metric PRX+tied: FULL vs state-FD %.2e (DIAG drops tied cross-occurrence terms: diag differs by %.2f)\n", eF, eD);
            CHECK(eF < 1e-8, "FULL metric vs state FD %.3e", eF);
            (void)eB;
        }
        free(psi); free(dpsi);
    }
    { /* BLOCK_DIAG: one RY layer on |0..0> then the second RY layer: block entries equal FULL entries within a layer */
        const hyq_circuit *c = hyq_owned_circuit_get(cs[0].c);
        const size_t P = (size_t)c->nparams;
        double th[64], gF[64 * 64], gB[64 * 64];
        hyq_grad_eval_options eo; hyq_grad_eval_info info;
        size_t i, j; double e = 0.0; int nz = 0;
        for (i = 0; i < P; ++i) th[i] = 2.0 * runif() - 1.0;
        hyq_grad_eval_options_init(&eo); eo.metric_kind = HYQ_GRAD_METRIC_FULL; hyq_eval_fubini_study(c, th, B, &eo, &info, gF);
        eo.metric_kind = HYQ_GRAD_METRIC_BLOCK_DIAG; hyq_eval_fubini_study(c, th, B, &eo, &info, gB);
        double gD[64 * 64], eD = 0.0;
        for (i = 0; i < P; ++i) for (j = 0; j < P; ++j) if (gB[i * P + j] != 0.0) { ++nz; if (fabs(gB[i * P + j] - gF[i * P + j]) > e) e = fabs(gB[i * P + j] - gF[i * P + j]); }
        eo.metric_kind = HYQ_GRAD_METRIC_DIAG; hyq_eval_fubini_study(c, th, B, &eo, &info, gD);
        for (i = 0; i < P; ++i) if (fabs(gD[i * P + i] - gF[i * P + i]) > eD) eD = fabs(gD[i * P + i] - gF[i * P + i]);
        printf("  gate1 metric RY-CZ (untied): BLOCK_DIAG %d nonzero entries match FULL to %.2e; DIAG diagonal %.2e\n", nz, e, eD);
        CHECK(e < 1e-12 && nz >= (int)P, "BLOCK_DIAG vs FULL %.3e", e);
        CHECK(eD < 1e-12, "DIAG vs FULL diagonal %.3e", eD);
    }
    for (k = 0; k < (size_t)nc; ++k) hyq_owned_circuit_destroy(cs[k].c);
    B->destroy(B->self);
}

/* ------------------------------------------------------------------ spy hyq_grad_opt: fixed x, records every tell */
typedef struct {
    hyq_grad_opt base;
    size_t P, asks, max_asks, n;
    double x[64], g[64], gv[64], v, vv, sg[64], sg2[64], sgv[64];
    int32_t nv, ng;
    int destroyed, outstanding;
} spy_t;
static int spy_ask(void *self, const double **x, int32_t *nv, int32_t *ng) {
    spy_t *s = (spy_t *)self;
    if (s->outstanding) return HYQ_E_ARG;
    if (s->asks >= s->max_asks) return HYQ_DONE;
    s->asks++; s->outstanding = 1;
    *x = s->x; *nv = s->nv; *ng = s->ng;
    return HYQ_NEED_DATA;
}
static int spy_tell(void *self, double v, double vv, const double *g, const double *gv) {
    spy_t *s = (spy_t *)self; size_t i;
    if (!s->outstanding) return HYQ_E_ARG;
    s->outstanding = 0; s->v = v; s->vv = vv; s->n++;
    if (g) for (i = 0; i < s->P; ++i) { s->g[i] = g[i]; s->gv[i] = gv ? gv[i] : 0.0; s->sg[i] += g[i]; s->sg2[i] += g[i] * g[i]; s->sgv[i] += s->gv[i]; }
    return HYQ_OK;
}
static int spy_best(void *self, double *x, double *f) { spy_t *s = (spy_t *)self; memcpy(x, s->x, s->P * sizeof(double)); *f = s->v; return HYQ_OK; }
static const char *spy_error(void *self) { (void)self; return "spy"; }
static void spy_destroy(void *self) { ((spy_t *)self)->destroyed++; }
static void spy_init(spy_t *s, size_t P, const double *x, int32_t nv, int32_t ng, size_t max_asks) {
    memset(s, 0, sizeof(*s));
    s->P = P; memcpy(s->x, x, P * sizeof(double)); s->nv = nv; s->ng = ng; s->max_asks = max_asks;
    s->base.abi = HYQ_ABI; s->base.self = s; s->base.ask = spy_ask; s->base.tell = spy_tell; s->base.best = spy_best;
    s->base.error = spy_error; s->base.destroy = spy_destroy;
}

/* drive one hyq_opt batch with exact energies; returns the batch size */
static size_t drive_once(hyq_opt *o, hyq_backend *B, const hyq_circuit *c, const hyq_observable *H, double var) {
    size_t n = 0, i; const double *pts = NULL; double vals[512], vars[512];
    if (o->ask(o->self, &n, &pts) != HYQ_NEED_DATA) return 0;
    for (i = 0; i < n; ++i) { vals[i] = energy(B, c, pts + i * (size_t)c->nparams, H); vars[i] = var; }
    if (o->tell(o->self, vals, var > 0.0 ? vars : NULL) < 0) return 0;
    return n;
}

/* ================================================================== gate 2: Trap #52 shift-rule guards, Rotosolve */
static void gate2(void) {
    hyq_backend *B = hyq_ref_statevector_new(2);
    hyq_observable Hq = qaoa_cost();
    hyq_qaoa_ansatz_options qo;
    hyq_owned_circuit *qc = NULL;
    hyq_param_spectrum sp[64];
    spy_t spy;
    double x0[64];
    size_t i;
    hyq_psr_opt_options po;
    /* (a) irrational QAOA: gamma incommensurate, beta = RX(2 beta) on 4 qubits => base 2, R = 4 */
    hyq_qaoa_ansatz_options_init(&qo); qo.depth_p = 2;
    hyq_ansatz_qaoa_new(4, &Hq, &qo, &qc);
    hyq_inspect_param_spectrum(hyq_owned_circuit_get(qc), sp);
    printf("  gate2 QAOA(irr.) spectrum: gamma0 comm=%d occ=%lu | beta0 comm=%d R=%d base=%g\n", sp[0].is_commensurate,
           (unsigned long)sp[0].n_occurrences, sp[2].is_commensurate, sp[2].fourier_degree, sp[2].base_scale);
    CHECK(!sp[0].is_commensurate && !sp[1].is_commensurate && sp[0].fourier_degree == 0, "gamma must be incommensurate");
    CHECK(sp[2].is_commensurate && sp[2].fourier_degree == 4 && sp[2].base_scale == 2.0, "beta spectrum");
    for (i = 0; i < 4; ++i) x0[i] = 0.3 + 0.1 * (double)i;
    spy_init(&spy, 4, x0, 1, 1, 1);
    hyq_psr_opt_options_init(&po); po.owns_inner = 1;
    CHECK(hyq_psr_opt_new(hyq_owned_circuit_get(qc), &spy.base, &po) == NULL, "STRICT must reject irrational QAOA (Trap #52)");
    CHECK(spy.destroyed == 0, "owns_inner: a rejected bridge never destroys inner (Carbon M1, as opt_ext.h) (%d)", spy.destroyed);
    CHECK(hyq_rotosolve_opt_new(hyq_owned_circuit_get(qc), x0, NULL) == NULL, "Rotosolve must reject irrational QAOA (Trap #52)");
    {   /* FALLBACK_FD: central differences on gamma, exact shifts on beta */
        hyq_opt *o; double gref[64]; hyq_grad_eval_info info; size_t n;
        spy_init(&spy, 4, x0, 1, 1, 1);
        hyq_psr_opt_options_init(&po); po.policy = HYQ_PSR_FALLBACK_FD; po.fd_step = 1e-5;
        o = hyq_psr_opt_new(hyq_owned_circuit_get(qc), &spy.base, &po);
        CHECK(o != NULL, "FALLBACK_FD accepts irrational QAOA");
        if (o) {
            n = drive_once(o, B, hyq_owned_circuit_get(qc), &Hq, 0.0);
            hyq_eval_psr_gradient(hyq_owned_circuit_get(qc), &Hq, x0, B, NULL, &info, gref, NULL);
            printf("  gate2 FALLBACK_FD batch %lu = 1 + 2*2 (FD gamma) + 2*2*4 (R=4 beta): |beta - untied| %.1e, |gamma - untied| %.1e\n",
                   (unsigned long)n, fmax(fabs(spy.g[2] - gref[2]), fabs(spy.g[3] - gref[3])), fmax(fabs(spy.g[0] - gref[0]), fabs(spy.g[1] - gref[1])));
            CHECK(n == 1 + 4 + 16, "fallback batch %lu", (unsigned long)n);
            CHECK(fabs(spy.g[2] - gref[2]) < 1e-12 && fabs(spy.g[3] - gref[3]) < 1e-12, "beta exact under fallback");
            CHECK(fabs(spy.g[0] - gref[0]) < 1e-8 && fabs(spy.g[1] - gref[1]) < 1e-8, "gamma FD under fallback");
            o->destroy(o->self);
        }
    }
    hyq_owned_circuit_destroy(qc);
    {   /* (b) Wierichs rule == untied PSR on commensurate circuits (Givens R=2, QNP R=8/4, UCCSD, integer QAOA) */
        hyq_owned_circuit *cs[4] = { NULL, NULL, NULL, NULL };
        const char *nm[4] = { "NP-Givens", "NP-QNP", "UCCSD", "QAOA(int)" };
        hyq_uccsd_options uo; hyq_pauli t[32], ti[4]; hyq_observable H, Hi; int k;
        static const double wi[4] = { 1.0, 2.0, 1.0, 3.0 };
        hyq_ansatz_np_fabric_new(4, HYQ_NP_QUBIT_GIVENS, 2, 0x3, &cs[0]);
        hyq_ansatz_np_fabric_new(4, HYQ_NP_SPIN_ADAPTED_QNP, 2, 0x3, &cs[1]);
        hyq_uccsd_options_init(&uo); uo.n_modes = 4; uo.n_alpha = 1; uo.n_beta = 1; hyq_ansatz_uccsd_new(&uo, &cs[2]);
        for (k = 0; k < 4; ++k) { ti[k] = g_qaoa_t[k]; ti[k].coeff = wi[k]; }
        Hi.nterms = 4; Hi.terms = ti;
        hyq_ansatz_qaoa_new(4, &Hi, &qo, &cs[3]);
        for (k = 0; k < 4; ++k) {
            const hyq_circuit *c = hyq_owned_circuit_get(cs[k]);
            const size_t P = (size_t)c->nparams;
            hyq_opt *o; double gref[64]; hyq_grad_eval_info info; size_t n, p; int32_t Rmax = 0;
            rand_obs(c->nqubits, 6, t); H.nterms = 6 + np_ham(c->nqubits, t + 6); H.terms = t;
            for (p = 0; p < P; ++p) x0[p] = 2.0 * runif() - 1.0;
            hyq_inspect_param_spectrum(c, sp);
            for (p = 0; p < P; ++p) if (sp[p].fourier_degree > Rmax) Rmax = sp[p].fourier_degree;
            spy_init(&spy, P, x0, 1, 1, 1);
            o = hyq_psr_opt_new(c, &spy.base, NULL);
            CHECK(o != NULL, "%s: STRICT accepts commensurate", nm[k]);
            if (!o) continue;
            n = drive_once(o, B, c, &H, 0.0);
            hyq_eval_psr_gradient(c, &H, x0, B, NULL, &info, gref, NULL);
            printf("  gate2 Wierichs %-9s P=%lu R_max=%d batch=%3lu |grad - untied PSR| = %.2e (R_0=%d base_0=%g)\n", nm[k], (unsigned long)P,
                   Rmax, (unsigned long)n, max_abs_diff(spy.g, gref, P), sp[0].fourier_degree, sp[0].base_scale);
            CHECK(max_abs_diff(spy.g, gref, P) < 1e-12, "%s: Wierichs vs untied %.3e", nm[k], max_abs_diff(spy.g, gref, P));
            CHECK(fabs(spy.v - info.value) < 1e-13, "%s: value", nm[k]);
            if (k == 0) CHECK(Rmax == 2 && sp[0].base_scale == 0.5, "Givens: R = 2 at base 0.5");
            o->destroy(o->self);
            CHECK(spy.destroyed == 0, "owns_inner 0 keeps inner");
        }
        for (k = 0; k < 4; ++k) hyq_owned_circuit_destroy(cs[k]);
    }
    {   /* (c) solve: Rotosolve on RY-CZ (R=1, TFIM 3Q) and Givens (R=2, number-conserving 4Q sector N=2) */
        hyq_owned_circuit *c1 = NULL, *c2 = NULL;
        hyq_pauli t1[16], t2[32]; hyq_observable H1, H2; double w[256], th[64], E, Eg;
        hyq_rotosolve_options ro; hyq_vqe_options vo;
        size_t P, p;
        H1.nterms = tfim(3, 1.0, 0.7, t1); H1.terms = t1;
        H2.nterms = np_ham_zz(4, t2, 0.0); H2.terms = t2; /* free fermions: the Givens fabric reaches Slater determinants only */
        hyq_ansatz_ry_cz_new(3, 0, 0, &c1);
        hyq_ansatz_np_fabric_new(4, HYQ_NP_QUBIT_GIVENS, 3, 0x5, &c2);
        hyq_vqe_options_init(&vo);
        hyq_rotosolve_options_init(&ro); ro.max_sweeps = 400; ro.max_evals = 100000;
        P = (size_t)hyq_owned_circuit_get(c1)->nparams;
        for (p = 0; p < P; ++p) x0[p] = 0.5 * runif();
        exact_eigs(&H1, 3, -1, w); Eg = w[0];
        E = run_vqe_E(hyq_owned_circuit_get(c1), &H1, hyq_rotosolve_opt_new(hyq_owned_circuit_get(c1), x0, &ro), &vo, B, th, P);
        printf("  gate2 Rotosolve RY-CZ (R=1) TFIM-3: E - E0 = %.2e\n", E - Eg);
        CHECK(fabs(E - Eg) < 1e-8, "Rotosolve RY-CZ %.3e", E - Eg);
        P = (size_t)hyq_owned_circuit_get(c2)->nparams;
        for (p = 0; p < P; ++p) x0[p] = 0.5 * runif();
        exact_eigs(&H2, 4, 2, w); Eg = w[0];
        E = run_vqe_E(hyq_owned_circuit_get(c2), &H2, hyq_rotosolve_opt_new(hyq_owned_circuit_get(c2), x0, &ro), &vo, B, th, P);
        printf("  gate2 Rotosolve Givens (R=2) N=2 sector: E - E0 = %.2e\n", E - Eg);
        CHECK(fabs(E - Eg) < 1e-8, "Rotosolve Givens %.3e", E - Eg);
        {
            hyq_lbfgs_options lo; hyq_psr_opt_options pp;
            hyq_lbfgs_options_init(&lo); lo.max_iters = 500;
            hyq_psr_opt_options_init(&pp); pp.owns_inner = 1;
            E = run_vqe_E(hyq_owned_circuit_get(c2), &H2,
                          hyq_psr_opt_new(hyq_owned_circuit_get(c2), hyq_lbfgs_new(P, x0, &lo), &pp), &vo, B, th, P);
            printf("  gate2 PSR(Wierichs R=2)+L-BFGS Givens: E - E0 = %.2e\n", E - Eg);
            CHECK(fabs(E - Eg) < 1e-8, "PSR L-BFGS Givens %.3e", E - Eg);
        }
        hyq_owned_circuit_destroy(c1); hyq_owned_circuit_destroy(c2);
    }
    {   /* (d) dead parameters stay stationary; (e) noisy Rotosolve never reuses a stale E0 */
        hyq_op ops[7]; hyq_circuit c; hyq_owned_circuit *oc = NULL; hyq_pauli t[4]; hyq_observable H;
        hyq_opt *o; double xb[8], fb; size_t n, k; int a, ok3 = 1, ok2 = 1;
        memset(ops, 0, sizeof(ops));
        for (k = 0; k < 7; ++k) for (a = 0; a < 3; ++a) ops[k].a[a].param = -1;
        ops[0].gate = HYQ_RZ; ops[0].q[0] = 0; ops[0].a[0].param = 0; ops[0].a[0].scale = 1.0;   /* dead on |0>: R = 3 with ... */
        ops[1].gate = HYQ_RZ; ops[1].q[0] = 0; ops[1].a[0].param = 0; ops[1].a[0].scale = 2.0;   /* ... the tied 2x occurrence */
        ops[2].gate = HYQ_RY; ops[2].q[0] = 0; ops[2].a[0].param = 1; ops[2].a[0].scale = 1.0;
        ops[3].gate = HYQ_RY; ops[3].q[0] = 1; ops[3].a[0].param = 2; ops[3].a[0].scale = 1.0;
        ops[4].gate = HYQ_CZ; ops[4].q[0] = 0; ops[4].q[1] = 1;
        ops[5].gate = HYQ_RY; ops[5].q[0] = 0; ops[5].a[0].param = 3; ops[5].a[0].scale = 1.0;
        ops[6].gate = HYQ_RY; ops[6].q[0] = 1; ops[6].a[0].param = 4; ops[6].a[0].scale = 1.0;
        c.id = 1; c.nqubits = 2; c.nparams = 5; c.nops = 7; c.ops = ops;
        hyq_owned_circuit_new(&c, &oc);
        t[0].x = 0; t[0].z = 3; t[0].coeff = 1.0; t[1].x = 1; t[1].z = 0; t[1].coeff = 0.6; t[2].x = 2; t[2].z = 0; t[2].coeff = -0.4; t[3].x = 3; t[3].z = 0; t[3].coeff = 0.25;
        H.nterms = 4; H.terms = t;
        for (k = 0; k < 5; ++k) x0[k] = 0.37 + 0.11 * (double)k;
        o = hyq_rotosolve_opt_new(hyq_owned_circuit_get(oc), x0, NULL);
        CHECK(o != NULL, "rotosolve on dead circuit");
        if (o) {
            hyq_inspect_param_spectrum(hyq_owned_circuit_get(oc), sp);
            for (k = 0; k < 40; ++k) {
                n = drive_once(o, B, hyq_owned_circuit_get(oc), &H, 0.0);
                if (k == 0) CHECK(n == 7, "first dead step (R=3): 2R+1 = 7 fresh points (%lu)", (unsigned long)n);
                else if (k % 5 == 0) ok2 &= (n == 6); else ok2 &= (n == 2);
            }
            o->best(o->self, xb, &fb);
            printf("  gate2 dead R=%d parameter: x0 %.17g -> %.17g; exact batches reuse E0 (2R / 2 points): %d\n", sp[0].fourier_degree, x0[0], xb[0], ok2);
            CHECK(xb[0] == x0[0], "dead parameter moved: %.17g", xb[0] - x0[0]);
            CHECK(ok2, "noiseless Rotosolve reuses the exact E0");
            o->destroy(o->self);
        }
        o = hyq_rotosolve_opt_new(hyq_owned_circuit_get(oc), x0, NULL);
        if (o) {
            for (k = 0; k < 40; ++k) {
                n = drive_once(o, B, hyq_owned_circuit_get(oc), &H, 1e-4);
                ok3 &= (k % 5 == 0) ? (n == 7) : (n == 3);
            }
            printf("  gate2 noisy Rotosolve: every batch re-measures E0 (2R+1 / 3 fresh points): %d\n", ok3);
            CHECK(ok3, "noisy Rotosolve reused a stale E0 (Trap #52d)");
            o->destroy(o->self);
        }
        hyq_owned_circuit_destroy(oc);
    }
    B->destroy(B->self);
}

/* ================================================================== gate 3: variance propagation */
static void gate3(void) {
    hyq_owned_circuit *c1 = NULL, *c2 = NULL;
    hyq_pauli t[32]; hyq_observable H;
    const int S = 200;
    double th[64];
    size_t P, p;
    int sd;
    double lo = 1e9, hi = 0.0;
    hyq_ansatz_ry_cz_new(3, 2, 0, &c1);
    H.nterms = tfim(3, 1.0, 0.8, t); H.terms = t;
    t[H.nterms].x = 3; t[H.nterms].z = 3; t[H.nterms].coeff = 0.4; H.nterms++; /* Y0 Y1 */
    P = (size_t)hyq_owned_circuit_get(c1)->nparams;
    for (p = 0; p < P; ++p) th[p] = 2.0 * runif() - 1.0;
    {
        double sg[64] = { 0 }, sg2[64] = { 0 }, sgv[64] = { 0 };
        hyq_grad_eval_options eo; hyq_grad_eval_info info;
        hyq_grad_eval_options_init(&eo); eo.shots_per_group = 4096;
        for (sd = 0; sd < S; ++sd) {
            hyq_backend *B = hyq_ref_statevector_new(1000 + (uint64_t)sd);
            double g[64], gv[64];
            int rc = hyq_eval_psr_gradient(hyq_owned_circuit_get(c1), &H, th, B, &eo, &info, g, gv);
            if (rc < 0) { CHECK(0, "sampled eval rc %d", rc); B->destroy(B->self); break; }
            for (p = 0; p < P; ++p) { sg[p] += g[p]; sg2[p] += g[p] * g[p]; sgv[p] += gv[p]; }
            B->destroy(B->self);
        }
        for (p = 0; p < P; ++p) {
            const double m = sg[p] / S, ev = (sg2[p] - S * m * m) / (S - 1), r = (sgv[p] / S) / ev;
            if (r < lo) lo = r;
            if (r > hi) hi = r;
        }
        printf("  gate3 untied PSR, 4096 shots/group, %d seeds, P=%lu: predicted/empirical Var ratio in [%.3f, %.3f]\n", S, (unsigned long)P, lo, hi);
        CHECK(lo >= 0.75 && hi <= 1.30, "untied grad_var ratio [%.3f, %.3f]", lo, hi);
    }
    {   /* Wierichs R=2 bridge through hyq_vqe with sampled energies */
        spy_t spy; hyq_vqe_options vo; hyq_pauli t2[32]; hyq_observable H2;
        hyq_backend *B = hyq_ref_statevector_new(77);
        hyq_alg *a;
        hyq_opt *bo;
        hyq_ansatz_np_fabric_new(4, HYQ_NP_QUBIT_GIVENS, 1, 0x5, &c2);
        H2.nterms = np_ham(4, t2); H2.terms = t2;
        P = (size_t)hyq_owned_circuit_get(c2)->nparams;
        for (p = 0; p < P; ++p) th[p] = 2.0 * runif() - 1.0;
        spy_init(&spy, P, th, 1, 1, (size_t)S);
        hyq_vqe_options_init(&vo); vo.shots_per_group = 4096; vo.seed = 5;
        bo = hyq_psr_opt_new(hyq_owned_circuit_get(c2), &spy.base, NULL);
        a = bo ? hyq_vqe_new(hyq_owned_circuit_get(c2), &H2, bo, &vo) : NULL;
        lo = 1e9; hi = 0.0;
        if (a) {
            hyq_opt *op = NULL;
            int rc = hyq_run(a, B, NULL, NULL);
            CHECK(rc >= 0, "sampled VQE run %d", rc);
            for (p = 0; p < P; ++p) {
                const double m = spy.sg[p] / (double)spy.n, ev = (spy.sg2[p] - (double)spy.n * m * m) / (double)(spy.n - 1), r = (spy.sgv[p] / (double)spy.n) / ev;
                if (r < lo) lo = r;
                if (r > hi) hi = r;
            }
            printf("  gate3 Wierichs R=2 via hyq_vqe, 4096 shots, %lu tells, P=%lu: ratio in [%.3f, %.3f]\n", (unsigned long)spy.n, (unsigned long)P, lo, hi);
            CHECK(spy.n == (size_t)S && lo >= 0.75 && hi <= 1.30, "Wierichs grad_var ratio [%.3f, %.3f]", lo, hi);
            a->destroy(a->self);
            (void)op;
        } else CHECK(0, "sampled VQE construction");
        if (bo) bo->destroy(bo->self);
        B->destroy(B->self);
    }
    hyq_owned_circuit_destroy(c1); hyq_owned_circuit_destroy(c2);
}

/* ================================================================== gate 4: QN-SPSA vs equal-circuit 1-SPSA; VQD */
static int cmp_d(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static double median5(double *v) { qsort(v, 5, sizeof(double), cmp_d); return v[2]; }

static void gate4_case(const char *name, const hyq_circuit *c, const hyq_observable *H, double E0, double qa, double qlam,
                       double spsa_tuned_a, size_t steps, int median_target) {
    hyq_backend *B = hyq_ref_statevector_new(3);
    const size_t P = (size_t)c->nparams;
    double eq[5], es[5], et[5], er[5], x0[128], best = 1e300, mq, ms, mt, mr;
    size_t p, nst = 0;
    int seed;
    for (seed = 0; seed < 5; ++seed) {
        hyq_qnspsa_options qo; hyq_spsa_options so; hyq_vqe_options vo; hyq_alg *a;
        const double *tr = NULL;
        rng_state = 100 + (uint64_t)seed;
        for (p = 0; p < P; ++p) x0[p] = 0.2 * (2.0 * runif() - 1.0);
        er[seed] = energy(B, c, x0, H) - E0; /* Trap #2: untrained control at the same start */
        hyq_qnspsa_options_init(&qo); qo.max_steps = steps; qo.a = qa; qo.c = 0.1; qo.alpha = 0.3; qo.gamma = 0.1;
        qo.metric_c = 0.01; qo.reg_lambda = qlam; qo.seed = 7 + (uint64_t)seed;
        a = hyq_qnspsa_new(c, H, x0, &qo);
        if (a && hyq_run(a, B, NULL, NULL) >= 0) {
            hyq_report r;
            a->report(a->self, &r);
            eq[seed] = r.values[0] - E0;
            hyq_qnspsa_trajectory(a, &nst, &tr);
            CHECK(r.converged == 1 && nst == steps, "%s: QN-SPSA trajectory %lu", name, (unsigned long)nst);
            a->destroy(a->self);
        } else { eq[seed] = NAN; if (a) a->destroy(a->self); }
        hyq_vqe_options_init(&vo);
        hyq_spsa_options_init(&so); so.max_evals = 6 * steps; so.seed = 7 + (uint64_t)seed;   /* library-default gains */
        es[seed] = run_vqe_E(c, H, hyq_spsa_new(P, x0, &so), &vo, B, NULL, P) - E0;
        hyq_spsa_options_init(&so); so.max_evals = 6 * steps; so.seed = 7 + (uint64_t)seed; so.a = spsa_tuned_a; /* grid-tuned a */
        et[seed] = run_vqe_E(c, H, hyq_spsa_new(P, x0, &so), &vo, B, NULL, P) - E0;
        if (eq[seed] < best) best = eq[seed];
        printf("  gate4 %-12s seed %d: untrained %.3e  QN-SPSA %.3e  1-SPSA default a %.3e  1-SPSA tuned a=%.1f %.3e\n", name, seed,
               er[seed], eq[seed], es[seed], spsa_tuned_a, et[seed]);
    }
    mq = median5(eq); ms = median5(es); mt = median5(et); mr = median5(er);
    printf("  gate4 %-12s P=%lu, %lu steps x 6 circuits (= %lu 1-SPSA evals): median QN-SPSA %.3e | default 1-SPSA %.3e (%.1fx) | "
           "tuned 1-SPSA %.3e (%.2fx, not gated) | untrained %.3e (%.0fx) | best QN-SPSA %.3e\n",
           name, (unsigned long)P, (unsigned long)steps, (unsigned long)(6 * steps), mq, ms, ms / mq, mt, mt / mq, mr, mr / mq, best);
    CHECK(mq < ms, "%s: QN-SPSA median %.3e must beat equal-circuit default 1-SPSA %.3e", name, mq, ms);
    CHECK(mr / mq > 10.0, "%s: QN-SPSA vs untrained control %.1fx", name, mr / mq);
    CHECK(best < 5e-3, "%s: best QN-SPSA %.3e", name, best);
    if (median_target) CHECK(mq < 5e-3, "%s: median QN-SPSA %.3e", name, mq);
    B->destroy(B->self);
}

static void gate4(void) {
    hyq_owned_circuit *c0 = NULL, *c1 = NULL;
    hyq_pauli t0[32], t1[64]; hyq_observable H0, H1; double w[256];
    H0.nterms = tfim(6, 1.0, 1.0, t0); H0.terms = t0;
    H1.nterms = np_ham_zz(8, t1, 0.0); H1.terms = t1;
    hyq_ansatz_ry_cz_new(6, 16, 0, &c0);
    hyq_ansatz_np_fabric_new(8, HYQ_NP_QUBIT_GIVENS, 3, 0x55, &c1);
    {   /* QN-SPSA metric estimator is unbiased: frozen theta (a ~ 0), gbar_K -> FULL Fubini-Study metric */
        hyq_backend *B = hyq_ref_statevector_new(8);
        hyq_owned_circuit *cm = NULL; const hyq_circuit *c; hyq_qnspsa_options qo; hyq_alg *a;
        hyq_grad_eval_options eo; hyq_grad_eval_info info;
        double th[16], gF[256], err = 0.0, gmax = 0.0; const double *gb = NULL; size_t P, i, np = 0;
        const size_t K = 16000;
        hyq_ansatz_ry_cz_new(3, 2, 0, &cm); c = hyq_owned_circuit_get(cm); P = (size_t)c->nparams;
        for (i = 0; i < P; ++i) th[i] = 2.0 * runif() - 1.0;
        hyq_qnspsa_options_init(&qo); qo.max_steps = K; qo.a = 1e-300; qo.alpha = 0.0; qo.metric_c = 1e-3; qo.seed = 21;
        {
            hyq_pauli t3[8]; hyq_observable H3; H3.nterms = tfim(3, 1.0, 0.5, t3); H3.terms = t3;
            a = hyq_qnspsa_new(c, &H3, th, &qo);
            CHECK(a && hyq_run(a, B, NULL, NULL) >= 0, "frozen QN-SPSA run");
            hyq_grad_eval_options_init(&eo); eo.metric_kind = HYQ_GRAD_METRIC_FULL;
            hyq_eval_fubini_study(c, th, B, &eo, &info, gF);
            CHECK(hyq__qnspsa_metric(a, &np, &gb) == HYQ_OK && np == P, "metric hook");
            {
                double fro = 0.0, sig;
                for (i = 0; i < P * P; ++i) {
                    const double ref = ((double)K * gF[i] + ((i % (P + 1)) == 0 ? 1.0 : 0.0)) / ((double)K + 1.0); /* gbar_0 = I weight */
                    if (fabs(gb[i] - ref) > err) err = fabs(gb[i] - ref);
                    if (fabs(gF[i]) > gmax) gmax = fabs(gF[i]);
                    fro += gF[i] * gF[i];
                }
                sig = sqrt(fro / (double)K); /* per-entry std of the mean: Var(D1^T g D2) = ||g||_F^2 */
                printf("  gate4 QN-SPSA metric estimator, theta frozen, K=%lu draws, P=%lu: max |gbar - g_FS| = %.3e = %.2f sigma "
                       "(sigma = ||g||_F / sqrt K = %.2e, max |g_FS| = %.3f)\n", (unsigned long)K, (unsigned long)P, err, err / sig, sig, gmax);
                CHECK(err < 5.0 * sig, "QN-SPSA metric estimator %.3e > 5 sigma", err);
            }
            a->destroy(a->self);
        }
        hyq_owned_circuit_destroy(cm);
        B->destroy(B->self);
    }
    exact_eigs(&H0, 6, -1, w);
    gate4_case("TFIM-6 RY-CZ", hyq_owned_circuit_get(c0), &H0, w[0], 0.2, 1.0, 3.2, 5000, 0);
    exact_eigs(&H1, 8, 4, w);
    gate4_case("NP-8 Givens", hyq_owned_circuit_get(c1), &H1, w[0], 0.2, 0.3, 3.2, 3000, 1);
    hyq_owned_circuit_destroy(c0); hyq_owned_circuit_destroy(c1);
    {   /* VQD K = 3 with PSROpt(L-BFGS) */
        hyq_backend *B = hyq_ref_statevector_new(4);
        hyq_owned_circuit *c = NULL; hyq_pauli t[6]; hyq_observable H; hyq_vqd_options vo; hyq_alg *a; hyq_report r;
        double ev[8], emax = 0.0; int k;
        t[0].x = 0; t[0].z = 1; t[0].coeff = 0.5; t[1].x = 0; t[1].z = 2; t[1].coeff = -0.3; t[2].x = 3; t[2].z = 0; t[2].coeff = 0.7;
        t[3].x = 3; t[3].z = 3; t[3].coeff = 0.4; t[4].x = 0; t[4].z = 3; t[4].coeff = 0.25; t[5].x = 1; t[5].z = 0; t[5].coeff = 0.35;
        H.nterms = 6; H.terms = t;
        exact_eigs(&H, 2, -1, ev);
        hyq_ansatz_ry_cz_new(2, 3, 0, &c);
        hyq_vqd_options_init(&vo); vo.n_states = 3; vo.default_opt_kind = HYQ_VQD_OPT_LBFGS_PSR; vo.max_evals_per_state = 400; vo.seed = 11;
        a = hyq_vqd_new(hyq_owned_circuit_get(c), &H, NULL, &vo);
        CHECK(a != NULL, "VQD with PSR L-BFGS");
        if (a) {
            int rc = hyq_run(a, B, NULL, NULL);
            CHECK(rc >= 0, "VQD run %d", rc);
            a->report(a->self, &r);
            for (k = 0; k < 3; ++k) if (fabs(r.values[k] - ev[k]) > emax) emax = fabs(r.values[k] - ev[k]);
            printf("  gate4 VQD K=3 PSROpt(L-BFGS): E = %.10f %.10f %.10f; max |E_k - exact| = %.2e\n", r.values[0], r.values[1], r.values[2], emax);
            CHECK(emax < 1e-7, "VQD eigenvalues %.3e", emax);
            a->destroy(a->self);
        }
        for (k = HYQ_VQD_OPT_ADAM_PSR; k <= HYQ_VQD_OPT_SPSA2; ++k) { /* the other new kinds run end to end */
            double e2 = 0.0; int j;
            vo.default_opt_kind = k; vo.max_evals_per_state = (k == HYQ_VQD_OPT_ADAM_PSR) ? 400 : 3000;
            a = hyq_vqd_new(hyq_owned_circuit_get(c), &H, NULL, &vo);
            CHECK(a != NULL, "VQD kind %d", k);
            if (!a) continue;
            CHECK(hyq_run(a, B, NULL, NULL) >= 0, "VQD kind %d run", k);
            a->report(a->self, &r);
            for (j = 0; j < 3; ++j) if (fabs(r.values[j] - ev[j]) > e2) e2 = fabs(r.values[j] - ev[j]);
            printf("  gate4 VQD K=3 kind %d (%s): max |E_k - exact| = %.2e\n", k, k == 6 ? "ADAM_PSR" : k == 7 ? "ROTOSOLVE" : "SPSA2", e2);
            CHECK(isfinite(e2), "VQD kind %d finite", k);
            a->destroy(a->self);
        }
        vo.default_opt_kind = 4;
        CHECK(hyq_vqd_new(hyq_owned_circuit_get(c), &H, NULL, &vo) == NULL, "VQD kind 4 stays rejected");
        vo.default_opt_kind = 9;
        CHECK(hyq_vqd_new(hyq_owned_circuit_get(c), &H, NULL, &vo) == NULL, "VQD kind 9 rejected");
        hyq_owned_circuit_destroy(c);
        B->destroy(B->self);
    }
}

/* ================================================================== shadow-ADAPT inner kinds 5..9 */
static void adapt_kinds(void) {
    hyq_backend *B = hyq_ref_statevector_new(5);
    hyq_owned_circuit *ref = NULL;
    hyq_pauli t[5], pt[4]; hyq_observable H, pool[4];
    double ev[4];
    int k;
    t[0].x = 0; t[0].z = 1; t[0].coeff = 0.6; t[1].x = 0; t[1].z = 2; t[1].coeff = -0.4; t[2].x = 3; t[2].z = 0; t[2].coeff = 0.5;
    t[3].x = 3; t[3].z = 3; t[3].coeff = 0.5; t[4].x = 0; t[4].z = 3; t[4].coeff = 0.3;
    H.nterms = 5; H.terms = t;
    exact_eigs(&H, 2, -1, ev);
    pt[0].x = 1; pt[0].z = 1; pt[1].x = 2; pt[1].z = 2; pt[2].x = 3; pt[2].z = 2; pt[3].x = 3; pt[3].z = 1;
    for (k = 0; k < 4; ++k) { pt[k].coeff = 1.0; pool[k].nterms = 1; pool[k].terms = &pt[k]; }
    hyq_prep_bitstring_new(2, 1, &ref);
    for (k = 1; k <= HYQ_ADAPT_INNER_QNSPSA; ++k) {
        hyq_shadow_adapt_options so; hyq_alg *a; hyq_report r; int rc;
        if (k == HYQ_ADAPT_INNER_QNG || k == HYQ_ADAPT_INNER_SPSA || k == HYQ_ADAPT_INNER_CMAES) continue;
        hyq_shadow_adapt_options_init(&so);
        so.use_exact_gradients = 1; so.max_ops = 4; so.inner_opt_kind = k; so.grad_tol = 1e-6; so.seed = 3;
        so.inner_max_evals = (k == HYQ_ADAPT_INNER_QNSPSA) ? 400 : (k == HYQ_ADAPT_INNER_COBYLA || k == HYQ_ADAPT_INNER_ROTOSOLVE || k == HYQ_ADAPT_INNER_SPSA2) ? 2000 : 300;
        a = hyq_shadow_adapt_new(hyq_owned_circuit_get(ref), &H, pool, 4, &so);
        CHECK(a != NULL, "shadow ADAPT inner kind %d", k);
        if (!a) continue;
        rc = hyq_run(a, B, NULL, NULL);
        CHECK(rc >= 0, "ADAPT kind %d run %d: %s", k, rc, a->error(a->self));
        a->report(a->self, &r);
        printf("  adapt inner kind %d: E - E0 = %.3e (%lu values)\n", k, r.values[0] - ev[0], (unsigned long)r.nvalues);
        CHECK(isfinite(r.values[0]) && r.values[0] >= ev[0] - 1e-9, "ADAPT kind %d energy", k);
        if (k == HYQ_ADAPT_INNER_LBFGS_PSR) CHECK(r.values[0] - ev[0] < 1e-8, "ADAPT LBFGS_PSR reaches the ground %.3e", r.values[0] - ev[0]);
        a->destroy(a->self);
    }
    {
        hyq_shadow_adapt_options so; hyq_shadow_adapt_options_init(&so); so.use_exact_gradients = 1; so.inner_opt_kind = 10;
        CHECK(hyq_shadow_adapt_new(hyq_owned_circuit_get(ref), &H, pool, 4, &so) == NULL, "ADAPT kind 10 rejected");
    }
    hyq_owned_circuit_destroy(ref);
    B->destroy(B->self);
}

/* ================================================================== API hygiene */
static void hygiene(void) {
    hyq_backend *B = hyq_ref_statevector_new(6);
    hyq_owned_circuit *oc = NULL;
    const hyq_circuit *c;
    hyq_pauli t[8]; hyq_observable H;
    double x0[16], g[16];
    size_t P, p, n;
    const double *pts;
    hyq_grad_eval_info info;
    spy_t spy;
    hyq_opt *o;
    hyq_ansatz_ry_cz_new(3, 1, 0, &oc);
    c = hyq_owned_circuit_get(oc); P = (size_t)c->nparams;
    H.nterms = tfim(3, 1.0, 0.5, t); H.terms = t;
    for (p = 0; p < P; ++p) x0[p] = 0.1 * (double)p;
    {   /* options struct_size */
        hyq_psr_opt_options po; hyq_rotosolve_options ro; hyq_qnspsa_options qo; hyq_grad_vqe_options gv; hyq_grad_eval_options eo;
        hyq_psr_opt_options_init(&po); hyq_rotosolve_options_init(&ro); hyq_qnspsa_options_init(&qo); hyq_grad_vqe_options_init(&gv); hyq_grad_eval_options_init(&eo);
        po.struct_size = 1; ro.struct_size = 1; qo.struct_size = 1; gv.struct_size = 1; eo.struct_size = 1;
        spy_init(&spy, P, x0, 1, 1, 3);
        CHECK(hyq_psr_opt_new(c, &spy.base, &po) == NULL, "psr struct_size");
        CHECK(hyq_rotosolve_opt_new(c, x0, &ro) == NULL, "rotosolve struct_size");
        CHECK(hyq_qnspsa_new(c, &H, x0, &qo) == NULL, "qnspsa struct_size");
        CHECK(hyq_grad_vqe_new(c, &H, &spy.base, &gv) == NULL, "grad_vqe struct_size");
        CHECK(hyq_eval_psr_gradient(c, &H, x0, B, &eo, &info, g, NULL) == HYQ_E_ARG, "eval struct_size");
        hyq_psr_opt_options_init(&po); po.max_fourier_degree = 0; CHECK(hyq_psr_opt_new(c, &spy.base, &po) == NULL, "psr degree 0");
        hyq_psr_opt_options_init(&po); po.fd_step = 0.0; CHECK(hyq_psr_opt_new(c, &spy.base, &po) == NULL, "psr fd_step 0");
        hyq_qnspsa_options_init(&qo); qo.reg_lambda = 0.0; CHECK(hyq_qnspsa_new(c, &H, x0, &qo) == NULL, "qnspsa lambda 0");
        hyq_grad_vqe_options_init(&gv); gv.metric_kind = 4; CHECK(hyq_grad_vqe_new(c, &H, &spy.base, &gv) == NULL, "grad_vqe metric 4");
        CHECK(hyq_eval_psr_gradient(c, &H, x0, B, NULL, NULL, g, NULL) == HYQ_E_ARG, "eval NULL info");
        CHECK(hyq_eval_fubini_study(c, x0, B, NULL, &info, NULL) == HYQ_E_ARG, "metric NULL out");
        CHECK(hyq_inspect_param_spectrum(NULL, NULL) == HYQ_E_ARG, "inspect NULL");
        CHECK(spy.destroyed == 0, "borrowed inner never destroyed by rejected constructors");
    }
    {   /* Trap #48: finite theta, overflowing bound angle */
        hyq_op op[2]; hyq_circuit cc; hyq_owned_circuit *o2 = NULL; double big[1] = { 1e308 }; int a;
        memset(op, 0, sizeof(op)); for (a = 0; a < 3; ++a) { op[0].a[a].param = -1; op[1].a[a].param = -1; }
        op[0].gate = HYQ_RX; op[0].q[0] = 0; op[0].a[0].param = 0; op[0].a[0].scale = 2.0;
        op[1].gate = HYQ_RY; op[1].q[0] = 0; op[1].a[0].param = 0; op[1].a[0].scale = 1.0;
        cc.id = 1; cc.nqubits = 1; cc.nparams = 1; cc.nops = 2; cc.ops = op;
        hyq_owned_circuit_new(&cc, &o2);
        {
            hyq_pauli zt; hyq_observable Z1; zt.x = 0; zt.z = 1; zt.coeff = 1.0; Z1.nterms = 1; Z1.terms = &zt;
            CHECK(hyq_eval_psr_gradient(hyq_owned_circuit_get(o2), &Z1, big, B, NULL, &info, g, NULL) == HYQ_E_NUMERIC, "Trap #48 eval");
            CHECK(hyq_rotosolve_opt_new(hyq_owned_circuit_get(o2), big, NULL) == NULL, "Trap #48 rotosolve x0");
            CHECK(hyq_qnspsa_new(hyq_owned_circuit_get(o2), &Z1, big, NULL) == NULL, "Trap #48 qnspsa theta0");
            spy_init(&spy, 1, big, 1, 1, 3);
            o = hyq_psr_opt_new(hyq_owned_circuit_get(o2), &spy.base, NULL);
            CHECK(o && o->ask(o->self, &n, &pts) == HYQ_E_NUMERIC, "Trap #48 psr ask");
            if (o) o->destroy(o->self);
        }
        hyq_owned_circuit_destroy(o2);
    }
    {   /* ask/tell protocol on the bridge and Rotosolve */
        double vals[64], nanv[64]; size_t i;
        spy_init(&spy, P, x0, 1, 1, 2);
        o = hyq_psr_opt_new(c, &spy.base, NULL);
        CHECK(o->tell(o->self, vals, NULL) == HYQ_E_ARG, "psr tell before ask");
        CHECK(o->ask(o->self, &n, &pts) == HYQ_NEED_DATA && n == 1 + 2 * P, "psr batch %lu", (unsigned long)n);
        CHECK(o->ask(o->self, &n, &pts) == HYQ_E_ARG, "psr double ask");
        for (i = 0; i < 1 + 2 * P; ++i) { vals[i] = 0.1 * (double)i; nanv[i] = vals[i]; }
        nanv[3] = NAN;
        CHECK(o->tell(o->self, nanv, NULL) == HYQ_E_NUMERIC, "psr NaN value");
        nanv[3] = 0.3; vals[2] = 1.0;
        { double vv[64]; for (i = 0; i < 1 + 2 * P; ++i) vv[i] = 0.0; vv[1] = -1.0; CHECK(o->tell(o->self, vals, vv) == HYQ_E_NUMERIC, "psr negative variance"); }
        CHECK(o->tell(o->self, vals, NULL) == HYQ_OK && spy.n == 1, "psr tell after rejected tells");
        CHECK(o->ask(o->self, &n, &pts) == HYQ_NEED_DATA, "second ask");
        CHECK(o->tell(o->self, vals, NULL) == HYQ_OK, "second tell");
        CHECK(o->ask(o->self, &n, &pts) == HYQ_DONE, "inner done => DONE");
        CHECK(strcmp(o->error(o->self), "spy") == 0, "error delegates to inner");
        o->destroy(o->self);
        o = hyq_rotosolve_opt_new(c, x0, NULL);
        CHECK(o->tell(o->self, vals, NULL) == HYQ_E_ARG, "rotosolve tell before ask");
        CHECK(o->ask(o->self, &n, &pts) == HYQ_NEED_DATA && n == 3, "rotosolve first batch 3");
        CHECK(o->ask(o->self, &n, &pts) == HYQ_E_ARG, "rotosolve double ask");
        nanv[0] = NAN; CHECK(o->tell(o->self, nanv, NULL) == HYQ_E_NUMERIC, "rotosolve NaN");
        CHECK(o->tell(o->self, vals, NULL) == HYQ_OK, "rotosolve retell");
        o->destroy(o->self);
        CHECK(hyq_rotosolve_opt_new(c, NULL, NULL) == NULL, "rotosolve NULL x0");
    }
    {   /* grad VQE: natural Adam (FULL metric) end to end; trajectory; Trap #49 content-hashed ids */
        hyq_adam_options ao; hyq_grad_vqe_options gv; hyq_alg *a, *a2; const hyq_request *r1 = NULL, *r2 = NULL;
        double E, Eopt, t10[4]; size_t nst = 0; const double *tr = NULL; int m;
        {   /* the ansatz optimum from the same start (L-BFGS on the exact untied PSR gradient) */
            hyq_lbfgs_options lo; hyq_lbfgs_options_init(&lo); lo.max_iters = 500;
            hyq_grad_vqe_options_init(&gv); gv.owns_grad_opt = 1;
            Eopt = run_alg_E(hyq_grad_vqe_new(c, &H, hyq_lbfgs_new(P, x0, &lo), &gv), B, NULL, P);
        }
        for (m = 0; m <= 3; ++m) {
            hyq_adam_options_init(&ao); ao.max_iters = 400; ao.lr = 0.05;
            hyq_grad_vqe_options_init(&gv); gv.owns_grad_opt = 1; gv.metric_kind = m; gv.reg_lambda = 1e-2;
            a = hyq_grad_vqe_new(c, &H, hyq_adam_new(P, x0, &ao), &gv);
            CHECK(a != NULL, "grad_vqe metric %d", m);
            if (!a) continue;
            CHECK(hyq_run(a, B, NULL, NULL) >= 0, "grad_vqe run");
            hyq_grad_vqe_trajectory(a, &nst, &tr);
            t10[m] = nst > 10 ? tr[10] : NAN;
            {
                hyq_report r; a->report(a->self, &r); E = r.values[0];
                printf("  hygiene grad VQE Adam metric=%d: E - E_opt(L-BFGS) = %.3e after %lu value steps (E_10 = %.6f)\n", m, E - Eopt, (unsigned long)nst, t10[m]);
                CHECK(nst == 400 && r.converged == 1 && E - Eopt < 1e-6, "grad_vqe metric %d energy %.3e", m, E - Eopt);
            }
            a->destroy(a->self);
        }
        CHECK(t10[1] != t10[0] && t10[2] != t10[0] && t10[3] != t10[0], "natural-gradient trajectories differ from plain Adam");
        spy_init(&spy, P, x0, 1, 1, 1);
        a = hyq_grad_vqe_new(c, &H, &spy.base, NULL);
        { spy_t spy2; spy_init(&spy2, P, x0, 1, 1, 1); a2 = hyq_grad_vqe_new(c, &H, &spy2.base, NULL);
          a->next(a->self, &r1); a2->next(a2->self, &r2);
          CHECK(r1 && r2 && r1->nitems == r2->nitems && r1->items[0].circuit->id == r2->items[0].circuit->id && r1->items[0].circuit != r2->items[0].circuit,
                "Trap #49: content-hashed circuit ids across handles");
          a2->destroy(a2->self); }
        CHECK(hyq_grad_vqe_trajectory(a, &nst, &tr) == HYQ_OK && nst == 0, "empty trajectory");
        CHECK(hyq_qnspsa_trajectory(a, &nst, &tr) == HYQ_E_ARG, "qnspsa trajectory on wrong alg");
        a->destroy(a->self);
        CHECK(spy.destroyed == 0, "owns_grad_opt 0 keeps grad_opt");
    }
    {   /* QN-SPSA with blocking and sampled shots runs; seed determinism */
        hyq_qnspsa_options qo; hyq_alg *a; double e1, e2;
        hyq_qnspsa_options_init(&qo); qo.max_steps = 50; qo.blocking = 1; qo.shots_per_group = 2048; qo.seed = 9;
        a = hyq_qnspsa_new(c, &H, x0, &qo);
        { hyq_backend *B1 = hyq_ref_statevector_new(42); e1 = run_alg_E(a, B1, NULL, P); B1->destroy(B1->self); }
        a = hyq_qnspsa_new(c, &H, x0, &qo);
        { hyq_backend *B1 = hyq_ref_statevector_new(42); e2 = run_alg_E(a, B1, NULL, P); B1->destroy(B1->self); }
        printf("  hygiene QN-SPSA blocking + 2048 shots: E = %.6f (rerun %.6f)\n", e1, e2);
        CHECK(isfinite(e1) && e1 == e2, "QN-SPSA sampled determinism");
    }
    hyq_owned_circuit_destroy(oc);
    B->destroy(B->self);
}

/* ================================================================== main */
/* ================================================================== Carbon AUDIT #1 regressions (B1-B3, M1-M2) */
static hyq_op ry_op(int32_t q, double scale) {
    hyq_op op; memset(&op, 0, sizeof(op));
    op.gate = HYQ_RY; op.q[0] = q; op.a[0].param = 0; op.a[0].scale = scale; op.a[1].param = -1; op.a[2].param = -1;
    return op;
}
static hyq_circuit mkc(uint64_t id, int32_t nq, int32_t np, size_t nops, const hyq_op *ops) {
    hyq_circuit c; c.id = id; c.nqubits = nq; c.nparams = np; c.nops = nops; c.ops = ops; return c; /* ids unique: backends cache by id */
}
static int bad_best(void *self, double *x, double *f) { (void)self; (void)x; *f = 0.0; return HYQ_E_ARG; }
static int nan_best(void *self, double *x, double *f) { spy_t *s = (spy_t *)self; memcpy(x, s->x, s->P * sizeof(double)); x[0] = NAN; *f = 0.0; return HYQ_OK; }
typedef struct { hyq_backend base; hyq_backend *in; hyq_reply r; } nanb_t; /* reports cost.seconds = NaN */
static int nanb_run(void *self, const hyq_request *q, const hyq_reply **out) {
    nanb_t *b = (nanb_t *)self; const hyq_reply *r = NULL;
    const int rc = b->in->run(b->in->self, q, &r);
    if (rc < 0) return rc;
    b->r = *r; b->r.cost.seconds = NAN; *out = &b->r;
    return rc;
}
static const char *nanb_error(void *self) { (void)self; return "nanb"; }
static void nanb_destroy(void *self) { (void)self; }
/* one PSROpt batch with an explicit (all-zero) variance array: the path hyq_vqe takes for exact backends */
static int drive_zero_var(hyq_opt *o, hyq_backend *B, const hyq_circuit *c, const hyq_observable *H) {
    size_t n = 0, i; const double *pts = NULL; double vals[64], vars[64];
    int rc = o->ask(o->self, &n, &pts);
    if (rc != HYQ_NEED_DATA) return rc < 0 ? rc : -100;
    for (i = 0; i < n; ++i) { vals[i] = energy(B, c, pts + i * (size_t)c->nparams, H); vars[i] = 0.0; }
    return o->tell(o->self, vals, vars);
}

static void regress_audit1(void) {
    hyq_backend *B1 = hyq_ref_statevector_new(1), *B2 = hyq_ref_statevector_new(2);
    hyq_op op1 = ry_op(0, 1.0);
    hyq_circuit c1 = mkc(9001, 1, 1, 1, &op1);
    hyq_pauli pz = {0, 1, 1.0}; hyq_observable Hz = {1, &pz};
    printf("[audit #1] regressions for Carbon B1-B3, M1-M2\n");
    {   /* B1 verbatim: Adam track_value = 0 (gradient-only) */
        double x0[1] = {0.5};
        hyq_adam_options ao; hyq_grad_vqe_options gv; hyq_alg *alg; hyq_report rep; int rc, r2;
        hyq_adam_options_init(&ao); ao.track_value = 0; ao.max_iters = 10; ao.lr = 0.2;
        hyq_grad_vqe_options_init(&gv); gv.owns_grad_opt = 1;
        alg = hyq_grad_vqe_new(&c1, &Hz, hyq_adam_new(1, x0, &ao), &gv);
        rc = hyq_run(alg, B1, NULL, NULL); r2 = alg->report(alg->self, &rep);
        RCHECK(rc >= 0 && r2 == 0 && rep.values && rep.converged == 1 && isfinite(rep.values[0]) && rep.error == 0.0 && fabs(rep.values[0] - cos(rep.values[1])) < 1e-12,
              "B1 GradVQE track_value 0: rc %d, conv %d, E = %.12g = <Z>(xb = %.6g), error %g", rc, rep.converged, rep.values[0], rep.values[1], rep.error);
        alg->destroy(alg->self);
    }
    {   /* B1: best() at xb already measured is reused (no extra circuit); best() failure / non-finite xb fail the run */
        spy_t spy; double x0[1] = {0.7}; hyq_alg *alg; hyq_report rep; hyq_cost tot; int rc;
        spy_init(&spy, 1, x0, 1, 0, 1);
        alg = hyq_grad_vqe_new(&c1, &Hz, &spy.base, NULL);
        rc = hyq_run(alg, B1, NULL, &tot); alg->report(alg->self, &rep);
        RCHECK(rc >= 0 && tot.circuits == 1 && rep.values[0] == spy.v, "B1 best() == the measured point: %lu circuit(s), E = %.12g (reused)", (unsigned long)tot.circuits, rep.values[0]);
        alg->destroy(alg->self);
        spy_init(&spy, 1, x0, 0, 1, 1);
        alg = hyq_grad_vqe_new(&c1, &Hz, &spy.base, NULL);
        rc = hyq_run(alg, B1, NULL, &tot); alg->report(alg->self, &rep);
        RCHECK(rc >= 0 && tot.circuits == 3 && fabs(rep.values[0] - cos(0.7)) < 1e-12, "B1 gradient-only spy: 2 shift circuits + 1 final <H>(xb) = %lu, E = %.12g", (unsigned long)tot.circuits, rep.values[0]);
        alg->destroy(alg->self);
        spy_init(&spy, 1, x0, 1, 0, 0); spy.base.best = bad_best;
        alg = hyq_grad_vqe_new(&c1, &Hz, &spy.base, NULL);
        rc = hyq_run(alg, B1, NULL, NULL);
        RCHECK(rc == HYQ_E_ARG && alg->report(alg->self, &rep) == HYQ_E_ARG && strstr(alg->error(alg->self), "best failed"), "B1 best() < 0 fails the run: rc %d (%s)", rc, alg->error(alg->self));
        alg->destroy(alg->self);
        spy_init(&spy, 1, x0, 1, 0, 0); spy.base.best = nan_best;
        alg = hyq_grad_vqe_new(&c1, &Hz, &spy.base, NULL);
        rc = hyq_run(alg, B1, NULL, NULL);
        RCHECK(rc == HYQ_E_NUMERIC, "B1 non-finite best() x fails with HYQ_E_NUMERIC (Trap #48): rc %d (%s)", rc, alg->error(alg->self));
        alg->destroy(alg->self);
    }
    {   /* B2 verbatim: R = 2 double well, global minimum ~ +0.080084 (E* ~ -0.24840336), trap at -0.076697 */
        hyq_op ops[2]; hyq_circuit c; hyq_pauli t[4] = {{0, 3, 0.25}, {0, 1, -0.2492}, {0, 2, -0.2492}, {1, 0, -1e-5}};
        hyq_observable H = {4, t}; double x0[1] = {-0.02}, xb[1] = {0}, fb = 0; hyq_opt *opt; hyq_alg *vqe; hyq_vqe_options vo;
        ops[0] = ry_op(0, 1.0); ops[1] = ry_op(1, 1.0);
        c = mkc(9002, 2, 1, 2, ops);
        opt = hyq_rotosolve_opt_new(&c, x0, NULL);
        hyq_vqe_options_init(&vo);
        vqe = hyq_vqe_new(&c, &H, opt, &vo);
        hyq_run(vqe, B2, NULL, NULL);
        opt->best(opt->self, xb, &fb);
        RCHECK(xb[0] > 0.05 && xb[0] < 0.11 && fb < -0.2484033, "B2 Rotosolve R = 2 double well from -0.02: xb = %.6f, fb = %.8f (global well; the old trap was -0.076697 / -0.24840178)", xb[0], fb);
        vqe->destroy(vqe->self); opt->destroy(opt->self);
    }
    {   /* B3.1 verbatim: scale 1e160, exact backend: Inf * 0 variance */
        hyq_op op = ry_op(0, 1e160); hyq_circuit c = mkc(9003, 1, 1, 1, &op);
        double th[1] = {0.0}, g[1], gvv[1]; hyq_grad_eval_info info;
        int rc = hyq_eval_psr_gradient(&c, &Hz, th, B1, NULL, &info, g, gvv);
        RCHECK(rc == 0 && isfinite(g[0]) && gvv[0] == 0.0, "B3.1 eval_psr_gradient scale 1e160, shots 0: rc %d, g %g, var %g", rc, g[0], gvv[0]);
    }
    {   /* B3: PSROpt bscale 1e160 with explicit zero variances (gv * bscale^2 = 0 * Inf) */
        hyq_op op = ry_op(0, 1e160); hyq_circuit c = mkc(9004, 1, 1, 1, &op);
        spy_t spy; double x0[1] = {0.0}; hyq_opt *o; int rc;
        spy_init(&spy, 1, x0, 0, 1, 1);
        o = hyq_psr_opt_new(&c, &spy.base, NULL);
        rc = o ? drive_zero_var(o, B1, &c, &Hz) : -99;
        RCHECK(rc == HYQ_OK && spy.gv[0] == 0.0 && isfinite(spy.g[0]), "B3 PSROpt base scale 1e160, zero variances: tell %d, g %g, var %g", rc, spy.g[0], spy.gv[0]);
        if (o) o->destroy(o->self);
    }
    {   /* B3: FALLBACK_FD with fd_step 1e-170 and zero variances: 0 / (4 h^2) = 0 / 0 */
        hyq_op ops[2]; hyq_circuit c; spy_t spy; double x0[1] = {0.3}; hyq_psr_opt_options po; hyq_opt *o; int rc;
        ops[0] = ry_op(0, 1.0); ops[1] = ry_op(0, sqrt(2.0));
        c = mkc(9005, 1, 1, 2, ops);
        hyq_psr_opt_options_init(&po); po.policy = HYQ_PSR_FALLBACK_FD; po.fd_step = 1e-170;
        spy_init(&spy, 1, x0, 0, 1, 1);
        o = hyq_psr_opt_new(&c, &spy.base, &po);
        rc = o ? drive_zero_var(o, B1, &c, &Hz) : -99;
        RCHECK(rc == HYQ_OK && spy.gv[0] == 0.0, "B3 FALLBACK_FD h = 1e-170, zero variances: tell %d, var %g", rc, spy.gv[0]);
        if (o) o->destroy(o->self);
    }
    {   /* B3.3 verbatim: QN-SPSA metric_c = 1e-170 */
        double x0[1] = {0.5}; hyq_qnspsa_options qo; hyq_alg *alg; int rc;
        hyq_qnspsa_options_init(&qo); qo.metric_c = 1e-170; qo.max_steps = 2;
        alg = hyq_qnspsa_new(&c1, &Hz, x0, &qo);
        rc = hyq_run(alg, B1, NULL, NULL);
        RCHECK(rc >= 0, "B3.3 QN-SPSA metric_c 1e-170: rc %d (%s)", rc, alg->error(alg->self));
        alg->destroy(alg->self);
    }
    {   /* B3: QN-SPSA step with ||dtheta||_2 > DBL_MAX (a = 1e200) is capped, not failed */
        hyq_op ops[2]; hyq_circuit c; hyq_pauli t[2] = {{0, 1, 1.0}, {0, 2, 0.5}}; hyq_observable H = {2, t};
        double x0[2] = {0.5, -0.4}; hyq_qnspsa_options qo; hyq_alg *alg; hyq_report rep; int rc;
        ops[0] = ry_op(0, 1.0); ops[1] = ry_op(1, 1.0); ops[1].a[0].param = 1;
        c = mkc(9006, 2, 2, 2, ops);
        hyq_qnspsa_options_init(&qo); qo.a = 1e200; qo.max_step_norm = 0.5; qo.max_steps = 3;
        alg = hyq_qnspsa_new(&c, &H, x0, &qo);
        double dn = NAN;
        rc = hyq_run(alg, B2, NULL, NULL);
        if (alg->report(alg->self, &rep) == HYQ_OK && rep.values) dn = hypot(rep.values[1] - x0[0], rep.values[2] - x0[1]);
        RCHECK(rc >= 0 && dn <= 1.5 + 1e-12, "B3 QN-SPSA a = 1e200, max_step_norm 0.5: rc %d, ||theta - theta0|| = %.6g <= 3 x 0.5 (%s)", rc, dn, alg->error(alg->self));
        alg->destroy(alg->self);
    }
    {   /* M1: ABI checks (Trap #22); a NULL return never destroys the caller's optimizer; backend cost.seconds */
        spy_t spy; double x0[1] = {0.1}, g[1], gvv[1]; hyq_grad_vqe_options gv; hyq_psr_opt_options po; hyq_grad_eval_info info;
        nanb_t nb; hyq_backend bad; int rc;
        spy_init(&spy, 1, x0, 1, 1, 1); spy.base.abi = HYQ_ABI + 1;
        hyq_grad_vqe_options_init(&gv); gv.owns_grad_opt = 1;
        hyq_psr_opt_options_init(&po); po.owns_inner = 1;
        RCHECK(hyq_grad_vqe_new(&c1, &Hz, &spy.base, &gv) == NULL && hyq_psr_opt_new(&c1, &spy.base, &po) == NULL && spy.destroyed == 0,
              "M1 grad_opt / inner with abi != HYQ_ABI: NULL, never destroyed (owns = 1; destroyed %d)", spy.destroyed);
        spy.base.abi = HYQ_ABI; gv.fold = 2; po.max_fourier_degree = 0;
        RCHECK(hyq_grad_vqe_new(&c1, &Hz, &spy.base, &gv) == NULL && hyq_psr_opt_new(&c1, &spy.base, &po) == NULL && spy.destroyed == 0,
              "M1 invalid options with owns = 1: NULL, the caller's optimizer survives (destroyed %d)", spy.destroyed);
        bad = *B1; bad.abi = HYQ_ABI + 1;
        rc = hyq_eval_psr_gradient(&c1, &Hz, x0, &bad, NULL, &info, g, gvv);
        RCHECK(rc == HYQ_E_ARG, "M1 eval_psr_gradient on a backend with abi != HYQ_ABI: %d", rc);
        memset(&nb, 0, sizeof(nb)); nb.in = B1; nb.base.abi = HYQ_ABI; nb.base.self = &nb; nb.base.run = nanb_run; nb.base.error = nanb_error; nb.base.destroy = nanb_destroy;
        rc = hyq_eval_psr_gradient(&c1, &Hz, x0, &nb.base, NULL, &info, g, gvv);
        RCHECK(rc == HYQ_E_BACKEND, "M1 eval_psr_gradient with reply cost.seconds = NaN: %d (HYQ_E_BACKEND, as hyq_run)", rc);
    }
    {   /* M2: Rotosolve noise flag is sticky; a fatal error stays an error */
        hyq_op ops[2]; hyq_circuit c; double x0[2] = {0.3, -0.2}, vals[8], vars[8]; const double *pts; size_t n, n3 = 0, i; hyq_opt *o; int r1, r2;
        ops[0] = ry_op(0, 1.0); ops[1] = ry_op(1, 1.0); ops[1].a[0].param = 1;
        c = mkc(9007, 2, 2, 2, ops);
        o = hyq_rotosolve_opt_new(&c, x0, NULL);
        for (i = 0; i < 3; ++i) {
            size_t k;
            if (o->ask(o->self, &n, &pts) != HYQ_NEED_DATA) break;
            if (i == 2) n3 = n;
            for (k = 0; k < n; ++k) { vals[k] = energy(B2, &c, pts + k * 2, &Hz); vars[k] = i == 0 ? 1e-3 : 0.0; }
            o->tell(o->self, vals, vars);
        }
        RCHECK(n3 == 3, "M2 Rotosolve: after one noisy batch, a zero-variance batch does not re-enable E0 reuse (batch %lu == 3)", (unsigned long)n3);
        o->destroy(o->self);
        ops[0] = ry_op(0, 1e-310); c = mkc(9008, 1, 1, 1, ops);
        o = hyq_rotosolve_opt_new(&c, x0, NULL);
        r1 = o ? o->ask(o->self, &n, &pts) : -99; r2 = o ? o->ask(o->self, &n, &pts) : -99;
        RCHECK(r1 == HYQ_E_NUMERIC && r2 == HYQ_E_NUMERIC, "M2 Rotosolve base scale 1e-310 (shift overflows): ask %d, then %d again (sticky, not HYQ_DONE)", r1, r2);
        if (o) o->destroy(o->self);
    }
    {   /* RE-AUDIT RA1-B1: VQD lbfgs_psr / adam_psr on an incommensurate ansatz: hyq_psr_opt_new returns NULL and the
           inner gradient optimizer VQD made must be destroyed there (LSan on laptop-01 proves no leak) */
        hyq_op ops[2]; hyq_circuit c; hyq_vqd_options vo; int k, nulls = 0;
        ops[0] = ry_op(0, 1.0); ops[1] = ry_op(0, sqrt(2.0));
        c = mkc(9009, 1, 1, 2, ops);
        for (k = HYQ_VQD_OPT_LBFGS_PSR; k <= HYQ_VQD_OPT_ADAM_PSR; ++k) {
            hyq_alg *a;
            hyq_vqd_options_init(&vo); vo.n_states = 2; vo.default_opt_kind = k; vo.max_evals_per_state = 50;
            a = hyq_vqd_new(&c, &Hz, NULL, &vo);
            if (!a) ++nulls; else a->destroy(a->self);
        }
        RCHECK(nulls == 2, "RA1-B1 VQD lbfgs_psr / adam_psr on an incommensurate ansatz: %d / 2 NULL (inner optimizer freed; LSan)", nulls);
    }
    B1->destroy(B1->self); B2->destroy(B2->self);
}

/* N1: DESTRUCTIVE_SWAP / SWAP_TEST overlap circuits in hyq_eval_fubini_study and hyq_qnspsa_new; sampled BLOCK_DIAG */
static void regress_n1(void) {
    hyq_owned_circuit *own = NULL;
    const hyq_circuit *c;
    hyq_backend *B = hyq_ref_statevector_new(31);
    double th[16], gA[256], gM[256];
    hyq_grad_eval_options eo; hyq_grad_eval_info info;
    size_t P, i;
    int m, mk;
    hyq_ansatz_ry_cz_new(2, 2, 0, &own);
    c = hyq_owned_circuit_get(own); P = (size_t)c->nparams;
    for (i = 0; i < P; ++i) th[i] = 0.3 + 0.17 * (double)i;
    for (mk = HYQ_GRAD_METRIC_DIAG; mk <= HYQ_GRAD_METRIC_FULL; mk += 2) { /* DIAG and FULL use the overlap circuits */
        hyq_grad_eval_options_init(&eo); eo.metric_kind = mk; eo.overlap_mode = HYQ_GRAD_OVERLAP_ADJOINT;
        hyq_eval_fubini_study(c, th, B, &eo, &info, gA);
        for (m = HYQ_GRAD_OVERLAP_DESTRUCTIVE_SWAP; m <= HYQ_GRAD_OVERLAP_SWAP_TEST; ++m) {
            double e = 0.0; int rc;
            eo.overlap_mode = m;
            rc = hyq_eval_fubini_study(c, th, B, &eo, &info, gM);
            for (i = 0; i < P * P; ++i) e = fmax(e, fabs(gM[i] - gA[i]));
            RCHECK(rc == HYQ_OK && e < 1e-12, "N1 eval_fubini_study %s, overlap %s == ADJOINT: max|d| = %.2e (%lu items)", mk == HYQ_GRAD_METRIC_FULL ? "FULL" : "DIAG",
                   m == HYQ_GRAD_OVERLAP_SWAP_TEST ? "SWAP_TEST" : "DESTRUCTIVE_SWAP", e, (unsigned long)info.nitems);
        }
    }
    {   /* QN-SPSA on the three overlap modes, exact backend: the same trajectory up to rounding */
        hyq_pauli t[3] = {{0, 3, 1.0}, {1, 0, 0.7}, {2, 0, 0.7}}; hyq_observable H = {3, t};
        double E[4]; hyq_qnspsa_options qo; hyq_alg *alg; hyq_report rep;
        for (m = HYQ_GRAD_OVERLAP_ADJOINT; m <= HYQ_GRAD_OVERLAP_SWAP_TEST; ++m) {
            hyq_qnspsa_options_init(&qo); qo.overlap_mode = m; qo.max_steps = 40; qo.seed = 4;
            alg = hyq_qnspsa_new(c, &H, th, &qo);
            E[m] = (hyq_run(alg, B, NULL, NULL) >= 0 && alg->report(alg->self, &rep) == HYQ_OK) ? rep.values[0] : NAN;
            alg->destroy(alg->self);
        }
        RCHECK(fabs(E[2] - E[1]) < 1e-6 && fabs(E[3] - E[1]) < 1e-6, "N1 QN-SPSA 40 steps, overlap ADJOINT / DESTRUCTIVE_SWAP / SWAP_TEST: E = %.12f / %.12f / %.12f (1e-6: overlap rounding x 1/(8 eps^2) = 1250 per step)", E[1], E[2], E[3]);
    }
    {   /* sampled BLOCK_DIAG vs exact: 8 seeds x 20000 shots, mean within 4 standard errors of the seed spread */
        double gx[256], acc[256], acc2[256], worst = 0.0; int sd; const int S = 8;
        hyq_grad_eval_options_init(&eo); eo.metric_kind = HYQ_GRAD_METRIC_BLOCK_DIAG;
        hyq_eval_fubini_study(c, th, B, &eo, &info, gx);
        memset(acc, 0, sizeof(acc)); memset(acc2, 0, sizeof(acc2));
        for (sd = 0; sd < S; ++sd) {
            hyq_backend *Bs = hyq_ref_statevector_new(500 + (uint64_t)sd);
            eo.shots_per_group = 20000;
            hyq_eval_fubini_study(c, th, Bs, &eo, &info, gM);
            for (i = 0; i < P * P; ++i) { acc[i] += gM[i]; acc2[i] += gM[i] * gM[i]; }
            Bs->destroy(Bs->self);
        }
        for (i = 0; i < P * P; ++i) {
            const double mu = acc[i] / S, sdv = sqrt(fmax(acc2[i] / S - mu * mu, 0.0) * S / (S - 1)), z = fabs(mu - gx[i]) / (sdv / sqrt((double)S) + 1e-15);
            if (gx[i] != 0.0 || mu != 0.0) worst = fmax(worst, z);
        }
        RCHECK(worst < 4.0, "N1 sampled BLOCK_DIAG (20000 shots, 8 seeds) vs exact: worst |mean - exact| = %.2f standard errors", worst);
    }
    hyq_owned_circuit_destroy(own);
    B->destroy(B->self);
}

int main(void) {
    gate1();
    gate2();
    gate3();
    gate4();
    adapt_kinds();
    hygiene();
    regress_audit1();
    regress_n1();
    printf("test_grad: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
