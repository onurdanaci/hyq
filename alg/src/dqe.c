/* alg/src/dqe.c - Dissipative Quantum Eigensolver (Phase 16, r026a): Ding-Chen-Lin quadrature-filtered
   single-ancilla Lindbladian cooling (Mode A) and Cubitt weak-measurement local-projector cooling (Mode B), both
   compiled into parameter-free circuits with one fresh bath ancilla per channel (a_m = n + m): there is no
   mid-circuit reset, and <H x I_anc> on the system bits takes the partial trace over the bath for free.

   Honesty: nothing here forms a 2^n matrix, diagonalizes H, asks for EXACT_STATE or reads E0. Automatic filter
   defaults come only from ||H_nonid||_1 and the caller's gap_est. Spec: agent_notebook/rounds/r026a-alg-dqe/
   01_brief/dqe_blueprint.md sections 2-4.

   Decisions the blueprint leaves open (recorded in the r026a strike report):
   - converged == 1 only when the energy_tol plateau rule fires: stall_rounds consecutive checkpoints with
     |E_k - E_{k-1}| <= energy_tol * max(1, |E_k|). PROGRESSIVE stops there; BATCH_ALL applies the same rule to the
     batch it already has; FINAL_ONLY (one point) never reports converged.
   - A reply that does not match the outstanding request is HYQ_E_BACKEND (Trap #20 / #31 table).
   - The full schedule is capped at DQ_MAX_OPS gates (HYQ_E_MEMORY before any allocation is attempted). */
#include "hyq/dqe.h"
#include "grad_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DQ_PI 3.14159265358979323846
#define DQ_MAX_OPS ((size_t)1 << 26)

enum { DQ_MODE_A = 1, DQ_MODE_B = 2 };

/* ================================================================== small helpers */
static int dq_popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }
static int32_t dq_ctz(uint64_t v) { int32_t c = 0; while (!(v & 1ULL)) { v >>= 1; ++c; } return c; }
static uint64_t dq_mask(int32_t n) { return n >= 64 ? ~0ULL : ((1ULL << n) - 1ULL); }

/* growable op buffer; the first failure sticks in rc */
typedef struct { hyq_op *o; size_t n, cap; int rc; } dq_buf;

static int dq_reserve(dq_buf *b, size_t extra) {
    size_t need, nc;
    hyq_op *o2;
    if (b->rc < 0) return 0;
    if (extra > DQ_MAX_OPS || b->n > DQ_MAX_OPS - extra) { b->rc = HYQ_E_MEMORY; return 0; }
    need = b->n + extra;
    if (need <= b->cap) return 1;
    nc = b->cap ? b->cap : 64;
    while (nc < need) nc *= 2;
    o2 = (hyq_op *)realloc(b->o, nc * sizeof(hyq_op));
    if (!o2) { b->rc = HYQ_E_MEMORY; return 0; }
    b->o = o2; b->cap = nc;
    return 1;
}

static void dq_append(dq_buf *b, const hyq_op *ops, size_t n) {
    if (n == 0 || !dq_reserve(b, n)) return;
    memcpy(b->o + b->n, ops, n * sizeof(hyq_op));
    b->n += n;
}

static void dq_op0(hyq_op *o, int32_t gate, int32_t q0, int32_t q1) {
    int k;
    memset(o, 0, sizeof(*o));
    o->gate = gate; o->q[0] = q0; o->q[1] = q1;
    for (k = 0; k < 3; ++k) o->a[k].param = -1;
}

/* exp(-i theta/2 P(x, z)), lowered: weight 1 -> RX / RY / RZ, Z_i Z_j -> RZZ, otherwise PAULI_ROT. theta == 0
   emits nothing; a non-finite theta is Trap #48 (HYQ_E_NUMERIC). */
static void dq_rot(dq_buf *b, uint64_t x, uint64_t z, double theta) {
    const uint64_t m = x | z;
    hyq_op op;
    if (b->rc < 0 || theta == 0.0) return;
    if (!isfinite(theta)) { b->rc = HYQ_E_NUMERIC; return; }
    if (dq_popc(m) == 1) {
        const int32_t q = dq_ctz(m);
        dq_op0(&op, (x && z) ? HYQ_RY : x ? HYQ_RX : HYQ_RZ, q, -1);
    } else if (x == 0 && dq_popc(m) == 2) {
        dq_op0(&op, HYQ_RZZ, dq_ctz(m), dq_ctz(m & (m - 1)));
    } else {
        dq_op0(&op, HYQ_PAULI_ROT, dq_ctz(m), -1);
        op.x = x; op.z = z;
    }
    op.a[0].shift = theta;
    dq_append(b, &op, 1);
}

static void dq_gate2(dq_buf *b, int32_t gate, int32_t q0, int32_t q1) {
    hyq_op op;
    dq_op0(&op, gate, q0, q1);
    dq_append(b, &op, 1);
}

/* ================================================================== Hamiltonian / coupling preparation */
typedef struct { uint64_t x, z; double c; size_t idx; } dq_ent;

static int dq_cmp_xz(const void *a, const void *b) {
    const dq_ent *p = (const dq_ent *)a, *q = (const dq_ent *)b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return p->idx < q->idx ? -1 : p->idx > q->idx;
}
static int dq_cmp_idx(const void *a, const void *b) {
    const dq_ent *p = (const dq_ent *)a, *q = (const dq_ent *)b;
    return p->idx < q->idx ? -1 : p->idx > q->idx;
}
static int dq_cmp_weight(const void *a, const void *b) { /* descending |c|, stable by first appearance */
    const dq_ent *p = (const dq_ent *)a, *q = (const dq_ent *)b;
    const double u = fabs(p->c), v = fabs(q->c);
    if (u != v) return u > v ? -1 : 1;
    return p->idx < q->idx ? -1 : p->idx > q->idx;
}

/* Validate O on n qubits (Trap #19), merge duplicates (first-appearance order), strip zeros, split off the
   identity part. keep_identity == 1 keeps a non-zero identity term in the list (couplings). *out has *nout
   non-identity (or kept identity) terms; at least one non-zero non-identity term is required (Trap #30). */
