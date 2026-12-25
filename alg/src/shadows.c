/* alg/src/shadows.c - hyq/shadows.h: local-Clifford classical shadows (random Pauli measurement bases).

   Data: per basis setting s a CSR histogram row (strictly ascending keys, counts summing to reps) plus the basis row
   bases[s * n .. s * n + n - 1] and its prepacked masks bx[s] (X or Y on q) and bz[s] (Y or Z on q).

   Estimators
   - Path (a), bare bitstrings: one shot b of setting s estimates P = (x, z) by prod_{q in supp P} 3 [basis_q == P_q]
     m_q(b_q), m_q = (-1)^b or its local readout inverse; a setting averages its reps shots. Observables are summed
     per snapshot first (O_s = c_0 + sum_t c_t o_s(P_t)) and only then median-of-means'd over K contiguous blocks.
   - Path (b), factored 2x2 snapshots mu_q = (I + 3 s_q P_q) / 2: Tr(mu_s mu_t) over a mask A is
     5^{n_eq} (-4)^{n_neq} 2^{-n_diff} (same basis & bit / same basis & other bit / other basis), evaluated with
     three popcounts. Purity / Renyi-2 pair strictly distinct settings s < t inside a block; overlap pairs the two
     shadows' block-k settings and omits s == t when the basis draws are shared. Dense reconstruction accumulates
     the 2^m Pauli moments of every shot, then maps Pauli -> matrix one qubit at a time (O(m 4^m)).
   - CPTP projection: Hermitian eigen-decomposition through the real symmetric embedding [[Re, -Im], [Im, Re]]
     (Householder tridiagonalization + implicit QL), Smolin-Gambetta-Smith eigenvalue projection on the doubled
     spectrum (equivalent to the complex one), reassembly.

   Pure C99, no mutable global state. */
#include "hyq/shadows.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SH_PI 3.14159265358979323846
#define SH_TAIL_SALT 0x5AD7A11ULL
#define SH_QL_MAX_ITERS 60

struct hyq_shadow_data {
    int32_t   n;
    uint32_t  flags;
    size_t    S;
    uint64_t  reps;
    uint8_t  *bases;   /* [S n] */
    uint64_t *bx, *bz; /* [S] */
    size_t   *row_ptr; /* [S + 1] */
    uint64_t *keys, *counts;
    size_t    nnz;
};

/* ------------------------------------------------------------------ small helpers */
static uint64_t sh_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static uint64_t sh_h64(uint64_t h, uint64_t v) { return sh_mix(h ^ sh_mix(v)); }
static uint64_t sh_clamp_id(uint64_t h) {
    if (h == 0) return 1;
    if (h > UINT64_MAX - 3) return UINT64_MAX - 3;
    return h;
}
static int sh_popc(uint64_t v) {
    v = v - ((v >> 1) & 0x5555555555555555ULL);
    v = (v & 0x3333333333333333ULL) + ((v >> 2) & 0x3333333333333333ULL);
    v = (v + (v >> 4)) & 0x0f0f0f0f0f0f0f0fULL;
    return (int)((v * 0x0101010101010101ULL) >> 56);
}
static uint64_t sh_lowmask(int32_t n) { return n >= 64 ? ~0ULL : ((1ULL << n) - 1ULL); }
static int sh_cmp_u64(const void *a, const void *b) {
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}
static int sh_cmp_dbl(const void *a, const void *b) {
    const double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

const char *hyq_shadow_status_text(int status) {
    switch (status) {
    case HYQ_OK: return "ok";
    case HYQ_NEED_DATA: return "need data";
    case HYQ_E_ARG: return "invalid argument (range, NULL pointer, basis value, histogram or option check)";
    case HYQ_E_UNSUPPORTED: return "unsupported";
    case HYQ_E_NUMERIC: return "numerical failure (non-finite value, non-positive purity, eigen-solver)";
    case HYQ_E_BACKEND: return "backend reply failed validation";
    case HYQ_E_BUDGET: return "budget exceeded";
    case HYQ_E_MEMORY: return "out of memory";
    case HYQ_E_CALIBRATION: return "calibration error";
    default: return "unknown status";
    }
}

/* ------------------------------------------------------------------ keyed basis sampling */
static uint8_t sh_draw_basis(uint64_t seed, uint64_t s, uint64_t q) {
    uint64_t c = 0, u;
    for (;;) {
        u = sh_mix(sh_h64(sh_h64(sh_h64(seed ^ 0x5D0B5A3E5ULL, s), q), c));
        if (u != UINT64_MAX) break; /* 2^64 - 1 values left: an exact multiple of 3 */
        ++c;
    }
    return (uint8_t)(1u + (unsigned)(u % 3ULL));
}

int hyq_shadow_sample_bases(int32_t nqubits, size_t n_snapshots, uint64_t seed, uint8_t *bases_out) {
    size_t s;
    int32_t q;
    if (nqubits < 1 || nqubits > HYQ_SHADOW_MAX_QUBITS || n_snapshots < 1 || !bases_out) return HYQ_E_ARG;
    if (n_snapshots > SIZE_MAX / (size_t)nqubits) return HYQ_E_ARG;
    for (s = 0; s < n_snapshots; ++s)
        for (q = 0; q < nqubits; ++q) bases_out[s * (size_t)nqubits + (size_t)q] = sh_draw_basis(seed, (uint64_t)s, (uint64_t)q);
    return HYQ_OK;
}

/* ------------------------------------------------------------------ data object */
static int sh_check_bases(int32_t n, size_t S, const uint8_t *bases) {
    size_t i;
    if (!bases) return HYQ_E_ARG;
    for (i = 0; i < S * (size_t)n; ++i)
        if (bases[i] < HYQ_SHADOW_X || bases[i] > HYQ_SHADOW_Z) return HYQ_E_ARG; /* never % 3, never 0 -> Z */
    return HYQ_OK;
}

static void sh_masks(int32_t n, const uint8_t *row, uint64_t *bx, uint64_t *bz) {
    int32_t q;
    *bx = 0; *bz = 0;
    for (q = 0; q < n; ++q) {
        if (row[q] == HYQ_SHADOW_X || row[q] == HYQ_SHADOW_Y) *bx |= 1ULL << q;
        if (row[q] == HYQ_SHADOW_Y || row[q] == HYQ_SHADOW_Z) *bz |= 1ULL << q;
    }
}

void hyq_shadow_data_destroy(hyq_shadow_data *d) {
    if (!d) return;
    free(d->bases); free(d->bx); free(d->bz); free(d->row_ptr); free(d->keys); free(d->counts);
    free(d);
}

/* allocates the setting arrays (row storage left to the caller) */
static int sh_data_new(int32_t n, size_t S, uint64_t reps, const uint8_t *bases, uint32_t flags, hyq_shadow_data **out) {
    hyq_shadow_data *d;
    size_t s;
    int rc;
    if (n < 1 || n > HYQ_SHADOW_MAX_QUBITS || S < 1 || reps < 1) return HYQ_E_ARG;
    if (S > SIZE_MAX / (size_t)n || S > SIZE_MAX / sizeof(uint64_t) - 1 || reps > UINT64_MAX / (uint64_t)S) return HYQ_E_ARG;
    rc = sh_check_bases(n, S, bases);
    if (rc < 0) return rc;
    d = (hyq_shadow_data *)calloc(1, sizeof(*d));
    if (!d) return HYQ_E_MEMORY;
    d->n = n; d->S = S; d->reps = reps; d->flags = flags;
    d->bases = (uint8_t *)malloc(S * (size_t)n);
    d->bx = (uint64_t *)malloc(S * sizeof(uint64_t));
    d->bz = (uint64_t *)malloc(S * sizeof(uint64_t));
    d->row_ptr = (size_t *)calloc(S + 1, sizeof(size_t));
    if (!d->bases || !d->bx || !d->bz || !d->row_ptr) { hyq_shadow_data_destroy(d); return HYQ_E_MEMORY; }
    memcpy(d->bases, bases, S * (size_t)n);
    for (s = 0; s < S; ++s) sh_masks(n, d->bases + s * (size_t)n, &d->bx[s], &d->bz[s]);
    *out = d;
    return HYQ_OK;
}

int hyq_shadow_from_bitstrings(int32_t nqubits, size_t n_snapshots, uint64_t reps, const uint8_t *bases,
                               const uint64_t *bits, uint32_t flags, hyq_shadow_data **out) {
    hyq_shadow_data *d = NULL;
    uint64_t *row = NULL;
    size_t s, r, nnz = 0, cap;
    uint64_t lm;
    int rc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!bits) return HYQ_E_ARG;
    rc = sh_data_new(nqubits, n_snapshots, reps, bases, flags, &d);
    if (rc < 0) return rc;
    if (reps > (uint64_t)(SIZE_MAX / sizeof(uint64_t)) || (size_t)reps > SIZE_MAX / n_snapshots) { hyq_shadow_data_destroy(d); return HYQ_E_ARG; }
    lm = sh_lowmask(nqubits);
    for (s = 0; s < n_snapshots * (size_t)reps; ++s)
        if (bits[s] & ~lm) { hyq_shadow_data_destroy(d); return HYQ_E_ARG; } /* Trap #19 / #31: never masked */
    cap = n_snapshots * (size_t)(reps < 64 ? reps : 64); /* grown on demand */
    row = (uint64_t *)malloc((size_t)reps * sizeof(uint64_t));
    d->keys = (uint64_t *)malloc(cap * sizeof(uint64_t));
    d->counts = (uint64_t *)malloc(cap * sizeof(uint64_t));
    if (!row || !d->keys || !d->counts) { free(row); hyq_shadow_data_destroy(d); return HYQ_E_MEMORY; }
    for (s = 0; s < n_snapshots; ++s) {
        memcpy(row, bits + s * (size_t)reps, (size_t)reps * sizeof(uint64_t));
        qsort(row, (size_t)reps, sizeof(uint64_t), sh_cmp_u64);
        for (r = 0; r < (size_t)reps; ++r) {
            if (r > 0 && row[r] == row[r - 1]) { d->counts[nnz - 1]++; continue; }
            if (nnz == cap) {
                size_t nc = cap * 2;
                uint64_t *k2, *c2;
                if (nc > n_snapshots * (size_t)reps) nc = n_snapshots * (size_t)reps;
                k2 = (uint64_t *)realloc(d->keys, nc * sizeof(uint64_t));
                if (k2) d->keys = k2;
                c2 = (uint64_t *)realloc(d->counts, nc * sizeof(uint64_t));
                if (c2) d->counts = c2;
                if (!k2 || !c2) { free(row); hyq_shadow_data_destroy(d); return HYQ_E_MEMORY; }
                cap = nc;
            }
            d->keys[nnz] = row[r]; d->counts[nnz] = 1; ++nnz;
        }
        d->row_ptr[s + 1] = nnz;
    }
    free(row);
    d->nnz = nnz;
    *out = d;
    return HYQ_OK;
}

