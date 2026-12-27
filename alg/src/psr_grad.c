/* alg/src/psr_grad.c - r025b: parameter spectrum, exact untied parameter-shift gradients and Fubini-Study metrics
   (one request each), the Wierichs shift-rule bridge hyq_grad_opt -> hyq_opt, and the gradient VQE runner.
   Pure C99; no mutable global state. */
#include "hyq/grad.h"
#include "grad_internal.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================== small helpers */
uint64_t hyq__gr_mix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

int hyq__gr_obs_ok(const hyq_observable *H, int32_t nq) {
    const uint64_t qm = nq >= 64 ? ~0ULL : ((1ULL << nq) - 1ULL);
    size_t k;
    if (!H || H->nterms == 0 || !H->terms) return 0;
    for (k = 0; k < H->nterms; ++k)
        if (((H->terms[k].x | H->terms[k].z) & ~qm) != 0 || !isfinite(H->terms[k].coeff)) return 0;
    return 1;
}

/* ================================================================== lowering (adaptive.h convention) */
static void gr_scrub(hyq_op *o) { int a; for (a = 0; a < 3; ++a) { o->a[a].param = -1; o->a[a].scale = 0.0; o->a[a].shift = 0.0; o->a[a].reserved = 0; } }

typedef struct { hyq_op *ops; size_t n, cap; hyq__gr_occ *occ; size_t nocc, ocap; } gr_bld;

static int gr_push_op(gr_bld *b, const hyq_op *o) {
    if (b->n == b->cap) {
        size_t nc = b->cap ? 2 * b->cap : 64;
        hyq_op *p = (hyq_op *)realloc(b->ops, nc * sizeof(hyq_op));
        if (!p) return HYQ_E_MEMORY;
        b->ops = p; b->cap = nc;
    }
    b->ops[b->n++] = *o;
    return HYQ_OK;
}

static int gr_rot(gr_bld *b, int32_t g, int32_t q0, int32_t q1, uint64_t x, uint64_t z, const hyq_angle *a, double sign) {
    hyq_op o;
    memset(&o, 0, sizeof(o));
    gr_scrub(&o);
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    if (g == HYQ_PAULI_ROT) { o.x = x; o.z = z; }
    if (a->param >= 0 && a->scale != 0.0) {
        hyq__gr_occ *oc;
        if (b->nocc == b->ocap) {
            size_t nc = b->ocap ? 2 * b->ocap : 32;
            hyq__gr_occ *p = (hyq__gr_occ *)realloc(b->occ, nc * sizeof(hyq__gr_occ));
            if (!p) return HYQ_E_MEMORY;
            b->occ = p; b->ocap = nc;
        }
        oc = &b->occ[b->nocc];
        oc->p = a->param; oc->s = sign * a->scale; oc->b = sign * a->shift; oc->t = 0;
        if (g == HYQ_RX) { oc->x = 1ULL << q0; oc->z = 0; }
        else if (g == HYQ_RY) { oc->x = 1ULL << q0; oc->z = 1ULL << q0; }
        else if (g == HYQ_RZ) { oc->x = 0; oc->z = 1ULL << q0; }
        else if (g == HYQ_RZZ) { oc->x = 0; oc->z = (1ULL << q0) | (1ULL << q1); }
        else { oc->x = x; oc->z = z; }
        if (!isfinite(oc->s) || !isfinite(oc->b)) return HYQ_E_ARG;
        o.a[0].param = (int32_t)b->nocc; o.a[0].scale = 1.0; o.a[0].shift = 0.0;
        b->nocc++;
    } else {
        o.a[0].shift = sign * a->shift;
        if (!isfinite(o.a[0].shift)) return HYQ_E_ARG;
    }
    return gr_push_op(b, &o);
}

static uint64_t gr_support(const hyq_op *o) {
    uint64_t m = 0;
    if (o->gate == HYQ_PAULI_ROT) return o->x | o->z;
    if (o->q[0] >= 0) m |= 1ULL << o->q[0];
    if ((o->gate == HYQ_CX || o->gate == HYQ_CZ || o->gate == HYQ_ECR || o->gate == HYQ_SWAP || o->gate == HYQ_RZZ) && o->q[1] >= 0)
        m |= 1ULL << o->q[1];
    return m;
}

int hyq__gr_lower(const hyq_circuit *A, hyq__gr_lowered *out) {
    gr_bld b;
    size_t i, *tm = NULL;
    size_t last[64];
    int rc = HYQ_OK;
    memset(out, 0, sizeof(*out));
    memset(&b, 0, sizeof(b));
    for (i = 0; i < A->nops && rc == HYQ_OK; ++i) {
        const hyq_op *o = &A->ops[i];
        const int32_t q0 = o->q[0], q1 = o->q[1];
        switch (o->gate) {
        case HYQ_RX: case HYQ_RY: case HYQ_RZ: rc = gr_rot(&b, o->gate, q0, -1, 0, 0, &o->a[0], 1.0); break;
        case HYQ_RZZ: rc = gr_rot(&b, HYQ_RZZ, q0, q1, 0, 0, &o->a[0], 1.0); break;
        case HYQ_PAULI_ROT: rc = gr_rot(&b, HYQ_PAULI_ROT, q0, q1, o->x, o->z, &o->a[0], 1.0); break;
        case HYQ_PRX: /* RZ(-a1); RX(a0); RZ(+a1) */
            rc = gr_rot(&b, HYQ_RZ, q0, -1, 0, 0, &o->a[1], -1.0);
            if (rc == HYQ_OK) rc = gr_rot(&b, HYQ_RX, q0, -1, 0, 0, &o->a[0], 1.0);
            if (rc == HYQ_OK) rc = gr_rot(&b, HYQ_RZ, q0, -1, 0, 0, &o->a[1], 1.0);
            break;
        case HYQ_U3: /* RZ(a2); RY(a0); RZ(a1) */
            rc = gr_rot(&b, HYQ_RZ, q0, -1, 0, 0, &o->a[2], 1.0);
            if (rc == HYQ_OK) rc = gr_rot(&b, HYQ_RY, q0, -1, 0, 0, &o->a[0], 1.0);
            if (rc == HYQ_OK) rc = gr_rot(&b, HYQ_RZ, q0, -1, 0, 0, &o->a[1], 1.0);
            break;
        default: {
            hyq_op c = *o;
            gr_scrub(&c);
            if (c.gate != HYQ_PAULI_ROT) { c.x = 0; c.z = 0; }
            rc = gr_push_op(&b, &c);
        }
        }
    }
    if (rc == HYQ_OK) {
        hyq_circuit lc;
        if (b.nocc > (size_t)INT32_MAX - 1) rc = HYQ_E_ARG;
        else {
            lc.id = 1; lc.nqubits = A->nqubits; lc.nparams = (int32_t)b.nocc; lc.nops = b.n; lc.ops = b.ops;
            rc = hyq_owned_circuit_new(&lc, &out->low);
        }
    }
    if (rc == HYQ_OK) { /* ASAP times */
        size_t u = 0;
        tm = (size_t *)malloc((b.n ? b.n : 1) * sizeof(size_t));
        if (!tm) rc = HYQ_E_MEMORY;
        for (i = 0; i < 64; ++i) last[i] = 0;
        for (i = 0; rc == HYQ_OK && i < b.n; ++i) {
            const uint64_t m = gr_support(&b.ops[i]);
            size_t t = 0; int q;
            for (q = 0; q < 64; ++q) if (((m >> q) & 1) && last[q] > t) t = last[q];
            tm[i] = t + 1;
            for (q = 0; q < 64; ++q) if ((m >> q) & 1) last[q] = t + 1;
            if (b.ops[i].a[0].param >= 0 && hyq__ex_nangles(b.ops[i].gate) == 1) b.occ[u++].t = t + 1;
        }
    }
    if (rc < 0) {
        free(b.ops); free(b.occ); free(tm);
        hyq_owned_circuit_destroy(out->low); out->low = NULL;
        return rc;
    }
    out->occ = b.occ; out->U = b.nocc; out->ops = b.ops; out->nops = b.n; out->tm = tm;
    return HYQ_OK;
}

void hyq__gr_lowered_free(hyq__gr_lowered *l) {
    if (!l) return;
    hyq_owned_circuit_destroy(l->low);
    free(l->occ); free(l->ops); free(l->tm);
    memset(l, 0, sizeof(*l));
}

int hyq__gr_thu(const hyq__gr_lowered *l, const double *th, double *thu) {
    size_t u;
    for (u = 0; u < l->U; ++u) {
        thu[u] = l->occ[u].s * th[l->occ[u].p] + l->occ[u].b;
        if (!isfinite(thu[u])) return HYQ_E_NUMERIC;
    }
    return HYQ_OK;
}

