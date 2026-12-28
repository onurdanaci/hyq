/* alg/src/forge.c - hyq/cut.h Track (a): Entanglement Forging (Eddins et al., PRX Quantum 3, 010309 (2022)).

   psi = (U (x) V) sum_n lambda_n |b_{n,A}>|b_{n,B}>, sector A = qubits 0..N-1, sector B = N..2N-1 of every 2N-qubit
   Pauli (blocked layout; the Pauli factorizes with the same i^{popc(x & z)} convention per sector).
   <H> = lambda^T Re(h) lambda with h_nm = sum_j w_j a_j(n, m) b_j(n, m), a_j(n, m) = <b_n|U^dag P_{A,j} U|b_m>,
   b_j(n, m) = <b_n|V^dag P_{B,j} V|b_m>; Re(h) feeds the SM.10 Jacobi solver.
   SCHRODINGER: a(n, n) from |b_n>; a(n < m) from |phi^p> = (|b_n> + i^p |b_m>)/sqrt2 (ENTANGLING, d - 1 CX):
   Re a = (E(phi^0) - E(phi^2))/2, Im a = (E(phi^3) - E(phi^1))/2, or from the 4^d zero-CX product states (PRODUCT).
   skip_pauli_symmetries: pairs with an identity sector factor vanish (distinct bitstrings); for circuits that are
   real up to a global phase, even-Y Paulis need p in {0, 2} only, odd-Y Paulis p in {1, 3} only, odd-Y diagonals are
   0 and opposite-Y-parity cross terms vanish.
   HEISENBERG (SM.2, real U, V = U, b_B = b_A): <P_A (x) P_B> = S(P_A, P_B) via Born transitions
   Q_nm(W) = |<b_m|U^dag W U|b_n>|^2 (h_nm += coef_W Q_nm(W), symmetrized) and diagonals D_n(P) = <b_n|U^dag P U|b_n>.
   Shot contract (H7): with shots_per_group > 0 no item is ever emitted with shots == 0.
   Pure C99, no mutable global state. */
#include "cut_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =============================================================== options & builders */
void hyq_forge_options_init(hyq_forge_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->picture = HYQ_FORGE_PICTURE_SCHRODINGER; o->prep_kind = HYQ_FORGE_PREP_ENTANGLING; o->lambda_mode = HYQ_FORGE_LAMBDA_JACOBI;
    o->spin_symmetric = 1; o->skip_pauli_symmetries = 1; o->group_commuting = 1; o->fold = 1; o->max_product_hamming = 4;
    o->shots_per_group = 0; o->copysamples = 0; o->seed = 1; o->fixed_lambdas = NULL;
}

int32_t hyq_forge_hop_ansatz_nparams(int32_t n, int32_t layers, int32_t variant) {
    if (n < 2 || n > HYQ_CUT_MAX_QUBITS || layers < 1 || (variant != HYQ_FORGE_HOP_EDDINS_CZ && variant != HYQ_FORGE_HOP_GIVENS)) return -1;
    if ((int64_t)layers * (n - 1) > INT32_MAX) return -1;
    return layers * (n - 1);
}

int hyq_forge_hop_ansatz_new(int32_t n, int32_t layers, int32_t variant, hyq_owned_circuit **out) {
    hyq__cu_buf b = {NULL, 0, 0, 0};
    const int32_t np = hyq_forge_hop_ansatz_nparams(n, layers, variant);
    int32_t l, q, par = 0, par0;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (np < 0) return HYQ_E_ARG;
    for (l = 0; l < layers; ++l)
        for (par0 = 0; par0 < 2; ++par0)
            for (q = par0; q + 1 < n; q += 2) { /* brick wall: even pairs, then odd pairs */
                hyq_op *o;
                if (variant == HYQ_FORGE_HOP_EDDINS_CZ) hyq__cu_g2(&b, HYQ_CZ, q, q + 1);
                o = hyq__cu_push(&b); /* exp(-i phi/4 X_q Y_q+1) */
                if (o) { o->gate = HYQ_PAULI_ROT; o->q[0] = q; o->x = (1ULL << q) | (1ULL << (q + 1)); o->z = 1ULL << (q + 1);
                         o->a[0].param = par; o->a[0].scale = 0.5; }
                o = hyq__cu_push(&b); /* exp(+i phi/4 Y_q X_q+1) */
                if (o) { o->gate = HYQ_PAULI_ROT; o->q[0] = q; o->x = (1ULL << q) | (1ULL << (q + 1)); o->z = 1ULL << q;
                         o->a[0].param = par; o->a[0].scale = -0.5; }
                ++par;
            }
    return hyq__cu_finish(&b, n, np, out);
}

static void append_circuit(hyq__cu_buf *b, const hyq_circuit *U) {
    size_t i;
    for (i = 0; U && i < U->nops; ++i) { hyq_op *o = hyq__cu_push(b); if (o) *o = U->ops[i]; }
}

static void phase_gate(hyq__cu_buf *b, int32_t p, int32_t q) {
    if (p == 1) hyq__cu_g1(b, HYQ_S, q);
    else if (p == 2) hyq__cu_g1(b, HYQ_Z, q);
    else if (p == 3) hyq__cu_g1(b, HYQ_SDG, q);
}

int hyq_forge_prep_phi_circuit_new(int32_t N, uint64_t bn, uint64_t bm, int32_t p, const hyq_circuit *U, hyq_owned_circuit **out) {
    hyq__cu_buf b = {NULL, 0, 0, 0};
    uint64_t D;
    int32_t q, prev = -1;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (N < 1 || N > HYQ_CUT_MAX_QUBITS || ((bn | bm) & ~hyq__cu_mask(N)) || p < 0 || p > 3) return HYQ_E_ARG;
    if (bn == bm && p != 0) return HYQ_E_ARG;
    if (U && (U->nqubits != N || U->nparams < 0 || (U->nops && !U->ops))) return HYQ_E_ARG;
    D = bn ^ bm;
    if (D) {
        const int32_t q0 = hyq__cu_ctz(D);
        hyq__cu_g1(&b, HYQ_H, q0);
        phase_gate(&b, p, q0);
        prev = q0;
        for (q = q0 + 1; q < N; ++q) if (D & (1ULL << q)) { hyq__cu_g2(&b, HYQ_CX, prev, q); prev = q; }
    }
    for (q = 0; q < N; ++q) if (bn & (1ULL << q)) hyq__cu_g1(&b, HYQ_X, q);
    append_circuit(&b, U);
    return hyq__cu_finish(&b, N, U ? U->nparams : 0, out);
}

/* zero-CX product state: bits of base outside D, |phi^{p_r}_{01}> on the r-th bit of D (phase code 2 bits each) */
static int product_circuit(int32_t N, uint64_t base, uint64_t D, uint32_t pcode, const hyq_circuit *U, hyq_owned_circuit **out) {
    hyq__cu_buf b = {NULL, 0, 0, 0};
    int32_t q, r = 0;
    for (q = 0; q < N; ++q) {
        const uint64_t bit = 1ULL << q;
        if (D & bit) { hyq__cu_g1(&b, HYQ_H, q); phase_gate(&b, (int32_t)((pcode >> (2 * r)) & 3u), q); ++r; }
        else if (base & bit) hyq__cu_g1(&b, HYQ_X, q);
    }
    append_circuit(&b, U);
    return hyq__cu_finish(&b, N, U ? U->nparams : 0, out);
}

int hyq_forge_solve_lambdas_jacobi(size_t k, const double *h, double *e_out, double *lam) {
    double *w, *v, mx = 0.0;
    size_t i, im = 0;
    int rc;
    if (k == 0 || k > 4096 || !h || !e_out || !lam) return HYQ_E_ARG;
    for (i = 0; i < k * k; ++i) if (!isfinite(h[i])) return HYQ_E_NUMERIC;
    w = (double *)calloc(k, sizeof(double)); v = (double *)calloc(k * k, sizeof(double));
    if (!w || !v) { free(w); free(v); return HYQ_E_MEMORY; }
    rc = hyq__cu_herm_eig(k, h, NULL, w, v, NULL);
    if (rc >= 0) {
        double nrm = 0.0;
        for (i = 0; i < k; ++i) { lam[i] = v[i]; nrm += v[i] * v[i]; if (fabs(v[i]) > mx) { mx = fabs(v[i]); im = i; } }
        nrm = sqrt(nrm);
        if (!(nrm > 0.0)) rc = HYQ_E_NUMERIC;
        else {
            const double sg = lam[im] < 0.0 ? -1.0 : 1.0; /* canonical: largest |lambda_n| positive */
            for (i = 0; i < k; ++i) lam[i] = sg * lam[i] / nrm;
            *e_out = w[0];
        }
    }
    free(w); free(v);
    return rc;
}

/* =============================================================== helpers */
static int ny_of(uint64_t x, uint64_t z) { return hyq__cu_popc(x & z); }

