/* alg/src/qse.c - regularized Hermitian GEVP, operator QSE and multi-state NO-QKD (r023b, include/hyq/excited.h),
   plus the helpers shared with vqd.c (ex_internal.h).

   Both subspace methods build S and H as LINEAR functions of measured scalars q_u (QSE: <P_u> of every distinct
   non-identity product Pauli; NO-QKD: <H>_ii, Re / Im <psi_i|P|psi_j> and Re / Im <psi_i|psi_j>), stored as terms
   (u, i, j, matrix, complex coefficient) with u < 0 for constants, so one reply fills S and H and first-order
   error propagation dE_m = sum_u c_m^dag (dH/dq_u - E_m dS/dq_u) c_m dq_u gives each eigenvalue's sigma.
   Pure C99, no mutable global state. */
#include "ex_internal.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================== shared helpers */
static int ex_popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

int hyq__ex_pmul(uint64_t x1, uint64_t z1, uint64_t x2, uint64_t z2, uint64_t *x, uint64_t *z) {
    const uint64_t x3 = x1 ^ x2, z3 = z1 ^ z2;
    const int e = ex_popc(x1 & z1) + ex_popc(x2 & z2) - ex_popc(x3 & z3) + 2 * ex_popc(z1 & x2);
    *x = x3; *z = z3;
    return ((e % 4) + 4) % 4;
}