static int dq_merge(const hyq_observable *O, int32_t n, int keep_identity, hyq_pauli **out, size_t *nout,
                    double *c_id, double *l1) {
    const uint64_t qm = dq_mask(n);
    dq_ent *e;
    size_t i, m = 0, k = 0, nnonid = 0;
    double cI = 0.0, s1 = 0.0;
    *out = NULL; *nout = 0;
    if (!O || O->nterms == 0 || !O->terms) return HYQ_E_ARG;
    for (i = 0; i < O->nterms; ++i)
        if (((O->terms[i].x | O->terms[i].z) & ~qm) != 0 || !isfinite(O->terms[i].coeff)) return HYQ_E_ARG;
    e = (dq_ent *)hyq__gr_malloc2(O->nterms, 1, sizeof(dq_ent));
    if (!e) return HYQ_E_MEMORY;
    for (i = 0; i < O->nterms; ++i) { e[i].x = O->terms[i].x; e[i].z = O->terms[i].z; e[i].c = O->terms[i].coeff; e[i].idx = i; }
    qsort(e, O->nterms, sizeof(dq_ent), dq_cmp_xz);
    for (i = 0; i < O->nterms; ++i) {
        if (m > 0 && e[m - 1].x == e[i].x && e[m - 1].z == e[i].z) e[m - 1].c += e[i].c; /* keeps the lowest idx */
        else e[m++] = e[i];
    }
    qsort(e, m, sizeof(dq_ent), dq_cmp_idx);
    for (i = 0; i < m; ++i) {
        if (!isfinite(e[i].c) || !isfinite(2.0 * e[i].c)) { free(e); return HYQ_E_ARG; } /* Trap #48 */
        if ((e[i].x | e[i].z) == 0) { cI += e[i].c; if (!keep_identity || e[i].c == 0.0) continue; }
        else if (e[i].c == 0.0) continue;
        else { ++nnonid; s1 += fabs(e[i].c); }
        e[k++] = e[i];
    }
    if (nnonid == 0 || !isfinite(s1) || !isfinite(cI)) { free(e); return HYQ_E_ARG; }
    *out = (hyq_pauli *)malloc(k * sizeof(hyq_pauli));
    if (!*out) { free(e); return HYQ_E_MEMORY; }
    for (i = 0; i < k; ++i) { (*out)[i].x = e[i].x; (*out)[i].z = e[i].z; (*out)[i].coeff = e[i].c; }
    *nout = k;
    if (c_id) *c_id = cI;
    if (l1) *l1 = s1;
    free(e);
    return HYQ_OK;
}

static int dq_sort_weight(hyq_pauli *t, size_t L) {
    dq_ent *e = (dq_ent *)hyq__gr_malloc2(L, 1, sizeof(dq_ent));
    size_t i;
    if (!e) return HYQ_E_MEMORY;
    for (i = 0; i < L; ++i) { e[i].x = t[i].x; e[i].z = t[i].z; e[i].c = t[i].coeff; e[i].idx = i; }
    qsort(e, L, sizeof(dq_ent), dq_cmp_weight);
    for (i = 0; i < L; ++i) { t[i].x = e[i].x; t[i].z = e[i].z; t[i].coeff = e[i].c; }
    free(e);
    return HYQ_OK;
}

/* Bound copy of the initial circuit (nqubits wide), angles folded into constants (Trap #48). */
static int dq_bind_init(int32_t n, const hyq_circuit *init, const double *theta, dq_buf *b) {
    hyq_owned_circuit *oc = NULL;
    const hyq_circuit *c;
    size_t i;
    int k, rc;
    if (!init) return theta ? HYQ_E_ARG : HYQ_OK;
    if (init->nqubits != n || init->nparams < 0 || ((init->nparams > 0) != (theta != NULL))) return HYQ_E_ARG;
    if ((rc = hyq_owned_circuit_new(init, &oc)) < 0) return rc;
    c = hyq_owned_circuit_get(oc);
    if (!hyq__ex_angles_finite(c, theta)) { hyq_owned_circuit_destroy(oc); return HYQ_E_NUMERIC; }
    if (!dq_reserve(b, c->nops)) { hyq_owned_circuit_destroy(oc); return b->rc; }
    for (i = 0; i < c->nops; ++i) {
        hyq_op op = c->ops[i];
        for (k = 0; k < hyq__ex_nangles(op.gate); ++k) {
            if (op.a[k].param >= 0) {
                const double v = op.a[k].scale * theta[op.a[k].param] + op.a[k].shift;
                if (!isfinite(v)) { hyq_owned_circuit_destroy(oc); return HYQ_E_NUMERIC; }
                op.a[k].param = -1; op.a[k].scale = 0.0; op.a[k].shift = v;
            }
            if (op.a[k].shift == 0.0) op.a[k].shift = 0.0; /* -0.0 -> +0.0: bit-canonical ops (Polemos NIT-02) */
        }
        b->o[b->n++] = op;
    }
    hyq_owned_circuit_destroy(oc);
    return HYQ_OK;
}

/* ================================================================== Mode A (Lindblad) builder */
typedef struct {
    int32_t n, R, kind, nq, split, tord, ks, mG, drift;
    double tau, l1, W, gap, a, b, sig, smax, ds;
    size_t L;
    hyq_pauli *Hn;             /* merged non-identity H terms, first-appearance order */
    double *wr, *wi;           /* quadrature weights w_j, j = -nq..nq */
    size_t M;                  /* coupling pool size */
    hyq_pauli *cp;             /* packed merged coupling terms */
    size_t *coff, *clen;
    hyq_op *U, *Ud;            /* one Delta s Trotter block and its adjoint (system qubits only) */
    size_t nU;
    double drift_steps;
} dq_lind;

static void dq_lind_free(dq_lind *L) {
    free(L->Hn); free(L->wr); free(L->wi); free(L->cp); free(L->coff); free(L->clen); free(L->U); free(L->Ud);
    memset(L, 0, sizeof(*L));
}

static void dq_trotter(dq_buf *b, const hyq_pauli *Hn, size_t L, double dt, int32_t steps, int32_t order) {
    const double d = dt / (double)steps;
    int32_t s;
    size_t t;
    for (s = 0; s < steps && b->rc >= 0; ++s) {
        if (order == 1) {
            for (t = 0; t < L; ++t) dq_rot(b, Hn[t].x, Hn[t].z, 2.0 * Hn[t].coeff * d);
        } else {
            for (t = 0; t + 1 < L; ++t) dq_rot(b, Hn[t].x, Hn[t].z, Hn[t].coeff * d);
            dq_rot(b, Hn[L - 1].x, Hn[L - 1].z, 2.0 * Hn[L - 1].coeff * d);
            for (t = L - 1; t-- > 0;) dq_rot(b, Hn[t].x, Hn[t].z, Hn[t].coeff * d);
        }
    }
}

/* quadrature weight ds * f(s) at s = jj * ds (blueprint 2.3), built from dimensionless products only, so that
   (H, gap, a, b, sigma) -> alpha * (...) leaves every weight unchanged (r026a Polemos MEDIUM-02, Trap #30 / #33):
   z = sigma s, u = (a - b) s / 2, sigma ds and (a - b) ds / 2 are all alpha-free and never overflow on their own */
static void dq_wval(const dq_lind *L, int32_t jj, double *re, double *im) {
    const double s = (double)jj * L->ds, z = L->sig * s, env = exp(-0.5 * (z * z));
    double mag, ph;
    if (L->kind == HYQ_DQE_FILTER_ERF) {
        const double hw = 0.5 * L->a - 0.5 * L->b, u = hw * s;
        const double sinc = fabs(u) < 1e-8 ? 1.0 - u * u / 6.0 : sin(u) / u; /* dimensionless guard */
        mag = env * ((hw * L->ds) / DQ_PI) * sinc; ph = (0.5 * L->a + 0.5 * L->b) * s;
    } else {
        mag = ((L->sig * L->ds) / sqrt(2.0 * DQ_PI)) * env; ph = L->a * s;
    }
    *re = mag * cos(ph); *im = mag * sin(ph);
}