/* ================================================================== spectrum */
/* continued-fraction approximation r ~ h / k with k <= dmax and |r - h/k| <= 1e-12 r; 1 on success */
static int gr_ratio(double r, int32_t dmax, int64_t *den) {
    double x = r;
    int64_t h1 = 1, h2 = 0, k1 = 0, k2 = 1;
    int it;
    for (it = 0; it < 64; ++it) {
        const double a = floor(x);
        int64_t ai, h, k;
        if (!(a >= 0.0) || a > 1e9) return 0;
        ai = (int64_t)a;
        h = ai * h1 + h2; k = ai * k1 + k2;
        if (k > (int64_t)dmax || k < 1) return 0;
        if (fabs(r - (double)h / (double)k) <= 1e-12 * r) { *den = k; return 1; }
        if (!(x - a > 0.0)) return 0;
        x = 1.0 / (x - a);
        h2 = h1; h1 = h; k2 = k1; k1 = k;
    }
    return 0;
}

void hyq__gr_spectrum(const hyq__gr_lowered *l, int32_t P, int32_t max_degree, hyq_param_spectrum *out) {
    int32_t p;
    size_t u;
    const double D = (double)max_degree;
    for (p = 0; p < P; ++p) {
        hyq_param_spectrum *sp = &out[p];
        double base = 0.0, mx = 0.0, deg = 0.0;
        int ok = 1;
        memset(sp, 0, sizeof(*sp));
        for (u = 0; u < l->U; ++u) {
            const double a = fabs(l->occ[u].s);
            if (l->occ[u].p != p) continue;
            sp->n_occurrences++;
            if (a > mx) mx = a;
            if (!ok) continue;
            if (base == 0.0) { base = a; continue; }
            {
                const double r = a / base;
                int64_t den = 1;
                if (!(r <= D && r * D >= 1.0) || !gr_ratio(r, max_degree, &den)) { ok = 0; continue; }
                base /= (double)den;
            }
        }
        sp->max_abs_scale = mx;
        if (sp->n_occurrences == 0) { sp->is_commensurate = 1; continue; }
        if (ok && !(base > 0.0 && isfinite(base))) ok = 0;
        for (u = 0; ok && u < l->U; ++u) {
            double q, m;
            if (l->occ[u].p != p) continue;
            q = fabs(l->occ[u].s) / base;
            if (!(q <= D + 0.5)) { ok = 0; break; }
            m = floor(q + 0.5);
            if (m < 1.0 || fabs(m * base - fabs(l->occ[u].s)) > 1e-10 * fabs(l->occ[u].s)) { ok = 0; break; }
            deg += m;
        }
        if (ok && deg <= D) {
            sp->is_commensurate = 1; sp->fourier_degree = (int32_t)deg; sp->base_scale = base;
        }
    }
}

int hyq_inspect_param_spectrum(const hyq_circuit *c, hyq_param_spectrum *out) {
    hyq_owned_circuit *own = NULL;
    hyq__gr_lowered L;
    int rc;
    if (!c || (!out && c->nparams != 0)) return HYQ_E_ARG; /* N2: nparams == 0 needs no output array */
    if ((rc = hyq_owned_circuit_new(c, &own)) < 0) return rc;
    if (c->nparams < 0) { hyq_owned_circuit_destroy(own); return HYQ_E_ARG; }
    if (!out) { hyq_owned_circuit_destroy(own); return HYQ_OK; }
    rc = hyq__gr_lower(hyq_owned_circuit_get(own), &L);
    hyq_owned_circuit_destroy(own);
    if (rc < 0) return rc;
    hyq__gr_spectrum(&L, c->nparams, HYQ_GRAD_MAX_DEGREE, out);
    hyq__gr_lowered_free(&L);
    return HYQ_OK;
}

/* ================================================================== overlaps */
static int gr_concat_adj(const hyq_circuit *L, hyq_owned_circuit **out) {
    hyq_owned_circuit *adj = NULL;
    const hyq_circuit *Ad;
    hyq_op *ops;
    size_t i;
    int a, rc;
    hyq_circuit c;
    if ((rc = hyq_prim_adjoint_new(L, &adj)) < 0) return rc;
    Ad = hyq_owned_circuit_get(adj);
    ops = (hyq_op *)malloc((L->nops + Ad->nops + 1) * sizeof(hyq_op));
    if (!ops) { hyq_owned_circuit_destroy(adj); return HYQ_E_MEMORY; }
    if (L->nops) memcpy(ops, L->ops, L->nops * sizeof(hyq_op));
    for (i = 0; i < Ad->nops; ++i) {
        hyq_op *o = &ops[L->nops + i];
        *o = Ad->ops[i];
        for (a = 0; a < 3; ++a) if (o->a[a].param >= 0) o->a[a].param += L->nparams;
    }
    c.id = 1; c.nqubits = L->nqubits; c.nparams = 2 * L->nparams; c.nops = L->nops + Ad->nops; c.ops = ops;
    rc = hyq_owned_circuit_new(&c, out);
    free(ops);
    hyq_owned_circuit_destroy(adj);
    return rc;
}

int hyq__gr_ov_init(hyq__gr_ov *ov, const hyq_circuit *L, int32_t mode, uint64_t shots) {
    const int32_t n = L->nqubits;
    size_t m, nt;
    int rc;
    memset(ov, 0, sizeof(*ov));
    ov->nq = n; ov->mode = mode; ov->shots = shots;
    if (L->nparams > INT32_MAX / 2) return HYQ_E_ARG;
    if (mode == HYQ_GRAD_OVERLAP_ADJOINT) {
        if (shots == 0 && n > 12) return HYQ_E_ARG;
        if ((rc = gr_concat_adj(L, &ov->c)) < 0) return rc;
        if (shots > 0) { ov->counts = 1; return HYQ_OK; }
        nt = (size_t)1 << n;
        ov->terms = (hyq_pauli *)malloc(nt * sizeof(hyq_pauli));
        if (!ov->terms) return HYQ_E_MEMORY;
        for (m = 0; m < nt; ++m) { ov->terms[m].x = 0; ov->terms[m].z = (uint64_t)m; ov->terms[m].coeff = 1.0 / (double)nt; }
    } else if (mode == HYQ_GRAD_OVERLAP_DESTRUCTIVE_SWAP) {
        if (n > 31 || (shots == 0 && n > 6)) return HYQ_E_ARG;
        if ((rc = hyq_prim_destructive_swap_new(L, L, &ov->c)) < 0) return rc;
        if (shots > 0) { ov->counts = 1; return HYQ_OK; }
        nt = (size_t)1 << (2 * n);
        ov->terms = (hyq_pauli *)malloc(nt * sizeof(hyq_pauli));
        if (!ov->terms) return HYQ_E_MEMORY;
        for (m = 0; m < nt; ++m) {
            uint64_t z = 0; double c = 1.0 / (double)((size_t)1 << n); size_t r = m; int32_t q;
            for (q = 0; q < n; ++q, r >>= 2) {
                const size_t d = r & 3;
                if (d == 1) z |= 1ULL << q;
                else if (d == 2) z |= 1ULL << (n + q);
                else if (d == 3) { z |= (1ULL << q) | (1ULL << (n + q)); c = -c; }
            }
            ov->terms[m].x = 0; ov->terms[m].z = z; ov->terms[m].coeff = c;
        }
    } else if (mode == HYQ_GRAD_OVERLAP_SWAP_TEST) {
        if (2 * n + 1 > HYQ_PRIM_MAX_QUBITS) return HYQ_E_ARG;
        if ((rc = hyq_prim_swap_test_new(L, L, &ov->c)) < 0) return rc;
        nt = 1;
        ov->terms = (hyq_pauli *)malloc(sizeof(hyq_pauli));
        if (!ov->terms) return HYQ_E_MEMORY;
        ov->terms[0].x = 0; ov->terms[0].z = 1ULL << (2 * n); ov->terms[0].coeff = 1.0;
    } else return HYQ_E_ARG;
    ov->obs.nterms = nt; ov->obs.terms = ov->terms;
    return HYQ_OK;
}

void hyq__gr_ov_free(hyq__gr_ov *ov) {
    if (!ov) return;
    hyq_owned_circuit_destroy(ov->c);
    free(ov->terms);
    memset(ov, 0, sizeof(*ov));
}

void hyq__gr_ov_item(const hyq__gr_ov *ov, hyq_item *I, const double *th2) {
    memset(I, 0, sizeof(*I));
    I->circuit = hyq_owned_circuit_get(ov->c); I->theta = th2; I->fold = 1;
    if (ov->counts) { I->kind = HYQ_COUNTS; I->shots = ov->shots; }
    else { I->kind = HYQ_AVERAGES; I->shots = ov->shots; I->nobs = 1; I->obs = &ov->obs; }
}