/* P1 P2 = i^e P3 (Hermitian Pauli convention i^{popc(x & z)} X^x Z^z) */
static int pmul(uint64_t x1, uint64_t z1, uint64_t x2, uint64_t z2, uint64_t *x3, uint64_t *z3) {
    int e;
    *x3 = x1 ^ x2; *z3 = z1 ^ z2;
    e = hyq__cu_popc(x1 & z1) + hyq__cu_popc(x2 & z2) + 2 * hyq__cu_popc(z1 & x2) - hyq__cu_popc(*x3 & *z3);
    return ((e % 4) + 4) % 4;
}

/* 1 iff every op is a real matrix up to a global phase for every theta */
static int circuit_real(const hyq_circuit *c) {
    size_t i;
    for (i = 0; i < c->nops; ++i) {
        const hyq_op *o = &c->ops[i];
        switch (o->gate) {
        case HYQ_H: case HYQ_X: case HYQ_Y: case HYQ_Z: case HYQ_CX: case HYQ_CZ: case HYQ_SWAP: case HYQ_RY: break;
        case HYQ_PAULI_ROT: if (ny_of(o->x, o->z) % 2 == 1) break; return 0;
        default: return 0;
        }
    }
    return 1;
}

static int forge_opts_ok(const hyq_forge_options *o) {
    if (o->struct_size != sizeof(*o)) return 0;
    if (o->picture != HYQ_FORGE_PICTURE_SCHRODINGER && o->picture != HYQ_FORGE_PICTURE_HEISENBERG) return 0;
    if (o->prep_kind != HYQ_FORGE_PREP_ENTANGLING && o->prep_kind != HYQ_FORGE_PREP_PRODUCT) return 0;
    if (o->lambda_mode != HYQ_FORGE_LAMBDA_JACOBI && o->lambda_mode != HYQ_FORGE_LAMBDA_FIXED) return 0;
    if ((o->spin_symmetric != 0 && o->spin_symmetric != 1) || (o->skip_pauli_symmetries != 0 && o->skip_pauli_symmetries != 1)) return 0;
    if ((o->group_commuting != 0 && o->group_commuting != 1) || o->fold < 1 || o->fold % 2 == 0) return 0;
    if (o->max_product_hamming < 1 || o->max_product_hamming > 8) return 0;
    if (o->lambda_mode == HYQ_FORGE_LAMBDA_FIXED && !o->fixed_lambdas) return 0;
    return 1;
}

/* =============================================================== plan */
typedef struct {
    int32_t phys;            /* 0: circuit A / theta A, 1: circuit B / theta B */
    int kind;                /* 0 ENT / diag state, 1 product state, 2 Heisenberg D (diag), 3 Heisenberg W (COUNTS / STATE) */
    uint64_t k0, k1;         /* dedup key */
    uint32_t k2;
    int32_t stratum;         /* Heisenberg */
    hyq_owned_circuit *circ;
    size_t np;               /* Paulis measured */
    uint64_t *px, *pz;
    size_t *map;             /* phys Pauli index -> local index (SIZE_MAX: not measured) */
    hyq__cu_mset ms;
    size_t item0, nit;
    uint64_t shots;          /* Heisenberg */
    double *mean, *cov, *g;
    /* Heisenberg W */
    double coef;             /* summed coefficient */
    double *row;             /* [k] estimated Q_{stratum, m} */
    double vvar;             /* sampled variance of the item's energy contribution */
} fg_state;

typedef struct {
    int32_t N;
    size_t k;
    hyq_forge_options o;
    int sym, real, skip;
    const hyq_circuit *UA, *UB;   /* borrowed for the plan's lifetime */
    hyq_owned_circuit *UAo, *UBo, *UAdag;
    int32_t npA, npB;
    uint64_t *bA, *bB;
    size_t M;
    double *w;
    uint64_t *tax, *taz, *tbx, *tbz; /* sector Paulis per term (local N-bit) */
    size_t *ia, *ib;                 /* term -> phys Pauli index (sector A in phys 0, sector B in phys pb) */
    int32_t pb;                      /* phys of sector B (0 when sym) */
    size_t nP[2];
    uint64_t *Px[2], *Pz[2];
    size_t ns, scap;
    fg_state *st;
    size_t *sidx;                    /* ENT index [2][k][k][4] */
    size_t *poff, *plist;            /* PRODUCT: per (phys, n, m) entries [poff .. poff+1) */
    double *pcr, *pci;
    size_t nitems;
    /* Heisenberg */
    double *lam_alloc;               /* allocation weights (normalized) */
    double *omega;                   /* per (W state, stratum) reweight; stored in state */
    uint64_t *nsdraw;                /* [k] per-step stratum shot counts (fg_draw) */
    size_t *dsidx;                   /* [k] D state per stratum */
    double *dcoef;                   /* [k * nP[0]] diagonal coefficients h_nn += c D_n(P) */
    double hconst;
} fg_plan;

static void fg_free(fg_plan *f) {
    size_t i;
    for (i = 0; i < f->ns; ++i) {
        fg_state *s = &f->st[i];
        hyq_owned_circuit_destroy(s->circ);
        hyq__cu_mset_free(&s->ms);
        free(s->px); free(s->pz); free(s->map); free(s->mean); free(s->cov); free(s->g); free(s->row);
    }
    free(f->st);
    hyq_owned_circuit_destroy(f->UAo); hyq_owned_circuit_destroy(f->UBo); hyq_owned_circuit_destroy(f->UAdag);
    free(f->bA); free(f->bB); free(f->w); free(f->tax); free(f->taz); free(f->tbx); free(f->tbz); free(f->ia); free(f->ib);
    free(f->Px[0]); free(f->Pz[0]); free(f->Px[1]); free(f->Pz[1]); free(f->sidx); free(f->poff); free(f->plist);
    free(f->pcr); free(f->pci); free(f->lam_alloc); free(f->omega); free(f->nsdraw); free(f->dsidx); free(f->dcoef);
    memset(f, 0, sizeof(*f));
}

static size_t fg_pauli_idx(fg_plan *f, int32_t phys, uint64_t x, uint64_t z) {
    size_t i;
    for (i = 0; i < f->nP[phys]; ++i) if (f->Px[phys][i] == x && f->Pz[phys][i] == z) return i;
    f->Px[phys][f->nP[phys]] = x; f->Pz[phys][f->nP[phys]] = z;
    return f->nP[phys]++;
}

static fg_state *fg_new_state(fg_plan *f, int32_t phys, int kind, uint64_t k0, uint64_t k1, uint32_t k2, size_t *idx) {
    size_t i;
    fg_state *s;
    for (i = 0; i < f->ns; ++i) {
        s = &f->st[i];
        if (s->phys == phys && s->kind == kind && s->k0 == k0 && s->k1 == k1 && s->k2 == k2) { *idx = i; return s; }
    }
    if (f->ns == f->scap) {
        const size_t nc = f->scap ? 2 * f->scap : 32;
        fg_state *p = (fg_state *)realloc(f->st, nc * sizeof(fg_state));
        if (!p) return NULL;
        f->st = p; f->scap = nc;
    }
    s = &f->st[f->ns];
    memset(s, 0, sizeof(*s));
    s->phys = phys; s->kind = kind; s->k0 = k0; s->k1 = k1; s->k2 = k2; s->stratum = -1;
    s->map = (size_t *)malloc((f->nP[phys] + 1) * sizeof(size_t));
    if (!s->map) return NULL;
    for (i = 0; i <= f->nP[phys]; ++i) s->map[i] = SIZE_MAX;
    *idx = f->ns++;
    return s;
}

static int fg_mark(fg_plan *f, fg_state *s, size_t t) {
    if (s->map[t] != SIZE_MAX) return HYQ_OK;
    {
        uint64_t *x = (uint64_t *)realloc(s->px, (s->np + 1) * sizeof(uint64_t)), *z;
        if (!x) return HYQ_E_MEMORY;
        s->px = x;
        z = (uint64_t *)realloc(s->pz, (s->np + 1) * sizeof(uint64_t));
        if (!z) return HYQ_E_MEMORY;
        s->pz = z;
    }
    s->px[s->np] = f->Px[s->phys][t]; s->pz[s->np] = f->Pz[s->phys][t];
    s->map[t] = s->np++;
    return HYQ_OK;
}

static const uint64_t *fg_bits(const fg_plan *f, int32_t phys) { return phys ? f->bB : f->bA; }

/* ENT state (phys, n, m, p) (n == m: diag) */
static int fg_ent(fg_plan *f, int32_t phys, size_t n, size_t m, int32_t p, size_t t) {
    const size_t key = ((((size_t)phys * f->k + n) * f->k + m) * 4) + (size_t)p;
    fg_state *s;
    size_t idx = f->sidx[key];
    if (idx == SIZE_MAX) {
        if (!(s = fg_new_state(f, phys, 0, n, m, (uint32_t)p, &idx))) return HYQ_E_MEMORY;
        f->sidx[key] = idx;
    }
    return fg_mark(f, &f->st[idx], t);
}