static int dq_lind_setup(int32_t n, const hyq_observable *H, const hyq_observable *couplings, size_t n_couplings,
                         const hyq_dqe_lindblad_options *o, dq_lind *L) {
    size_t i, j, tot = 0;
    int rc;
    double wmax, nqd, per_round, opsU;
    dq_buf ub = {NULL, 0, 0, 0};
    memset(L, 0, sizeof(*L));
    if (n < 1 || n > HYQ_DQE_MAX_QUBITS) return HYQ_E_ARG;
    if (o->rounds < 1 || o->rounds > HYQ_DQE_MAX_QUBITS - n) return HYQ_E_ARG;
    if ((o->filter_kind != HYQ_DQE_FILTER_ERF && o->filter_kind != HYQ_DQE_FILTER_GAUSSIAN) ||
        o->quad_order < 0 || o->quad_order > HYQ_DQE_MAX_QUAD_ORDER ||
        (o->split_order != HYQ_DQE_SPLIT_FIRST && o->split_order != HYQ_DQE_SPLIT_STRANG) ||
        (o->trotter_order != 1 && o->trotter_order != 2) || o->trotter_steps_ds < 1 || o->dilation_substeps < 1 ||
        (o->coherent_drift != 0 && o->coherent_drift != 1))
        return HYQ_E_ARG;
    if (!(isfinite(o->tau) && o->tau > 0.0) || !(isfinite(o->gap_est) && o->gap_est >= 0.0) ||
        !(isfinite(o->spec_bound) && o->spec_bound >= 0.0) || !(isfinite(o->filter_sigma) && o->filter_sigma >= 0.0) ||
        !(isfinite(o->quad_s_max) && o->quad_s_max >= 0.0))
        return HYQ_E_ARG;
    if ((couplings == NULL) != (n_couplings == 0)) return HYQ_E_ARG;
    L->n = n; L->R = o->rounds; L->kind = o->filter_kind; L->split = o->split_order; L->tord = o->trotter_order;
    L->ks = o->trotter_steps_ds; L->mG = o->dilation_substeps; L->drift = o->coherent_drift; L->tau = o->tau;
    if ((rc = dq_merge(H, n, 0, &L->Hn, &L->L, NULL, &L->l1)) < 0) goto fail;
    rc = HYQ_E_ARG;
    /* filter parameters (2.3; 4.2 auto a = max(2 ||H||_1, 1.5 Delta)) */
    L->W = 2.0 * L->l1;
    L->gap = o->gap_est > 0.0 ? o->gap_est : fmax(0.1, 0.25 * L->l1);
    if (L->kind == HYQ_DQE_FILTER_ERF) {
        L->a = o->spec_bound > 0.0 ? o->spec_bound : fmax(L->W, 1.5 * L->gap);
        L->b = 0.55 * L->gap;
        L->sig = o->filter_sigma > 0.0 ? o->filter_sigma : 0.22 * L->gap;
        if (!(L->b < L->a)) goto fail;
    } else {
        L->a = o->spec_bound > 0.0 ? o->spec_bound
                                   : (L->W <= 2.0 * L->gap ? L->gap : fmax(L->gap, 0.5 * (L->W + L->gap)));
        L->sig = o->filter_sigma > 0.0 ? o->filter_sigma : 0.35 * L->gap;
    }
    wmax = L->a;
    L->smax = o->quad_s_max > 0.0 ? o->quad_s_max : 3.0 / L->sig;
    if (!isfinite(L->W) || !isfinite(L->a) || !isfinite(L->sig) || !(L->sig > 0.0) || !isfinite(L->smax) ||
        !(L->smax > 0.0))
        goto fail;
    if (o->quad_order > 0) L->nq = o->quad_order; /* explicit: the caller owns aliasing (red-team item 4) */
    else {                                        /* Trap #40: Nyquist ds <= 2 pi / (W + omega_max + 3.5 sigma) */
        const double dsn = 2.0 * DQ_PI / (L->W + wmax + 3.5 * L->sig);
        nqd = ceil(L->smax / dsn);
        if (!isfinite(nqd) || nqd > (double)HYQ_DQE_MAX_QUAD_ORDER) goto fail; /* never silently alias */
        L->nq = nqd < 4.0 ? 4 : (int32_t)nqd;
    }
    L->ds = L->smax / (double)L->nq;
    if (!(isfinite(L->ds) && L->ds > 0.0)) goto fail;
    rc = HYQ_E_MEMORY;
    L->wr = (double *)malloc((size_t)(2 * L->nq + 1) * sizeof(double));
    L->wi = (double *)malloc((size_t)(2 * L->nq + 1) * sizeof(double));
    if (!L->wr || !L->wi) goto fail;
    for (j = 0; j <= (size_t)(2 * L->nq); ++j) {
        const int32_t jj = (int32_t)j - L->nq;
        double re, im;
        dq_wval(L, jj, &re, &im);
        if (jj == L->nq || jj == -L->nq) { re *= 0.5; im *= 0.5; }
        if (!isfinite(re) || !isfinite(im)) { rc = HYQ_E_NUMERIC; goto fail; }
        L->wr[j] = re; L->wi[j] = im;
    }
    /* coupling pool */
    L->M = couplings ? n_couplings : (size_t)(3 * n);
    L->coff = (size_t *)calloc(L->M, sizeof(size_t));
    L->clen = (size_t *)calloc(L->M, sizeof(size_t));
    if (!L->coff || !L->clen) goto fail;
    if (!couplings) {
        L->cp = (hyq_pauli *)malloc(L->M * sizeof(hyq_pauli));
        if (!L->cp) goto fail;
        for (i = 0; i < (size_t)n; ++i) { /* {Z_q, X_q, Y_q} interleaved */
            const uint64_t bq = 1ULL << i;
            L->cp[3 * i].x = 0;      L->cp[3 * i].z = bq;     L->cp[3 * i].coeff = 1.0;
            L->cp[3 * i + 1].x = bq; L->cp[3 * i + 1].z = 0;  L->cp[3 * i + 1].coeff = 1.0;
            L->cp[3 * i + 2].x = bq; L->cp[3 * i + 2].z = bq; L->cp[3 * i + 2].coeff = 1.0;
        }
        for (i = 0; i < L->M; ++i) { L->coff[i] = i; L->clen[i] = 1; }
    } else {
        hyq_pauli **mt = (hyq_pauli **)calloc(L->M, sizeof(hyq_pauli *));
        if (!mt) goto fail;
        for (i = 0; i < L->M; ++i) {
            if ((rc = dq_merge(&couplings[i], n, 1, &mt[i], &L->clen[i], NULL, NULL)) < 0) break;
            L->coff[i] = tot; tot = hyq__gr_add(tot, L->clen[i]);
        }
        if (rc >= 0) {
            rc = HYQ_E_MEMORY;
            L->cp = (hyq_pauli *)hyq__gr_malloc2(tot, 1, sizeof(hyq_pauli));
            if (L->cp) {
                for (i = 0; i < L->M; ++i) memcpy(L->cp + L->coff[i], mt[i], L->clen[i] * sizeof(hyq_pauli));
                rc = HYQ_OK;
            }
        }
        for (i = 0; i < L->M; ++i) free(mt[i]);
        free(mt);
        if (rc < 0) goto fail;
    }
    /* size guard before anything big is built */
    L->drift_steps = L->drift ? fmax(1.0, ceil(L->tau / L->ds) * (double)L->ks) : 0.0; /* unused without drift */
    opsU = (double)L->ks * (double)(L->tord == 1 ? L->L : 2 * L->L - 1);
    nqd = (double)L->nq;
    {
        double maxc = 1.0;
        for (i = 0; i < L->M; ++i) maxc = fmax(maxc, (double)L->clen[i]);
        per_round = (L->split == HYQ_DQE_SPLIT_STRANG ? (2.0 * nqd + 4.0 * nqd * L->mG) : (4.0 * nqd * L->mG)) * opsU +
                    (double)L->mG * (4.0 * nqd + 1.0) * (2.0 * maxc + 2.0) +
                    (L->drift ? L->drift_steps * (double)(2 * L->L) : 0.0);
        if ((L->drift && !(L->drift_steps <= 2147483647.0)) || per_round * (double)L->R > (double)DQ_MAX_OPS) { rc = HYQ_E_MEMORY; goto fail; }
    }
    /* walk blocks */
    dq_trotter(&ub, L->Hn, L->L, L->ds, L->ks, L->tord);
    if (ub.rc < 0) { rc = ub.rc; free(ub.o); goto fail; }
    L->U = ub.o; L->nU = ub.n;
    L->Ud = (hyq_op *)malloc((ub.n ? ub.n : 1) * sizeof(hyq_op));
    if (!L->Ud) { rc = HYQ_E_MEMORY; goto fail; }
    for (i = 0; i < ub.n; ++i) { L->Ud[i] = ub.o[ub.n - 1 - i]; L->Ud[i].a[0].shift = -L->Ud[i].a[0].shift; }
    return HYQ_OK;
fail:
    dq_lind_free(L);
    return rc;
}

