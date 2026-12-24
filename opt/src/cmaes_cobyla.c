/* opt/src/cmaes_cobyla.c - ask/tell CMA-ES and COBYLA (r011).
   Pure C99 against frozen include/hyq/{core,opt}.h (HYQ_ABI = 3); no mutable global state.

   hyq_cmaes_new: (mu/mu_w, lambda)-CMA-ES (Hansen's tutorial constants, safe for n = 1, lambda = 2).
     Samples z ~ N(0, I) by stateless SplitMix64 Box-Muller keyed on (seed, generation, i, j); y = B (D .* z),
     x = m + sigma y. tell() ranks with the total order (value, index), so flat plateaus give identical trajectories
     under any sort. The generation update is computed in scratch and committed only when every entry is finite.
     B, D come from a scale-safe symmetric Jacobi decomposition of C (normalized by max |C|, tiny pivots skipped,
     eigenvalues floored at 1e-20 max eig), refreshed on the standard lazy schedule: every lambda / ((c1 + cmu) n 10)
     evaluations (eig_age advances by lambda per generation).
   hyq_cobyla_new: unconstrained Powell two-radius (Delta, rho) simplex trust region on a linear model. One point
     per ask/tell. Vertices X_0..X_n with F_0 <= F_k; S = rows (X_k - X_0), dual normals v_k = columns of S^-1
     (altitude h_k = 1 / |v_k|), gradient g = S^-1 (F_k - F_0). Model quantities use half-differences scaled by
     their max |.| (Trap #30), so F up to +-DBL_MAX neither overflows nor changes the trajectory under power-of-2
     rescaling. S is factored as D S^ with D = diag(row max |.|) kept apart, so M^ = S^-1 D stays O(1) even for
     subnormal rho (1/rho never formed). A failed trust-region step leaves Delta < rho. A geometry repair re-opens
     Delta = rho (Powell's retry) only while fewer than CB_RETRY trust-region steps at this rho have failed to improve
     F_0; after that the next planning step either repairs geometry (at most 2n + 2 in a row) or reduces rho, which
     rules out TR <-> GEOM cycles. A step that x + d cannot represent (|x| >> rho) ends the run with HYQ_DONE. */
#include "hyq/opt.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CC_PI 3.14159265358979323846
#define CC_MAXN 1024
#define CC_SWEEPS 64

enum { CC_ASK, CC_TELL, CC_DONE, CC_FAILED };

static uint64_t cc_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
/* N(0, 1) keyed on (seed, gen, i, j): u1 = (u52 + 0.5) 2^-52 in (0, 1) exactly (max 1 - 2^-53), u2 = u53 2^-53 in [0, 1) */
static double cc_gauss(uint64_t seed, uint64_t gen, uint64_t i, uint64_t j) {
    uint64_t h = cc_mix(seed ^ 0x434D41455331ULL), h2;
    double u1, u2;
    h = cc_mix(h ^ gen); h = cc_mix(h ^ i); h = cc_mix(h ^ j);
    h2 = cc_mix(h ^ 0x426F784D756C6CULL);
    u1 = ((double)(h >> 12) + 0.5) * (1.0 / 4503599627370496.0);
    u2 = (double)(h2 >> 11) * (1.0 / 9007199254740992.0);
    return sqrt(-2.0 * log(u1)) * cos(2.0 * CC_PI * u2);
}
/* scale-safe 2-norm; NaN anywhere => NaN, Inf anywhere => Inf */
static double cc_norm(const double *x, size_t n) {
    double mx = 0.0, acc = 0.0; size_t i;
    for (i = 0; i < n; ++i) { if (isnan(x[i])) return x[i]; if (fabs(x[i]) > mx) mx = fabs(x[i]); }
    if (!(mx > 0.0) || !isfinite(mx)) return mx;
    for (i = 0; i < n; ++i) { const double t = x[i] / mx; acc += t * t; }
    return mx * sqrt(acc);
}
/* symmetric Jacobi (A destroyed): eigenvalues w, eigenvectors in the columns of V. Returns -1 on non-finite input.
   A is symmetrized and normalized by cmax = max |A| first; sweeps stop when sum a_pq^2 <= 1e-60 (normalized), and
   rotations with |a_pq| <= 1e-30 are skipped (consistent thresholds). */
