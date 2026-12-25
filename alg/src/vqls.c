/* alg/src/vqls.c - hyq_vqls: variational linear solver A x = b on a real single-bond RY-CZ ansatz.

   State access is hardware-honest: every evaluation of a parameter vector emits D = 2^n HYQ_AVERAGES items
   (one per tomography setting m) of all-Z Pauli observables, and the real density matrix R is rebuilt with
   Walsh-Hadamard transforms (setting 0: diagonal; setting m >= 1: the pairs (i, i ^ m) through a parameter-free
   CX chain + H tail). The state is the leading eigenvector of R (purify_state = 1) or a diagonal + sign estimate.
   Training is damped Gauss-Newton (hyq_gauss_newton_step) on the variable-projection residual
   r = alpha A v - b_hat with a one-shift sign-aligned Jacobian; refinement passes are memoryless 1-D updates.
   Pure C99, no mutable global state. */
#include "hyq/alg.h"
#include "hyq/ansatz.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VQ_PI 3.14159265358979323846
#define VQ_MAX_N 1024
#define VQ_MAX_ITEMS 65536 /* items per emitted request */
#define VQ_STEP_CLIP 1.5
#define VQ_MAX_TRIALS 4
#define VQ_STALL_STEPS 4
#define VQ_STALL_REL 0.02
#define VQ_JACOBI_SWEEPS 30

static uint64_t vq_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

enum { PH_START_PASS, PH_BASE, PH_SHIFT, PH_TRIAL, PH_DONE, PH_FAILED };

typedef struct {
    hyq_alg base; /* must stay first: base.self == this */
    hyq_vqls_options o;
    size_t N, D, np;   /* problem size, padded size 2^n, parameter count */
    int32_t n, B;
    double *A, *c, *Ap, *b, bnorm; /* dense A (N x N, duplicates summed), column norms, padded A_hat (D x D), b */
    /* circuits */
    hyq_op *aops, *tops;
    hyq_circuit ansatz, *tails;     /* tails[m], m = 1..D-1 (tails[0] unused) */
    hyq_pauli *terms;
    hyq_observable *obs;            /* setting m observables start at obs + oofs[m] */
    size_t *oofs, *onum;
    /* request buffers */
    hyq_item *items;
    hyq_request req;
    size_t gcap;                    /* groups (parameter vectors) per request */
    uint64_t req_counter;
    int awaiting;
    /* evaluation queue */
    double *qth;                    /* [qcap * np] parameter vectors */
    double *qv;                     /* [qcap * D] extracted unit states */
    size_t qn, qsent, qdone, qcap;
    /* refinement */
    double *x, *ro, *bh, rnorm_outer;
    int32_t pass;
    /* inner GN state */
    double *th, *v, *th_best, *v_best, *thtr, *step, *J, *r, *w, *wm, *dv;
    double rn, rn_best, lam;
    int32_t iter, trial, stall, restart;
    int phase, status;
    uint32_t flags;
    /* scratch */
    double *R, *Vj, *f;
    double *xr; hyq_report rep_buf;
    char err[256];
} vqls_t;

static int vq_fail(vqls_t *s, int code, const char *msg) {
    s->status = code; s->phase = PH_FAILED;
    snprintf(s->err, sizeof(s->err), "%s", msg);
    return code;
}

/* ------------------------------------------------------------------ linear algebra helpers */
static double vq_dot(const double *a, const double *b, size_t n) { double t = 0.0; size_t i; for (i = 0; i < n; ++i) t += a[i] * b[i]; return t; }
static double vq_nrm(const double *a, size_t n) {
    double sc = 0.0, ss = 1.0; size_t i;
    for (i = 0; i < n; ++i) if (a[i] != 0.0) {
        const double t = fabs(a[i]);
        if (sc < t) { ss = 1.0 + ss * (sc / t) * (sc / t); sc = t; } else ss += (t / sc) * (t / sc);
    }
    return sc * sqrt(ss);
}
static void vq_matvec(const double *M, size_t rows, size_t cols, const double *x, double *y) {
    size_t i, j;
    for (i = 0; i < rows; ++i) { double t = 0.0; for (j = 0; j < cols; ++j) t += M[i * cols + j] * x[j]; y[i] = t; }
}
static void vq_wht(double *f, size_t len) {
    size_t h, i, j;
    for (h = 1; h < len; h <<= 1)
        for (i = 0; i < len; i += h << 1)
            for (j = i; j < i + h; ++j) { const double a = f[j], b = f[j + h]; f[j] = a + b; f[j + h] = a - b; }
}