static void dq_walk(dq_buf *b, const hyq_op *U, size_t nU, int32_t times) {
    int32_t t;
    for (t = 0; t < times && b->rc >= 0; ++t) dq_append(b, U, nU);
}

/* V_j(eta) = exp(-i eta |w_j| (cos phi X_a + sin phi Y_a) x A): RZ(a, -phi); rotations; RZ(a, +phi) */
static void dq_vnode(dq_buf *b, const dq_lind *L, size_t j, int32_t anc, const hyq_pauli *A, size_t nA, double eta) {
    const double mag = hypot(L->wr[j], L->wi[j]);
    const uint64_t ab = 1ULL << anc;
    double phi;
    size_t u;
    if (mag == 0.0) return; /* Trap #30: atan2(0, 0) never evaluated */
    phi = atan2(L->wi[j], L->wr[j]);
    if (phi != 0.0) dq_rot(b, 0, ab, -phi);
    if (nA == 1 || L->split == HYQ_DQE_SPLIT_FIRST) {
        for (u = 0; u < nA; ++u) dq_rot(b, A[u].x | ab, A[u].z, 2.0 * eta * mag * A[u].coeff);
    } else {
        for (u = 0; u < nA; ++u) dq_rot(b, A[u].x | ab, A[u].z, eta * mag * A[u].coeff);
        for (u = nA; u-- > 0;) dq_rot(b, A[u].x | ab, A[u].z, eta * mag * A[u].coeff);
    }
    if (phi != 0.0) dq_rot(b, 0, ab, phi);
}

static void dq_lind_round(dq_buf *b, const dq_lind *L, int32_t r) {
    const int32_t anc = L->n + r, nq = L->nq;
    const size_t m = (size_t)r % L->M;
    const hyq_pauli *A = L->cp + L->coff[m];
    const size_t nA = L->clen[m];
    const double eta = sqrt(L->tau) / (double)L->mG;
    int32_t s, k;
    if (L->split == HYQ_DQE_SPLIT_STRANG) {
        dq_walk(b, L->Ud, L->nU, nq);
        for (s = 0; s < L->mG; ++s) {
            for (k = 0; k < 2 * nq; ++k) { dq_vnode(b, L, (size_t)k, anc, A, nA, 0.5 * eta); dq_append(b, L->U, L->nU); }
            dq_vnode(b, L, (size_t)(2 * nq), anc, A, nA, eta);
            for (k = 2 * nq - 1; k >= 0; --k) { dq_append(b, L->Ud, L->nU); dq_vnode(b, L, (size_t)k, anc, A, nA, 0.5 * eta); }
        }
        dq_walk(b, L->U, L->nU, nq);
    } else {
        for (s = 0; s < L->mG; ++s) {
            dq_walk(b, L->Ud, L->nU, nq);
            for (k = 0; k <= 2 * nq; ++k) {
                dq_vnode(b, L, (size_t)k, anc, A, nA, eta);
                if (k < 2 * nq) dq_append(b, L->U, L->nU);
            }
            dq_walk(b, L->Ud, L->nU, nq);
        }
    }
    if (L->drift) dq_trotter(b, L->Hn, L->L, L->tau, (int32_t)L->drift_steps, L->tord);
}

/* ================================================================== Mode B (local) builder */
typedef struct {
    int32_t n, S, kick, wp;
    double strength, decay, cmax;
    size_t B;
    hyq_pauli *Hn;
} dq_loc;