static int cc_jacobi(double *A, size_t n, double *w, double *V) {
    size_t i, j, k, p, q; int sw; double cmax = 0.0;
    for (i = 0; i < n * n; ++i) if (!isfinite(A[i])) return -1;
    for (i = 0; i < n; ++i) for (j = i + 1; j < n; ++j) A[i * n + j] = A[j * n + i] = 0.5 * A[i * n + j] + 0.5 * A[j * n + i];
    for (i = 0; i < n * n; ++i) if (fabs(A[i]) > cmax) cmax = fabs(A[i]);
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) V[i * n + j] = i == j ? 1.0 : 0.0;
    if (!(cmax > 0.0)) { for (i = 0; i < n; ++i) w[i] = 0.0; return 0; }
    for (i = 0; i < n * n; ++i) A[i] /= cmax;
    for (sw = 0; sw < CC_SWEEPS; ++sw) {
        double off = 0.0;
        for (i = 0; i < n; ++i) for (j = i + 1; j < n; ++j) off += A[i * n + j] * A[i * n + j];
        if (!(off > 1e-60)) break;
        for (p = 0; p < n; ++p) for (q = p + 1; q < n; ++q) {
            const double g = A[p * n + q];
            double th, t, c, s;
            if (!(fabs(g) > 1e-30)) continue;
            th = (A[q * n + q] - A[p * n + p]) / (2.0 * g);
            t = (th >= 0.0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
            c = 1.0 / sqrt(t * t + 1.0); s = t * c;
            for (k = 0; k < n; ++k) { const double a = A[k * n + p], b = A[k * n + q]; A[k * n + p] = c * a - s * b; A[k * n + q] = s * a + c * b; }
            for (k = 0; k < n; ++k) { const double a = A[p * n + k], b = A[q * n + k]; A[p * n + k] = c * a - s * b; A[q * n + k] = s * a + c * b; }
            for (k = 0; k < n; ++k) { const double a = V[k * n + p], b = V[k * n + q]; V[k * n + p] = c * a - s * b; V[k * n + q] = s * a + c * b; }
        }
    }
    for (i = 0; i < n; ++i) w[i] = cmax * A[i * n + i];
    for (i = 0; i < n; ++i) if (!isfinite(w[i])) return -1;
    return 0;
}

/* ================================================================== CMA-ES */
typedef struct { double v; size_t i; } cc_rank;
static int cc_rank_cmp(const void *pa, const void *pb) { /* total order: value, then index */
    const cc_rank *a = (const cc_rank *)pa, *b = (const cc_rank *)pb;
    if (a->v != b->v) return a->v < b->v ? -1 : 1;
    return a->i < b->i ? -1 : a->i > b->i ? 1 : 0;
}

typedef struct {
    hyq_opt base; /* first: base.self == this */
    size_t n, lam, mu, max_evals, evals, batch, eig_gap, eig_age; /* eig_gap, eig_age: evaluations */
    uint64_t gen, seed;
    double sigma, tol, mueff, cs, ds, ccum, c1, cmu, chin;
    double *w, *m, *ps, *pc, *C, *B, *D, *Z, *X, *best_x;
    double *t1, *t2, *t3, *mn, *psn, *pcn, *Cn, *Bn, *Dn, *A;
    cc_rank *ord;
    double best_val;
    int state, status, have_best;
    char err[192];
} cma_t;

static int cma_fail(cma_t *s, int code, const char *msg) { s->state = CC_FAILED; s->status = code; snprintf(s->err, sizeof(s->err), "%s", msg); return code; }
static int cma_soft(cma_t *s, int code, const char *msg) { snprintf(s->err, sizeof(s->err), "%s", msg); return code; } /* state unchanged */

/* y = B (D .* z) */
static void cma_bdz(const cma_t *s, const double *z, double *y, double *tmp) {
    size_t r, c; const size_t n = s->n;
    for (c = 0; c < n; ++c) tmp[c] = s->D[c] * z[c];
    for (r = 0; r < n; ++r) { double acc = 0.0; for (c = 0; c < n; ++c) acc += s->B[r * n + c] * tmp[c]; y[r] = acc; }
}

static int cma_ask(void *self, size_t *npoints, const double **points) {
    cma_t *s = (cma_t *)self;
    size_t i, j, b; const size_t n = s ? s->n : 0;
    if (!s) return HYQ_E_ARG;
    if (!npoints || !points) return cma_soft(s, HYQ_E_ARG, "hyq_cmaes: ask with NULL npoints / points");
    *npoints = 0; *points = NULL;
    if (s->state == CC_FAILED) return s->status;
    if (s->state == CC_DONE || s->evals >= s->max_evals) { s->state = CC_DONE; return HYQ_DONE; }
    if (s->state == CC_TELL) { *npoints = s->batch; *points = s->X; return HYQ_NEED_DATA; } /* re-issue pending batch */
    b = s->max_evals - s->evals; if (b > s->lam) b = s->lam;
    for (i = 0; i < b; ++i) {
        double *z = s->Z + i * n, *x = s->X + i * n;
        for (j = 0; j < n; ++j) z[j] = cc_gauss(s->seed, s->gen, (uint64_t)i, (uint64_t)j);
        cma_bdz(s, z, s->t1, s->t2);
        for (j = 0; j < n; ++j) { x[j] = s->m[j] + s->sigma * s->t1[j]; if (!isfinite(x[j])) return cma_soft(s, HYQ_E_NUMERIC, "hyq_cmaes: non-finite sample point"); }
    }
    s->batch = b; s->state = CC_TELL;
    *npoints = b; *points = s->X;
    return HYQ_NEED_DATA;
}