int hyq_shadow_from_counts(int32_t nqubits, size_t n_snapshots, uint64_t reps, const uint8_t *bases,
                           const size_t *row_ptr, const uint64_t *keys, const uint64_t *counts, uint32_t flags,
                           hyq_shadow_data **out) {
    hyq_shadow_data *d = NULL;
    size_t s, j, nnz;
    uint64_t lm;
    int rc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!row_ptr || row_ptr[0] != 0) return HYQ_E_ARG;
    rc = sh_data_new(nqubits, n_snapshots, reps, bases, flags, &d);
    if (rc < 0) return rc;
    lm = sh_lowmask(nqubits);
    for (s = 0; s < n_snapshots; ++s)
        if (row_ptr[s + 1] <= row_ptr[s]) { hyq_shadow_data_destroy(d); return HYQ_E_ARG; } /* empty / decreasing row */
    nnz = row_ptr[n_snapshots];
    if (!keys || !counts || nnz > SIZE_MAX / sizeof(uint64_t)) { hyq_shadow_data_destroy(d); return HYQ_E_ARG; }
    for (s = 0; s < n_snapshots; ++s) {
        uint64_t sum = 0;
        for (j = row_ptr[s]; j < row_ptr[s + 1]; ++j) {
            if (keys[j] & ~lm) { hyq_shadow_data_destroy(d); return HYQ_E_ARG; }
            if (j > row_ptr[s] && keys[j] <= keys[j - 1]) { hyq_shadow_data_destroy(d); return HYQ_E_ARG; }
            if (counts[j] == 0 || counts[j] > reps - sum) { hyq_shadow_data_destroy(d); return HYQ_E_ARG; }
            sum += counts[j];
        }
        if (sum != reps) { hyq_shadow_data_destroy(d); return HYQ_E_ARG; }
    }
    d->keys = (uint64_t *)malloc((nnz ? nnz : 1) * sizeof(uint64_t));
    d->counts = (uint64_t *)malloc((nnz ? nnz : 1) * sizeof(uint64_t));
    if (!d->keys || !d->counts) { hyq_shadow_data_destroy(d); return HYQ_E_MEMORY; }
    memcpy(d->keys, keys, nnz * sizeof(uint64_t));
    memcpy(d->counts, counts, nnz * sizeof(uint64_t));
    memcpy(d->row_ptr, row_ptr, (n_snapshots + 1) * sizeof(size_t));
    d->nnz = nnz;
    *out = d;
    return HYQ_OK;
}

int hyq_shadow_data_info(const hyq_shadow_data *d, hyq_shadow_info *out) {
    if (!d || !out) return HYQ_E_ARG;
    if (out->struct_size != 0 && out->struct_size != sizeof(*out)) return HYQ_E_ARG; /* 0 or exact (MEDIUM-01) */
    memset(out, 0, sizeof(*out));
    out->struct_size = sizeof(*out);
    out->nqubits = d->n; out->flags = d->flags; out->n_snapshots = d->S; out->reps = d->reps; out->nnz = d->nnz;
    return HYQ_OK;
}

const uint8_t *hyq_shadow_data_bases(const hyq_shadow_data *d) { return d ? d->bases : NULL; }

int hyq_shadow_data_row(const hyq_shadow_data *d, size_t snap_idx, size_t *nkeys, const uint64_t **keys,
                        const uint64_t **counts) {
    if (!d || snap_idx >= d->S || !nkeys || !keys || !counts) return HYQ_E_ARG;
    *nkeys = d->row_ptr[snap_idx + 1] - d->row_ptr[snap_idx];
    *keys = d->keys + d->row_ptr[snap_idx];
    *counts = d->counts + d->row_ptr[snap_idx];
    return HYQ_OK;
}

/* ------------------------------------------------------------------ collector (hyq_alg) */
enum { CL_RUN, CL_DONE, CL_FAILED };

typedef struct {
    hyq_alg base; /* first: base.self == this */
    hyq_shadow_collect_options o;
    int32_t n;
    hyq_op *cops; hyq_circuit circ; double *theta;
    uint8_t *bases;
    size_t pos, batch, m;   /* next setting, items in flight, items per request */
    hyq_item *items; hyq_circuit *tails; hyq_op *tops;
    hyq_request req; uint64_t req_counter; int awaiting, angles_ok;
    size_t *row_ptr; uint64_t *keys, *counts; size_t nnz, cap;
    uint32_t flags;
    hyq_shadow_data *data; int taken;
    int phase, status;
    double vals[3]; hyq_report rep_buf;
    char err_s[256];
} cl_t;

static int cl_fail(cl_t *c, int code, const char *msg) {
    c->status = code; c->phase = CL_FAILED;
    snprintf(c->err_s, sizeof(c->err_s), "%s", msg);
    return code;
}
static int cl_nang(int32_t g) {
    return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0;
}
static int cl_is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }

static int cl_next(void *self, const hyq_request **out) {
    cl_t *c = (cl_t *)self;
    size_t i, nq = (size_t)c->n;
    if (out) *out = NULL;
    if (c->phase == CL_FAILED) return c->status;
    if (c->phase == CL_DONE) return HYQ_DONE;
    if (!out) return cl_fail(c, HYQ_E_ARG, "hyq_shadow_collector: next(out == NULL)");
    if (c->awaiting) { *out = &c->req; return HYQ_NEED_DATA; }
    if (!c->angles_ok) { /* Trap #48: every bound angle finite before the first request */
        for (i = 0; i < (size_t)(c->circ.nparams > 0 ? c->circ.nparams : 0); ++i) /* unused params too (MEDIUM-01):
                                                                     every backend refuses a non-finite theta alike */
            if (!isfinite(c->theta[i])) {
                char m[160];
                snprintf(m, sizeof(m), "hyq_shadow_collector: theta[%lu] is not finite", (unsigned long)i);
                return cl_fail(c, HYQ_E_NUMERIC, m);
            }
        for (i = 0; i < c->circ.nops; ++i) {
            const hyq_op *op = &c->cops[i];
            int a;
            for (a = 0; a < cl_nang(op->gate); ++a) {
                const double v = op->a[a].param >= 0 ? op->a[a].scale * c->theta[op->a[a].param] + op->a[a].shift : op->a[a].shift;
                if (!isfinite(v)) {
                    char m[160];
                    snprintf(m, sizeof(m), "hyq_shadow_collector: op %lu angle %d evaluates to a non-finite value", (unsigned long)i, a);
                    return cl_fail(c, HYQ_E_NUMERIC, m);
                }
            }
        }
        c->angles_ok = 1;
    }
    c->batch = c->o.n_snapshots - c->pos < c->m ? c->o.n_snapshots - c->pos : c->m;
    for (i = 0; i < c->batch; ++i) {
        const size_t s = c->pos + i;
        const uint8_t *row = c->bases + s * nq;
        hyq_op *o = c->tops + i * 2 * nq;
        size_t no = 0, q;
        uint64_t h = sh_h64(SH_TAIL_SALT, (uint64_t)c->n);
        for (q = 0; q < nq; ++q) {
            h = sh_h64(h, (uint64_t)row[q]);
            if (row[q] == HYQ_SHADOW_Z) continue;
            if (row[q] == HYQ_SHADOW_Y) {
                memset(&o[no], 0, sizeof(hyq_op)); o[no].gate = HYQ_SDG; o[no].q[0] = (int32_t)q; o[no].q[1] = -1;
                o[no].a[0].param = o[no].a[1].param = o[no].a[2].param = -1; ++no;
            }
            memset(&o[no], 0, sizeof(hyq_op)); o[no].gate = HYQ_H; o[no].q[0] = (int32_t)q; o[no].q[1] = -1;
            o[no].a[0].param = o[no].a[1].param = o[no].a[2].param = -1; ++no;
        }
        c->tails[i].id = sh_clamp_id(h); /* Trap #35 / #49: content hash, no heap address */
        c->tails[i].nqubits = c->n; c->tails[i].nparams = 0; c->tails[i].nops = no; c->tails[i].ops = o;
        memset(&c->items[i], 0, sizeof(hyq_item));
        c->items[i].circuit = &c->circ;
        c->items[i].theta = c->theta;
        c->items[i].tail = no ? &c->tails[i] : NULL;
        c->items[i].kind = HYQ_COUNTS;
        c->items[i].fold = c->o.fold;
        c->items[i].shots = c->o.reps;
        c->items[i].nobs = 0;
        c->items[i].obs = NULL;
    }
    c->req.id = sh_clamp_id(sh_h64(sh_h64(sh_h64(c->o.seed ^ 0x5AD0C011EC7ULL, c->circ.id), (uint64_t)c->pos), ++c->req_counter));
    c->req.nitems = c->batch;
    c->req.items = c->items;
    c->awaiting = 1;
    *out = &c->req;
    return HYQ_NEED_DATA;
}