static int dq_loc_setup(int32_t n, const hyq_observable *H, const hyq_dqe_local_options *o, dq_loc *L) {
    size_t i;
    int rc;
    memset(L, 0, sizeof(*L));
    if (n < 1 || n > HYQ_DQE_MAX_QUBITS) return HYQ_E_ARG;
    if (o->sweeps < 1 || o->max_steps < 0 || (o->kick_kind != HYQ_DQE_KICK_CYCLE_SUPPORT &&
        o->kick_kind != HYQ_DQE_KICK_FIRST_QUBIT) || (o->weight_proportional != 0 && o->weight_proportional != 1) ||
        (o->sort_by_weight != 0 && o->sort_by_weight != 1))
        return HYQ_E_ARG;
    if (!(isfinite(o->strength) && o->strength > 0.0 && o->strength <= 1.0) ||
        !(isfinite(o->cooling_decay) && o->cooling_decay >= 0.0))
        return HYQ_E_ARG;
    if ((rc = dq_merge(H, n, 0, &L->Hn, &L->B, NULL, NULL)) < 0) return rc;
    if (o->sort_by_weight && (rc = dq_sort_weight(L->Hn, L->B)) < 0) { free(L->Hn); L->Hn = NULL; return rc; }
    if (o->max_steps > 0) L->S = o->max_steps;
    else {
        const double S = (double)o->sweeps * (double)L->B; /* int32 overflow check */
        if (S > (double)HYQ_DQE_MAX_QUBITS) { free(L->Hn); L->Hn = NULL; return HYQ_E_ARG; }
        L->S = (int32_t)S;
    }
    if (L->S < 1 || L->S > HYQ_DQE_MAX_QUBITS - n) { free(L->Hn); L->Hn = NULL; return HYQ_E_ARG; }
    L->n = n; L->kick = o->kick_kind; L->wp = o->weight_proportional;
    L->strength = o->strength; L->decay = o->cooling_decay;
    for (i = 0; i < L->B; ++i) L->cmax = fmax(L->cmax, fabs(L->Hn[i].coeff));
    return HYQ_OK;
}

/* step s: RY(a, alpha); exp(-i s_b alpha/2 Y_a x P_b); CX(a, q) if P_b is Z on q else CZ(a, q) */
static void dq_loc_step(dq_buf *b, const dq_loc *L, int32_t s) {
    const int32_t anc = L->n + s, sw = s / (int32_t)L->B;
    const hyq_pauli *P = &L->Hn[(size_t)s % L->B];
    const uint64_t ab = 1ULL << anc, sup = P->x | P->z;
    double eps = L->strength / (1.0 + L->decay * (double)sw), alpha;
    int32_t q, w, pick, t;
    if (L->wp) eps *= fabs(P->coeff) / L->cmax;
    eps = eps < 0.0 ? 0.0 : eps > 1.0 ? 1.0 : eps;
    alpha = asin(sqrt(eps));
    w = dq_popc(sup);
    pick = L->kick == HYQ_DQE_KICK_FIRST_QUBIT ? 0 : sw % w;
    for (q = 0, t = 0; q < L->n; ++q) {
        if (!((sup >> q) & 1ULL)) continue;
        if (t++ == pick) break;
    }
    dq_rot(b, ab, ab, alpha);
    dq_rot(b, P->x | ab, P->z | ab, P->coeff > 0.0 ? alpha : -alpha);
    dq_gate2(b, ((P->x >> q) & 1ULL) ? HYQ_CZ : HYQ_CX, anc, q);
}

/* ================================================================== checkpoints & evaluation */
typedef struct {
    hyq_owned_circuit *c;
    int32_t anc, N;
    int jumps;
    hyq__ex_hplan hp;
    hyq_observable jobs[2];
    hyq_pauli jt;
} dq_ck;

static int dq_ck_plan(dq_ck *k, const hyq_observable *H, int32_t N, int32_t anc, int group, uint64_t shots,
                      int32_t fold, int jumps) {
    int rc;
    k->N = N; k->anc = anc; k->jumps = jumps && anc > 0;
    if ((rc = hyq__ex_hplan_init(&k->hp, H, N, group, shots, fold)) < 0) return rc;
    if (k->hp.nterm == 0) return HYQ_E_ARG;
    k->jt.x = 0; k->jt.z = 1ULL << (N - 1); k->jt.coeff = 1.0;
    return HYQ_OK;
}

static void dq_ck_fill(dq_ck *k, hyq_item *items, const hyq_circuit *c) {
    hyq__ex_hplan_fill(&k->hp, items, c, NULL);
    if (k->jumps) { /* Z_{N-1} rides on item 0: the clique tails never touch bit N-1 >= n */
        k->jobs[0] = *items[0].obs;
        k->jobs[1].nterms = 1; k->jobs[1].terms = &k->jt;
        items[0].obs = k->jobs; items[0].nobs = 2;
    }
}

static int dq_ck_parse(const dq_ck *k, const hyq_result *res, double *E, double *V, double *J, uint32_t *flags) {
    uint32_t f = 0;
    int rc;
    if ((rc = hyq__ex_hplan_sum(&k->hp, res, E, V, &f)) < 0) return rc;
    if (k->hp.shots == 0) *V = 0.0;
    *J = -1.0;
    if (k->jumps) {
        if (!hyq__ex_result_ok(&res[0], 2, k->hp.shots > 0)) return HYQ_E_NUMERIC;
        *J = 0.5 * (1.0 - res[0].mean[1]);
        if (f & (HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS)) *J = *J < 0.0 ? 0.0 : *J > 1.0 ? 1.0 : *J; /* Trap #34 */
    }
    *flags |= f;
    return HYQ_OK;
}

/* Trap #20 / #31; core.h: cost.seconds finite and >= 0 (r026a Polemos MEDIUM-01) */
static int dq_reply_ok(const hyq_reply *rep, const hyq_request *req) {
    return rep && rep->request_id == req->id && rep->nitems == req->nitems && (rep->nitems == 0 || rep->results) &&
           isfinite(rep->cost.seconds) && rep->cost.seconds >= 0.0;
}

/* a caller-built cooled circuit, before any backend sees it (r026a Polemos MEDIUM-01): a non-finite constant angle
   is HYQ_E_NUMERIC (Trap #48); any other defect (gate, qubit, Pauli mask, a param slot with nparams 0) is the
   hyq_owned_circuit_new validator's HYQ_E_ARG (Trap #19) */
static int dq_cooled_ok(const hyq_circuit *c) {
    hyq_owned_circuit *oc = NULL;
    size_t i;
    int k, rc;
    for (i = 0; i < c->nops; ++i) {
        const hyq_op *op = &c->ops[i];
        if (op->gate < HYQ_H || op->gate > HYQ_PAULI_ROT) return HYQ_E_ARG;
        for (k = 0; k < hyq__ex_nangles(op->gate); ++k)
            if (op->a[k].param < 0 && !isfinite(op->a[k].shift)) return HYQ_E_NUMERIC;
    }
    if ((rc = hyq_owned_circuit_new(c, &oc)) < 0) return rc;
    hyq_owned_circuit_destroy(oc);
    return HYQ_OK;
}

static int dq_first_bad(const hyq_reply *rep) {
    size_t i;
    for (i = 0; i < rep->nitems; ++i) if (rep->results[i].status < 0) return rep->results[i].status;
    return HYQ_OK;
}