static int cma_tell(void *self, const double *values, const double *variances) {
    cma_t *s = (cma_t *)self;
    size_t i, j, k, r; const size_t n = s ? s->n : 0;
    double psnorm, hsig, a, sig, dmax = 0.0;
    if (!s) return HYQ_E_ARG;
    if (s->state == CC_FAILED) return s->status;
    if (s->state != CC_TELL) return cma_soft(s, HYQ_E_ARG, "hyq_cmaes: tell without a pending ask");
    if (!values) return cma_soft(s, HYQ_E_ARG, "hyq_cmaes: values is NULL");
    for (i = 0; i < s->batch; ++i) if (!isfinite(values[i])) return cma_soft(s, HYQ_E_NUMERIC, "hyq_cmaes: non-finite objective value");
    if (variances) for (i = 0; i < s->batch; ++i) if (!isfinite(variances[i]) || variances[i] < 0.0) return cma_soft(s, HYQ_E_NUMERIC, "hyq_cmaes: negative or non-finite variance");
    for (i = 0; i < s->batch; ++i) { s->ord[i].v = values[i]; s->ord[i].i = i; }
    qsort(s->ord, s->batch, sizeof(cc_rank), cc_rank_cmp);
    if (!s->have_best || s->ord[0].v < s->best_val) { s->best_val = s->ord[0].v; memcpy(s->best_x, s->X + s->ord[0].i * n, n * sizeof(double)); s->have_best = 1; }
    s->evals += s->batch; s->state = CC_ASK;
    if (s->batch < s->lam) { s->state = CC_DONE; return HYQ_OK; } /* partial final batch: incumbent only */

    /* t1 = zmean, t2 = ymean = B (D .* zmean), t3 = B zmean */
    for (j = 0; j < n; ++j) s->t1[j] = 0.0;
    for (r = 0; r < s->mu; ++r) { const double *z = s->Z + s->ord[r].i * n; for (j = 0; j < n; ++j) s->t1[j] += s->w[r] * z[j]; }
    cma_bdz(s, s->t1, s->t2, s->t3);
    for (j = 0; j < n; ++j) { double acc = 0.0; for (k = 0; k < n; ++k) acc += s->B[j * n + k] * s->t1[k]; s->t3[j] = acc; }
    a = sqrt(s->cs * (2.0 - s->cs) * s->mueff);
    for (j = 0; j < n; ++j) { s->mn[j] = s->m[j] + s->sigma * s->t2[j]; s->psn[j] = (1.0 - s->cs) * s->ps[j] + a * s->t3[j]; }
    psnorm = cc_norm(s->psn, n);
    hsig = (psnorm / sqrt(1.0 - pow(1.0 - s->cs, 2.0 * ((double)s->gen + 1.0))) / s->chin < 1.4 + 2.0 / ((double)n + 1.0)) ? 1.0 : 0.0;
    a = hsig * sqrt(s->ccum * (2.0 - s->ccum) * s->mueff);
    for (j = 0; j < n; ++j) s->pcn[j] = (1.0 - s->ccum) * s->pc[j] + a * s->t2[j];
    a = 1.0 - s->c1 - s->cmu + (1.0 - hsig) * s->c1 * s->ccum * (2.0 - s->ccum);
    for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) s->Cn[i * n + j] = a * s->C[i * n + j] + s->c1 * s->pcn[i] * s->pcn[j];
    for (r = 0; r < s->mu; ++r) {
        const double cw = s->cmu * s->w[r];
        cma_bdz(s, s->Z + s->ord[r].i * n, s->t1, s->t3);
        for (i = 0; i < n; ++i) for (j = 0; j < n; ++j) s->Cn[i * n + j] += cw * s->t1[i] * s->t1[j];
    }
    a = (s->cs / s->ds) * (psnorm / s->chin - 1.0);
    if (a > 1.0) a = 1.0;
    if (a < -1.0) a = -1.0;
    sig = s->sigma * exp(a);
    if (!isfinite(psnorm) || !isfinite(sig) || !(sig > 0.0)) return cma_fail(s, HYQ_E_NUMERIC, "hyq_cmaes: step size overflow / underflow");
    for (j = 0; j < n; ++j) if (!isfinite(s->mn[j]) || !isfinite(s->pcn[j]) || !isfinite(s->psn[j])) return cma_fail(s, HYQ_E_NUMERIC, "hyq_cmaes: non-finite mean / evolution path");
    for (i = 0; i < n * n; ++i) if (!isfinite(s->Cn[i])) return cma_fail(s, HYQ_E_NUMERIC, "hyq_cmaes: non-finite covariance"); /* before any commit */
    s->eig_age += s->lam; /* eig_gap is in evaluations (lambda / ((c1 + cmu) n 10)); one generation = lambda evaluations */
    if (s->eig_age >= s->eig_gap) {
        double emax = 0.0;
        memcpy(s->A, s->Cn, n * n * sizeof(double));
        if (cc_jacobi(s->A, n, s->Dn, s->Bn) != 0) return cma_fail(s, HYQ_E_NUMERIC, "hyq_cmaes: non-finite covariance");
        for (k = 0; k < n; ++k) if (s->Dn[k] > emax) emax = s->Dn[k];
        if (!(emax > 0.0) || !isfinite(emax)) return cma_fail(s, HYQ_E_NUMERIC, "hyq_cmaes: covariance lost positive definiteness");
        for (k = 0; k < n; ++k) s->Dn[k] = sqrt(s->Dn[k] > 1e-20 * emax ? s->Dn[k] : 1e-20 * emax);
        memcpy(s->B, s->Bn, n * n * sizeof(double)); memcpy(s->D, s->Dn, n * sizeof(double));
        s->eig_age = 0;
    }
    memcpy(s->m, s->mn, n * sizeof(double)); memcpy(s->ps, s->psn, n * sizeof(double)); memcpy(s->pc, s->pcn, n * sizeof(double));
    memcpy(s->C, s->Cn, n * n * sizeof(double));
    s->sigma = sig; ++s->gen;
    for (k = 0; k < n; ++k) if (s->D[k] > dmax) dmax = s->D[k];
    if (s->evals >= s->max_evals) s->state = CC_DONE;
    else if (s->tol > 0.0 && s->sigma * dmax <= s->tol && s->ord[s->batch - 1].v - s->ord[0].v <= s->tol) s->state = CC_DONE;
    return HYQ_OK;
}

