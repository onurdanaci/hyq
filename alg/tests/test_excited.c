/* alg/tests/test_excited.c - r023b kill gate for hyq/excited.h (GEVP, QSE, NO-QKD, VQD, SSVQE).

   Truth never comes from alg/src/qse.c / vqd.c: spectra come from dense Pauli matrices built here and an
   independent real-symmetric cyclic Jacobi on the 2N x 2N embedding [[A, -B], [B, A]] of A + iB (every eigenvalue
   appears twice); Pauli products are checked as matrices acting on random vectors. Algorithms run on the C
   reference statevector (hyq_ref_statevector_new). */
#include "hyq/core.h"
#include "hyq/alg.h"
#include "hyq/ansatz.h"
#include "hyq/excited.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_checks = 0;
static int g_fail = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t g_rng = 0x5EED023BULL;
static uint64_t rnd(void) { uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static double srnd(double a) { return a * (2.0 * urand() - 1.0); }
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

static hyq_backend *g_be;

/* ================================================================== oracle */
/* out = P in, P|i> = i^{popc(x & z)} (-1)^{popc(i & z)} |i ^ x> */
static void pauli_apply(uint64_t x, uint64_t z, const double *re, const double *im, double *ore, double *oim, size_t dim) {
    size_t i; const int ny = popc(x & z) & 3;
    for (i = 0; i < dim; ++i) {
        double r = re[i], m = im[i], t; int k;
        if (popc((uint64_t)i & z) & 1) { r = -r; m = -m; }
        for (k = 0; k < ny; ++k) { t = r; r = -m; m = t; }
        ore[i ^ x] = r; oim[i ^ x] = m;
    }
}

/* dense observable (dim x dim complex, row-major) */
static void dense_obs(const hyq_observable *O, size_t dim, double *Mr, double *Mi) {
    size_t t, c;
    double *er = (double *)calloc(dim, sizeof(double)), *ei = (double *)calloc(dim, sizeof(double));
    double *pr = (double *)calloc(dim, sizeof(double)), *pi = (double *)calloc(dim, sizeof(double));
    memset(Mr, 0, dim * dim * sizeof(double)); memset(Mi, 0, dim * dim * sizeof(double));
    for (c = 0; c < dim; ++c) {
        memset(er, 0, dim * sizeof(double)); er[c] = 1.0;
        for (t = 0; t < O->nterms; ++t) {
            size_t r;
            pauli_apply(O->terms[t].x, O->terms[t].z, er, ei, pr, pi, dim);
            for (r = 0; r < dim; ++r) { Mr[r * dim + c] += O->terms[t].coeff * pr[r]; Mi[r * dim + c] += O->terms[t].coeff * pi[r]; }
        }
    }
    free(er); free(ei); free(pr); free(pi);
}

static int cmpd(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }

/* eigenvalues (ascending) of Hermitian A + iB via the real 2N embedding */
static void oracle_eig(size_t N, const double *Ar, const double *Ai, double *ev) {
    const size_t M = 2 * N;
    double *a = (double *)calloc(M * M, sizeof(double)), *all = (double *)malloc(M * sizeof(double));
    size_t i, j, p, q, k; int sweep;
    for (i = 0; i < N; ++i) for (j = 0; j < N; ++j) {
        const double r = 0.5 * (Ar[i * N + j] + Ar[j * N + i]), m = Ai ? 0.5 * (Ai[i * N + j] - Ai[j * N + i]) : 0.0;
        a[i * M + j] = r; a[(i + N) * M + (j + N)] = r; a[i * M + (j + N)] = -m; a[(i + N) * M + j] = m;
    }
    for (sweep = 0; sweep < 200; ++sweep) {
        double off = 0.0;
        for (p = 0; p < M; ++p) for (q = p + 1; q < M; ++q) off += a[p * M + q] * a[p * M + q];
        if (off < 1e-300) break;
        for (p = 0; p < M; ++p) for (q = p + 1; q < M; ++q) {
            double th, t, c, s;
            if (fabs(a[p * M + q]) < 1e-300) continue;
            th = (a[q * M + q] - a[p * M + p]) / (2.0 * a[p * M + q]);
            t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
            c = 1.0 / sqrt(t * t + 1.0); s = t * c;
            for (k = 0; k < M; ++k) { const double x = a[k * M + p], y = a[k * M + q]; a[k * M + p] = c * x - s * y; a[k * M + q] = s * x + c * y; }
            for (k = 0; k < M; ++k) { const double x = a[p * M + k], y = a[q * M + k]; a[p * M + k] = c * x - s * y; a[q * M + k] = s * x + c * y; }
        }
    }
    for (i = 0; i < M; ++i) all[i] = a[i * M + i];
    qsort(all, M, sizeof(double), cmpd);
    for (i = 0; i < N; ++i) ev[i] = 0.5 * (all[2 * i] + all[2 * i + 1]);
    free(a); free(all);
}

static void spectrum(const hyq_observable *H, int32_t n, double *ev) {
    const size_t dim = (size_t)1 << n;
    double *Mr = (double *)malloc(dim * dim * sizeof(double)), *Mi = (double *)malloc(dim * dim * sizeof(double));
    dense_obs(H, dim, Mr, Mi);
    oracle_eig(dim, Mr, Mi, ev);
    free(Mr); free(Mi);
}

static int run_alg(hyq_alg *a, hyq_report *rep, double *vals, size_t cap) {
    int rc;
    size_t i;
    if (!a) return -99;
    rc = hyq_run(a, g_be, NULL, NULL);
    if (rc != HYQ_OK) printf("  run rc %d: %s / backend: %s\n", rc, a->error(a->self), g_be->error(g_be->self));
    if (rc == HYQ_OK) rc = a->report(a->self, rep);
    if (rc == HYQ_OK) for (i = 0; i < rep->nvalues && i < cap; ++i) vals[i] = rep->values[i];
    return rc;
}

/* ================================================================== Hamiltonians */
/* 2Q / 3Q real transverse-field Heisenberg chain: J (XX + YY + ZZ) + h sum X + g sum Z (non-commuting, real) */
static size_t heis(int32_t n, double J, double h, double g, hyq_pauli *t) {
    size_t m = 0; int32_t q;
    for (q = 0; q + 1 < n; ++q) {
        const uint64_t b = (1ULL << q) | (1ULL << (q + 1));
        t[m].x = b; t[m].z = 0; t[m++].coeff = J;
        t[m].x = b; t[m].z = b; t[m++].coeff = J;
        t[m].x = 0; t[m].z = b; t[m++].coeff = J;
    }
    for (q = 0; q < n; ++q) {
        t[m].x = 1ULL << q; t[m].z = 0; t[m++].coeff = h * (1.0 + 0.1 * q);
        t[m].x = 0; t[m].z = 1ULL << q; t[m++].coeff = g * (1.0 - 0.07 * q);
    }
    t[m].x = 0; t[m].z = 0; t[m++].coeff = 0.25; /* identity offset */
    return m;
}

/* ================================================================== T1 Pauli product */
static void test_pmul(void) {
    int trial;
    const size_t dim = 8;
    double vr[8], vi[8], ar[8], ai[8], br[8], bi[8], cr[8], ci[8];
    int bad = 0;
    for (trial = 0; trial < 400; ++trial) {
        const uint64_t x1 = rnd() & 7, z1 = rnd() & 7, x2 = rnd() & 7, z2 = rnd() & 7;
        hyq_pauli t[2]; hyq_observable a, b;
        size_t i; int e = 0, k;
        hyq_pauli prod[1]; hyq_observable P;
        double E0[4], E1[4];
        (void)E0; (void)E1;
        for (i = 0; i < dim; ++i) { vr[i] = srnd(1); vi[i] = srnd(1); }
        /* reference: P1 (P2 v) */
        pauli_apply(x2, z2, vr, vi, ar, ai, dim);
        pauli_apply(x1, z1, ar, ai, br, bi, dim);
        /* candidate: i^e P3 v with e from the header's formula */
        e = popc(x1 & z1) + popc(x2 & z2) - popc((x1 ^ x2) & (z1 ^ z2)) + 2 * popc(z1 & x2);
        e = ((e % 4) + 4) % 4;
        pauli_apply(x1 ^ x2, z1 ^ z2, vr, vi, cr, ci, dim);
        for (k = 0; k < e; ++k) for (i = 0; i < dim; ++i) { const double r = cr[i]; cr[i] = -ci[i]; ci[i] = r; }
        for (i = 0; i < dim; ++i) if (fabs(cr[i] - br[i]) > 1e-14 || fabs(ci[i] - bi[i]) > 1e-14) bad = 1;
        (void)t; (void)a; (void)b; (void)prod; (void)P;
    }
    CHECK(!bad, "header Pauli product formula P1 P2 = i^e P(x1^x2, z1^z2) matches matrices on 400 random 3Q pairs");
}

/* ================================================================== T2 GEVP */
static double relerr(double a, double b) { return fabs(a - b) / (fabs(b) > 1e-300 ? fabs(b) : 1.0); }

static void test_gevp(void) {
    enum { N = 4, D = 6 };
    double Vr[D * N], Vi[D * N]; /* D vectors of C^N, row d = vector d */
    double Ar[N * N], Ai[N * N], evA[N];
    double Sr[D * D], Si[D * D], Hr[D * D], Hi[D * D], E[D], Cr[D * D], Ci[D * D], cond = 0.0;
    size_t i, j, k, l, rank = 0;
    int rc, sc;
    double worst = 0.0, worst_res = 0.0;
    for (i = 0; i < N; ++i) for (j = i; j < N; ++j) {
        const double r = srnd(1.0), m = i == j ? 0.0 : srnd(1.0);
        Ar[i * N + j] = r; Ar[j * N + i] = r; Ai[i * N + j] = m; Ai[j * N + i] = -m;
    }
    oracle_eig(N, Ar, Ai, evA);
    for (k = 0; k < 4; ++k) for (i = 0; i < N; ++i) { Vr[k * N + i] = srnd(1.0); Vi[k * N + i] = srnd(1.0); }
    for (i = 0; i < N; ++i) { Vr[4 * N + i] = Vr[0 * N + i]; Vi[4 * N + i] = Vi[0 * N + i]; }               /* duplicate */
    for (i = 0; i < N; ++i) { Vr[5 * N + i] = -2.0 * Vi[1 * N + i]; Vi[5 * N + i] = 2.0 * Vr[1 * N + i]; } /* 2i v1: collinear */
    for (k = 0; k < D; ++k) for (l = 0; l < D; ++l) { /* S_kl = v_k^dag v_l, H_kl = v_k^dag A v_l */
        double sr = 0, si = 0, hr = 0, hi = 0;
        for (i = 0; i < N; ++i) {
            const double akr = Vr[k * N + i], aki = -Vi[k * N + i];
            double wr = 0, wi = 0;
            sr += akr * Vr[l * N + i] - aki * Vi[l * N + i]; si += akr * Vi[l * N + i] + aki * Vr[l * N + i];
            for (j = 0; j < N; ++j) { wr += Ar[i * N + j] * Vr[l * N + j] - Ai[i * N + j] * Vi[l * N + j]; wi += Ar[i * N + j] * Vi[l * N + j] + Ai[i * N + j] * Vr[l * N + j]; }
            hr += akr * wr - aki * wi; hi += akr * wi + aki * wr;
        }
        Sr[k * D + l] = sr; Si[k * D + l] = si; Hr[k * D + l] = hr; Hi[k * D + l] = hi;
    }
    for (sc = 0; sc < 3; ++sc) {
        const double f = sc == 0 ? 1.0 : sc == 1 ? 1e-150 : 1e150;
        double hsr[D * D], hsi[D * D];
        int ghost = 0;
        for (i = 0; i < D * D; ++i) { hsr[i] = Hr[i] * f; hsi[i] = Hi[i] * f; }
        rc = hyq_gevp_solve_hermitian(D, hsr, hsi, Sr, Si, 1e-8, &rank, E, Cr, Ci, &cond);
        CHECK(rc == HYQ_OK && rank == N, "rank-deficient GEVP (duplicate + collinear) keeps rank %lu (want 4) at scale %g", (unsigned long)rank, f);
        for (i = 0; rc == HYQ_OK && i < N; ++i) { const double r = relerr(E[i], evA[i] * f); if (r > worst) worst = r; if (!isfinite(E[i])) ghost = 1; }
        for (i = N; rc == HYQ_OK && i < D; ++i) if (E[i] != 0.0) ghost = 1;
        CHECK(rc == HYQ_OK && !ghost, "no NaN / ghost eigenvalues at scale %g", f);
        /* residual and S-orthonormality of returned vectors (scale 1 only, f-scaled residual is relative) */
        for (k = 0; rc == HYQ_OK && k < rank; ++k) {
            double nr = 0.0, nn = 0.0;
            for (i = 0; i < D; ++i) {
                double qr = 0, qi = 0;
                for (j = 0; j < D; ++j) {
                    const double mr = hsr[i * D + j] - E[k] * Sr[i * D + j], mi = hsi[i * D + j] - E[k] * Si[i * D + j];
                    qr += mr * Cr[j * D + k] - mi * Ci[j * D + k]; qi += mr * Ci[j * D + k] + mi * Cr[j * D + k];
                }
                nr += qr * qr + qi * qi;
            }
            for (i = 0; i < D; ++i) for (j = 0; j < D; ++j) {
                const double cr_ = Cr[i * D + k], ci_ = -Ci[i * D + k];
                nn += (cr_ * (Sr[i * D + j] * Cr[j * D + k] - Si[i * D + j] * Ci[j * D + k]) - ci_ * (Sr[i * D + j] * Ci[j * D + k] + Si[i * D + j] * Cr[j * D + k]));
            }
            nr = sqrt(nr) / (fabs(E[k]) > 1.0 ? fabs(E[k]) : 1.0);
            if (sc == 0 && nr > worst_res) worst_res = nr;
            if (sc == 0) CHECK(fabs(nn - 1.0) < 1e-10, "eigenvector %lu is S-normalized (c^dag S c = %.15f)", (unsigned long)k, nn);
        }
    }
    CHECK(worst < 1e-10, "GEVP eigenvalues match the oracle at scales 1, 1e-150, 1e150: worst rel err %.2e", worst);
    CHECK(worst_res < 1e-10, "GEVP residual ||(H - E S) c|| %.2e < 1e-10", worst_res);
    CHECK(cond > 0.0 && isfinite(cond), "cond(S) over kept directions finite: %.3e", cond);
    /* S scaled 1e-150 as well */
    {
        double s2[D * D], s2i[D * D];
        for (i = 0; i < D * D; ++i) { s2[i] = Sr[i] * 1e-150; s2i[i] = Si[i] * 1e-150; }
        rc = hyq_gevp_solve_hermitian(D, Hr, Hi, s2, s2i, 1e-8, &rank, E, NULL, NULL, NULL);
        worst = 0.0;
        for (i = 0; rc == HYQ_OK && i < N; ++i) { const double r = relerr(E[i], evA[i] * 1e150); if (r > worst) worst = r; }
        CHECK(rc == HYQ_OK && rank == N && worst < 1e-10, "S scaled 1e-150 => E scaled 1e150 (rel err %.2e)", worst);
    }
    /* real-only path (Hi = Si = NULL) on a real SPD problem vs oracle of S^-1 H for diagonal S */
    {
        double h2[9] = {2, 1, 0, 1, 3, 1, 0, 1, 4}, s2[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, ev[3], e2[3];
        oracle_eig(3, h2, NULL, ev);
        rc = hyq_gevp_solve_hermitian(3, h2, NULL, s2, NULL, 1e-8, &rank, e2, NULL, NULL, NULL);
        CHECK(rc == HYQ_OK && rank == 3 && fabs(e2[0] - ev[0]) < 1e-12 && fabs(e2[2] - ev[2]) < 1e-12, "real path with NULL imaginary parts");
    }
    /* failure modes */
    {
        double z[4] = {0, 0, 0, 0}, h1[4] = {1, 0, 0, 2}, s1[4] = {1, 0, 0, 1}, e2[2];
        double nan_ = 0.0;
        nan_ = nan_ / nan_;
        CHECK(hyq_gevp_solve_hermitian(2, h1, NULL, z, NULL, 1e-8, &rank, e2, NULL, NULL, NULL) == HYQ_E_NUMERIC && rank == 0, "S == 0 => HYQ_E_NUMERIC, rank 0");
        rc = hyq_gevp_solve_hermitian(2, z, NULL, s1, NULL, 1e-8, &rank, e2, NULL, NULL, NULL);
        CHECK(rc == HYQ_OK && rank == 2 && e2[0] == 0.0 && e2[1] == 0.0, "H == 0 => E == 0 (Trap #30)");
        h1[1] = nan_;
        CHECK(hyq_gevp_solve_hermitian(2, h1, NULL, s1, NULL, 1e-8, &rank, e2, NULL, NULL, NULL) == HYQ_E_NUMERIC, "NaN in H => HYQ_E_NUMERIC");
        h1[1] = 0.0; s1[3] = 1.0 / 0.0 * 0.0 + s1[3]; s1[3] = nan_;
        CHECK(hyq_gevp_solve_hermitian(2, h1, NULL, s1, NULL, 1e-8, &rank, e2, NULL, NULL, NULL) == HYQ_E_NUMERIC, "NaN in S => HYQ_E_NUMERIC");
        s1[3] = 1.0;
        CHECK(hyq_gevp_solve_hermitian(0, h1, NULL, s1, NULL, 1e-8, &rank, e2, NULL, NULL, NULL) == HYQ_E_ARG, "dim 0 => HYQ_E_ARG");
        CHECK(hyq_gevp_solve_hermitian(2, NULL, NULL, s1, NULL, 1e-8, &rank, e2, NULL, NULL, NULL) == HYQ_E_ARG, "NULL H => HYQ_E_ARG");
        CHECK(hyq_gevp_solve_hermitian(2, h1, NULL, s1, NULL, -1.0, &rank, e2, NULL, NULL, NULL) == HYQ_E_ARG, "negative sv_tol => HYQ_E_ARG");
        { /* sv_tol drops a near-null direction (sigma ratio 1e-9) */
            double s3[4] = {1, 0, 0, 1e-9}, h3[4] = {1, 0, 0, 5e-9};
            rc = hyq_gevp_solve_hermitian(2, h3, NULL, s3, NULL, 1e-8, &rank, e2, NULL, NULL, NULL);
            CHECK(rc == HYQ_OK && rank == 1 && fabs(e2[0] - 1.0) < 1e-14, "sigma 1e-9 < sv_tol 1e-8 is dropped (rank %lu)", (unsigned long)rank);
            rc = hyq_gevp_solve_hermitian(2, h3, NULL, s3, NULL, 1e-10, &rank, e2, NULL, NULL, NULL);
            CHECK(rc == HYQ_OK && rank == 2 && fabs(e2[0] - 1.0) < 1e-12 && fabs(e2[1] - 5.0) < 1e-6, "sv_tol 1e-10 keeps it (E = 1, 5)");
        }
    }
}

/* ================================================================== T3 QSE */
static void test_qse(void) {
    hyq_pauli ht[32]; hyq_observable H; double ev[16], vals[64], th[16];
    hyq_owned_circuit *ans = NULL; const hyq_circuit *A; hyq_report rep; hyq_qse_options o;
    hyq_pauli opt[64]; hyq_observable ops[64];
    size_t i, rank = 0; int rc; double cond = 0.0;
    const int32_t n = 2;
    H.terms = ht; H.nterms = heis(n, 1.0, 0.7, 0.3, ht);
    spectrum(&H, n, ev);
    CHECK(hyq_ansatz_ry_cz_new(n, 1, 0, &ans) == HYQ_OK, "ry_cz ansatz");
    A = hyq_owned_circuit_get(ans);
    for (i = 0; i < (size_t)A->nparams; ++i) th[i] = srnd(2.0);
    for (i = 0; i < 16; ++i) { opt[i].x = i & 3; opt[i].z = i >> 2; opt[i].coeff = 1.0; ops[i].nterms = 1; ops[i].terms = &opt[i]; }
    hyq_qse_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.n_states == 2 && o.group_commuting == 1 && o.fold == 1 && o.shots_per_group == 0 && o.sv_tol == 1e-8, "qse defaults");
    o.n_states = 4;
    {   /* all 16 Paulis: span is C^4 -> exact spectrum; rank 4 of 16 */
        hyq_alg *a = hyq_qse_new(A, th, &H, ops, 16, &o);
        rc = run_alg(a, &rep, vals, 64);
        CHECK(rc == HYQ_OK && rep.nvalues == 8, "qse full-span run (nvalues %lu)", (unsigned long)rep.nvalues);
        for (i = 0; rc == HYQ_OK && i < 4; ++i) CHECK(fabs(vals[i] - ev[i]) < 1e-8, "qse full span E_%lu %.12f vs exact %.12f", (unsigned long)i, vals[i], ev[i]);
        CHECK(rc == HYQ_OK && (rep.flags & HYQ_FLAG_EXACT) && rep.error < 1e-8, "exact flag + residual %.2e", rep.error);
        CHECK(a && hyq_qse_diagnostics(a, &rank, &cond) == HYQ_OK && rank == 4, "qse diagnostics rank %lu (16 ops, dim 4)", (unsigned long)rank);
        if (a) a->destroy(a->self);
    }
    {   /* sampled: 4 ops {I, Y0, Y1, Y0Y1} - well conditioned; values finite, sigma > 0, EXACT clear */
        hyq_pauli t4[4] = {{0, 0, 1.0}, {1, 1, 1.0}, {2, 2, 1.0}, {3, 3, 1.0}};
        hyq_observable o4[4];
        hyq_alg *a;
        for (i = 0; i < 4; ++i) { o4[i].nterms = 1; o4[i].terms = &t4[i]; }
        o.shots_per_group = 8192; o.n_states = 2;
        a = hyq_qse_new(A, th, &H, o4, 4, &o);
        rc = run_alg(a, &rep, vals, 64);
        CHECK(rc == HYQ_OK && !(rep.flags & HYQ_FLAG_EXACT) && rep.nvalues >= 2 && vals[rep.nvalues / 2] > 0.0 && isfinite(vals[0]), "sampled qse: EXACT clear, sigma_0 %.3e > 0", rc == HYQ_OK ? vals[rep.nvalues / 2] : -1.0);
        if (a) a->destroy(a->self);
        o.shots_per_group = 0;
        a = hyq_qse_new(A, th, &H, o4, 4, &o);
        {
            double ex[64]; hyq_report r2;
            int rc2 = run_alg(a, &r2, ex, 64);
            CHECK(rc == HYQ_OK && rc2 == HYQ_OK && fabs(vals[0] - ex[0]) < 4.0 * vals[rep.nvalues / 2] + 1e-3, "sampled E_0 %.5f within 4 sigma (%.2e) of exact-mode %.5f", vals[0], vals[rep.nvalues / 2], ex[0]);
        }
        if (a) a->destroy(a->self);
    }
    {   /* identity-only operator: QSE == <H>; no request needed when H is identity */
        hyq_pauli ti = {0, 0, 1.0}, hi = {0, 0, -1.5};
        hyq_observable oi = {1, &ti}, Hi = {1, &hi};
        hyq_alg *a = hyq_qse_new(A, th, &Hi, &oi, 1, &o);
        rc = run_alg(a, &rep, vals, 64);
        CHECK(rc == HYQ_OK && rep.nvalues == 2 && vals[0] == -1.5, "identity H, identity op => E = -1.5 with no quantum items");
        if (a) a->destroy(a->self);
    }
    /* validation */
    {
        hyq_qse_options b = o; hyq_pauli bad = {1ULL << 5, 0, 1.0}; hyq_observable ob = {1, &bad};
        double thn[16]; hyq_alg *a;
        b.fold = 2; CHECK(hyq_qse_new(A, th, &H, ops, 16, &b) == NULL, "even fold rejected");
        b = o; b.struct_size = 3; CHECK(hyq_qse_new(A, th, &H, ops, 16, &b) == NULL, "bad struct_size rejected");
        b = o; b.n_states = 0; CHECK(hyq_qse_new(A, th, &H, ops, 16, &b) == NULL, "n_states 0 rejected");
        b = o; b.sv_tol = -1; CHECK(hyq_qse_new(A, th, &H, ops, 16, &b) == NULL, "negative sv_tol rejected");
        CHECK(hyq_qse_new(A, th, &H, &ob, 1, &o) == NULL, "op mask beyond n rejected");
        CHECK(hyq_qse_new(A, th, &ob, ops, 16, &o) == NULL, "H mask beyond n rejected");
        CHECK(hyq_qse_new(A, NULL, &H, ops, 16, &o) == NULL, "NULL theta with nparams > 0 rejected");
        CHECK(hyq_qse_new(A, th, &H, ops, 0, &o) == NULL, "n_ops 0 rejected");
        for (i = 0; i < (size_t)A->nparams; ++i) thn[i] = th[i];
        thn[0] = 1e308 * 10.0;
        CHECK(hyq_qse_new(A, thn, &H, ops, 16, &o) == NULL, "non-finite bound angle rejected (Trap #48)");
        a = NULL;
        CHECK(hyq_qse_diagnostics(a, &rank, &cond) == HYQ_E_ARG, "diagnostics(NULL) => E_ARG");
    }
    hyq_owned_circuit_destroy(ans);
}

/* ================================================================== T4 NO-QKD */
static void test_noqkd(void) {
    hyq_pauli ht[32]; hyq_observable H; double ev[16], vals[64], th[4][16];
    hyq_owned_circuit *ans[4]; const hyq_circuit *cs[4]; const double *tp[4];
    hyq_report rep; hyq_noqkd_options o;
    size_t i, k; int rc, md;
    const int32_t n = 2;
    H.terms = ht; H.nterms = heis(n, 1.0, 0.7, 0.3, ht);
    spectrum(&H, n, ev);
    for (k = 0; k < 4; ++k) {
        CHECK(hyq_ansatz_ry_cz_new(n, 1, 0, &ans[k]) == HYQ_OK, "ansatz");
        cs[k] = hyq_owned_circuit_get(ans[k]);
        for (i = 0; i < (size_t)cs[k]->nparams; ++i) th[k][i] = srnd(3.0);
        tp[k] = th[k];
    }
    hyq_noqkd_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.n_states == 2 && o.group_commuting == 1 && o.measure_diagonal == 0 && o.fold == 1 && o.sv_tol == 1e-8, "noqkd defaults");
    o.n_states = 4;
    for (md = 0; md < 2; ++md) {
        hyq_alg *a;
        o.measure_diagonal = md;
        a = hyq_noqkd_new(cs, tp, 4, &H, &o);
        rc = run_alg(a, &rep, vals, 64);
        CHECK(rc == HYQ_OK && rep.nvalues == 8, "noqkd 4 generic real states (measure_diagonal %d)", md);
        for (i = 0; rc == HYQ_OK && i < 4; ++i) CHECK(fabs(vals[i] - ev[i]) < 1e-8, "noqkd E_%lu %.12f vs exact %.12f (md %d)", (unsigned long)i, vals[i], ev[i], md);
        if (a) a->destroy(a->self);
    }
    o.measure_diagonal = 0;
    {   /* sampled: 2 states -> 2x2 GEVP; finite, EXACT clear, lowest within 5 sigma of the exact-mode value */
        hyq_alg *a; double ex[64]; hyq_report r2; int rc2;
        o.n_states = 2;
        a = hyq_noqkd_new(cs, tp, 2, &H, &o);
        rc2 = run_alg(a, &r2, ex, 64);
        if (a) a->destroy(a->self);
        o.shots_per_group = 20000;
        a = hyq_noqkd_new(cs, tp, 2, &H, &o);
        rc = run_alg(a, &rep, vals, 64);
        CHECK(rc == HYQ_OK && rc2 == HYQ_OK && !(rep.flags & HYQ_FLAG_EXACT) && rep.nvalues == 4 && vals[2] > 0.0, "sampled noqkd runs, sigma_0 %.3e", rc == HYQ_OK ? vals[2] : -1.0);
        CHECK(rc == HYQ_OK && rc2 == HYQ_OK && fabs(vals[0] - ex[0]) < 5.0 * vals[2] + 1e-3, "sampled noqkd E_0 %.5f vs exact-mode %.5f (sigma %.2e)", vals[0], ex[0], vals[2]);
        if (a) a->destroy(a->self);
        o.shots_per_group = 0;
    }
    /* validation */
    {
        hyq_owned_circuit *w = NULL; const hyq_circuit *mix[2]; hyq_noqkd_options b = o;
        CHECK(hyq_ansatz_ry_cz_new(3, 1, 0, &w) == HYQ_OK, "3Q ansatz");
        mix[0] = cs[0]; mix[1] = hyq_owned_circuit_get(w);
        CHECK(hyq_noqkd_new(mix, tp, 2, &H, &o) == NULL, "mixed widths rejected");
        CHECK(hyq_noqkd_new(cs, NULL, 2, &H, &o) == NULL, "NULL thetas with parameters rejected");
        b.measure_diagonal = 2; CHECK(hyq_noqkd_new(cs, tp, 2, &H, &b) == NULL, "measure_diagonal 2 rejected");
        CHECK(hyq_noqkd_new(cs, tp, 0, &H, &o) == NULL, "0 states rejected");
        hyq_owned_circuit_destroy(w);
    }
    for (k = 0; k < 4; ++k) hyq_owned_circuit_destroy(ans[k]);
}