int hyq__gr_ov_value(const hyq__gr_ov *ov, const hyq_result *r, double *F, double *V) {
    if (r->status < 0) return r->status;
    if (!ov->counts) {
        if (!hyq__ex_result_ok(r, 1, ov->shots > 0)) return HYQ_E_NUMERIC;
        *F = r->mean[0];
        *V = (ov->shots > 0 && r->var) ? r->var[0] : 0.0;
        return HYQ_OK;
    }
    { /* Traps #19 / #31: validate the whole COUNTS reply before reading it */
        const unsigned nbits = (ov->mode == HYQ_GRAD_OVERLAP_DESTRUCTIVE_SWAP) ? 2u * (unsigned)ov->nq : (unsigned)ov->nq;
        const uint64_t km = nbits >= 64 ? ~0ULL : ((1ULL << nbits) - 1ULL);
        size_t q; uint64_t tot = 0, c0 = 0;
        if (r->nkeys == 0 || !r->keys || !r->counts) return HYQ_E_BACKEND;
        for (q = 0; q < r->nkeys; ++q) {
            if ((r->keys[q] & ~km) != 0) return HYQ_E_BACKEND;
            if (q > 0 && !(r->keys[q] > r->keys[q - 1])) return HYQ_E_BACKEND;
            if (r->counts[q] == 0 || r->counts[q] > UINT64_MAX - tot) return HYQ_E_BACKEND;
            tot += r->counts[q];
            if (r->keys[q] == 0) c0 = r->counts[q];
        }
        if (tot != ov->shots) return HYQ_E_BACKEND;
        if (ov->mode == HYQ_GRAD_OVERLAP_DESTRUCTIVE_SWAP)
            return hyq_prim_destructive_swap_parity(ov->nq, r->nkeys, r->keys, r->counts, F, V) < 0 ? HYQ_E_BACKEND : HYQ_OK;
        *F = (double)c0 / (double)tot;
        *V = *F * (1.0 - *F) / (double)(tot > 1 ? tot - 1 : 1); /* N2: unbiased variance of the mean */
        return HYQ_OK;
    }
}

/* ================================================================== linear algebra */
static void gr_jacobi(size_t n, double *a, double *v) {
    size_t p, q, k;
    int sweep;
    for (p = 0; p < n * n; ++p) v[p] = 0.0;
    for (p = 0; p < n; ++p) v[p * n + p] = 1.0;
    for (sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0, fro = 0.0;
        for (p = 0; p < n; ++p) for (q = 0; q < n; ++q) { fro += a[p * n + q] * a[p * n + q]; if (p != q) off += a[p * n + q] * a[p * n + q]; }
        if (!(off > 1e-32 * fro)) break;
        for (p = 0; p + 1 < n; ++p)
            for (q = p + 1; q < n; ++q) {
                double th, c, sn;
                const double apq = a[p * n + q];
                if (!(fabs(apq) > 1e-300)) continue;
                th = 0.5 * atan2(2.0 * apq, a[q * n + q] - a[p * n + p]);
                c = cos(th); sn = sin(th);
                for (k = 0; k < n; ++k) { const double x = a[k * n + p], y = a[k * n + q]; a[k * n + p] = c * x - sn * y; a[k * n + q] = sn * x + c * y; }
                for (k = 0; k < n; ++k) { const double x = a[p * n + k], y = a[q * n + k]; a[p * n + k] = c * x - sn * y; a[q * n + k] = sn * x + c * y; }
                for (k = 0; k < n; ++k) { const double x = v[k * n + p], y = v[k * n + q]; v[k * n + p] = c * x - sn * y; v[k * n + q] = sn * x + c * y; }
                a[p * n + q] = a[q * n + p] = 0.0;
            }
    }
}

/* M = (G + lambda I)^-1, G = eigen-modified symmetrized g */
static int gr_psd_inverse(size_t P, const double *g, double lambda, int abs_mode, double *M) {
    double *a, *V, *w;
    double mx = 0.0;
    size_t i, j, k;
    if (P == 0) return HYQ_OK;
    a = (double *)hyq__gr_malloc2(P, P, sizeof(double)); V = (double *)hyq__gr_malloc2(P, P, sizeof(double));
    w = (double *)malloc(P * sizeof(double));
    if (!a || !V || !w) { free(a); free(V); free(w); return HYQ_E_MEMORY; }
    for (i = 0; i < P; ++i)
        for (j = 0; j < P; ++j) {
            const double x = 0.5 * g[i * P + j] + 0.5 * g[j * P + i];
            a[i * P + j] = x;
            if (!isfinite(x)) { free(a); free(V); free(w); return HYQ_E_NUMERIC; }
            if (fabs(x) > mx) mx = fabs(x);
        }
    if (mx > 0.0) {
        for (i = 0; i < P * P; ++i) a[i] /= mx;
        gr_jacobi(P, a, V);
    } else {
        for (i = 0; i < P * P; ++i) { a[i] = 0.0; V[i] = 0.0; }
        for (i = 0; i < P; ++i) V[i * P + i] = 1.0;
    }
    for (k = 0; k < P; ++k) {
        double mu = a[k * P + k] * mx;
        if (abs_mode) mu = fabs(mu);
        else if (mu < 0.0) mu = 0.0;
        w[k] = 1.0 / (mu + lambda);
    }
    for (i = 0; i < P; ++i)
        for (j = 0; j < P; ++j) {
            double d = 0.0;
            for (k = 0; k < P; ++k) d += V[i * P + k] * w[k] * V[j * P + k];
            if (!isfinite(d)) { free(a); free(V); free(w); return HYQ_E_NUMERIC; }
            M[i * P + j] = d;
        }
    free(a); free(V); free(w);
    return HYQ_OK;
}

int hyq__gr_psd_solve(size_t P, const double *g, const double *v, double alpha, double lambda, int abs_mode, double *d) {
    double *M;
    size_t i, j;
    int rc;
    if (P == 0) return HYQ_OK;
    M = (double *)hyq__gr_malloc2(P, P, sizeof(double));
    if (!M) return HYQ_E_MEMORY;
    if ((rc = gr_psd_inverse(P, g, lambda, abs_mode, M)) < 0) { free(M); return rc; }
    for (i = 0; i < P; ++i) {
        double s = 0.0;
        for (j = 0; j < P; ++j) s += M[i * P + j] * v[j];
        d[i] = -alpha * s;
        if (!isfinite(d[i])) { free(M); return HYQ_E_NUMERIC; }
    }
    free(M);
    return HYQ_OK;
}

/* ================================================================== measurement engine (value / gradient / metric) */
typedef struct {
    int32_t nq, P;
    hyq__gr_lowered L;
    hyq__ex_hplan hp; int have_hp;
    int32_t metric, mode;
    uint64_t mshots;
    hyq__gr_ov ov; int have_ov;
    size_t nblk; size_t *blk_start, *blk_occ;
    hyq_owned_circuit **blk_pre, **blk_tail; hyq_pauli *blk_terms; hyq_observable *blk_single;
    size_t *blk_soff, *blk_cnt;
    hyq_item *items; size_t nitems, icap;
    double *ith; size_t ithcap;
    double *thu, *gu, *gvu, *gt;
    int nv, ng, nm;
} gr_eng;

static void gr_eng_free(gr_eng *e) {
    size_t b;
    if (e->have_hp) hyq__ex_hplan_free(&e->hp);
    if (e->have_ov) hyq__gr_ov_free(&e->ov);
    if (e->blk_pre) for (b = 0; b < e->nblk; ++b) hyq_owned_circuit_destroy(e->blk_pre[b]);
    if (e->blk_tail) for (b = 0; b < e->nblk; ++b) hyq_owned_circuit_destroy(e->blk_tail[b]);
    hyq__gr_lowered_free(&e->L);
    free(e->blk_start); free(e->blk_occ); free(e->blk_pre); free(e->blk_tail); free(e->blk_terms); free(e->blk_single);
    free(e->blk_soff); free(e->blk_cnt); free(e->items); free(e->ith); free(e->thu); free(e->gu); free(e->gvu); free(e->gt);
    memset(e, 0, sizeof(*e));
}