static int cma_best(void *self, double *x_out, double *value_out) {
    cma_t *s = (cma_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!s->have_best) return cma_soft(s, HYQ_E_ARG, "hyq_cmaes: best() before any told value");
    if (x_out) memcpy(x_out, s->best_x, s->n * sizeof(double));
    if (value_out) *value_out = s->best_val;
    return HYQ_OK;
}
static const char *cma_error(void *self) { const cma_t *s = (const cma_t *)self; if (!s) return "hyq_cmaes: NULL handle"; return s->err[0] ? s->err : "hyq_cmaes: no error"; }
static void cma_destroy(void *self) {
    cma_t *s = (cma_t *)self;
    if (!s) return;
    free(s->w); free(s->m); free(s->ps); free(s->pc); free(s->C); free(s->B); free(s->D); free(s->Z); free(s->X); free(s->best_x);
    free(s->t1); free(s->t2); free(s->t3); free(s->mn); free(s->psn); free(s->pcn); free(s->Cn); free(s->Bn); free(s->Dn); free(s->A); free(s->ord);
    free(s);
}

void hyq_cmaes_options_init(hyq_cmaes_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 1000;
    o->pop_size = 0;
    o->sigma0 = 0.3;
    o->tol = 1e-8;
    o->seed = 1;
}