/* ================================================================== T5 VQD / SSVQE */
static void test_vqd(void) {
    hyq_pauli ht[32]; hyq_observable H; double ev[16], vals[256];
    hyq_owned_circuit *ans = NULL; const hyq_circuit *A; hyq_report rep; hyq_vqd_options o;
    int mode, rc; size_t i;
    const int32_t n = 3;
    H.terms = ht; H.nterms = heis(n, 1.0, 0.7, 0.3, ht);
    spectrum(&H, n, ev);
    CHECK(hyq_ansatz_ry_cz_new(n, 8, 0, &ans) == HYQ_OK, "ry_cz 8 bonds");
    A = hyq_owned_circuit_get(ans);
    hyq_vqd_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.n_states == 2 && o.overlap_mode == HYQ_EXCITED_OVERLAP_ADJOINT && o.group_commuting == 1 && o.default_opt_kind == 1 &&
          o.max_evals_per_state == 300 && o.beta_default == 0.0 && !o.betas && !o.init_thetas, "vqd defaults");
    o.n_states = 3; o.max_evals_per_state = 6000; o.seed = 11; o.default_opt_kind = 3; /* CMA-ES: COBYLA can stall on the 3rd state */
    for (mode = 1; mode <= 3; ++mode) {
        hyq_alg *a; double mo = -1.0;
        o.overlap_mode = mode;
        a = hyq_vqd_new(A, &H, NULL, &o);
        rc = run_alg(a, &rep, vals, 256);
        CHECK(rc == HYQ_OK && rep.nvalues == (size_t)(3 + 3 * A->nparams), "vqd mode %d runs (nvalues %lu)", mode, (unsigned long)rep.nvalues);
        for (i = 0; rc == HYQ_OK && i < 3; ++i) CHECK(fabs(vals[i] - ev[i]) < 2e-3, "vqd mode %d E_%lu %.6f vs exact %.6f", mode, (unsigned long)i, vals[i], ev[i]);
        CHECK(a && hyq_vqd_max_overlap(a, &mo) == HYQ_OK && mo < 5e-3, "vqd mode %d max overlap %.2e < 5e-3", mode, mo);
        if (a) a->destroy(a->self);
    }
    {   /* sampled destructive-swap / adjoint COUNTS paths run and stay finite */
        hyq_alg *a; double mo = -1.0;
        o.n_states = 2; o.overlap_mode = HYQ_EXCITED_OVERLAP_DESTRUCTIVE_SWAP; o.shots_per_group = 4096; o.max_evals_per_state = 60; o.default_opt_kind = 2;
        a = hyq_vqd_new(A, &H, NULL, &o);
        rc = run_alg(a, &rep, vals, 256);
        CHECK(rc == HYQ_OK && !(rep.flags & HYQ_FLAG_EXACT) && isfinite(vals[0]) && isfinite(vals[1]) && rep.error > 0.0, "sampled DSWAP vqd (SPSA) runs; error %.2e", rep.error);
        CHECK(a && hyq_vqd_max_overlap(a, &mo) == HYQ_OK && isfinite(mo), "sampled max overlap finite");
        if (a) a->destroy(a->self);
        o.overlap_mode = HYQ_EXCITED_OVERLAP_ADJOINT; o.default_opt_kind = 3;
        a = hyq_vqd_new(A, &H, NULL, &o);
        rc = run_alg(a, &rep, vals, 256);
        CHECK(rc == HYQ_OK && isfinite(vals[0]) && isfinite(vals[1]), "sampled ADJOINT (COUNTS) vqd (CMA-ES) runs");
        if (a) a->destroy(a->self);
        o.shots_per_group = 0; o.default_opt_kind = 3;
    }
    {   /* validation */
        hyq_vqd_options b; double bb[2] = {1.0, -1.0};
        hyq_owned_circuit *z = NULL; hyq_op xop; hyq_circuit zc;
        hyq_vqd_options_init(&b);
        b.overlap_mode = 4; CHECK(hyq_vqd_new(A, &H, NULL, &b) == NULL, "overlap_mode 4 rejected");
        hyq_vqd_options_init(&b); b.n_states = 3; b.betas = bb; CHECK(hyq_vqd_new(A, &H, NULL, &b) == NULL, "negative beta rejected");
        hyq_vqd_options_init(&b); b.default_opt_kind = 0; CHECK(hyq_vqd_new(A, &H, NULL, &b) == NULL, "default_opt_kind 0 rejected");
        hyq_vqd_options_init(&b); b.n_states = 9; CHECK(hyq_vqd_new(A, &H, NULL, &b) == NULL, "n_states > 2^n rejected");
        hyq_vqd_options_init(&b); b.beta_default = -1.0; CHECK(hyq_vqd_new(A, &H, NULL, &b) == NULL, "negative beta_default rejected");
        memset(&xop, 0, sizeof(xop)); xop.gate = HYQ_X; xop.q[0] = 0; xop.q[1] = -1; xop.a[0].param = xop.a[1].param = xop.a[2].param = -1;
        zc.id = 9; zc.nqubits = 3; zc.nparams = 0; zc.nops = 1; zc.ops = &xop;
        hyq_vqd_options_init(&b);
        CHECK(hyq_vqd_new(&zc, &H, NULL, &b) == NULL, "nparams 0 ansatz rejected");
        (void)z;
    }
    hyq_owned_circuit_destroy(ans);
}