int hyq__ex_nangles(int32_t g) {
    return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 :
           (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0;
}

int hyq__ex_angles_finite(const hyq_circuit *c, const double *theta) {
    size_t i;
    if (c->nparams > 0 && !theta) return 0;
    for (i = 0; i < (size_t)(c->nparams > 0 ? c->nparams : 0); ++i) if (!isfinite(theta[i])) return 0; /* unused slots too */
    for (i = 0; i < c->nops; ++i) {
        const hyq_op *o = &c->ops[i];
        int a;
        for (a = 0; a < hyq__ex_nangles(o->gate); ++a) {
            const hyq_angle *g = &o->a[a];
            double v;
            if (g->param >= 0) {
                if (g->param >= c->nparams) return 0;
                v = g->scale * theta[g->param] + g->shift;
            } else v = g->shift;
            if (!isfinite(v)) return 0;
        }
    }
    return 1;
}

size_t hyq__ex_qwc(const uint64_t *x, const uint64_t *z, size_t n, int group, uint64_t *gx, uint64_t *gz, size_t *gof) {
    size_t k, c, ng = 0;
    for (k = 0; k < n; ++k) {
        const uint64_t tx = x[k], tz = z[k], ts = tx | tz;
        for (c = 0; group && c < ng; ++c) {
            const uint64_t ov = ts & (gx[c] | gz[c]);
            if ((((tx ^ gx[c]) | (tz ^ gz[c])) & ov) == 0) break;
        }
        if (!group || c == ng) { c = ng++; gx[c] = 0; gz[c] = 0; }
        gx[c] |= tx; gz[c] |= tz; gof[k] = c;
    }
    return ng;
}

static void ex_op1(hyq_op *o, int32_t g, int32_t q) {
    int a;
    memset(o, 0, sizeof(*o));
    o->gate = g; o->q[0] = q; o->q[1] = -1;
    for (a = 0; a < 3; ++a) o->a[a].param = -1;
}

int hyq__ex_tail(int32_t nq, uint64_t gx, uint64_t gz, int32_t anc, int32_t anc_basis, hyq_owned_circuit **out) {
    hyq_op *ops;
    size_t no = 0;
    int32_t q;
    int rc;
    hyq_circuit c;
    *out = NULL;
    ops = (hyq_op *)malloc((size_t)(2 * nq + 2) * sizeof(hyq_op));
    if (!ops) return HYQ_E_MEMORY;
    for (q = 0; q < nq; ++q) {
        if (q == anc || !((gx >> q) & 1)) continue;
        if ((gz >> q) & 1) ex_op1(&ops[no++], HYQ_SDG, q);
        ex_op1(&ops[no++], HYQ_H, q);
    }
    if (anc >= 0 && anc_basis == 2) ex_op1(&ops[no++], HYQ_SDG, anc);
    if (anc >= 0 && anc_basis >= 1) ex_op1(&ops[no++], HYQ_H, anc);
    if (no == 0) { free(ops); return HYQ_OK; }
    c.id = 1; c.nqubits = nq; c.nparams = 0; c.nops = no; c.ops = ops;
    rc = hyq_owned_circuit_new(&c, out);
    free(ops);
    return rc;
}

int hyq__ex_result_ok(const hyq_result *r, size_t nobs, int sampled) {
    size_t k;
    if (r->status < 0) return 0;
    if (nobs && !r->mean) return 0;
    if (sampled && nobs && !r->var) return 0;
    for (k = 0; k < nobs; ++k) {
        if (!isfinite(r->mean[k])) return 0;
        if (r->var && !(isfinite(r->var[k]) && r->var[k] >= 0.0)) return 0;
    }
    return 1;
}

static int ex_cmp_pauli(const void *a, const void *b) {
    const hyq_pauli *p = (const hyq_pauli *)a, *q = (const hyq_pauli *)b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return 0;
}

int hyq__ex_hplan_init(hyq__ex_hplan *p, const hyq_observable *H, int32_t nq, int group_commuting, uint64_t shots,
                       int32_t fold) {
    size_t i, nm, k;
    hyq_pauli *mt;
    const uint64_t qm = nq >= 64 ? ~0ULL : ((1ULL << nq) - 1ULL);
    memset(p, 0, sizeof(*p));
    p->nq = nq; p->shots = shots; p->fold = fold;
    if (!H || H->nterms == 0 || !H->terms) return HYQ_E_ARG;
    for (i = 0; i < H->nterms; ++i)
        if (((H->terms[i].x | H->terms[i].z) & ~qm) != 0 || !isfinite(H->terms[i].coeff)) return HYQ_E_ARG;
    mt = (hyq_pauli *)malloc(H->nterms * sizeof(hyq_pauli));
    if (!mt) return HYQ_E_MEMORY;
    memcpy(mt, H->terms, H->nterms * sizeof(hyq_pauli));
    qsort(mt, H->nterms, sizeof(hyq_pauli), ex_cmp_pauli);
    for (i = 0, nm = 0; i < H->nterms; ++i) {
        if (nm > 0 && mt[nm - 1].x == mt[i].x && mt[nm - 1].z == mt[i].z) mt[nm - 1].coeff += mt[i].coeff;
        else mt[nm++] = mt[i];
    }
    p->terms = (hyq_pauli *)malloc(nm * sizeof(hyq_pauli));
    if (!p->terms) { free(mt); return HYQ_E_MEMORY; }
    for (i = 0; i < nm; ++i) {
        if (!isfinite(mt[i].coeff)) { free(mt); return HYQ_E_ARG; }
        if ((mt[i].x | mt[i].z) == 0) p->e_const += mt[i].coeff;
        else if (mt[i].coeff != 0.0) { p->terms[p->nterm++] = mt[i]; p->l1 += fabs(mt[i].coeff); }
    }
    free(mt);
    if (!isfinite(p->e_const) || !isfinite(p->l1)) return HYQ_E_ARG;
    p->direct.nterms = p->nterm; p->direct.terms = p->terms;
    if (p->nterm == 0 || shots == 0) return HYQ_OK;
    {
        uint64_t *tx = (uint64_t *)malloc(p->nterm * sizeof(uint64_t)), *tz = (uint64_t *)malloc(p->nterm * sizeof(uint64_t));
        uint64_t *gx = (uint64_t *)malloc(p->nterm * sizeof(uint64_t)), *gz = (uint64_t *)malloc(p->nterm * sizeof(uint64_t));
        size_t *gof = (size_t *)malloc(p->nterm * sizeof(size_t)), *cnt = NULL, c;
        int rc = HYQ_E_MEMORY;
        if (!tx || !tz || !gx || !gz || !gof) goto fail;
        for (k = 0; k < p->nterm; ++k) { tx[k] = p->terms[k].x; tz[k] = p->terms[k].z; }
        p->C = hyq__ex_qwc(tx, tz, p->nterm, group_commuting, gx, gz, gof);
        p->tails = (hyq_owned_circuit **)calloc(p->C, sizeof(hyq_owned_circuit *));
        p->gterms = (hyq_pauli *)malloc(p->nterm * sizeof(hyq_pauli));
        p->gobs = (hyq_observable *)calloc(p->C, sizeof(hyq_observable));
        cnt = (size_t *)calloc(p->C + 1, sizeof(size_t));
        if (!p->tails || !p->gterms || !p->gobs || !cnt) goto fail;
        for (k = 0; k < p->nterm; ++k) cnt[gof[k] + 1]++;
        for (c = 0; c < p->C; ++c) cnt[c + 1] += cnt[c];
        for (c = 0; c < p->C; ++c) { p->gobs[c].terms = p->gterms + cnt[c]; p->gobs[c].nterms = 0; }
        for (k = 0; k < p->nterm; ++k) {
            hyq_observable *ob = &p->gobs[gof[k]];
            hyq_pauli *t = (hyq_pauli *)ob->terms + ob->nterms++;
            t->x = 0; t->z = p->terms[k].x | p->terms[k].z; t->coeff = p->terms[k].coeff;
        }
        for (c = 0; c < p->C; ++c)
            if ((rc = hyq__ex_tail(nq, gx[c], gz[c], -1, 0, &p->tails[c])) < 0) goto fail;
        p->gmx = gx; p->gmz = gz; gx = gz = NULL;
        rc = HYQ_OK;
    fail:
        free(tx); free(tz); free(gx); free(gz); free(gof); free(cnt);
        return rc;
    }
}

void hyq__ex_hplan_free(hyq__ex_hplan *p) {
    size_t c;
    if (!p) return;
    if (p->tails) for (c = 0; c < p->C; ++c) hyq_owned_circuit_destroy(p->tails[c]);
    free(p->tails); free(p->terms); free(p->gterms); free(p->gobs); free(p->gmx); free(p->gmz);
    memset(p, 0, sizeof(*p));
}

size_t hyq__ex_hplan_nitems(const hyq__ex_hplan *p) { return p->nterm == 0 ? 0 : p->shots == 0 ? 1 : p->C; }

void hyq__ex_hplan_fill(const hyq__ex_hplan *p, hyq_item *items, const hyq_circuit *c, const double *theta) {
    size_t g, n = hyq__ex_hplan_nitems(p);
    for (g = 0; g < n; ++g) {
        hyq_item *I = &items[g];
        memset(I, 0, sizeof(*I));
        I->circuit = c; I->theta = theta; I->kind = HYQ_AVERAGES; I->fold = p->fold; I->nobs = 1;
        if (p->shots == 0) { I->tail = NULL; I->shots = 0; I->obs = &p->direct; }
        else { I->tail = p->tails[g] ? hyq_owned_circuit_get(p->tails[g]) : NULL; I->shots = p->shots; I->obs = &p->gobs[g]; }
    }
}

int hyq__ex_hplan_sum(const hyq__ex_hplan *p, const hyq_result *res, double *E, double *V, uint32_t *flags) {
    size_t g, n = hyq__ex_hplan_nitems(p);
    double e = p->e_const, v = 0.0;
    for (g = 0; g < n; ++g) {
        if (!hyq__ex_result_ok(&res[g], 1, p->shots > 0)) return res[g].status < 0 ? res[g].status : HYQ_E_NUMERIC;
        e += res[g].mean[0];
        if (res[g].var) v += res[g].var[0];
        *flags |= res[g].flags;
    }
    if (!isfinite(e) || !isfinite(v)) return HYQ_E_NUMERIC;
    *E = e; *V = v;
    return HYQ_OK;
}

/* ================================================================== complex Hermitian Jacobi + GEVP */
/* A (n x n, both triangles, Hermitian) -> diag(A) = eigenvalues; V (initialised here) columns = eigenvectors. */
static void ex_jacobi(size_t n, double *ar, double *ai, double *vr, double *vi) {
    size_t p, q, k;
    int sweep;
    for (p = 0; p < n * n; ++p) { vr[p] = 0.0; vi[p] = 0.0; }
    for (p = 0; p < n; ++p) vr[p * n + p] = 1.0;
    for (sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0, fro = 0.0;
        for (p = 0; p < n; ++p)
            for (q = 0; q < n; ++q) {
                const double m2 = ar[p * n + q] * ar[p * n + q] + ai[p * n + q] * ai[p * n + q];
                fro += m2;
                if (p != q) off += m2;
            }
        if (!(off > 1e-32 * fro)) break;
        for (p = 0; p + 1 < n; ++p)
            for (q = p + 1; q < n; ++q) {
                const double r = hypot(ar[p * n + q], ai[p * n + q]);
                double cr, ci, th, c, s;
                if (!(r > 1e-30)) continue; /* Trap #33: NaN-safe skip */
                cr = ar[p * n + q] / r; ci = ai[p * n + q] / r; /* a_pq = r e^{i phi} */
                for (k = 0; k < n; ++k) { /* column q *= e^{-i phi}, row q *= e^{+i phi} */
                    const double xr = ar[k * n + q], xi = ai[k * n + q];
                    ar[k * n + q] = xr * cr + xi * ci; ai[k * n + q] = xi * cr - xr * ci;
                }
                for (k = 0; k < n; ++k) {
                    const double xr = ar[q * n + k], xi = ai[q * n + k];
                    ar[q * n + k] = xr * cr - xi * ci; ai[q * n + k] = xi * cr + xr * ci;
                }
                for (k = 0; k < n; ++k) {
                    const double xr = vr[k * n + q], xi = vi[k * n + q];
                    vr[k * n + q] = xr * cr + xi * ci; vi[k * n + q] = xi * cr - xr * ci;
                }
                th = 0.5 * atan2(2.0 * r, ar[q * n + q] - ar[p * n + p]);
                c = cos(th); s = sin(th);
                for (k = 0; k < n; ++k) { /* A <- A R, V <- V R, R = [[c, s], [-s, c]] on (p, q) */
                    const double xr = ar[k * n + p], xi = ai[k * n + p], yr = ar[k * n + q], yi = ai[k * n + q];
                    ar[k * n + p] = c * xr - s * yr; ai[k * n + p] = c * xi - s * yi;
                    ar[k * n + q] = s * xr + c * yr; ai[k * n + q] = s * xi + c * yi;
                }
                for (k = 0; k < n; ++k) {
                    const double xr = vr[k * n + p], xi = vi[k * n + p], yr = vr[k * n + q], yi = vi[k * n + q];
                    vr[k * n + p] = c * xr - s * yr; vi[k * n + p] = c * xi - s * yi;
                    vr[k * n + q] = s * xr + c * yr; vi[k * n + q] = s * xi + c * yi;
                }
                for (k = 0; k < n; ++k) { /* A <- R^T A */
                    const double xr = ar[p * n + k], xi = ai[p * n + k], yr = ar[q * n + k], yi = ai[q * n + k];
                    ar[p * n + k] = c * xr - s * yr; ai[p * n + k] = c * xi - s * yi;
                    ar[q * n + k] = s * xr + c * yr; ai[q * n + k] = s * xi + c * yi;
                }
                ar[p * n + q] = ar[q * n + p] = 0.0; ai[p * n + q] = ai[q * n + p] = 0.0;
                ai[p * n + p] = ai[q * n + q] = 0.0;
            }
    }
}

/* Hermitize (half sums, overflow-safe) into (or, oi); returns max |entry| (NaN propagates) */
static double ex_hermitize(size_t n, const double *xr, const double *xi, double *or_, double *oi) {
    size_t i, j;
    double mx = 0.0;
    for (i = 0; i < n; ++i)
        for (j = 0; j < n; ++j) {
            const double ar = 0.5 * xr[i * n + j] + 0.5 * xr[j * n + i];
            const double ai = xi ? 0.5 * xi[i * n + j] - 0.5 * xi[j * n + i] : 0.0;
            const double m = hypot(ar, ai);
            or_[i * n + j] = ar; oi[i * n + j] = i == j ? 0.0 : ai;
            if (!(m <= mx)) mx = m; /* NaN wins */
        }
    return mx;
}

/* full GEVP; resid_out (optional) = max_m ||H c_m - E_m S c_m||_2 / max(1, |E_m|) */
static int ex_gevp(size_t dim, const double *Hr, const double *Hi, const double *Sr, const double *Si, double sv_tol,
                   size_t *rank_out, double *E, double *cr, double *ci, double *cond_out, double *resid_out) {
    size_t i, j, a, m, r = 0, n2;
    double *sr = NULL, *si = NULL, *ur = NULL, *ui = NULL, *hr = NULL, *hi = NULL, *wr = NULL, *wi = NULL;
    double *tr = NULL, *ti = NULL, *mr = NULL, *mi = NULL, *vr = NULL, *vi = NULL, *sig = NULL;
    size_t *keep = NULL, *ord = NULL;
    double smax, hmax, sigmax = 0.0, sigmin = 0.0, thr, ratio;
    int rc = HYQ_E_MEMORY;
    if (!Hr || !Sr || !rank_out || !E || dim == 0) return HYQ_E_ARG;
    if (!isfinite(sv_tol) || sv_tol < 0.0) return HYQ_E_ARG;
    if (dim > 4096) return HYQ_E_ARG;
    n2 = dim * dim;
    *rank_out = 0;
    for (i = 0; i < dim; ++i) E[i] = 0.0;
    if (cr) for (i = 0; i < n2; ++i) cr[i] = 0.0;
    if (ci) for (i = 0; i < n2; ++i) ci[i] = 0.0;
    if (cond_out) *cond_out = 0.0;
    if (resid_out) *resid_out = 0.0;
    for (i = 0; i < n2; ++i)
        if (!isfinite(Hr[i]) || !isfinite(Sr[i]) || (Hi && !isfinite(Hi[i])) || (Si && !isfinite(Si[i]))) return HYQ_E_NUMERIC;
    sr = (double *)malloc(n2 * sizeof(double)); si = (double *)malloc(n2 * sizeof(double));
    ur = (double *)malloc(n2 * sizeof(double)); ui = (double *)malloc(n2 * sizeof(double));
    hr = (double *)malloc(n2 * sizeof(double)); hi = (double *)malloc(n2 * sizeof(double));
    wr = (double *)malloc(n2 * sizeof(double)); wi = (double *)malloc(n2 * sizeof(double));
    tr = (double *)malloc(n2 * sizeof(double)); ti = (double *)malloc(n2 * sizeof(double));
    mr = (double *)malloc(n2 * sizeof(double)); mi = (double *)malloc(n2 * sizeof(double));
    vr = (double *)malloc(n2 * sizeof(double)); vi = (double *)malloc(n2 * sizeof(double));
    sig = (double *)malloc(dim * sizeof(double));
    keep = (size_t *)malloc(dim * sizeof(size_t)); ord = (size_t *)malloc(dim * sizeof(size_t));
    if (!sr || !si || !ur || !ui || !hr || !hi || !wr || !wi || !tr || !ti || !mr || !mi || !vr || !vi || !sig || !keep || !ord) goto done;
    rc = HYQ_E_NUMERIC;
    smax = ex_hermitize(dim, Sr, Si, sr, si);
    if (!(smax > 0.0) || !isfinite(smax)) goto done;
    for (i = 0; i < n2; ++i) { sr[i] /= smax; si[i] /= smax; }
    {   /* keep sr / si (scaled S) for the residual: diagonalize a copy */
        memcpy(tr, sr, n2 * sizeof(double)); memcpy(ti, si, n2 * sizeof(double));
        ex_jacobi(dim, tr, ti, ur, ui);
    }
    /* the threshold is relative to max |sigma|: S must be PSD up to that tolerance (an indefinite or negative
       semidefinite S is refused, never kept via rounding jitter above a signed maximum) */
    for (a = 0; a < dim; ++a) { sig[a] = tr[a * dim + a]; if (a == 0 || fabs(sig[a]) > sigmax) sigmax = fabs(sig[a]); }
    if (!(sigmax > 0.0)) goto done;
    thr = (sv_tol > 1e-12 ? sv_tol : 1e-12) * sigmax;
    for (a = 0; a < dim; ++a) if (sig[a] < -thr) goto done;
    for (a = 0; a < dim; ++a)
        if (sig[a] > thr) { keep[r++] = a; if (r == 1 || sig[a] < sigmin) sigmin = sig[a]; }
    if (r == 0) goto done; /* Trap #32 */
    /* W' = U_kept / sqrt(sigma) (dim x r, row-major i * r + alpha), S-orthonormal for the scaled S */
    for (i = 0; i < dim; ++i)
        for (a = 0; a < r; ++a) {
            const double f = 1.0 / sqrt(sig[keep[a]]);
            wr[i * r + a] = ur[i * dim + keep[a]] * f; wi[i * r + a] = ui[i * dim + keep[a]] * f;
        }
    hmax = ex_hermitize(dim, Hr, Hi, hr, hi);
    if (!isfinite(hmax)) goto done;
    if (hmax == 0.0) { /* Trap #30: H == 0 => E = 0, any S-orthonormal basis */
        for (m = 0; m < r; ++m) { E[m] = 0.0; ord[m] = m; }
        for (i = 0; i < r * r; ++i) { vr[i] = 0.0; vi[i] = 0.0; }
        for (m = 0; m < r; ++m) vr[m * r + m] = 1.0;
        ratio = 0.0;
    } else {
        for (i = 0; i < n2; ++i) { hr[i] /= hmax; hi[i] /= hmax; }
        /* T = H~ W' (dim x r), M = W'^dag T (r x r) */
        for (i = 0; i < dim; ++i)
            for (a = 0; a < r; ++a) {
                double xr = 0.0, xi = 0.0;
                for (j = 0; j < dim; ++j) {
                    xr += hr[i * dim + j] * wr[j * r + a] - hi[i * dim + j] * wi[j * r + a];
                    xi += hr[i * dim + j] * wi[j * r + a] + hi[i * dim + j] * wr[j * r + a];
                }
                tr[i * r + a] = xr; ti[i * r + a] = xi;
            }
        for (a = 0; a < r; ++a)
            for (m = 0; m < r; ++m) {
                double xr = 0.0, xi = 0.0;
                for (j = 0; j < dim; ++j) {
                    xr += wr[j * r + a] * tr[j * r + m] + wi[j * r + a] * ti[j * r + m];
                    xi += wr[j * r + a] * ti[j * r + m] - wi[j * r + a] * tr[j * r + m];
                }
                mr[a * r + m] = xr; mi[a * r + m] = xi;
            }
        for (a = 0; a < r; ++a) /* Hermitize M */
            for (m = a; m < r; ++m) {
                const double xr = 0.5 * (mr[a * r + m] + mr[m * r + a]), xi = 0.5 * (mi[a * r + m] - mi[m * r + a]);
                mr[a * r + m] = mr[m * r + a] = xr; mi[a * r + m] = xi; mi[m * r + a] = -xi;
            }
        for (a = 0; a < r; ++a) mi[a * r + a] = 0.0;
        ex_jacobi(r, mr, mi, vr, vi);
        ratio = hmax / smax;
        if (!isfinite(ratio)) goto done;
        for (m = 0; m < r; ++m) ord[m] = m;
        for (m = 1; m < r; ++m) { /* insertion sort by eigenvalue */
            size_t t = ord[m], b = m;
            while (b > 0 && mr[ord[b - 1] * r + ord[b - 1]] > mr[t * r + t]) { ord[b] = ord[b - 1]; --b; }
            ord[b] = t;
        }
        for (m = 0; m < r; ++m) { E[m] = mr[ord[m] * r + ord[m]] * ratio; if (!isfinite(E[m])) goto done; }
    }
    /* c_m = W' v_m / sqrt(smax): S-orthonormal for the ORIGINAL S */
    {
        const double fs = 1.0 / sqrt(smax);
        double res = 0.0;
        for (m = 0; m < r; ++m) {
            const size_t om = ord[m];
            double *xr = tr, *xi = ti, nr = 0.0; /* reuse tr / ti as the c vector (dim) */
            for (i = 0; i < dim; ++i) {
                double pr = 0.0, pi = 0.0;
                for (a = 0; a < r; ++a) {
                    pr += wr[i * r + a] * vr[a * r + om] - wi[i * r + a] * vi[a * r + om];
                    pi += wr[i * r + a] * vi[a * r + om] + wi[i * r + a] * vr[a * r + om];
                }
                xr[i] = pr * fs; xi[i] = pi * fs;
                if (!isfinite(xr[i]) || !isfinite(xi[i])) goto done;
                if (cr) cr[i * dim + m] = xr[i];
                if (ci) ci[i * dim + m] = xi[i];
            }
            /* residual (H~ hmax) c - E (S~ smax) c, accumulated in units of qs = max(hmax, smax |E|) so no
               component is squared at its raw magnitude (Traps #30 / #32: scale invariance up to 1e300) */
            {
                const double sE = smax * fabs(E[m]);
                const double qs = hmax > sE ? hmax : (sE > 0.0 ? sE : 1.0);
                const double fh = hmax / qs, fe = (smax / qs) * E[m];
                for (i = 0; i < dim; ++i) {
                    double qr = 0.0, qi = 0.0;
                    for (j = 0; j < dim; ++j) {
                        const double hrr = hmax == 0.0 ? 0.0 : hr[i * dim + j] * fh, hii = hmax == 0.0 ? 0.0 : hi[i * dim + j] * fh;
                        const double srr = sr[i * dim + j] * fe, sii = si[i * dim + j] * fe;
                        qr += (hrr - srr) * xr[j] - (hii - sii) * xi[j];
                        qi += (hrr - srr) * xi[j] + (hii - sii) * xr[j];
                    }
                    nr += qr * qr + qi * qi;
                }
                nr = sqrt(nr) * (qs / (fabs(E[m]) > 1.0 ? fabs(E[m]) : 1.0));
            }
            if (!isfinite(nr)) goto done; /* Trap #32: a non-finite residual is HYQ_E_NUMERIC, never error = +Inf */
            if (nr > res) res = nr;
        }
        if (resid_out) *resid_out = res;
    }
    *rank_out = r;
    if (cond_out) *cond_out = sigmax / sigmin;
    rc = HYQ_OK;
done:
    free(sr); free(si); free(ur); free(ui); free(hr); free(hi); free(wr); free(wi); free(tr); free(ti);
    free(mr); free(mi); free(vr); free(vi); free(sig); free(keep); free(ord);
    if (rc < 0) { *rank_out = 0; for (i = 0; i < dim; ++i) E[i] = 0.0; if (cr) for (i = 0; i < n2; ++i) cr[i] = 0.0; if (ci) for (i = 0; i < n2; ++i) ci[i] = 0.0; }
    return rc;
}

int hyq_gevp_solve_hermitian(size_t dim, const double *Hr, const double *Hi, const double *Sr, const double *Si,
                             double sv_tol, size_t *rank_out, double *eigvals_out,
                             double *eigvecs_re_out, double *eigvecs_im_out, double *cond_s_out) {
    return ex_gevp(dim, Hr, Hi, Sr, Si, sv_tol, rank_out, eigvals_out, eigvecs_re_out, eigvecs_im_out, cond_s_out, NULL);
}

/* ================================================================== linear S / H model */
typedef struct { int64_t u; uint32_t i, j; int32_t mat; double re, im; } ex_lin; /* mat 0 = S, 1 = H; u < 0: constant */

typedef struct {
    size_t dim, nq_meas;
    ex_lin *t; size_t nt, cap;
    double *q, *qv;                                       /* measured scalars + variances [nq_meas] */
    double *Hr, *Hi, *Sr, *Si, *E, *cr, *ci, *sigma, *g; /* g: [nq_meas] work */
    size_t rank; double cond, resid; int solved;
} ex_model;

static int ex_push(ex_model *m, int64_t u, size_t i, size_t j, int mat, double re, double im) {
    if (re == 0.0 && im == 0.0) return HYQ_OK;
    if (i > j) { size_t t = i; i = j; j = t; im = -im; } /* store upper triangle: M_ji = conj(M_ij) */
    if (m->nt == m->cap) {
        size_t nc = m->cap ? 2 * m->cap : 256;
        ex_lin *p = (ex_lin *)realloc(m->t, nc * sizeof(ex_lin));
        if (!p) return HYQ_E_MEMORY;
        m->t = p; m->cap = nc;
    }
    m->t[m->nt].u = u; m->t[m->nt].i = (uint32_t)i; m->t[m->nt].j = (uint32_t)j; m->t[m->nt].mat = mat;
    m->t[m->nt].re = re; m->t[m->nt].im = im; m->nt++;
    return HYQ_OK;
}

static int ex_cmp_lin(const void *a, const void *b) {
    const ex_lin *p = (const ex_lin *)a, *q = (const ex_lin *)b;
    if (p->mat != q->mat) return p->mat < q->mat ? -1 : 1;
    if (p->i != q->i) return p->i < q->i ? -1 : 1;
    if (p->j != q->j) return p->j < q->j ? -1 : 1;
    if (p->u != q->u) return p->u < q->u ? -1 : 1;
    return 0;
}

static void ex_compact(ex_model *m) { /* merge identical (mat, i, j, u) */
    size_t i, n = 0;
    if (m->nt == 0) return;
    qsort(m->t, m->nt, sizeof(ex_lin), ex_cmp_lin);
    for (i = 0; i < m->nt; ++i) {
        if (n > 0 && ex_cmp_lin(&m->t[n - 1], &m->t[i]) == 0) { m->t[n - 1].re += m->t[i].re; m->t[n - 1].im += m->t[i].im; }
        else m->t[n++] = m->t[i];
    }
    m->nt = n;
}

static int ex_model_alloc(ex_model *m, size_t dim, size_t nmeas) {
    const size_t n2 = dim * dim;
    m->dim = dim; m->nq_meas = nmeas;
    m->q = (double *)calloc(nmeas ? nmeas : 1, sizeof(double)); m->qv = (double *)calloc(nmeas ? nmeas : 1, sizeof(double));
    m->g = (double *)calloc(nmeas ? nmeas : 1, sizeof(double));
    m->Hr = (double *)calloc(n2, sizeof(double)); m->Hi = (double *)calloc(n2, sizeof(double));
    m->Sr = (double *)calloc(n2, sizeof(double)); m->Si = (double *)calloc(n2, sizeof(double));
    m->cr = (double *)calloc(n2, sizeof(double)); m->ci = (double *)calloc(n2, sizeof(double));
    m->E = (double *)calloc(dim, sizeof(double)); m->sigma = (double *)calloc(dim, sizeof(double));
    return (m->q && m->qv && m->g && m->Hr && m->Hi && m->Sr && m->Si && m->cr && m->ci && m->E && m->sigma) ? HYQ_OK : HYQ_E_MEMORY;
}

static void ex_model_free(ex_model *m) {
    free(m->t); free(m->q); free(m->qv); free(m->g); free(m->Hr); free(m->Hi); free(m->Sr); free(m->Si);
    free(m->cr); free(m->ci); free(m->E); free(m->sigma);
    memset(m, 0, sizeof(*m));
}

static int ex_model_solve(ex_model *m, double sv_tol) {
    const size_t n = m->dim;
    size_t k, a, c;
    int rc;
    memset(m->Hr, 0, n * n * sizeof(double)); memset(m->Hi, 0, n * n * sizeof(double));
    memset(m->Sr, 0, n * n * sizeof(double)); memset(m->Si, 0, n * n * sizeof(double));
    for (k = 0; k < m->nt; ++k) {
        const ex_lin *t = &m->t[k];
        const double v = t->u < 0 ? 1.0 : m->q[t->u];
        double *Mr = t->mat ? m->Hr : m->Sr, *Mi = t->mat ? m->Hi : m->Si;
        Mr[t->i * n + t->j] += t->re * v; Mi[t->i * n + t->j] += t->im * v;
    }
    for (a = 0; a < n; ++a) { /* lower triangle = conj(upper); diagonal real */
        m->Hi[a * n + a] = 0.0; m->Si[a * n + a] = 0.0;
        for (c = a + 1; c < n; ++c) {
            m->Hr[c * n + a] = m->Hr[a * n + c]; m->Hi[c * n + a] = -m->Hi[a * n + c];
            m->Sr[c * n + a] = m->Sr[a * n + c]; m->Si[c * n + a] = -m->Si[a * n + c];
        }
    }
    rc = ex_gevp(n, m->Hr, m->Hi, m->Sr, m->Si, sv_tol, &m->rank, m->E, m->cr, m->ci, &m->cond, &m->resid);
    if (rc < 0) return rc;
    for (c = 0; c < m->rank; ++c) { /* first-order sigma of E_c */
        double var = 0.0;
        memset(m->g, 0, (m->nq_meas ? m->nq_meas : 1) * sizeof(double));
        for (k = 0; k < m->nt; ++k) {
            const ex_lin *t = &m->t[k];
            const size_t i = t->i, j = t->j;
            double w;
            if (t->u < 0) continue;
            {
                const double xr = m->cr[i * n + c], xi = m->ci[i * n + c], yr = m->cr[j * n + c], yi = m->ci[j * n + c];
                /* conj(c_i) a c_j */
                const double pr = xr * yr + xi * yi, pi = xr * yi - xi * yr;
                const double re = pr * t->re - pi * t->im;
                w = i == j ? t->re * (xr * xr + xi * xi) : 2.0 * re;
            }
            m->g[t->u] += t->mat ? w : -m->E[c] * w;
        }
        { /* sigma = || (g_k sqrt(qv_k))_k ||_2 as a scaled 2-norm: no term is squared at raw magnitude (Trap #30),
             and a non-finite sigma is an error, never a silent 0 (Trap #32) */
            double tmax = 0.0, sigma;
            for (k = 0; k < m->nq_meas; ++k) {
                const double tk = fabs(m->g[k]) * sqrt(m->qv[k]);
                if (!isfinite(tk)) return HYQ_E_NUMERIC;
                if (tk > tmax) tmax = tk;
            }
            if (tmax > 0.0) {
                for (k = 0; k < m->nq_meas; ++k) { const double r_ = fabs(m->g[k]) * sqrt(m->qv[k]) / tmax; var += r_ * r_; }
                sigma = tmax * sqrt(var);
            } else sigma = 0.0;
            if (!isfinite(sigma)) return HYQ_E_NUMERIC;
            m->sigma[c] = sigma;
        }
    }
    m->solved = 1;
    return HYQ_OK;
}

/* ================================================================== QSE / NO-QKD algorithm object */
enum { EX_KIND_QSE = 1, EX_KIND_NOQKD = 2 };
enum { EX_READY, EX_WAIT, EX_DONE, EX_FAILED };

typedef struct {
    hyq_alg base;
    int kind;
    int32_t n_report, nq;
    double sv_tol;
    uint64_t shots;
    ex_model m;
    hyq_owned_circuit **circs; size_t ncircs, ccap; /* owned circuits / tails referenced by items */
    double *thetas;                                  /* every theta vector (allocated once, never moved) */
    hyq_pauli *oterms; size_t noterms, tcap;         /* observable terms */
    size_t *dstart, *dcount; size_t ndesc, dcap;     /* observable descriptors into oterms */
    hyq_observable *obs;
    size_t *item_meas0;                              /* first measured-scalar index of each item */
    hyq_item *items; size_t nitems, icap;
    size_t nmeas;
    hyq_request req;
    int phase, status;
    uint32_t flags;
    double *vals;
    hyq_report rep;
    char err[256];
} ex_t;

static const char *ex_name(const ex_t *s) { return s->kind == EX_KIND_QSE ? "hyq_qse" : "hyq_noqkd"; }

static int ex_fail(ex_t *s, int code, const char *msg) {
    s->status = code; s->phase = EX_FAILED;
    snprintf(s->err, sizeof(s->err), "%s: %s", ex_name(s), msg);
    return code;
}

static int ex_finish(ex_t *s) {
    int rc = ex_model_solve(&s->m, s->sv_tol);
    if (rc < 0) return ex_fail(s, rc, "generalized eigenproblem failed (no kept S direction, or non-finite S / H)");
    s->phase = EX_DONE;
    return HYQ_OK;
}

static int ex_next(void *self, const hyq_request **out) {
    ex_t *s = (ex_t *)self;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == EX_FAILED) return s->status;
    if (s->phase == EX_DONE) return HYQ_DONE;
    if (s->phase == EX_WAIT) { *out = &s->req; return HYQ_NEED_DATA; }
    if (s->nitems == 0) { int rc = ex_finish(s); return rc < 0 ? rc : HYQ_DONE; }
    s->req.id = 1; s->req.nitems = s->nitems; s->req.items = s->items;
    s->phase = EX_WAIT;
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static int ex_feed(void *self, const hyq_reply *rep) {
    ex_t *s = (ex_t *)self;
    size_t k, o;
    if (s->phase == EX_FAILED) return s->status;
    if (s->phase != EX_WAIT) return ex_fail(s, HYQ_E_ARG, "feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->req.nitems || (rep->nitems && !rep->results))
        return ex_fail(s, HYQ_E_ARG, "reply does not match the outstanding request");
    for (k = 0; k < rep->nitems; ++k) {
        const hyq_result *r = &rep->results[k];
        if (r->status < 0) {
            char b[96];
            snprintf(b, sizeof(b), "backend item %lu failed with status %d", (unsigned long)k, (int)r->status);
            return ex_fail(s, r->status, b);
        }
        if (!hyq__ex_result_ok(r, s->items[k].nobs, s->shots > 0))
            return ex_fail(s, HYQ_E_NUMERIC, "missing or non-finite expectation value / variance in the reply");
        for (o = 0; o < s->items[k].nobs; ++o) {
            s->m.q[s->item_meas0[k] + o] = r->mean[o];
            s->m.qv[s->item_meas0[k] + o] = r->var ? r->var[o] : 0.0;
        }
        s->flags |= r->flags;
    }
    return ex_finish(s);
}

static int ex_report(void *self, hyq_report *out) {
    ex_t *s = (ex_t *)self;
    size_t k, nk;
    if (!out) return HYQ_E_ARG;
    if (s->phase == EX_FAILED) return s->status;
    nk = s->m.solved ? (s->m.rank < (size_t)s->n_report ? s->m.rank : (size_t)s->n_report) : 0;
    s->rep.error = 0.0;
    for (k = 0; k < nk; ++k) {
        s->vals[k] = s->m.E[k]; s->vals[nk + k] = s->m.sigma[k];
        if (s->shots > 0 && s->m.sigma[k] > s->rep.error) s->rep.error = s->m.sigma[k];
    }
    if (s->shots == 0 && s->m.solved) s->rep.error = s->m.resid;
    s->rep.nvalues = 2 * nk; s->rep.values = s->vals;
    s->rep.converged = s->phase == EX_DONE ? 1 : 0;
    s->rep.flags = s->flags;
    s->rep.problem_size = s->rep.quantum_size = 1ULL << s->nq;
    *out = s->rep;
    return HYQ_OK;
}

static const char *ex_error(void *self) {
    const ex_t *s = (const ex_t *)self;
    return !s ? "hyq_qse: NULL handle" : s->err[0] ? s->err : "hyq_qse: no error";
}

static void ex_destroy(void *self) {
    ex_t *s = (ex_t *)self;
    size_t k;
    if (!s) return;
    if (s->circs) for (k = 0; k < s->ncircs; ++k) hyq_owned_circuit_destroy(s->circs[k]);
    free(s->circs); free(s->thetas); free(s->oterms); free(s->dstart); free(s->dcount); free(s->obs);
    free(s->item_meas0); free(s->items); free(s->vals);
    ex_model_free(&s->m);
    free(s);
}

static ex_t *ex_alloc(int kind) {
    ex_t *s = (ex_t *)calloc(1, sizeof(ex_t));
    if (!s) return NULL;
    s->kind = kind;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = ex_next; s->base.feed = ex_feed; s->base.report = ex_report; s->base.error = ex_error;
    s->base.destroy = ex_destroy;
    s->phase = EX_READY;
    return s;
}

/* take ownership of c (NULL allowed); on failure c is destroyed */
static int ex_keep(ex_t *s, hyq_owned_circuit *c) {
    if (!c) return HYQ_OK;
    if (s->ncircs == s->ccap) {
        size_t nc = s->ccap ? 2 * s->ccap : 16;
        hyq_owned_circuit **p = (hyq_owned_circuit **)realloc(s->circs, nc * sizeof(*p));
        if (!p) { hyq_owned_circuit_destroy(c); return HYQ_E_MEMORY; }
        s->circs = p; s->ccap = nc;
    }
    s->circs[s->ncircs++] = c;
    return HYQ_OK;
}

static int ex_desc_new(ex_t *s) {
    if (s->ndesc == s->dcap) {
        size_t nc = s->dcap ? 2 * s->dcap : 64;
        size_t *a = (size_t *)realloc(s->dstart, nc * sizeof(size_t)), *b;
        if (!a) return HYQ_E_MEMORY;
        s->dstart = a;
        b = (size_t *)realloc(s->dcount, nc * sizeof(size_t));
        if (!b) return HYQ_E_MEMORY;
        s->dcount = b; s->dcap = nc;
    }
    s->dstart[s->ndesc] = s->noterms; s->dcount[s->ndesc] = 0; s->ndesc++;
    return HYQ_OK;
}

static int ex_term(ex_t *s, uint64_t x, uint64_t z, double coeff) { /* append to the last descriptor */
    if (s->noterms == s->tcap) {
        size_t nc = s->tcap ? 2 * s->tcap : 64;
        hyq_pauli *p = (hyq_pauli *)realloc(s->oterms, nc * sizeof(hyq_pauli));
        if (!p) return HYQ_E_MEMORY;
        s->oterms = p; s->tcap = nc;
    }
    s->oterms[s->noterms].x = x; s->oterms[s->noterms].z = z; s->oterms[s->noterms].coeff = coeff;
    s->noterms++; s->dcount[s->ndesc - 1]++;
    return HYQ_OK;
}

static int ex_obs1(ex_t *s, uint64_t x, uint64_t z, double coeff) {
    int rc = ex_desc_new(s);
    return rc < 0 ? rc : ex_term(s, x, z, coeff);
}

/* item with the nobs descriptors created since desc0; its scalars are numbered nmeas.. in order */
static int ex_item(ex_t *s, const hyq_circuit *c, const double *theta, const hyq_owned_circuit *tail, uint64_t shots,
                   int32_t fold, size_t desc0) {
    hyq_item *I;
    if (s->nitems == s->icap) {
        size_t nc = s->icap ? 2 * s->icap : 16;
        hyq_item *p = (hyq_item *)realloc(s->items, nc * sizeof(hyq_item));
        size_t *q;
        if (!p) return HYQ_E_MEMORY;
        s->items = p;
        q = (size_t *)realloc(s->item_meas0, nc * sizeof(size_t));
        if (!q) return HYQ_E_MEMORY;
        s->item_meas0 = q; s->icap = nc;
    }
    I = &s->items[s->nitems];
    memset(I, 0, sizeof(*I));
    I->circuit = c; I->theta = theta; I->tail = tail ? hyq_owned_circuit_get(tail) : NULL;
    I->kind = HYQ_AVERAGES; I->fold = fold; I->shots = shots;
    I->nobs = s->ndesc - desc0;
    I->obs = (const hyq_observable *)(uintptr_t)desc0; /* descriptor index, fixed up by ex_fix_obs */
    s->item_meas0[s->nitems] = s->nmeas;
    s->nmeas += I->nobs;
    s->nitems++;
    return HYQ_OK;
}

static int ex_fix_obs(ex_t *s) {
    size_t k;
    s->obs = (hyq_observable *)malloc((s->ndesc ? s->ndesc : 1) * sizeof(hyq_observable));
    if (!s->obs) return HYQ_E_MEMORY;
    for (k = 0; k < s->ndesc; ++k) { s->obs[k].nterms = s->dcount[k]; s->obs[k].terms = s->oterms + s->dstart[k]; }
    for (k = 0; k < s->nitems; ++k) s->items[k].obs = s->obs + (size_t)(uintptr_t)s->items[k].obs;
    return HYQ_OK;
}

static int ex_obs_ok(const hyq_observable *o, uint64_t qm) {
    size_t k;
    if (!o || o->nterms == 0 || !o->terms) return 0;
    for (k = 0; k < o->nterms; ++k)
        if (((o->terms[k].x | o->terms[k].z) & ~qm) != 0 || !isfinite(o->terms[k].coeff)) return 0;
    return 1;
}

/* ================================================================== QSE */
void hyq_qse_options_init(hyq_qse_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->n_states = 2; o->group_commuting = 1; o->fold = 1; o->shots_per_group = 0; o->sv_tol = 1e-8; o->seed = 0;
}

static int ex_cmp_u64pair(const void *a, const void *b) {
    const uint64_t *p = (const uint64_t *)a, *q = (const uint64_t *)b;
    if (p[0] != q[0]) return p[0] < q[0] ? -1 : 1;
    if (p[1] != q[1]) return p[1] < q[1] ? -1 : 1;
    return 0;
}

static const double EX_IR[4] = {1.0, 0.0, -1.0, 0.0}, EX_II[4] = {0.0, 1.0, 0.0, -1.0};

typedef struct { uint64_t *v; size_t n, cap; } ex_plist;

static int ex_pl_push(ex_plist *l, uint64_t x, uint64_t z) {
    if ((x | z) == 0) return HYQ_OK;
    if (l->n == l->cap) {
        size_t nc = l->cap ? 2 * l->cap : 256;
        uint64_t *p = (uint64_t *)realloc(l->v, 2 * nc * sizeof(uint64_t));
        if (!p) return HYQ_E_MEMORY;
        l->v = p; l->cap = nc;
    }
    l->v[2 * l->n] = x; l->v[2 * l->n + 1] = z; l->n++;
    return HYQ_OK;
}

static int64_t ex_pl_find(const ex_plist *l, uint64_t x, uint64_t z) {
    uint64_t key[2];
    const uint64_t *f;
    if ((x | z) == 0) return -1;
    key[0] = x; key[1] = z;
    f = (const uint64_t *)bsearch(key, l->v, l->n, 2 * sizeof(uint64_t), ex_cmp_u64pair);
    return f ? (int64_t)((f - l->v) / 2) : -2;
}

/* visit every (E_i, E_j, i <= j) product term: pass 0 collects Paulis, pass 1 pushes the linear model */
static int ex_qse_walk(ex_t *s, ex_plist *pl, const hyq__ex_hplan *hp, const hyq_observable *E, size_t n, int pass) {
    size_t i, j, a, b, h;
    int rc;
    for (i = 0; i < n; ++i)
        for (j = i; j < n; ++j)
            for (a = 0; a < E[i].nterms; ++a)
                for (b = 0; b < E[j].nterms; ++b) {
                    const hyq_pauli *pa = &E[i].terms[a], *pb = &E[j].terms[b];
                    const double cab = pa->coeff * pb->coeff;
                    uint64_t x, z;
                    const int e = hyq__ex_pmul(pa->x, pa->z, pb->x, pb->z, &x, &z);
                    if (pass == 0) { if ((rc = ex_pl_push(pl, x, z)) < 0) return rc; }
                    else {
                        const int64_t u = ex_pl_find(pl, x, z);
                        if (u < -1) return HYQ_E_NUMERIC;
                        if ((rc = ex_push(&s->m, u, i, j, 0, cab * EX_IR[e], cab * EX_II[e])) < 0) return rc;
                        if ((rc = ex_push(&s->m, u, i, j, 1, hp->e_const * cab * EX_IR[e], hp->e_const * cab * EX_II[e])) < 0) return rc;
                    }
                    for (h = 0; h < hp->nterm; ++h) {
                        uint64_t x1, z1, x2, z2;
                        const int e1 = hyq__ex_pmul(pa->x, pa->z, hp->terms[h].x, hp->terms[h].z, &x1, &z1);
                        const int e2 = hyq__ex_pmul(x1, z1, pb->x, pb->z, &x2, &z2);
                        const int et = (e1 + e2) % 4;
                        const double c3 = cab * hp->terms[h].coeff;
                        if (pass == 0) { if ((rc = ex_pl_push(pl, x2, z2)) < 0) return rc; }
                        else {
                            const int64_t u = ex_pl_find(pl, x2, z2);
                            if (u < -1) return HYQ_E_NUMERIC;
                            if ((rc = ex_push(&s->m, u, i, j, 1, c3 * EX_IR[et], c3 * EX_II[et])) < 0) return rc;
                        }
                    }
                }
    return HYQ_OK;
}

hyq_alg *hyq_qse_new(const hyq_circuit *ref_state, const double *ref_theta, const hyq_observable *H,
                     const hyq_observable *excit_ops, size_t n_ops, const hyq_qse_options *opts) {
    ex_t *s = NULL;
    hyq_owned_circuit *ref = NULL;
    const hyq_circuit *rc_;
    ex_plist pl = {NULL, 0, 0};
    uint64_t qm, *gx = NULL, *gz = NULL, *ux = NULL, *uz = NULL;
    size_t i, nu, *gof = NULL, *perm = NULL, *inv = NULL;
    int32_t nq;
    hyq__ex_hplan hp;
    memset(&hp, 0, sizeof(hp));
    if (!ref_state || !H || !excit_ops || n_ops == 0 || n_ops > 4096 || !opts) return NULL;
    if (opts->struct_size != sizeof(hyq_qse_options)) return NULL;
    if (opts->n_states < 1 || (opts->group_commuting != 0 && opts->group_commuting != 1)) return NULL;
    if (opts->fold < 1 || opts->fold % 2 == 0 || !isfinite(opts->sv_tol) || opts->sv_tol < 0.0) return NULL;
    if (hyq_owned_circuit_new(ref_state, &ref) < 0 || !ref) return NULL;
    rc_ = hyq_owned_circuit_get(ref);
    nq = rc_->nqubits;
    if (nq < 1 || nq > HYQ_PRIM_MAX_QUBITS || !hyq__ex_angles_finite(rc_, ref_theta)) { hyq_owned_circuit_destroy(ref); return NULL; }
    qm = (1ULL << nq) - 1ULL;
    if (!ex_obs_ok(H, qm)) { hyq_owned_circuit_destroy(ref); return NULL; }
    for (i = 0; i < n_ops; ++i) if (!ex_obs_ok(&excit_ops[i], qm)) { hyq_owned_circuit_destroy(ref); return NULL; }
    s = ex_alloc(EX_KIND_QSE);
    if (!s) { hyq_owned_circuit_destroy(ref); return NULL; }
    if (ex_keep(s, ref) < 0) goto fail;
    if (hyq__ex_hplan_init(&hp, H, nq, 0, 0, 1) < 0) goto fail;
    s->n_report = opts->n_states; s->nq = nq; s->sv_tol = opts->sv_tol; s->shots = opts->shots_per_group;
    s->thetas = (double *)calloc(rc_->nparams > 0 ? (size_t)rc_->nparams : 1, sizeof(double));
    s->vals = (double *)calloc(2 * (n_ops + 1), sizeof(double));
    if (!s->thetas || !s->vals) goto fail;
    if (rc_->nparams > 0) memcpy(s->thetas, ref_theta, (size_t)rc_->nparams * sizeof(double));
    if (ex_qse_walk(s, &pl, &hp, excit_ops, n_ops, 0) < 0) goto fail;
    if (pl.n) qsort(pl.v, pl.n, 2 * sizeof(uint64_t), ex_cmp_u64pair);
    for (i = 0, nu = 0; i < pl.n; ++i)
        if (nu == 0 || ex_cmp_u64pair(&pl.v[2 * (nu - 1)], &pl.v[2 * i]) != 0) { pl.v[2 * nu] = pl.v[2 * i]; pl.v[2 * nu + 1] = pl.v[2 * i + 1]; ++nu; }
    pl.n = nu;
    if (ex_qse_walk(s, &pl, &hp, excit_ops, n_ops, 1) < 0) goto fail;
    ex_compact(&s->m);
    if (nu > 0 && opts->shots_per_group == 0) { /* one item, one single-Pauli observable per product */
        for (i = 0; i < nu; ++i) if (ex_obs1(s, pl.v[2 * i], pl.v[2 * i + 1], 1.0) < 0) goto fail;
        if (ex_item(s, rc_, s->thetas, NULL, 0, opts->fold, 0) < 0) goto fail;
    } else if (nu > 0) { /* QWC cliques with basis tails; scalars renumbered to item order */
        size_t ng, g, k = 0, t;
        gx = (uint64_t *)malloc(nu * sizeof(uint64_t)); gz = (uint64_t *)malloc(nu * sizeof(uint64_t));
        ux = (uint64_t *)malloc(nu * sizeof(uint64_t)); uz = (uint64_t *)malloc(nu * sizeof(uint64_t));
        gof = (size_t *)malloc(nu * sizeof(size_t)); perm = (size_t *)malloc(nu * sizeof(size_t));
        inv = (size_t *)malloc(nu * sizeof(size_t));
        if (!gx || !gz || !ux || !uz || !gof || !perm || !inv) goto fail;
        for (i = 0; i < nu; ++i) { ux[i] = pl.v[2 * i]; uz[i] = pl.v[2 * i + 1]; }
        ng = hyq__ex_qwc(ux, uz, nu, opts->group_commuting, gx, gz, gof);
        for (g = 0; g < ng; ++g) {
            hyq_owned_circuit *tl = NULL;
            const size_t d0 = s->ndesc;
            for (i = 0; i < nu; ++i)
                if (gof[i] == g) { perm[k++] = i; if (ex_obs1(s, 0, ux[i] | uz[i], 1.0) < 0) goto fail; }
            if (hyq__ex_tail(nq, gx[g], gz[g], -1, 0, &tl) < 0 || ex_keep(s, tl) < 0) goto fail;
            if (ex_item(s, rc_, s->thetas, tl, opts->shots_per_group, opts->fold, d0) < 0) goto fail;
        }
        for (k = 0; k < nu; ++k) inv[perm[k]] = k;
        for (t = 0; t < s->m.nt; ++t) if (s->m.t[t].u >= 0) s->m.t[t].u = (int64_t)inv[s->m.t[t].u];
    }
    if (ex_model_alloc(&s->m, n_ops, s->nmeas) < 0 || ex_fix_obs(s) < 0) goto fail;
    free(pl.v); free(gx); free(gz); free(ux); free(uz); free(gof); free(perm); free(inv);
    hyq__ex_hplan_free(&hp);
    return &s->base;
fail:
    free(pl.v); free(gx); free(gz); free(ux); free(uz); free(gof); free(perm); free(inv);
    hyq__ex_hplan_free(&hp);
    ex_destroy(s);
    return NULL;
}

/* ================================================================== NO-QKD */
void hyq_noqkd_options_init(hyq_noqkd_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->n_states = 2; o->group_commuting = 1; o->measure_diagonal = 0; o->fold = 1; o->shots_per_group = 0;
    o->sv_tol = 1e-8; o->seed = 0;
}

/* <H>_ii on state c (n qubits): one exact item or the plan's QWC items; every scalar enters H_ii with weight 1 */
static int ex_noqkd_diag(ex_t *s, const hyq__ex_hplan *hp, size_t i, const hyq_circuit *c, const double *th, int32_t fold) {
    size_t g, t;
    int rc;
    if ((rc = ex_push(&s->m, -1, i, i, 1, hp->e_const, 0.0)) < 0) return rc;
    if (hp->nterm == 0) return HYQ_OK;
    if (hp->shots == 0) {
        const size_t d0 = s->ndesc;
        if ((rc = ex_desc_new(s)) < 0) return rc;
        for (t = 0; t < hp->nterm; ++t) if ((rc = ex_term(s, hp->terms[t].x, hp->terms[t].z, hp->terms[t].coeff)) < 0) return rc;
        if ((rc = ex_push(&s->m, (int64_t)s->nmeas, i, i, 1, 1.0, 0.0)) < 0) return rc;
        return ex_item(s, c, th, NULL, 0, fold, d0);
    }
    for (g = 0; g < hp->C; ++g) {
        const size_t d0 = s->ndesc;
        if ((rc = ex_desc_new(s)) < 0) return rc;
        for (t = 0; t < hp->gobs[g].nterms; ++t)
            if ((rc = ex_term(s, hp->gobs[g].terms[t].x, hp->gobs[g].terms[t].z, hp->gobs[g].terms[t].coeff)) < 0) return rc;
        if ((rc = ex_push(&s->m, (int64_t)s->nmeas, i, i, 1, 1.0, 0.0)) < 0) return rc;
        if ((rc = ex_item(s, c, th, hp->tails[g], hp->shots, fold, d0)) < 0) return rc;
    }
    return HYQ_OK;
}

hyq_alg *hyq_noqkd_new(const hyq_circuit *const *states, const double *const *state_thetas, size_t n_states,
                       const hyq_observable *H, const hyq_noqkd_options *opts) {
    ex_t *s = NULL;
    size_t i, j, g, t, ntheta = 0, tpos, *thoff = NULL, *np = NULL;
    int32_t nq = 0, anc;
    uint64_t qm, ab;
    hyq__ex_hplan hp, hq; /* hp: <H>_ii plan (n qubits); hq: QWC cliques of H for the Hadamard bodies */
    const hyq_circuit **cs = NULL;
    memset(&hp, 0, sizeof(hp)); memset(&hq, 0, sizeof(hq));
    if (!states || n_states == 0 || n_states > 256 || !H || !opts) return NULL;
    if (opts->struct_size != sizeof(hyq_noqkd_options)) return NULL;
    if (opts->n_states < 1 || (opts->group_commuting != 0 && opts->group_commuting != 1)) return NULL;
    if (opts->measure_diagonal != 0 && opts->measure_diagonal != 1) return NULL;
    if (opts->fold < 1 || opts->fold % 2 == 0 || !isfinite(opts->sv_tol) || opts->sv_tol < 0.0) return NULL;
    s = ex_alloc(EX_KIND_NOQKD);
    cs = (const hyq_circuit **)calloc(n_states, sizeof(*cs));
    thoff = (size_t *)calloc(n_states, sizeof(size_t));
    np = (size_t *)calloc(n_states, sizeof(size_t));
    if (!s || !cs || !thoff || !np) goto fail;
    for (i = 0; i < n_states; ++i) {
        hyq_owned_circuit *oc = NULL;
        if (!states[i] || hyq_owned_circuit_new(states[i], &oc) < 0 || !oc) goto fail;
        if (ex_keep(s, oc) < 0) goto fail;
        cs[i] = hyq_owned_circuit_get(oc);
        if (i == 0) nq = cs[i]->nqubits;
        if (cs[i]->nqubits != nq || nq < 1 || nq > HYQ_PRIM_MAX_QUBITS - 1) goto fail;
        np[i] = (size_t)cs[i]->nparams;
        if (np[i] > 0 && (!state_thetas || !state_thetas[i])) goto fail;
        if (!hyq__ex_angles_finite(cs[i], np[i] > 0 ? state_thetas[i] : NULL)) goto fail;
        thoff[i] = ntheta; ntheta += np[i];
    }
    qm = (1ULL << nq) - 1ULL; anc = nq; ab = 1ULL << anc;
    if (!ex_obs_ok(H, qm)) goto fail;
    s->n_report = opts->n_states; s->nq = nq; s->sv_tol = opts->sv_tol; s->shots = opts->shots_per_group;
    if (hyq__ex_hplan_init(&hp, H, nq, opts->group_commuting, opts->shots_per_group, opts->fold) < 0) goto fail;
    if (hyq__ex_hplan_init(&hq, H, nq, opts->group_commuting, 1, opts->fold) < 0) goto fail;
    /* thetas: [per-state | per pair (i<j) theta_i, theta_j | per diagonal body theta_i, theta_i]; never reallocated */
    s->thetas = (double *)calloc(ntheta * (n_states + (opts->measure_diagonal ? 2 : 0)) + 1, sizeof(double));
    s->vals = (double *)calloc(2 * (n_states + 1), sizeof(double));
    if (!s->thetas || !s->vals) goto fail;
    for (i = 0; i < n_states; ++i) if (np[i]) memcpy(s->thetas + thoff[i], state_thetas[i], np[i] * sizeof(double));
    tpos = ntheta;
    for (i = 0; i < n_states; ++i) {
        if (ex_noqkd_diag(s, &hp, i, cs[i], s->thetas + thoff[i], opts->fold) < 0) goto fail;
        if (!opts->measure_diagonal) { if (ex_push(&s->m, -1, i, i, 0, 1.0, 0.0) < 0) goto fail; }
    }
    for (i = 0; i < n_states; ++i)
        for (j = i + (opts->measure_diagonal ? 0 : 1); j < n_states; ++j) {
            hyq_owned_circuit *bo = NULL;
            const hyq_circuit *body;
            double *th = s->thetas + tpos;
            const int diag = i == j;
            if (hyq_prim_overlap_hadamard_new(cs[i], cs[j], HYQ_OVERLAP_CTRL_BOTH, HYQ_PRIM_BODY_ONLY, &bo) < 0 || !bo) goto fail;
            if (ex_keep(s, bo) < 0) goto fail;
            body = hyq_owned_circuit_get(bo);
            if (np[i]) memcpy(th, state_thetas[i], np[i] * sizeof(double));
            if (np[j]) memcpy(th + np[i], state_thetas[j], np[j] * sizeof(double));
            tpos += np[i] + np[j];
            if (diag) { /* S_ii = Re <psi_i|psi_i> */
                const size_t d0 = s->ndesc;
                hyq_owned_circuit *tl = NULL;
                if (ex_push(&s->m, (int64_t)s->nmeas, i, i, 0, 1.0, 0.0) < 0) goto fail;
                if (opts->shots_per_group == 0) {
                    if (ex_obs1(s, ab, 0, 1.0) < 0 || ex_item(s, body, th, NULL, 0, opts->fold, d0) < 0) goto fail;
                } else {
                    if (hyq__ex_tail(nq + 1, 0, 0, anc, 1, &tl) < 0 || ex_keep(s, tl) < 0) goto fail;
                    if (ex_obs1(s, 0, ab, 1.0) < 0 || ex_item(s, body, th, tl, opts->shots_per_group, opts->fold, d0) < 0) goto fail;
                }
                continue;
            }
            if (opts->shots_per_group == 0) { /* X_a, Y_a, X_a H', Y_a H' */
                const size_t d0 = s->ndesc, u0 = s->nmeas;
                if (ex_obs1(s, ab, 0, 1.0) < 0 || ex_obs1(s, ab, ab, 1.0) < 0) goto fail;
                if (ex_push(&s->m, (int64_t)u0, i, j, 0, 1.0, 0.0) < 0 || ex_push(&s->m, (int64_t)u0 + 1, i, j, 0, 0.0, 1.0) < 0) goto fail;
                if (ex_push(&s->m, (int64_t)u0, i, j, 1, hp.e_const, 0.0) < 0 || ex_push(&s->m, (int64_t)u0 + 1, i, j, 1, 0.0, hp.e_const) < 0) goto fail;
                if (hp.nterm > 0) {
                    int b;
                    for (b = 0; b < 2; ++b) {
                        if (ex_desc_new(s) < 0) goto fail;
                        for (t = 0; t < hp.nterm; ++t)
                            if (ex_term(s, hp.terms[t].x | ab, hp.terms[t].z | (b ? ab : 0), hp.terms[t].coeff) < 0) goto fail;
                    }
                    if (ex_push(&s->m, (int64_t)u0 + 2, i, j, 1, 1.0, 0.0) < 0 || ex_push(&s->m, (int64_t)u0 + 3, i, j, 1, 0.0, 1.0) < 0) goto fail;
                }
                if (ex_item(s, body, th, NULL, 0, opts->fold, d0) < 0) goto fail;
                continue;
            }
            { /* sampled: per clique g, an X-anc and a Y-anc item sharing the body; clique 0 also gives Z_anc */
                const size_t Cb = hq.nterm == 0 ? 1 : hq.C;
                for (g = 0; g < Cb; ++g) {
                    int b;
                    for (b = 0; b < 2; ++b) {
                        hyq_owned_circuit *tl = NULL;
                        const size_t d0 = s->ndesc, u0 = s->nmeas;
                        if (hq.nterm > 0) {
                            if (ex_desc_new(s) < 0) goto fail;
                            for (t = 0; t < hq.gobs[g].nterms; ++t)
                                if (ex_term(s, 0, hq.gobs[g].terms[t].z | ab, hq.gobs[g].terms[t].coeff) < 0) goto fail;
                            if (ex_push(&s->m, (int64_t)u0, i, j, 1, b ? 0.0 : 1.0, b ? 1.0 : 0.0) < 0) goto fail;
                        }
                        if (g == 0) {
                            const int64_t uz = (int64_t)(u0 + (hq.nterm > 0 ? 1 : 0));
                            if (ex_obs1(s, 0, ab, 1.0) < 0) goto fail;
                            if (ex_push(&s->m, uz, i, j, 0, b ? 0.0 : 1.0, b ? 1.0 : 0.0) < 0) goto fail;
                            if (ex_push(&s->m, uz, i, j, 1, b ? 0.0 : hp.e_const, b ? hp.e_const : 0.0) < 0) goto fail;
                        }
                        if (hyq__ex_tail(nq + 1, hq.nterm ? hq.gmx[g] : 0, hq.nterm ? hq.gmz[g] : 0, anc, b ? 2 : 1, &tl) < 0 || ex_keep(s, tl) < 0) goto fail;
                        if (ex_item(s, body, th, tl, opts->shots_per_group, opts->fold, d0) < 0) goto fail;
                    }
                }
            }
        }
    ex_compact(&s->m);
    for (g = 0; g < hp.C; ++g) { /* items reference the plan's tails: move their ownership to s */
        hyq_owned_circuit *tl = hp.tails[g];
        hp.tails[g] = NULL;
        if (ex_keep(s, tl) < 0) goto fail;
    }
    if (ex_model_alloc(&s->m, n_states, s->nmeas) < 0 || ex_fix_obs(s) < 0) goto fail;
    free(cs); free(thoff); free(np);
    hyq__ex_hplan_free(&hp); hyq__ex_hplan_free(&hq);
    return &s->base;
fail:
    free(cs); free(thoff); free(np);
    hyq__ex_hplan_free(&hp); hyq__ex_hplan_free(&hq);
    ex_destroy(s);
    return NULL;
}

/* ================================================================== diagnostics */
int hyq_qse_diagnostics(const hyq_alg *alg, size_t *kept_rank_out, double *cond_s_out) {
    const ex_t *s;
    if (!alg || alg->next != ex_next || !alg->self) return HYQ_E_ARG;
    s = (const ex_t *)alg->self;
    if (s->phase != EX_DONE || !s->m.solved) return HYQ_E_ARG;
    if (kept_rank_out) *kept_rank_out = s->m.rank;
    if (cond_s_out) *cond_s_out = s->m.cond;
    return HYQ_OK;
}