hyq_opt *hyq_cmaes_new(size_t nparams, const double *x0, const hyq_cmaes_options *opts) {
    cma_t *s;
    size_t n = nparams, lam, mu, i, j;
    double sw = 0.0, sw2 = 0.0, dn, gapd;
    if (!x0 || !opts || opts->struct_size != sizeof(*opts)) return NULL;
    if (n == 0 || n > CC_MAXN || opts->max_evals < 2 || opts->pop_size == 1) return NULL;
    if (opts->pop_size > 0 && opts->pop_size > SIZE_MAX / (n * sizeof(double))) return NULL;
    if (!isfinite(opts->sigma0) || !(opts->sigma0 > 0.0) || !isfinite(opts->tol) || opts->tol < 0.0) return NULL;
    for (j = 0; j < n; ++j) if (!isfinite(x0[j])) return NULL;
    dn = (double)n;
    lam = opts->pop_size ? opts->pop_size : 4 + (size_t)floor(3.0 * log(dn));
    mu = lam / 2;
    s = (cma_t *)calloc(1, sizeof(cma_t));
    if (!s) return NULL;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = cma_ask; s->base.tell = cma_tell; s->base.best = cma_best; s->base.error = cma_error; s->base.destroy = cma_destroy;
    s->n = n; s->lam = lam; s->mu = mu; s->max_evals = opts->max_evals; s->seed = opts->seed; s->tol = opts->tol; s->sigma = opts->sigma0;
#define CC_ALLOC(p, cnt) do { (p) = (double *)calloc((cnt), sizeof(double)); if (!(p)) goto fail; } while (0)
    CC_ALLOC(s->w, mu); CC_ALLOC(s->m, n); CC_ALLOC(s->ps, n); CC_ALLOC(s->pc, n); CC_ALLOC(s->C, n * n); CC_ALLOC(s->B, n * n); CC_ALLOC(s->D, n);
    CC_ALLOC(s->Z, lam * n); CC_ALLOC(s->X, lam * n); CC_ALLOC(s->best_x, n);
    CC_ALLOC(s->t1, n); CC_ALLOC(s->t2, n); CC_ALLOC(s->t3, n); CC_ALLOC(s->mn, n); CC_ALLOC(s->psn, n); CC_ALLOC(s->pcn, n);
    CC_ALLOC(s->Cn, n * n); CC_ALLOC(s->Bn, n * n); CC_ALLOC(s->Dn, n); CC_ALLOC(s->A, n * n);
#undef CC_ALLOC
    s->ord = (cc_rank *)calloc(lam, sizeof(cc_rank));
    if (!s->ord) goto fail;
    for (i = 0; i < mu; ++i) { s->w[i] = log((double)mu + 0.5) - log((double)i + 1.0); sw += s->w[i]; }
    for (i = 0; i < mu; ++i) { s->w[i] /= sw; sw2 += s->w[i] * s->w[i]; }
    s->mueff = 1.0 / sw2;
    s->cs = (s->mueff + 2.0) / (dn + s->mueff + 5.0);
    s->ds = 1.0 + 2.0 * fmax(0.0, sqrt((s->mueff - 1.0) / (dn + 1.0)) - 1.0) + s->cs;
    s->ccum = (4.0 + s->mueff / dn) / (dn + 4.0 + 2.0 * s->mueff / dn);
    s->c1 = 2.0 / ((dn + 1.3) * (dn + 1.3) + s->mueff);
    s->cmu = fmin(1.0 - s->c1, fmax(0.0, 2.0 * (s->mueff - 2.0 + 1.0 / s->mueff) / ((dn + 2.0) * (dn + 2.0) + s->mueff)));
    s->chin = n == 1 ? sqrt(2.0 / CC_PI) : n == 2 ? sqrt(CC_PI / 2.0) : sqrt(dn) * (1.0 - 1.0 / (4.0 * dn) + 1.0 / (21.0 * dn * dn));
    gapd = (double)lam / ((s->c1 + s->cmu) * dn * 10.0);
    s->eig_gap = gapd < 1.0 ? 1 : gapd > 1e6 ? 1000000 : (size_t)gapd;
    memcpy(s->m, x0, n * sizeof(double));
    for (i = 0; i < n; ++i) { s->C[i * n + i] = 1.0; s->B[i * n + i] = 1.0; s->D[i] = 1.0; }
    s->state = CC_ASK;
    return &s->base;
fail:
    cma_destroy(s);
    return NULL;
}

/* ================================================================== COBYLA */
enum { CB_INIT, CB_TR, CB_GEOM, CB_REBUILD };
#ifndef CB_RETRY
#define CB_RETRY 8 /* a geometry repair re-opens Delta = rho only while fewer TR steps than this failed at this rho */
#endif

typedef struct {
    hyq_opt base; /* first: base.self == this */
    size_t n, max_evals, evals, kslot, kreb;
    double rho, delta, rhoend;
    size_t ngeom; /* consecutive geometry steps since the last TR step / rho reduction */
    size_t nfail; /* trust-region steps at this rho since F_0 last improved */
    double *X, *F, *xb, *xt, *d, *M, *S, *gs, *h, *rs, *cn, *best_x;
    double fs, gn, gsc, best_val; /* real scaled gradient = gs / gsc (gs O(1)) */
    int state, status, kind, have_best, singular, rebuilt;
    char err[192];
} cob_t;

static int cob_soft(cob_t *s, int code, const char *msg) { snprintf(s->err, sizeof(s->err), "%s", msg); return code; }

/* model at the current simplex. S = D S^ (D = diag(rs), row max |.|), M = S^-1 = M^ D^-1 with M^ = S^^-1 by scaled
   partial-pivot Gauss-Jordan. Dual normal v_k = M^[:, k] / rs_k: direction M^[:, k] / cn_k, altitude h_k = rs_k / cn_k.
   Gradient (in units of fs): g = M dF / fs = gs / gsc with gs_i = sum_k M^[i, k] (dF_k / fs) (gsc / rs_k), gsc = max rs. */