static int gr_blocks_setup(gr_eng *e) {
    const size_t U = e->L.U, nl = e->L.nops;
    const size_t *tm = e->L.tm;
    const hyq_op *lops = e->L.ops;
    size_t u, b, i, nterm = 0, tmax = 0, *cnt;
    int rc = HYQ_OK;
    for (u = 0; u < U; ++u) if (e->L.occ[u].t > tmax) tmax = e->L.occ[u].t;
    cnt = (size_t *)calloc(tmax + 2, sizeof(size_t));
    if (!cnt) return HYQ_E_MEMORY;
    for (u = 0; u < U; ++u) cnt[e->L.occ[u].t]++;
    for (i = 0; i <= tmax; ++i) if (cnt[i]) e->nblk++;
    e->blk_start = (size_t *)calloc(e->nblk + 1, sizeof(size_t));
    e->blk_occ = (size_t *)malloc((U ? U : 1) * sizeof(size_t));
    e->blk_pre = (hyq_owned_circuit **)calloc(e->nblk ? e->nblk : 1, sizeof(*e->blk_pre));
    e->blk_tail = (hyq_owned_circuit **)calloc(e->nblk ? e->nblk : 1, sizeof(*e->blk_tail));
    e->blk_soff = (size_t *)calloc(e->nblk ? e->nblk : 1, sizeof(size_t));
    e->blk_cnt = (size_t *)calloc(e->nblk ? e->nblk : 1, sizeof(size_t));
    if (!e->blk_start || !e->blk_occ || !e->blk_pre || !e->blk_tail || !e->blk_soff || !e->blk_cnt) { free(cnt); return HYQ_E_MEMORY; }
    {
        size_t pos = 0;
        b = 0;
        for (i = 0; i <= tmax; ++i) {
            if (!cnt[i]) continue;
            e->blk_start[b] = pos;
            for (u = 0; u < U; ++u) if (e->L.occ[u].t == i) e->blk_occ[pos++] = u;
            ++b;
        }
        e->blk_start[e->nblk] = pos;
    }
    for (b = 0; b < e->nblk; ++b) { const size_t m = e->blk_start[b + 1] - e->blk_start[b]; nterm += m + m * (m - 1) / 2; }
    e->blk_terms = (hyq_pauli *)malloc((nterm ? nterm : 1) * sizeof(hyq_pauli));
    e->blk_single = (hyq_observable *)malloc((nterm ? nterm : 1) * sizeof(hyq_observable));
    if (!e->blk_terms || !e->blk_single) { free(cnt); return HYQ_E_MEMORY; }
    for (i = 0; i < nterm; ++i) { e->blk_single[i].nterms = 1; e->blk_single[i].terms = &e->blk_terms[i]; }
    {
        hyq_op *pre = (hyq_op *)malloc((nl ? nl : 1) * sizeof(hyq_op));
        size_t tp = 0;
        if (!pre) { free(cnt); return HYQ_E_MEMORY; }
        for (b = 0; b < e->nblk && rc == HYQ_OK; ++b) {
            const size_t b0 = e->blk_start[b], m = e->blk_start[b + 1] - b0, t = e->L.occ[e->blk_occ[b0]].t;
            size_t np = 0, a, c;
            uint64_t gx = 0, gz = 0;
            hyq_circuit pc;
            for (i = 0; i < nl; ++i) if (tm[i] < t) pre[np++] = lops[i];
            pc.id = 1; pc.nqubits = e->nq; pc.nparams = (int32_t)U; pc.nops = np; pc.ops = pre;
            if ((rc = hyq_owned_circuit_new(&pc, &e->blk_pre[b])) < 0) break;
            e->blk_soff[b] = tp; e->blk_cnt[b] = m + m * (m - 1) / 2;
            for (a = 0; a < m; ++a) { gx |= e->L.occ[e->blk_occ[b0 + a]].x; gz |= e->L.occ[e->blk_occ[b0 + a]].z; }
            for (a = 0; a < m; ++a) {
                const hyq__gr_occ *oa = &e->L.occ[e->blk_occ[b0 + a]];
                hyq_pauli *pp = &e->blk_terms[tp++];
                pp->x = e->mshots ? 0 : oa->x; pp->z = e->mshots ? (oa->x | oa->z) : oa->z; pp->coeff = 1.0;
            }
            for (a = 0; a < m; ++a)
                for (c = a + 1; c < m; ++c) {
                    const hyq__gr_occ *oa = &e->L.occ[e->blk_occ[b0 + a]], *oc = &e->L.occ[e->blk_occ[b0 + c]];
                    hyq_pauli *pp = &e->blk_terms[tp++];
                    pp->x = e->mshots ? 0 : (oa->x | oc->x);
                    pp->z = e->mshots ? (oa->x | oa->z | oc->x | oc->z) : (oa->z | oc->z);
                    pp->coeff = 1.0;
                }
            if (e->mshots && (rc = hyq__ex_tail(e->nq, gx, gz, -1, 0, &e->blk_tail[b])) < 0) break;
        }
        free(pre);
    }
    free(cnt);
    return rc;
}

/* A: validated owned circuit; H may be NULL (metric only); metric 0 = none */
static int gr_eng_init(gr_eng *e, const hyq_circuit *A, const hyq_observable *H, int32_t group, uint64_t shots,
                       int32_t fold, int32_t metric, int32_t mode, uint64_t mshots) {
    int rc;
    const size_t P = (size_t)A->nparams;
    memset(e, 0, sizeof(*e));
    e->nq = A->nqubits; e->P = A->nparams; e->metric = metric; e->mode = mode; e->mshots = mshots;
    if ((rc = hyq__gr_lower(A, &e->L)) < 0) return rc;
    if (H) {
        if ((rc = hyq__ex_hplan_init(&e->hp, H, e->nq, group, shots, fold)) < 0) return rc;
        e->have_hp = 1;
    }
    if (metric == HYQ_GRAD_METRIC_BLOCK_DIAG) { if (e->L.U > 0 && (rc = gr_blocks_setup(e)) < 0) return rc; }
    else if (metric == HYQ_GRAD_METRIC_DIAG || metric == HYQ_GRAD_METRIC_FULL) {
        if (e->L.U > 0) {
            if ((rc = hyq__gr_ov_init(&e->ov, hyq_owned_circuit_get(e->L.low), mode, mshots)) < 0) { hyq__gr_ov_free(&e->ov); return rc; }
            e->have_ov = 1;
        }
    }
    e->thu = (double *)calloc(e->L.U ? e->L.U : 1, sizeof(double));
    e->gu = (double *)calloc(e->L.U ? e->L.U : 1, sizeof(double));
    e->gvu = (double *)calloc(e->L.U ? e->L.U : 1, sizeof(double));
    e->gt = (metric != HYQ_GRAD_METRIC_NONE) ? (double *)hyq__gr_calloc2(e->L.U, e->L.U, sizeof(double)) : NULL;
    if (!e->thu || !e->gu || !e->gvu || (metric != HYQ_GRAD_METRIC_NONE && !e->gt)) return HYQ_E_MEMORY;
    (void)P;
    return HYQ_OK;
}

static size_t gr_metric_items(const gr_eng *e) {
    const size_t U = e->L.U;
    if (U == 0) return 0;
    if (e->metric == HYQ_GRAD_METRIC_BLOCK_DIAG) return e->nblk;
    if (e->metric == HYQ_GRAD_METRIC_DIAG) return U;
    return hyq__gr_add(U, hyq__gr_mul(hyq__gr_mul(U, U - 1), 2)); /* M3 */
}

/* fill items for (nv, ng, nm) at theta; HYQ_E_NUMERIC on a non-finite angle (Trap #48) */
static int gr_eng_build(gr_eng *e, const double *theta, int nv, int ng, int nm) {
    const size_t U = e->L.U, ne = e->have_hp ? hyq__ex_hplan_nitems(&e->hp) : 0;
    const hyq_circuit *L = hyq_owned_circuit_get(e->L.low);
    size_t ni = 0, nt = U, u, v, b;
    hyq_item *I;
    double *tp;
    if ((nv || ng) && !e->have_hp) return HYQ_E_ARG;
    if (nm && e->metric == HYQ_GRAD_METRIC_NONE) nm = 0;
    if (nv) ni = hyq__gr_add(ni, ne); /* M3: every count saturates instead of wrapping */
    if (ng) { ni = hyq__gr_add(ni, hyq__gr_mul(hyq__gr_mul(2, U), ne)); nt = hyq__gr_add(nt, hyq__gr_mul(hyq__gr_mul(2, U), U)); }
    if (nm) {
        const size_t mi = gr_metric_items(e);
        ni = hyq__gr_add(ni, mi);
        if (e->metric != HYQ_GRAD_METRIC_BLOCK_DIAG) nt = hyq__gr_add(nt, hyq__gr_mul(hyq__gr_mul(mi, 2), U));
    }
    if (ni > SIZE_MAX / sizeof(hyq_item) || nt > SIZE_MAX / sizeof(double)) return HYQ_E_MEMORY;
    if (!e->items || ni > e->icap) {
        const size_t cap = ni ? ni : 1;
        hyq_item *p = (hyq_item *)realloc(e->items, cap * sizeof(hyq_item));
        if (!p) return HYQ_E_MEMORY;
        e->items = p; e->icap = cap;
    }
    if (!e->ith || nt > e->ithcap) {
        const size_t cap = nt ? nt : 1;
        double *p = (double *)realloc(e->ith, cap * sizeof(double));
        if (!p) return HYQ_E_MEMORY;
        e->ith = p; e->ithcap = cap;
    }
    if (hyq__gr_thu(&e->L, theta, e->thu) < 0) return HYQ_E_NUMERIC;
    if (!hyq__ex_angles_finite(L, e->thu)) return HYQ_E_NUMERIC;
    I = e->items; tp = e->ith;
    if (U) memcpy(tp, e->thu, U * sizeof(double));
    if (nv) { hyq__ex_hplan_fill(&e->hp, I, L, tp); I += ne; }
    tp += U;
    if (ng)
        for (u = 0; u < U; ++u) {
            int sg;
            for (sg = 0; sg < 2; ++sg) {
                memcpy(tp, e->thu, U * sizeof(double));
                tp[u] += sg ? -0.5 * HYQ__GR_PI : 0.5 * HYQ__GR_PI;
                hyq__ex_hplan_fill(&e->hp, I, L, tp); I += ne; tp += U;
            }
        }
    if (nm && U) {
        if (e->metric == HYQ_GRAD_METRIC_BLOCK_DIAG) {
            for (b = 0; b < e->nblk; ++b) {
                memset(I, 0, sizeof(*I));
                I->circuit = hyq_owned_circuit_get(e->blk_pre[b]); I->theta = e->ith; I->fold = 1; I->kind = HYQ_AVERAGES;
                I->tail = e->blk_tail[b] ? hyq_owned_circuit_get(e->blk_tail[b]) : NULL;
                I->shots = e->mshots; I->nobs = e->blk_cnt[b]; I->obs = e->blk_single + e->blk_soff[b];
                ++I;
            }
        } else {
            for (u = 0; u < U; ++u) {
                memcpy(tp, e->thu, U * sizeof(double)); memcpy(tp + U, e->thu, U * sizeof(double));
                tp[U + u] += HYQ__GR_PI;
                hyq__gr_ov_item(&e->ov, I++, tp); tp += 2 * U;
            }
            if (e->metric == HYQ_GRAD_METRIC_FULL)
                for (u = 0; u < U; ++u)
                    for (v = u + 1; v < U; ++v) {
                        int c;
                        for (c = 0; c < 4; ++c) {
                            memcpy(tp, e->thu, U * sizeof(double)); memcpy(tp + U, e->thu, U * sizeof(double));
                            tp[U + u] += (c < 2 ? 0.5 : -0.5) * HYQ__GR_PI;
                            tp[U + v] += (c % 2 == 0 ? 0.5 : -0.5) * HYQ__GR_PI;
                            hyq__gr_ov_item(&e->ov, I++, tp); tp += 2 * U;
                        }
                    }
        }
    }
    e->nitems = (size_t)(I - e->items);
    e->nv = nv; e->ng = ng; e->nm = nm;
    return HYQ_OK;
}