static void test_ssvqe(void) {
    hyq_pauli ht[32]; hyq_observable H; double ev[16], vals[256], x0[32];
    hyq_owned_circuit *ans = NULL; const hyq_circuit *A; hyq_report rep; hyq_ssvqe_options o;
    hyq_cmaes_options co; hyq_opt *opt; int rc; size_t i;
    const int32_t n = 3;
    double w[3] = {3, 2, 1}, wbad[2] = {2, 2};
    uint64_t bs_dup[2] = {1, 1}, bs_big[2] = {0, 8};
    H.terms = ht; H.nterms = heis(n, 1.0, 0.7, 0.3, ht);
    spectrum(&H, n, ev);
    CHECK(hyq_ansatz_ry_cz_new(n, 12, 0, &ans) == HYQ_OK, "ansatz (12 bonds: SSVQE needs one unitary for 3 states)");
    A = hyq_owned_circuit_get(ans);
    for (i = 0; i < (size_t)A->nparams; ++i) x0[i] = srnd(0.5);
    hyq_cmaes_options_init(&co); co.max_evals = 20000; co.seed = 3;
    opt = hyq_cmaes_new((size_t)A->nparams, x0, &co);
    hyq_ssvqe_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.n_states == 2 && o.group_commuting == 1 && !o.weights && !o.basis_states, "ssvqe defaults");
    o.n_states = 3; o.weights = w;
    {
        hyq_alg *a = hyq_ssvqe_new(A, &H, opt, &o);
        rc = run_alg(a, &rep, vals, 256);
        CHECK(rc == HYQ_OK && rep.nvalues == (size_t)(3 + A->nparams), "ssvqe runs");
        for (i = 0; rc == HYQ_OK && i < 3; ++i) CHECK(fabs(vals[i] - ev[i]) < 2e-3, "ssvqe E_%lu %.6f vs exact %.6f", (unsigned long)i, vals[i], ev[i]);
        if (a) a->destroy(a->self);
    }
    o.n_states = 2; o.weights = wbad; CHECK(hyq_ssvqe_new(A, &H, opt, &o) == NULL, "weights [2, 2] rejected");
    o.weights = NULL; o.basis_states = bs_dup; CHECK(hyq_ssvqe_new(A, &H, opt, &o) == NULL, "duplicate basis states rejected");
    o.basis_states = bs_big; CHECK(hyq_ssvqe_new(A, &H, opt, &o) == NULL, "basis state >= 2^n rejected");
    o.basis_states = NULL; CHECK(hyq_ssvqe_new(A, &H, NULL, &o) == NULL, "NULL optimizer rejected");
    opt->destroy(opt->self);
    hyq_owned_circuit_destroy(ans);
}