static void cob_model(cob_t *s) {
    const size_t n = s->n;
    double *S = s->S, *M = s->M;
    size_t i, j, k, c;
    s->singular = 0; s->gsc = 0.0;
    for (k = 0; k < n; ++k) for (j = 0; j < n; ++j) { S[k * n + j] = s->X[(k + 1) * n + j] - s->X[j]; M[k * n + j] = k == j ? 1.0 : 0.0; }
    for (k = 0; k < n; ++k) {
        double mx = 0.0;
        for (j = 0; j < n; ++j) if (fabs(S[k * n + j]) > mx) mx = fabs(S[k * n + j]);
        if (!(mx > 0.0) || !isfinite(mx)) { s->singular = 1; return; }
        s->rs[k] = mx; if (mx > s->gsc) s->gsc = mx;
        for (j = 0; j < n; ++j) S[k * n + j] /= mx;
    }
    for (k = 0; k < n; ++k) if (!(s->rs[k] >= 1e-150 * s->gsc)) { s->singular = 1; return; } /* gsc / rs_k must stay finite */
    for (c = 0; c < n; ++c) {
        size_t p = c; double pv = fabs(S[c * n + c]);
        for (i = c + 1; i < n; ++i) if (fabs(S[i * n + c]) > pv) { pv = fabs(S[i * n + c]); p = i; }
        if (!(pv > 1e-12)) { s->singular = 1; return; }
        if (p != c) for (j = 0; j < n; ++j) { double t = S[c * n + j]; S[c * n + j] = S[p * n + j]; S[p * n + j] = t; t = M[c * n + j]; M[c * n + j] = M[p * n + j]; M[p * n + j] = t; }
        { const double inv = 1.0 / S[c * n + c]; for (j = 0; j < n; ++j) { S[c * n + j] *= inv; M[c * n + j] *= inv; } }
        for (i = 0; i < n; ++i) if (i != c) {
            const double f = S[i * n + c];
            if (f == 0.0) continue;
            for (j = 0; j < n; ++j) { S[i * n + j] -= f * S[c * n + j]; M[i * n + j] -= f * M[c * n + j]; }
        }
    }
    s->fs = 0.0;
    for (k = 0; k < n; ++k) { const double df = 0.5 * s->F[k + 1] - 0.5 * s->F[0]; if (fabs(df) > s->fs) s->fs = fabs(df); }
    for (i = 0; i < n; ++i) {
        double acc = 0.0;
        if (s->fs > 0.0) for (k = 0; k < n; ++k) acc += M[i * n + k] * (((0.5 * s->F[k + 1] - 0.5 * s->F[0]) / s->fs) * (s->gsc / s->rs[k]));
        s->gs[i] = acc;
    }
    for (k = 0; k < n; ++k) {
        double mx = 0.0, acc = 0.0;
        for (i = 0; i < n; ++i) if (fabs(M[i * n + k]) > mx) mx = fabs(M[i * n + k]);
        if (mx > 0.0 && isfinite(mx)) for (i = 0; i < n; ++i) { const double t = M[i * n + k] / mx; acc += t * t; }
        s->cn[k] = mx * sqrt(acc);
        s->h[k] = (mx > 0.0 && isfinite(s->cn[k])) ? s->rs[k] / s->cn[k] : 0.0;
        if (!isfinite(s->h[k]) || !(s->h[k] > 0.0)) s->singular = 1;
    }
    for (i = 0; i < n; ++i) if (!isfinite(s->gs[i])) s->singular = 1;
    s->gn = s->singular ? 0.0 : cc_norm(s->gs, n);
    if (!isfinite(s->gn)) { s->singular = 1; s->gn = 0.0; }
}
/* d = xt - X_0 as actually represented (so model updates see the true step); returns 0 if xt == X_0 */
static int cob_step(cob_t *s) {
    size_t i; int moved = 0;
    for (i = 0; i < s->n; ++i) { s->d[i] = s->xt[i] - s->X[i]; moved |= s->d[i] != 0.0; }
    return moved;
}
/* xt = X_0 +- rho v_k / |v_k| (descent sign), replacing vertex k (1-based) */
static void cob_geom(cob_t *s, size_t k) {
    const size_t n = s->n; size_t i; double dot = 0.0, sg;
    const double ck = s->cn[k - 1];
    for (i = 0; i < n; ++i) dot += s->gs[i] * (s->M[i * n + (k - 1)] / ck);
    sg = dot > 0.0 ? -1.0 : 1.0;
    for (i = 0; i < n; ++i) s->xt[i] = s->X[i] + sg * s->rho * (s->M[i * n + (k - 1)] / ck);
    s->kind = CB_GEOM; s->kslot = k; ++s->ngeom;
}
/* choose the next point; returns 1 (xt planned) or 0 (converged / resolution limit reached) */
static int cob_plan(cob_t *s) {
    const size_t n = s->n; size_t i, k;
    for (;;) {
        size_t kmin = 1, kfar = 1; double hmin = HUGE_VAL, dfar = -1.0;
        cob_model(s);
        if (s->singular) { /* degenerate simplex: re-evaluate X_0 + rho e_k for every vertex */
            if (s->rebuilt) return 0; /* still degenerate right after a full rebuild: nothing resolvable is left */
            for (k = 0; k < n; ++k) if (s->X[k] + s->rho == s->X[k]) return 0; /* rho below the resolution of X_0 */
            memcpy(s->xb, s->X, n * sizeof(double));
            s->kind = CB_REBUILD; s->kreb = 1; s->kslot = 1;
            memcpy(s->xt, s->xb, n * sizeof(double)); s->xt[0] += s->rho;
            return 1;
        }
        for (k = 1; k <= n; ++k) {
            double dk;
            for (i = 0; i < n; ++i) s->d[i] = s->X[k * n + i] - s->X[i];
            dk = cc_norm(s->d, n);
            if (s->h[k - 1] < hmin) { hmin = s->h[k - 1]; kmin = k; }
            if (dk > dfar) { dfar = dk; kfar = k; }
        }
        if (s->ngeom <= 2 * n + 2) {
            if (hmin < 0.1 * s->rho) { cob_geom(s, kmin); return cob_step(s); }
            if (s->gn > 0.0 && s->delta >= s->rho) {
                for (i = 0; i < n; ++i) s->xt[i] = s->X[i] - s->delta * (s->gs[i] / s->gn);
                s->kind = CB_TR; s->ngeom = 0;
                return cob_step(s);
            }
            if (dfar > 2.0 * s->rho) { cob_geom(s, kfar); if (s->nfail < CB_RETRY) s->delta = s->rho; return cob_step(s); }
            if (hmin < 0.25 * s->rho) { cob_geom(s, kmin); if (s->nfail < CB_RETRY) s->delta = s->rho; return cob_step(s); }
        }
        if (s->rho <= s->rhoend) return 0;
        s->rho = (s->rho <= 3.0 * s->rhoend) ? s->rhoend : 0.5 * s->rho;
        s->delta = s->rho; s->ngeom = 0; s->nfail = 0;
    }
}
static void cob_put(cob_t *s, size_t k, double f) { /* vertex k <- (xt, f); keep F_0 minimal */
    const size_t n = s->n;
    memcpy(s->X + k * n, s->xt, n * sizeof(double)); s->F[k] = f;
    if (k > 0 && f < s->F[0]) {
        size_t i;
        for (i = 0; i < n; ++i) { const double t = s->X[i]; s->X[i] = s->X[k * n + i]; s->X[k * n + i] = t; }
        s->F[k] = s->F[0]; s->F[0] = f;
    }
}