int hyq_dqe_eval_round(const hyq_circuit *cooled_circuit, int32_t n_sys, const hyq_observable *H,
                       hyq_backend *backend, uint64_t shots_per_group, int32_t group_commuting, int32_t fold,
                       int32_t measure_last_ancilla, uint64_t request_id, hyq_dqe_round_value *out) {
    dq_ck k;
    hyq_request req;
    hyq_item *items = NULL;
    const hyq_reply *rep = NULL;
    hyq_pauli *chk = NULL;
    size_t nchk = 0;
    int rc;
    double E = 0.0, V = 0.0, J = -1.0;
    uint32_t flags = 0;
    if (!out) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    out->anc_jump_rate = -1.0;
    memset(&k, 0, sizeof(k));
    if (!cooled_circuit || cooled_circuit->nqubits < 1 || cooled_circuit->nqubits > HYQ_DQE_MAX_QUBITS ||
        cooled_circuit->nparams != 0 || (cooled_circuit->nops > 0 && !cooled_circuit->ops) || n_sys < 1 ||
        n_sys > cooled_circuit->nqubits || !backend || backend->abi != HYQ_ABI || !backend->run || (group_commuting != 0 && group_commuting != 1) ||
        fold < 1 || (fold & 1) == 0 || (measure_last_ancilla != 0 && measure_last_ancilla != 1))
        return HYQ_E_ARG;
    if ((rc = dq_cooled_ok(cooled_circuit)) < 0) return rc;
    if ((rc = dq_merge(H, n_sys, 0, &chk, &nchk, NULL, NULL)) < 0) return rc; /* masks on n_sys, Trap #30 */
    free(chk);
    if ((rc = dq_ck_plan(&k, H, cooled_circuit->nqubits, cooled_circuit->nqubits - n_sys, group_commuting,
                         shots_per_group, fold, measure_last_ancilla)) < 0) goto done;
    rc = HYQ_E_MEMORY;
    items = (hyq_item *)calloc(hyq__ex_hplan_nitems(&k.hp), sizeof(hyq_item));
    if (!items) goto done;
    dq_ck_fill(&k, items, cooled_circuit);
    req.id = request_id; req.nitems = hyq__ex_hplan_nitems(&k.hp); req.items = items;
    if ((rc = backend->run(backend->self, &req, &rep)) < 0) goto done;
    if (!dq_reply_ok(rep, &req)) { rc = HYQ_E_BACKEND; goto done; }
    if ((rc = dq_first_bad(rep)) < 0) goto done;
    if ((rc = dq_ck_parse(&k, rep->results, &E, &V, &J, &flags)) < 0) goto done;
    out->energy = E; out->energy_var = V; out->anc_jump_rate = J; out->total_qubits = cooled_circuit->nqubits;
    out->flags = flags; out->cost = rep->cost;
    rc = HYQ_OK;
done:
    hyq__ex_hplan_free(&k.hp);
    free(items);
    return rc;
}

/* ================================================================== option defaults */
void hyq_dqe_lindblad_options_init(hyq_dqe_lindblad_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->rounds = 4; o->filter_kind = HYQ_DQE_FILTER_ERF; o->quad_order = 0; o->split_order = HYQ_DQE_SPLIT_STRANG;
    o->trotter_order = 2; o->trotter_steps_ds = 1; o->dilation_substeps = 1; o->coherent_drift = 1;
    o->eval_schedule = HYQ_DQE_EVAL_PROGRESSIVE; o->group_commuting = 1; o->fold = 1; o->stall_rounds = 2;
    o->measure_ancilla_jumps = 0; o->reserved = 0;
    o->tau = 1.0; o->gap_est = 0.0; o->spec_bound = 0.0; o->filter_sigma = 0.0; o->quad_s_max = 0.0;
    o->energy_tol = 0.0; o->shots_per_group = 0; o->seed = 1;
}

void hyq_dqe_local_options_init(hyq_dqe_local_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->sweeps = 2; o->max_steps = 0; o->kick_kind = HYQ_DQE_KICK_CYCLE_SUPPORT; o->weight_proportional = 1;
    o->sort_by_weight = 1; o->eval_schedule = HYQ_DQE_EVAL_PROGRESSIVE; o->group_commuting = 1; o->fold = 1;
    o->stall_rounds = 2; o->measure_ancilla_jumps = 0;
    o->strength = 0.5; o->cooling_decay = 0.0; o->energy_tol = 0.0; o->shots_per_group = 0; o->seed = 1;
}

/* common evaluation switches */
static int dq_common_ok(int32_t sched, int32_t group, int32_t fold, int32_t stall, int32_t jumps, double tol) {
    return (sched == HYQ_DQE_EVAL_PROGRESSIVE || sched == HYQ_DQE_EVAL_BATCH_ALL || sched == HYQ_DQE_EVAL_FINAL_ONLY) &&
           (group == 0 || group == 1) && fold >= 1 && (fold & 1) == 1 && stall >= 1 && (jumps == 0 || jumps == 1) &&
           isfinite(tol) && tol >= 0.0;
}

static int dq_lind_opts(const hyq_dqe_lindblad_options *in, hyq_dqe_lindblad_options *o) {
    if (!in) { hyq_dqe_lindblad_options_init(o); return HYQ_OK; }
    if (in->struct_size != sizeof(*in)) return HYQ_E_ARG;
    *o = *in;
    if (o->reserved != 0 || !dq_common_ok(o->eval_schedule, o->group_commuting, o->fold, o->stall_rounds,
                                          o->measure_ancilla_jumps, o->energy_tol))
        return HYQ_E_ARG;
    return HYQ_OK;
}

static int dq_loc_opts(const hyq_dqe_local_options *in, hyq_dqe_local_options *o) {
    if (!in) { hyq_dqe_local_options_init(o); return HYQ_OK; }
    if (in->struct_size != sizeof(*in)) return HYQ_E_ARG;
    *o = *in;
    if (!dq_common_ok(o->eval_schedule, o->group_commuting, o->fold, o->stall_rounds, o->measure_ancilla_jumps,
                      o->energy_tol))
        return HYQ_E_ARG;
    return HYQ_OK;
}

static int dq_finish(const dq_buf *b, int32_t N, size_t nops, hyq_owned_circuit **out) {
    hyq_circuit c;
    c.id = 1; c.nqubits = N; c.nparams = 0; c.nops = nops; c.ops = b->o;
    return hyq_owned_circuit_new(&c, out);
}

/* ================================================================== circuit builders */
int hyq_dqe_lindblad_circuit_new(int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                                 const hyq_observable *H, const hyq_observable *couplings, size_t n_couplings,
                                 const hyq_dqe_lindblad_options *opts, int32_t round_upto,
                                 hyq_owned_circuit **out) {
    hyq_dqe_lindblad_options o;
    dq_lind L;
    dq_buf b = {NULL, 0, 0, 0};
    int32_t r;
    int rc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if ((rc = dq_lind_opts(opts, &o)) < 0) return rc;
    if ((rc = dq_lind_setup(nqubits, H, couplings, n_couplings, &o, &L)) < 0) return rc;
    if (round_upto < 0 || round_upto > o.rounds) { dq_lind_free(&L); return HYQ_E_ARG; }
    if ((rc = dq_bind_init(nqubits, init_circuit, init_theta, &b)) >= 0) {
        for (r = 0; r < round_upto && b.rc >= 0; ++r) dq_lind_round(&b, &L, r);
        rc = b.rc < 0 ? b.rc : dq_finish(&b, nqubits + round_upto, b.n, out);
    }
    dq_lind_free(&L);
    free(b.o);
    return rc;
}

