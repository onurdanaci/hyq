/* c_hydraulic_vqls.c - linearized nodal-head solve of a small water distribution network with hyq VQLS.

   8 junctions (3 qubits), EPANET-style: the steady-state head equations are linearized around an operating point
   (Darcy-Weisbach pipe conductances g_ij, linearized pressure-dependent leakage at each junction, one reservoir
   connection). A booster pump on pipe 2 -> 3 adds a head-gain term only to row 3, so A is non-symmetric.
   Solves A h = d (demands) three ways and prints the exact residual of each:
     1. hyq VQLS raw (refine_passes 0) and refined (refine_passes 8), 2000 shots per setting, reference statevector;
     2. an untrained control (max_iters 0) drawn repeatedly until it spends the same circuits as the raw solve;
     3. a classical Gaussian-elimination reference (exact A^-1 d) used only to score.
   Exit code 0 only if raw <= 0.05, refined <= 1e-6, and the raw solve beats every untrained draw.
   Public headers only: ../include/hyq/core.h and alg.h. C99. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hyq/alg.h"
#include "hyq/core.h"

#define N 8

static void network(double (*A)[N], double *d) {
    static const struct { int i, j; double g; } pipe[] = {
        {0, 1, 0.80}, {1, 2, 0.60}, {2, 3, 0.70}, {3, 4, 0.50}, {4, 5, 0.65},
        {5, 6, 0.55}, {6, 7, 0.75}, {7, 0, 0.45}, {1, 5, 0.40}, {2, 6, 0.35}};
    static const double leak[N] = {1.6, 1.5, 1.4, 1.7, 1.5, 1.6, 1.4, 1.5};  /* linearized emitter coefficients */
    static const double demand[N] = {0.9, 0.4, -0.2, 0.7, 0.3, -0.5, 0.35, 0.15};
    size_t k;
    int i;
    memset(A, 0, sizeof(double) * N * N);
    for (k = 0; k < sizeof(pipe) / sizeof(pipe[0]); ++k) {
        A[pipe[k].i][pipe[k].i] += pipe[k].g; A[pipe[k].j][pipe[k].j] += pipe[k].g;
        A[pipe[k].i][pipe[k].j] -= pipe[k].g; A[pipe[k].j][pipe[k].i] -= pipe[k].g;
    }
    for (i = 0; i < N; ++i) { A[i][i] += leak[i]; d[i] = demand[i]; }
    A[0][0] += 1.0;    /* reservoir at junction 0 (fixed head folded into d[0]) */
    A[3][2] -= 0.30;   /* booster pump 2 -> 3: head gain proportional to suction head, row 3 only */
}

static double residual(double (*A)[N], const double *d, const double *x) {
    double num = 0.0, den = 0.0;
    int i, j;
    for (i = 0; i < N; ++i) {
        double r = -d[i];
        for (j = 0; j < N; ++j) r += A[i][j] * x[j];
        num += r * r; den += d[i] * d[i];
    }
    return sqrt(num / den);
}

static int gauss(double (*M)[N], double *b) { /* partial pivoting; M, b overwritten, solution in b */
    int c, r, k;
    for (c = 0; c < N; ++c) {
        int p = c;
        for (r = c + 1; r < N; ++r) if (fabs(M[r][c]) > fabs(M[p][c])) p = r;
        if (fabs(M[p][c]) < 1e-14) return -1;
        if (p != c) { double t; for (k = 0; k < N; ++k) { t = M[c][k]; M[c][k] = M[p][k]; M[p][k] = t; } t = b[c]; b[c] = b[p]; b[p] = t; }
        for (r = c + 1; r < N; ++r) {
            double f = M[r][c] / M[c][c];
            for (k = c; k < N; ++k) M[r][k] -= f * M[c][k];
            b[r] -= f * b[c];
        }
    }
    for (r = N - 1; r >= 0; --r) {
        for (k = r + 1; k < N; ++k) b[r] -= M[r][k] * b[k];
        b[r] /= M[r][r];
    }
    return 0;
}

typedef struct { double res; uint64_t circuits, shots; uint32_t flags; int ok; } outcome;