static int cob_ask(void *self, size_t *npoints, const double **points) {
    cob_t *s = (cob_t *)self;
    size_t i; const size_t n = s ? s->n : 0;
    if (!s) return HYQ_E_ARG;
    if (!npoints || !points) return cob_soft(s, HYQ_E_ARG, "hyq_cobyla: ask with NULL npoints / points");
    *npoints = 0; *points = NULL;
    if (s->state == CC_FAILED) return s->status;
    if (s->state == CC_DONE || s->evals >= s->max_evals) { s->state = CC_DONE; return HYQ_DONE; }
    if (s->state != CC_TELL) {
        if (s->evals <= n) { /* initial simplex x0, x0 + rhobeg e_k (rho == rhobeg here) */
            memcpy(s->xt, s->xb, n * sizeof(double));
            if (s->evals > 0) s->xt[s->evals - 1] += s->rho;
            s->kind = CB_INIT; s->kslot = s->evals;
        } else if (s->kind == CB_REBUILD && s->kreb <= n && s->kreb > 1) {
            memcpy(s->xt, s->xb, n * sizeof(double)); s->xt[s->kreb - 1] += s->rho; s->kslot = s->kreb;
        } else if (!cob_plan(s)) { s->state = CC_DONE; return HYQ_DONE; }
        for (i = 0; i < n; ++i) if (!isfinite(s->xt[i])) return cob_soft(s, HYQ_E_NUMERIC, "hyq_cobyla: non-finite trial point");
        s->state = CC_TELL;
    }
    *npoints = 1; *points = s->xt;
    return HYQ_NEED_DATA;
}