static int cl_push(cl_t *c, uint64_t key, uint64_t cnt) {
    if (c->nnz == c->cap) {
        size_t nc = c->cap ? c->cap * 2 : 1024;
        uint64_t *k2, *c2;
        k2 = (uint64_t *)realloc(c->keys, nc * sizeof(uint64_t));
        if (k2) c->keys = k2;
        c2 = (uint64_t *)realloc(c->counts, nc * sizeof(uint64_t));
        if (c2) c->counts = c2;
        if (!k2 || !c2) return HYQ_E_MEMORY;
        c->cap = nc;
    }
    c->keys[c->nnz] = key; c->counts[c->nnz] = cnt; ++c->nnz;
    return HYQ_OK;
}

static int cl_feed(void *self, const hyq_reply *rep) {
    cl_t *c = (cl_t *)self;
    const uint64_t lm = sh_lowmask(c->n);
    size_t i, j;
    char m[200];
    if (c->phase == CL_FAILED) return c->status;
    if (c->phase == CL_DONE || !c->awaiting) return cl_fail(c, HYQ_E_ARG, "hyq_shadow_collector: feed() without an outstanding request");
    if (!rep) return cl_fail(c, HYQ_E_ARG, "hyq_shadow_collector: feed(NULL)");
    if (rep->request_id != c->req.id || rep->nitems != c->batch || (c->batch && !rep->results))
        return cl_fail(c, HYQ_E_BACKEND, "hyq_shadow_collector: reply does not match the request (id / item count)");
    for (i = 0; i < c->batch; ++i) {
        const hyq_result *r = &rep->results[i];
        uint64_t sum = 0;
        if (r->status < 0) { /* Trap #20: status first, payload may be NULL */
            snprintf(m, sizeof(m), "hyq_shadow_collector: backend failed item %lu (setting %lu) with status %d",
                     (unsigned long)i, (unsigned long)(c->pos + i), (int)r->status);
            return cl_fail(c, HYQ_E_BACKEND, m);
        }
        if (r->nkeys == 0 || !r->keys || !r->counts) {
            snprintf(m, sizeof(m), "hyq_shadow_collector: item %lu returned an empty or NULL histogram", (unsigned long)i);
            return cl_fail(c, HYQ_E_BACKEND, m);
        }
        for (j = 0; j < r->nkeys; ++j) { /* Trap #31 */
            if (r->keys[j] & ~lm) {
                snprintf(m, sizeof(m), "hyq_shadow_collector: item %lu key 0x%llx has a bit >= nqubits", (unsigned long)i, (unsigned long long)r->keys[j]);
                return cl_fail(c, HYQ_E_BACKEND, m);
            }
            if (j > 0 && r->keys[j] <= r->keys[j - 1]) {
                snprintf(m, sizeof(m), "hyq_shadow_collector: item %lu keys are not strictly ascending", (unsigned long)i);
                return cl_fail(c, HYQ_E_BACKEND, m);
            }
            if (r->counts[j] > c->o.reps - sum) {
                snprintf(m, sizeof(m), "hyq_shadow_collector: item %lu counts exceed reps", (unsigned long)i);
                return cl_fail(c, HYQ_E_BACKEND, m);
            }
            sum += r->counts[j];
        }
        if (sum != c->o.reps) {
            snprintf(m, sizeof(m), "hyq_shadow_collector: item %lu counts sum to %llu, expected reps = %llu", (unsigned long)i,
                     (unsigned long long)sum, (unsigned long long)c->o.reps);
            return cl_fail(c, HYQ_E_BACKEND, m);
        }
        for (j = 0; j < r->nkeys; ++j)
            if (r->counts[j] && cl_push(c, r->keys[j], r->counts[j]) < 0) return cl_fail(c, HYQ_E_MEMORY, "hyq_shadow_collector: out of memory");
        c->row_ptr[c->pos + i + 1] = c->nnz;
        c->flags |= r->flags;
    }
    c->pos += c->batch;
    c->awaiting = 0;
    if (c->pos == c->o.n_snapshots) {
        hyq_shadow_data *d = NULL;
        int rc = sh_data_new(c->n, c->o.n_snapshots, c->o.reps, c->bases, c->flags, &d);
        if (rc < 0) return cl_fail(c, rc, "hyq_shadow_collector: could not allocate the shadow data");
        free(d->row_ptr);
        d->row_ptr = c->row_ptr; d->keys = c->keys; d->counts = c->counts; d->nnz = c->nnz;
        c->row_ptr = NULL; c->keys = NULL; c->counts = NULL;
        c->data = d;
        c->phase = CL_DONE;
    }
    return HYQ_OK;
}

static int cl_report(void *self, hyq_report *out) {
    cl_t *c = (cl_t *)self;
    if (!out) return HYQ_E_ARG;
    if (c->phase == CL_FAILED) return c->status;
    c->vals[0] = (double)c->o.n_snapshots; c->vals[1] = (double)c->o.reps; c->vals[2] = (double)c->nnz;
    if (c->data) c->vals[2] = (double)c->data->nnz;
    memset(&c->rep_buf, 0, sizeof(c->rep_buf));
    c->rep_buf.converged = c->phase == CL_DONE;
    c->rep_buf.flags = c->flags;
    c->rep_buf.nvalues = 3;
    c->rep_buf.values = c->vals;
    c->rep_buf.error = 0.0;
    c->rep_buf.problem_size = (uint64_t)c->n;
    c->rep_buf.quantum_size = (uint64_t)c->n;
    *out = c->rep_buf;
    return HYQ_OK;
}

static const char *cl_error(void *self) {
    cl_t *c = (cl_t *)self;
    return c->err_s[0] ? c->err_s : "hyq_shadow_collector: no error";
}

static void cl_destroy(void *self) {
    cl_t *c = (cl_t *)self;
    if (!c) return;
    free(c->cops); free(c->theta); free(c->bases); free(c->items); free(c->tails); free(c->tops);
    free(c->row_ptr); free(c->keys); free(c->counts);
    hyq_shadow_data_destroy(c->data);
    free(c);
}

void hyq_shadow_collect_options_init(hyq_shadow_collect_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->n_snapshots = 1000;
    o->reps = 1;
    o->fold = 1;
    o->seed = 1;
    o->max_items_per_request = 1024;
}

static int cl_check_circuit(const hyq_circuit *c, const double *theta) {
    size_t i;
    if (!c || c->nqubits < 1 || c->nqubits > HYQ_SHADOW_MAX_QUBITS || c->nparams < 0) return 0;
    if (c->nops > 0 && !c->ops) return 0;
    if (c->nparams > 0 && !theta) return 0;
    for (i = 0; i < c->nops; ++i) {
        const hyq_op *op = &c->ops[i];
        int a;
        if (op->gate < HYQ_H || op->gate > HYQ_PAULI_ROT) return 0;
        if (op->gate == HYQ_PAULI_ROT) {
            if (!(op->x | op->z) || ((op->x | op->z) & ~sh_lowmask(c->nqubits))) return 0;
        } else {
            if (op->q[0] < 0 || op->q[0] >= c->nqubits) return 0;
            if (cl_is2q(op->gate) && (op->q[1] < 0 || op->q[1] >= c->nqubits || op->q[1] == op->q[0])) return 0;
        }
        for (a = 0; a < cl_nang(op->gate); ++a) {
            if (op->a[a].param >= c->nparams) return 0;
            if (!isfinite(op->a[a].shift) || (op->a[a].param >= 0 && !isfinite(op->a[a].scale))) return 0;
        }
    }
    return 1;
}