/* PRODUCT entries for (phys, n < m): created on first use, Pauli t marked on all 4^d states */
static int fg_prod(fg_plan *f, int32_t phys, size_t n, size_t m, size_t t) {
    const size_t key = ((size_t)phys * f->k + n) * f->k + m;
    const uint64_t *b = fg_bits(f, phys), D = b[n] ^ b[m];
    const int d = hyq__cu_popc(D);
    const size_t cnt = (size_t)1 << (2 * d);
    size_t e;
    int rc;
    if (f->poff[2 * key] == SIZE_MAX) { /* allocate entries */
        size_t base = f->poff[2 * f->k * f->k * 2]; /* running total kept in the last slot */
        size_t *pl = (size_t *)realloc(f->plist, (base + cnt) * sizeof(size_t));
        double *cr, *ci;
        if (!pl) return HYQ_E_MEMORY;
        f->plist = pl;
        cr = (double *)realloc(f->pcr, (base + cnt) * sizeof(double)); if (!cr) return HYQ_E_MEMORY; f->pcr = cr;
        ci = (double *)realloc(f->pci, (base + cnt) * sizeof(double)); if (!ci) return HYQ_E_MEMORY; f->pci = ci;
        for (e = 0; e < cnt; ++e) {
            int r, sp = 0;
            size_t idx;
            uint64_t q = D;
            const double sc = ldexp(1.0, -d);
            for (r = 0; r < d; ++r) {
                const int qq = hyq__cu_ctz(q), pr = (int)((e >> (2 * r)) & 3u);
                const int s = ((b[n] >> qq) & 1ULL) ? +1 : -1;
                q &= q - 1;
                sp += s * pr;
            }
            sp = ((sp % 4) + 4) % 4;
            if (!fg_new_state(f, phys, 1, b[n] & ~D, D, (uint32_t)e, &idx)) return HYQ_E_MEMORY;
            f->plist[base + e] = idx;
            f->pcr[base + e] = sp == 0 ? sc : (sp == 2 ? -sc : 0.0);
            f->pci[base + e] = sp == 1 ? sc : (sp == 3 ? -sc : 0.0);
        }
        f->poff[2 * key] = base; f->poff[2 * key + 1] = base + cnt;
        f->poff[2 * f->k * f->k * 2] = base + cnt;
    }
    for (e = f->poff[2 * key]; e < f->poff[2 * key + 1]; ++e) if ((rc = fg_mark(f, &f->st[f->plist[e]], t)) < 0) return rc;
    return HYQ_OK;
}

/* which phases a sector Pauli needs for a pair: bit p set => phi^p measured */
static int fg_phases(const fg_plan *f, int32_t phys, size_t t) {
    if (f->skip && f->real) return (ny_of(f->Px[phys][t], f->Pz[phys][t]) % 2 == 0) ? 0x5 : 0xA;
    return 0xF;
}

static int fg_require_amp(fg_plan *f, int32_t phys, size_t n, size_t m, size_t t) {
    int rc, p;
    if ((f->Px[phys][t] | f->Pz[phys][t]) == 0 && n != m) return HYQ_OK; /* <b_n|b_m> = 0 exactly */
    if (n == m) {
        if (f->skip && f->real && ny_of(f->Px[phys][t], f->Pz[phys][t]) % 2 == 1) return HYQ_OK; /* exactly 0 */
        return fg_ent(f, phys, n, n, 0, t);
    }
    if (f->o.prep_kind == HYQ_FORGE_PREP_PRODUCT) return fg_prod(f, phys, n, m, t);
    for (p = 0; p < 4; ++p) if ((fg_phases(f, phys, t) >> p) & 1) if ((rc = fg_ent(f, phys, n, m, p, t)) < 0) return rc;
    return HYQ_OK;
}

static int fg_term_needed(const fg_plan *f, size_t j, size_t n, size_t m) {
    const int aI = (f->tax[j] | f->taz[j]) == 0, bI = (f->tbx[j] | f->tbz[j]) == 0;
    if (n == m) return 1;
    if (f->skip && (aI || bI)) return 0;
    if (f->skip && f->real && (ny_of(f->tax[j], f->taz[j]) % 2) != (ny_of(f->tbx[j], f->tbz[j]) % 2)) return 0;
    return 1;
}

/* a = <b_n|U^dag P_t U|b_m> from measured means */
static void fg_amp(const fg_plan *f, int32_t phys, size_t n, size_t m, size_t t, double *re, double *im) {
    *re = *im = 0.0;
    if ((f->Px[phys][t] | f->Pz[phys][t]) == 0) { if (n == m) *re = 1.0; return; }
    if (n == m) {
        const size_t idx = f->sidx[((((size_t)phys * f->k + n) * f->k + n) * 4)];
        if (idx != SIZE_MAX && f->st[idx].map[t] != SIZE_MAX) *re = f->st[idx].mean[f->st[idx].map[t]];
        return;
    }
    if (f->o.prep_kind == HYQ_FORGE_PREP_PRODUCT) {
        const size_t key = ((size_t)phys * f->k + n) * f->k + m;
        size_t e;
        if (f->poff[2 * key] == SIZE_MAX) return;
        for (e = f->poff[2 * key]; e < f->poff[2 * key + 1]; ++e) {
            const fg_state *s = &f->st[f->plist[e]];
            if (s->map[t] == SIZE_MAX) return;
            *re += f->pcr[e] * s->mean[s->map[t]]; *im += f->pci[e] * s->mean[s->map[t]];
        }
        return;
    }
    {
        double mu[4];
        int p, have[4];
        for (p = 0; p < 4; ++p) {
            const size_t idx = f->sidx[((((size_t)phys * f->k + n) * f->k + m) * 4) + (size_t)p];
            have[p] = idx != SIZE_MAX && f->st[idx].map[t] != SIZE_MAX;
            mu[p] = have[p] ? f->st[idx].mean[f->st[idx].map[t]] : 0.0;
        }
        if (have[0] && have[2]) *re = 0.5 * (mu[0] - mu[2]);
        if (have[1] && have[3]) *im = 0.5 * (mu[3] - mu[1]);
    }
}

/* accumulate gr d(Re a)/d mu + gi d(Im a)/d mu into state gradients */
static void fg_amp_grad(fg_plan *f, int32_t phys, size_t n, size_t m, size_t t, double gr, double gi) {
    if ((f->Px[phys][t] | f->Pz[phys][t]) == 0) return;
    if (n == m) {
        const size_t idx = f->sidx[((((size_t)phys * f->k + n) * f->k + n) * 4)];
        if (idx != SIZE_MAX && f->st[idx].map[t] != SIZE_MAX) f->st[idx].g[f->st[idx].map[t]] += gr;
        return;
    }
    if (f->o.prep_kind == HYQ_FORGE_PREP_PRODUCT) {
        const size_t key = ((size_t)phys * f->k + n) * f->k + m;
        size_t e;
        if (f->poff[2 * key] == SIZE_MAX) return;
        for (e = f->poff[2 * key]; e < f->poff[2 * key + 1]; ++e) {
            fg_state *s = &f->st[f->plist[e]];
            if (s->map[t] != SIZE_MAX) s->g[s->map[t]] += gr * f->pcr[e] + gi * f->pci[e];
        }
        return;
    }
    {
        static const double cre[4] = {0.5, 0.0, -0.5, 0.0}, cim[4] = {0.0, -0.5, 0.0, 0.5};
        size_t idx[4];
        int p, have[4];
        for (p = 0; p < 4; ++p) {
            idx[p] = f->sidx[((((size_t)phys * f->k + n) * f->k + m) * 4) + (size_t)p];
            have[p] = idx[p] != SIZE_MAX && f->st[idx[p]].map[t] != SIZE_MAX;
        }
        if (!(have[0] && have[2])) gr = 0.0;
        if (!(have[1] && have[3])) gi = 0.0;
        for (p = 0; p < 4; ++p) if (have[p]) f->st[idx[p]].g[f->st[idx[p]].map[t]] += gr * cre[p] + gi * cim[p];
    }
}

/* ---- Heisenberg builders ---- */
static int fg_wcircuit(fg_plan *f, size_t n, const hyq_op *wops, size_t nw, hyq_owned_circuit **out) {
    hyq__cu_buf b = {NULL, 0, 0, 0};
    const hyq_circuit *Ud = hyq_owned_circuit_get(f->UAdag);
    int32_t q;
    size_t i;
    for (q = 0; q < f->N; ++q) if (f->bA[n] & (1ULL << q)) hyq__cu_g1(&b, HYQ_X, q);
    append_circuit(&b, f->UA);
    for (i = 0; i < nw; ++i) { hyq_op *o = hyq__cu_push(&b); if (o) *o = wops[i]; }
    append_circuit(&b, Ud);
    return hyq__cu_finish(&b, f->N, f->npA, out);
}

static void w_pauli_ops(hyq__cu_buf *b, uint64_t x, uint64_t z, int32_t N) {
    int32_t q;
    for (q = 0; q < N; ++q) {
        const uint64_t bit = 1ULL << q;
        if ((x & bit) && (z & bit)) hyq__cu_g1(b, HYQ_Y, q);
        else if (x & bit) hyq__cu_g1(b, HYQ_X, q);
        else if (z & bit) hyq__cu_g1(b, HYQ_Z, q);
    }
}
static void w_rot(hyq__cu_buf *b, uint64_t x, uint64_t z, double angle) {
    hyq_op *o = hyq__cu_push(b);
    if (!o) return;
    o->gate = HYQ_PAULI_ROT; o->x = x; o->z = z; o->q[0] = hyq__cu_ctz(x | z); o->a[0].shift = angle;
}