/* parse results of the last build. grad/gvar [P], metric [P*P] written when requested. */
static int gr_eng_parse(gr_eng *e, const hyq_result *R, double *E, double *V, double *grad, double *gvar, double *metric,
                        uint32_t *flags) {
    const size_t U = e->L.U, P = (size_t)e->P, ne = e->have_hp ? hyq__ex_hplan_nitems(&e->hp) : 0;
    size_t u, v, i, b;
    int rc;
    if (e->nv) {
        if ((rc = hyq__ex_hplan_sum(&e->hp, R, E, V, flags)) < 0) return rc;
        R += ne;
    }
    if (e->ng) {
        for (u = 0; u < U; ++u) {
            double Ep, Em, Vp, Vm;
            if ((rc = hyq__ex_hplan_sum(&e->hp, R, &Ep, &Vp, flags)) < 0) return rc;
            R += ne;
            if ((rc = hyq__ex_hplan_sum(&e->hp, R, &Em, &Vm, flags)) < 0) return rc;
            R += ne;
            e->gu[u] = 0.5 * (Ep - Em); e->gvu[u] = 0.25 * (Vp + Vm);
        }
        for (i = 0; i < P; ++i) { grad[i] = 0.0; if (gvar) gvar[i] = 0.0; }
        for (u = 0; u < U; ++u) {
            const size_t p = (size_t)e->L.occ[u].p;
            const double s = e->L.occ[u].s;
            grad[p] += s * e->gu[u];
            if (gvar && e->gvu[u] != 0.0) gvar[p] += (s * e->gvu[u]) * s; /* B3: s = 1e160 with exact (zero) variance gave Inf * 0 */
        }
        for (i = 0; i < P; ++i) if (!isfinite(grad[i]) || (gvar && !isfinite(gvar[i]))) return HYQ_E_NUMERIC;
    }
    if (e->nm) {
        double *gt = e->gt;
        for (i = 0; i < U * U; ++i) gt[i] = 0.0;
        if (e->metric == HYQ_GRAD_METRIC_BLOCK_DIAG) {
            for (b = 0; b < e->nblk; ++b, ++R) {
                const size_t b0 = e->blk_start[b], m = e->blk_start[b + 1] - b0;
                size_t a, c, pos;
                if (R->status < 0) return R->status;
                if (!hyq__ex_result_ok(R, e->blk_cnt[b], e->mshots > 0)) return HYQ_E_NUMERIC;
                *flags |= R->flags;
                for (a = 0; a < m; ++a) {
                    const double pa = R->mean[a];
                    gt[e->blk_occ[b0 + a] * U + e->blk_occ[b0 + a]] = 0.25 * (1.0 - pa * pa);
                }
                pos = m;
                for (a = 0; a < m; ++a)
                    for (c = a + 1; c < m; ++c, ++pos) {
                        const size_t ua = e->blk_occ[b0 + a], uc = e->blk_occ[b0 + c];
                        const double x = 0.25 * (R->mean[pos] - R->mean[a] * R->mean[c]);
                        gt[ua * U + uc] = x; gt[uc * U + ua] = x;
                    }
            }
        } else if (U) {
            for (u = 0; u < U; ++u, ++R) {
                double F, FV;
                if ((rc = hyq__gr_ov_value(&e->ov, R, &F, &FV)) < 0) return rc;
                *flags |= R->flags;
                gt[u * U + u] = 0.25 * (1.0 - F);
            }
            if (e->metric == HYQ_GRAD_METRIC_FULL)
                for (u = 0; u < U; ++u)
                    for (v = u + 1; v < U; ++v) {
                        double F4[4], FV, x;
                        int c;
                        for (c = 0; c < 4; ++c, ++R) {
                            if ((rc = hyq__gr_ov_value(&e->ov, R, &F4[c], &FV)) < 0) return rc;
                            *flags |= R->flags;
                        }
                        x = -0.125 * (F4[0] - F4[1] - F4[2] + F4[3]);
                        gt[u * U + v] = x; gt[v * U + u] = x;
                    }
        }
        for (i = 0; i < P * P; ++i) metric[i] = 0.0;
        for (u = 0; u < U; ++u)
            for (v = 0; v < U; ++v)
                if (gt[u * U + v] != 0.0)
                    metric[(size_t)e->L.occ[u].p * P + (size_t)e->L.occ[v].p] += e->L.occ[u].s * e->L.occ[v].s * gt[u * U + v];
        for (i = 0; i < P * P; ++i) if (!isfinite(metric[i])) return HYQ_E_NUMERIC;
    }
    return HYQ_OK;
}

/* validate a reply against the engine's last build */
static int gr_reply_ok(const gr_eng *e, const hyq_reply *rep, uint64_t req_id) {
    size_t i;
    if (!rep || rep->request_id != req_id || rep->nitems != e->nitems || (rep->nitems && !rep->results)) return HYQ_E_BACKEND;
    for (i = 0; i < rep->nitems; ++i) if (rep->results[i].status < 0) return rep->results[i].status;
    return HYQ_OK;
}

/* ================================================================== one-request evaluators */
void hyq_grad_eval_options_init(hyq_grad_eval_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->group_commuting = 1; o->fold = 1; o->metric_kind = HYQ_GRAD_METRIC_BLOCK_DIAG; o->overlap_mode = HYQ_GRAD_OVERLAP_ADJOINT;
}

static int gr_eval_opts(const hyq_grad_eval_options *in, hyq_grad_eval_options *o) {
    if (!in) { hyq_grad_eval_options_init(o); return HYQ_OK; }
    if (in->struct_size != sizeof(*in)) return HYQ_E_ARG;
    *o = *in;
    if ((o->group_commuting != 0 && o->group_commuting != 1) || o->fold < 1 || o->fold % 2 == 0 ||
        o->overlap_mode < 1 || o->overlap_mode > 3) return HYQ_E_ARG;
    return HYQ_OK;
}

static int gr_eval(const hyq_circuit *ansatz, const hyq_observable *H, const double *theta, hyq_backend *backend,
                   const hyq_grad_eval_options *opts_in, hyq_grad_eval_info *info, double *grad, double *grad_var,
                   double *metric) {
    hyq_grad_eval_options o;
    hyq_owned_circuit *own = NULL;
    const hyq_circuit *A;
    const hyq_reply *rep = NULL;
    hyq_request req;
    gr_eng e;
    double E = 0.0, V = 0.0;
    uint32_t flags = 0;
    int32_t i;
    int rc;
    const int want_m = metric != NULL;
    if (!ansatz || !theta || !backend || backend->abi != HYQ_ABI || !backend->run || !info || (!want_m && (!H || !grad))) return HYQ_E_ARG; /* M1: Trap #22 */
    if ((rc = gr_eval_opts(opts_in, &o)) < 0) return rc;
    if (want_m && (o.metric_kind < 1 || o.metric_kind > 3)) return HYQ_E_ARG;
    if ((rc = hyq_owned_circuit_new(ansatz, &own)) < 0) return rc;
    A = hyq_owned_circuit_get(own);
    if (A->nparams < 1 || A->nqubits < 1 || A->nqubits > HYQ_PRIM_MAX_QUBITS || (!want_m && !hyq__gr_obs_ok(H, A->nqubits))) {
        hyq_owned_circuit_destroy(own); return HYQ_E_ARG;
    }
    for (i = 0; i < A->nparams; ++i) if (!isfinite(theta[i])) { hyq_owned_circuit_destroy(own); return HYQ_E_NUMERIC; }
    if (!hyq__ex_angles_finite(A, theta)) { hyq_owned_circuit_destroy(own); return HYQ_E_NUMERIC; }
    rc = gr_eng_init(&e, A, want_m ? NULL : H, o.group_commuting, o.shots_per_group, o.fold,
                     want_m ? o.metric_kind : HYQ_GRAD_METRIC_NONE, o.overlap_mode,
                     o.metric_shots ? o.metric_shots : o.shots_per_group);
    hyq_owned_circuit_destroy(own);
    if (rc >= 0) rc = gr_eng_build(&e, theta, !want_m, !want_m, want_m);
    if (rc >= 0) {
        req.id = o.request_id ? o.request_id : 1; req.nitems = e.nitems; req.items = e.items;
        rc = backend->run(backend->self, &req, &rep);
        if (rc >= 0) rc = gr_reply_ok(&e, rep, req.id);
        if (rc >= 0 && (!isfinite(rep->cost.seconds) || rep->cost.seconds < 0.0)) rc = HYQ_E_BACKEND; /* M1: as hyq_run */
    }
    if (rc >= 0) {
        static const hyq_result none;
        rc = gr_eng_parse(&e, rep->nitems ? rep->results : &none, &E, &V, grad, grad_var, metric, &flags);
    }
    if (rc >= 0) {
        memset(info, 0, sizeof(*info));
        info->value = want_m ? 0.0 : E; info->value_var = want_m ? 0.0 : V; info->flags = flags;
        info->nitems = e.nitems; info->cost = rep->cost;
        if (!isfinite(info->value) || !isfinite(info->value_var)) rc = HYQ_E_NUMERIC;
    }
    gr_eng_free(&e);
    return rc < 0 ? rc : HYQ_OK;
}