static outcome solve(const hyq_csr *csr, double (*A)[N], const double *d, int refine, int max_iters, uint64_t seed,
                     double *x_out) {
    outcome o = {0.0, 0, 0, 0, 0};
    hyq_vqls_options vo;
    hyq_alg *alg;
    hyq_backend *be;
    hyq_cost cost;
    hyq_report rep;
    hyq_vqls_options_init(&vo);
    vo.shots_per_setting = 2000; vo.refine_passes = refine; vo.seed = seed;
    if (max_iters >= 0) vo.max_iters = max_iters;
    alg = hyq_vqls_new(csr, d, &vo);
    be = hyq_ref_statevector_new(seed);
    if (!alg || !be) { fprintf(stderr, "constructor returned NULL\n"); goto done; }
    memset(&cost, 0, sizeof(cost));
    if (hyq_run(alg, be, NULL, &cost) != HYQ_OK || alg->report(alg->self, &rep) != HYQ_OK || rep.nvalues != N) {
        fprintf(stderr, "VQLS failed: %s\n", alg->error(alg->self));
        goto done;
    }
    memcpy(x_out, rep.values, sizeof(double) * N);
    o.res = residual(A, d, rep.values); o.circuits = cost.circuits; o.shots = cost.shots; o.flags = rep.flags; o.ok = 1;
done:
    if (alg) alg->destroy(alg->self);
    if (be) be->destroy(be->self);
    return o;
}

static double fidelity(const double *a, const double *b) {
    double ab = 0.0, aa = 0.0, bb = 0.0;
    int i;
    for (i = 0; i < N; ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
    return ab * ab / (aa * bb);
}

int main(void) {
    double A[N][N], M[N][N], d[N], xe[N], x_raw[N], x_ref[N], x_c[N], vals[N * N];
    size_t row_ptr[N + 1], nnz = 0;
    int32_t col[N * N];
    hyq_csr csr;
    outcome raw, ref, ctl;
    double best_ctl = 1e300;
    uint64_t spent = 0, seed = 100;
    int i, j, draws = 0, pass;

    network(A, d);
    for (i = 0; i < N; ++i) {
        row_ptr[i] = nnz;
        for (j = 0; j < N; ++j) if (A[i][j] != 0.0) { col[nnz] = j; vals[nnz] = A[i][j]; ++nnz; }
    }
    row_ptr[N] = nnz;
    csr.nrows = N; csr.ncols = N; csr.row_ptr = row_ptr; csr.col_ind = col; csr.values = vals;
    memcpy(M, A, sizeof(M)); memcpy(xe, d, sizeof(xe));
    if (gauss(M, xe) != 0) { fprintf(stderr, "singular network\n"); return 1; }

    raw = solve(&csr, A, d, 0, -1, 5, x_raw);
    ref = solve(&csr, A, d, 8, -1, 5, x_ref);
    if (!raw.ok || !ref.ok) return 1;
    while (spent < raw.circuits) {  /* equal-circuit untrained control */
        ctl = solve(&csr, A, d, 0, 0, seed++, x_c);
        if (!ctl.ok) return 1;
        spent += ctl.circuits; ++draws;
        if (ctl.res < best_ctl) best_ctl = ctl.res;
    }
    printf("hydraulic network: %d junctions (3 qubits), %lu nonzeros, non-symmetric (pump row 3)\n", N, (unsigned long)nnz);
    printf("| solver | residual ||Ah-d||/||d|| | fidelity vs A^-1 d | circuits | shots | flags | qpu_equivalent |\n");
    printf("| VQLS raw (refine 0) | %.3e | %.6f | %lu | %lu | 0x%x | %s |\n", raw.res, fidelity(x_raw, xe),
           (unsigned long)raw.circuits, (unsigned long)raw.shots, raw.flags,
           raw.flags & (HYQ_FLAG_EXACT | HYQ_FLAG_SYNTHETIC_SHOTS) ? "no" : "yes");
    printf("| VQLS refined (refine 8) | %.3e | %.9f | %lu | %lu | 0x%x | %s |\n", ref.res, fidelity(x_ref, xe),
           (unsigned long)ref.circuits, (unsigned long)ref.shots, ref.flags,
           ref.flags & (HYQ_FLAG_EXACT | HYQ_FLAG_SYNTHETIC_SHOTS) ? "no" : "yes");
    printf("| untrained control, best of %d draws | %.3e | - | %lu | - | - | - |\n", draws, best_ctl, (unsigned long)spent);
    printf("| classical Gaussian elimination | %.3e | 1 | 0 | 0 | - | - |\n", residual(A, d, xe));
    printf("junction heads (refined VQLS vs exact):");
    for (i = 0; i < N; ++i) printf(" %.4f/%.4f", x_ref[i], xe[i]);
    printf("\n");
    pass = raw.res <= 0.05 && ref.res <= 1e-6 && raw.res < best_ctl;
    printf("%s\n", pass ? "PASS c_hydraulic_vqls" : "FAIL c_hydraulic_vqls");
    return pass ? 0 : 1;
}