/* register W (ops in time order) with coefficient for every active stratum */
static int fg_add_w(fg_plan *f, hyq__cu_buf *wb, double coef) {
    size_t n;
    int rc = HYQ_OK;
    uint64_t h = 0x57ULL;
    size_t i;
    if (wb->rc < 0) { rc = wb->rc; hyq__cu_buf_free(wb); return rc; }
    for (i = 0; i < wb->n; ++i) { /* content key of W */
        const hyq_op *o = &wb->o[i];
        uint64_t s;
        memcpy(&s, &o->a[0].shift, sizeof(s));
        h = hyq__cu_mix(h ^ (uint64_t)(uint32_t)o->gate ^ ((uint64_t)(uint32_t)o->q[0] << 8) ^ (o->x << 1) ^ (o->z << 3) ^ s);
    }
    for (n = 0; n < f->k && rc >= 0; ++n) {
        fg_state *s;
        size_t idx;
        if (!(f->lam_alloc[n] > 0.0)) continue;
        if (!(s = fg_new_state(f, 0, 3, h, (uint64_t)wb->n, (uint32_t)n, &idx))) { rc = HYQ_E_MEMORY; break; }
        s->stratum = (int32_t)n;
        if (!s->circ) rc = fg_wcircuit(f, n, wb->o, wb->n, &s->circ);
        s->coef += coef;
    }
    hyq__cu_buf_free(wb);
    return rc;
}

static int fg_build_heisenberg(fg_plan *f) {
    size_t j, n;
    int rc;
    f->dcoef = (double *)calloc(3 * f->M + 2, sizeof(double));
    f->dsidx = (size_t *)calloc(f->k, sizeof(size_t));
    if (!f->dcoef || !f->dsidx) return HYQ_E_MEMORY;
    for (j = 0; j < f->M; ++j) {
        const uint64_t ax = f->tax[j], az = f->taz[j], bx = f->tbx[j], bz = f->tbz[j];
        const int aI = (ax | az) == 0, bI = (bx | bz) == 0, sa = ny_of(ax, az) % 2 ? -1 : 1;
        const double w = f->w[j];
        if (aI && bI) { f->hconst += w; continue; }
        if (bI) { f->dcoef[fg_pauli_idx(f, 0, ax, az)] += w; continue; }
        if (aI) { f->dcoef[fg_pauli_idx(f, 0, bx, bz)] += w; continue; }
        if ((ny_of(ax, az) % 2) != (ny_of(bx, bz) % 2)) continue; /* S == 0 */
        if (ax == bx && az == bz) { /* S = (-1)^nY B(O1) */
            hyq__cu_buf wb = {NULL, 0, 0, 0};
            w_pauli_ops(&wb, ax, az, f->N);
            if ((rc = fg_add_w(f, &wb, w * sa)) < 0) return rc;
            continue;
        }
        {
            uint64_t x3, z3;
            const int e = pmul(ax, az, bx, bz, &x3, &z3);
            if (e % 2 == 1) { /* anticommuting: P12 = -i O1 O2 = i^{e-1} P3 = +-P3 */
                const double s12 = (e == 1) ? 1.0 : -1.0;
                int pm;
                for (pm = 0; pm < 2; ++pm) {
                    hyq__cu_buf wb = {NULL, 0, 0, 0};
                    const double sgn = pm == 0 ? 1.0 : -1.0;
                    w_pauli_ops(&wb, ax, az, f->N);
                    w_rot(&wb, x3, z3, sgn * 0.5 * HYQ__CU_PI * s12);
                    if ((rc = fg_add_w(f, &wb, w * sa * 0.5 * sgn)) < 0) return rc;
                }
            } else { /* commuting distinct: O3 = O1 O2 = i^e P3 = +-P3 */
                const double s3 = (e == 0) ? 1.0 : -1.0;
                int ia, ib;
                for (ia = 0; ia < 2; ++ia)
                    for (ib = 0; ib < 2; ++ib) {
                        const double a = ia ? -1.0 : 1.0, bb = ib ? -1.0 : 1.0;
                        hyq__cu_buf wb = {NULL, 0, 0, 0};
                        w_rot(&wb, x3, z3, s3 * a * bb * 0.5 * HYQ__CU_PI); /* time order: R(O3), R(O2), R(O1) */
                        w_rot(&wb, bx, bz, -bb * 0.5 * HYQ__CU_PI);
                        w_rot(&wb, ax, az, -a * 0.5 * HYQ__CU_PI);
                        if ((rc = fg_add_w(f, &wb, w * sa * 0.5 * a * bb)) < 0) return rc;
                    }
                f->dcoef[fg_pauli_idx(f, 0, x3, z3)] += w * sa * s3;
            }
        }
    }
    for (n = 0; n < f->k; ++n) { /* diagonal D_n states */
        size_t t, idx;
        fg_state *s;
        f->dsidx[n] = SIZE_MAX;
        if (!(f->lam_alloc[n] > 0.0)) continue;
        for (t = 0; t < f->nP[0]; ++t) if (f->dcoef[t] != 0.0) break;
        if (t == f->nP[0]) continue;
        if (!(s = fg_new_state(f, 0, 2, n, 0, 0, &idx))) return HYQ_E_MEMORY;
        s->stratum = (int32_t)n;
        f->dsidx[n] = idx;
        for (t = 0; t < f->nP[0]; ++t) if (f->dcoef[t] != 0.0 && (rc = fg_mark(f, &f->st[idx], t)) < 0) return rc;
    }
    return HYQ_OK;
}

/* deterministic largest-remainder stratified allocation (H7) */
static void fg_alloc(const double *p, size_t k, uint64_t S, uint64_t *nshots) {
    size_t i, kact = 0;
    uint64_t rem, used = 0;
    double *fr = (double *)calloc(k ? k : 1, sizeof(double));
    for (i = 0; i < k; ++i) { nshots[i] = 0; if (p[i] > 0.0) ++kact; }
    if (!kact || !fr) { free(fr); return; }
    if (S < kact) S = kact;
    rem = S - kact;
    for (i = 0; i < k; ++i) {
        double x, fl;
        if (!(p[i] > 0.0)) continue;
        x = (double)rem * p[i]; fl = floor(x);
        nshots[i] = 1 + (uint64_t)fl; used += (uint64_t)fl; fr[i] = x - fl;
    }
    while (used < rem) {
        size_t b = SIZE_MAX;
        for (i = 0; i < k; ++i) if (p[i] > 0.0 && (b == SIZE_MAX || fr[i] > fr[b])) b = i;
        if (b == SIZE_MAX) break;
        nshots[b]++; fr[b] = -1.0; used++;
    }
    free(fr);
}

/* Per-step shot allocation (HEISENBERG strata) and item layout. copysamples >= 1: SM.6 importance draws keyed
   (seed, step, stream tag 0x534d36, draw) (Trap #8; step 0 is the single-evaluation stream of hyq_forge_eval_energy,
   hyq_forge_vqe_new re-draws at every request counter). H7: a stratum with 0 shots gets no item. */
static int fg_draw_active(const fg_plan *f) {
    return f->o.picture == HYQ_FORGE_PICTURE_HEISENBERG && f->o.shots_per_group > 0 && f->o.copysamples > 0;
}
static void fg_draw(fg_plan *f, uint64_t step) {
    const hyq_forge_options *o = &f->o;
    const size_t k = f->k;
    uint64_t *ns = f->nsdraw;
    size_t n, i;
    for (n = 0; n < k; ++n) { f->omega[n] = 1.0; ns[n] = 0; }
    if (o->shots_per_group > 0 && o->copysamples == 0) fg_alloc(f->lam_alloc, k, o->shots_per_group, ns);
    else if (o->shots_per_group > 0) {
        const uint64_t base = step == 0 ? hyq__cu_mix(o->seed) : hyq__cu_mix(hyq__cu_mix(o->seed) ^ hyq__cu_mix(step));
        uint64_t D = o->shots_per_group / o->copysamples, d;
        if (D == 0) D = 1;
        for (d = 0; d < D; ++d) {
            const double u = (double)(hyq__cu_mix(hyq__cu_mix(base ^ 0x534d36ULL) ^ d) >> 11) * (1.0 / 9007199254740992.0);
            double acc = 0.0;
            size_t pick = k;
            for (n = 0; n < k; ++n) { if (!(f->lam_alloc[n] > 0.0)) continue; acc += f->lam_alloc[n]; pick = n; if (u < acc) break; }
            if (pick < k) ns[pick]++;
        }
        for (n = 0; n < k; ++n) {
            f->omega[n] = f->lam_alloc[n] > 0.0 ? ((double)ns[n] / (double)D) / f->lam_alloc[n] : 0.0;
            ns[n] = hyq__cu_mul64(ns[n], o->copysamples);
        }
    }
    f->nitems = 0;
    for (i = 0; i < f->ns; ++i) {
        fg_state *s = &f->st[i];
        if (o->picture == HYQ_FORGE_PICTURE_HEISENBERG) s->shots = o->shots_per_group == 0 ? 0 : ns[s->stratum];
        else s->shots = o->shots_per_group;
        s->item0 = f->nitems;
        if (o->shots_per_group > 0 && s->shots == 0) { s->nit = 0; continue; } /* H7: no item */
        if (s->kind == 3) s->nit = 1;
        else { s->ms.shots = s->shots; s->nit = s->ms.C; }
        f->nitems += s->nit;
    }
}