int hyq_eval_psr_gradient(const hyq_circuit *ansatz, const hyq_observable *H, const double *theta,
                          hyq_backend *backend, const hyq_grad_eval_options *opts, hyq_grad_eval_info *info,
                          double *grad, double *grad_var) {
    if (!grad) return HYQ_E_ARG;
    return gr_eval(ansatz, H, theta, backend, opts, info, grad, grad_var, NULL);
}

int hyq_eval_fubini_study(const hyq_circuit *ansatz, const double *theta, hyq_backend *backend,
                          const hyq_grad_eval_options *opts, hyq_grad_eval_info *info, double *metric) {
    if (!metric) return HYQ_E_ARG;
    return gr_eval(ansatz, NULL, theta, backend, opts, info, NULL, NULL, metric);
}

/* ================================================================== Wierichs shift-rule bridge */
enum { PO_UNUSED = 0, PO_SHIFT = 1, PO_FD = 2 };

typedef struct {
    hyq_opt base;
    hyq_grad_opt *inner;
    hyq_owned_circuit *c;   /* Trap #48: every point's bound angles are checked finite */
    int owns;
    int32_t P;
    int *mode;              /* [P] */
    int32_t *R;             /* [P] */
    double *bscale;         /* [P] */
    double h;
    double *x, *pts, *grad, *gvar;
    size_t npts;
    int32_t nv, ng;
    int awaiting, done, failed, status;
    char err[256];
} po_t;

static int po_fail(po_t *s, int code, const char *msg) {
    s->failed = 1; s->status = code;
    snprintf(s->err, sizeof(s->err), "hyq_psr_opt: %s", msg);
    return code;
}

static int po_ask(void *self, size_t *npoints, const double **points) {
    po_t *s = (po_t *)self;
    const double *xp = NULL;
    int32_t nv = 0, ng = 0, p;
    size_t P, n = 0, i;
    int rc;
    if (!s || !npoints || !points) return HYQ_E_ARG;
    P = (size_t)s->P;
    *npoints = 0; *points = NULL;
    if (s->failed) return s->status;
    if (s->awaiting) return HYQ_E_ARG;
    if (s->done) return HYQ_DONE;
    rc = s->inner->ask(s->inner->self, &xp, &nv, &ng);
    if (rc == HYQ_DONE) { s->done = 1; return HYQ_DONE; }
    if (rc < 0) return po_fail(s, rc, "inner optimizer ask failed");
    if (rc != HYQ_NEED_DATA || !xp || (!nv && !ng)) return po_fail(s, HYQ_E_ARG, "inner optimizer returned an invalid request");
    for (i = 0; i < P; ++i) if (!isfinite(xp[i])) return po_fail(s, HYQ_E_NUMERIC, "inner optimizer asked a non-finite point");
    memcpy(s->x, xp, P * sizeof(double));
    s->nv = nv; s->ng = ng;
    if (nv) { memcpy(s->pts, s->x, P * sizeof(double)); n = 1; }
    if (ng)
        for (p = 0; p < s->P; ++p) {
            if (s->mode[p] == PO_SHIFT) {
                const int32_t R = s->R[p];
                int32_t mu;
                for (mu = 1; mu <= R; ++mu) {
                    const double d = (2.0 * mu - 1.0) * HYQ__GR_PI / (2.0 * R) / s->bscale[p];
                    double *r0 = s->pts + n * P, *r1 = r0 + P;
                    memcpy(r0, s->x, P * sizeof(double)); memcpy(r1, s->x, P * sizeof(double));
                    r0[p] += d; r1[p] -= d;
                    if (!isfinite(r0[p]) || !isfinite(r1[p])) return po_fail(s, HYQ_E_NUMERIC, "non-finite shifted point (Trap #48)");
                    n += 2;
                }
            } else if (s->mode[p] == PO_FD) {
                double *r0 = s->pts + n * P, *r1 = r0 + P;
                memcpy(r0, s->x, P * sizeof(double)); memcpy(r1, s->x, P * sizeof(double));
                r0[p] += s->h; r1[p] -= s->h;
                if (!isfinite(r0[p]) || !isfinite(r1[p])) return po_fail(s, HYQ_E_NUMERIC, "non-finite FD point (Trap #48)");
                n += 2;
            }
        }
    for (i = 0; i < n; ++i)
        if (!hyq__ex_angles_finite(hyq_owned_circuit_get(s->c), s->pts + i * P))
            return po_fail(s, HYQ_E_NUMERIC, "non-finite bound angle scale * theta + shift (Trap #48)");
    s->npts = n; s->awaiting = 1;
    *npoints = n; *points = s->pts;
    return HYQ_NEED_DATA;
}

static int po_tell(void *self, const double *values, const double *variances) {
    po_t *s = (po_t *)self;
    size_t i, k = 0;
    int32_t p;
    double v = 0.0, vv = 0.0;
    int rc;
    if (!s) return HYQ_E_ARG;
    if (s->failed) return s->status;
    if (!s->awaiting) return HYQ_E_ARG;
    if (!values && s->npts) return HYQ_E_ARG;
    for (i = 0; i < s->npts; ++i) /* N2: a local rejection reports its own reason, not the inner optimizer's */
        if (!isfinite(values[i]) || (variances && !(isfinite(variances[i]) && variances[i] >= 0.0))) {
            snprintf(s->err, sizeof(s->err), "hyq_psr_opt: told value or variance %lu is not finite / negative", (unsigned long)i);
            return HYQ_E_NUMERIC;
        }
    if (s->nv) { v = values[0]; vv = variances ? variances[0] : 0.0; k = 1; }
    if (s->ng)
        for (p = 0; p < s->P; ++p) {
            double g = 0.0, gv = 0.0;
            if (s->mode[p] == PO_SHIFT) {
                const int32_t R = s->R[p];
                int32_t mu;
                for (mu = 1; mu <= R; ++mu, k += 2) {
                    const double d = (2.0 * mu - 1.0) * HYQ__GR_PI / (2.0 * R), sn = sin(0.5 * d);
                    const double w = ((mu % 2) ? 1.0 : -1.0) / (4.0 * R * sn * sn);
                    g += w * (values[k] - values[k + 1]);
                    if (variances) gv += w * w * (variances[k] + variances[k + 1]);
                }
                g *= s->bscale[p]; if (gv != 0.0) gv = (gv * s->bscale[p]) * s->bscale[p]; /* B3: never Inf * 0 */
            } else if (s->mode[p] == PO_FD) {
                g = (values[k] - values[k + 1]) / (2.0 * s->h);
                if (variances) { /* B3: (v / 2h) / 2h, so h = 1e-170 neither underflows h * h to 0 nor forms 0 / 0 */
                    const double vs = variances[k] + variances[k + 1];
                    gv = vs == 0.0 ? 0.0 : (vs / (2.0 * s->h)) / (2.0 * s->h);
                }
                k += 2;
            }
            if (!isfinite(g) || !isfinite(gv)) {
                snprintf(s->err, sizeof(s->err), "hyq_psr_opt: gradient or variance of parameter %d is not finite", (int)p);
                return HYQ_E_NUMERIC;
            }
            s->grad[p] = g; s->gvar[p] = gv;
        }
    s->err[0] = '\0'; /* from here on po_error() reports the inner optimizer */
    /* N2: gradient variances only when variances were told (NULL = exact, as the inner optimizer expects) */
    rc = s->inner->tell(s->inner->self, v, vv, s->ng ? s->grad : NULL, (s->ng && variances) ? s->gvar : NULL);
    if (rc < 0) return rc; /* the inner request (and ours) stays outstanding */
    s->awaiting = 0;
    return HYQ_OK;
}