int hyq_dqe_local_circuit_new(int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                              const hyq_observable *H, const hyq_dqe_local_options *opts, int32_t steps_upto,
                              hyq_owned_circuit **out) {
    hyq_dqe_local_options o;
    dq_loc L;
    dq_buf b = {NULL, 0, 0, 0};
    int32_t s;
    int rc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if ((rc = dq_loc_opts(opts, &o)) < 0) return rc;
    if ((rc = dq_loc_setup(nqubits, H, &o, &L)) < 0) return rc;
    if (steps_upto < 0 || steps_upto > L.S) { free(L.Hn); return HYQ_E_ARG; }
    if ((rc = dq_bind_init(nqubits, init_circuit, init_theta, &b)) >= 0) {
        for (s = 0; s < steps_upto && b.rc >= 0; ++s) dq_loc_step(&b, &L, s);
        rc = b.rc < 0 ? b.rc : dq_finish(&b, nqubits + steps_upto, b.n, out);
    }
    free(L.Hn);
    free(b.o);
    return rc;
}

/* ================================================================== the hyq_alg */
typedef struct {
    hyq_alg base;
    int32_t n, K;              /* checkpoints 0..K */
    dq_ck *ck;
    int32_t sched, stall;
    uint64_t shots, seed;
    double tol;
    /* run state */
    int failed, done, awaiting;
    int status;
    int32_t next_k;
    uint64_t q;
    hyq_request req;
    hyq_item *items;
    int32_t *rk;               /* checkpoints carried by the outstanding request */
    size_t nrk;
    /* history */
    size_t np;
    int32_t *h_k, *h_anc;
    double *h_E, *h_V, *h_J;
    int32_t hits, max_anc;
    int converged;
    uint32_t flags;
    double val[1];
    char err[256];
} dq_t;

static int dq_fail(dq_t *s, int rc, const char *msg) {
    s->failed = 1; s->status = rc;
    snprintf(s->err, sizeof(s->err), "%s", msg);
    return rc;
}

static void dq_destroy(void *self) {
    dq_t *s = (dq_t *)self;
    int32_t k;
    if (!s) return;
    if (s->ck) for (k = 0; k <= s->K; ++k) { hyq_owned_circuit_destroy(s->ck[k].c); hyq__ex_hplan_free(&s->ck[k].hp); }
    free(s->ck); free(s->items); free(s->rk);
    free(s->h_k); free(s->h_anc); free(s->h_E); free(s->h_V); free(s->h_J);
    free(s);
}

static const char *dq_error(void *self) {
    const dq_t *s = (const dq_t *)self;
    return s ? s->err : "null dqe object";
}

static void dq_issue(dq_t *s, int32_t k0, int32_t k1) {
    int32_t k;
    size_t m = 0;
    s->nrk = 0;
    for (k = k0; k <= k1; ++k) {
        dq_ck_fill(&s->ck[k], s->items + m, hyq_owned_circuit_get(s->ck[k].c));
        m += hyq__ex_hplan_nitems(&s->ck[k].hp);
        s->rk[s->nrk++] = k;
    }
    s->req.id = hyq__gr_mix(s->seed ^ (0xD0E1600000000000ULL + s->q)); /* Trap #8 */
    if (s->req.id == 0) s->req.id = 1;
    s->q++;
    s->req.nitems = m; s->req.items = s->items;
    s->awaiting = 1;
}

static int dq_next(void *self, const hyq_request **out) {
    dq_t *s = (dq_t *)self;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!s) return HYQ_E_ARG;
    if (s->failed) return s->status;
    if (s->done) return HYQ_DONE;
    if (!s->awaiting) {
        if (s->sched == HYQ_DQE_EVAL_PROGRESSIVE) dq_issue(s, s->next_k, s->next_k);
        else if (s->sched == HYQ_DQE_EVAL_BATCH_ALL) dq_issue(s, 0, s->K);
        else dq_issue(s, s->K, s->K);
    }
    *out = &s->req;
    return HYQ_NEED_DATA;
}

static int dq_feed(void *self, const hyq_reply *rep) {
    dq_t *s = (dq_t *)self;
    size_t i, m = 0;
    int rc;
    if (!s) return HYQ_E_ARG;
    if (s->failed) return s->status;
    if (!s->awaiting) return dq_fail(s, HYQ_E_ARG, "feed without an outstanding request");
    if (!dq_reply_ok(rep, &s->req)) return dq_fail(s, HYQ_E_BACKEND, "reply does not match the outstanding request");
    if ((rc = dq_first_bad(rep)) < 0) return dq_fail(s, rc, "backend item failed");
    for (i = 0; i < s->nrk; ++i) {
        const int32_t k = s->rk[i];
        double E, V, J;
        if ((rc = dq_ck_parse(&s->ck[k], rep->results + m, &E, &V, &J, &s->flags)) < 0)
            return dq_fail(s, rc, "missing or non-finite expectation in the reply");
        m += hyq__ex_hplan_nitems(&s->ck[k].hp);
        s->h_k[s->np] = k; s->h_anc[s->np] = s->ck[k].anc;
        s->h_E[s->np] = E; s->h_V[s->np] = V; s->h_J[s->np] = J;
        if (s->ck[k].anc > s->max_anc) s->max_anc = s->ck[k].anc;
        if (s->np > 0 && s->tol > 0.0 && fabs(E - s->h_E[s->np - 1]) <= s->tol * fmax(1.0, fabs(E))) {
            if (++s->hits >= s->stall) s->converged = 1;
        } else {
            s->hits = 0;
        }
        s->np++;
    }
    s->awaiting = 0;
    /* one-batch schedules: converged reflects the run of plateau hits that ends at the reported checkpoint, so a
       later uphill checkpoint clears an earlier mid-batch plateau (r026a Polemos NIT-01) */
    if (s->sched != HYQ_DQE_EVAL_PROGRESSIVE) s->converged = s->tol > 0.0 && s->hits >= s->stall;
    if (s->sched == HYQ_DQE_EVAL_PROGRESSIVE) {
        s->next_k++;
        if (s->next_k > s->K || s->converged) s->done = 1;
    } else {
        s->done = 1;
    }
    return HYQ_OK;
}

static int dq_report(void *self, hyq_report *out) {
    dq_t *s = (dq_t *)self;
    if (!s || !out) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    out->converged = s->converged;
    out->flags = s->flags;
    out->problem_size = 1ULL << s->n;
    out->quantum_size = 1ULL << (s->n + s->max_anc);
    if (s->np > 0) {
        const size_t f = s->np - 1;
        s->val[0] = s->h_E[f];
        out->nvalues = 1; out->values = s->val;
        out->error = s->shots > 0 ? sqrt(s->h_V[f]) : (s->np > 1 ? fabs(s->h_E[f] - s->h_E[f - 1]) : 0.0);
    }
    return HYQ_OK;
}