static int fg_init(fg_plan *f, const hyq_circuit *UA, const hyq_circuit *UB, const double *thB_given, const uint64_t *bA, const uint64_t *bB,
                   size_t k, const hyq_observable *H, const hyq_forge_options *o) {
    int32_t N;
    size_t j, n, m, i;
    int rc = HYQ_E_MEMORY;
    (void)thB_given;
    memset(f, 0, sizeof(*f));
    f->o = *o;
    if (!UA || !bA || !H || k < 1 || k > HYQ_CUT_MAX_SCHMIDT_K || !H->terms || H->nterms == 0) return HYQ_E_ARG;
    if (o->picture == HYQ_FORGE_PICTURE_SCHRODINGER && o->copysamples > 0) return HYQ_E_UNSUPPORTED; /* SM.6 draws: HEISENBERG only */
    N = UA->nqubits;
    if (N < 1 || N > 31) return HYQ_E_ARG;
    if ((rc = hyq_owned_circuit_new(UA, &f->UAo)) < 0) return rc;
    rc = HYQ_E_MEMORY;
    f->N = N; f->k = k; f->UA = hyq_owned_circuit_get(f->UAo); f->npA = f->UA->nparams;
    if (o->picture == HYQ_FORGE_PICTURE_HEISENBERG && (o->spin_symmetric != 1 || UB || bB)) { fg_free(f); return HYQ_E_ARG; }
    if (o->spin_symmetric == 1 && (UB || bB)) { fg_free(f); return HYQ_E_ARG; } /* H3 */
    if (UB) {
        if ((rc = hyq_owned_circuit_new(UB, &f->UBo)) < 0) { fg_free(f); return rc; }
        rc = HYQ_E_MEMORY;
        f->UB = hyq_owned_circuit_get(f->UBo);
        if (f->UB->nqubits != N) { fg_free(f); return HYQ_E_ARG; }
    } else f->UB = f->UA;
    f->npB = f->UB->nparams;
    f->sym = o->spin_symmetric == 1;
    f->pb = f->sym ? 0 : 1;
    f->skip = o->skip_pauli_symmetries;
    f->real = circuit_real(f->UA) && circuit_real(f->UB);
    if (o->picture == HYQ_FORGE_PICTURE_HEISENBERG && !circuit_real(f->UA)) { fg_free(f); return HYQ_E_ARG; }
    f->bA = (uint64_t *)calloc(k, sizeof(uint64_t)); f->bB = (uint64_t *)calloc(k, sizeof(uint64_t));
    if (!f->bA || !f->bB) { fg_free(f); return HYQ_E_MEMORY; }
    for (n = 0; n < k; ++n) {
        f->bA[n] = bA[n]; f->bB[n] = bB ? bB[n] : bA[n];
        if ((f->bA[n] | f->bB[n]) & ~hyq__cu_mask(N)) { fg_free(f); return HYQ_E_ARG; }
        for (m = 0; m < n; ++m) if (f->bA[m] == f->bA[n] || f->bB[m] == f->bB[n]) { fg_free(f); return HYQ_E_ARG; } /* H8 */
    }
    for (j = 0; j < H->nterms; ++j)
        if (((H->terms[j].x | H->terms[j].z) & ~hyq__cu_mask(2 * N)) || !isfinite(H->terms[j].coeff)) { fg_free(f); return HYQ_E_ARG; }
    if (o->lambda_mode == HYQ_FORGE_LAMBDA_FIXED) {
        double s2 = 0.0;
        for (n = 0; n < k; ++n) { if (!isfinite(o->fixed_lambdas[n])) { fg_free(f); return HYQ_E_ARG; } s2 += o->fixed_lambdas[n] * o->fixed_lambdas[n]; }
        if (!(s2 > 0.0)) { fg_free(f); return HYQ_E_ARG; }
    }
    f->M = H->nterms;
    f->w = (double *)calloc(f->M, sizeof(double));
    f->tax = (uint64_t *)calloc(f->M, sizeof(uint64_t)); f->taz = (uint64_t *)calloc(f->M, sizeof(uint64_t));
    f->tbx = (uint64_t *)calloc(f->M, sizeof(uint64_t)); f->tbz = (uint64_t *)calloc(f->M, sizeof(uint64_t));
    f->ia = (size_t *)calloc(f->M, sizeof(size_t)); f->ib = (size_t *)calloc(f->M, sizeof(size_t));
    for (i = 0; i < 2; ++i) { f->Px[i] = (uint64_t *)calloc(3 * f->M + 2, sizeof(uint64_t)); f->Pz[i] = (uint64_t *)calloc(3 * f->M + 2, sizeof(uint64_t)); }
    f->sidx = (size_t *)malloc(2 * k * k * 4 * sizeof(size_t));
    f->poff = (size_t *)malloc((2 * k * k * 2 + 1) * sizeof(size_t));
    f->lam_alloc = (double *)calloc(k, sizeof(double));
    if (!f->w || !f->tax || !f->taz || !f->tbx || !f->tbz || !f->ia || !f->ib || !f->Px[0] || !f->Pz[0] || !f->Px[1] || !f->Pz[1] ||
        !f->sidx || !f->poff || !f->lam_alloc) { fg_free(f); return HYQ_E_MEMORY; }
    for (i = 0; i < 2 * k * k * 4; ++i) f->sidx[i] = SIZE_MAX;
    for (i = 0; i < 2 * k * k * 2; ++i) f->poff[i] = SIZE_MAX;
    f->poff[2 * k * k * 2] = 0;
    for (j = 0; j < f->M; ++j) {
        const uint64_t lo = hyq__cu_mask(N);
        f->w[j] = H->terms[j].coeff;
        f->tax[j] = H->terms[j].x & lo; f->taz[j] = H->terms[j].z & lo;
        f->tbx[j] = (H->terms[j].x >> N) & lo; f->tbz[j] = (H->terms[j].z >> N) & lo;
    }
    /* allocation weights (Heisenberg strata) */
    {
        double s2 = 0.0;
        for (n = 0; n < k; ++n) {
            const double l = o->lambda_mode == HYQ_FORGE_LAMBDA_FIXED ? o->fixed_lambdas[n] : 1.0;
            f->lam_alloc[n] = l * l; s2 += l * l;
        }
        for (n = 0; n < k; ++n) f->lam_alloc[n] /= s2;
    }
    if (o->picture == HYQ_FORGE_PICTURE_HEISENBERG) {
        if ((rc = hyq_prim_adjoint_new(f->UA, &f->UAdag)) < 0 || (rc = fg_build_heisenberg(f)) < 0) { fg_free(f); return rc; }
    } else {
        for (j = 0; j < f->M; ++j) { f->ia[j] = fg_pauli_idx(f, 0, f->tax[j], f->taz[j]); f->ib[j] = fg_pauli_idx(f, f->pb, f->tbx[j], f->tbz[j]); }
        if (o->prep_kind == HYQ_FORGE_PREP_PRODUCT)
            for (n = 0; n < k; ++n) for (m = n + 1; m < k; ++m) {
                if (hyq__cu_popc(f->bA[n] ^ f->bA[m]) > o->max_product_hamming || hyq__cu_popc(f->bB[n] ^ f->bB[m]) > o->max_product_hamming) { fg_free(f); return HYQ_E_BUDGET; }
            }
        for (j = 0; j < f->M; ++j)
            for (n = 0; n < k; ++n)
                for (m = n; m < k; ++m) {
                    if (!fg_term_needed(f, j, n, m)) continue;
                    if ((rc = fg_require_amp(f, 0, n, m, f->ia[j])) < 0 || (rc = fg_require_amp(f, f->pb, n, m, f->ib[j])) < 0) { fg_free(f); return rc; }
                }
    }
    /* circuits & measurement sets for every state (every stratum: copysamples re-draws per step, fg_draw) */
    f->omega = (double *)calloc(k, sizeof(double)); f->nsdraw = (uint64_t *)calloc(k, sizeof(uint64_t));
    if (!f->omega || !f->nsdraw) { fg_free(f); return HYQ_E_MEMORY; }
    for (i = 0; i < f->ns; ++i) {
        fg_state *s = &f->st[i];
        const hyq_circuit *U = s->phys ? f->UB : f->UA;
        const uint64_t *b = fg_bits(f, s->phys);
        if (s->kind == 0) rc = hyq_forge_prep_phi_circuit_new(N, b[s->k0], b[s->k1], (int32_t)s->k2, U, &s->circ);
        else if (s->kind == 1) rc = product_circuit(N, s->k0, s->k1, s->k2, U, &s->circ);
        else if (s->kind == 2) rc = hyq_forge_prep_phi_circuit_new(N, f->bA[s->k0], f->bA[s->k0], 0, U, &s->circ);
        else rc = HYQ_OK;
        if (rc < 0) { fg_free(f); return rc; }
        if (s->kind == 3) {
            s->row = (double *)calloc(k, sizeof(double));
            if (!s->row) { fg_free(f); return HYQ_E_MEMORY; }
        } else {
            if ((rc = hyq__cu_mset_init(&s->ms, N, s->px, s->pz, s->np, o->group_commuting, o->shots_per_group, o->fold)) < 0) { fg_free(f); return rc; }
            s->mean = (double *)calloc(s->np + 1, sizeof(double)); s->g = (double *)calloc(s->np + 1, sizeof(double));
            if (o->shots_per_group > 0) s->cov = (double *)calloc((s->np + 1) * (s->np + 1), sizeof(double));
            if (!s->mean || !s->g || (o->shots_per_group > 0 && !s->cov)) { fg_free(f); return HYQ_E_MEMORY; }
        }
    }
    fg_draw(f, 0);
    return HYQ_OK;
}