static int po_best(void *self, double *x, double *f) {
    po_t *s = (po_t *)self;
    if (!s || !x || !f) return HYQ_E_ARG;
    return s->inner->best(s->inner->self, x, f);
}

static const char *po_error(void *self) {
    po_t *s = (po_t *)self;
    if (!s) return "hyq_psr_opt: null optimizer";
    if (s->err[0]) return s->err;
    return s->inner->error ? s->inner->error(s->inner->self) : "hyq_psr_opt: no error";
}

static void po_destroy(void *self) {
    po_t *s = (po_t *)self;
    if (!s) return;
    if (s->owns && s->inner && s->inner->destroy) s->inner->destroy(s->inner->self);
    hyq_owned_circuit_destroy(s->c);
    free(s->mode); free(s->R); free(s->bscale); free(s->x); free(s->pts); free(s->grad); free(s->gvar);
    free(s);
}

void hyq_psr_opt_options_init(hyq_psr_opt_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->policy = HYQ_PSR_STRICT; o->max_fourier_degree = 16; o->owns_inner = 0; o->fd_step = 1e-4;
}

hyq_opt *hyq_psr_opt_new(const hyq_circuit *c, hyq_grad_opt *inner, const hyq_psr_opt_options *opts) {
    hyq_psr_opt_options o;
    hyq_owned_circuit *own = NULL;
    hyq__gr_lowered L;
    hyq_param_spectrum *sp = NULL;
    po_t *s = NULL;
    size_t P, maxpts = 0;
    int32_t p;
    int used = 0;
    memset(&L, 0, sizeof(L));
    if (!inner || inner->abi != HYQ_ABI || !inner->ask || !inner->tell || !inner->best || !inner->destroy) goto fail; /* M1: Trap #22 */
    if (opts) { if (opts->struct_size != sizeof(*opts)) goto fail; o = *opts; } else hyq_psr_opt_options_init(&o);
    if ((o.policy != HYQ_PSR_STRICT && o.policy != HYQ_PSR_FALLBACK_FD) || o.max_fourier_degree < 1 ||
        o.max_fourier_degree > HYQ_GRAD_MAX_DEGREE || (o.owns_inner != 0 && o.owns_inner != 1) ||
        !(isfinite(o.fd_step) && o.fd_step > 0.0)) goto fail;
    if (!c || hyq_owned_circuit_new(c, &own) < 0 || !own) goto fail;
    if (c->nparams < 1) goto fail;
    if (hyq__gr_lower(hyq_owned_circuit_get(own), &L) < 0) goto fail;
    P = (size_t)c->nparams;
    sp = (hyq_param_spectrum *)calloc(P, sizeof(*sp));
    s = (po_t *)calloc(1, sizeof(po_t));
    if (!sp || !s) goto fail;
    hyq__gr_spectrum(&L, c->nparams, o.max_fourier_degree, sp);
    s->mode = (int *)calloc(P, sizeof(int)); s->R = (int32_t *)calloc(P, sizeof(int32_t));
    s->bscale = (double *)calloc(P, sizeof(double));
    if (!s->mode || !s->R || !s->bscale) goto fail;
    for (p = 0; p < c->nparams; ++p) {
        if (sp[p].n_occurrences == 0) { s->mode[p] = PO_UNUSED; continue; }
        used = 1;
        if (sp[p].is_commensurate) { s->mode[p] = PO_SHIFT; s->R[p] = sp[p].fourier_degree; s->bscale[p] = sp[p].base_scale; maxpts += 2 * (size_t)s->R[p]; }
        else if (o.policy == HYQ_PSR_FALLBACK_FD) { s->mode[p] = PO_FD; maxpts += 2; }
        else goto fail; /* Trap #52: STRICT never applies a wrong shift rule */
    }
    if (!used) goto fail;
    maxpts += 1;
    s->x = (double *)calloc(P, sizeof(double)); s->pts = (double *)hyq__gr_calloc2(maxpts, P, sizeof(double));
    s->grad = (double *)calloc(P, sizeof(double)); s->gvar = (double *)calloc(P, sizeof(double));
    if (!s->x || !s->pts || !s->grad || !s->gvar) goto fail;
    s->inner = inner; s->owns = o.owns_inner; s->P = c->nparams; s->h = o.fd_step;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.ask = po_ask; s->base.tell = po_tell; s->base.best = po_best; s->base.error = po_error; s->base.destroy = po_destroy;
    s->c = own;
    free(sp); hyq__gr_lowered_free(&L);
    return &s->base;
fail:
    if (s) { s->owns = 0; po_destroy(s); } /* M1: like opt_ext.h, a NULL return never destroys the caller's inner */
    free(sp); hyq__gr_lowered_free(&L); hyq_owned_circuit_destroy(own);
    return NULL;
}

/* ================================================================== gradient VQE runner */
enum { GV_RUN, GV_FINAL, GV_DONE, GV_FAILED };

typedef struct {
    hyq_alg base;
    gr_eng e;
    hyq_grad_opt *go;
    int owns;
    int32_t nq, P;
    int32_t metric;
    double lambda;
    int phase, status, awaiting;
    double *x, *grad, *gvar, *g, *M, *gout, *gvout, *xb;
    double E_last, V_last, E_best, V_best;
    double *xE;              /* [P] the point E_last / V_last were measured at */
    int have_E, have_best;
    uint64_t shots;
    double *traj; size_t ntraj, tcap;
    hyq_request req; uint64_t req_id;
    uint32_t flags;
    double *vals; hyq_report rep;
    char err[256];
} gv_t;

static int gv_fail(gv_t *s, int code, const char *msg) {
    s->status = code; s->phase = GV_FAILED; s->awaiting = 0;
    snprintf(s->err, sizeof(s->err), "hyq_grad_vqe: %s", msg);
    return code;
}