/* checkpoints: anc[k] for k = 0..K, prefix ends[k] into the full op buffer */
static hyq_alg *dq_alg_new(int32_t n, const hyq_observable *H, const dq_buf *b, const int32_t *anc,
                           const size_t *ends, int32_t K, int32_t sched, int32_t group, int32_t fold, int32_t stall,
                           int32_t jumps, double tol, uint64_t shots, uint64_t seed) {
    dq_t *s = (dq_t *)calloc(1, sizeof(dq_t));
    int32_t k;
    size_t nitems = 0;
    if (!s) return NULL;
    s->base.abi = HYQ_ABI; s->base.self = s;
    s->base.next = dq_next; s->base.feed = dq_feed; s->base.report = dq_report; s->base.error = dq_error;
    s->base.destroy = dq_destroy;
    s->n = n; s->K = K; s->sched = sched; s->stall = stall; s->shots = shots; s->seed = seed; s->tol = tol;
    s->ck = (dq_ck *)calloc((size_t)K + 1, sizeof(dq_ck));
    s->rk = (int32_t *)calloc((size_t)K + 1, sizeof(int32_t));
    s->h_k = (int32_t *)calloc((size_t)K + 1, sizeof(int32_t));
    s->h_anc = (int32_t *)calloc((size_t)K + 1, sizeof(int32_t));
    s->h_E = (double *)calloc((size_t)K + 1, sizeof(double));
    s->h_V = (double *)calloc((size_t)K + 1, sizeof(double));
    s->h_J = (double *)calloc((size_t)K + 1, sizeof(double));
    if (!s->ck || !s->rk || !s->h_k || !s->h_anc || !s->h_E || !s->h_V || !s->h_J) { dq_destroy(s); return NULL; }
    for (k = 0; k <= K; ++k) {
        if (dq_finish(b, n + anc[k], ends[k], &s->ck[k].c) < 0 ||
            dq_ck_plan(&s->ck[k], H, n + anc[k], anc[k], group, shots, fold, jumps) < 0) {
            dq_destroy(s); return NULL;
        }
        nitems = hyq__gr_add(nitems, hyq__ex_hplan_nitems(&s->ck[k].hp));
    }
    s->items = (hyq_item *)hyq__gr_calloc2(nitems, 1, sizeof(hyq_item));
    if (!s->items) { dq_destroy(s); return NULL; }
    snprintf(s->err, sizeof(s->err), "ok");
    return &s->base;
}

hyq_alg *hyq_dqe_lindblad_new(int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                              const hyq_observable *H, const hyq_observable *couplings, size_t n_couplings,
                              const hyq_dqe_lindblad_options *opts) {
    hyq_dqe_lindblad_options o;
    dq_lind L;
    dq_buf b = {NULL, 0, 0, 0};
    int32_t anc[HYQ_DQE_MAX_QUBITS + 1], r;
    size_t ends[HYQ_DQE_MAX_QUBITS + 1];
    hyq_alg *a = NULL;
    if (dq_lind_opts(opts, &o) < 0) return NULL;
    if (dq_lind_setup(nqubits, H, couplings, n_couplings, &o, &L) < 0) return NULL;
    if (dq_bind_init(nqubits, init_circuit, init_theta, &b) >= 0) {
        anc[0] = 0; ends[0] = b.n;
        for (r = 0; r < o.rounds && b.rc >= 0; ++r) { dq_lind_round(&b, &L, r); anc[r + 1] = r + 1; ends[r + 1] = b.n; }
        if (b.rc >= 0)
            a = dq_alg_new(nqubits, H, &b, anc, ends, o.rounds, o.eval_schedule, o.group_commuting, o.fold,
                           o.stall_rounds, o.measure_ancilla_jumps, o.energy_tol, o.shots_per_group, o.seed);
    }
    dq_lind_free(&L);
    free(b.o);
    return a;
}

hyq_alg *hyq_dqe_local_new(int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                           const hyq_observable *H, const hyq_dqe_local_options *opts) {
    hyq_dqe_local_options o;
    dq_loc L;
    dq_buf b = {NULL, 0, 0, 0};
    int32_t anc[HYQ_DQE_MAX_QUBITS + 1], s, K, k;
    size_t ends[HYQ_DQE_MAX_QUBITS + 1];
    hyq_alg *a = NULL;
    if (dq_loc_opts(opts, &o) < 0) return NULL;
    if (dq_loc_setup(nqubits, H, &o, &L) < 0) return NULL;
    K = (int32_t)((L.S + (int32_t)L.B - 1) / (int32_t)L.B);
    if (dq_bind_init(nqubits, init_circuit, init_theta, &b) >= 0) {
        anc[0] = 0; ends[0] = b.n;
        for (s = 0, k = 1; s < L.S && b.rc >= 0; ++s) {
            dq_loc_step(&b, &L, s);
            if (s + 1 == L.S || (s + 1) % (int32_t)L.B == 0) { anc[k] = s + 1; ends[k] = b.n; ++k; }
        }
        if (b.rc >= 0)
            a = dq_alg_new(nqubits, H, &b, anc, ends, K, o.eval_schedule, o.group_commuting, o.fold, o.stall_rounds,
                           o.measure_ancilla_jumps, o.energy_tol, o.shots_per_group, o.seed);
    }
    free(L.Hn);
    free(b.o);
    return a;
}

static dq_t *dq_cast(const hyq_alg *alg) {
    if (!alg || alg->abi != HYQ_ABI || alg->next != dq_next || !alg->self) return NULL;
    return (dq_t *)alg->self;
}

int hyq_dqe_history(const hyq_alg *alg, size_t *npoints_out, const int32_t **ancillas_out,
                    const double **energies_out, const double **variances_out, const double **jump_rates_out) {
    const dq_t *s = dq_cast(alg);
    if (!s || !npoints_out) return HYQ_E_ARG;
    *npoints_out = s->np;
    if (ancillas_out) *ancillas_out = s->h_anc;
    if (energies_out) *energies_out = s->h_E;
    if (variances_out) *variances_out = s->h_V;
    if (jump_rates_out) *jump_rates_out = s->h_J;
    return HYQ_OK;
}

int hyq_dqe_circuit(const hyq_alg *alg, int32_t checkpoint_index, hyq_owned_circuit **out) {
    const dq_t *s = dq_cast(alg);
    int32_t k;
    size_t i;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!s || checkpoint_index < -1 || checkpoint_index > s->K) return HYQ_E_ARG;
    if (checkpoint_index >= 0) k = checkpoint_index;
    else if (s->np == 0) k = s->K;
    else {
        size_t best = 0;
        for (i = 1; i < s->np; ++i) if (s->h_E[i] < s->h_E[best]) best = i;
        k = s->h_k[best];
    }
    return hyq_owned_circuit_new(hyq_owned_circuit_get(s->ck[k].c), out);
}