/* =============================================================== build / decode */
static void fg_fill(const fg_plan *f, hyq_item *items, const double *thA, const double *thB) {
    size_t i;
    for (i = 0; i < f->ns; ++i) {
        const fg_state *s = &f->st[i];
        const double *th = s->phys ? thB : thA;
        if (s->nit == 0) continue;
        if (s->kind == 3) {
            hyq_item *it = &items[s->item0];
            memset(it, 0, sizeof(*it));
            it->circuit = hyq_owned_circuit_get(s->circ); it->theta = th; it->tail = NULL;
            it->kind = s->shots ? HYQ_COUNTS : HYQ_EXACT_STATE; it->fold = f->o.fold; it->shots = s->shots;
        } else hyq__cu_mset_fill(&s->ms, items + s->item0, hyq_owned_circuit_get(s->circ), th);
    }
}

static int fg_read(fg_plan *f, const hyq_result *res, uint32_t *flags) {
    size_t i, m;
    int rc;
    for (i = 0; i < f->ns; ++i) {
        fg_state *s = &f->st[i];
        if (s->kind == 3) {
            const hyq_result *r;
            if (s->nit == 0) continue;
            r = &res[s->item0];
            if (r->status < 0) return r->status;
            if (flags) *flags |= r->flags;
            if (s->shots == 0) {
                if (!r->state) return HYQ_E_NUMERIC;
                for (m = 0; m < f->k; ++m) {
                    const double re = r->state[2 * f->bA[m]], im = r->state[2 * f->bA[m] + 1];
                    if (!isfinite(re) || !isfinite(im)) return HYQ_E_NUMERIC;
                    s->row[m] = re * re + im * im;
                }
            } else {
                uint64_t tot = 0;
                size_t q;
                if (r->nkeys && (!r->keys || !r->counts)) return HYQ_E_NUMERIC;
                for (q = 0; q < r->nkeys; ++q) {
                    if ((r->keys[q] & ~hyq__cu_mask(f->N)) || (q > 0 && r->keys[q] <= r->keys[q - 1])) return HYQ_E_NUMERIC;
                    tot = hyq__cu_add64(tot, r->counts[q]);
                }
                if (tot != s->shots) return HYQ_E_NUMERIC;
                for (m = 0; m < f->k; ++m) {
                    s->row[m] = 0.0;
                    for (q = 0; q < r->nkeys; ++q) if (r->keys[q] == f->bA[m]) { s->row[m] = (double)r->counts[q] / (double)s->shots; break; }
                }
            }
            continue;
        }
        if (!s->mean || (s->nit == 0 && s->ms.C > 0)) continue; /* H7: a stratum drawn 0 shots this step has no item */
        if ((rc = hyq__cu_mset_read(&s->ms, s->nit ? res + s->item0 : NULL, s->mean, s->cov, flags)) < 0) return rc;
    }
    return HYQ_OK;
}

/* Re(h) (k x k row-major, symmetric) */
static void fg_hmatrix(fg_plan *f, double *h) {
    const size_t k = f->k;
    size_t n, m, j, i;
    memset(h, 0, k * k * sizeof(double));
    if (f->o.picture == HYQ_FORGE_PICTURE_HEISENBERG) {
        for (i = 0; i < f->ns; ++i) {
            const fg_state *s = &f->st[i];
            if (s->kind == 3 && s->nit) for (m = 0; m < k; ++m) h[(size_t)s->stratum * k + m] += s->coef * f->omega[s->stratum] * s->row[m];
            if (s->kind == 2 && s->nit) {
                size_t t;
                for (t = 0; t < f->nP[0]; ++t) if (f->dcoef[t] != 0.0 && s->map[t] != SIZE_MAX)
                    h[(size_t)s->stratum * k + (size_t)s->stratum] += f->omega[s->stratum] * f->dcoef[t] * s->mean[s->map[t]];
            }
        }
        for (n = 0; n < k; ++n) h[n * k + n] += f->hconst;
        for (n = 0; n < k; ++n) for (m = n + 1; m < k; ++m) { const double a = 0.5 * (h[n * k + m] + h[m * k + n]); h[n * k + m] = h[m * k + n] = a; }
        return;
    }
    for (n = 0; n < k; ++n)
        for (m = n; m < k; ++m) {
            double acc = 0.0;
            for (j = 0; j < f->M; ++j) {
                double ar, ai, br, bi;
                if (!fg_term_needed(f, j, n, m)) continue;
                fg_amp(f, 0, n, m, f->ia[j], &ar, &ai);
                fg_amp(f, f->pb, n, m, f->ib[j], &br, &bi);
                acc += f->w[j] * (ar * br - ai * bi);
            }
            h[n * k + m] = h[m * k + n] = acc;
        }
}

static double fg_variance(fg_plan *f, const double *lam) {
    const size_t k = f->k;
    size_t i, n, m, j, a, b;
    double v = 0.0;
    if (f->o.shots_per_group == 0) return 0.0;
    for (i = 0; i < f->ns; ++i) if (f->st[i].g) memset(f->st[i].g, 0, (f->st[i].np + 1) * sizeof(double));
    if (f->o.picture == HYQ_FORGE_PICTURE_HEISENBERG) {
        for (i = 0; i < f->ns; ++i) {
            fg_state *s = &f->st[i];
            const size_t sn = (size_t)(s->stratum >= 0 ? s->stratum : 0);
            if (!s->nit) continue;
            if (s->kind == 3) {
                double mu = 0.0, m2 = 0.0;
                for (m = 0; m < k; ++m) { const double val = s->coef * f->omega[sn] * lam[sn] * lam[m]; mu += s->row[m] * val; m2 += s->row[m] * val * val; }
                if (s->shots > 1) v += (m2 - mu * mu) / (double)(s->shots - 1);
            } else if (s->kind == 2) {
                size_t t;
                for (t = 0; t < f->nP[0]; ++t) if (f->dcoef[t] != 0.0 && s->map[t] != SIZE_MAX) s->g[s->map[t]] += lam[sn] * lam[sn] * f->omega[sn] * f->dcoef[t];
            }
        }
    } else {
        for (j = 0; j < f->M; ++j)
            for (n = 0; n < k; ++n)
                for (m = n; m < k; ++m) {
                    double ar, ai, br, bi;
                    const double c = f->w[j] * (n == m ? lam[n] * lam[n] : 2.0 * lam[n] * lam[m]);
                    if (c == 0.0 || !fg_term_needed(f, j, n, m)) continue;
                    fg_amp(f, 0, n, m, f->ia[j], &ar, &ai);
                    fg_amp(f, f->pb, n, m, f->ib[j], &br, &bi);
                    fg_amp_grad(f, 0, n, m, f->ia[j], c * br, -c * bi);
                    fg_amp_grad(f, f->pb, n, m, f->ib[j], c * ar, -c * ai);
                }
    }
    for (i = 0; i < f->ns; ++i) {
        const fg_state *s = &f->st[i];
        if (!s->cov || !s->g) continue;
        for (a = 0; a < s->np; ++a) if (s->g[a] != 0.0) for (b = 0; b < s->np; ++b) v += s->g[a] * s->g[b] * s->cov[a * s->np + b];
    }
    return v > 0.0 ? v : 0.0;
}

static double fg_l1_overhead(const fg_plan *f, const double *lam) {
    size_t n, m;
    double s = 0.0, l1 = 0.0;
    for (n = 0; n < f->k; ++n) { s += lam[n] * lam[n]; l1 += fabs(lam[n]); }
    if (f->o.picture == HYQ_FORGE_PICTURE_HEISENBERG) return l1 * l1;
    for (n = 0; n < f->k; ++n)
        for (m = n + 1; m < f->k; ++m) {
            double L;
            if (f->o.prep_kind == HYQ_FORGE_PREP_PRODUCT) L = ldexp(1.0, hyq__cu_popc(f->bA[n] ^ f->bA[m]) + hyq__cu_popc(f->bB[n] ^ f->bB[m]) - 1);
            else L = (f->skip && f->real) ? 1.0 : 2.0;
            s += 2.0 * fabs(lam[n] * lam[m]) * L;
        }
    return s;
}