static int gv_next(void *self, const hyq_request **out) {
    gv_t *s = (gv_t *)self;
    const double *xp = NULL;
    int32_t nv = 0, ng = 0, i;
    int rc;
    if (!s || !out) return HYQ_E_ARG;
    *out = NULL;
    if (s->phase == GV_FAILED) return s->status;
    if (s->phase == GV_DONE) return HYQ_DONE;
    if (!s->awaiting) {
        rc = s->go->ask(s->go->self, &xp, &nv, &ng);
        if (rc == HYQ_DONE) { /* B1: report <H>(best()), measured there; mirrors vqe.c VE_FINAL */
            double f = NAN;
            const int r2 = s->go->best(s->go->self, s->xb, &f);
            if (r2 < 0) return gv_fail(s, r2, "gradient optimizer best failed");
            for (i = 0; i < s->P; ++i) if (!isfinite(s->xb[i])) return gv_fail(s, HYQ_E_NUMERIC, "gradient optimizer best returned non-finite parameters (Trap #48)");
            if (s->have_E && memcmp(s->xE, s->xb, (size_t)s->P * sizeof(double)) == 0) {
                s->E_best = s->E_last; s->V_best = s->V_last; s->have_best = 1; s->phase = GV_DONE;
                return HYQ_DONE;
            }
            rc = gr_eng_build(&s->e, s->xb, 1, 0, 0);
            if (rc < 0) return gv_fail(s, rc, rc == HYQ_E_NUMERIC ? "non-finite bound angle at best (Trap #48)" : "out of memory");
            s->req.id = ++s->req_id; s->req.nitems = s->e.nitems; s->req.items = s->e.items;
            s->awaiting = 1; s->phase = GV_FINAL;
            *out = &s->req;
            return HYQ_NEED_DATA;
        }
        if (rc < 0) return gv_fail(s, rc, "gradient optimizer ask failed");
        if (rc != HYQ_NEED_DATA || !xp || (!nv && !ng)) return gv_fail(s, HYQ_E_ARG, "gradient optimizer returned an invalid request");
        for (i = 0; i < s->P; ++i) if (!isfinite(xp[i])) return gv_fail(s, HYQ_E_NUMERIC, "non-finite parameter (Trap #48)");
        memcpy(s->x, xp, (size_t)s->P * sizeof(double));
        rc = gr_eng_build(&s->e, s->x, nv, ng, ng && s->metric != HYQ_GRAD_METRIC_NONE);
        if (rc < 0) return gv_fail(s, rc, rc == HYQ_E_NUMERIC ? "non-finite bound angle (Trap #48)" : "out of memory");
        s->req.id = ++s->req_id; s->req.nitems = s->e.nitems; s->req.items = s->e.items;
        s->awaiting = 1;
    }
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static int gv_feed(void *self, const hyq_reply *rep) {
    gv_t *s = (gv_t *)self;
    static const hyq_result none;
    size_t P, i, j;
    double E = NAN, V = 0.0;
    int rc;
    if (!s) return HYQ_E_ARG;
    P = (size_t)s->P;
    if (s->phase == GV_FAILED) return s->status;
    if (!s->awaiting) return gv_fail(s, HYQ_E_ARG, "feed without an outstanding request");
    if (!rep || rep->request_id != s->req.id || rep->nitems != s->e.nitems || (rep->nitems && !rep->results))
        return gv_fail(s, HYQ_E_ARG, "reply does not match the outstanding request");
    for (i = 0; i < rep->nitems; ++i)
        if (rep->results[i].status < 0) return gv_fail(s, rep->results[i].status, "backend item failed");
    s->awaiting = 0;
    rc = gr_eng_parse(&s->e, rep->nitems ? rep->results : &none, &E, &V, s->grad, s->gvar, s->g, &s->flags);
    if (rc < 0) return gv_fail(s, rc, "missing or non-finite energy, gradient or metric");
    if (s->phase == GV_FINAL) { s->E_best = E; s->V_best = V; s->have_best = 1; s->phase = GV_DONE; return HYQ_OK; }
    if (s->e.nv) {
        if (s->ntraj == s->tcap) {
            const size_t nc = s->tcap ? 2 * s->tcap : 64;
            double *p = (double *)realloc(s->traj, nc * sizeof(double));
            if (!p) return gv_fail(s, HYQ_E_MEMORY, "out of memory");
            s->traj = p; s->tcap = nc;
        }
        s->traj[s->ntraj++] = E;
        s->E_last = E; s->V_last = V; s->have_E = 1;
        memcpy(s->xE, s->x, P * sizeof(double));
    }
    if (s->e.ng && s->e.nm) { /* natural gradient: n = M grad, Var n_i = sum_j M_ij^2 Var grad_j */
        if ((rc = gr_psd_inverse(P, s->g, s->lambda, 0, s->M)) < 0) return gv_fail(s, rc, "metric solve failed");
        for (i = 0; i < P; ++i) {
            double a = 0.0, b = 0.0;
            for (j = 0; j < P; ++j) { a += s->M[i * P + j] * s->grad[j]; b += s->M[i * P + j] * s->M[i * P + j] * s->gvar[j]; }
            if (!isfinite(a) || !isfinite(b)) return gv_fail(s, HYQ_E_NUMERIC, "non-finite natural gradient");
            s->gout[i] = a; s->gvout[i] = b;
        }
    } else if (s->e.ng) {
        memcpy(s->gout, s->grad, P * sizeof(double)); memcpy(s->gvout, s->gvar, P * sizeof(double));
    }
    rc = s->go->tell(s->go->self, s->e.nv ? E : 0.0, s->e.nv ? V : 0.0, s->e.ng ? s->gout : NULL, s->e.ng ? s->gvout : NULL);
    if (rc < 0) return gv_fail(s, rc, "gradient optimizer rejected the measurement");
    return HYQ_OK;
}

static int gv_report(void *self, hyq_report *out) {
    gv_t *s = (gv_t *)self;
    size_t P;
    double f = NAN, err = NAN;
    if (!s || !out) return HYQ_E_ARG;
    P = (size_t)s->P;
    if (s->phase == GV_FAILED) return s->status;
    if (s->phase == GV_DONE && s->have_best) { /* <H> measured at xb (B1) */
        f = s->E_best;
        err = s->shots == 0 ? 0.0 : sqrt(s->V_best > 0.0 ? s->V_best : 0.0);
    } else { /* interim: the optimizer's best so far, never another point's energy or error */
        size_t i;
        int ok = s->go->best(s->go->self, s->xb, &f) >= 0;
        for (i = 0; ok && i < P; ++i) ok = isfinite(s->xb[i]);
        if (!ok) { memcpy(s->xb, s->x, P * sizeof(double)); f = NAN; }
        if (s->have_E && memcmp(s->xE, s->xb, P * sizeof(double)) == 0) {
            if (!isfinite(f)) f = s->E_last;
            err = s->shots == 0 ? 0.0 : sqrt(s->V_last > 0.0 ? s->V_last : 0.0);
        }
        if (!isfinite(f)) f = NAN;
    }
    s->vals[0] = f;
    memcpy(s->vals + 1, s->xb, P * sizeof(double));
    memset(&s->rep, 0, sizeof(s->rep));
    s->rep.converged = s->phase == GV_DONE;
    s->rep.flags = s->flags;
    s->rep.nvalues = 1 + P; s->rep.values = s->vals;
    s->rep.error = err;
    s->rep.problem_size = s->rep.quantum_size = 1ULL << s->nq;
    *out = s->rep;
    return HYQ_OK;
}

static const char *gv_error(void *self) {
    const gv_t *s = (const gv_t *)self;
    return !s ? "hyq_grad_vqe: NULL handle" : s->err[0] ? s->err : "hyq_grad_vqe: no error";
}

static void gv_destroy(void *self) {
    gv_t *s = (gv_t *)self;
    if (!s) return;
    if (s->owns && s->go && s->go->destroy) s->go->destroy(s->go->self);
    gr_eng_free(&s->e);
    free(s->x); free(s->grad); free(s->gvar); free(s->g); free(s->M); free(s->gout); free(s->gvout); free(s->xb);
    free(s->xE); free(s->traj); free(s->vals);
    free(s);
}

void hyq_grad_vqe_options_init(hyq_grad_vqe_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->group_commuting = 1; o->fold = 1; o->metric_kind = HYQ_GRAD_METRIC_NONE; o->overlap_mode = HYQ_GRAD_OVERLAP_ADJOINT;
    o->reg_lambda = 1e-3; o->owns_grad_opt = 0;
}

hyq_alg *hyq_grad_vqe_new(const hyq_circuit *ansatz, const hyq_observable *H, hyq_grad_opt *grad_opt,
                          const hyq_grad_vqe_options *opts) {
    hyq_grad_vqe_options o;
    hyq_owned_circuit *own = NULL;
    const hyq_circuit *A;
    gv_t *s = NULL;
    size_t P;
    if (!grad_opt || grad_opt->abi != HYQ_ABI || !grad_opt->ask || !grad_opt->tell || !grad_opt->best || !grad_opt->destroy) goto fail;
    if (opts) { if (opts->struct_size != sizeof(*opts)) goto fail; o = *opts; } else hyq_grad_vqe_options_init(&o);
    if ((o.group_commuting != 0 && o.group_commuting != 1) || o.fold < 1 || o.fold % 2 == 0 || o.metric_kind < 0 ||
        o.metric_kind > 3 || o.overlap_mode < 1 || o.overlap_mode > 3 || !(isfinite(o.reg_lambda) && o.reg_lambda >= 1e-12) ||
        (o.owns_grad_opt != 0 && o.owns_grad_opt != 1)) goto fail;
    if (!ansatz || !H || hyq_owned_circuit_new(ansatz, &own) < 0 || !own) goto fail;
    A = hyq_owned_circuit_get(own);
    if (A->nparams < 1 || A->nqubits < 1 || A->nqubits > HYQ_PRIM_MAX_QUBITS || !hyq__gr_obs_ok(H, A->nqubits)) goto fail;
    s = (gv_t *)calloc(1, sizeof(gv_t));
    if (!s) goto fail;
    if (gr_eng_init(&s->e, A, H, o.group_commuting, o.shots_per_group, o.fold, o.metric_kind, o.overlap_mode,
                    o.metric_shots ? o.metric_shots : o.shots_per_group) < 0) goto fail;
    P = (size_t)A->nparams;
    s->x = (double *)calloc(P, sizeof(double)); s->grad = (double *)calloc(P, sizeof(double));
    s->gvar = (double *)calloc(P, sizeof(double)); s->gout = (double *)calloc(P, sizeof(double));
    s->gvout = (double *)calloc(P, sizeof(double)); s->xb = (double *)calloc(P, sizeof(double));
    s->xE = (double *)calloc(P, sizeof(double)); s->vals = (double *)calloc(P + 1, sizeof(double));
    if (!s->x || !s->grad || !s->gvar || !s->gout || !s->gvout || !s->xb || !s->xE || !s->vals) goto fail;
    if (o.metric_kind != HYQ_GRAD_METRIC_NONE) { /* M3: the P x P metric buffers only when a metric is requested */
        s->g = (double *)hyq__gr_calloc2(P, P, sizeof(double)); s->M = (double *)hyq__gr_calloc2(P, P, sizeof(double));
        if (!s->g || !s->M) goto fail;
    }
    s->go = grad_opt; s->owns = o.owns_grad_opt; s->nq = A->nqubits; s->P = A->nparams;
    s->metric = o.metric_kind; s->lambda = o.reg_lambda; s->phase = GV_RUN; s->shots = o.shots_per_group;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = gv_next; s->base.feed = gv_feed; s->base.report = gv_report; s->base.error = gv_error; s->base.destroy = gv_destroy;
    hyq_owned_circuit_destroy(own);
    return &s->base;
fail:
    if (s) { s->owns = 0; gv_destroy(s); }
    hyq_owned_circuit_destroy(own);
    return NULL; /* M1: like opt_ext.h, a NULL return never destroys the caller's grad_opt */
}

int hyq_grad_vqe_trajectory(const hyq_alg *alg, size_t *nsteps_out, const double **energies_out) {
    const gv_t *s;
    if (!alg || !alg->self || alg->next != gv_next || !nsteps_out || !energies_out) return HYQ_E_ARG;
    s = (const gv_t *)alg->self;
    *nsteps_out = s->ntraj; *energies_out = s->traj;
    return HYQ_OK;
}