/* leading eigenvector of the symmetric D x D matrix R (destroyed) by cyclic Jacobi; V is D x D scratch */
static void vq_jacobi_top(double *R, double *V, size_t D, double *out) {
    size_t i, j, k, p, q, best = 0; int sw;
    for (i = 0; i < D; ++i) for (j = 0; j < D; ++j) V[i * D + j] = i == j ? 1.0 : 0.0;
    for (sw = 0; sw < VQ_JACOBI_SWEEPS; ++sw) {
        double off = 0.0, tot = 0.0;
        for (i = 0; i < D; ++i) for (j = 0; j < D; ++j) { const double t = R[i * D + j] * R[i * D + j]; tot += t; if (i != j) off += t; }
        if (!(off > 1e-30 * tot)) break;
        for (p = 0; p < D; ++p) for (q = p + 1; q < D; ++q) {
            const double apq = R[p * D + q];
            double th, t, cs, sn;
            if (apq == 0.0) continue;
            th = (R[q * D + q] - R[p * D + p]) / (2.0 * apq);
            t = (th >= 0.0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
            cs = 1.0 / sqrt(t * t + 1.0); sn = t * cs;
            for (k = 0; k < D; ++k) { /* columns p, q */
                const double rkp = R[k * D + p], rkq = R[k * D + q];
                R[k * D + p] = cs * rkp - sn * rkq; R[k * D + q] = sn * rkp + cs * rkq;
            }
            for (k = 0; k < D; ++k) { /* rows p, q */
                const double rpk = R[p * D + k], rqk = R[q * D + k];
                R[p * D + k] = cs * rpk - sn * rqk; R[q * D + k] = sn * rpk + cs * rqk;
            }
            for (k = 0; k < D; ++k) {
                const double vkp = V[k * D + p], vkq = V[k * D + q];
                V[k * D + p] = cs * vkp - sn * vkq; V[k * D + q] = sn * vkp + cs * vkq;
            }
        }
    }
    for (i = 1; i < D; ++i) if (R[i * D + i] > R[best * D + best]) best = i;
    for (i = 0; i < D; ++i) out[i] = V[i * D + best];
}

/* ------------------------------------------------------------------ state reconstruction */
/* means[m] points at the nobs means of setting m; writes the unit state estimate to out */
static void vq_reconstruct(vqls_t *s, const double *const *means, double *out) {
    const size_t D = s->D, H = D / 2;
    double *R = s->R, *f = s->f, nv;
    size_t i, m, k, S;
    /* diagonal: f[S] = <Z_S>, f[0] = 1 */
    f[0] = 1.0;
    for (S = 1; S < D; ++S) f[S] = means[0][S - 1];
    vq_wht(f, D);
    for (i = 0; i < D; ++i) R[i * D + i] = f[i] / (double)D;
    for (m = 1; m < D; ++m) {
        const size_t piv = m & (~m + 1), lo = piv - 1;
        for (S = 0, k = 0; S < D; ++S) if (!(S & piv)) { f[(S & lo) | ((S >> 1) & ~lo)] = means[m][k]; ++k; }
        vq_wht(f, H);
        for (i = 0; i < D; ++i) if (!(i & piv)) {
            const double val = f[(i & lo) | ((i >> 1) & ~lo)] / (double)D;
            R[i * D + (i ^ m)] = val; R[(i ^ m) * D + i] = val;
        }
    }
    if (s->o.purify_state) vq_jacobi_top(R, s->Vj, D, out);
    else {
        size_t mx = 0;
        for (i = 1; i < D; ++i) if (R[i * D + i] > R[mx * D + mx]) mx = i;
        for (i = 0; i < D; ++i) {
            const double d = R[i * D + i] > 0.0 ? sqrt(R[i * D + i]) : 0.0;
            out[i] = (i != mx && R[mx * D + i] < 0.0) ? -d : d;
        }
    }
    nv = vq_nrm(out, D);
    if (!(nv > 0.0) || !isfinite(nv)) { for (i = 0; i < D; ++i) out[i] = 0.0; out[0] = 1.0; }
    else for (i = 0; i < D; ++i) out[i] /= nv;
}

/* ------------------------------------------------------------------ evaluation queue */
static void vq_queue_reset(vqls_t *s) { s->qn = s->qsent = s->qdone = 0; }
static double *vq_queue_push(vqls_t *s) { return s->qth + (s->qn++) * s->np; }

/* variable-projection residual of a unit state v against b_hat: r = alpha A v - b_hat; returns ||r|| */
static double vq_resid(vqls_t *s, const double *v, double *w, double *r, double *alpha_out) {
    const size_t D = s->D; double ww, a; size_t i;
    vq_matvec(s->Ap, D, D, v, w);
    ww = vq_dot(w, w, D);
    a = ww > 0.0 ? vq_dot(s->bh, w, D) / ww : 0.0;
    for (i = 0; i < D; ++i) r[i] = a * w[i] - s->bh[i];
    if (alpha_out) *alpha_out = a;
    return vq_nrm(r, D);
}

static void vq_random_theta(vqls_t *s, double *th) {
    size_t k;
    const uint64_t key = vq_mix(s->o.seed ^ vq_mix(0x7e7aULL ^ ((uint64_t)(uint32_t)s->pass << 32) ^ (uint64_t)(uint32_t)s->restart));
    for (k = 0; k < s->np; ++k) th[k] = (2.0 * (double)(vq_mix(key + k) >> 11) / 9007199254740992.0 - 1.0) * VQ_PI;
}

static void vq_queue_base(vqls_t *s) { vq_queue_reset(s); memcpy(vq_queue_push(s), s->th, s->np * sizeof(double)); s->phase = PH_BASE; }
static void vq_queue_shifts(vqls_t *s) {
    size_t mu;
    vq_queue_reset(s);
    for (mu = 0; mu < s->np; ++mu) { double *t = vq_queue_push(s); memcpy(t, s->th, s->np * sizeof(double)); t[mu] += VQ_PI / 2.0; }
    s->phase = PH_SHIFT;
}
/* GN step at the current lambda; queues a trial (returns 0) or reports a numeric failure of the solve (< 0) */
static int vq_queue_trial(vqls_t *s) {
    size_t k; int rc = hyq_gauss_newton_step(s->D, s->np, s->J, s->r, s->lam, s->step);
    if (rc < 0) return rc;
    vq_queue_reset(s);
    {
        double *t = vq_queue_push(s);
        for (k = 0; k < s->np; ++k) {
            const double d = s->step[k] > VQ_STEP_CLIP ? VQ_STEP_CLIP : s->step[k] < -VQ_STEP_CLIP ? -VQ_STEP_CLIP : s->step[k];
            t[k] = s->th[k] + d;
        }
        memcpy(s->thtr, t, s->np * sizeof(double));
    }
    s->phase = PH_TRIAL;
    return 0;
}

/* memoryless 1-D update from this pass only: y = v_best / c, w = A y = A_hat v_best (formed in the equilibrated
   system, so it cannot overflow), x += alpha y with each entry formed as (alpha v_j) / c_j. A non-finite alpha or
   update means the step is not representable (r005 re-audit BUG2): HYQ_E_NUMERIC, never HYQ_OK with Inf / NaN. */
static int vq_finish_pass(vqls_t *s) {
    const size_t N = s->N, D = s->D; size_t i, j; double ww, a;
    double *wy = s->wm, *xn = s->w; /* scratch of length D >= N */
    for (i = 0; i < N; ++i) { double t = 0.0; for (j = 0; j < N; ++j) t += s->Ap[i * D + j] * s->v_best[j]; wy[i] = t; }
    ww = vq_dot(wy, wy, N);
    a = ww > 0.0 ? vq_dot(s->ro, wy, N) / ww : 0.0;
    if (!isfinite(a)) return vq_fail(s, HYQ_E_NUMERIC, "hyq_vqls: refinement scale alpha is not finite");
    for (j = 0; j < N; ++j) {
        xn[j] = s->x[j] + (a * s->v_best[j]) / s->c[j];
        if (!isfinite(xn[j])) return vq_fail(s, HYQ_E_NUMERIC, "hyq_vqls: solution update overflows (x not representable in binary64)");
    }
    memcpy(s->x, xn, N * sizeof(double));
    ++s->pass;
    s->phase = PH_START_PASS;
    return HYQ_OK;
}

/* advance the state machine until an evaluation is queued or the run ends */
static int vq_advance(vqls_t *s) {
    for (;;) {
        if (s->phase == PH_START_PASS) {
            const size_t N = s->N, D = s->D; size_t i;
            vq_matvec(s->A, N, N, s->x, s->ro);
            for (i = 0; i < N; ++i) s->ro[i] = s->b[i] - s->ro[i];
            s->rnorm_outer = vq_nrm(s->ro, N);
            if (!isfinite(s->rnorm_outer)) return vq_fail(s, HYQ_E_NUMERIC, "hyq_vqls: residual b - A x is not finite");
            if (s->pass > s->o.refine_passes || s->rnorm_outer <= s->o.tol * s->bnorm || !(s->rnorm_outer > 0.0)) { s->phase = PH_DONE; return 0; }
            for (i = 0; i < D; ++i) s->bh[i] = i < N ? s->ro[i] / s->rnorm_outer : 0.0;
            s->restart = 0; s->iter = 0; s->stall = 0; s->lam = s->o.gn_damping; s->rn_best = HUGE_VAL;
            vq_random_theta(s, s->th);
            vq_queue_base(s);
            return 0;
        }
        if (s->phase == PH_BASE) { /* evaluated s->th */
            memcpy(s->v, s->qv, s->D * sizeof(double));
            s->rn = vq_resid(s, s->v, s->w, s->r, NULL);
            if (s->rn < s->rn_best) { s->rn_best = s->rn; memcpy(s->v_best, s->v, s->D * sizeof(double)); memcpy(s->th_best, s->th, s->np * sizeof(double)); }
            if (s->iter >= s->o.max_iters || s->rn <= s->o.tol) { if (vq_finish_pass(s) < 0) return s->status; continue; }
            vq_queue_shifts(s);
            return 0;
        }
        if (s->phase == PH_SHIFT) { /* evaluated the nparams shifted vectors: build r, J */
            const size_t D = s->D, np = s->np; size_t mu, i; double alpha, ww;
            s->rn = vq_resid(s, s->v, s->w, s->r, &alpha);
            ww = vq_dot(s->w, s->w, D);
            for (mu = 0; mu < np; ++mu) {
                const double *p = s->qv + mu * D;
                const double sg = vq_dot(p, s->v, D) < 0.0 ? -1.0 : 1.0; /* sign alignment */
                double proj;
                for (i = 0; i < D; ++i) s->dv[i] = sg * p[i] / sqrt(2.0) - 0.5 * s->v[i];
                vq_matvec(s->Ap, D, D, s->dv, s->wm);
                proj = ww > 0.0 ? vq_dot(s->w, s->wm, D) / ww : 0.0;
                for (i = 0; i < D; ++i) s->J[i * np + mu] = alpha * (s->wm[i] - proj * s->w[i]);
            }
            s->trial = 0;
            for (;;) {
                const int rc = vq_queue_trial(s);
                if (rc == 0) return 0;
                if (rc != HYQ_E_NUMERIC) return vq_fail(s, rc, "hyq_vqls: Gauss-Newton step failed");
                s->lam = s->lam * 5.0 > 1e6 ? 1e6 : s->lam * 5.0; /* singular at this damping: treat as a failed trial */
                if (++s->trial >= VQ_MAX_TRIALS) break;
            }
            s->phase = PH_TRIAL; s->trial = VQ_MAX_TRIALS; /* fall through to the iteration bookkeeping, nothing accepted */
            s->qn = 0;
        }
        if (s->phase == PH_TRIAL) {
            const double rn_old = s->rn; int accepted = 0;
            if (s->qn > 0) { /* a trial was evaluated */
                double rt = vq_resid(s, s->qv, s->w, s->wm, NULL);
                if (rt * rt < s->rn * s->rn) {
                    memcpy(s->th, s->thtr, s->np * sizeof(double)); memcpy(s->v, s->qv, s->D * sizeof(double));
                    s->rn = rt; accepted = 1;
                    s->lam = s->lam / 3.0 < 1e-7 ? 1e-7 : s->lam / 3.0;
                    if (rt < s->rn_best) { s->rn_best = rt; memcpy(s->v_best, s->v, s->D * sizeof(double)); memcpy(s->th_best, s->th, s->np * sizeof(double)); }
                } else {
                    s->lam = s->lam * 5.0 > 1e6 ? 1e6 : s->lam * 5.0;
                    if (++s->trial < VQ_MAX_TRIALS) {
                        int rc;
                        while ((rc = vq_queue_trial(s)) == HYQ_E_NUMERIC && ++s->trial < VQ_MAX_TRIALS) s->lam = s->lam * 5.0 > 1e6 ? 1e6 : s->lam * 5.0;
                        if (rc == 0) return 0;
                        if (rc != HYQ_E_NUMERIC) return vq_fail(s, rc, "hyq_vqls: Gauss-Newton step failed");
                    }
                }
            }
            /* one GN iteration done (accepted, or all trials rejected) */
            ++s->iter;
            if (!accepted || (rn_old - s->rn) < VQ_STALL_REL * rn_old) ++s->stall; else s->stall = 0;
            if (s->iter >= s->o.max_iters || s->rn <= s->o.tol) { if (vq_finish_pass(s) < 0) return s->status; continue; }
            if (s->stall >= VQ_STALL_STEPS && s->rn > (s->o.tol > VQ_STALL_REL ? s->o.tol : VQ_STALL_REL)) {
                ++s->restart; s->stall = 0; s->lam = s->o.gn_damping; /* best (theta, v) kept; no vector mixing */
                vq_random_theta(s, s->th);
                vq_queue_base(s);
                return 0;
            }
            vq_queue_shifts(s);
            return 0;
        }
        return 0; /* PH_DONE / PH_FAILED */
    }
}

/* ------------------------------------------------------------------ vtable */
static int vq_next(void *self, const hyq_request **out) {
    vqls_t *s = (vqls_t *)self; size_t g, m, it = 0, ng;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == PH_FAILED) return s->status;
    if (s->phase == PH_DONE) return HYQ_DONE;
    if (s->awaiting) { *out = &s->req; return HYQ_NEED_DATA; }
    ng = s->qn - s->qsent; if (ng > s->gcap) ng = s->gcap;
    for (g = 0; g < ng; ++g) {
        const double *th = s->qth + (s->qsent + g) * s->np;
        for (m = 0; m < s->D; ++m, ++it) {
            hyq_item *I = &s->items[it];
            I->circuit = &s->ansatz; I->theta = th; I->tail = m ? &s->tails[m] : NULL;
            I->kind = HYQ_AVERAGES; I->fold = 1; I->shots = s->o.shots_per_setting;
            I->nobs = s->onum[m]; I->obs = s->obs + s->oofs[m];
        }
    }
    s->req.id = ++s->req_counter; s->req.nitems = it; s->req.items = s->items;
    s->awaiting = 1;
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static int vq_feed(void *self, const hyq_reply *rep) {
    vqls_t *s = (vqls_t *)self; size_t g, m, k, ng;
    const double *means[VQ_MAX_N * 2];
    if (s->phase == PH_FAILED) return s->status;
    if (!s->awaiting) return vq_fail(s, HYQ_E_ARG, "hyq_vqls: feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->req.nitems || (rep->nitems && !rep->results))
        return vq_fail(s, HYQ_E_ARG, "hyq_vqls: reply does not match the outstanding request");
    for (k = 0; k < rep->nitems; ++k) {
        const hyq_result *res = &rep->results[k];
        if (res->status < 0) {
            char b[96]; snprintf(b, sizeof(b), "hyq_vqls: backend item %lu failed with status %d", (unsigned long)k, (int)res->status);
            return vq_fail(s, res->status, b);
        }
        if (!res->mean) return vq_fail(s, HYQ_E_BACKEND, "hyq_vqls: AVERAGES result without means");
        for (m = 0; m < s->req.items[k].nobs; ++m) if (!isfinite(res->mean[m])) return vq_fail(s, HYQ_E_NUMERIC, "hyq_vqls: non-finite expectation value");
        s->flags |= res->flags;
    }
    ng = s->req.nitems / s->D;
    for (g = 0; g < ng; ++g) {
        for (m = 0; m < s->D; ++m) means[m] = rep->results[g * s->D + m].mean;
        vq_reconstruct(s, means, s->qv + (s->qsent + g) * s->D);
    }
    s->qsent += ng; s->qdone = s->qsent; s->awaiting = 0;
    if (s->qdone < s->qn) return HYQ_OK;
    vq_advance(s);
    return s->phase == PH_FAILED ? s->status : HYQ_OK;
}

static int vq_report(void *self, hyq_report *out) {
    vqls_t *s = (vqls_t *)self; size_t i; double rn = 0.0;
    if (!out) return HYQ_E_ARG;
    if (s->phase == PH_FAILED) return s->status;
    if (s->bnorm > 0.0) {
        vq_matvec(s->A, s->N, s->N, s->x, s->xr);
        for (i = 0; i < s->N; ++i) s->xr[i] -= s->b[i];
        rn = vq_nrm(s->xr, s->N) / s->bnorm;
        if (!isfinite(rn)) return vq_fail(s, HYQ_E_NUMERIC, "hyq_vqls: final residual is not finite");
    }
    memcpy(s->xr, s->x, s->N * sizeof(double));
    s->rep_buf.error = rn;
    s->rep_buf.converged = rn <= s->o.tol ? 1 : 0;
    s->rep_buf.flags = s->flags;
    s->rep_buf.nvalues = s->N; s->rep_buf.values = s->xr;
    s->rep_buf.problem_size = s->N; s->rep_buf.quantum_size = s->N;
    *out = s->rep_buf;
    return HYQ_OK;
}

static const char *vq_error(void *self) { vqls_t *s = (vqls_t *)self; return s->err[0] ? s->err : "hyq_vqls: no error"; }

static void vq_destroy(void *self) {
    vqls_t *s = (vqls_t *)self;
    if (!s) return;
    free(s->A); free(s->c); free(s->Ap); free(s->b); free(s->aops); free(s->tops); free(s->tails); free(s->terms);
    free(s->obs); free(s->oofs); free(s->onum); free(s->items); free(s->qth); free(s->qv); free(s->x); free(s->ro);
    free(s->bh); free(s->th); free(s->v); free(s->th_best); free(s->v_best); free(s->thtr); free(s->step); free(s->J);
    free(s->r); free(s->w); free(s->wm); free(s->dv); free(s->R); free(s->Vj); free(s->f); free(s->xr);
    free(s);
}

/* ------------------------------------------------------------------ construction */
void hyq_vqls_options_init(hyq_vqls_options *opts) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    opts->struct_size = sizeof(*opts);
    opts->shots_per_setting = 0;
    opts->ansatz_bonds = 0;
    opts->max_iters = 40;
    opts->refine_passes = 0;
    opts->purify_state = 1;
    opts->gn_damping = 1e-2;
    opts->tol = 1e-6;
    opts->seed = 1;
}

static hyq_op vq_op(int32_t g, int32_t q0, int32_t q1, int32_t param) {
    hyq_op o; int k;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (k = 0; k < 3; ++k) { o.a[k].param = -1; o.a[k].scale = 0.0; o.a[k].shift = 0.0; }
    if (param >= 0) { o.a[0].param = param; o.a[0].scale = 1.0; }
    return o;
}

static uint64_t vq_cid(const vqls_t *s, uint64_t tag, uint64_t slot) {
    const uint64_t id = vq_mix((uint64_t)(uintptr_t)s ^ tag ^ s->o.seed) + slot;
    return id ? id : 1;
}

/* r022b hyq_vqls_ansatz_new: a caller ansatz must keep amplitudes real (H, X, Z, CX, CZ, SWAP, RY) and use every
   parameter exactly once with scale +-1 (the one-shift Gauss-Newton Jacobian assumes d psi / d theta = psi(theta +
   pi e_mu) / 2 up to sign); 1 if acceptable on n qubits */
static int vq_custom_ok(const hyq_circuit *c, int32_t n) {
    unsigned char *used; size_t i; int ok = 1;
    if (!c || c->nqubits != n || c->nparams < 1 || c->nparams > (1 << 20) || (c->nops > 0 && !c->ops)) return 0;
    used = (unsigned char *)calloc((size_t)c->nparams, 1);
    if (!used) return 0;
    for (i = 0; i < c->nops && ok; ++i) {
        const hyq_op *o = &c->ops[i];
        const int two = o->gate == HYQ_CX || o->gate == HYQ_CZ || o->gate == HYQ_SWAP;
        if (!(o->gate == HYQ_H || o->gate == HYQ_X || o->gate == HYQ_Z || o->gate == HYQ_RY || two)) { ok = 0; break; }
        if (o->q[0] < 0 || o->q[0] >= n || (two && (o->q[1] < 0 || o->q[1] >= n || o->q[1] == o->q[0]))) { ok = 0; break; }
        if (o->gate == HYQ_RY) {
            const hyq_angle a = o->a[0];
            if (!isfinite(a.shift)) { ok = 0; break; }
            if (a.param >= 0) {
                if (a.param >= c->nparams || used[a.param] || (a.scale != 1.0 && a.scale != -1.0)) { ok = 0; break; }
                used[a.param] = 1;
            }
        }
    }
    for (i = 0; ok && i < (size_t)c->nparams; ++i) if (!used[i]) ok = 0;
    free(used);
    return ok;
}

static hyq_alg *vq_new(const hyq_csr *A, const double *b, const hyq_vqls_options *opts, const hyq_circuit *custom);
hyq_alg *hyq_vqls_new(const hyq_csr *A, const double *b, const hyq_vqls_options *opts) { return vq_new(A, b, opts, NULL); }
hyq_alg *hyq_vqls_ansatz_new(const hyq_csr *A, const double *b, const hyq_circuit *custom_ansatz, const hyq_vqls_options *opts) {
    return custom_ansatz ? vq_new(A, b, opts, custom_ansatz) : NULL;
}

static hyq_alg *vq_new(const hyq_csr *A, const double *b, const hyq_vqls_options *opts, const hyq_circuit *custom) {
    vqls_t *s; size_t N, D, i, j, k, m, S, nobs_tot, nt, maxitems; int32_t n, B, q, par, placed;
    if (!A || !b || !opts) return NULL;
    if (opts->struct_size != sizeof(hyq_vqls_options)) return NULL;
    N = A->nrows;
    if (N == 0 || N != A->ncols || N > VQ_MAX_N || !A->row_ptr) return NULL;
    if (opts->ansatz_bonds < 0 || opts->max_iters < 0 || opts->refine_passes < 0 || (opts->purify_state != 0 && opts->purify_state != 1)) return NULL;
    if (!(opts->gn_damping > 0.0 && isfinite(opts->gn_damping)) || !(opts->tol >= 0.0 && isfinite(opts->tol))) return NULL;
    if (A->row_ptr[0] != 0) return NULL;
    for (i = 0; i < N; ++i) if (A->row_ptr[i + 1] < A->row_ptr[i]) return NULL;
    nt = A->row_ptr[N];
    if (nt > 0 && (!A->col_ind || !A->values)) return NULL;
    for (k = 0; k < nt; ++k) if (A->col_ind[k] < 0 || (size_t)A->col_ind[k] >= N || !isfinite(A->values[k])) return NULL;
    for (i = 0; i < N; ++i) if (!isfinite(b[i])) return NULL;

    for (n = 1, D = 2; D < N; ++n) D <<= 1;
    if (opts->ansatz_bonds > 0) B = opts->ansatz_bonds;
    else B = n == 1 ? 0 : n == 2 ? 1 : (1 << (n - 1)) + n - 3;
    if (n == 1) B = 0;
    if (B > 1 << 20) return NULL;
    if (custom) { if (!vq_custom_ok(custom, n)) return NULL; B = 0; }

    s = (vqls_t *)calloc(1, sizeof(vqls_t));
    if (!s) return NULL;
    s->o = *opts; s->N = N; s->D = D; s->n = n; s->B = B; s->np = custom ? (size_t)custom->nparams : (size_t)n + 2 * (size_t)B;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = vq_next; s->base.feed = vq_feed; s->base.report = vq_report; s->base.error = vq_error; s->base.destroy = vq_destroy;

    s->A = (double *)calloc(N * N, sizeof(double));
    s->c = (double *)calloc(N, sizeof(double));
    s->Ap = (double *)calloc(D * D, sizeof(double));
    s->b = (double *)malloc(N * sizeof(double));
    s->x = (double *)calloc(N, sizeof(double)); s->ro = (double *)calloc(N, sizeof(double)); s->xr = (double *)calloc(N, sizeof(double));
    s->bh = (double *)calloc(D, sizeof(double));
    if (!s->A || !s->c || !s->Ap || !s->b || !s->x || !s->ro || !s->xr || !s->bh) { vq_destroy(s); return NULL; }
    for (i = 0; i < N; ++i) for (k = A->row_ptr[i]; k < A->row_ptr[i + 1]; ++k) s->A[i * N + (size_t)A->col_ind[k]] += A->values[k];
    for (i = 0; i < N * N; ++i) if (!isfinite(s->A[i])) { vq_destroy(s); return NULL; } /* duplicate sums overflowing */
    memcpy(s->b, b, N * sizeof(double));
    s->bnorm = vq_nrm(b, N);
    if (!isfinite(s->bnorm)) { vq_destroy(s); return NULL; }
    for (j = 0; j < N; ++j) {
        double cj; size_t r0;
        for (r0 = 0; r0 < N; ++r0) s->xr[r0] = s->A[r0 * N + j];
        cj = vq_nrm(s->xr, N);
        if (!isfinite(cj)) { vq_destroy(s); return NULL; } /* column 2-norm overflows binary64 (r005 re-audit BUG1) */
        if (!(cj > 0.0)) { if (s->bnorm > 0.0) { vq_destroy(s); return NULL; } cj = 1.0; } /* singular column */
        s->c[j] = cj;
    }
    for (i = 0; i < D; ++i) for (j = 0; j < D; ++j)
        s->Ap[i * D + j] = (i < N && j < N) ? s->A[i * N + j] / s->c[j] : (i == j ? 1.0 : 0.0);
    if (!(s->bnorm > 0.0)) { s->phase = PH_DONE; return &s->base; } /* b = 0: x = 0 exactly */

    if (custom) { /* caller ansatz: scrubbed copy, content-hashed id (no heap address) */
        uint64_t h = vq_mix(0xC57A25ULL ^ s->o.seed);
        s->aops = (hyq_op *)malloc((custom->nops ? custom->nops : 1) * sizeof(hyq_op));
        if (!s->aops) { vq_destroy(s); return NULL; }
        for (k = 0; k < custom->nops; ++k) {
            const hyq_op *o = &custom->ops[k];
            hyq_op c = vq_op(o->gate, o->q[0], (o->gate == HYQ_CX || o->gate == HYQ_CZ || o->gate == HYQ_SWAP) ? o->q[1] : 0, -1);
            if (o->gate == HYQ_RY) c.a[0] = o->a[0];
            c.a[0].reserved = 0;
            if (c.a[0].param < 0) { c.a[0].param = -1; c.a[0].scale = 0.0; }
            if (c.a[0].shift == 0.0) c.a[0].shift = 0.0; /* -0.0 -> +0.0 */
            s->aops[k] = c;
            h = vq_mix(h ^ ((uint64_t)(uint32_t)c.gate << 40) ^ ((uint64_t)(uint32_t)c.q[0] << 20) ^ (uint64_t)(uint32_t)c.q[1]);
            h = vq_mix(h ^ (uint64_t)(uint32_t)c.a[0].param);
            { uint64_t u; memcpy(&u, &c.a[0].scale, sizeof(u)); h = vq_mix(h ^ u); memcpy(&u, &c.a[0].shift, sizeof(u)); h = vq_mix(h ^ u); }
        }
        s->ansatz.id = (h == 0 || h > UINT64_MAX - 3) ? (h >> 1) | 1ULL : h; s->ansatz.nqubits = n; s->ansatz.nparams = (int32_t)s->np;
        s->ansatz.nops = custom->nops; s->ansatz.ops = s->aops;
    } else {
    /* ansatz: RY layer, then B single CZ bonds with two RY each, alternating parity */
    s->aops = (hyq_op *)malloc(((size_t)n + 3 * (size_t)B) * sizeof(hyq_op));
    if (!s->aops) { vq_destroy(s); return NULL; }
    for (q = 0; q < n; ++q) s->aops[q] = vq_op(HYQ_RY, q, 0, q);
    for (placed = 0, par = 0, k = (size_t)n; placed < B; par ^= 1)
        for (q = par; q < n - 1 && placed < B; q += 2, ++placed) {
            const int32_t p0 = n + 2 * placed;
            s->aops[k++] = vq_op(HYQ_CZ, q, q + 1, -1);
            s->aops[k++] = vq_op(HYQ_RY, q, 0, p0);
            s->aops[k++] = vq_op(HYQ_RY, q + 1, 0, p0 + 1);
        }
    s->ansatz.id = vq_cid(s, 0xA25A72ULL, 0); s->ansatz.nqubits = n; s->ansatz.nparams = (int32_t)s->np;
    s->ansatz.nops = (size_t)n + 3 * (size_t)B; s->ansatz.ops = s->aops;
    }

    /* tomography tails: setting m >= 1 = CX(b0, bt) for the other set bits, then H(b0) */
    s->tails = (hyq_circuit *)calloc(D, sizeof(hyq_circuit));
    s->tops = (hyq_op *)malloc(D * (size_t)n * sizeof(hyq_op));
    if (!s->tails || !s->tops) { vq_destroy(s); return NULL; }
    for (m = 1; m < D; ++m) {
        hyq_op *o = s->tops + m * (size_t)n; size_t no = 0; int32_t b0 = 0, t;
        while (!((m >> b0) & 1)) ++b0;
        for (t = b0 + 1; t < n; ++t) if ((m >> t) & 1) o[no++] = vq_op(HYQ_CX, b0, t, -1);
        o[no++] = vq_op(HYQ_H, b0, 0, -1);
        s->tails[m].id = vq_cid(s, 0x7A11ULL << 20, m); s->tails[m].nqubits = n; s->tails[m].nparams = 0;
        s->tails[m].nops = no; s->tails[m].ops = o;
    }
    /* observables: setting 0 -> Z_S (S = 1..D-1); setting m -> Z_{S' | piv} over S' & piv == 0 */
    nobs_tot = (D - 1) + (D - 1) * (D / 2);
    s->terms = (hyq_pauli *)malloc(nobs_tot * sizeof(hyq_pauli));
    s->obs = (hyq_observable *)malloc(nobs_tot * sizeof(hyq_observable));
    s->oofs = (size_t *)malloc(D * sizeof(size_t)); s->onum = (size_t *)malloc(D * sizeof(size_t));
    if (!s->terms || !s->obs || !s->oofs || !s->onum) { vq_destroy(s); return NULL; }
    for (m = 0, k = 0; m < D; ++m) {
        const size_t piv = m & (~m + 1);
        s->oofs[m] = k;
        for (S = m ? 0 : 1; S < D; ++S) {
            if (m && (S & piv)) continue;
            s->terms[k].x = 0; s->terms[k].z = m ? (S | piv) : S; s->terms[k].coeff = 1.0;
            s->obs[k].nterms = 1; s->obs[k].terms = &s->terms[k];
            ++k;
        }
        s->onum[m] = k - s->oofs[m];
    }
    /* request / queue buffers */
    maxitems = VQ_MAX_ITEMS > D ? VQ_MAX_ITEMS : D;
    s->gcap = maxitems / D;
    s->qcap = s->np + 1;
    if (s->gcap > s->qcap) s->gcap = s->qcap;
    s->items = (hyq_item *)calloc(s->gcap * D, sizeof(hyq_item));
    s->qth = (double *)malloc(s->qcap * s->np * sizeof(double));
    s->qv = (double *)malloc(s->qcap * D * sizeof(double));
    s->th = (double *)malloc(s->np * sizeof(double)); s->th_best = (double *)malloc(s->np * sizeof(double));
    s->thtr = (double *)malloc(s->np * sizeof(double)); s->step = (double *)malloc(s->np * sizeof(double));
    s->v = (double *)malloc(D * sizeof(double)); s->v_best = (double *)malloc(D * sizeof(double));
    s->J = (double *)malloc(D * s->np * sizeof(double)); s->r = (double *)malloc(D * sizeof(double));
    s->w = (double *)malloc(D * sizeof(double)); s->wm = (double *)malloc(D * sizeof(double)); s->dv = (double *)malloc(D * sizeof(double));
    s->R = (double *)malloc(D * D * sizeof(double)); s->Vj = (double *)malloc(D * D * sizeof(double)); s->f = (double *)malloc(D * sizeof(double));
    if (!s->items || !s->qth || !s->qv || !s->th || !s->th_best || !s->thtr || !s->step || !s->v || !s->v_best || !s->J || !s->r ||
        !s->w || !s->wm || !s->dv || !s->R || !s->Vj || !s->f) { vq_destroy(s); return NULL; }
    s->phase = PH_START_PASS;
    vq_advance(s);
    return &s->base;
}