/* from a decoded plan: h -> lambda -> E (+ variance, overhead) */
static int fg_finish(fg_plan *f, double *h, double *lam, hyq_forge_eval_result *out) {
    const size_t k = f->k;
    size_t n, m;
    double E = 0.0, l1 = 0.0;
    int rc;
    fg_hmatrix(f, h);
    for (n = 0; n < k * k; ++n) if (!isfinite(h[n])) return HYQ_E_NUMERIC;
    if (f->o.lambda_mode == HYQ_FORGE_LAMBDA_JACOBI) {
        if ((rc = hyq_forge_solve_lambdas_jacobi(k, h, &E, lam)) < 0) return rc;
    } else {
        double s2 = 0.0;
        for (n = 0; n < k; ++n) s2 += f->o.fixed_lambdas[n] * f->o.fixed_lambdas[n];
        for (n = 0; n < k; ++n) lam[n] = f->o.fixed_lambdas[n] / sqrt(s2);
    }
    E = 0.0;
    for (n = 0; n < k; ++n) for (m = 0; m < k; ++m) E += lam[n] * lam[m] * h[n * k + m];
    if (!isfinite(E)) return HYQ_E_NUMERIC;
    for (n = 0; n < k; ++n) l1 += fabs(lam[n]);
    out->energy = E;
    out->energy_var = fg_variance(f, lam);
    out->lambda_l1_norm = l1;
    out->sampling_l1_overhead = fg_l1_overhead(f, lam);
    out->unique_subcircuits = 0;
    for (n = 0; n < f->ns; ++n) if (f->st[n].nit > 0) out->unique_subcircuits++;
    if (f->o.shots_per_group > 0 && f->o.lambda_mode == HYQ_FORGE_LAMBDA_JACOBI && k > 1) out->flags |= HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS;
    return HYQ_OK;
}

static int fg_thetas(const fg_plan *f, const double *thA, const double *thB, const double **tb) {
    int32_t i = 0;
    int rc;
    if (f->npA > 0 && !thA) return HYQ_E_ARG;
    *tb = thB ? thB : (f->UBo ? NULL : thA);
    if (f->sym) *tb = thA;
    if (f->npB > 0 && !*tb) return HYQ_E_ARG;
    (void)i;
    if ((rc = hyq__cu_angles_ok(f->UA, thA)) < 0) return rc; /* Trap #48: bound angles too (2 * 9e307 -> +Inf) */
    return hyq__cu_angles_ok(f->UB, *tb);
}

int hyq_forge_eval_energy(const hyq_circuit *UA, const hyq_circuit *UB, const double *thA, const double *thB,
                          const uint64_t *bA, const uint64_t *bB, size_t k, const hyq_observable *H,
                          hyq_backend *backend, const hyq_forge_options *opts, hyq_forge_eval_result *out,
                          double *lambdas_out, double *h_out) {
    hyq_forge_options d;
    const hyq_forge_options *o = opts;
    fg_plan f;
    hyq_item *items = NULL;
    hyq_request req;
    const hyq_reply *rep = NULL;
    const double *tb = NULL;
    double *h = NULL, *lam = NULL;
    char err[400];
    int rc;
    if (!out) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    if (!o) { hyq_forge_options_init(&d); o = &d; }
    if (!forge_opts_ok(o) || !hyq__cu_backend_ok(backend)) return HYQ_E_ARG;
    if (o->spin_symmetric == 1 && thB) return HYQ_E_ARG;
    if ((rc = fg_init(&f, UA, UB, thB, bA, bB, k, H, o)) < 0) return rc;
    if ((rc = fg_thetas(&f, thA, thB, &tb)) < 0) { fg_free(&f); return rc; }
    items = (hyq_item *)calloc(f.nitems ? f.nitems : 1, sizeof(hyq_item));
    h = (double *)calloc(k * k, sizeof(double)); lam = (double *)calloc(k, sizeof(double));
    if (!items || !h || !lam) { rc = HYQ_E_MEMORY; goto done; }
    fg_fill(&f, items, thA, tb);
    req.id = hyq__cu_req_id(o->seed, 0); req.nitems = f.nitems; req.items = items;
    if (f.nitems) {
        if ((rc = hyq__cu_run(backend, &req, &rep, err, sizeof(err))) < 0) goto done;
        out->cost = rep->cost;
        if ((rc = fg_read(&f, rep->results, &out->flags)) < 0) goto done;
    } else if ((rc = fg_read(&f, NULL, &out->flags)) < 0) goto done;
    if ((rc = fg_finish(&f, h, lam, out)) < 0) goto done;
    if (lambdas_out) memcpy(lambdas_out, lam, k * sizeof(double));
    if (h_out) memcpy(h_out, h, k * k * sizeof(double));
done:
    if (rc < 0) { hyq_cost c = out->cost; uint32_t fl = out->flags; memset(out, 0, sizeof(*out)); out->cost = c; out->flags = fl; }
    free(items); free(h); free(lam);
    fg_free(&f);
    return rc;
}

/* =============================================================== forging VQE */
enum { FV_OPT, FV_FINAL, FV_DONE, FV_FAILED };

typedef struct {
    hyq_alg base;
    fg_plan f;
    hyq_forge_options o;
    double *fixed;
    hyq_opt *opt;
    int32_t np, npA;
    int split;                  /* theta = [theta_A, theta_B] */
    int phase, awaiting, status, opt_done, batch_ok, has_best;
    char err[256];
    double *pts, *E, *V, *H, *L, *th_best, *h_best, *l_best, *vals;
    size_t npts, ptcap, icap;
    hyq_item *items;
    hyq_request req;
    uint64_t counter;
    double e_best, v_best;
    uint32_t flags;
    hyq_report rep;
} fvqe_t;

static int fv_fail(fvqe_t *s, int rc, const char *m) {
    s->phase = FV_FAILED; s->status = rc < 0 ? rc : HYQ_E_ARG; s->awaiting = 0;
    snprintf(s->err, sizeof(s->err), "%s", m);
    return s->status;
}

static int fv_ensure(fvqe_t *s, size_t npts) {
    const size_t k = s->f.k;
    if (npts > s->ptcap) {
        double *a;
        if (!(a = (double *)realloc(s->pts, npts * ((size_t)s->np + 1) * sizeof(double)))) return HYQ_E_MEMORY;
        s->pts = a;
        if (!(a = (double *)realloc(s->E, npts * sizeof(double)))) return HYQ_E_MEMORY;
        s->E = a;
        if (!(a = (double *)realloc(s->V, npts * sizeof(double)))) return HYQ_E_MEMORY;
        s->V = a;
        if (!(a = (double *)realloc(s->H, npts * k * k * sizeof(double)))) return HYQ_E_MEMORY;
        s->H = a;
        if (!(a = (double *)realloc(s->L, npts * k * sizeof(double)))) return HYQ_E_MEMORY;
        s->L = a;
        s->ptcap = npts;
    }
    if (npts * s->f.nitems > s->icap) {
        hyq_item *it = (hyq_item *)realloc(s->items, (npts * s->f.nitems + 1) * sizeof(hyq_item));
        if (!it) return HYQ_E_MEMORY;
        s->items = it; s->icap = npts * s->f.nitems;
    }
    return HYQ_OK;
}

static const double *fv_thB(const fvqe_t *s, const double *th) { return s->split ? th + s->npA : th; }

/* re-draw the step's strata (copysamples), size the buffers, check every point's bound angles (Trap #48), fill */
static int fv_build(fvqe_t *s, size_t npts) {
    size_t p;
    int rc;
    if (fg_draw_active(&s->f)) fg_draw(&s->f, s->counter + 1);
    if ((rc = fv_ensure(s, npts)) < 0) return rc;
    for (p = 0; p < npts; ++p) {
        const double *th = s->pts + p * (size_t)s->np;
        if ((rc = hyq__cu_angles_ok(s->f.UA, th)) < 0 || (rc = hyq__cu_angles_ok(s->f.UB, fv_thB(s, th))) < 0) return rc;
    }
    for (p = 0; p < npts; ++p) {
        const double *th = s->pts + p * (size_t)s->np;
        fg_fill(&s->f, s->items + p * s->f.nitems, th, fv_thB(s, th));
    }
    s->req.id = hyq__cu_req_id(s->o.seed, ++s->counter); s->req.nitems = npts * s->f.nitems; s->req.items = s->items;
    s->awaiting = 1;
    return HYQ_OK;
}