/* ================================================================== Re-Strike #1 regressions (Carbon r023b audit) */
/* scripted backend: AVERAGES items get mean 0.1 / var 1e-4 per observable; COUNTS items get the reply cmode selects */
typedef struct {
    hyq_backend base;
    int cmode; unsigned cbits;
    double mv[64][16], vv[64][16];
    uint64_t keys[64][2], cnts[64][2];
    hyq_result res[64];
    hyq_reply rep;
} xs_be;
static int xs_run(void *self, const hyq_request *req, const hyq_reply **out) {
    xs_be *b = (xs_be *)self;
    size_t i, o;
    if (req->nitems > 64) return HYQ_E_ARG;
    for (i = 0; i < req->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        hyq_result *r = &b->res[i];
        memset(r, 0, sizeof(*r));
        if (it->kind == HYQ_COUNTS) {
            const uint64_t sh = it->shots;
            b->keys[i][0] = 0; b->keys[i][1] = 1; b->cnts[i][0] = sh - 10; b->cnts[i][1] = 10;
            r->nkeys = 2; r->keys = b->keys[i]; r->counts = b->cnts[i];
            if (b->cmode == 1) b->keys[i][1] = 1ULL << b->cbits;
            if (b->cmode == 2) { b->cnts[i][0] = sh; b->cnts[i][1] = 0; }
            if (b->cmode == 3) b->cnts[i][0] = sh - 11;
            if (b->cmode == 4) { b->keys[i][0] = 1; b->keys[i][1] = 0; }
            if (b->cmode == 5) { r->nkeys = 0; r->keys = NULL; r->counts = NULL; }
        } else {
            if (it->nobs > 16) return HYQ_E_ARG;
            for (o = 0; o < it->nobs; ++o) { b->mv[i][o] = 0.1; b->vv[i][o] = 1e-4; }
            r->mean = b->mv[i]; r->var = b->vv[i];
        }
    }
    b->rep.request_id = req->id; b->rep.nitems = req->nitems; b->rep.results = req->nitems ? b->res : NULL; /* empty reply: NULL */
    *out = &b->rep;
    return HYQ_OK;
}
static const char *xs_err(void *self) { (void)self; return "scripted"; }
static void xs_destroy(void *self) { (void)self; }