static int cob_tell(void *self, const double *values, const double *variances) {
    cob_t *s = (cob_t *)self;
    const size_t n = s ? s->n : 0; double f;
    if (!s) return HYQ_E_ARG;
    if (s->state == CC_FAILED) return s->status;
    if (s->state != CC_TELL) return cob_soft(s, HYQ_E_ARG, "hyq_cobyla: tell without a pending ask");
    if (!values) return cob_soft(s, HYQ_E_ARG, "hyq_cobyla: values is NULL");
    f = values[0];
    if (!isfinite(f)) return cob_soft(s, HYQ_E_NUMERIC, "hyq_cobyla: non-finite objective value");
    if (variances && (!isfinite(variances[0]) || variances[0] < 0.0)) return cob_soft(s, HYQ_E_NUMERIC, "hyq_cobyla: negative or non-finite variance");
    if (!s->have_best || f < s->best_val) { s->best_val = f; memcpy(s->best_x, s->xt, n * sizeof(double)); s->have_best = 1; }
    ++s->evals; s->state = CC_ASK;
    if (s->kind == CB_INIT) cob_put(s, s->kslot, f);
    else if (s->kind == CB_GEOM) { cob_put(s, s->kslot, f); s->rebuilt = 0; }
    else if (s->kind == CB_REBUILD) { cob_put(s, s->kslot, f); if (++s->kreb > n) { s->kind = CB_GEOM; s->rebuilt = 1; } }
    else { /* trust-region step: ratio of actual to predicted reduction, both in units of 2 fs; |g| = gn / gsc */
        const double pred = (s->delta / s->gsc) * s->gn, act = (0.5 * s->F[0] - 0.5 * f) / s->fs, dn = s->delta;
        const double r = act / pred;
        size_t k, kst = 0, kfar = 0; double best = -1.0, dfar = -1.0;
        s->rebuilt = 0;
        if (f < s->F[0]) s->nfail = 0; else ++s->nfail;
        if (!(r > 0.1)) s->delta *= 0.5; /* NaN ratio counts as a failure */
        else if (r >= 0.7) s->delta = fmax(s->delta, 1.5 * dn);
        for (k = 1; k <= n; ++k) {
            double dot = 0.0, dk = 0.0, mx = 0.0; size_t i;
            for (i = 0; i < n; ++i) dot += s->M[i * n + (k - 1)] * (s->d[i] / s->rs[k - 1]); /* <v_k, d> */
            if (fabs(dot) > best) { best = fabs(dot); kst = k; }
            for (i = 0; i < n; ++i) if (fabs(s->X[k * n + i] - s->X[i]) > mx) mx = fabs(s->X[k * n + i] - s->X[i]);
            if (mx > 0.0) for (i = 0; i < n; ++i) { const double t = (s->X[k * n + i] - s->X[i]) / mx; dk += t * t; }
            dk = mx * sqrt(dk);
            if (dk > dfar) { dfar = dk; kfar = k; }
        }
        if (best >= 0.1) cob_put(s, kst, f);
        else if (f < s->F[0]) cob_put(s, kfar, f);
    }
    if (s->evals >= s->max_evals) s->state = CC_DONE;
    return HYQ_OK;
}

static int cob_best(void *self, double *x_out, double *value_out) {
    cob_t *s = (cob_t *)self;
    if (!s) return HYQ_E_ARG;
    if (!s->have_best) return cob_soft(s, HYQ_E_ARG, "hyq_cobyla: best() before any told value");
    if (x_out) memcpy(x_out, s->best_x, s->n * sizeof(double));
    if (value_out) *value_out = s->best_val;
    return HYQ_OK;
}
static const char *cob_error(void *self) { const cob_t *s = (const cob_t *)self; if (!s) return "hyq_cobyla: NULL handle"; return s->err[0] ? s->err : "hyq_cobyla: no error"; }
static void cob_destroy(void *self) {
    cob_t *s = (cob_t *)self;
    if (!s) return;
    free(s->X); free(s->F); free(s->xb); free(s->xt); free(s->d); free(s->M); free(s->S); free(s->gs); free(s->h); free(s->rs); free(s->cn); free(s->best_x);
    free(s);
}

void hyq_cobyla_options_init(hyq_cobyla_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 1000;
    o->rhobeg = 0.5;
    o->rhoend = 1e-6;
}

hyq_opt *hyq_cobyla_new(size_t nparams, const double *x0, const hyq_cobyla_options *opts) {
    cob_t *s;
    const size_t n = nparams; size_t j;
    if (!x0 || !opts || opts->struct_size != sizeof(*opts)) return NULL;
    if (n == 0 || n > CC_MAXN || opts->max_evals < 2) return NULL;
    if (!isfinite(opts->rhobeg) || !isfinite(opts->rhoend) || !(opts->rhobeg > 0.0) || !(opts->rhoend > 0.0) || opts->rhoend > opts->rhobeg) return NULL;
    for (j = 0; j < n; ++j) if (!isfinite(x0[j]) || !isfinite(x0[j] + opts->rhobeg)) return NULL;
    s = (cob_t *)calloc(1, sizeof(cob_t));
    if (!s) return NULL;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = cob_ask; s->base.tell = cob_tell; s->base.best = cob_best; s->base.error = cob_error; s->base.destroy = cob_destroy;
    s->n = n; s->max_evals = opts->max_evals; s->rho = s->delta = opts->rhobeg; s->rhoend = opts->rhoend;
#define CB_ALLOC(p, cnt) do { (p) = (double *)calloc((cnt), sizeof(double)); if (!(p)) goto fail; } while (0)
    CB_ALLOC(s->X, (n + 1) * n); CB_ALLOC(s->F, n + 1); CB_ALLOC(s->xb, n); CB_ALLOC(s->xt, n); CB_ALLOC(s->d, n);
    CB_ALLOC(s->M, n * n); CB_ALLOC(s->S, n * n); CB_ALLOC(s->gs, n); CB_ALLOC(s->h, n); CB_ALLOC(s->rs, n); CB_ALLOC(s->cn, n); CB_ALLOC(s->best_x, n);
#undef CB_ALLOC
    memcpy(s->xb, x0, n * sizeof(double));
    s->state = CC_ASK; s->kind = CB_INIT;
    return &s->base;
fail:
    cob_destroy(s);
    return NULL;
}