static int fv_next(void *self, const hyq_request **out) {
    fvqe_t *s = (fvqe_t *)self;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    for (;;) {
        if (s->phase == FV_FAILED) return s->status;
        if (s->phase == FV_DONE) return HYQ_DONE;
        if (s->awaiting) { *out = &s->req; return HYQ_NEED_DATA; }
        {
            size_t npts = 0, i, p;
            const double *pts = NULL;
            int rc = s->opt->ask(s->opt->self, &npts, &pts);
            if (rc < 0) return fv_fail(s, rc, "hyq_forge_vqe: optimizer ask failed");
            if (rc == HYQ_DONE || npts == 0) {
                double v = 0.0;
                s->opt_done = 1;
                if ((rc = s->opt->best(s->opt->self, s->th_best, &v)) < 0) return fv_fail(s, rc, "hyq_forge_vqe: optimizer best failed");
                for (i = 0; i < (size_t)s->np; ++i) if (!isfinite(s->th_best[i])) return fv_fail(s, HYQ_E_NUMERIC, "hyq_forge_vqe: non-finite best parameters");
                for (p = 0; s->batch_ok && p < s->npts; ++p)
                    if (s->np == 0 || memcmp(s->pts + p * (size_t)s->np, s->th_best, (size_t)s->np * sizeof(double)) == 0) break;
                if (s->batch_ok && p < s->npts) {
                    s->e_best = s->E[p]; s->v_best = s->V[p]; s->has_best = 1;
                    memcpy(s->h_best, s->H + p * s->f.k * s->f.k, s->f.k * s->f.k * sizeof(double));
                    memcpy(s->l_best, s->L + p * s->f.k, s->f.k * sizeof(double));
                    s->phase = FV_DONE; continue;
                }
                if ((rc = fv_ensure(s, 1)) < 0) return fv_fail(s, rc, "hyq_forge_vqe: out of memory");
                if (s->np) memcpy(s->pts, s->th_best, (size_t)s->np * sizeof(double));
                s->npts = 1; s->phase = FV_FINAL;
                if ((rc = fv_build(s, 1)) < 0)
                    return fv_fail(s, rc, rc == HYQ_E_NUMERIC ? "hyq_forge_vqe: non-finite bound angle at the best point (Trap #48)" : "hyq_forge_vqe: out of memory");
                continue;
            }
            if (!pts) return fv_fail(s, HYQ_E_ARG, "hyq_forge_vqe: optimizer returned NULL points");
            if ((rc = fv_ensure(s, npts)) < 0) return fv_fail(s, rc, "hyq_forge_vqe: out of memory");
            for (i = 0; i < npts * (size_t)s->np; ++i) if (!isfinite(pts[i])) return fv_fail(s, HYQ_E_NUMERIC, "hyq_forge_vqe: optimizer asked a non-finite point");
            if (s->np) memcpy(s->pts, pts, npts * (size_t)s->np * sizeof(double));
            s->npts = npts; s->batch_ok = 0;
            if ((rc = fv_build(s, npts)) < 0)
                return fv_fail(s, rc, rc == HYQ_E_NUMERIC ? "hyq_forge_vqe: optimizer point overflows a bound angle (Trap #48)" : "hyq_forge_vqe: out of memory");
        }
    }
}

static int fv_feed(void *self, const hyq_reply *rep) {
    fvqe_t *s = (fvqe_t *)self;
    const size_t k = s->f.k;
    size_t p, i;
    int rc;
    if (s->phase == FV_FAILED) return s->status;
    if (!s->awaiting) return fv_fail(s, HYQ_E_ARG, "hyq_forge_vqe: feed without an outstanding request");
    if (!hyq__cu_reply_ok(rep, &s->req)) return fv_fail(s, HYQ_E_ARG, "hyq_forge_vqe: reply does not match the outstanding request");
    for (i = 0; i < rep->nitems; ++i) if (rep->results[i].status < 0) return fv_fail(s, rep->results[i].status, "hyq_forge_vqe: backend item failed");
    for (p = 0; p < s->npts; ++p) {
        hyq_forge_eval_result r;
        memset(&r, 0, sizeof(r));
        if ((rc = fg_read(&s->f, rep->results + p * s->f.nitems, &s->flags)) < 0) return fv_fail(s, rc, "hyq_forge_vqe: missing or invalid result");
        if ((rc = fg_finish(&s->f, s->H + p * k * k, s->L + p * k, &r)) < 0) return fv_fail(s, rc, "hyq_forge_vqe: non-finite forged energy");
        s->E[p] = r.energy; s->V[p] = r.energy_var; s->flags |= r.flags;
    }
    s->awaiting = 0;
    if (s->phase == FV_FINAL) {
        s->e_best = s->E[0]; s->v_best = s->V[0]; s->has_best = 1;
        memcpy(s->h_best, s->H, k * k * sizeof(double)); memcpy(s->l_best, s->L, k * sizeof(double));
        s->phase = FV_DONE;
        return HYQ_OK;
    }
    for (p = 0; p < s->npts; ++p)
        if (!s->has_best || s->E[p] < s->e_best) {
            s->e_best = s->E[p]; s->v_best = s->V[p]; s->has_best = 1;
            if (s->np) memcpy(s->th_best, s->pts + p * (size_t)s->np, (size_t)s->np * sizeof(double));
            memcpy(s->h_best, s->H + p * k * k, k * k * sizeof(double)); memcpy(s->l_best, s->L + p * k, k * sizeof(double));
        }
    if ((rc = s->opt->tell(s->opt->self, s->E, s->o.shots_per_group ? s->V : NULL)) < 0) return fv_fail(s, rc, "hyq_forge_vqe: optimizer tell failed");
    s->batch_ok = 1;
    return HYQ_OK;
}

static int fv_report(void *self, hyq_report *out) {
    fvqe_t *s = (fvqe_t *)self;
    const size_t k = s->f.k;
    if (!out) return HYQ_E_ARG;
    if (s->phase == FV_FAILED) return s->status;
    s->vals[0] = s->has_best ? s->e_best : NAN;
    memcpy(s->vals + 1, s->l_best, k * sizeof(double));
    if (s->np) memcpy(s->vals + 1 + k, s->th_best, (size_t)s->np * sizeof(double));
    memset(&s->rep, 0, sizeof(s->rep));
    s->rep.nvalues = 1 + k + (size_t)s->np; s->rep.values = s->vals;
    s->rep.error = sqrt(s->v_best > 0.0 ? s->v_best : 0.0);
    s->rep.problem_size = 2 * s->f.N >= 64 ? UINT64_MAX : 1ULL << (2 * s->f.N);
    s->rep.quantum_size = 1ULL << s->f.N;
    s->rep.converged = s->opt_done && s->phase == FV_DONE;
    s->rep.flags = s->flags;
    *out = s->rep;
    return HYQ_OK;
}

static const char *fv_error(void *self) { return ((fvqe_t *)self)->err; }
static void fv_destroy(void *self) {
    fvqe_t *s = (fvqe_t *)self;
    if (!s) return;
    fg_free(&s->f);
    free(s->fixed); free(s->pts); free(s->E); free(s->V); free(s->H); free(s->L); free(s->th_best); free(s->h_best); free(s->l_best);
    free(s->vals); free(s->items);
    free(s);
}

hyq_alg *hyq_forge_vqe_new(const hyq_circuit *UA, const hyq_circuit *UB, const uint64_t *bA, const uint64_t *bB, size_t k,
                           const hyq_observable *H, hyq_opt *opt, const hyq_forge_options *opts) {
    fvqe_t *s;
    hyq_forge_options d;
    if (!opt || opt->abi != HYQ_ABI || !opt->ask || !opt->tell || !opt->best || !opt->error) return NULL;
    if (!opts) { hyq_forge_options_init(&d); opts = &d; }
    if (!forge_opts_ok(opts)) return NULL;
    s = (fvqe_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->o = *opts;
    if (opts->lambda_mode == HYQ_FORGE_LAMBDA_FIXED && k >= 1 && k <= HYQ_CUT_MAX_SCHMIDT_K) {
        if (!(s->fixed = (double *)calloc(k, sizeof(double)))) { free(s); return NULL; }
        memcpy(s->fixed, opts->fixed_lambdas, k * sizeof(double));
        s->o.fixed_lambdas = s->fixed;
    }
    if (fg_init(&s->f, UA, UB, NULL, bA, bB, k, H, &s->o) < 0) { fv_destroy(s); return NULL; }
    s->f.o.fixed_lambdas = s->o.fixed_lambdas;
    s->npA = s->f.npA;
    s->split = !s->f.sym;
    s->np = s->npA + (s->split ? s->f.npB : 0);
    s->opt = opt;
    s->th_best = (double *)calloc((size_t)s->np + 1, sizeof(double)); s->h_best = (double *)calloc(k * k, sizeof(double));
    s->l_best = (double *)calloc(k, sizeof(double)); s->vals = (double *)calloc(1 + k + (size_t)s->np, sizeof(double));
    if (!s->th_best || !s->h_best || !s->l_best || !s->vals) { fv_destroy(s); return NULL; }
    s->phase = FV_OPT;
    s->base.abi = HYQ_ABI; s->base.self = s; s->base.next = fv_next; s->base.feed = fv_feed; s->base.report = fv_report;
    s->base.error = fv_error; s->base.destroy = fv_destroy;
    return &s->base;
}

int hyq_forge_vqe_lambdas(const hyq_alg *alg, size_t *k_out, const double **lam_out, const double **h_out) {
    const fvqe_t *s;
    if (!alg || !alg->self || alg->next != fv_next || !k_out) return HYQ_E_ARG;
    s = (const fvqe_t *)alg->self;
    *k_out = s->f.k;
    if (lam_out) *lam_out = s->l_best;
    if (h_out) *h_out = s->h_best;
    return HYQ_OK;
}