hyq_alg *hyq_shadow_collector_new(const hyq_circuit *circuit, const double *theta, const uint8_t *bases_optional,
                                  const hyq_shadow_collect_options *opts) {
    hyq_shadow_collect_options o;
    cl_t *c;
    size_t i, nq;
    if (!cl_check_circuit(circuit, theta)) return NULL;
    hyq_shadow_collect_options_init(&o);
    if (opts) {
        if (opts->struct_size != sizeof(o)) return NULL; /* exact size (MEDIUM-01) */
        o = *opts;
        o.struct_size = sizeof(o);
    }
    nq = (size_t)circuit->nqubits;
    if (o.n_snapshots < 1 || o.reps < 1 || o.fold < 1 || (o.fold % 2) == 0) return NULL;
    if (o.n_snapshots > SIZE_MAX / nq / 2 / sizeof(hyq_op) || o.reps > UINT64_MAX / (uint64_t)o.n_snapshots) return NULL;
    if (bases_optional && sh_check_bases(circuit->nqubits, o.n_snapshots, bases_optional) < 0) return NULL;
    c = (cl_t *)calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->o = o;
    c->n = circuit->nqubits;
    c->m = (o.max_items_per_request == 0 || o.max_items_per_request > o.n_snapshots) ? o.n_snapshots : o.max_items_per_request;
    c->cops = (hyq_op *)malloc((circuit->nops ? circuit->nops : 1) * sizeof(hyq_op));
    c->theta = (double *)malloc((size_t)(circuit->nparams > 0 ? circuit->nparams : 1) * sizeof(double));
    c->bases = (uint8_t *)malloc(o.n_snapshots * nq);
    c->items = (hyq_item *)calloc(c->m, sizeof(hyq_item));
    c->tails = (hyq_circuit *)calloc(c->m, sizeof(hyq_circuit));
    c->tops = (hyq_op *)calloc(c->m * 2 * nq, sizeof(hyq_op));
    c->row_ptr = (size_t *)calloc(o.n_snapshots + 1, sizeof(size_t));
    if (!c->cops || !c->theta || !c->bases || !c->items || !c->tails || !c->tops || !c->row_ptr) { cl_destroy(c); return NULL; }
    if (circuit->nops) memcpy(c->cops, circuit->ops, circuit->nops * sizeof(hyq_op));
    for (i = 0; i < circuit->nops; ++i) { /* scrub unused angle slots (Trap #35) */
        int a;
        for (a = 0; a < cl_nang(c->cops[i].gate); ++a) {
            c->cops[i].a[a].reserved = 0;
            if (c->cops[i].a[a].param < 0) { c->cops[i].a[a].param = -1; c->cops[i].a[a].scale = 0.0; } /* NaN scale of a constant angle */
        }
        for (a = cl_nang(c->cops[i].gate); a < 3; ++a) { c->cops[i].a[a].param = -1; c->cops[i].a[a].scale = 0.0; c->cops[i].a[a].shift = 0.0; }
    }
    if (circuit->nparams > 0) memcpy(c->theta, theta, (size_t)circuit->nparams * sizeof(double));
    else c->theta[0] = 0.0;
    c->circ = *circuit;
    c->circ.ops = c->cops;
    if (bases_optional) memcpy(c->bases, bases_optional, o.n_snapshots * nq);
    else if (hyq_shadow_sample_bases(c->n, o.n_snapshots, o.seed, c->bases) < 0) { cl_destroy(c); return NULL; }
    c->base.abi = HYQ_ABI;
    c->base.self = c;
    c->base.next = cl_next;
    c->base.feed = cl_feed;
    c->base.report = cl_report;
    c->base.error = cl_error;
    c->base.destroy = cl_destroy;
    c->phase = CL_RUN;
    return &c->base;
}

static cl_t *cl_of(const hyq_alg *a) {
    if (!a || a->next != cl_next || !a->self) return NULL;
    return (cl_t *)a->self;
}

const hyq_shadow_data *hyq_shadow_collector_data(const hyq_alg *collector) {
    cl_t *c = cl_of(collector);
    return (c && c->phase == CL_DONE) ? c->data : NULL;
}

hyq_shadow_data *hyq_shadow_collector_take(hyq_alg *collector) {
    cl_t *c = cl_of(collector);
    hyq_shadow_data *d;
    if (!c || c->phase != CL_DONE || !c->data) return NULL;
    d = c->data;
    c->data = NULL;
    c->taken = 1;
    return d;
}

int hyq_shadow_collect(const hyq_circuit *circuit, const double *theta, const uint8_t *bases_optional,
                       const hyq_shadow_collect_options *opts, hyq_backend *backend, const hyq_budget *budget,
                       hyq_cost *total, hyq_shadow_data **out) {
    hyq_alg *a;
    int rc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!backend) return HYQ_E_ARG;
    a = hyq_shadow_collector_new(circuit, theta, bases_optional, opts);
    if (!a) return HYQ_E_ARG;
    rc = hyq_run(a, backend, budget, total);
    if (rc >= 0) {
        *out = hyq_shadow_collector_take(a);
        if (!*out) rc = HYQ_E_BACKEND;
    }
    a->destroy(a->self);
    return rc;
}