static void test_restrike1(void) {
    hyq_pauli ht[32]; hyq_observable H;
    hyq_owned_circuit *ans = NULL; const hyq_circuit *A;
    double vals[256];
    hyq_report rep;
    int rc;
    size_t i;
    const int32_t n = 2;
    H.terms = ht; H.nterms = heis(n, 1.0, 0.7, 0.3, ht);
    CHECK(hyq_ansatz_ry_cz_new(n, 2, 0, &ans) == HYQ_OK, "rs1: ry_cz ansatz");
    A = hyq_owned_circuit_get(ans);
    {   /* BLOCKER-01: identity-only H -> zero energy items; VQD / SSVQE run clean under UBSan (no NULL + 0) */
        hyq_pauli id = {0, 0, 0.5}; hyq_observable Hi = {1, &id};
        hyq_vqd_options o; hyq_alg *a;
        hyq_vqd_options_init(&o); o.n_states = 2; o.max_evals_per_state = 20; o.beta_default = 1.0;
        a = hyq_vqd_new(A, &Hi, NULL, &o);
        rc = run_alg(a, &rep, vals, 256);
        CHECK(rc == HYQ_OK && fabs(vals[0] - 0.5) < 1e-15 && fabs(vals[1] - 0.5) < 1e-15, "rs1: VQD with H = 0.5 I (rc %d)", rc);
        if (a) a->destroy(a->self);
        {   /* same through a backend that answers an empty request with results == NULL */
            xs_be sb;
            memset(&sb, 0, sizeof(sb));
            sb.base.abi = HYQ_ABI; sb.base.self = &sb; sb.base.run = xs_run; sb.base.error = xs_err; sb.base.destroy = xs_destroy;
            o.n_states = 1;
            a = hyq_vqd_new(A, &Hi, NULL, &o);
            rc = a ? hyq_run(a, &sb.base, NULL, NULL) : -99;
            CHECK(rc == HYQ_OK && a->report(a->self, &rep) == HYQ_OK && fabs(rep.values[0] - 0.5) < 1e-15, "rs1: VQD H = 0.5 I, NULL empty reply (rc %d)", rc);
            if (a) a->destroy(a->self);
            o.n_states = 2;
        }
        {
            hyq_ssvqe_options so; hyq_opt *op; hyq_cobyla_options co; double x0[16] = {0};
            hyq_ssvqe_options_init(&so);
            hyq_cobyla_options_init(&co); co.max_evals = 20;
            op = hyq_cobyla_new((size_t)A->nparams, x0, &co);
            a = op ? hyq_ssvqe_new(A, &Hi, op, &so) : NULL;
            rc = run_alg(a, &rep, vals, 256);
            CHECK(rc == HYQ_OK && fabs(vals[0] - 0.5) < 1e-15, "rs1: SSVQE with H = 0.5 I (rc %d)", rc);
            if (a) a->destroy(a->self);
            if (op) op->destroy(op->self);
        }
    }
    {   /* BLOCKER-02: S negative semidefinite / indefinite is refused, never ghost eigenvalues */
        const double I2[4] = {1, 0, 0, 1};
        double E[3], c = 0.0; size_t r = 0;
        const double S1[4] = {-1, 0, 0, 1e-11}, S2[4] = {1, 0, 0, -2}, S3[4] = {1, 0, 0, 1e-11};
        int k, nsd_ok = 1, psd_ok = 1;
        CHECK(hyq_gevp_solve_hermitian(2, I2, NULL, S1, NULL, 1e-8, &r, E, NULL, NULL, &c) == HYQ_E_NUMERIC, "rs1: S = diag(-1, 1e-11) refused");
        CHECK(hyq_gevp_solve_hermitian(2, I2, NULL, S2, NULL, 1e-8, &r, E, NULL, NULL, &c) == HYQ_E_NUMERIC, "rs1: S = diag(1, -2) refused");
        CHECK(hyq_gevp_solve_hermitian(2, I2, NULL, S3, NULL, 1e-8, &r, E, NULL, NULL, &c) == HYQ_OK && r == 1 && fabs(E[0] - 1.0) < 1e-14,
              "rs1: S = diag(1, 1e-11) keeps rank 1");
        for (k = 0; k < 20; ++k) { /* +-(v v^dag), v complex random, dim 3, rank 1 */
            double vr[3], vi[3], Sr[9], Si[9], Hr[9], Hi[9]; size_t a2, b2;
            for (a2 = 0; a2 < 3; ++a2) { vr[a2] = srnd(1.0); vi[a2] = srnd(1.0); }
            for (a2 = 0; a2 < 3; ++a2)
                for (b2 = 0; b2 < 3; ++b2) {
                    Sr[a2 * 3 + b2] = vr[a2] * vr[b2] + vi[a2] * vi[b2]; Si[a2 * 3 + b2] = vi[a2] * vr[b2] - vr[a2] * vi[b2];
                    Hr[a2 * 3 + b2] = a2 == b2 ? 1.0 + (double)a2 : 0.0; Hi[a2 * 3 + b2] = 0.0;
                }
            if (hyq_gevp_solve_hermitian(3, Hr, Hi, Sr, Si, 1e-8, &r, E, NULL, NULL, &c) != HYQ_OK || r != 1 || !(fabs(E[0]) < 10.0)) psd_ok = 0;
            for (a2 = 0; a2 < 9; ++a2) { Sr[a2] = -Sr[a2]; Si[a2] = -Si[a2]; }
            if (hyq_gevp_solve_hermitian(3, Hr, Hi, Sr, Si, 1e-8, &r, E, NULL, NULL, &c) != HYQ_E_NUMERIC) nsd_ok = 0;
        }
        CHECK(psd_ok, "rs1: 20 random rank-1 PSD S: rank 1, bounded E");
        CHECK(nsd_ok, "rs1: 20 random rank-1 negative semidefinite S: HYQ_E_NUMERIC");
    }
    {   /* BLOCKER-03: QSE scale invariance at ||H|| = 1e180 (exact residual finite; sampled sigma scales, never 0) */
        hyq_pauli h180[32]; hyq_observable H180; hyq_pauli t4[4] = {{0, 0, 1.0}, {1, 1, 1.0}, {2, 2, 1.0}, {3, 3, 1.0}};
        hyq_observable o4[4]; hyq_qse_options o; double th[16], v0[8], v1[8]; int smp;
        for (i = 0; i < H.nterms; ++i) { h180[i] = ht[i]; h180[i].coeff *= 1e180; }
        H180.terms = h180; H180.nterms = H.nterms;
        for (i = 0; i < 4; ++i) { o4[i].nterms = 1; o4[i].terms = &t4[i]; }
        for (i = 0; i < (size_t)A->nparams; ++i) th[i] = 0.3 + 0.1 * (double)i;
        for (smp = 0; smp < 2; ++smp) {
            hyq_backend *b0 = hyq_ref_statevector_new(5), *b1 = hyq_ref_statevector_new(5);
            hyq_alg *a0, *a1; hyq_report r0, r1; int rc0, rc1;
            hyq_qse_options_init(&o); o.n_states = 2; o.shots_per_group = smp ? 8192 : 0;
            a0 = hyq_qse_new(A, th, &H, o4, 4, &o); a1 = hyq_qse_new(A, th, &H180, o4, 4, &o);
            rc0 = a0 ? hyq_run(a0, b0, NULL, NULL) : -99; rc1 = a1 ? hyq_run(a1, b1, NULL, NULL) : -99;
            if (rc0 == HYQ_OK) rc0 = a0->report(a0->self, &r0);
            if (rc1 == HYQ_OK) rc1 = a1->report(a1->self, &r1);
            CHECK(rc0 == HYQ_OK && rc1 == HYQ_OK && r1.nvalues == 4, "rs1: QSE %s at 1 and 1e180 (rc %d, %d)", smp ? "sampled" : "exact", rc0, rc1);
            if (rc0 == HYQ_OK && rc1 == HYQ_OK) {
                memcpy(v0, r0.values, 4 * sizeof(double)); memcpy(v1, r1.values, 4 * sizeof(double));
                CHECK(isfinite(r1.error), "rs1: %s residual at 1e180 finite (%.3e)", smp ? "sampled" : "exact", r1.error);
                for (i = 0; i < 2; ++i) CHECK(relerr(v1[i], 1e180 * v0[i]) < 1e-12, "rs1: %s E_%lu scales by 1e180", smp ? "sampled" : "exact", (unsigned long)i);
                if (smp) for (i = 2; i < 4; ++i)
                    CHECK(v0[i] > 0.0 && isfinite(v1[i]) && relerr(v1[i], 1e180 * v0[i]) < 1e-12,
                          "rs1: sampled sigma_%lu scales by 1e180 (%.6e vs %.6e)", (unsigned long)(i - 2), v1[i], 1e180 * v0[i]);
            }
            if (a0) a0->destroy(a0->self);
            if (a1) a1->destroy(a1->self);
            b0->destroy(b0->self); b1->destroy(b1->self);
        }
    }
    {   /* BLOCKER-04: malformed COUNTS overlap replies are backend faults (Traps #19 / #31) */
        static const char *nm[6] = {"valid", "key out of range", "zero count", "total != shots", "descending keys", "empty"};
        int mode, cm;
        for (mode = 1; mode <= 2; ++mode)
            for (cm = 0; cm < 6; ++cm) {
                xs_be sb; hyq_vqd_options o; hyq_alg *a;
                memset(&sb, 0, sizeof(sb));
                sb.base.abi = HYQ_ABI; sb.base.self = &sb; sb.base.run = xs_run; sb.base.error = xs_err; sb.base.destroy = xs_destroy;
                sb.cmode = cm; sb.cbits = mode == 2 ? 2u * (unsigned)n : (unsigned)n;
                hyq_vqd_options_init(&o); o.n_states = 2; o.max_evals_per_state = 8; o.shots_per_group = 200; o.overlap_mode = mode;
                a = hyq_vqd_new(A, &H, NULL, &o);
                rc = a ? hyq_run(a, &sb.base, NULL, NULL) : -99;
                if (cm == 0) CHECK(rc == HYQ_OK, "rs1: VQD overlap mode %d COUNTS %s (rc %d)", mode, nm[cm], rc);
                else CHECK(rc == HYQ_E_BACKEND, "rs1: VQD overlap mode %d COUNTS %s -> HYQ_E_BACKEND (rc %d)", mode, nm[cm], rc);
                if (a) a->destroy(a->self);
            }
    }
    {   /* MEDIUM-01: NaN in an unused ref_theta slot is refused */
        hyq_op op1; hyq_circuit rc1; double th2[2] = {0.3, NAN};
        hyq_pauli t1 = {0, 0, 1.0}; hyq_observable o1 = {1, &t1}; hyq_qse_options o;
        memset(&op1, 0, sizeof(op1)); op1.gate = HYQ_RY; op1.q[0] = 0; op1.q[1] = -1;
        op1.a[0].param = 0; op1.a[0].scale = 1.0; op1.a[1].param = -1; op1.a[2].param = -1;
        rc1.id = 0x23B0001; rc1.nqubits = 2; rc1.nparams = 2; rc1.nops = 1; rc1.ops = &op1;
        hyq_qse_options_init(&o);
        CHECK(hyq_qse_new(&rc1, th2, &H, &o1, 1, &o) == NULL, "rs1: NaN in unused ref_theta slot refused");
        th2[1] = 0.0;
        { hyq_alg *a = hyq_qse_new(&rc1, th2, &H, &o1, 1, &o); CHECK(a != NULL, "rs1: same ref with finite unused slot accepted"); if (a) a->destroy(a->self); }
    }
    {   /* MEDIUM-02 / -03 */
        hyq_vqd_options o; hyq_alg *a; double mo = -1.0, x0[16] = {0};
        hyq_cobyla_options co; hyq_opt *op, crippled; hyq_opt *two[2];
        hyq_vqd_options_init(&o); o.n_states = 2; o.max_evals_per_state = 10;
        a = hyq_vqd_new(A, &H, NULL, &o);
        CHECK(a && hyq_vqd_max_overlap(a, &mo) == HYQ_E_ARG, "rs1: max_overlap before the run -> HYQ_E_ARG");
        if (a) a->destroy(a->self);
        hyq_cobyla_options_init(&co); co.max_evals = 10;
        op = hyq_cobyla_new((size_t)A->nparams, x0, &co);
        two[0] = two[1] = op;
        CHECK(op && hyq_vqd_new(A, &H, two, &o) == NULL, "rs1: the same optimizer for two states refused");
        if (op) {
            crippled = *op; crippled.best = NULL; two[1] = &crippled;
            CHECK(hyq_vqd_new(A, &H, two, &o) == NULL, "rs1: optimizer without best() refused");
            {
                hyq_ssvqe_options so; hyq_alg *ok_;
                hyq_ssvqe_options_init(&so);
                ok_ = hyq_ssvqe_new(A, &H, op, &so);
                CHECK(ok_ != NULL, "rs1: SSVQE with a complete optimizer accepted");
                if (ok_) ok_->destroy(ok_->self);
                crippled = *op; crippled.error = NULL;
                CHECK(hyq_ssvqe_new(A, &H, &crippled, &so) == NULL, "rs1: SSVQE optimizer without error() refused");
            }
            op->destroy(op->self);
        }
        {
            hyq_pauli big[1] = {{1, 0, 1e308}}; hyq_observable Hb = {1, big}; /* l1 finite, 2.5 * l1 overflows */
            CHECK(hyq_vqd_new(A, &Hb, NULL, &o) == NULL, "rs1: default beta 2.5 * l1 + 1 overflowing refused");
        }
    }
    hyq_owned_circuit_destroy(ans);
}

int main(void) {
    g_be = hyq_ref_statevector_new(7);
    test_pmul();
    test_gevp();
    test_qse();
    test_noqkd();
    test_vqd();
    test_ssvqe();
    test_restrike1();
    g_be->destroy(g_be->self);
    printf("%s: %ld checks, %d failures\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