/* ------------------------------------------------------------------ statistics helpers */
/* standard normal quantile: Acklam's rational approximation + one Halley step on erfc */
static double sh_inv_norm(double p) {
    static const double a[6] = {-3.969683028665376e+01, 2.209460984245205e+02, -2.759285104469687e+02,
                                1.383577518672690e+02, -3.066479806614716e+01, 2.506628277459239e+00};
    static const double b[5] = {-5.447609879822406e+01, 1.615858368580409e+02, -1.556989798598866e+02,
                                6.680131188771972e+01, -1.328068155288572e+01};
    static const double c[6] = {-7.784894002430293e-03, -3.223964580411365e-01, -2.400758277161838e+00,
                                -2.549732539343734e+00, 4.374664141464968e+00, 2.938163982698783e+00};
    static const double d[4] = {7.784695709041462e-03, 3.224671290700398e-01, 2.445134137142996e+00,
                                3.754408661907416e+00};
    double q, r, x, e, u;
    if (p < 0.02425) {
        q = sqrt(-2.0 * log(p));
        x = (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    } else if (p <= 1.0 - 0.02425) {
        q = p - 0.5; r = q * q;
        x = (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q / (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1.0);
    } else {
        q = sqrt(-2.0 * log(1.0 - p));
        x = -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    }
    e = 0.5 * erfc(-x / sqrt(2.0)) - p;
    u = e * sqrt(2.0 * SH_PI) * exp(0.5 * x * x);
    return x - u / (1.0 + 0.5 * x * u);
}

/* block b of K over S items: [lo, hi) with balanced sizes */
static size_t sh_blo(size_t S, size_t K, size_t b) { return (size_t)(((unsigned long long)S * b) / K); }

static double sh_median(double *v, size_t k) {
    qsort(v, k, sizeof(double), sh_cmp_dbl);
    return (k % 2) ? v[k / 2] : 0.5 * (v[k / 2 - 1] + v[k / 2]);
}

static void sh_fill_ci(hyq_shadow_estimate *out, double alpha) {
    if (isfinite(out->var_mean)) {
        const double h = sh_inv_norm(1.0 - 0.5 * alpha) * sqrt(out->var_mean > 0.0 ? out->var_mean : 0.0);
        out->ci_low = out->mean - h; out->ci_high = out->mean + h;
    } else {
        out->ci_low = -INFINITY; out->ci_high = INFINITY;
    }
}

/* median-of-means of v[0..S-1] over K contiguous blocks; var_mean = sample variance / S */
static int sh_mom(const double *v, size_t S, size_t K, double alpha, hyq_shadow_estimate *out) {
    double *bm, mean = 0.0, ss = 0.0;
    size_t b, s;
    bm = (double *)malloc(K * sizeof(double));
    if (!bm) return HYQ_E_MEMORY;
    for (b = 0; b < K; ++b) {
        const size_t lo = sh_blo(S, K, b), hi = sh_blo(S, K, b + 1);
        double acc = 0.0;
        for (s = lo; s < hi; ++s) acc += v[s];
        bm[b] = acc / (double)(hi - lo);
    }
    for (s = 0; s < S; ++s) mean += v[s];
    mean /= (double)S;
    for (s = 0; s < S; ++s) ss += (v[s] - mean) * (v[s] - mean);
    out->mean = sh_median(bm, K);
    out->var_mean = S > 1 ? ss / (double)(S - 1) / (double)S : INFINITY;
    free(bm);
    if (!isfinite(out->mean)) return HYQ_E_NUMERIC;
    sh_fill_ci(out, alpha);
    return HYQ_OK;
}

/* ------------------------------------------------------------------ path (a) */
typedef struct {
    size_t K; double alpha;
    double m0[HYQ_SHADOW_MAX_QUBITS], m1[HYQ_SHADOW_MAX_QUBITS]; /* readout-inverse values of bit 0 / bit 1 */
    int mitigated;
} sh_est;

static int sh_est_setup(const hyq_shadow_data *d, const hyq_shadow_est_options *opts, sh_est *e) {
    hyq_shadow_est_options o;
    int32_t q;
    hyq_shadow_est_options_init(&o);
    if (opts) {
        if (opts->struct_size != sizeof(o)) return HYQ_E_ARG; /* exact size (MEDIUM-01) */
        o = *opts;
    }
    if (o.mom_k < 1 || (size_t)o.mom_k > d->S) return HYQ_E_ARG;
    if (!(o.alpha > 0.0 && o.alpha < 1.0)) return HYQ_E_ARG;
    if ((o.ro_u == NULL) != (o.ro_d == NULL)) return HYQ_E_ARG;
    e->K = (size_t)o.mom_k; e->alpha = o.alpha; e->mitigated = o.ro_u != NULL;
    for (q = 0; q < d->n; ++q) {
        if (e->mitigated) {
            const double u = o.ro_u[q], dd = o.ro_d[q];
            if (!(u >= 0.0 && u <= 1.0 && dd >= 0.0 && dd <= 1.0 && u + dd < 1.0)) return HYQ_E_ARG;
            e->m0[q] = (1.0 - (dd - u)) / (1.0 - u - dd);
            e->m1[q] = (-1.0 - (dd - u)) / (1.0 - u - dd);
        } else {
            e->m0[q] = 1.0; e->m1[q] = -1.0;
        }
    }
    return HYQ_OK;
}

void hyq_shadow_est_options_init(hyq_shadow_est_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->mom_k = 1;
    o->alpha = 0.05;
}

static int sh_match(const hyq_shadow_data *d, size_t s, uint64_t x, uint64_t z) {
    const uint64_t sp = x | z;
    return (((d->bx[s] ^ x) | (d->bz[s] ^ z)) & sp) == 0;
}

/* per-snapshot estimate of P = (x, z) at setting s (caller checked the basis match) */
static double sh_snap_pauli(const hyq_shadow_data *d, const sh_est *e, size_t s, uint64_t x, uint64_t z) {
    const uint64_t sp = x | z;
    const int w = sh_popc(sp);
    size_t j;
    double acc = 0.0;
    if (!e->mitigated) {
        const double p3 = pow(3.0, (double)w);
        for (j = d->row_ptr[s]; j < d->row_ptr[s + 1]; ++j)
            acc += (double)d->counts[j] * ((sh_popc(d->keys[j] & sp) & 1) ? -p3 : p3);
    } else {
        for (j = d->row_ptr[s]; j < d->row_ptr[s + 1]; ++j) {
            uint64_t m = sp;
            double v = 1.0;
            while (m) {
                const int q = sh_popc((m & (~m + 1ULL)) - 1ULL);
                v *= 3.0 * (((d->keys[j] >> q) & 1ULL) ? e->m1[q] : e->m0[q]);
                m &= m - 1ULL;
            }
            acc += (double)d->counts[j] * v;
        }
    }
    return acc / (double)d->reps;
}

int hyq_shadow_estimate_pauli(const hyq_shadow_data *d, uint64_t x, uint64_t z, const hyq_shadow_est_options *opts,
                              hyq_shadow_estimate *out) {
    hyq_pauli t;
    hyq_observable ob;
    t.x = x; t.z = z; t.coeff = 1.0;
    ob.nterms = 1; ob.terms = &t;
    return hyq_shadow_estimate_observable(d, &ob, opts, out);
}

int hyq_shadow_estimate_observable(const hyq_shadow_data *d, const hyq_observable *obs,
                                   const hyq_shadow_est_options *opts, hyq_shadow_estimate *out) {
    sh_est e;
    double *v, c0 = 0.0;
    size_t s, t;
    uint64_t hits = 0;
    int rc, any_nonid = 0;
    if (!d || !obs || !out || obs->nterms < 1 || !obs->terms) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    rc = sh_est_setup(d, opts, &e);
    if (rc < 0) return rc;
    for (t = 0; t < obs->nterms; ++t) {
        const hyq_pauli *p = &obs->terms[t];
        if (((p->x | p->z) & ~sh_lowmask(d->n)) || !isfinite(p->coeff)) return HYQ_E_ARG;
        if (!(p->x | p->z)) c0 += p->coeff; else any_nonid = 1;
    }
    v = (double *)malloc(d->S * sizeof(double));
    if (!v) return HYQ_E_MEMORY;
    for (s = 0; s < d->S; ++s) {
        double acc = c0;
        int hit = 0;
        for (t = 0; t < obs->nterms; ++t) {
            const hyq_pauli *p = &obs->terms[t];
            if (!(p->x | p->z) || !sh_match(d, s, p->x, p->z)) continue;
            hit = 1;
            acc += p->coeff * sh_snap_pauli(d, &e, s, p->x, p->z);
        }
        hits += (uint64_t)(hit || !any_nonid);
        v[s] = acc;
    }
    rc = sh_mom(v, d->S, e.K, e.alpha, out);
    free(v);
    out->hits = hits;
    out->flags = d->flags | (e.mitigated ? (uint32_t)HYQ_FLAG_MITIGATED : 0u);
    return rc;
}

int hyq_shadow_1rdm(const hyq_shadow_data *d, const hyq_shadow_est_options *opts, double *bloch_xyz_out,
                    double *rho1_out_opt) {
    sh_est e;
    double *acc, *col;
    size_t s, b, j, n3;
    int32_t q;
    int rc;
    if (!d || !bloch_xyz_out) return HYQ_E_ARG;
    rc = sh_est_setup(d, opts, &e);
    if (rc < 0) return rc;
    n3 = 3 * (size_t)d->n;
    acc = (double *)calloc(e.K * n3, sizeof(double));
    col = (double *)malloc(e.K * sizeof(double));
    if (!acc || !col) { free(acc); free(col); return HYQ_E_MEMORY; }
    for (b = 0; b < e.K; ++b) {
        const size_t lo = sh_blo(d->S, e.K, b), hi = sh_blo(d->S, e.K, b + 1);
        double *A = acc + b * n3;
        for (s = lo; s < hi; ++s) { /* single O(S n) pass: each qubit has exactly one measured Pauli */
            for (q = 0; q < d->n; ++q) {
                const int bs = d->bases[s * (size_t)d->n + (size_t)q];
                double sum = 0.0;
                for (j = d->row_ptr[s]; j < d->row_ptr[s + 1]; ++j)
                    sum += (double)d->counts[j] * 3.0 * (((d->keys[j] >> q) & 1ULL) ? e.m1[q] : e.m0[q]);
                A[3 * (size_t)q + (size_t)(bs - 1)] += sum / (double)d->reps;
            }
        }
        for (j = 0; j < n3; ++j) A[j] /= (double)(hi - lo);
    }
    for (j = 0; j < n3; ++j) {
        for (b = 0; b < e.K; ++b) col[b] = acc[b * n3 + j];
        bloch_xyz_out[j] = sh_median(col, e.K);
    }
    free(acc); free(col);
    for (j = 0; j < n3; ++j) if (!isfinite(bloch_xyz_out[j])) return HYQ_E_NUMERIC;
    if (rho1_out_opt) {
        for (q = 0; q < d->n; ++q) {
            const double x = bloch_xyz_out[3 * q], y = bloch_xyz_out[3 * q + 1], z = bloch_xyz_out[3 * q + 2];
            double *r = rho1_out_opt + 8 * (size_t)q;
            r[0] = 0.5 * (1.0 + z); r[1] = 0.0; r[2] = 0.5 * x; r[3] = -0.5 * y;
            r[4] = 0.5 * x; r[5] = 0.5 * y; r[6] = 0.5 * (1.0 - z); r[7] = 0.0;
        }
    }
    return HYQ_OK;
}

/* ------------------------------------------------------------------ Pauli -> matrix transform & CPTP projection */
/* A[4^m] complex (re, im interleaved) indexed by base-4 Pauli digits (I=0, X=1, Y=2, Z=3; digit k <-> qubit k).
   On return A[sum_k e_k 4^k], e_k = 2 i_k + j_k, holds sum_P A_P prod_k P_k[i_k][j_k]; rho_out gets 2^-m of it. */
static void sh_pauli_to_matrix(double *A, int m, double *rho_out) {
    const size_t N = (size_t)1 << (2 * m), dim = (size_t)1 << m;
    size_t stride = 1, base, k, i, j;
    int q;
    for (q = 0; q < m; ++q, stride *= 4) {
        for (base = 0; base < N; ++base) {
            double pr[4], pi[4];
            if ((base / stride) % 4 != 0) continue;
            for (k = 0; k < 4; ++k) { pr[k] = A[2 * (base + k * stride)]; pi[k] = A[2 * (base + k * stride) + 1]; }
            /* e = 00: I + Z; e = 01 (i=0, j=1): X - iY; e = 10: X + iY; e = 11: I - Z */
            A[2 * (base + 0 * stride)] = pr[0] + pr[3];       A[2 * (base + 0 * stride) + 1] = pi[0] + pi[3];
            A[2 * (base + 1 * stride)] = pr[1] + pi[2];       A[2 * (base + 1 * stride) + 1] = pi[1] - pr[2];
            A[2 * (base + 2 * stride)] = pr[1] - pi[2];       A[2 * (base + 2 * stride) + 1] = pi[1] + pr[2];
            A[2 * (base + 3 * stride)] = pr[0] - pr[3];       A[2 * (base + 3 * stride) + 1] = pi[0] - pi[3];
        }
    }
    {
        const double sc = ldexp(1.0, -m);
        for (i = 0; i < dim; ++i)
            for (j = 0; j < dim; ++j) {
                size_t e = 0;
                for (q = 0; q < m; ++q) e += (size_t)(2 * ((i >> q) & 1) + ((j >> q) & 1)) << (2 * q);
                rho_out[2 * (i * dim + j)] = sc * A[2 * e];
                rho_out[2 * (i * dim + j) + 1] = sc * A[2 * e + 1];
            }
    }
}

/* Householder tridiagonalization (z: n x n row-major symmetric in, orthogonal Q out), d diagonal, e off-diagonal */
static void sh_tred2(double *z, int n, double *d, double *e) {
    int l, k, j, i;
    double scale, hh, h, g, f;
#define Z(r, c) z[(size_t)(r) * (size_t)n + (size_t)(c)]
    for (i = n - 1; i > 0; i--) {
        l = i - 1; h = scale = 0.0;
        if (l > 0) {
            for (k = 0; k < i; k++) scale += fabs(Z(i, k));
            if (scale == 0.0) e[i] = Z(i, l);
            else {
                for (k = 0; k < i; k++) { Z(i, k) /= scale; h += Z(i, k) * Z(i, k); }
                f = Z(i, l);
                g = (f >= 0.0 ? -sqrt(h) : sqrt(h));
                e[i] = scale * g;
                h -= f * g;
                Z(i, l) = f - g;
                f = 0.0;
                for (j = 0; j < i; j++) {
                    Z(j, i) = Z(i, j) / h;
                    g = 0.0;
                    for (k = 0; k < j + 1; k++) g += Z(j, k) * Z(i, k);
                    for (k = j + 1; k < i; k++) g += Z(k, j) * Z(i, k);
                    e[j] = g / h;
                    f += e[j] * Z(i, j);
                }
                hh = f / (h + h);
                for (j = 0; j < i; j++) {
                    f = Z(i, j);
                    e[j] = g = e[j] - hh * f;
                    for (k = 0; k < j + 1; k++) Z(j, k) -= (f * e[k] + g * Z(i, k));
                }
            }
        } else e[i] = Z(i, l);
        d[i] = h;
    }
    d[0] = 0.0; e[0] = 0.0;
    for (i = 0; i < n; i++) {
        if (d[i] != 0.0) {
            for (j = 0; j < i; j++) {
                g = 0.0;
                for (k = 0; k < i; k++) g += Z(i, k) * Z(k, j);
                for (k = 0; k < i; k++) Z(k, j) -= g * Z(k, i);
            }
        }
        d[i] = Z(i, i);
        Z(i, i) = 1.0;
        for (j = 0; j < i; j++) Z(j, i) = Z(i, j) = 0.0;
    }
}

/* implicit QL on the tridiagonal (d, e); eigenvectors accumulated into the columns of z */
static int sh_tqli(double *d, double *e, int n, double *z) {
    int m, l, iter, i, k;
    double s, r, p, g, f, dd, c, b;
    for (i = 1; i < n; i++) e[i - 1] = e[i];
    e[n - 1] = 0.0;
    for (l = 0; l < n; l++) {
        iter = 0;
        do {
            for (m = l; m < n - 1; m++) {
                dd = fabs(d[m]) + fabs(d[m + 1]);
                if (fabs(e[m]) <= DBL_EPSILON * dd) break;
            }
            if (m != l) {
                if (iter++ == SH_QL_MAX_ITERS) return HYQ_E_NUMERIC;
                g = (d[l + 1] - d[l]) / (2.0 * e[l]);
                r = hypot(g, 1.0);
                g = d[m] - d[l] + e[l] / (g + (g >= 0.0 ? fabs(r) : -fabs(r)));
                s = c = 1.0;
                p = 0.0;
                for (i = m - 1; i >= l; i--) {
                    f = s * e[i];
                    b = c * e[i];
                    e[i + 1] = (r = hypot(f, g));
                    if (r == 0.0) { d[i + 1] -= p; e[m] = 0.0; break; }
                    s = f / r;
                    c = g / r;
                    g = d[i + 1] - p;
                    r = (d[i] - g) * s + 2.0 * c * b;
                    d[i + 1] = g + (p = s * r);
                    g = c * r - b;
                    for (k = 0; k < n; k++) {
                        f = Z(k, i + 1);
                        Z(k, i + 1) = s * Z(k, i) + c * f;
                        Z(k, i) = c * Z(k, i) - s * f;
                    }
                }
                if (r == 0.0 && i >= l) continue;
                d[l] -= p;
                e[l] = g;
                e[m] = 0.0;
            }
        } while (m != l);
    }
    return HYQ_OK;
#undef Z
}

typedef struct { double v; int i; } sh_ev;
static int sh_cmp_ev_desc(const void *a, const void *b) {
    const double x = ((const sh_ev *)a)->v, y = ((const sh_ev *)b)->v;
    return (x < y) - (x > y);
}

/* nearest unit-trace PSD matrix of the Hermitian rho [2 dim dim] (in place) */
static int sh_project_cptp(double *rho, size_t dim) {
    const int n2 = (int)(2 * dim);
    double *M, *d, *e, *lam, acc;
    sh_ev *ev;
    size_t i, j;
    int k, cnt, rc;
    M = (double *)malloc((size_t)n2 * (size_t)n2 * sizeof(double));
    d = (double *)malloc((size_t)n2 * sizeof(double));
    e = (double *)malloc((size_t)n2 * sizeof(double));
    lam = (double *)malloc((size_t)n2 * sizeof(double));
    ev = (sh_ev *)malloc((size_t)n2 * sizeof(sh_ev));
    if (!M || !d || !e || !lam || !ev) { free(M); free(d); free(e); free(lam); free(ev); return HYQ_E_MEMORY; }
    for (i = 0; i < dim; ++i)
        for (j = 0; j < dim; ++j) {
            /* symmetrize the Hermitian part: (A + A^dag) / 2 */
            const double re = 0.5 * (rho[2 * (i * dim + j)] + rho[2 * (j * dim + i)]);
            const double im = 0.5 * (rho[2 * (i * dim + j) + 1] - rho[2 * (j * dim + i) + 1]);
            M[i * (size_t)n2 + j] = re;              M[i * (size_t)n2 + j + dim] = -im;
            M[(i + dim) * (size_t)n2 + j] = im;      M[(i + dim) * (size_t)n2 + j + dim] = re;
        }
    sh_tred2(M, n2, d, e);
    rc = sh_tqli(d, e, n2, M);
    if (rc < 0) { free(M); free(d); free(e); free(lam); free(ev); return rc; }
    for (k = 0; k < n2; ++k) { ev[k].v = d[k]; ev[k].i = k; }
    qsort(ev, (size_t)n2, sizeof(sh_ev), sh_cmp_ev_desc);
    /* Smolin-Gambetta-Smith on the doubled spectrum (trace 2): identical to the complex projection */
    acc = 0.0; cnt = n2;
    while (cnt > 0 && ev[cnt - 1].v + acc / (double)cnt < 0.0) { acc += ev[cnt - 1].v; lam[cnt - 1] = 0.0; --cnt; }
    for (k = 0; k < cnt; ++k) lam[k] = ev[k].v + acc / (double)cnt;
    for (i = 0; i < dim; ++i)
        for (j = 0; j < dim; ++j) {
            double re = 0.0, im = 0.0;
            for (k = 0; k < n2; ++k) {
                const int c = ev[k].i;
                if (lam[k] == 0.0) continue;
                re += lam[k] * M[i * (size_t)n2 + (size_t)c] * M[j * (size_t)n2 + (size_t)c];
                im += lam[k] * M[(i + dim) * (size_t)n2 + (size_t)c] * M[j * (size_t)n2 + (size_t)c];
            }
            rho[2 * (i * dim + j)] = re;
            rho[2 * (i * dim + j) + 1] = im;
        }
    free(M); free(d); free(e); free(lam); free(ev);
    for (i = 0; i < 2 * dim * dim; ++i) if (!isfinite(rho[i])) return HYQ_E_NUMERIC;
    return HYQ_OK;
}

static int sh_check_subsys(const hyq_shadow_data *d, const int32_t *qs, int32_t m, int32_t mmax) {
    int32_t a, b;
    if (!qs || m < 1 || m > mmax) return HYQ_E_ARG;
    for (a = 0; a < m; ++a) {
        if (qs[a] < 0 || qs[a] >= d->n) return HYQ_E_ARG;
        for (b = 0; b < a; ++b) if (qs[a] == qs[b]) return HYQ_E_ARG;
    }
    return HYQ_OK;
}

int hyq_shadow_krdm(const hyq_shadow_data *d, const int32_t *qubits, int32_t k, int32_t project_cptp,
                    const hyq_shadow_est_options *opts, double *rho_out) {
    sh_est e;
    double *A;
    size_t P, N;
    int rc;
    int32_t a;
    if (!d || !rho_out || (project_cptp != 0 && project_cptp != 1)) return HYQ_E_ARG;
    rc = sh_check_subsys(d, qubits, k, 4);
    if (rc < 0) return rc;
    rc = sh_est_setup(d, opts, &e);
    if (rc < 0) return rc;
    N = (size_t)1 << (2 * k);
    A = (double *)calloc(2 * N, sizeof(double));
    if (!A) return HYQ_E_MEMORY;
    A[0] = 1.0;
    for (P = 1; P < N; ++P) {
        hyq_shadow_estimate est;
        hyq_pauli t;
        hyq_observable ob;
        t.x = 0; t.z = 0; t.coeff = 1.0;
        for (a = 0; a < k; ++a) {
            const size_t dg = (P >> (2 * a)) & 3u; /* 1 X, 2 Y, 3 Z */
            if (dg == 1 || dg == 2) t.x |= 1ULL << qubits[a];
            if (dg == 2 || dg == 3) t.z |= 1ULL << qubits[a];
        }
        ob.nterms = 1; ob.terms = &t;
        rc = hyq_shadow_estimate_observable(d, &ob, opts, &est);
        if (rc < 0) { free(A); return rc; }
        A[2 * P] = est.mean;
    }
    sh_pauli_to_matrix(A, k, rho_out);
    free(A);
    if (project_cptp) return sh_project_cptp(rho_out, (size_t)1 << k);
    return HYQ_OK;
}

/* ------------------------------------------------------------------ path (b) */
int hyq_shadow_snapshot_factors(const hyq_shadow_data *d, size_t snap_idx, uint64_t rep_idx,
                                double *factors_2x2_out) {
    size_t j;
    uint64_t cum = 0, key = 0;
    int32_t q;
    if (!d || !factors_2x2_out || snap_idx >= d->S || rep_idx >= d->reps) return HYQ_E_ARG;
    for (j = d->row_ptr[snap_idx]; j < d->row_ptr[snap_idx + 1]; ++j) {
        if (rep_idx < cum + d->counts[j]) { key = d->keys[j]; break; }
        cum += d->counts[j];
    }
    for (q = 0; q < d->n; ++q) {
        const int bs = d->bases[snap_idx * (size_t)d->n + (size_t)q];
        const double sg = ((key >> q) & 1ULL) ? -1.5 : 1.5; /* 3 s / 2 */
        double *f = factors_2x2_out + 8 * (size_t)q;
        memset(f, 0, 8 * sizeof(double));
        f[0] = 0.5; f[6] = 0.5;
        if (bs == HYQ_SHADOW_X) { f[2] = sg; f[4] = sg; }
        else if (bs == HYQ_SHADOW_Y) { f[3] = -sg; f[5] = sg; }
        else { f[0] += sg; f[6] -= sg; }
    }
    return HYQ_OK;
}

typedef struct { double p5[HYQ_SHADOW_MAX_QUBITS + 1], pm4[HYQ_SHADOW_MAX_QUBITS + 1]; } sh_pow;
static void sh_pow_init(sh_pow *p) {
    int i;
    p->p5[0] = 1.0; p->pm4[0] = 1.0;
    for (i = 1; i <= HYQ_SHADOW_MAX_QUBITS; ++i) { p->p5[i] = 5.0 * p->p5[i - 1]; p->pm4[i] = -4.0 * p->pm4[i - 1]; }
}

/* Tr(rho_s sigma_t) restricted to mask: rows s of a and t of b, reps-averaged */
static double sh_pair(const hyq_shadow_data *a, size_t s, const hyq_shadow_data *b, size_t t, uint64_t mask, const sh_pow *pw) {
    const uint64_t same = mask & ~(a->bx[s] ^ b->bx[t]) & ~(a->bz[s] ^ b->bz[t]);
    const int ndiff = sh_popc(mask ^ same), nsame = sh_popc(same);
    double sum = 0.0;
    size_t i, j;
    if (nsame == 0) return ldexp(1.0, -ndiff);
    for (i = a->row_ptr[s]; i < a->row_ptr[s + 1]; ++i) {
        const double ci = (double)a->counts[i];
        const uint64_t ki = a->keys[i];
        for (j = b->row_ptr[t]; j < b->row_ptr[t + 1]; ++j) {
            const int nneq = sh_popc((ki ^ b->keys[j]) & same);
            sum += ci * (double)b->counts[j] * pw->p5[nsame - nneq] * pw->pm4[nneq];
        }
    }
    return ldexp(sum, -ndiff) / ((double)a->reps * (double)b->reps);
}

static int sh_check_mask(const hyq_shadow_data *d, uint64_t mask) {
    return (mask != 0 && (mask & ~sh_lowmask(d->n)) == 0) ? HYQ_OK : HYQ_E_ARG;
}

/* Variance of the block-mean estimate for the degree-2 U-statistics (r022a Re-Strike #1, BLOCKER-02):
   between-block variance sum_b (U_b - mean U)^2 / (K (K - 1)) whenever a block is too small for a within-block
   estimate (within-block deviations vanish identically at n_b = 2), otherwise per-block jackknife variances V_b
   combined as sum_b V_b / K^2. INFINITY when no variance information exists. */
static double sh_between_var(const double *bm, size_t K) {
    double m = 0.0, v = 0.0; size_t b;
    if (K < 2) return INFINITY;
    for (b = 0; b < K; ++b) m += bm[b];
    m /= (double)K;
    for (b = 0; b < K; ++b) v += (bm[b] - m) * (bm[b] - m);
    return v / ((double)K * (double)(K - 1));
}

int hyq_shadow_purity(const hyq_shadow_data *d, uint64_t subsys_mask, int32_t mom_k, hyq_shadow_estimate *out) {
    sh_pow pw;
    double *bm, *h1, vj = 0.0;
    size_t K, b, s, t;
    uint64_t pairs = 0;
    if (!d || !out || mom_k < 1) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    if (sh_check_mask(d, subsys_mask) < 0) return HYQ_E_ARG;
    K = (size_t)mom_k;
    if (d->S < 2 * K) return HYQ_E_ARG; /* every block needs two distinct settings */
    sh_pow_init(&pw);
    bm = (double *)malloc(K * sizeof(double));
    h1 = (double *)calloc(d->S, sizeof(double));
    if (!bm || !h1) { free(bm); free(h1); return HYQ_E_MEMORY; }
    for (b = 0; b < K; ++b) {
        const size_t lo = sh_blo(d->S, K, b), hi = sh_blo(d->S, K, b + 1), nb = hi - lo;
        double acc = 0.0;
        for (s = lo; s < hi; ++s)
            for (t = s + 1; t < hi; ++t) { /* strictly distinct settings, never two shots of one setting */
                const double h = sh_pair(d, s, d, t, subsys_mask, &pw);
                acc += h; h1[s] += h; h1[t] += h;
            }
        bm[b] = acc / (0.5 * (double)nb * (double)(nb - 1));
        pairs += (uint64_t)nb * (uint64_t)(nb - 1) / 2;
        if (nb >= 3) { /* Sen / Hoeffding jackknife of one block: 4 (n - 1) / (n (n - 2)^2) sum_s (hbar_s - U_b)^2 */
            const double n = (double)nb; double ss = 0.0;
            for (s = lo; s < hi; ++s) { const double dv = h1[s] / (n - 1.0) - bm[b]; ss += dv * dv; }
            vj += 4.0 * (n - 1.0) / (n * (n - 2.0) * (n - 2.0)) * ss;
        }
    }
    if (d->S < 3) out->var_mean = INFINITY;                                   /* one pair: no variance information */
    else if (K >= 2 && d->S < 3 * K) out->var_mean = sh_between_var(bm, K);   /* some block has n_b = 2 */
    else out->var_mean = vj / ((double)K * (double)K);
    out->mean = sh_median(bm, K);
    out->hits = pairs;
    out->flags = d->flags;
    free(bm); free(h1);
    if (!isfinite(out->mean)) return HYQ_E_NUMERIC;
    sh_fill_ci(out, 0.05);
    return HYQ_OK;
}

int hyq_shadow_renyi2(const hyq_shadow_data *d, uint64_t subsys_mask, int32_t mom_k, int32_t clamp_physical,
                      hyq_shadow_renyi2_result *out) {
    int rc;
    double lo;
    if (!out) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    if (clamp_physical != 0 && clamp_physical != 1) return HYQ_E_ARG;
    rc = hyq_shadow_purity(d, subsys_mask, mom_k, &out->purity);
    if (rc < 0) return rc;
    out->purity_raw = out->purity.mean;
    out->purity_used = out->purity_raw;
    lo = ldexp(1.0, -sh_popc(subsys_mask));
    if (clamp_physical) {
        if (out->purity_used < lo) { out->purity_used = lo; out->was_clamped = 1; }
        if (out->purity_used > 1.0) { out->purity_used = 1.0; out->was_clamped = 1; }
    } else if (!(out->purity_raw > 0.0)) {
        out->s2_bits = INFINITY;
        return HYQ_E_NUMERIC;
    }
    out->s2_bits = out->purity_used >= 1.0 ? 0.0 : -log2(out->purity_used); /* never -0.0 */
    return HYQ_OK;
}

int hyq_shadow_overlap(const hyq_shadow_data *d_rho, const hyq_shadow_data *d_sigma, uint64_t subsys_mask,
                       int32_t mom_k, int32_t shared_bases_policy, hyq_shadow_estimate *out) {
    sh_pow pw;
    double *bm, *h10, *h01, *n10, *n01, vj = 0.0;
    size_t K, b, s, t;
    uint64_t pairs = 0;
    int shared;
    if (!d_rho || !d_sigma || !out || mom_k < 1) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    if (sh_check_mask(d_rho, subsys_mask) < 0 || sh_check_mask(d_sigma, subsys_mask) < 0) return HYQ_E_ARG;
    if (shared_bases_policy == HYQ_SHADOW_BASES_AUTO)
        shared = d_rho->S == d_sigma->S && d_rho->n == d_sigma->n &&
                 memcmp(d_rho->bases, d_sigma->bases, d_rho->S * (size_t)d_rho->n) == 0;
    else if (shared_bases_policy == HYQ_SHADOW_BASES_SHARED) shared = 1;
    else if (shared_bases_policy == HYQ_SHADOW_BASES_INDEPENDENT) shared = 0;
    else return HYQ_E_ARG;
    K = (size_t)mom_k;
    if (shared && (d_rho->S != d_sigma->S || d_rho->S < 2 * K)) return HYQ_E_ARG;
    if (d_rho->S < K || d_sigma->S < K) return HYQ_E_ARG;
    sh_pow_init(&pw);
    bm = (double *)malloc(K * sizeof(double));
    h10 = (double *)calloc(d_rho->S, sizeof(double)); n10 = (double *)calloc(d_rho->S, sizeof(double));
    h01 = (double *)calloc(d_sigma->S, sizeof(double)); n01 = (double *)calloc(d_sigma->S, sizeof(double));
    if (!bm || !h10 || !h01 || !n10 || !n01) { free(bm); free(h10); free(h01); free(n10); free(n01); return HYQ_E_MEMORY; }
    for (b = 0; b < K; ++b) {
        const size_t lr = sh_blo(d_rho->S, K, b), hr = sh_blo(d_rho->S, K, b + 1);
        const size_t ls = sh_blo(d_sigma->S, K, b), hs = sh_blo(d_sigma->S, K, b + 1);
        double acc = 0.0, np = 0.0;
        for (s = lr; s < hr; ++s)
            for (t = ls; t < hs; ++t) {
                double h;
                if (shared && s == t) continue; /* one basis draw: the diagonal pair is biased */
                h = sh_pair(d_rho, s, d_sigma, t, subsys_mask, &pw);
                acc += h; np += 1.0;
                h10[s] += h; n10[s] += 1.0; h01[t] += h; n01[t] += 1.0;
            }
        bm[b] = acc / np;
        pairs += (uint64_t)np;
        for (s = lr; s < hr; ++s) h10[s] = h10[s] / n10[s] - bm[b];
        for (t = ls; t < hs; ++t) h01[t] = h01[t] / n01[t] - bm[b];
        if (shared && hr - lr >= 3) {
            /* drop-one-setting jackknife (setting i removes rho_i and sigma_i):
               V_b = (n - 1) / (n (n - 2)^2) sum_i (d10_i + d01_i)^2 */
            const double n = (double)(hr - lr); double ss = 0.0;
            for (s = lr; s < hr; ++s) { const double dv = h10[s] + h01[s]; ss += dv * dv; }
            vj += (n - 1.0) / (n * (n - 2.0) * (n - 2.0)) * ss;
        } else if (!shared && hr - lr >= 2 && hs - ls >= 2) {
            /* two-sample U-statistic: sum d10^2 / (n_r (n_r - 1)) + sum d01^2 / (n_s (n_s - 1)) */
            const double nr = (double)(hr - lr), ns = (double)(hs - ls); double a = 0.0, c = 0.0;
            for (s = lr; s < hr; ++s) a += h10[s] * h10[s];
            for (t = ls; t < hs; ++t) c += h01[t] * h01[t];
            vj += a / (nr * (nr - 1.0)) + c / (ns * (ns - 1.0));
        }
    }
    if (shared) {
        if (d_rho->S < 3) out->var_mean = INFINITY;
        else if (K >= 2 && d_rho->S < 3 * K) out->var_mean = sh_between_var(bm, K);
        else out->var_mean = vj / ((double)K * (double)K);
    } else {
        /* a side with a single setting carries variance that no within-sample estimate sees: refuse a finite CI
           (stricter than "omit the 1-element side"; documented in the re-strike report) */
        if (d_rho->S < 2 || d_sigma->S < 2) out->var_mean = INFINITY;
        else if (K >= 2 && (d_rho->S < 2 * K || d_sigma->S < 2 * K)) out->var_mean = sh_between_var(bm, K);
        else out->var_mean = vj / ((double)K * (double)K);
    }
    out->mean = sh_median(bm, K);
    out->hits = pairs;
    out->flags = d_rho->flags | d_sigma->flags;
    free(bm); free(h10); free(h01); free(n10); free(n01);
    if (!isfinite(out->mean)) return HYQ_E_NUMERIC;
    sh_fill_ci(out, 0.05);
    return HYQ_OK;
}

int hyq_shadow_reconstruct_dense(const hyq_shadow_data *d, const int32_t *subsys_qubits, int32_t n_subsys,
                                 int32_t project_cptp, double *rho_out) {
    double *A, *val;
    size_t *idx, N, s, j, cnt, u;
    int32_t k;
    int rc;
    if (!d || !rho_out || (project_cptp != 0 && project_cptp != 1)) return HYQ_E_ARG;
    rc = sh_check_subsys(d, subsys_qubits, n_subsys, 10);
    if (rc < 0) return rc;
    N = (size_t)1 << (2 * n_subsys);
    A = (double *)calloc(2 * N, sizeof(double));
    idx = (size_t *)malloc(((size_t)1 << n_subsys) * sizeof(size_t));
    val = (double *)malloc(((size_t)1 << n_subsys) * sizeof(double));
    if (!A || !idx || !val) { free(A); free(idx); free(val); return HYQ_E_MEMORY; }
    for (s = 0; s < d->S; ++s) {
        const uint8_t *row = d->bases + s * (size_t)d->n;
        for (j = d->row_ptr[s]; j < d->row_ptr[s + 1]; ++j) {
            const double w = (double)d->counts[j] / ((double)d->reps * (double)d->S);
            /* the 2^m Pauli strings this shot supports: subsets of the subsystem, digit = measured basis */
            idx[0] = 0; val[0] = w; cnt = 1;
            for (k = 0; k < n_subsys; ++k) {
                const int q = subsys_qubits[k];
                const double sv = ((d->keys[j] >> q) & 1ULL) ? -3.0 : 3.0;
                const size_t dg = (size_t)row[q] << (2 * k);
                for (u = 0; u < cnt; ++u) { idx[cnt + u] = idx[u] + dg; val[cnt + u] = val[u] * sv; }
                cnt *= 2;
            }
            for (u = 0; u < cnt; ++u) A[2 * idx[u]] += val[u];
        }
    }
    free(idx); free(val);
    sh_pauli_to_matrix(A, n_subsys, rho_out);
    free(A);
    if (project_cptp) return sh_project_cptp(rho_out, (size_t)1 << n_subsys);
    return HYQ_OK;
}
