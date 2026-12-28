/* alg/src/cut.c - hyq/cut.h Track (b): Leiden multi-block horizontal gate cutting (Marshall-Gyurik-Dunjko
   arXiv:2203.13739, Marshall-Tura-Dunjko arXiv:2303.13422, Murris 2023) plus the multi-backend mux, and the private
   helpers shared with forge.c (cut_internal.h).

   Plan: cut ops g = 0 .. G-1 are the ops whose support spans >= 2 blocks, in ascending op index; each uses the pinned
   operator-Schmidt table of cut.h (branch 0 identity-dressed). Global branch i decodes mixed-radix little-endian.
   Block k's local branch index i|_k is the mixed-radix index over the cuts touching k (ascending g).
   Block circuits carry the GLOBAL parameter vector (nparams = circuit nparams), so every item of one evaluation
   shares the caller's theta pointer. Bodies: i|_k == j|_k -> n_k-qubit circuit; otherwise the (n_k + 1)-qubit Murris
   App. A cut-local Hadamard body (H(anc); uncut gates uncontrolled; differing cut sites emit V_j then C_anc(V_i V_j^dag)
   with the i^p phase as one 1Q gate on the ancilla), measured as X_anc (x) P (Re) and Y_anc (x) P (Im).
   Pure C99, no mutable global state. */
#include "cut_internal.h"
#include "grad_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =============================================================== small helpers */
int hyq__cu_popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }
int hyq__cu_ctz(uint64_t v) { int c = 0; if (!v) return 64; while (!(v & 1ULL)) { v >>= 1; ++c; } return c; }
uint64_t hyq__cu_mask(int32_t n) { return n <= 0 ? 0ULL : (n >= 64 ? ~0ULL : ((1ULL << n) - 1ULL)); }
uint64_t hyq__cu_mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
uint64_t hyq__cu_req_id(uint64_t seed, uint64_t counter) {
    uint64_t h = hyq__cu_mix(hyq__cu_mix(seed ^ 0x6375742d72657131ULL) ^ counter);
    return 1ULL + h % (UINT64_MAX - 3ULL);
}
size_t hyq__cu_mul(size_t a, size_t b) { return (a && b > SIZE_MAX / a) ? SIZE_MAX : a * b; }
uint64_t hyq__cu_mul64(uint64_t a, uint64_t b) { return (a && b > UINT64_MAX / a) ? UINT64_MAX : a * b; }
uint64_t hyq__cu_add64(uint64_t a, uint64_t b) { return (b > UINT64_MAX - a) ? UINT64_MAX : a + b; }

void hyq__cu_buf_free(hyq__cu_buf *b) { free(b->o); b->o = NULL; b->n = b->cap = 0; }

hyq_op *hyq__cu_push(hyq__cu_buf *b) {
    hyq_op *o;
    int r;
    if (b->rc < 0) return NULL;
    if (b->n == b->cap) {
        size_t nc = b->cap ? 2 * b->cap : 64;
        hyq_op *p;
        if (nc > HYQ__CU_MAX_OPS) { b->rc = HYQ_E_BUDGET; return NULL; }
        p = (hyq_op *)realloc(b->o, nc * sizeof(hyq_op));
        if (!p) { b->rc = HYQ_E_MEMORY; return NULL; }
        b->o = p; b->cap = nc;
    }
    o = &b->o[b->n++];
    memset(o, 0, sizeof(*o));
    o->q[0] = o->q[1] = -1;
    for (r = 0; r < 3; ++r) o->a[r].param = -1;
    return o;
}
void *hyq__cu_calloc2(size_t a, size_t b, size_t sz) {
    const size_t n = hyq__cu_mul(a ? a : 1, b ? b : 1);
    if (sz == 0 || n == SIZE_MAX || n > (size_t)PTRDIFF_MAX / sz) return NULL;
    return calloc(n, sz);
}
void hyq__cu_g1(hyq__cu_buf *b, int32_t gate, int32_t q) { hyq_op *o = hyq__cu_push(b); if (o) { o->gate = gate; o->q[0] = q; } }
void hyq__cu_g2(hyq__cu_buf *b, int32_t gate, int32_t q0, int32_t q1) {
    hyq_op *o = hyq__cu_push(b);
    if (o) { o->gate = gate; o->q[0] = q0; o->q[1] = q1; }
}
int hyq__cu_finish(hyq__cu_buf *b, int32_t nq, int32_t nparams, hyq_owned_circuit **out) {
    hyq_circuit c;
    int rc;
    *out = NULL;
    if (b->rc < 0) { rc = b->rc; hyq__cu_buf_free(b); return rc; }
    c.id = 1; c.nqubits = nq; c.nparams = nparams; c.nops = b->n; c.ops = b->o;
    rc = hyq_owned_circuit_new(&c, out);
    hyq__cu_buf_free(b);
    return rc;
}

/* =============================================================== Hermitian Jacobi */
int hyq__cu_herm_eig(size_t n, const double *re, const double *im, double *w, double *vre, double *vim) {
    double *ar = NULL, *ai = NULL, *ur = NULL, *ui = NULL, mx = 0.0;
    size_t i, j, k, sweep, nn;
    if (n == 0) return HYQ_OK;
    if (!re || !w) return HYQ_E_ARG;
    nn = hyq__cu_mul(n, n);
    if (nn == SIZE_MAX || nn > ((size_t)1 << 28)) return HYQ_E_BUDGET;
    ar = (double *)calloc(nn, sizeof(double)); ai = (double *)calloc(nn, sizeof(double));
    ur = (double *)calloc(nn, sizeof(double)); ui = (double *)calloc(nn, sizeof(double));
    if (!ar || !ai || !ur || !ui) { free(ar); free(ai); free(ur); free(ui); return HYQ_E_MEMORY; }
    for (i = 0; i < nn; ++i) {
        const double x = re[i], y = im ? im[i] : 0.0;
        if (!isfinite(x) || !isfinite(y)) { free(ar); free(ai); free(ur); free(ui); return HYQ_E_NUMERIC; }
        if (fabs(x) > mx) mx = fabs(x);
        if (fabs(y) > mx) mx = fabs(y);
    }
    for (i = 0; i < n; ++i) ur[i * n + i] = 1.0;
    if (mx > 0.0) {
        for (i = 0; i < n; ++i) /* Hermitian part, scale-normalized (Trap #30) */
            for (j = 0; j < n; ++j) {
                ar[i * n + j] = 0.5 * (re[i * n + j] / mx + re[j * n + i] / mx);
                ai[i * n + j] = im ? 0.5 * (im[i * n + j] / mx - im[j * n + i] / mx) : 0.0;
            }
        for (sweep = 0; sweep < 100; ++sweep) {
            double off = 0.0;
            int rotated = 0;
            for (i = 0; i < n; ++i) for (j = i + 1; j < n; ++j) off += ar[i * n + j] * ar[i * n + j] + ai[i * n + j] * ai[i * n + j];
            if (!(off > 1e-60)) break;
            for (i = 0; i + 1 < n; ++i)
                for (j = i + 1; j < n; ++j) {
                    const size_t p = i, q = j;
                    double apr = ar[p * n + q], api = ai[p * n + q], ab = hypot(apr, api), er, ei, th, t, c, s;
                    if (!(ab > 1e-30)) continue; /* Trap #33: subnormal pivots are skipped */
                    er = apr / ab; ei = -api / ab;  /* e^{-i phi}: column q *= e^{-i phi}, row q *= e^{+i phi} */
                    for (k = 0; k < n; ++k) {
                        double xr = ar[k * n + q], xi = ai[k * n + q];
                        ar[k * n + q] = xr * er - xi * ei; ai[k * n + q] = xr * ei + xi * er;
                        xr = ur[k * n + q]; xi = ui[k * n + q];
                        ur[k * n + q] = xr * er - xi * ei; ui[k * n + q] = xr * ei + xi * er;
                    }
                    for (k = 0; k < n; ++k) {
                        const double xr = ar[q * n + k], xi = ai[q * n + k];
                        ar[q * n + k] = xr * er + xi * ei; ai[q * n + k] = -xr * ei + xi * er;
                    }
                    ar[p * n + q] = ab; ai[p * n + q] = 0.0; ar[q * n + p] = ab; ai[q * n + p] = 0.0;
                    ai[q * n + q] = 0.0;
                    th = (ar[q * n + q] - ar[p * n + p]) / (2.0 * ab);
                    t = (th >= 0.0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
                    c = 1.0 / sqrt(t * t + 1.0); s = t * c;
                    for (k = 0; k < n; ++k) { /* A J (columns p, q) */
                        const double pr = ar[k * n + p], pi = ai[k * n + p], qr = ar[k * n + q], qi = ai[k * n + q];
                        ar[k * n + p] = c * pr - s * qr; ai[k * n + p] = c * pi - s * qi;
                        ar[k * n + q] = s * pr + c * qr; ai[k * n + q] = s * pi + c * qi;
                    }
                    for (k = 0; k < n; ++k) { /* J^T (rows p, q) */
                        const double pr = ar[p * n + k], pi = ai[p * n + k], qr = ar[q * n + k], qi = ai[q * n + k];
                        ar[p * n + k] = c * pr - s * qr; ai[p * n + k] = c * pi - s * qi;
                        ar[q * n + k] = s * pr + c * qr; ai[q * n + k] = s * pi + c * qi;
                    }
                    for (k = 0; k < n; ++k) {
                        const double pr = ur[k * n + p], pi = ui[k * n + p], qr = ur[k * n + q], qi = ui[k * n + q];
                        ur[k * n + p] = c * pr - s * qr; ui[k * n + p] = c * pi - s * qi;
                        ur[k * n + q] = s * pr + c * qr; ui[k * n + q] = s * pi + c * qi;
                    }
                    ar[p * n + q] = ar[q * n + p] = 0.0; ai[p * n + q] = ai[q * n + p] = 0.0;
                    ai[p * n + p] = ai[q * n + q] = 0.0;
                    rotated = 1;
                }
            if (!rotated) break;
        }
    }
    { /* sort ascending (selection sort keeps it simple; n <= a few thousand) */
        size_t *ord = (size_t *)malloc(n * sizeof(size_t));
        if (!ord) { free(ar); free(ai); free(ur); free(ui); return HYQ_E_MEMORY; }
        for (i = 0; i < n; ++i) ord[i] = i;
        for (i = 0; i < n; ++i) {
            size_t b = i;
            for (j = i + 1; j < n; ++j) if (ar[ord[j] * n + ord[j]] < ar[ord[b] * n + ord[b]]) b = j;
            k = ord[i]; ord[i] = ord[b]; ord[b] = k;
        }
        for (i = 0; i < n; ++i) {
            w[i] = ar[ord[i] * n + ord[i]] * mx;
            for (j = 0; j < n; ++j) {
                if (vre) vre[i * n + j] = ur[j * n + ord[i]];
                if (vim) vim[i * n + j] = ui[j * n + ord[i]];
            }
        }
        free(ord);
    }
    free(ar); free(ai); free(ur); free(ui);
    for (i = 0; i < n; ++i) if (!isfinite(w[i])) return HYQ_E_NUMERIC;
    return HYQ_OK;
}

/* =============================================================== measurement sets */
static size_t qwc_groups(const uint64_t *x, const uint64_t *z, size_t n, int group, uint64_t *gx, uint64_t *gz, size_t *gof) {
    size_t t, g, C = 0;
    for (t = 0; t < n; ++t) {
        const uint64_t tx = x[t], tz = z[t], ts = tx | tz;
        g = C;
        if (group)
            for (g = 0; g < C; ++g) {
                const uint64_t ov = ts & (gx[g] | gz[g]);
                if ((((tx ^ gx[g]) | (tz ^ gz[g])) & ov) == 0) break;
            }
        if (g == C) { gx[C] = 0; gz[C] = 0; ++C; }
        gx[g] |= tx; gz[g] |= tz; gof[t] = g;
    }
    return C;
}

/* basis tail of exact width nq (X -> H, Y -> SDG then H); NULL when the clique is diagonal already */
static int basis_tail(int32_t nq, uint64_t gx, uint64_t gz, hyq_owned_circuit **out) {
    hyq__cu_buf b = {NULL, 0, 0, 0};
    int32_t q;
    *out = NULL;
    if (gx == 0) return HYQ_OK;
    for (q = 0; q < nq; ++q) {
        const uint64_t bit = 1ULL << q;
        if (!(gx & bit)) continue;
        if (gz & bit) hyq__cu_g1(&b, HYQ_SDG, q);
        hyq__cu_g1(&b, HYQ_H, q);
    }
    return hyq__cu_finish(&b, nq, 0, out);
}

void hyq__cu_mset_free(hyq__cu_mset *m) {
    size_t c;
    if (!m) return;
    if (m->tails) for (c = 0; c < m->C; ++c) hyq_owned_circuit_destroy(m->tails[c]);
    free(m->px); free(m->pz); free(m->slot); free(m->item); free(m->tails); free(m->nobs); free(m->obs);
    free(m->ooff); free(m->terms); free(m->gstart); free(m->gcount); free(m->mem); free(m->pairoff);
    memset(m, 0, sizeof(*m));
}

int hyq__cu_mset_init(hyq__cu_mset *m, int32_t nq, const uint64_t *x, const uint64_t *z, size_t np, int group,
                      uint64_t shots, int32_t fold) {
    size_t a, c, nn = 0, nobs_tot = 0, *nid = NULL, *gof = NULL, *cnt = NULL;
    uint64_t *xs = NULL, *zs = NULL, *gx = NULL, *gz = NULL;
    int rc = HYQ_E_MEMORY;
    memset(m, 0, sizeof(*m));
    m->nq = nq; m->fold = fold; m->shots = shots; m->np = np;
    m->px = (uint64_t *)calloc(np ? np : 1, sizeof(uint64_t)); m->pz = (uint64_t *)calloc(np ? np : 1, sizeof(uint64_t));
    m->slot = (size_t *)calloc(np ? np : 1, sizeof(size_t)); m->item = (size_t *)calloc(np ? np : 1, sizeof(size_t));
    nid = (size_t *)calloc(np ? np : 1, sizeof(size_t));
    if (!m->px || !m->pz || !m->slot || !m->item || !nid) goto fail;
    for (a = 0; a < np; ++a) {
        m->px[a] = x[a]; m->pz[a] = z[a]; m->slot[a] = SIZE_MAX; m->item[a] = SIZE_MAX;
        if ((x[a] | z[a]) != 0) nid[nn++] = a;
    }
    if (nn == 0) { free(nid); return HYQ_OK; }
    xs = (uint64_t *)calloc(nn, sizeof(uint64_t)); zs = (uint64_t *)calloc(nn, sizeof(uint64_t));
    gx = (uint64_t *)calloc(nn, sizeof(uint64_t)); gz = (uint64_t *)calloc(nn, sizeof(uint64_t));
    gof = (size_t *)calloc(nn, sizeof(size_t));
    if (!xs || !zs || !gx || !gz || !gof) goto fail;
    for (a = 0; a < nn; ++a) { xs[a] = x[nid[a]]; zs[a] = z[nid[a]]; }
    if (shots == 0) { m->C = 1; for (a = 0; a < nn; ++a) gof[a] = 0; }
    else m->C = qwc_groups(xs, zs, nn, group, gx, gz, gof);
    m->tails = (hyq_owned_circuit **)calloc(m->C, sizeof(hyq_owned_circuit *));
    m->nobs = (size_t *)calloc(m->C, sizeof(size_t)); m->ooff = (size_t *)calloc(m->C, sizeof(size_t));
    m->gstart = (size_t *)calloc(m->C, sizeof(size_t)); m->gcount = (size_t *)calloc(m->C, sizeof(size_t));
    m->pairoff = (size_t *)calloc(m->C, sizeof(size_t)); m->mem = (size_t *)calloc(nn, sizeof(size_t));
    cnt = (size_t *)calloc(m->C + 1, sizeof(size_t));
    if (!m->tails || !m->nobs || !m->ooff || !m->gstart || !m->gcount || !m->pairoff || !m->mem || !cnt) goto fail;
    for (a = 0; a < nn; ++a) m->gcount[gof[a]]++;
    for (c = 0; c < m->C; ++c) {
        const size_t g = m->gcount[c];
        m->gstart[c] = c ? m->gstart[c - 1] + m->gcount[c - 1] : 0;
        m->nobs[c] = g;
        m->pairoff[c] = SIZE_MAX;
        if (shots > 0 && g >= 2 && g <= HYQ__CU_COV_MAX_GROUP) { m->pairoff[c] = g; m->nobs[c] += g * (g - 1) / 2; }
        m->ooff[c] = nobs_tot;
        nobs_tot += m->nobs[c];
    }
    for (a = 0; a < nn; ++a) {
        const size_t g = gof[a], t = cnt[g]++;
        m->mem[m->gstart[g] + t] = nid[a];
        m->slot[nid[a]] = t; m->item[nid[a]] = g;
    }
    m->terms = (hyq_pauli *)calloc(nobs_tot, sizeof(hyq_pauli));
    m->obs = (hyq_observable *)calloc(nobs_tot, sizeof(hyq_observable));
    if (!m->terms || !m->obs) goto fail;
    for (c = 0; c < m->C; ++c) {
        const size_t g = m->gcount[c], *mm = m->mem + m->gstart[c], o0 = m->ooff[c];
        size_t t, u, k = 0;
        for (t = 0; t < g; ++t) {
            hyq_pauli *tp = &m->terms[o0 + t];
            if (shots == 0) { tp->x = m->px[mm[t]]; tp->z = m->pz[mm[t]]; }
            else { tp->x = 0; tp->z = m->px[mm[t]] | m->pz[mm[t]]; }
            tp->coeff = 1.0;
        }
        if (m->pairoff[c] != SIZE_MAX)
            for (t = 0; t < g; ++t)
                for (u = t + 1; u < g; ++u, ++k) {
                    hyq_pauli *tp = &m->terms[o0 + g + k];
                    tp->x = 0; tp->z = (m->px[mm[t]] | m->pz[mm[t]]) ^ (m->px[mm[u]] | m->pz[mm[u]]); tp->coeff = 1.0;
                }
        for (t = 0; t < m->nobs[c]; ++t) { m->obs[o0 + t].nterms = 1; m->obs[o0 + t].terms = &m->terms[o0 + t]; }
        if (shots > 0 && (rc = basis_tail(nq, gx[c], gz[c], &m->tails[c])) < 0) goto fail;
    }
    rc = HYQ_OK;
fail:
    free(nid); free(xs); free(zs); free(gx); free(gz); free(gof); free(cnt);
    if (rc < 0) hyq__cu_mset_free(m);
    return rc;
}

void hyq__cu_mset_fill(const hyq__cu_mset *m, hyq_item *items, const hyq_circuit *body, const double *theta) {
    size_t c;
    for (c = 0; c < m->C; ++c) {
        hyq_item *it = &items[c];
        memset(it, 0, sizeof(*it));
        it->circuit = body; it->theta = theta;
        it->tail = m->tails[c] ? hyq_owned_circuit_get(m->tails[c]) : NULL;
        it->kind = HYQ_AVERAGES; it->fold = m->fold; it->shots = m->shots;
        it->nobs = m->nobs[c]; it->obs = m->obs + m->ooff[c];
    }
}

int hyq__cu_mset_read(const hyq__cu_mset *m, const hyq_result *res, double *mean, double *cov, uint32_t *flags) {
    size_t a, c, t, u;
    if (cov) memset(cov, 0, hyq__cu_mul(m->np, m->np) * sizeof(double));
    for (a = 0; a < m->np; ++a) if (m->slot[a] == SIZE_MAX) mean[a] = 1.0;
    for (c = 0; c < m->C; ++c) {
        const hyq_result *r = &res[c];
        const size_t g = m->gcount[c], *mm = m->mem + m->gstart[c];
        if (r->status < 0) return r->status;
        if (!r->mean) return HYQ_E_NUMERIC;
        if (m->shots > 0 && !r->var) return HYQ_E_NUMERIC;
        for (t = 0; t < m->nobs[c]; ++t) {
            if (!isfinite(r->mean[t])) return HYQ_E_NUMERIC;
            if (r->var && !(isfinite(r->var[t]) && r->var[t] >= 0.0)) return HYQ_E_NUMERIC;
        }
        if (flags) *flags |= r->flags;
        for (t = 0; t < g; ++t) {
            mean[mm[t]] = r->mean[t];
            if (cov && m->shots > 0) cov[mm[t] * m->np + mm[t]] = r->var[t];
        }
        if (cov && m->shots > 0 && m->pairoff[c] != SIZE_MAX) {
            size_t k = 0;
            for (t = 0; t < g; ++t)
                for (u = t + 1; u < g; ++u, ++k) {
                    const double ma = r->mean[t], mb = r->mean[u], mab = r->mean[g + k];
                    const double da = 1.0 - ma * ma, db = 1.0 - mb * mb;
                    double rho = 0.0, cv;
                    if (da > 1e-300 && db > 1e-300) rho = (mab - ma * mb) / sqrt(da * db);
                    if (!(rho == rho)) rho = 0.0;
                    if (rho > 1.0) rho = 1.0;
                    if (rho < -1.0) rho = -1.0;
                    cv = rho * sqrt(r->var[t] * r->var[u]);
                    cov[mm[t] * m->np + mm[u]] = cv; cov[mm[u] * m->np + mm[t]] = cv;
                }
        }
    }
    return HYQ_OK;
}

/* =============================================================== backend hygiene */
int hyq__cu_backend_ok(const hyq_backend *b) { return b && b->abi == HYQ_ABI && b->run && b->error; }

int hyq__cu_reply_ok(const hyq_reply *rep, const hyq_request *req) {
    if (!rep || rep->request_id != req->id || rep->nitems != req->nitems || (rep->nitems && !rep->results)) return 0;
    if (!isfinite(rep->cost.seconds) || rep->cost.seconds < 0.0) return 0;
    return 1;
}

int hyq__cu_run(hyq_backend *b, const hyq_request *req, const hyq_reply **rep, char *err, size_t errcap) {
    int rc;
    size_t i;
    *rep = NULL;
    if (!hyq__cu_backend_ok(b)) { snprintf(err, errcap, "backend is NULL or not HYQ_ABI %d", HYQ_ABI); return HYQ_E_ARG; }
    rc = b->run(b->self, req, rep);
    if (rc < 0) {
        const char *e = b->error(b->self);
        snprintf(err, errcap, "backend run failed (%d): %.300s", rc, e ? e : "");
        *rep = NULL;
        return rc;
    }
    if (!hyq__cu_reply_ok(*rep, req)) { snprintf(err, errcap, "backend reply does not match the request or has invalid cost"); *rep = NULL; return HYQ_E_BACKEND; }
    for (i = 0; i < req->nitems; ++i)
        if ((*rep)->results[i].status < 0) {
            snprintf(err, errcap, "backend item %lu failed with status %d", (unsigned long)i, (int)(*rep)->results[i].status);
            rc = (*rep)->results[i].status;
            *rep = NULL;
            return rc;
        }
    return HYQ_OK;
}

void hyq__cu_cost_add(hyq_cost *acc, const hyq_cost *c) {
    acc->circuits = hyq__cu_add64(acc->circuits, c->circuits);
    acc->shots = hyq__cu_add64(acc->shots, c->shots);
    acc->two_qubit_gates = hyq__cu_add64(acc->two_qubit_gates, c->two_qubit_gates);
    acc->seconds += c->seconds;
}

/* =============================================================== trace-operator spectrum */
int hyq__cu_psd_spectrum(size_t T, const double *Gre, const double *Gim, const double *Atil, int exact,
                         hyq__cu_spec *out, double *xre, double *xim) {
    const size_t TT = hyq__cu_mul(T, T);
    double *mu = NULL, *vr = NULL, *vi = NULL, *lr = NULL, *li = NULL, *hr = NULL, *hi = NULL, *tr = NULL, *ti = NULL;
    double *lam = NULL, *ur = NULL, *ui = NULL, s = 0.0, tol;
    size_t i, j, a, b;
    int rc = HYQ_E_MEMORY;
    memset(out, 0, sizeof(*out));
    if (T == 0 || TT == SIZE_MAX) return HYQ_E_ARG;
    for (i = 0; i < TT; ++i) {
        const double h = hypot(Gre[i], Gim ? Gim[i] : 0.0);
        if (!isfinite(h)) return HYQ_E_NUMERIC;
        if (h > s) s = h;
    }
    for (i = 0; i < T; ++i) for (j = 0; j < T; ++j) {
        out->trace += Atil[i * T + j] * Gre[j * T + i];
        if (!isfinite(Atil[i * T + j])) return HYQ_E_NUMERIC;
    }
    if (s == 0.0) { if (xre) memset(xre, 0, T * sizeof(double)); if (xim) memset(xim, 0, T * sizeof(double)); return HYQ_OK; }
    mu = (double *)calloc(T, sizeof(double)); lam = (double *)calloc(T, sizeof(double));
    vr = (double *)calloc(TT, sizeof(double)); vi = (double *)calloc(TT, sizeof(double));
    lr = (double *)calloc(TT, sizeof(double)); li = (double *)calloc(TT, sizeof(double));
    hr = (double *)calloc(TT, sizeof(double)); hi = (double *)calloc(TT, sizeof(double));
    tr = (double *)calloc(TT, sizeof(double)); ti = (double *)calloc(TT, sizeof(double));
    ur = (double *)calloc(TT, sizeof(double)); ui = (double *)calloc(TT, sizeof(double));
    if (!mu || !lam || !vr || !vi || !lr || !li || !hr || !hi || !tr || !ti || !ur || !ui) goto done;
    for (i = 0; i < TT; ++i) { tr[i] = Gre[i] / s; ti[i] = Gim ? Gim[i] / s : 0.0; }
    if ((rc = hyq__cu_herm_eig(T, tr, ti, mu, vr, vi)) < 0) goto done;
    out->gram_min = mu[0] * s; out->gram_max = mu[T - 1] * s;
    tol = 1e-13 * (mu[T - 1] > 0.0 ? mu[T - 1] : 0.0);
    if (exact && mu[0] < -tol) { rc = HYQ_E_NUMERIC; goto done; }
    for (a = 0; a < T; ++a) {
        double m = mu[a];
        if (m < 0.0) { m = 0.0; out->clipped++; }
        mu[a] = m;
        for (i = 0; i < T; ++i) { lr[i * T + a] = vr[a * T + i] * sqrt(m); li[i * T + a] = vi[a * T + i] * sqrt(m); }
    }
    /* t = Atil L, h = L^dag t (normalized units) */
    for (i = 0; i < T; ++i) for (b = 0; b < T; ++b) {
        double sr = 0.0, si = 0.0;
        for (j = 0; j < T; ++j) { sr += Atil[i * T + j] * lr[j * T + b]; si += Atil[i * T + j] * li[j * T + b]; }
        tr[i * T + b] = sr; ti[i * T + b] = si;
    }
    for (a = 0; a < T; ++a) for (b = 0; b < T; ++b) {
        double sr = 0.0, si = 0.0;
        for (i = 0; i < T; ++i) {
            sr += lr[i * T + a] * tr[i * T + b] + li[i * T + a] * ti[i * T + b];
            si += lr[i * T + a] * ti[i * T + b] - li[i * T + a] * tr[i * T + b];
        }
        hr[a * T + b] = sr; hi[a * T + b] = si;
    }
    if ((rc = hyq__cu_herm_eig(T, hr, hi, lam, ur, ui)) < 0) goto done;
    out->min_eig = lam[0] * s; out->max_eig = lam[T - 1] * s;
    for (a = 0; a < T; ++a) if (lam[a] < 0.0) out->neg_mass += -lam[a] * s;
    if (xre || xim) { /* x = V diag(1 / sqrt(mu+)) V^dag-free: x = sum_a v_a (u_a / sqrt(mu_a)) / sqrt(s) */
        for (i = 0; i < T; ++i) {
            double sr = 0.0, si = 0.0;
            for (a = 0; a < T; ++a) {
                double cr, ci;
                if (!(mu[a] > 0.0)) continue;
                cr = ur[0 * T + a] / sqrt(mu[a]); ci = ui[0 * T + a] / sqrt(mu[a]);
                sr += vr[a * T + i] * cr - vi[a * T + i] * ci;
                si += vr[a * T + i] * ci + vi[a * T + i] * cr;
            }
            if (xre) xre[i] = sr / sqrt(s);
            if (xim) xim[i] = si / sqrt(s);
        }
    }
    rc = HYQ_OK;
done:
    free(mu); free(lam); free(vr); free(vi); free(lr); free(li); free(hr); free(hi); free(tr); free(ti); free(ur); free(ui);
    return rc;
}

/* =============================================================== plan */
struct hyq_cut_plan {
    int32_t n, K, nparams;
    int32_t *qblock;            /* [n] */
    int32_t *local;             /* [n] index of qubit inside its block */
    int32_t *nk;                /* [K] */
    hyq_owned_circuit *src;     /* owned copy */
    int32_t *opblock;           /* [nops] block of a local op, -1 for cut ops */
    size_t G;                   /* cut ops */
    size_t *gop;                /* [G] op index */
    int32_t *S;                 /* [G] */
    uint64_t *stride;           /* [G] global strides (saturating) */
    uint64_t T;                 /* saturating */
    int t_ok;                   /* T fits (no saturation anywhere) */
    size_t *gk_off, *gk;        /* cuts touching block k: gk[gk_off[k] .. gk_off[k+1]) ascending */
    uint64_t *lstride;          /* [same layout] local strides */
    uint64_t *Tk;               /* [K] */
};

static int is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }

static uint64_t op_support(const hyq_op *o) {
    uint64_t m = 0;
    if (o->gate == HYQ_PAULI_ROT) return o->x | o->z;
    if (o->q[0] >= 0 && o->q[0] < 64) m |= 1ULL << o->q[0];
    if (is2q(o->gate) && o->q[1] >= 0 && o->q[1] < 64) m |= 1ULL << o->q[1];
    return m;
}

void hyq_cut_plan_destroy(hyq_cut_plan *p) {
    if (!p) return;
    hyq_owned_circuit_destroy(p->src);
    free(p->qblock); free(p->local); free(p->nk); free(p->opblock); free(p->gop); free(p->S); free(p->stride);
    free(p->gk_off); free(p->gk); free(p->lstride); free(p->Tk);
    free(p);
}

int hyq_cut_plan_new(const hyq_circuit *c, int32_t nblocks, const int32_t *qubit_block, hyq_cut_plan **out) {
    hyq_cut_plan *p;
    const hyq_circuit *sc;
    size_t i, g;
    int32_t q, k;
    int rc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!c || !qubit_block || c->nqubits < 2 || c->nqubits > HYQ_CUT_MAX_QUBITS || nblocks < 2 ||
        nblocks > HYQ_CUT_MAX_BLOCKS || nblocks > c->nqubits)
        return HYQ_E_ARG;
    for (q = 0; q < c->nqubits; ++q) if (qubit_block[q] < 0 || qubit_block[q] >= nblocks) return HYQ_E_ARG;
    p = (hyq_cut_plan *)calloc(1, sizeof(*p));
    if (!p) return HYQ_E_MEMORY;
    if ((rc = hyq_owned_circuit_new(c, &p->src)) < 0) { free(p); return rc; }
    sc = hyq_owned_circuit_get(p->src);
    p->n = sc->nqubits; p->K = nblocks; p->nparams = sc->nparams;
    p->qblock = (int32_t *)calloc((size_t)p->n, sizeof(int32_t)); p->local = (int32_t *)calloc((size_t)p->n, sizeof(int32_t));
    p->nk = (int32_t *)calloc((size_t)nblocks, sizeof(int32_t)); p->opblock = (int32_t *)calloc(sc->nops ? sc->nops : 1, sizeof(int32_t));
    p->gop = (size_t *)calloc(sc->nops ? sc->nops : 1, sizeof(size_t)); p->S = (int32_t *)calloc(sc->nops ? sc->nops : 1, sizeof(int32_t));
    p->stride = (uint64_t *)calloc(sc->nops ? sc->nops : 1, sizeof(uint64_t));
    p->Tk = (uint64_t *)calloc((size_t)nblocks, sizeof(uint64_t)); p->gk_off = (size_t *)calloc((size_t)nblocks + 1, sizeof(size_t));
    if (!p->qblock || !p->local || !p->nk || !p->opblock || !p->gop || !p->S || !p->stride || !p->Tk || !p->gk_off) { hyq_cut_plan_destroy(p); return HYQ_E_MEMORY; }
    for (q = 0; q < p->n; ++q) { p->qblock[q] = qubit_block[q]; p->local[q] = p->nk[qubit_block[q]]++; }
    for (k = 0; k < nblocks; ++k) if (p->nk[k] == 0) { hyq_cut_plan_destroy(p); return HYQ_E_ARG; }
    p->T = 1; p->t_ok = 1;
    for (i = 0; i < sc->nops; ++i) {
        const hyq_op *o = &sc->ops[i];
        const uint64_t sup = op_support(o);
        uint32_t bm = 0;
        for (q = 0; q < p->n; ++q) if (sup & (1ULL << q)) bm |= 1u << p->qblock[q];
        if (hyq__cu_popc(bm) <= 1) { p->opblock[i] = bm ? hyq__cu_ctz(bm) : 0; continue; }
        if (!(o->gate == HYQ_CX || o->gate == HYQ_CZ || o->gate == HYQ_RZZ || o->gate == HYQ_ECR || o->gate == HYQ_SWAP ||
              o->gate == HYQ_PAULI_ROT)) { hyq_cut_plan_destroy(p); return HYQ_E_UNSUPPORTED; }
        p->opblock[i] = -1;
        g = p->G++;
        p->gop[g] = i;
        p->S[g] = o->gate == HYQ_SWAP ? 4 : 2;
        p->stride[g] = p->T;
        if (p->T > UINT64_MAX / (uint64_t)p->S[g]) { p->T = UINT64_MAX; p->t_ok = 0; }
        else if (p->t_ok) p->T *= (uint64_t)p->S[g];
    }
    { /* per-block cut lists */
        size_t tot = 0, *cnt;
        for (g = 0; g < p->G; ++g) {
            const uint64_t sup = op_support(&sc->ops[p->gop[g]]);
            uint32_t bm = 0;
            for (q = 0; q < p->n; ++q) if (sup & (1ULL << q)) bm |= 1u << p->qblock[q];
            for (k = 0; k < nblocks; ++k) if (bm & (1u << k)) { p->gk_off[k + 1]++; ++tot; }
        }
        for (k = 0; k < nblocks; ++k) p->gk_off[k + 1] += p->gk_off[k];
        p->gk = (size_t *)calloc(tot ? tot : 1, sizeof(size_t)); p->lstride = (uint64_t *)calloc(tot ? tot : 1, sizeof(uint64_t));
        cnt = (size_t *)calloc((size_t)nblocks, sizeof(size_t));
        if (!p->gk || !p->lstride || !cnt) { free(cnt); hyq_cut_plan_destroy(p); return HYQ_E_MEMORY; }
        for (g = 0; g < p->G; ++g) {
            const uint64_t sup = op_support(&sc->ops[p->gop[g]]);
            uint32_t bm = 0;
            for (q = 0; q < p->n; ++q) if (sup & (1ULL << q)) bm |= 1u << p->qblock[q];
            for (k = 0; k < nblocks; ++k) if (bm & (1u << k)) p->gk[p->gk_off[k] + cnt[k]++] = g;
        }
        free(cnt);
        for (k = 0; k < nblocks; ++k) {
            uint64_t t = 1;
            for (i = p->gk_off[k]; i < p->gk_off[k + 1]; ++i) {
                p->lstride[i] = t;
                t = hyq__cu_mul64(t, (uint64_t)p->S[p->gk[i]]);
            }
            p->Tk[k] = t;
        }
    }
    *out = p;
    return HYQ_OK;
}

int hyq_cut_plan_inspect(const hyq_cut_plan *p, hyq_cut_plan_info *info, int32_t *block_qubits_out, uint64_t *block_branches_out) {
    int32_t k;
    if (!p || !info) return HYQ_E_ARG;
    memset(info, 0, sizeof(*info));
    info->nqubits = p->n; info->nblocks = p->K;
    info->ncut_ops = p->G;
    info->total_branches = p->T;
    info->full_cpm_terms = hyq__cu_mul64(p->T, p->T);
    for (k = 0; k < p->K; ++k) {
        const uint64_t tk = p->Tk[k];
        const int32_t ex = p->nk[k] + (tk > 1 ? 1 : 0);
        size_t d;
        if (p->nk[k] > info->max_block_qubits) info->max_block_qubits = p->nk[k];
        if (ex > info->max_exec_qubits) info->max_exec_qubits = ex;
        if (tk == UINT64_MAX || tk > (uint64_t)(SIZE_MAX - 1) || (tk + 1) / 2 > SIZE_MAX / (tk | 1)) d = SIZE_MAX;
        else d = (size_t)((tk % 2 == 0) ? (tk / 2) * (tk + 1) : tk * ((tk + 1) / 2));
        if (info->deduplicated_subcircuits == SIZE_MAX || d > SIZE_MAX - info->deduplicated_subcircuits) info->deduplicated_subcircuits = SIZE_MAX;
        else info->deduplicated_subcircuits += d;
        if (block_qubits_out) block_qubits_out[k] = p->nk[k];
        if (block_branches_out) block_branches_out[k] = tk;
    }
    return HYQ_OK;
}

/* ---- branch factors (pinned cut.h table) ---- */
typedef struct { double re, im; } cplx;
static cplx cmul(cplx a, cplx b) { cplx r; r.re = a.re * b.re - a.im * b.im; r.im = a.re * b.im + a.im * b.re; return r; }
static cplx cconj(cplx a) { a.im = -a.im; return a; }

/* wire role: 0 = q[0], 1 = q[1]; PAULI_ROT: 1 = X, 2 = Z, 3 = Y (pcode). seq <- gates in time order. */
static int factor_seq(int32_t gate, int32_t r, int32_t role, int32_t seq[2]) {
    switch (gate) {
    case HYQ_CZ: seq[0] = r ? HYQ_SDG : HYQ_S; return 1;
    case HYQ_CX:
        if (role == 0) { seq[0] = r ? HYQ_SDG : HYQ_S; return 1; }
        seq[0] = HYQ_SX; if (r) { seq[1] = HYQ_X; return 2; } return 1;
    case HYQ_RZZ: if (!r) return 0; seq[0] = HYQ_Z; return 1;
    case HYQ_ECR:
        if (role == 0) { seq[0] = r ? HYQ_Y : HYQ_X; return 1; }
        if (!r) return 0;
        seq[0] = HYQ_X; return 1;
    case HYQ_SWAP: if (!r) return 0; seq[0] = r == 1 ? HYQ_X : (r == 2 ? HYQ_Y : HYQ_Z); return 1;
    case HYQ_PAULI_ROT: if (!r) return 0; seq[0] = role == 1 ? HYQ_X : (role == 2 ? HYQ_Z : HYQ_Y); return 1;
    default: return 0;
    }
}

static void gate_mat(int32_t g, cplx m[4]) {
    const double h = 0.5;
    memset(m, 0, 4 * sizeof(cplx));
    switch (g) {
    case HYQ_X: m[1].re = 1; m[2].re = 1; break;
    case HYQ_Y: m[1].im = -1; m[2].im = 1; break;
    case HYQ_Z: m[0].re = 1; m[3].re = -1; break;
    case HYQ_S: m[0].re = 1; m[3].im = 1; break;
    case HYQ_SDG: m[0].re = 1; m[3].im = -1; break;
    case HYQ_SX: m[0].re = h; m[0].im = h; m[1].re = h; m[1].im = -h; m[2].re = h; m[2].im = -h; m[3].re = h; m[3].im = h; break;
    default: m[0].re = 1; m[3].re = 1; break;
    }
}
static void mat_mul(const cplx a[4], const cplx b[4], cplx r[4]) {
    cplx t[4];
    int i, j;
    for (i = 0; i < 2; ++i) for (j = 0; j < 2; ++j) {
        cplx x = cmul(a[i * 2], b[j]), y = cmul(a[i * 2 + 1], b[2 + j]);
        t[i * 2 + j].re = x.re + y.re; t[i * 2 + j].im = x.im + y.im;
    }
    memcpy(r, t, sizeof(t));
}
static void seq_mat(const int32_t *seq, int ns, cplx m[4]) {
    int i;
    gate_mat(-1, m);
    for (i = 0; i < ns; ++i) { cplx g[4]; gate_mat(seq[i], g); mat_mul(g, m, m); }
}
/* M = F_ra F_rb^dag = i^p sigma: returns sigma code (0 I, 1 X, 2 Z, 3 Y) and *p */
static int phased_pauli(int32_t gate, int32_t ra, int32_t rb, int32_t role, int32_t *p) {
    int32_t sa[2], sb[2];
    cplx A[4], B[4], Bd[4], M[4];
    int na = factor_seq(gate, ra, role, sa), nb = factor_seq(gate, rb, role, sb), code;
    seq_mat(sa, na, A); seq_mat(sb, nb, B);
    Bd[0] = cconj(B[0]); Bd[1] = cconj(B[2]); Bd[2] = cconj(B[1]); Bd[3] = cconj(B[3]);
    mat_mul(A, Bd, M);
    for (code = 0; code < 4; ++code) { /* tr(sigma M) / 2 */
        cplx t;
        if (code == 0) { t.re = (M[0].re + M[3].re) / 2; t.im = (M[0].im + M[3].im) / 2; }
        else if (code == 1) { t.re = (M[1].re + M[2].re) / 2; t.im = (M[1].im + M[2].im) / 2; }
        else if (code == 2) { t.re = (M[0].re - M[3].re) / 2; t.im = (M[0].im - M[3].im) / 2; }
        else { t.re = (M[2].im - M[1].im) / 2; t.im = (M[1].re - M[2].re) / 2; } /* tr(Y M)/2 = (-i M10 + i M01)/2 */
        if (fabs(hypot(t.re, t.im) - 1.0) < 1e-9) {
            if (t.re > 0.5) *p = 0; else if (t.im > 0.5) *p = 1; else if (t.re < -0.5) *p = 2; else *p = 3;
            return code;
        }
    }
    *p = 0;
    return -1;
}

static double op_angle(const hyq_angle *a, const double *theta) {
    return (a->param >= 0 ? a->scale * theta[a->param] : 0.0) + a->shift;
}
/* Trap #48: theta finite AND every bound angle scale * theta[param] + shift finite (binary64 overflow -> E_NUMERIC) */
int hyq__cu_angles_ok(const hyq_circuit *c, const double *theta) {
    size_t i;
    int r;
    if (!c) return HYQ_OK;
    if (c->nparams > 0 && !theta) return HYQ_E_ARG;
    for (i = 0; i < (size_t)c->nparams; ++i) if (!isfinite(theta[i])) return HYQ_E_NUMERIC;
    for (i = 0; i < c->nops; ++i)
        for (r = 0; r < 3; ++r) if (!isfinite(op_angle(&c->ops[i].a[r], theta))) return HYQ_E_NUMERIC;
    return HYQ_OK;
}
static cplx cut_coef(const hyq_op *o, int32_t r, const double *theta) {
    cplx c = {0.0, 0.0};
    switch (o->gate) {
    case HYQ_CZ: case HYQ_CX: c.re = 0.5; c.im = r ? 0.5 : -0.5; break;
    case HYQ_RZZ: case HYQ_PAULI_ROT: {
        const double t = op_angle(&o->a[0], theta);
        if (r == 0) c.re = cos(0.5 * t); else c.im = -sin(0.5 * t);
        break;
    }
    case HYQ_ECR: c.re = r ? -1.0 / sqrt(2.0) : 1.0 / sqrt(2.0); break;
    case HYQ_SWAP: c.re = 0.5; break;
    default: break;
    }
    return c;
}
static cplx branch_amp(const hyq_cut_plan *p, uint64_t i, const double *theta) {
    const hyq_circuit *sc = hyq_owned_circuit_get(p->src);
    cplx a = {1.0, 0.0};
    size_t g;
    for (g = 0; g < p->G; ++g) a = cmul(a, cut_coef(&sc->ops[p->gop[g]], (int32_t)((i / p->stride[g]) % (uint64_t)p->S[g]), theta));
    return a;
}
static uint64_t proj(const hyq_cut_plan *p, uint64_t i, int32_t k) {
    uint64_t a = 0;
    size_t t;
    for (t = p->gk_off[k]; t < p->gk_off[k + 1]; ++t) {
        const size_t g = p->gk[t];
        a += ((i / p->stride[g]) % (uint64_t)p->S[g]) * p->lstride[t];
    }
    return a;
}
static int32_t ldigit(const hyq_cut_plan *p, int32_t k, size_t t, uint64_t a) {
    (void)k;
    return (int32_t)((a / p->lstride[t]) % (uint64_t)p->S[p->gk[t]]);
}

/* emit the 1Q factors / controlled corrections of cut g on block k's wires */
static void emit_cut(hyq__cu_buf *b, const hyq_cut_plan *p, const hyq_op *o, int32_t k, int32_t ra, int32_t rb, int32_t anc) {
    int32_t q, ptot = 0, wires[64], roles[64], nw = 0, w;
    if (o->gate == HYQ_PAULI_ROT) {
        for (q = 0; q < p->n; ++q) {
            const uint64_t bit = 1ULL << q;
            if (p->qblock[q] != k || !((o->x | o->z) & bit)) continue;
            wires[nw] = q; roles[nw] = (o->x & bit) ? ((o->z & bit) ? 3 : 1) : 2; ++nw;
        }
    } else {
        if (p->qblock[o->q[0]] == k) { wires[nw] = o->q[0]; roles[nw] = 0; ++nw; }
        if (p->qblock[o->q[1]] == k) { wires[nw] = o->q[1]; roles[nw] = 1; ++nw; }
    }
    for (w = 0; w < nw; ++w) {
        int32_t seq[2], ns = factor_seq(o->gate, anc >= 0 && ra != rb ? rb : ra, roles[w], seq), s;
        for (s = 0; s < ns; ++s) hyq__cu_g1(b, seq[s], p->local[wires[w]]);
    }
    if (anc < 0 || ra == rb) return;
    for (w = 0; w < nw; ++w) {
        int32_t ph = 0;
        const int code = phased_pauli(o->gate, ra, rb, roles[w], &ph);
        const int32_t lq = p->local[wires[w]];
        if (code < 0) { b->rc = HYQ_E_NUMERIC; return; }
        ptot += ph;
        if (code == 1) hyq__cu_g2(b, HYQ_CX, anc, lq);
        else if (code == 2) hyq__cu_g2(b, HYQ_CZ, anc, lq);
        else if (code == 3) { hyq__cu_g1(b, HYQ_SDG, lq); hyq__cu_g2(b, HYQ_CX, anc, lq); hyq__cu_g1(b, HYQ_S, lq); }
    }
    ptot &= 3;
    if (ptot == 1) hyq__cu_g1(b, HYQ_S, anc);
    else if (ptot == 2) hyq__cu_g1(b, HYQ_Z, anc);
    else if (ptot == 3) hyq__cu_g1(b, HYQ_SDG, anc);
}

/* block k circuit: had == 0 -> n_k qubits for local branch a; had == 1 -> (n_k + 1)-qubit cut-local Hadamard body
   (anc = n_k) with U_a on anc = 1 and U_b on anc = 0, so <X_anc P> + i <Y_anc P> = <0|U_b^dag P U_a|0>. */
static int block_circuit(const hyq_cut_plan *p, int32_t k, uint64_t a, uint64_t bb, int had, hyq_owned_circuit **out) {
    const hyq_circuit *sc = hyq_owned_circuit_get(p->src);
    hyq__cu_buf b = {NULL, 0, 0, 0};
    const int32_t anc = had ? p->nk[k] : -1;
    size_t i, t = p->gk_off[k];
    if (had) hyq__cu_g1(&b, HYQ_H, anc);
    for (i = 0; i < sc->nops; ++i) {
        const hyq_op *o = &sc->ops[i];
        if (p->opblock[i] >= 0) {
            hyq_op *c;
            if (p->opblock[i] != k) continue;
            c = hyq__cu_push(&b);
            if (!c) break;
            *c = *o;
            if (o->gate == HYQ_PAULI_ROT) {
                uint64_t nx = 0, nz = 0;
                int32_t q;
                for (q = 0; q < p->n; ++q) {
                    if (o->x & (1ULL << q)) nx |= 1ULL << p->local[q];
                    if (o->z & (1ULL << q)) nz |= 1ULL << p->local[q];
                }
                c->x = nx; c->z = nz;
                c->q[0] = (nx | nz) ? hyq__cu_ctz(nx | nz) : 0; c->q[1] = -1;
            } else {
                c->q[0] = p->local[o->q[0]];
                c->q[1] = is2q(o->gate) ? p->local[o->q[1]] : -1;
                c->x = 0; c->z = 0;
            }
            continue;
        }
        if (t < p->gk_off[k + 1] && p->gop[p->gk[t]] == i) {
            const int32_t ra = ldigit(p, k, t, a), rb = had ? ldigit(p, k, t, bb) : ra;
            emit_cut(&b, p, o, k, ra, rb, anc);
            ++t;
        }
    }
    return hyq__cu_finish(&b, p->nk[k] + (had ? 1 : 0), p->nparams, out);
}

int hyq_cut_plan_subcircuit_new(const hyq_cut_plan *p, int32_t k, size_t bi, size_t bj, int32_t imag_part, hyq_owned_circuit **out) {
    uint64_t a, b;
    hyq_owned_circuit *body = NULL;
    int rc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    if (!p || k < 0 || k >= p->K) return HYQ_E_ARG;
    if (!p->t_ok) return HYQ_E_BUDGET;
    if ((uint64_t)bi >= p->T || (uint64_t)bj >= p->T) return HYQ_E_ARG;
    if (imag_part != HYQ_PRIM_BODY_ONLY && imag_part != HYQ_PRIM_REAL && imag_part != HYQ_PRIM_IMAG) return HYQ_E_ARG;
    a = proj(p, (uint64_t)bi, k); b = proj(p, (uint64_t)bj, k);
    if (a == b) {
        if (imag_part == HYQ_PRIM_IMAG) return HYQ_E_ARG;
        return block_circuit(p, k, a, a, 0, out);
    }
    if (imag_part == HYQ_PRIM_BODY_ONLY) return block_circuit(p, k, a, b, 1, out);
    if ((rc = block_circuit(p, k, a, b, 1, &body)) < 0) return rc;
    {
        const hyq_circuit *bc = hyq_owned_circuit_get(body);
        hyq__cu_buf e = {NULL, 0, 0, 0};
        size_t i;
        for (i = 0; i < bc->nops; ++i) { hyq_op *c = hyq__cu_push(&e); if (c) *c = bc->ops[i]; }
        if (imag_part == HYQ_PRIM_IMAG) hyq__cu_g1(&e, HYQ_SDG, p->nk[k]);
        hyq__cu_g1(&e, HYQ_H, p->nk[k]);
        rc = hyq__cu_finish(&e, bc->nqubits, bc->nparams, out);
    }
    hyq_owned_circuit_destroy(body);
    return rc;
}

/* =============================================================== options */
void hyq_cut_options_init(hyq_cut_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->model = HYQ_CUT_MODEL_CPM; o->norm_mode = HYQ_CUT_NORM_NONE; o->group_commuting = 1; o->fold = 1;
    o->deduplicate_local = 1; o->max_cut_terms = 0; o->shots_per_group = 0; o->seed = 1;
}

static int cut_opts_ok(const hyq_cut_options *o) {
    if (o->struct_size != sizeof(*o)) return 0;
    if (o->model < HYQ_CUT_MODEL_CPM || o->model > HYQ_CUT_MODEL_SPM_CUSTOM) return 0;
    if (o->norm_mode != HYQ_CUT_NORM_NONE && o->norm_mode != HYQ_CUT_NORM_TRACE) return 0;
    if ((o->group_commuting != 0 && o->group_commuting != 1) || (o->deduplicate_local != 0 && o->deduplicate_local != 1)) return 0;
    if (o->fold < 1 || o->fold % 2 == 0 || o->reserved != 0) return 0;
    if (o->model == HYQ_CUT_MODEL_SPM_CUSTOM && (o->ncustom_pairs == 0 || !o->custom_pair_i || !o->custom_pair_j)) return 0;
    return 1;
}

static int theta_ok(const hyq_cut_plan *p, const double *theta) { /* Trap #48: every bound angle, cut weights included */
    return hyq__cu_angles_ok(hyq_owned_circuit_get(p->src), theta);
}

/* =============================================================== evaluation engine */
typedef struct {
    int32_t k, had;
    uint64_t a, b;
    hyq_owned_circuit *circ;
    hyq__cu_mset ms;
    size_t item0;
    double *mean, *cov, *zre, *zim, *gre, *gim;
} cu_body;

typedef struct {
    const hyq_cut_plan *pa, *pb;  /* pb != NULL: cross-circuit matrix element mode */
    int32_t K;
    size_t M;
    double *w;
    size_t *pk;                    /* [M * K] block Pauli index of term m on block k */
    size_t *npk, *pkoff, *idk;     /* block Pauli lists; idk[k]: identity index or SIZE_MAX */
    uint64_t *pkx, *pkz;
    size_t npair;
    uint64_t *pi, *pj;
    int symmetric;
    size_t *bidx;                  /* [npair * K] */
    unsigned char *bconj;
    size_t nbody;
    cu_body *body;
    size_t nitems;
    int need_trace;
    uint64_t shots;
    double *Sre, *Sim, *Tre, *Tim; /* [npair] */
} cu_ev;

static void ev_free(cu_ev *e) {
    size_t i;
    if (!e) return;
    for (i = 0; i < e->nbody; ++i) {
        cu_body *b = &e->body[i];
        hyq_owned_circuit_destroy(b->circ);
        hyq__cu_mset_free(&b->ms);
        free(b->mean); free(b->cov); free(b->zre); free(b->zim); free(b->gre); free(b->gim);
    }
    free(e->body); free(e->w); free(e->pk); free(e->npk); free(e->pkoff); free(e->idk); free(e->pkx); free(e->pkz);
    free(e->pi); free(e->pj); free(e->bidx); free(e->bconj); free(e->Sre); free(e->Sim); free(e->Tre); free(e->Tim);
    memset(e, 0, sizeof(*e));
}

typedef struct { uint64_t i, j; } cu_pair;
static int pair_cmp(const void *x, const void *y) {
    const cu_pair *a = (const cu_pair *)x, *b = (const cu_pair *)y;
    if (a->i != b->i) return a->i < b->i ? -1 : 1;
    if (a->j != b->j) return a->j < b->j ? -1 : 1;
    return 0;
}

/* pair set over [Ta] x [Tb]; cap on the count (HYQ_E_BUDGET) */
static int make_pairs(const hyq_cut_options *o, uint64_t Ta, uint64_t Tb, size_t cap, uint64_t **pi, uint64_t **pj, size_t *np, int *sym) {
    size_t n = 0, c;
    uint64_t i, j;
    *pi = *pj = NULL; *np = 0; *sym = 1;
    switch (o->model) {
    case HYQ_CUT_MODEL_CPM: if (Ta > (uint64_t)cap || Tb > (uint64_t)cap || Ta * Tb > (uint64_t)cap) return HYQ_E_BUDGET; n = (size_t)(Ta * Tb); break;
    case HYQ_CUT_MODEL_SPM_DIAG: if (Ta != Tb) return HYQ_E_ARG; if (Ta > (uint64_t)cap) return HYQ_E_BUDGET; n = (size_t)Ta; break;
    case HYQ_CUT_MODEL_SPM_CROSS:
        if (Ta > (uint64_t)cap || Tb > (uint64_t)cap || Ta * Tb > (uint64_t)cap + (Ta < Tb ? Ta : Tb)) return HYQ_E_BUDGET;
        n = (size_t)(Ta * Tb - (Ta < Tb ? Ta : Tb)); break;
    default: if (o->ncustom_pairs > cap) return HYQ_E_BUDGET; n = o->ncustom_pairs; break;
    }
    if (n == 0) return HYQ_E_ARG;
    *pi = (uint64_t *)calloc(n, sizeof(uint64_t)); *pj = (uint64_t *)calloc(n, sizeof(uint64_t));
    if (!*pi || !*pj) { free(*pi); free(*pj); *pi = *pj = NULL; return HYQ_E_MEMORY; }
    c = 0;
    if (o->model == HYQ_CUT_MODEL_SPM_CUSTOM) {
        cu_pair *s = (cu_pair *)calloc(n, sizeof(cu_pair));
        if (!s) { free(*pi); free(*pj); *pi = *pj = NULL; return HYQ_E_MEMORY; }
        for (c = 0; c < n; ++c) {
            if ((uint64_t)o->custom_pair_i[c] >= Ta || (uint64_t)o->custom_pair_j[c] >= Tb) { free(s); free(*pi); free(*pj); *pi = *pj = NULL; return HYQ_E_ARG; }
            s[c].i = (*pi)[c] = o->custom_pair_i[c]; s[c].j = (*pj)[c] = o->custom_pair_j[c];
        }
        qsort(s, n, sizeof(cu_pair), pair_cmp);
        for (c = 1; c < n; ++c) if (s[c].i == s[c - 1].i && s[c].j == s[c - 1].j) { free(s); free(*pi); free(*pj); *pi = *pj = NULL; return HYQ_E_ARG; }
        for (c = 0; c < n && *sym; ++c) {
            cu_pair key;
            key.i = s[c].j; key.j = s[c].i;
            if (!bsearch(&key, s, n, sizeof(cu_pair), pair_cmp)) *sym = 0;
        }
        free(s);
    } else {
        for (i = 0; i < Ta; ++i)
            for (j = 0; j < Tb; ++j) {
                if (o->model == HYQ_CUT_MODEL_SPM_DIAG && i != j) continue;
                if (o->model == HYQ_CUT_MODEL_SPM_CROSS && i == j) continue;
                (*pi)[c] = i; (*pj)[c] = j; ++c;
            }
    }
    *np = n;
    return HYQ_OK;
}

/* block Pauli of term (x, z) on block k in local coordinates */
static void local_pauli(const hyq_cut_plan *p, int32_t k, uint64_t x, uint64_t z, uint64_t *lx, uint64_t *lz) {
    int32_t q;
    *lx = *lz = 0;
    for (q = 0; q < p->n; ++q) {
        if (p->qblock[q] != k) continue;
        if (x & (1ULL << q)) *lx |= 1ULL << p->local[q];
        if (z & (1ULL << q)) *lz |= 1ULL << p->local[q];
    }
}

typedef struct { uint64_t key_a, key_b; int32_t k; size_t idx; int used; } cu_slot;
static size_t slot_hash(int32_t k, uint64_t a, uint64_t b) { return (size_t)hyq__cu_mix(hyq__cu_mix((uint64_t)k * 0x9E37ULL + a) ^ b); }

/* O == NULL: identity only. dedup: block-local signature (+ Hermitian conj folding in intra mode). */
static int ev_init(cu_ev *e, const hyq_cut_plan *pa, const hyq_cut_plan *pb, const hyq_observable *O, const hyq_cut_options *o,
                   const uint64_t *pi, const uint64_t *pj, size_t npair, int need_trace) {
    const int32_t K = pa->K;
    size_t m, p, t, cap_slots = 1;
    int32_t k;
    cu_slot *tab = NULL;
    int rc = HYQ_E_MEMORY;
    memset(e, 0, sizeof(*e));
    e->pa = pa; e->pb = pb; e->K = K; e->need_trace = need_trace; e->shots = o->shots_per_group;
    e->M = O ? O->nterms : 0;
    e->npair = npair;
    e->w = (double *)calloc(e->M ? e->M : 1, sizeof(double));
    e->pk = (size_t *)hyq__cu_calloc2(e->M ? e->M : 1, (size_t)K, sizeof(size_t));
    e->npk = (size_t *)calloc((size_t)K, sizeof(size_t)); e->pkoff = (size_t *)calloc((size_t)K + 1, sizeof(size_t));
    e->idk = (size_t *)calloc((size_t)K, sizeof(size_t));
    e->pkx = (uint64_t *)hyq__cu_calloc2(e->M + 1, (size_t)K, sizeof(uint64_t));
    e->pkz = (uint64_t *)hyq__cu_calloc2(e->M + 1, (size_t)K, sizeof(uint64_t));
    e->pi = (uint64_t *)calloc(npair, sizeof(uint64_t)); e->pj = (uint64_t *)calloc(npair, sizeof(uint64_t));
    e->bidx = (size_t *)hyq__cu_calloc2(npair, (size_t)K, sizeof(size_t));
    e->bconj = (unsigned char *)hyq__cu_calloc2(npair, (size_t)K, 1);
    e->Sre = (double *)calloc(npair, sizeof(double)); e->Sim = (double *)calloc(npair, sizeof(double));
    e->Tre = (double *)calloc(npair, sizeof(double)); e->Tim = (double *)calloc(npair, sizeof(double));
    e->body = (cu_body *)hyq__cu_calloc2(npair, (size_t)K, sizeof(cu_body));
    if (!e->w || !e->pk || !e->npk || !e->pkoff || !e->idk || !e->pkx || !e->pkz || !e->pi || !e->pj || !e->bidx || !e->bconj ||
        !e->Sre || !e->Sim || !e->Tre || !e->Tim || !e->body) goto fail;
    memcpy(e->pi, pi, npair * sizeof(uint64_t)); memcpy(e->pj, pj, npair * sizeof(uint64_t));
    /* block Pauli lists (block k uses slots [k * (M + 1), ...) during construction) */
    for (k = 0; k < K; ++k) {
        uint64_t *bx = e->pkx + (size_t)k * (e->M + 1), *bz = e->pkz + (size_t)k * (e->M + 1);
        size_t nb = 0;
        e->idk[k] = SIZE_MAX;
        if (need_trace) { bx[0] = 0; bz[0] = 0; e->idk[k] = 0; nb = 1; }
        for (m = 0; m < e->M; ++m) {
            uint64_t lx, lz;
            local_pauli(pa, k, O->terms[m].x, O->terms[m].z, &lx, &lz);
            for (t = 0; t < nb; ++t) if (bx[t] == lx && bz[t] == lz) break;
            if (t == nb) { bx[nb] = lx; bz[nb] = lz; if (!(lx | lz)) e->idk[k] = nb; ++nb; }
            e->pk[m * (size_t)K + (size_t)k] = t;
        }
        e->npk[k] = nb;
    }
    for (m = 0; m < e->M; ++m) e->w[m] = O->terms[m].coeff;
    /* bodies */
    while (cap_slots < 2 * hyq__cu_mul(npair, (size_t)K) + 2) cap_slots <<= 1;
    tab = (cu_slot *)calloc(cap_slots, sizeof(cu_slot));
    if (!tab) goto fail;
    for (p = 0; p < npair; ++p)
        for (k = 0; k < K; ++k) {
            uint64_t a = proj(pa, pi[p], k), b = proj(pb ? pb : pa, pj[p], k);
            int had = pb ? 1 : (a != b), cj = 0;
            size_t h, bi;
            if (!pb && o->deduplicate_local && a > b) { uint64_t s = a; a = b; b = s; cj = 1; }
            if (o->deduplicate_local) {
                h = slot_hash(k, a, b) & (cap_slots - 1);
                while (tab[h].used && !(tab[h].k == k && tab[h].key_a == a && tab[h].key_b == b)) h = (h + 1) & (cap_slots - 1);
                if (tab[h].used) { e->bidx[p * (size_t)K + (size_t)k] = tab[h].idx; e->bconj[p * (size_t)K + (size_t)k] = (unsigned char)cj; continue; }
                tab[h].used = 1; tab[h].k = k; tab[h].key_a = a; tab[h].key_b = b; tab[h].idx = e->nbody;
            }
            bi = e->nbody++;
            e->bidx[p * (size_t)K + (size_t)k] = bi; e->bconj[p * (size_t)K + (size_t)k] = (unsigned char)cj;
            e->body[bi].k = k; e->body[bi].a = a; e->body[bi].b = b; e->body[bi].had = had;
        }
    free(tab); tab = NULL;
    for (p = 0; p < e->nbody; ++p) {
        cu_body *b = &e->body[p];
        const int32_t nk = pa->nk[b->k], nq = nk + b->had;
        const uint64_t *bx = e->pkx + (size_t)b->k * (e->M + 1), *bz = e->pkz + (size_t)b->k * (e->M + 1);
        const size_t npb = e->npk[b->k], nmeas = b->had ? 2 * npb : npb;
        uint64_t *mx = (uint64_t *)calloc(nmeas ? nmeas : 1, sizeof(uint64_t)), *mz = (uint64_t *)calloc(nmeas ? nmeas : 1, sizeof(uint64_t));
        if (!mx || !mz) { free(mx); free(mz); goto fail; }
        for (t = 0; t < npb; ++t) {
            if (b->had) {
                const uint64_t ab = 1ULL << nk;
                mx[2 * t] = bx[t] | ab; mz[2 * t] = bz[t];
                mx[2 * t + 1] = bx[t] | ab; mz[2 * t + 1] = bz[t] | ab;
            } else { mx[t] = bx[t]; mz[t] = bz[t]; }
        }
        rc = hyq__cu_mset_init(&b->ms, nq, mx, mz, nmeas, o->group_commuting, o->shots_per_group, o->fold);
        free(mx); free(mz);
        if (rc < 0) goto fail;
        rc = HYQ_E_MEMORY;
        b->mean = (double *)calloc(nmeas ? nmeas : 1, sizeof(double));
        b->zre = (double *)calloc(npb ? npb : 1, sizeof(double)); b->zim = (double *)calloc(npb ? npb : 1, sizeof(double));
        b->gre = (double *)calloc(npb ? npb : 1, sizeof(double)); b->gim = (double *)calloc(npb ? npb : 1, sizeof(double));
        if (!b->mean || !b->zre || !b->zim || !b->gre || !b->gim) goto fail;
        if (o->shots_per_group > 0 && !(b->cov = (double *)hyq__cu_calloc2(nmeas ? nmeas : 1, nmeas ? nmeas : 1, sizeof(double)))) goto fail;
        if (pb) {
            hyq_owned_circuit *A = NULL, *B = NULL;
            rc = block_circuit(pa, b->k, b->a, b->a, 0, &A);
            if (rc >= 0) rc = block_circuit(pb, b->k, b->b, b->b, 0, &B);
            if (rc >= 0) rc = hyq_prim_matrix_element_pauli_new(hyq_owned_circuit_get(A), hyq_owned_circuit_get(B), 0, 0, HYQ_PRIM_BODY_ONLY, &b->circ);
            hyq_owned_circuit_destroy(A); hyq_owned_circuit_destroy(B);
        } else rc = block_circuit(pa, b->k, b->a, b->b, b->had, &b->circ);
        if (rc < 0) goto fail;
        b->item0 = e->nitems;
        e->nitems += b->ms.C;
    }
    return HYQ_OK;
fail:
    free(tab);
    ev_free(e);
    return rc;
}

static void ev_fill(const cu_ev *e, hyq_item *items, const double *theta) {
    size_t i;
    for (i = 0; i < e->nbody; ++i) hyq__cu_mset_fill(&e->body[i].ms, items + e->body[i].item0, hyq_owned_circuit_get(e->body[i].circ), theta);
}

/* read the bodies listed in sel (NULL: all) from results laid out at item0 - base */
static int ev_read(cu_ev *e, const hyq_result *res, size_t base, const size_t *sel, size_t nsel, uint32_t *flags) {
    size_t s, t;
    const size_t n = sel ? nsel : e->nbody;
    for (s = 0; s < n; ++s) {
        cu_body *b = &e->body[sel ? sel[s] : s];
        const size_t npb = e->npk[b->k];
        int rc = hyq__cu_mset_read(&b->ms, res + (b->item0 - base), b->mean, b->cov, flags);
        if (rc < 0) return rc;
        for (t = 0; t < npb; ++t) {
            if (b->had) { b->zre[t] = b->mean[2 * t]; b->zim[t] = b->mean[2 * t + 1]; }
            else { b->zre[t] = b->mean[t]; b->zim[t] = 0.0; }
        }
    }
    return HYQ_OK;
}

static cplx ev_z(const cu_ev *e, size_t p, int32_t k, size_t t) {
    const size_t bi = e->bidx[p * (size_t)e->K + (size_t)k];
    cplx z;
    z.re = e->body[bi].zre[t]; z.im = e->body[bi].zim[t];
    if (e->bconj[p * (size_t)e->K + (size_t)k]) z.im = -z.im;
    return z;
}

static cplx ev_alpha(const cu_ev *e, size_t p, const double *ta, const double *tb) {
    if (e->pb) return cmul(cconj(branch_amp(e->pa, e->pi[p], ta)), branch_amp(e->pb, e->pj[p], tb));
    return cmul(branch_amp(e->pa, e->pi[p], ta), cconj(branch_amp(e->pa, e->pj[p], ta)));
}

/* per-pair S_p = sum_m w_m prod_k z and T_p = prod_k z(I) (unweighted by alpha) */
static void ev_products(cu_ev *e) {
    size_t p, m;
    int32_t k;
    for (p = 0; p < e->npair; ++p) {
        cplx S = {0.0, 0.0};
        for (m = 0; m < e->M; ++m) {
            cplx pr = {e->w[m], 0.0};
            for (k = 0; k < e->K; ++k) pr = cmul(pr, ev_z(e, p, k, e->pk[m * (size_t)e->K + (size_t)k]));
            S.re += pr.re; S.im += pr.im;
        }
        e->Sre[p] = S.re; e->Sim[p] = S.im;
        if (e->need_trace) {
            cplx T = {1.0, 0.0};
            for (k = 0; k < e->K; ++k) T = cmul(T, ev_z(e, p, k, e->idk[k]));
            e->Tre[p] = T.re; e->Tim[p] = T.im;
        } else { e->Tre[p] = 1.0; e->Tim[p] = 0.0; }
    }
}

/* accumulate d Re(sum_p cS_p S_p + cT_p T_p) / d(stored z) into gre / gim (cS / cT: [npair] complex or NULL) */
static void ev_grad(cu_ev *e, const double *cSr, const double *cSi, const double *cTr, const double *cTi) {
    const int32_t K = e->K;
    size_t p, m, i;
    int32_t k;
    cplx *zz = (cplx *)malloc((size_t)K * sizeof(cplx)), *pre = (cplx *)malloc(((size_t)K + 1) * sizeof(cplx)), *suf = (cplx *)malloc(((size_t)K + 1) * sizeof(cplx));
    if (!zz || !pre || !suf) { free(zz); free(pre); free(suf); return; }
    for (i = 0; i < e->nbody; ++i) {
        memset(e->body[i].gre, 0, e->npk[e->body[i].k] * sizeof(double));
        memset(e->body[i].gim, 0, e->npk[e->body[i].k] * sizeof(double));
    }
    for (p = 0; p < e->npair; ++p) {
        size_t nterm = e->M + ((cTr && e->need_trace) ? 1 : 0);
        for (m = 0; m < nterm; ++m) {
            cplx c;
            const int is_t = m == e->M;
            if (is_t) { c.re = cTr[p]; c.im = cTi[p]; }
            else { if (!cSr) continue; c.re = cSr[p] * e->w[m]; c.im = cSi[p] * e->w[m]; }
            if (c.re == 0.0 && c.im == 0.0) continue;
            for (k = 0; k < K; ++k) zz[k] = ev_z(e, p, k, is_t ? e->idk[k] : e->pk[m * (size_t)K + (size_t)k]);
            pre[0].re = 1.0; pre[0].im = 0.0; suf[K].re = 1.0; suf[K].im = 0.0;
            for (k = 0; k < K; ++k) pre[k + 1] = cmul(pre[k], zz[k]);
            for (k = K - 1; k >= 0; --k) suf[k] = cmul(suf[k + 1], zz[k]);
            for (k = 0; k < K; ++k) {
                const size_t bi = e->bidx[p * (size_t)K + (size_t)k], t = is_t ? e->idk[k] : e->pk[m * (size_t)K + (size_t)k];
                const cplx cr = cmul(c, cmul(pre[k], suf[k + 1]));
                e->body[bi].gre[t] += cr.re;
                e->body[bi].gim[t] += e->bconj[p * (size_t)K + (size_t)k] ? cr.im : -cr.im;
            }
        }
    }
    free(zz); free(pre); free(suf);
}

static double ev_variance(const cu_ev *e) {
    double v = 0.0;
    size_t i, s, u;
    for (i = 0; i < e->nbody; ++i) {
        const cu_body *b = &e->body[i];
        const size_t nm = b->ms.np;
        if (!b->cov) continue;
        for (s = 0; s < nm; ++s) {
            const double gs = b->had ? ((s & 1) ? b->gim[s / 2] : b->gre[s / 2]) : b->gre[s];
            if (gs == 0.0) continue;
            for (u = 0; u < nm; ++u) {
                const double gu = b->had ? ((u & 1) ? b->gim[u / 2] : b->gre[u / 2]) : b->gre[u];
                v += gs * gu * b->cov[s * nm + u];
            }
        }
    }
    return v > 0.0 ? v : 0.0;
}

static size_t ev_bodies_run(const cu_ev *e) {
    size_t i, n = 0;
    for (i = 0; i < e->nbody; ++i) if (e->body[i].ms.C > 0) ++n;
    return n;
}

/* algebraic PSD of the symmetrized pattern of a custom pair set (support <= 128), else 0 */
static int pattern_psd(const uint64_t *pi, const uint64_t *pj, size_t n) {
    uint64_t sup[128];
    size_t ns = 0, c, a, b;
    double *A, *w;
    int ok = 0;
    for (c = 0; c < n; ++c) {
        uint64_t v[2];
        int r;
        v[0] = pi[c]; v[1] = pj[c];
        for (r = 0; r < 2; ++r) {
            for (a = 0; a < ns; ++a) if (sup[a] == v[r]) break;
            if (a == ns) { if (ns == 128) return 0; sup[ns++] = v[r]; }
        }
    }
    A = (double *)calloc(ns * ns, sizeof(double)); w = (double *)calloc(ns, sizeof(double));
    if (!A || !w) { free(A); free(w); return 0; }
    for (c = 0; c < n; ++c) {
        for (a = 0; a < ns && sup[a] != pi[c]; ++a) {}
        for (b = 0; b < ns && sup[b] != pj[c]; ++b) {}
        A[a * ns + b] += 0.5; A[b * ns + a] += 0.5;
    }
    if (hyq__cu_herm_eig(ns, A, NULL, w, NULL, NULL) == HYQ_OK) ok = w[0] >= -1e-12 * (fabs(w[ns - 1]) > 1.0 ? fabs(w[ns - 1]) : 1.0);
    free(A); free(w);
    return ok;
}

static int obs_ok(const hyq_observable *O, int32_t n) {
    size_t t;
    if (!O || O->nterms == 0 || !O->terms) return 0;
    for (t = 0; t < O->nterms; ++t)
        if (((O->terms[t].x | O->terms[t].z) & ~hyq__cu_mask(n)) != 0 || !isfinite(O->terms[t].coeff)) return 0;
    return 1;
}

static int same_wiring(const hyq_cut_plan *a, const hyq_cut_plan *b) {
    int32_t q;
    if (a->n != b->n || a->K != b->K) return 0;
    for (q = 0; q < a->n; ++q) if (a->qblock[q] != b->qblock[q]) return 0;
    return 1;
}

/* one synchronous request over all bodies of e */
static int ev_execute(cu_ev *e, const double *theta, hyq_backend *backend, uint64_t seed, uint64_t counter, uint32_t *flags, hyq_cost *cost) {
    hyq_item *items;
    hyq_request req;
    const hyq_reply *rep = NULL;
    char err[400];
    int rc;
    items = (hyq_item *)calloc(e->nitems ? e->nitems : 1, sizeof(hyq_item));
    if (!items) return HYQ_E_MEMORY;
    ev_fill(e, items, theta);
    req.id = hyq__cu_req_id(seed, counter); req.nitems = e->nitems; req.items = items;
    if (e->nitems > 0) {
        rc = hyq__cu_run(backend, &req, &rep, err, sizeof(err));
        if (rc < 0) { free(items); return rc; }
        hyq__cu_cost_add(cost, &rep->cost);
        rc = ev_read(e, rep->results, 0, NULL, 0, flags);
    } else rc = ev_read(e, NULL, 0, NULL, 0, flags);
    free(items);
    return rc;
}

static int ev_finish(cu_ev *e, const double *ta, const double *tb, int model, int norm, hyq_cut_eval_result *out) {
    cplx V = {0.0, 0.0}, Tr = {0.0, 0.0};
    double *ar = NULL, *ai = NULL, *br = NULL, *bi = NULL;
    size_t p;
    ev_products(e);
    ar = (double *)calloc(e->npair, sizeof(double)); ai = (double *)calloc(e->npair, sizeof(double));
    br = (double *)calloc(e->npair, sizeof(double)); bi = (double *)calloc(e->npair, sizeof(double));
    if (!ar || !ai || !br || !bi) { free(ar); free(ai); free(br); free(bi); return HYQ_E_MEMORY; }
    for (p = 0; p < e->npair; ++p) {
        const cplx al = ev_alpha(e, p, ta, tb);
        cplx s, t;
        s.re = e->Sre[p]; s.im = e->Sim[p]; t.re = e->Tre[p]; t.im = e->Tim[p];
        s = cmul(al, s); t = cmul(al, t);
        V.re += s.re; V.im += s.im; Tr.re += t.re; Tr.im += t.im;
        ar[p] = al.re; ai[p] = al.im;
    }
    if (!e->pb && model == HYQ_CUT_MODEL_CPM) { Tr.re = 1.0; Tr.im = 0.0; }
    if (!isfinite(V.re) || !isfinite(V.im) || !isfinite(Tr.re)) { free(ar); free(ai); free(br); free(bi); return HYQ_E_NUMERIC; }
    out->trace_m = Tr.re;
    if (norm == HYQ_CUT_NORM_TRACE) {
        if (!(fabs(Tr.re) > 1e-15)) { free(ar); free(ai); free(br); free(bi); return HYQ_E_NUMERIC; }
        out->value = V.re / Tr.re; out->value_im = V.im / Tr.re;
    } else { out->value = V.re; out->value_im = V.im; }
    if (!e->pb && e->symmetric) out->value_im = 0.0;
    out->variance = 0.0;
    if (e->shots > 0) {
        if (norm == HYQ_CUT_NORM_TRACE && e->need_trace && !(model == HYQ_CUT_MODEL_CPM)) {
            for (p = 0; p < e->npair; ++p) { br[p] = -ar[p] * V.re / (Tr.re * Tr.re); bi[p] = -ai[p] * V.re / (Tr.re * Tr.re); ar[p] /= Tr.re; ai[p] /= Tr.re; }
            ev_grad(e, ar, ai, br, bi);
        } else {
            if (norm == HYQ_CUT_NORM_TRACE) for (p = 0; p < e->npair; ++p) { ar[p] /= Tr.re; ai[p] /= Tr.re; }
            ev_grad(e, ar, ai, NULL, NULL);
        }
        out->variance = ev_variance(e);
    }
    out->terms_evaluated = e->npair;
    out->subcircuits_run = ev_bodies_run(e);
    free(ar); free(ai); free(br); free(bi);
    return HYQ_OK;
}

int hyq_cut_eval_observable(const hyq_cut_plan *plan, const hyq_observable *O, const double *theta, hyq_backend *backend,
                            const hyq_cut_options *opts, hyq_cut_eval_result *out) {
    hyq_cut_options d;
    const hyq_cut_options *o = opts;
    uint64_t *pi = NULL, *pj = NULL;
    size_t np;
    int sym, rc;
    cu_ev e;
    if (!out) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    if (!o) { hyq_cut_options_init(&d); o = &d; }
    if (!plan || !obs_ok(O, plan->n) || !cut_opts_ok(o) || !hyq__cu_backend_ok(backend)) return HYQ_E_ARG;
    if ((rc = theta_ok(plan, theta)) < 0) return rc;
    if (!plan->t_ok) return HYQ_E_BUDGET;
    if ((rc = make_pairs(o, plan->T, plan->T, o->max_cut_terms ? o->max_cut_terms : HYQ_CUT_DEFAULT_MAX_TERMS, &pi, &pj, &np, &sym)) < 0) return rc;
    rc = ev_init(&e, plan, NULL, O, o, pi, pj, np, o->model != HYQ_CUT_MODEL_CPM);
    if (rc < 0) { free(pi); free(pj); return rc; }
    e.symmetric = sym;
    rc = ev_execute(&e, theta, backend, o->seed, 0, &out->flags, &out->cost);
    if (rc >= 0) rc = ev_finish(&e, theta, theta, o->model, o->norm_mode, out);
    if (rc >= 0) out->variational_safe = (o->model == HYQ_CUT_MODEL_CPM || o->model == HYQ_CUT_MODEL_SPM_DIAG) ? 1 :
                                         (o->model == HYQ_CUT_MODEL_SPM_CUSTOM ? pattern_psd(pi, pj, np) : 0);
    ev_free(&e);
    free(pi); free(pj);
    if (rc < 0) { hyq_cost c = out->cost; uint32_t f = out->flags; memset(out, 0, sizeof(*out)); out->cost = c; out->flags = f; }
    return rc;
}

int hyq_cut_eval_matrix_element(const hyq_cut_plan *pa, const double *ta, const hyq_cut_plan *pb, const double *tb,
                                const hyq_observable *O, hyq_backend *backend, const hyq_cut_options *opts, hyq_cut_eval_result *out) {
    hyq_cut_options d;
    const hyq_cut_options *o = opts;
    hyq_observable idobs;
    hyq_pauli idt;
    uint64_t *pi = NULL, *pj = NULL;
    double *th = NULL;
    size_t np;
    int sym, rc;
    cu_ev e;
    if (!out) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    if (!o) { hyq_cut_options_init(&d); o = &d; }
    if (!pa || !pb || !same_wiring(pa, pb) || !cut_opts_ok(o) || !hyq__cu_backend_ok(backend)) return HYQ_E_ARG;
    if (O && !obs_ok(O, pa->n)) return HYQ_E_ARG;
    if (o->norm_mode != HYQ_CUT_NORM_NONE) return HYQ_E_UNSUPPORTED;
    if ((rc = theta_ok(pa, ta)) < 0 || (rc = theta_ok(pb, tb)) < 0) return rc;
    if (!pa->t_ok || !pb->t_ok) return HYQ_E_BUDGET;
    if ((int64_t)pa->nparams + pb->nparams > INT32_MAX) return HYQ_E_ARG;
    if (!O) { idt.x = 0; idt.z = 0; idt.coeff = 1.0; idobs.nterms = 1; idobs.terms = &idt; O = &idobs; }
    if ((rc = make_pairs(o, pa->T, pb->T, o->max_cut_terms ? o->max_cut_terms : HYQ_CUT_DEFAULT_MAX_TERMS, &pi, &pj, &np, &sym)) < 0) return rc;
    th = (double *)calloc((size_t)pa->nparams + (size_t)pb->nparams + 1, sizeof(double));
    if (!th) { free(pi); free(pj); return HYQ_E_MEMORY; }
    if (pa->nparams) memcpy(th, ta, (size_t)pa->nparams * sizeof(double));
    if (pb->nparams) memcpy(th + pa->nparams, tb, (size_t)pb->nparams * sizeof(double));
    rc = ev_init(&e, pa, pb, O, o, pi, pj, np, 1);
    if (rc < 0) { free(pi); free(pj); free(th); return rc; }
    e.symmetric = 0;
    rc = ev_execute(&e, th, backend, o->seed, 0, &out->flags, &out->cost);
    if (rc >= 0) rc = ev_finish(&e, ta, tb, o->model, HYQ_CUT_NORM_NONE, out);
    out->variational_safe = 0;
    ev_free(&e);
    free(pi); free(pj); free(th);
    if (rc < 0) { hyq_cost c = out->cost; uint32_t f = out->flags; memset(out, 0, sizeof(*out)); out->cost = c; out->flags = f; }
    return rc;
}

int hyq_cut_check_trace_psd(const hyq_cut_plan *plan, const double *theta, hyq_backend *backend, const hyq_cut_options *opts,
                            double psd_tol, hyq_cut_psd_report *out) {
    hyq_cut_options d, all;
    const hyq_cut_options *o = opts;
    uint64_t *pi = NULL, *pj = NULL, *qi = NULL, *qj = NULL, T;
    size_t np, nq, p, cap;
    double *Gr = NULL, *Gi = NULL, *A = NULL, *xr = NULL, *xi = NULL, *wr = NULL, *wi = NULL, *aw = NULL;
    int sym, rc;
    cu_ev e;
    hyq__cu_spec sp;
    if (!out) return HYQ_E_ARG;
    memset(out, 0, sizeof(*out));
    if (!o) { hyq_cut_options_init(&d); o = &d; }
    if (!plan || !cut_opts_ok(o) || !hyq__cu_backend_ok(backend) || !(psd_tol == psd_tol)) return HYQ_E_ARG;
    if ((rc = theta_ok(plan, theta)) < 0) return rc;
    if (!plan->t_ok) return HYQ_E_BUDGET;
    T = plan->T;
    cap = o->max_cut_terms ? o->max_cut_terms : HYQ_CUT_DEFAULT_MAX_TERMS;
    if ((rc = make_pairs(o, T, T, cap, &pi, &pj, &np, &sym)) < 0) return rc; /* the model's pair set */
    all = *o; all.model = HYQ_CUT_MODEL_CPM;
    if ((rc = make_pairs(&all, T, T, cap, &qi, &qj, &nq, &sym)) < 0) { free(pi); free(pj); return rc; } /* full Gram */
    Gr = (double *)calloc(nq, sizeof(double)); Gi = (double *)calloc(nq, sizeof(double)); A = (double *)calloc(nq, sizeof(double));
    xr = (double *)calloc((size_t)T, sizeof(double)); xi = (double *)calloc((size_t)T, sizeof(double));
    wr = (double *)calloc(nq, sizeof(double)); wi = (double *)calloc(nq, sizeof(double)); aw = (double *)calloc((size_t)T, sizeof(double));
    if (!Gr || !Gi || !A || !xr || !xi || !wr || !wi || !aw) { rc = HYQ_E_MEMORY; goto done0; }
    for (p = 0; p < np; ++p) { A[pi[p] * T + pj[p]] += 0.5; A[pj[p] * T + pi[p]] += 0.5; }
    rc = ev_init(&e, plan, NULL, NULL, &all, qi, qj, nq, 1);
    if (rc < 0) goto done0;
    e.symmetric = 1;
    rc = ev_execute(&e, theta, backend, o->seed, 0, NULL, &out->cost);
    if (rc < 0) goto done;
    ev_products(&e);
    for (p = 0; p < nq; ++p) { /* pair p = (i, j): alpha T_p = <v_j | v_i> = G_ji */
        const cplx al = ev_alpha(&e, p, theta, theta);
        cplx t;
        t.re = e.Tre[p]; t.im = e.Tim[p];
        t = cmul(al, t);
        Gr[qj[p] * T + qi[p]] = t.re; Gi[qj[p] * T + qi[p]] = t.im;
    }
    rc = hyq__cu_psd_spectrum((size_t)T, Gr, Gi, A, o->shots_per_group == 0, &sp, xr, xi);
    if (rc < 0) goto done;
    out->min_eigval = sp.min_eig; out->max_eigval = sp.max_eig; out->trace_m = sp.trace; out->neg_mass = sp.neg_mass;
    out->gram_min_eigval = sp.gram_min; out->gram_max_eigval = sp.gram_max; out->gram_clipped = sp.clipped;
    out->gram_dim = (size_t)T;
    {
        double mx = fabs(sp.min_eig) > fabs(sp.max_eig) ? fabs(sp.min_eig) : fabs(sp.max_eig);
        if (hyq__cu_herm_eig((size_t)T, A, NULL, aw, NULL, NULL) == HYQ_OK) out->algebraic_psd = aw[0] >= -1e-12 ? 1 : 0;
        if (o->shots_per_group == 0) {
            const double tol = psd_tol > 0.0 ? psd_tol : 1e-12;
            out->is_psd = sp.min_eig >= -tol * mx ? 1 : 0;
        } else {
            const double z = psd_tol > 0.0 ? psd_tol : 2.0;
            double sig;
            for (p = 0; p < nq; ++p) { /* d lambda = lambda sum_ij conj(x_i) x_j dG_ij; G_ij = alpha_p T_p with p = (j, i) */
                const uint64_t i = qj[p], j = qi[p];
                cplx c, al = ev_alpha(&e, p, theta, theta), xc, xj;
                xc.re = xr[i]; xc.im = -xi[i]; xj.re = xr[j]; xj.im = xi[j];
                c = cmul(cmul(xc, xj), al);
                wr[p] = sp.min_eig * c.re; wi[p] = sp.min_eig * c.im;
            }
            ev_grad(&e, NULL, NULL, wr, wi);
            sig = sqrt(ev_variance(&e));
            /* BLOCKER-03: on ker(Atil) (e.g. rank-1 CPM) lambda_min is structurally 0 and its first-order shot
               sensitivity vanishes, so sig ~ |lambda_min| cancels; floor sig by the exact mode's 1e-12 relative
               Jacobi tolerance so roundoff (~1e-16 mx) reads as the PSD boundary (-1), never as a violation (0). */
            if (!(sig >= 1e-12 * mx)) sig = 1e-12 * mx;
            out->is_psd = sp.min_eig > z * sig ? 1 : (sp.min_eig < -z * sig ? 0 : -1);
        }
    }
done:
    ev_free(&e);
done0:
    free(pi); free(pj); free(qi); free(qj); free(Gr); free(Gi); free(A); free(xr); free(xi); free(wr); free(wi); free(aw);
    if (rc < 0) { hyq_cost c = out->cost; memset(out, 0, sizeof(*out)); out->cost = c; }
    return rc;
}

/* =============================================================== exact canonical K-way partitioner */
typedef struct {
    int32_t n, K, maxb;
    size_t nm;
    uint64_t *sup;       /* multi-qubit op supports */
    int32_t *lg;         /* integer log2 S of each */
    int32_t a[64], sz[64], best[64];
    int64_t bkey[3];
    int have;
    size_t bcuts;
} ap_t;

static void ap_eval(ap_t *s) {
    int64_t cost = 0, mx = 0, sq = 0;
    size_t i, cuts = 0;
    int32_t k, q;
    for (i = 0; i < s->nm; ++i) {
        uint64_t m = s->sup[i];
        uint32_t bm = 0;
        while (m) { q = hyq__cu_ctz(m); m &= m - 1; bm |= 1u << s->a[q]; }
        if (bm & (bm - 1)) { cost += s->lg[i]; ++cuts; }
    }
    for (k = 0; k < s->K; ++k) { if (s->sz[k] > mx) mx = s->sz[k]; sq += (int64_t)s->sz[k] * s->sz[k]; }
    if (!s->have || cost < s->bkey[0] || (cost == s->bkey[0] && (mx < s->bkey[1] || (mx == s->bkey[1] && sq < s->bkey[2])))) {
        s->have = 1; s->bkey[0] = cost; s->bkey[1] = mx; s->bkey[2] = sq; s->bcuts = cuts;
        memcpy(s->best, s->a, sizeof(s->a));
    }
}

static void ap_rec(ap_t *s, int32_t q, int32_t used) {
    int32_t b, top;
    if (q == s->n) { if (used == s->K) ap_eval(s); return; }
    if (s->K - used > s->n - q) return; /* not enough qubits left to open the remaining blocks */
    top = used < s->K ? used : s->K - 1;
    for (b = 0; b <= top; ++b) {
        if (s->sz[b] >= s->maxb) continue;
        s->a[q] = b; s->sz[b]++;
        ap_rec(s, q + 1, b == used ? used + 1 : used);
        s->sz[b]--;
    }
}

int hyq_cut_auto_partition(const hyq_circuit *c, int32_t nblocks, int32_t max_block_qubits, int32_t *qb_out, size_t *ncut_out) {
    hyq_owned_circuit *own = NULL;
    const hyq_circuit *sc;
    ap_t s;
    uint64_t st[64];
    int32_t i, j;
    size_t t;
    int rc;
    if (!qb_out || !ncut_out || !c) return HYQ_E_ARG;
    if (c->nqubits < 2 || c->nqubits > HYQ_CUT_MAX_QUBITS || nblocks < 2 || nblocks > HYQ_CUT_MAX_BLOCKS || nblocks > c->nqubits ||
        max_block_qubits < 1 || (int64_t)max_block_qubits * nblocks < c->nqubits)
        return HYQ_E_ARG;
    if ((rc = hyq_owned_circuit_new(c, &own)) < 0) return rc;
    sc = hyq_owned_circuit_get(own);
    /* Stirling S(n, K) with saturation at 2^21 */
    for (j = 0; j <= nblocks; ++j) st[j] = 0;
    st[0] = 1;
    for (i = 1; i <= sc->nqubits; ++i)
        for (j = (i < nblocks ? i : nblocks); j >= 1; --j) {
            uint64_t v = hyq__cu_add64(hyq__cu_mul64((uint64_t)j, st[j]), st[j - 1]);
            st[j] = v > (1ULL << 21) ? (1ULL << 21) : v;
            if (j == 1) st[0] = 0;
        }
    if (st[nblocks] > (1ULL << 20)) { hyq_owned_circuit_destroy(own); return HYQ_E_UNSUPPORTED; }
    memset(&s, 0, sizeof(s));
    s.n = sc->nqubits; s.K = nblocks; s.maxb = max_block_qubits;
    s.sup = (uint64_t *)calloc(sc->nops ? sc->nops : 1, sizeof(uint64_t)); s.lg = (int32_t *)calloc(sc->nops ? sc->nops : 1, sizeof(int32_t));
    if (!s.sup || !s.lg) { free(s.sup); free(s.lg); hyq_owned_circuit_destroy(own); return HYQ_E_MEMORY; }
    for (t = 0; t < sc->nops; ++t) {
        const uint64_t m = op_support(&sc->ops[t]);
        if (hyq__cu_popc(m) < 2) continue;
        s.sup[s.nm] = m; s.lg[s.nm] = sc->ops[t].gate == HYQ_SWAP ? 2 : 1; ++s.nm;
    }
    s.a[0] = 0; s.sz[0] = 1;
    ap_rec(&s, 1, 1);
    free(s.sup); free(s.lg);
    hyq_owned_circuit_destroy(own);
    if (!s.have) return HYQ_E_ARG;
    for (i = 0; i < s.n; ++i) qb_out[i] = s.best[i];
    *ncut_out = s.bcuts;
    return HYQ_OK;
}

/* =============================================================== multi-backend mux (H1, H2) */
typedef struct {
    hyq_backend base;
    hyq_backend **b;
    size_t nb;
    int32_t *maxq;
    int32_t policy;
    size_t *route, *cnt, *pos;
    hyq_item *sub;
    hyq_result *res;
    size_t cap;
    hyq_reply rep;
    /* BLOCKER-01: inner payloads are borrowed only until that backend's next run(); two slots may share one
       simulator (aliased or wrapped), so every result is deep-copied into these mux-owned arenas right after its
       inner run() returns. Offsets (SIZE_MAX: NULL) survive arena growth; pointers are set once all runs are done. */
    size_t *off;                 /* [cap * 5]: mean, var, keys, counts, state */
    double *dbuf;
    size_t dlen, dcap;
    uint64_t *ubuf;
    size_t ulen, ucap;
    char err[768];
} mux_t;

static const double mux_empty_d = 0.0;
static const uint64_t mux_empty_u = 0;

static size_t mux_push_d(mux_t *m, const double *src, size_t n, int *rc) {
    size_t o;
    if (!src) return SIZE_MAX;
    if (n > m->dcap - m->dlen) {
        size_t nc = m->dcap ? m->dcap : 256;
        double *d;
        while (nc - m->dlen < n) { if (nc > (SIZE_MAX / sizeof(double)) / 2) { *rc = HYQ_E_MEMORY; return SIZE_MAX; } nc *= 2; }
        if (!(d = (double *)realloc(m->dbuf, nc * sizeof(double)))) { *rc = HYQ_E_MEMORY; return SIZE_MAX; }
        m->dbuf = d; m->dcap = nc;
    }
    o = m->dlen;
    if (n) memcpy(m->dbuf + o, src, n * sizeof(double));
    m->dlen += n;
    return o;
}
static size_t mux_push_u(mux_t *m, const uint64_t *src, size_t n, int *rc) {
    size_t o;
    if (!src) return SIZE_MAX;
    if (n > m->ucap - m->ulen) {
        size_t nc = m->ucap ? m->ucap : 256;
        uint64_t *d;
        while (nc - m->ulen < n) { if (nc > (SIZE_MAX / sizeof(uint64_t)) / 2) { *rc = HYQ_E_MEMORY; return SIZE_MAX; } nc *= 2; }
        if (!(d = (uint64_t *)realloc(m->ubuf, nc * sizeof(uint64_t)))) { *rc = HYQ_E_MEMORY; return SIZE_MAX; }
        m->ubuf = d; m->ucap = nc;
    }
    o = m->ulen;
    if (n) memcpy(m->ubuf + o, src, n * sizeof(uint64_t));
    m->ulen += n;
    return o;
}
/* copy result r (answering item it) into slot i: payload sizes follow core.h (AVERAGES nobs, COUNTS nkeys,
   EXACT_STATE 2 * 2^n); a failed item (status < 0, Trap #20) keeps no payload */
static int mux_keep(mux_t *m, size_t i, const hyq_item *it, const hyq_result *r) {
    size_t *o = m->off + 5 * i;
    int rc = HYQ_OK;
    o[0] = o[1] = o[2] = o[3] = o[4] = SIZE_MAX;
    m->res[i] = *r;
    if (r->status < 0) { m->res[i].nkeys = 0; return HYQ_OK; }
    if (it->kind == HYQ_EXACT_STATE) {
        const int32_t n = it->circuit->nqubits;
        if (r->state) {
            if (n > 40) return HYQ_E_MEMORY;
            o[4] = mux_push_d(m, r->state, (size_t)2 << n, &rc);
        }
    } else {
        o[0] = mux_push_d(m, r->mean, it->nobs, &rc);
        o[1] = mux_push_d(m, r->var, it->nobs, &rc);
        o[2] = mux_push_u(m, r->keys, r->nkeys, &rc);
        o[3] = mux_push_u(m, r->counts, r->nkeys, &rc);
    }
    return rc;
}
static void mux_point(mux_t *m, size_t nitems) {
    size_t i;
    for (i = 0; i < nitems; ++i) {
        const size_t *o = m->off + 5 * i;
        hyq_result *r = &m->res[i];
        r->mean = o[0] == SIZE_MAX ? NULL : (m->dbuf ? m->dbuf + o[0] : &mux_empty_d);
        r->var = o[1] == SIZE_MAX ? NULL : (m->dbuf ? m->dbuf + o[1] : &mux_empty_d);
        r->keys = o[2] == SIZE_MAX ? NULL : (m->ubuf ? m->ubuf + o[2] : &mux_empty_u);
        r->counts = o[3] == SIZE_MAX ? NULL : (m->ubuf ? m->ubuf + o[3] : &mux_empty_u);
        r->state = o[4] == SIZE_MAX ? NULL : (m->dbuf ? m->dbuf + o[4] : &mux_empty_d);
    }
}
/* MEDIUM-02: checked (never saturating) cost sums */
static int mux_cost_add(hyq_cost *acc, const hyq_cost *c) {
    if (c->circuits > UINT64_MAX - acc->circuits || c->shots > UINT64_MAX - acc->shots ||
        c->two_qubit_gates > UINT64_MAX - acc->two_qubit_gates || !isfinite(acc->seconds + c->seconds)) return 0;
    acc->circuits += c->circuits; acc->shots += c->shots; acc->two_qubit_gates += c->two_qubit_gates; acc->seconds += c->seconds;
    return 1;
}

static int mux_same_body(const hyq_item *x, const hyq_item *y) {
    int32_t i;
    if (x->circuit != y->circuit || x->fold != y->fold || !x->circuit) return 0;
    if (x->theta == y->theta) return 1;
    if (!x->theta || !y->theta) return 0;
    for (i = 0; i < x->circuit->nparams; ++i) if (memcmp(&x->theta[i], &y->theta[i], sizeof(double)) != 0) return 0;
    return 1;
}

static int mux_route(mux_t *m, const hyq_request *req) {
    size_t i, rr = 0, b, g0 = 0;
    if (req->nitems > m->cap) {
        size_t nc = req->nitems;
        size_t *r = (size_t *)realloc(m->route, nc * sizeof(size_t));
        hyq_item *s;
        hyq_result *re;
        if (!r) return HYQ_E_MEMORY;
        m->route = r;
        s = (hyq_item *)realloc(m->sub, nc * sizeof(hyq_item));
        if (!s) return HYQ_E_MEMORY;
        m->sub = s;
        re = (hyq_result *)realloc(m->res, nc * sizeof(hyq_result));
        if (!re) return HYQ_E_MEMORY;
        m->res = re;
        if (nc > SIZE_MAX / (5 * sizeof(size_t))) return HYQ_E_MEMORY;
        r = (size_t *)realloc(m->off, 5 * nc * sizeof(size_t));
        if (!r) return HYQ_E_MEMORY;
        m->off = r;
        m->cap = nc;
    }
    for (b = 0; b < m->nb; ++b) m->cnt[b] = 0;
    for (i = 0; i < req->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        size_t pick = SIZE_MAX, k;
        int32_t w;
        if (!it->circuit) { snprintf(m->err, sizeof(m->err), "mux: item %lu has no circuit", (unsigned long)i); return HYQ_E_ARG; }
        if (i > 0 && mux_same_body(it, &req->items[g0])) { m->route[i] = m->route[g0]; m->cnt[m->route[i]]++; continue; }
        g0 = i;
        w = it->circuit->nqubits;
        if (it->tail && it->tail->nqubits > w) w = it->tail->nqubits;
        if (m->policy == HYQ_CUT_MUX_BODY_TIGHTEST_FIT && m->maxq) {
            int32_t best = INT32_MAX;
            for (k = 0; k < m->nb; ++k) if (m->maxq[k] >= w && m->maxq[k] < best) best = m->maxq[k];
            for (k = 0; k < m->nb && best != INT32_MAX; ++k) {
                const size_t c = (rr + k) % m->nb;
                if (m->maxq[c] == best) { pick = c; break; }
            }
        } else {
            for (k = 0; k < m->nb; ++k) {
                const size_t c = (rr + k) % m->nb;
                if (!m->maxq || m->maxq[c] >= w) { pick = c; break; }
            }
        }
        if (pick == SIZE_MAX) { snprintf(m->err, sizeof(m->err), "mux: no inner backend is wide enough for a %d-qubit item", (int)w); return HYQ_E_UNSUPPORTED; }
        rr = (pick + 1) % m->nb;
        m->route[i] = pick; m->cnt[pick]++;
    }
    return HYQ_OK;
}

static size_t mux_subreq(mux_t *m, const hyq_request *req, size_t b, hyq_request *sr) {
    size_t i, n = 0;
    for (i = 0; i < req->nitems; ++i) if (m->route[i] == b) m->sub[n++] = req->items[i];
    sr->id = req->id; sr->nitems = n; sr->items = m->sub;
    return n;
}

static int mux_quote(void *self, const hyq_request *req, hyq_cost *out) {
    mux_t *m = (mux_t *)self;
    hyq_cost acc;
    size_t b, i;
    int rc;
    if (!req || !out) return HYQ_E_ARG;
    memset(&acc, 0, sizeof(acc));
    if ((rc = mux_route(m, req)) < 0) return rc;
    for (b = 0; b < m->nb; ++b) {
        hyq_request sr;
        hyq_cost c;
        if (!m->cnt[b]) continue;
        mux_subreq(m, req, b, &sr);
        memset(&c, 0, sizeof(c));
        if (m->b[b]->quote) {
            if ((rc = m->b[b]->quote(m->b[b]->self, &sr, &c)) < 0) {
                snprintf(m->err, sizeof(m->err), "mux: inner backend %lu quote failed: %.300s", (unsigned long)b, m->b[b]->error(m->b[b]->self));
                return rc;
            }
            if (!isfinite(c.seconds) || c.seconds < 0.0) {
                snprintf(m->err, sizeof(m->err), "mux: inner backend %lu quoted invalid seconds %g", (unsigned long)b, c.seconds);
                return HYQ_E_BACKEND;
            }
        } else {
            c.circuits = sr.nitems;
            for (i = 0; i < sr.nitems; ++i) {
                if (sr.items[i].shots > UINT64_MAX - c.shots) { snprintf(m->err, sizeof(m->err), "mux: shot total overflows uint64"); return HYQ_E_ARG; }
                c.shots += sr.items[i].shots;
            }
        }
        if (!mux_cost_add(&acc, &c)) { snprintf(m->err, sizeof(m->err), "mux: summed quote overflows uint64 (or seconds overflow)"); return HYQ_E_ARG; }
    }
    *out = acc;
    return HYQ_OK;
}

static int mux_run(void *self, const hyq_request *req, const hyq_reply **out) {
    mux_t *m = (mux_t *)self;
    hyq_cost spent;
    size_t b, i, nrun = 0;
    int rc;
    if (!req || !out || (req->nitems && !req->items)) return HYQ_E_ARG;
    *out = NULL;
    memset(&spent, 0, sizeof(spent));
    if ((rc = mux_route(m, req)) < 0) return rc;
    m->dlen = m->ulen = 0;
    for (b = 0; b < m->nb; ++b) {
        hyq_request sr;
        const hyq_reply *r = NULL;
        size_t n, k;
        if (!m->cnt[b]) continue;
        n = mux_subreq(m, req, b, &sr);
        rc = m->b[b]->run(m->b[b]->self, &sr, &r);
        if (rc >= 0 && (!r || r->request_id != sr.id || r->nitems != n || (n && !r->results) || !isfinite(r->cost.seconds) || r->cost.seconds < 0.0))
            rc = HYQ_E_BACKEND;
        if (rc < 0) {
            const char *ie = m->b[b]->error(m->b[b]->self);
            if (nrun > 0)
                snprintf(m->err, sizeof(m->err),
                         "mux: inner backend %lu failed (%d) after %lu inner backend(s) ran; partial spend circuits=%llu shots=%llu "
                         "two_qubit_gates=%llu seconds=%.9g; inner error: %.300s",
                         (unsigned long)b, rc, (unsigned long)nrun, (unsigned long long)spent.circuits, (unsigned long long)spent.shots,
                         (unsigned long long)spent.two_qubit_gates, spent.seconds, ie ? ie : "");
            else snprintf(m->err, sizeof(m->err), "mux: inner backend %lu failed (%d): %.300s", (unsigned long)b, rc, ie ? ie : "");
            return rc < 0 ? rc : HYQ_E_BACKEND;
        }
        if (!mux_cost_add(&spent, &r->cost)) {
            snprintf(m->err, sizeof(m->err), "mux: summed inner cost overflows uint64 after %lu inner backend(s) ran", (unsigned long)(nrun + 1));
            return HYQ_E_BACKEND;
        }
        ++nrun;
        for (i = 0, k = 0; i < req->nitems; ++i)
            if (m->route[i] == b && (rc = mux_keep(m, i, &req->items[i], &r->results[k++])) < 0) {
                snprintf(m->err, sizeof(m->err), "mux: out of memory copying inner backend %lu results", (unsigned long)b);
                return rc;
            }
    }
    mux_point(m, req->nitems);
    m->rep.request_id = req->id; m->rep.nitems = req->nitems; m->rep.results = m->res; m->rep.cost = spent;
    *out = &m->rep;
    m->err[0] = 0;
    return HYQ_OK;
}

static const char *mux_error(void *self) { return ((mux_t *)self)->err; }
static void mux_destroy(void *self) {
    mux_t *m = (mux_t *)self;
    if (!m) return;
    free(m->b); free(m->maxq); free(m->route); free(m->cnt); free(m->pos); free(m->sub); free(m->res);
    free(m->off); free(m->dbuf); free(m->ubuf);
    free(m);
}

hyq_backend *hyq_cut_mux_backend_new(hyq_backend *const *backends, size_t nb, const int32_t *maxq, int32_t policy) {
    mux_t *m;
    size_t i;
    if (!backends || nb == 0 || nb > 4096) return NULL;
    if (policy == 0) policy = HYQ_CUT_MUX_BODY_ROUND_ROBIN;
    if (policy != HYQ_CUT_MUX_BODY_ROUND_ROBIN && policy != HYQ_CUT_MUX_BODY_TIGHTEST_FIT) return NULL;
    for (i = 0; i < nb; ++i) if (!hyq__cu_backend_ok(backends[i]) || (maxq && maxq[i] < 1)) return NULL;
    m = (mux_t *)calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->b = (hyq_backend **)calloc(nb, sizeof(hyq_backend *)); m->cnt = (size_t *)calloc(nb, sizeof(size_t));
    m->pos = (size_t *)calloc(nb, sizeof(size_t));
    if (maxq) m->maxq = (int32_t *)calloc(nb, sizeof(int32_t));
    if (!m->b || !m->cnt || !m->pos || (maxq && !m->maxq)) { mux_destroy(m); return NULL; }
    for (i = 0; i < nb; ++i) { m->b[i] = backends[i]; if (maxq) m->maxq[i] = maxq[i]; }
    m->nb = nb; m->policy = policy;
    m->base.abi = HYQ_ABI; m->base.self = m; m->base.run = mux_run; m->base.error = mux_error; m->base.destroy = mux_destroy;
    m->base.quote = mux_quote;
    return &m->base;
}

/* =============================================================== shared plan / options cloning */
static int plan_clone(const hyq_cut_plan *p, hyq_cut_plan **out) {
    return hyq_cut_plan_new(hyq_owned_circuit_get(p->src), p->K, p->qblock, out);
}
static int opts_clone(const hyq_cut_options *src, hyq_cut_options *dst, size_t **ci, size_t **cj) {
    *ci = *cj = NULL;
    if (src) *dst = *src; else hyq_cut_options_init(dst);
    if (!cut_opts_ok(dst)) return HYQ_E_ARG;
    if (dst->model == HYQ_CUT_MODEL_SPM_CUSTOM) {
        *ci = (size_t *)calloc(dst->ncustom_pairs, sizeof(size_t)); *cj = (size_t *)calloc(dst->ncustom_pairs, sizeof(size_t));
        if (!*ci || !*cj) { free(*ci); free(*cj); *ci = *cj = NULL; return HYQ_E_MEMORY; }
        memcpy(*ci, dst->custom_pair_i, dst->ncustom_pairs * sizeof(size_t));
        memcpy(*cj, dst->custom_pair_j, dst->ncustom_pairs * sizeof(size_t));
        dst->custom_pair_i = *ci; dst->custom_pair_j = *cj;
    } else { dst->custom_pair_i = NULL; dst->custom_pair_j = NULL; dst->ncustom_pairs = 0; }
    return HYQ_OK;
}

/* =============================================================== cut VQE (hyq_opt driven) */
enum { CV_OPT, CV_FINAL, CV_DONE, CV_FAILED };

typedef struct {
    hyq_alg base;
    hyq_cut_plan *plan;
    hyq_cut_options o;
    size_t *ci, *cj;
    hyq_opt *opt;
    cu_ev ev;
    uint64_t *pi, *pj;
    size_t npair;
    int32_t np;
    int phase, awaiting, status, opt_done, batch_ok, has_best;
    char err[256];
    double *pts, *E, *V, *th_best, *vals;
    size_t npts, ptcap;
    hyq_item *items;
    size_t icap;
    hyq_request req;
    uint64_t counter;
    double e_best, v_best;
    uint32_t flags;
    hyq_report rep;
} cvqe_t;

static int cv_fail(cvqe_t *s, int rc, const char *m) {
    s->phase = CV_FAILED; s->status = rc < 0 ? rc : HYQ_E_ARG; s->awaiting = 0;
    snprintf(s->err, sizeof(s->err), "%s", m);
    return s->status;
}

static int cv_ensure(cvqe_t *s, size_t npts) {
    if (npts > s->ptcap) {
        double *p = (double *)realloc(s->pts, hyq__cu_mul(npts, (size_t)s->np + 1) * sizeof(double));
        double *e, *v;
        if (!p) return HYQ_E_MEMORY;
        s->pts = p;
        e = (double *)realloc(s->E, npts * sizeof(double)); if (!e) return HYQ_E_MEMORY; s->E = e;
        v = (double *)realloc(s->V, npts * sizeof(double)); if (!v) return HYQ_E_MEMORY; s->V = v;
        s->ptcap = npts;
    }
    if (hyq__cu_mul(npts, s->ev.nitems) > s->icap) {
        const size_t n = hyq__cu_mul(npts, s->ev.nitems);
        hyq_item *it;
        if (n == SIZE_MAX) return HYQ_E_MEMORY;
        it = (hyq_item *)realloc(s->items, n * sizeof(hyq_item));
        if (!it) return HYQ_E_MEMORY;
        s->items = it; s->icap = n;
    }
    return HYQ_OK;
}

static void cv_build(cvqe_t *s) {
    size_t p;
    for (p = 0; p < s->npts; ++p) ev_fill(&s->ev, s->items + p * s->ev.nitems, s->pts + p * (size_t)s->np);
    s->req.id = hyq__cu_req_id(s->o.seed, ++s->counter);
    s->req.nitems = s->npts * s->ev.nitems; s->req.items = s->items;
    s->awaiting = 1;
}

static int cv_point_check(cvqe_t *s, const double *th) {
    return theta_ok(s->plan, th);
}

static int cv_next(void *self, const hyq_request **out) {
    cvqe_t *s = (cvqe_t *)self;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    for (;;) {
        if (s->phase == CV_FAILED) return s->status;
        if (s->phase == CV_DONE) return HYQ_DONE;
        if (s->awaiting) { *out = &s->req; return HYQ_NEED_DATA; }
        if (s->phase == CV_OPT) {
            size_t npts = 0, i, p;
            const double *pts = NULL;
            int rc = s->opt->ask(s->opt->self, &npts, &pts);
            if (rc < 0) { char b[200]; snprintf(b, sizeof(b), "hyq_cut_vqe: optimizer ask failed: %.150s", s->opt->error(s->opt->self)); return cv_fail(s, rc, b); }
            if (rc == HYQ_DONE || npts == 0) {
                double v = 0.0;
                s->opt_done = 1;
                if ((rc = s->opt->best(s->opt->self, s->th_best, &v)) < 0) return cv_fail(s, rc, "hyq_cut_vqe: optimizer best failed");
                for (i = 0; i < (size_t)s->np; ++i) if (!isfinite(s->th_best[i])) return cv_fail(s, HYQ_E_NUMERIC, "hyq_cut_vqe: optimizer best returned non-finite parameters");
                for (p = 0; s->batch_ok && p < s->npts; ++p)
                    if (s->np == 0 || memcmp(s->pts + p * (size_t)s->np, s->th_best, (size_t)s->np * sizeof(double)) == 0) break;
                if (s->batch_ok && p < s->npts) { s->e_best = s->E[p]; s->v_best = s->V[p]; s->has_best = 1; s->phase = CV_DONE; continue; }
                if ((rc = cv_ensure(s, 1)) < 0) return cv_fail(s, rc, "hyq_cut_vqe: out of memory");
                if (s->np) memcpy(s->pts, s->th_best, (size_t)s->np * sizeof(double));
                if ((rc = cv_point_check(s, s->pts)) < 0) return cv_fail(s, rc, "hyq_cut_vqe: non-finite bound angle");
                s->npts = 1; s->phase = CV_FINAL;
                cv_build(s);
                continue;
            }
            if (!pts) return cv_fail(s, HYQ_E_ARG, "hyq_cut_vqe: optimizer returned NULL points");
            if ((rc = cv_ensure(s, npts)) < 0) return cv_fail(s, rc, "hyq_cut_vqe: out of memory");
            if (s->np) memcpy(s->pts, pts, npts * (size_t)s->np * sizeof(double));
            for (p = 0; p < npts; ++p) if ((rc = cv_point_check(s, s->pts + p * (size_t)s->np)) < 0) return cv_fail(s, rc, "hyq_cut_vqe: optimizer asked a non-finite point");
            s->npts = npts; s->batch_ok = 0;
            cv_build(s);
            continue;
        }
        return cv_fail(s, HYQ_E_ARG, "hyq_cut_vqe: invalid state");
    }
}

static int cv_feed(void *self, const hyq_reply *rep) {
    cvqe_t *s = (cvqe_t *)self;
    size_t p, i;
    int rc;
    if (s->phase == CV_FAILED) return s->status;
    if (!s->awaiting) return cv_fail(s, HYQ_E_ARG, "hyq_cut_vqe: feed without an outstanding request");
    if (!hyq__cu_reply_ok(rep, &s->req)) return cv_fail(s, HYQ_E_ARG, "hyq_cut_vqe: reply does not match the outstanding request");
    for (i = 0; i < rep->nitems; ++i) if (rep->results[i].status < 0) return cv_fail(s, rep->results[i].status, "hyq_cut_vqe: backend item failed");
    for (p = 0; p < s->npts; ++p) {
        hyq_cut_eval_result r;
        memset(&r, 0, sizeof(r));
        if ((rc = ev_read(&s->ev, rep->results + p * s->ev.nitems, 0, NULL, 0, &s->flags)) < 0) return cv_fail(s, rc, "hyq_cut_vqe: missing or non-finite expectation value");
        if ((rc = ev_finish(&s->ev, s->pts + p * (size_t)s->np, s->pts + p * (size_t)s->np, s->o.model, s->o.norm_mode, &r)) < 0)
            return cv_fail(s, rc, "hyq_cut_vqe: reconstruction failed (non-finite or zero trace)");
        s->E[p] = r.value; s->V[p] = r.variance;
    }
    s->awaiting = 0;
    if (s->phase == CV_FINAL) { s->e_best = s->E[0]; s->v_best = s->V[0]; s->has_best = 1; s->phase = CV_DONE; return HYQ_OK; }
    for (p = 0; p < s->npts; ++p)
        if (!s->has_best || s->E[p] < s->e_best) {
            s->e_best = s->E[p]; s->v_best = s->V[p]; s->has_best = 1;
            if (s->np) memcpy(s->th_best, s->pts + p * (size_t)s->np, (size_t)s->np * sizeof(double));
        }
    rc = s->opt->tell(s->opt->self, s->E, s->o.shots_per_group ? s->V : NULL);
    if (rc < 0) return cv_fail(s, rc, "hyq_cut_vqe: optimizer tell failed");
    s->batch_ok = 1;
    return HYQ_OK;
}

static int cv_report(void *self, hyq_report *out) {
    cvqe_t *s = (cvqe_t *)self;
    hyq_cut_plan_info info;
    if (!out) return HYQ_E_ARG;
    if (s->phase == CV_FAILED) return s->status;
    hyq_cut_plan_inspect(s->plan, &info, NULL, NULL);
    s->vals[0] = s->has_best ? s->e_best : NAN;
    if (s->np) memcpy(s->vals + 1, s->th_best, (size_t)s->np * sizeof(double));
    memset(&s->rep, 0, sizeof(s->rep));
    s->rep.nvalues = 1 + (size_t)s->np; s->rep.values = s->vals;
    s->rep.error = s->o.shots_per_group ? sqrt(s->v_best > 0.0 ? s->v_best : 0.0) : 0.0;
    s->rep.problem_size = 1ULL << s->plan->n;
    s->rep.quantum_size = 1ULL << info.max_exec_qubits;
    s->rep.converged = s->opt_done && s->phase == CV_DONE;
    s->rep.flags = s->flags;
    *out = s->rep;
    return HYQ_OK;
}

static const char *cv_error(void *self) { return ((cvqe_t *)self)->err; }
static void cv_destroy(void *self) {
    cvqe_t *s = (cvqe_t *)self;
    if (!s) return;
    ev_free(&s->ev);
    hyq_cut_plan_destroy(s->plan);
    free(s->ci); free(s->cj); free(s->pi); free(s->pj); free(s->pts); free(s->E); free(s->V); free(s->th_best); free(s->vals); free(s->items);
    free(s);
}

hyq_alg *hyq_cut_vqe_new(const hyq_cut_plan *plan, const hyq_observable *H, hyq_opt *opt, const hyq_cut_options *opts) {
    cvqe_t *s;
    int sym;
    if (!plan || !opt || opt->abi != HYQ_ABI || !opt->ask || !opt->tell || !opt->best || !opt->error || !obs_ok(H, plan->n) || !plan->t_ok) return NULL;
    s = (cvqe_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    if (opts_clone(opts, &s->o, &s->ci, &s->cj) < 0 || plan_clone(plan, &s->plan) < 0) { cv_destroy(s); return NULL; }
    if (make_pairs(&s->o, plan->T, plan->T, s->o.max_cut_terms ? s->o.max_cut_terms : HYQ_CUT_DEFAULT_MAX_TERMS, &s->pi, &s->pj, &s->npair, &sym) < 0 ||
        ev_init(&s->ev, s->plan, NULL, H, &s->o, s->pi, s->pj, s->npair, s->o.model != HYQ_CUT_MODEL_CPM) < 0) { cv_destroy(s); return NULL; }
    s->ev.symmetric = sym;
    s->opt = opt; s->np = plan->nparams;
    s->th_best = (double *)calloc((size_t)s->np + 1, sizeof(double)); s->vals = (double *)calloc((size_t)s->np + 1, sizeof(double));
    if (!s->th_best || !s->vals) { cv_destroy(s); return NULL; }
    s->phase = CV_OPT;
    s->base.abi = HYQ_ABI; s->base.self = s; s->base.next = cv_next; s->base.feed = cv_feed; s->base.report = cv_report;
    s->base.error = cv_error; s->base.destroy = cv_destroy;
    return &s->base;
}

/* =============================================================== Murris Ch. 4 block-coordinate VQE */
void hyq_cut_block_opt_options_init(hyq_cut_block_opt_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->surrogate_kind = HYQ_CUT_SURROGATE_HOMOTOPY; o->inner_opt_kind = HYQ_CUT_INNER_OPT_PSR_GD;
    o->max_sweeps = 12; o->inner_steps = 6; o->homotopy_warmup_sweeps = 3; o->polish_true_cost = 1;
    o->homotopy_t_start = 0.0; o->homotopy_t_end = 1.0; o->inner_lr = 0.30; o->sign_zero_tol = 1e-30; o->ftol = 1e-9;
}

static int bopts_ok(const hyq_cut_block_opt_options *o) {
    if (o->struct_size != sizeof(*o)) return 0;
    if (o->surrogate_kind < HYQ_CUT_SURROGATE_SUB || o->surrogate_kind > HYQ_CUT_SURROGATE_HOMOTOPY) return 0;
    if (o->inner_opt_kind < HYQ_CUT_INNER_OPT_ROTOSOLVE || o->inner_opt_kind > HYQ_CUT_INNER_OPT_COBYLA) return 0;
    if (o->max_sweeps < 1 || o->inner_steps < 1 || o->homotopy_warmup_sweeps < 0) return 0;
    if (o->polish_true_cost != 0 && o->polish_true_cost != 1) return 0;
    if (!(o->homotopy_t_start >= 0.0 && o->homotopy_t_start <= 1.0 && o->homotopy_t_end >= 0.0 && o->homotopy_t_end <= 1.0)) return 0;
    if (!(o->inner_lr > 0.0) || !isfinite(o->inner_lr) || !(o->sign_zero_tol >= 0.0) || !isfinite(o->sign_zero_tol)) return 0;
    if (!(o->ftol >= 0.0) || !isfinite(o->ftol)) return 0;
    return 1;
}

enum { BV_SWEEP, BV_BLOCK, BV_COEF, BV_TIED, BV_END, BV_FINAL, BV_DONE, BV_FAILED };
enum { BJ_REFRESH = 1, BJ_INNER = 2, BJ_TIED = 3 };
#define BV_UNUSED (-2)
#define BV_COEFF (-1)
#define BV_TIEDC (-3)

typedef struct { int32_t k; size_t u; double d; int32_t p; } bv_job; /* evaluate block k at thu + d e_u (u = SIZE_MAX: base) */

typedef struct {
    hyq_alg base;
    hyq_owned_circuit *orig;
    hyq__gr_lowered low;
    hyq_cut_plan *plan;          /* on the lowered circuit */
    hyq_cut_options o;
    size_t *ci, *cj;
    hyq_cut_block_opt_options b;
    cu_ev ev;
    uint64_t *pi, *pj;
    size_t npair;
    int32_t P, K;
    size_t U;
    double *theta, *thu;
    int32_t *pclass, *uloc;
    size_t *occ_off, *occ;       /* occurrences of param p */
    uint64_t *epoch;
    size_t *bpar_off, *bpar;     /* params with a local occurrence in block k */
    uint64_t *bsnap;
    int *bvalid;
    size_t *bb_off, *bb, *bitems;/* bodies of block k, items per block */
    int32_t *rdeg;               /* Rotosolve degree per param */
    double *rbase;
    /* state */
    int phase, awaiting, status, kind;
    int32_t sweep, nsweeps_total, alpha, step;
    double t_s, prevE;
    double rho;                  /* compass radius */
    char err[256];
    bv_job *jobs;
    size_t njobs, jcap;
    double *thbuf;
    size_t thcap;
    hyq_item *items;
    size_t icap;
    hyq_request req;
    uint64_t counter;
    double *Dre, *Dim;           /* surrogate coefficients [npair * M] */
    double *save_re, *save_im;   /* table snapshot */
    size_t save_cap;
    double *fval;                /* per-job values */
    double *trajE, *trajT;
    size_t ntraj;
    double e_final;
    uint32_t flags;
    double *vals;
    hyq_report rep;
    uint64_t quantum_requests;
    int nonfinite;               /* sticky Trap #48 flag: a theta or bound angle left binary64 (checked before any request) */
} bvqe_t;

static int bv_fail(bvqe_t *s, int rc, const char *m) {
    s->phase = BV_FAILED; s->status = rc < 0 ? rc : HYQ_E_ARG; s->awaiting = 0;
    snprintf(s->err, sizeof(s->err), "%s", m);
    return s->status;
}

static void bv_lower_theta(bvqe_t *s) {
    int32_t p;
    if (hyq__gr_thu(&s->low, s->theta, s->thu) < 0) s->nonfinite = 1;
    for (p = 0; p < s->P; ++p) if (!isfinite(s->theta[p])) s->nonfinite = 1;
}

static void bv_validity(bvqe_t *s) {
    int32_t k;
    size_t i;
    for (k = 0; k < s->K; ++k) {
        int ok = s->bvalid[k];
        for (i = s->bpar_off[k]; ok && i < s->bpar_off[k + 1]; ++i) if (s->bsnap[i] != s->epoch[s->bpar[i]]) ok = 0;
        s->bvalid[k] = ok;
    }
}
static void bv_mark_valid(bvqe_t *s, int32_t k) {
    size_t i;
    for (i = s->bpar_off[k]; i < s->bpar_off[k + 1]; ++i) s->bsnap[i] = s->epoch[s->bpar[i]];
    s->bvalid[k] = 1;
}

static double bv_energy(bvqe_t *s) {
    size_t p;
    double E = 0.0;
    ev_products(&s->ev);
    for (p = 0; p < s->npair; ++p) {
        const cplx al = ev_alpha(&s->ev, p, s->thu, s->thu);
        E += al.re * s->ev.Sre[p] - al.im * s->ev.Sim[p];
    }
    return E;
}

/* energy as a function of the lowered angles th (z tables fixed; S_p must be current) */
static double bv_energy_coef(bvqe_t *s, const double *th) {
    size_t p;
    double E = 0.0;
    for (p = 0; p < s->npair; ++p) {
        const cplx al = ev_alpha(&s->ev, p, th, th);
        E += al.re * s->ev.Sre[p] - al.im * s->ev.Sim[p];
    }
    return E;
}

static int bv_save(bvqe_t *s, int32_t k) {
    size_t i, n = 0, off = 0;
    for (i = s->bb_off[k]; i < s->bb_off[k + 1]; ++i) n += s->ev.npk[k];
    if (n > s->save_cap) {
        double *a = (double *)realloc(s->save_re, n * sizeof(double)), *b;
        if (!a) return HYQ_E_MEMORY;
        s->save_re = a;
        b = (double *)realloc(s->save_im, n * sizeof(double));
        if (!b) return HYQ_E_MEMORY;
        s->save_im = b; s->save_cap = n;
    }
    for (i = s->bb_off[k]; i < s->bb_off[k + 1]; ++i, off += s->ev.npk[k]) {
        memcpy(s->save_re + off, s->ev.body[s->bb[i]].zre, s->ev.npk[k] * sizeof(double));
        memcpy(s->save_im + off, s->ev.body[s->bb[i]].zim, s->ev.npk[k] * sizeof(double));
    }
    return HYQ_OK;
}
static void bv_restore(bvqe_t *s, int32_t k) {
    size_t i, off = 0;
    for (i = s->bb_off[k]; i < s->bb_off[k + 1]; ++i, off += s->ev.npk[k]) {
        memcpy(s->ev.body[s->bb[i]].zre, s->save_re + off, s->ev.npk[k] * sizeof(double));
        memcpy(s->ev.body[s->bb[i]].zim, s->save_im + off, s->ev.npk[k] * sizeof(double));
    }
}

/* read block k's bodies from res into the live tables */
static int bv_read_block(bvqe_t *s, int32_t k, const hyq_result *res) {
    size_t i, off = 0, t;
    for (i = s->bb_off[k]; i < s->bb_off[k + 1]; ++i) {
        cu_body *b = &s->ev.body[s->bb[i]];
        int rc = hyq__cu_mset_read(&b->ms, res + off, b->mean, NULL, &s->flags);
        if (rc < 0) return rc;
        for (t = 0; t < s->ev.npk[k]; ++t) {
            if (b->had) { b->zre[t] = b->mean[2 * t]; b->zim[t] = b->mean[2 * t + 1]; }
            else { b->zre[t] = b->mean[t]; b->zim[t] = 0.0; }
        }
        off += b->ms.C;
    }
    return HYQ_OK;
}

static int bv_add_job(bvqe_t *s, int32_t k, size_t u, double d, int32_t p) {
    if (s->njobs == s->jcap) {
        size_t nc = s->jcap ? 2 * s->jcap : 16;
        bv_job *j = (bv_job *)realloc(s->jobs, nc * sizeof(bv_job));
        if (!j) return HYQ_E_MEMORY;
        s->jobs = j; s->jcap = nc;
    }
    s->jobs[s->njobs].k = k; s->jobs[s->njobs].u = u; s->jobs[s->njobs].d = d; s->jobs[s->njobs].p = p;
    s->njobs++;
    return HYQ_OK;
}

/* jobs with explicit lowered-angle vectors: thbuf rows; u == SIZE_MAX && d != 0 encodes "row already filled" */
static int bv_build(bvqe_t *s, int prefilled) {
    size_t j, nit = 0, i, off = 0;
    for (j = 0; j < s->njobs; ++j) nit += s->bitems[s->jobs[j].k];
    if (hyq__cu_mul(s->njobs, s->U + 1) > s->thcap) {
        const size_t n = hyq__cu_mul(s->njobs, s->U + 1);
        double *t = (double *)realloc(s->thbuf, n * sizeof(double));
        if (!t) return HYQ_E_MEMORY;
        s->thbuf = t; s->thcap = n;
    }
    if (nit > s->icap) {
        hyq_item *it = (hyq_item *)realloc(s->items, nit * sizeof(hyq_item));
        if (!it) return HYQ_E_MEMORY;
        s->items = it; s->icap = nit;
    }
    for (j = 0; j < s->njobs; ++j) {
        double *th = s->thbuf + j * (s->U + 1);
        const int32_t k = s->jobs[j].k;
        if (!prefilled) {
            if (s->U) memcpy(th, s->thu, s->U * sizeof(double));
            if (s->jobs[j].u != SIZE_MAX) th[s->jobs[j].u] += s->jobs[j].d;
        }
        for (i = s->bb_off[k]; i < s->bb_off[k + 1]; ++i) {
            const cu_body *b = &s->ev.body[s->bb[i]];
            hyq__cu_mset_fill(&b->ms, s->items + off, hyq_owned_circuit_get(b->circ), th);
            off += b->ms.C;
        }
    }
    s->req.id = hyq__cu_req_id(s->o.seed, ++s->counter); s->req.nitems = nit; s->req.items = s->items;
    s->awaiting = 1;
    s->quantum_requests++;
    return HYQ_OK;
}

static double bv_t_of(const bvqe_t *s, int32_t sweep) {
    if (sweep >= s->b.max_sweeps) return 1.0; /* polish */
    if (s->b.surrogate_kind == HYQ_CUT_SURROGATE_SUB) return 1.0;
    if (s->b.surrogate_kind == HYQ_CUT_SURROGATE_SIGN) return 0.0;
    if (sweep < s->b.homotopy_warmup_sweeps) return s->b.homotopy_t_start;
    {
        const int32_t ramp = s->b.max_sweeps - s->b.homotopy_warmup_sweeps;
        double f = ramp > 0 ? (double)(sweep - s->b.homotopy_warmup_sweeps + 1) / (double)ramp : 1.0;
        if (f > 1.0) f = 1.0;
        return s->b.homotopy_t_start + (s->b.homotopy_t_end - s->b.homotopy_t_start) * f;
    }
}

/* D_{p,m} = alpha_p w_m Ctilde_{p,m,alpha} from the cached other blocks */
static void bv_prepare_surrogate(bvqe_t *s, int32_t a) {
    const size_t M = s->ev.M;
    size_t p, m;
    int32_t k;
    for (p = 0; p < s->npair; ++p) {
        const cplx al = ev_alpha(&s->ev, p, s->thu, s->thu);
        for (m = 0; m < M; ++m) {
            cplx C = {1.0, 0.0}, d;
            double mag;
            for (k = 0; k < s->K; ++k) if (k != a) C = cmul(C, ev_z(&s->ev, p, k, s->ev.pk[m * (size_t)s->K + (size_t)k]));
            mag = hypot(C.re, C.im);
            if (s->t_s != 1.0) {
                if (!(mag > s->b.sign_zero_tol)) { C.re = 0.0; C.im = 0.0; }
                else { const double f = pow(mag, s->t_s) / mag; C.re *= f; C.im *= f; }
            }
            d = cmul(al, C);
            s->Dre[p * M + m] = d.re * s->ev.w[m]; s->Dim[p * M + m] = d.im * s->ev.w[m];
        }
    }
}
static double bv_surrogate(bvqe_t *s, int32_t a) {
    const size_t M = s->ev.M;
    size_t p, m;
    double f = 0.0;
    for (p = 0; p < s->npair; ++p)
        for (m = 0; m < M; ++m) {
            const cplx z = ev_z(&s->ev, p, a, s->ev.pk[m * (size_t)s->K + (size_t)a]);
            f += s->Dre[p * M + m] * z.re - s->Dim[p * M + m] * z.im;
        }
    return f;
}

/* minimize a 1-D function sampled through cb on a periodic grid + golden refinement */
typedef double (*bv_fn)(bvqe_t *s, int32_t p, double x);
static double bv_min1d(bvqe_t *s, int32_t p, double x0, double period, bv_fn f) {
    const int N = 256;
    double bx = x0, bf = f(s, p, x0), a, c, gr = 0.5 * (sqrt(5.0) - 1.0), h;
    int i;
    for (i = 1; i < N; ++i) {
        const double x = x0 - 0.5 * period + period * (double)i / (double)N, v = f(s, p, x);
        if (v < bf) { bf = v; bx = x; }
    }
    h = period / (double)N;
    a = bx - h; c = bx + h;
    for (i = 0; i < 80; ++i) {
        const double x1 = c - gr * (c - a), x2 = a + gr * (c - a);
        if (f(s, p, x1) < f(s, p, x2)) c = x2; else a = x1;
    }
    h = 0.5 * (a + c);
    return f(s, p, h) < bf ? h : bx;
}
static double bv_coef_fn(bvqe_t *s, int32_t p, double x) {
    const double keep = s->theta[p];
    double E;
    int rc;
    s->theta[p] = x;
    rc = hyq__gr_thu(&s->low, s->theta, s->fval); /* fval doubles as a [U] scratch row here */
    s->theta[p] = keep;
    if (rc < 0) return HUGE_VAL; /* an overflowing probe is never accepted */
    E = bv_energy_coef(s, s->fval);
    return isfinite(E) ? E : HUGE_VAL;
}
/* trigonometric model through Rotosolve samples (stored in s->fval[0 .. 2R]) */
static double bv_trig_fn(bvqe_t *s, int32_t p, double x) {
    const int32_t R = s->rdeg[p];
    const double b = s->rbase[p], x0 = s->theta[p];
    const size_t n = (size_t)(2 * R + 1), off = s->U + 1;
    double v = 0.0;
    int32_t r;
    size_t t;
    for (t = 0; t < n; ++t) v += s->fval[off + t];
    v /= (double)n;
    for (r = 1; r <= R; ++r) {
        double ar = 0.0, br = 0.0;
        for (t = 0; t < n; ++t) {
            const double xt = x0 + 2.0 * HYQ__CU_PI * (double)t / ((double)n * b);
            ar += s->fval[off + t] * cos(r * b * xt); br += s->fval[off + t] * sin(r * b * xt);
        }
        ar *= 2.0 / (double)n; br *= 2.0 / (double)n;
        v += ar * cos(r * b * x) + br * sin(r * b * x);
    }
    return v;
}

/* block alpha's class-(a) params */
static size_t bv_block_params(const bvqe_t *s, int32_t a, int32_t *out) {
    int32_t p;
    size_t n = 0;
    for (p = 0; p < s->P; ++p) if (s->pclass[p] == a) { if (out) out[n] = p; ++n; }
    return n;
}

static int bv_refresh_jobs(bvqe_t *s) {
    int32_t k;
    bv_validity(s);
    s->njobs = 0;
    for (k = 0; k < s->K; ++k) if (!s->bvalid[k] && s->bitems[k] > 0) { if (bv_add_job(s, k, SIZE_MAX, 0.0, -1) < 0) return HYQ_E_MEMORY; }
    for (k = 0; k < s->K; ++k) if (!s->bvalid[k] && s->bitems[k] == 0) { if (bv_read_block(s, k, NULL) < 0) return HYQ_E_NUMERIC; bv_mark_valid(s, k); }
    if (s->njobs == 0) return 0;
    s->kind = BJ_REFRESH;
    return bv_build(s, 0) < 0 ? HYQ_E_MEMORY : 1;
}

static int bv_inner_jobs(bvqe_t *s) {
    int32_t a = s->alpha, *par;
    size_t np, i, t;
    int rc;
    par = (int32_t *)malloc(((size_t)s->P + 1) * sizeof(int32_t));
    if (!par) return HYQ_E_MEMORY;
    np = bv_block_params(s, a, par);
    s->njobs = 0;
    if (s->b.inner_opt_kind == HYQ_CUT_INNER_OPT_PSR_GD) {
        for (i = 0; i < np; ++i)
            for (t = s->occ_off[par[i]]; t < s->occ_off[par[i] + 1]; ++t) {
                if ((rc = bv_add_job(s, a, s->occ[t], +0.5 * HYQ__CU_PI, par[i])) < 0 || (rc = bv_add_job(s, a, s->occ[t], -0.5 * HYQ__CU_PI, par[i])) < 0) { free(par); return rc; }
            }
        free(par);
        s->kind = BJ_INNER;
        return bv_build(s, 0) < 0 ? HYQ_E_MEMORY : 1;
    }
    if (s->b.inner_opt_kind == HYQ_CUT_INNER_OPT_ROTOSOLVE) {
        const int32_t p = par[(size_t)s->step % np], R = s->rdeg[p];
        const size_t n = (size_t)(2 * R + 1);
        double keep = s->theta[p];
        free(par);
        for (t = 0; t < n; ++t) if ((rc = bv_add_job(s, a, SIZE_MAX, 1.0, p)) < 0) return rc;
        if (bv_build(s, 1) < 0) return HYQ_E_MEMORY; /* allocate rows, then fill */
        for (t = 0; t < n; ++t) {
            s->theta[p] = keep + 2.0 * HYQ__CU_PI * (double)t / ((double)n * s->rbase[p]);
            if (hyq__gr_thu(&s->low, s->theta, s->thbuf + t * (s->U + 1)) < 0) s->nonfinite = 1;
        }
        s->theta[p] = keep;
        s->kind = BJ_INNER;
        return 1;
    }
    /* compass trust region: base + theta_p +- rho */
    if ((rc = bv_add_job(s, a, SIZE_MAX, 1.0, -1)) < 0) { free(par); return rc; }
    for (i = 0; i < np; ++i) {
        if ((rc = bv_add_job(s, a, SIZE_MAX, 1.0, par[i])) < 0 || (rc = bv_add_job(s, a, SIZE_MAX, -1.0, par[i])) < 0) { free(par); return rc; }
    }
    free(par);
    if (bv_build(s, 1) < 0) return HYQ_E_MEMORY;
    for (t = 0; t < s->njobs; ++t) {
        const int32_t p = s->jobs[t].p;
        double keep = 0.0;
        if (p >= 0) { keep = s->theta[p]; s->theta[p] += s->jobs[t].d * s->rho; }
        if (hyq__gr_thu(&s->low, s->theta, s->thbuf + t * (s->U + 1)) < 0) s->nonfinite = 1;
        if (p >= 0) s->theta[p] = keep;
    }
    s->kind = BJ_INNER;
    return 1;
}

static int bv_tied_jobs(bvqe_t *s) {
    int32_t p;
    size_t t;
    int rc;
    s->njobs = 0;
    for (p = 0; p < s->P; ++p) {
        if (s->pclass[p] != BV_TIEDC) continue;
        for (t = s->occ_off[p]; t < s->occ_off[p + 1]; ++t) {
            const size_t u = s->occ[t];
            if (s->uloc[u] < 0) continue; /* cut occurrence: classical */
            if ((rc = bv_add_job(s, s->uloc[u], u, +0.5 * HYQ__CU_PI, p)) < 0 || (rc = bv_add_job(s, s->uloc[u], u, -0.5 * HYQ__CU_PI, p)) < 0) return rc;
        }
    }
    s->kind = BJ_TIED;
    if (s->njobs == 0) return 0;
    return bv_build(s, 0) < 0 ? HYQ_E_MEMORY : 1;
}

static void bv_coef_update(bvqe_t *s) {
    int32_t p;
    ev_products(&s->ev);
    for (p = 0; p < s->P; ++p) {
        double smin = HUGE_VAL, x;
        size_t t;
        if (s->pclass[p] != BV_COEFF) continue;
        for (t = s->occ_off[p]; t < s->occ_off[p + 1]; ++t) { const double a = fabs(s->low.occ[s->occ[t]].s); if (a > 0.0 && a < smin) smin = a; }
        if (!(smin < HUGE_VAL)) continue;
        x = bv_min1d(s, p, s->theta[p], 4.0 * HYQ__CU_PI / smin, bv_coef_fn);
        if (x != s->theta[p] && isfinite(x)) { s->theta[p] = x; s->epoch[p]++; }
    }
    bv_lower_theta(s);
}

static int bv_next(void *self, const hyq_request **out) {
    bvqe_t *s = (bvqe_t *)self;
    int rc;
    if (!out) return HYQ_E_ARG;
    *out = NULL;
    for (;;) {
        if (s->phase == BV_FAILED) return s->status;
        if (s->nonfinite) return bv_fail(s, HYQ_E_NUMERIC, "hyq_cut_block_vqe: a parameter or bound angle overflowed binary64 (Trap #48)");
        if (s->phase == BV_DONE) return HYQ_DONE;
        if (s->awaiting) { *out = &s->req; return HYQ_NEED_DATA; }
        switch (s->phase) {
        case BV_SWEEP:
            if (s->sweep >= s->nsweeps_total) { s->phase = BV_FINAL; continue; }
            s->t_s = bv_t_of(s, s->sweep);
            s->alpha = 0; s->step = 0; s->rho = s->b.inner_lr;
            s->phase = BV_BLOCK;
            continue;
        case BV_BLOCK:
            if (s->alpha >= s->K) { s->phase = BV_COEF; continue; }
            if (s->step == 0) {
                if ((rc = bv_refresh_jobs(s)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: refresh failed");
                if (rc > 0) continue;
            }
            if (bv_block_params(s, s->alpha, NULL) == 0 || s->step >= s->b.inner_steps) { s->alpha++; s->step = 0; s->rho = s->b.inner_lr; continue; }
            if (s->step == 0) bv_prepare_surrogate(s, s->alpha);
            if ((rc = bv_inner_jobs(s)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: out of memory");
            continue;
        case BV_COEF:
            if ((rc = bv_refresh_jobs(s)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: refresh failed");
            if (rc > 0) continue;
            bv_coef_update(s);
            s->phase = BV_TIED;
            continue;
        case BV_TIED:
            if ((rc = bv_refresh_jobs(s)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: refresh failed");
            if (rc > 0) continue;
            if ((rc = bv_tied_jobs(s)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: out of memory");
            if (rc > 0) continue;
            {   /* only cut occurrences of tied params (or none): classical update */
                int32_t p;
                double *g = s->fval + (s->U + 1);
                for (p = 0; p < s->P; ++p) g[p] = 0.0;
                ev_products(&s->ev);
                for (p = 0; p < s->P; ++p) {
                    size_t t;
                    if (s->pclass[p] != BV_TIEDC) continue;
                    for (t = s->occ_off[p]; t < s->occ_off[p + 1]; ++t) {
                        const size_t u = s->occ[t];
                        double ep, em;
                        if (s->uloc[u] >= 0) continue;
                        memcpy(s->fval, s->thu, s->U * sizeof(double));
                        s->fval[u] += 0.5 * HYQ__CU_PI; ep = bv_energy_coef(s, s->fval);
                        s->fval[u] -= HYQ__CU_PI; em = bv_energy_coef(s, s->fval);
                        g[p] += s->low.occ[u].s * 0.5 * (ep - em);
                    }
                    if (g[p] != 0.0) { s->theta[p] -= s->b.inner_lr * g[p]; s->epoch[p]++; }
                }
                bv_lower_theta(s);
            }
            s->phase = BV_END;
            continue;
        case BV_END:
            if ((rc = bv_refresh_jobs(s)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: refresh failed");
            if (rc > 0) continue;
            {
                const double E = bv_energy(s);
                if (!isfinite(E)) return bv_fail(s, HYQ_E_NUMERIC, "hyq_cut_block_vqe: non-finite sweep energy");
                s->trajE[s->ntraj] = E; s->trajT[s->ntraj] = s->t_s; s->ntraj++;
                if (s->sweep > 0 && s->sweep < s->b.max_sweeps && s->t_s == bv_t_of(s, s->b.max_sweeps - 1) &&
                    fabs(E - s->prevE) <= s->b.ftol * (fabs(E) > 1.0 ? fabs(E) : 1.0))
                    s->sweep = s->b.max_sweeps - 1; /* converged: jump to the polish sweep (if any) */
                s->prevE = E;
                s->sweep++;
                s->phase = BV_SWEEP;
            }
            continue;
        case BV_FINAL:
            if ((rc = bv_refresh_jobs(s)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: refresh failed");
            if (rc > 0) continue;
            s->e_final = bv_energy(s);
            if (!isfinite(s->e_final)) return bv_fail(s, HYQ_E_NUMERIC, "hyq_cut_block_vqe: non-finite final energy");
            s->phase = BV_DONE;
            continue;
        default:
            return bv_fail(s, HYQ_E_ARG, "hyq_cut_block_vqe: invalid state");
        }
    }
}

static int bv_feed(void *self, const hyq_reply *rep) {
    bvqe_t *s = (bvqe_t *)self;
    size_t j, off = 0;
    int rc;
    if (s->phase == BV_FAILED) return s->status;
    if (!s->awaiting) return bv_fail(s, HYQ_E_ARG, "hyq_cut_block_vqe: feed without an outstanding request");
    if (!hyq__cu_reply_ok(rep, &s->req)) return bv_fail(s, HYQ_E_ARG, "hyq_cut_block_vqe: reply does not match the outstanding request");
    for (j = 0; j < rep->nitems; ++j) if (rep->results[j].status < 0) return bv_fail(s, rep->results[j].status, "hyq_cut_block_vqe: backend item failed");
    s->awaiting = 0;
    if (s->kind == BJ_REFRESH) {
        for (j = 0; j < s->njobs; ++j) {
            const int32_t k = s->jobs[j].k;
            if ((rc = bv_read_block(s, k, rep->results + off)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: missing or non-finite value");
            off += s->bitems[k];
            bv_mark_valid(s, k);
        }
        return HYQ_OK;
    }
    if (s->kind == BJ_INNER) {
        const int32_t a = s->alpha;
        double *f = s->fval + (s->U + 1);
        if ((rc = bv_save(s, a)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: out of memory");
        for (j = 0; j < s->njobs; ++j) {
            if ((rc = bv_read_block(s, a, rep->results + off)) < 0) { bv_restore(s, a); return bv_fail(s, rc, "hyq_cut_block_vqe: missing or non-finite value"); }
            off += s->bitems[a];
            f[j] = bv_surrogate(s, a);
        }
        bv_restore(s, a);
        if (s->b.inner_opt_kind == HYQ_CUT_INNER_OPT_PSR_GD) {
            int32_t p;
            double *g = f + s->njobs;
            for (p = 0; p < s->P; ++p) g[p] = 0.0;
            for (j = 0; j + 1 < s->njobs; j += 2) g[s->jobs[j].p] += s->low.occ[s->jobs[j].u].s * 0.5 * (f[j] - f[j + 1]);
            for (p = 0; p < s->P; ++p) if (s->pclass[p] == a && g[p] != 0.0) { s->theta[p] -= s->b.inner_lr * g[p]; s->epoch[p]++; }
        } else if (s->b.inner_opt_kind == HYQ_CUT_INNER_OPT_ROTOSOLVE) {
            const int32_t p = s->jobs[0].p;
            const double R = s->rdeg[p], x = bv_min1d(s, p, s->theta[p], 2.0 * HYQ__CU_PI / s->rbase[p], bv_trig_fn);
            (void)R;
            if (isfinite(x) && bv_trig_fn(s, p, x) < f[0]) { s->theta[p] = x; s->epoch[p]++; }
        } else {
            size_t bj = 0;
            for (j = 1; j < s->njobs; ++j) if (f[j] < f[bj]) bj = j;
            if (bj > 0) { s->theta[s->jobs[bj].p] += s->jobs[bj].d * s->rho; s->epoch[s->jobs[bj].p]++; }
            else s->rho *= 0.5;
        }
        bv_lower_theta(s);
        s->step++;
        return HYQ_OK;
    }
    { /* BJ_TIED: true-energy PSR on block occurrences + classical cut occurrences */
        int32_t p;
        double *g = s->fval + (s->U + 1), *ev = g + s->P;
        for (p = 0; p < s->P; ++p) g[p] = 0.0;
        for (j = 0; j < s->njobs; ++j) {
            const int32_t k = s->jobs[j].k;
            if ((rc = bv_save(s, k)) < 0) return bv_fail(s, rc, "hyq_cut_block_vqe: out of memory");
            if ((rc = bv_read_block(s, k, rep->results + off)) < 0) { bv_restore(s, k); return bv_fail(s, rc, "hyq_cut_block_vqe: missing or non-finite value"); }
            off += s->bitems[k];
            ev[j] = bv_energy(s);
            bv_restore(s, k);
        }
        for (j = 0; j + 1 < s->njobs; j += 2) g[s->jobs[j].p] += s->low.occ[s->jobs[j].u].s * 0.5 * (ev[j] - ev[j + 1]);
        ev_products(&s->ev);
        for (p = 0; p < s->P; ++p) {
            size_t t;
            if (s->pclass[p] != BV_TIEDC) continue;
            for (t = s->occ_off[p]; t < s->occ_off[p + 1]; ++t) {
                const size_t u = s->occ[t];
                double ep, em;
                if (s->uloc[u] >= 0) continue;
                memcpy(s->fval, s->thu, s->U * sizeof(double));
                s->fval[u] += 0.5 * HYQ__CU_PI; ep = bv_energy_coef(s, s->fval);
                s->fval[u] -= HYQ__CU_PI; em = bv_energy_coef(s, s->fval);
                g[p] += s->low.occ[u].s * 0.5 * (ep - em);
            }
        }
        for (p = 0; p < s->P; ++p) if (s->pclass[p] == BV_TIEDC && g[p] != 0.0) { s->theta[p] -= s->b.inner_lr * g[p]; s->epoch[p]++; }
        bv_lower_theta(s);
        s->phase = BV_END;
    }
    return HYQ_OK;
}

static int bv_report(void *self, hyq_report *out) {
    bvqe_t *s = (bvqe_t *)self;
    hyq_cut_plan_info info;
    if (!out) return HYQ_E_ARG;
    if (s->phase == BV_FAILED) return s->status;
    hyq_cut_plan_inspect(s->plan, &info, NULL, NULL);
    s->vals[0] = s->phase == BV_DONE ? s->e_final : (s->ntraj ? s->trajE[s->ntraj - 1] : NAN);
    if (s->P) memcpy(s->vals + 1, s->theta, (size_t)s->P * sizeof(double));
    memset(&s->rep, 0, sizeof(s->rep));
    s->rep.nvalues = 1 + (size_t)s->P; s->rep.values = s->vals;
    s->rep.problem_size = 1ULL << s->plan->n; s->rep.quantum_size = 1ULL << info.max_exec_qubits;
    s->rep.converged = s->phase == BV_DONE; s->rep.flags = s->flags;
    *out = s->rep;
    return HYQ_OK;
}

static const char *bv_error(void *self) { return ((bvqe_t *)self)->err; }
static void bv_destroy(void *self) {
    bvqe_t *s = (bvqe_t *)self;
    if (!s) return;
    ev_free(&s->ev);
    hyq_cut_plan_destroy(s->plan);
    hyq__gr_lowered_free(&s->low);
    hyq_owned_circuit_destroy(s->orig);
    free(s->ci); free(s->cj); free(s->pi); free(s->pj); free(s->theta); free(s->thu); free(s->pclass); free(s->uloc);
    free(s->occ_off); free(s->occ); free(s->epoch); free(s->bpar_off); free(s->bpar); free(s->bsnap); free(s->bvalid);
    free(s->bb_off); free(s->bb); free(s->bitems); free(s->rdeg); free(s->rbase); free(s->jobs); free(s->thbuf); free(s->items);
    free(s->Dre); free(s->Dim); free(s->save_re); free(s->save_im); free(s->fval); free(s->trajE); free(s->trajT); free(s->vals);
    free(s);
}

int hyq_cut_block_vqe_trajectory(const hyq_alg *alg, size_t *n, const double **E, const double **t) {
    const bvqe_t *s;
    if (!alg || !alg->self || alg->next != bv_next || !n) return HYQ_E_ARG;
    s = (const bvqe_t *)alg->self;
    *n = s->ntraj;
    if (E) *E = s->trajE;
    if (t) *t = s->trajT;
    return HYQ_OK;
}

hyq_alg *hyq_cut_block_vqe_new(const hyq_cut_plan *plan, const hyq_observable *H, const double *theta0,
                               const hyq_cut_options *cut_opts, const hyq_cut_block_opt_options *block_opts) {
    bvqe_t *s;
    hyq_cut_block_opt_options bd;
    const hyq_circuit *lc;
    size_t i, u, b, M, *cnt = NULL;
    int32_t p, k;
    int sym;
    if (!plan || !obs_ok(H, plan->n) || !plan->t_ok) return NULL;
    if (plan->nparams > 0 && !theta0) return NULL;
    if (theta_ok(plan, theta0) < 0) return NULL;
    if (!block_opts) { hyq_cut_block_opt_options_init(&bd); block_opts = &bd; }
    if (!bopts_ok(block_opts)) return NULL;
    s = (bvqe_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->b = *block_opts;
    if (opts_clone(cut_opts, &s->o, &s->ci, &s->cj) < 0 || s->o.norm_mode != HYQ_CUT_NORM_NONE) goto fail;
    if (hyq_owned_circuit_new(hyq_owned_circuit_get(plan->src), &s->orig) < 0) goto fail;
    if (hyq__gr_lower(hyq_owned_circuit_get(s->orig), &s->low) < 0) goto fail;
    lc = hyq_owned_circuit_get(s->low.low);
    if (hyq_cut_plan_new(lc, plan->K, plan->qblock, &s->plan) < 0) goto fail;
    s->P = plan->nparams; s->K = plan->K; s->U = s->low.U;
    if (make_pairs(&s->o, s->plan->T, s->plan->T, s->o.max_cut_terms ? s->o.max_cut_terms : HYQ_CUT_DEFAULT_MAX_TERMS, &s->pi, &s->pj, &s->npair, &sym) < 0) goto fail;
    if (ev_init(&s->ev, s->plan, NULL, H, &s->o, s->pi, s->pj, s->npair, 0) < 0) goto fail;
    s->ev.symmetric = sym;
    M = s->ev.M;
    s->theta = (double *)calloc((size_t)s->P + 1, sizeof(double)); s->thu = (double *)calloc(s->U + 1, sizeof(double));
    s->pclass = (int32_t *)calloc((size_t)s->P + 1, sizeof(int32_t)); s->uloc = (int32_t *)calloc(s->U + 1, sizeof(int32_t));
    s->occ_off = (size_t *)calloc((size_t)s->P + 2, sizeof(size_t)); s->occ = (size_t *)calloc(s->U + 1, sizeof(size_t));
    s->epoch = (uint64_t *)calloc((size_t)s->P + 1, sizeof(uint64_t));
    s->bpar_off = (size_t *)calloc((size_t)s->K + 1, sizeof(size_t)); s->bvalid = (int *)calloc((size_t)s->K, sizeof(int));
    s->bb_off = (size_t *)calloc((size_t)s->K + 1, sizeof(size_t)); s->bb = (size_t *)calloc(s->ev.nbody + 1, sizeof(size_t));
    s->bitems = (size_t *)calloc((size_t)s->K, sizeof(size_t));
    s->rdeg = (int32_t *)calloc((size_t)s->P + 1, sizeof(int32_t)); s->rbase = (double *)calloc((size_t)s->P + 1, sizeof(double));
    s->Dre = (double *)hyq__cu_calloc2(s->npair + 1, M + 1, sizeof(double)); s->Dim = (double *)hyq__cu_calloc2(s->npair + 1, M + 1, sizeof(double));
    s->fval = (double *)calloc(s->U + 1 + 2 * (size_t)s->P + 4 * (s->U + (size_t)s->P) + 64, sizeof(double));
    s->nsweeps_total = s->b.max_sweeps + s->b.polish_true_cost;
    s->trajE = (double *)calloc((size_t)s->nsweeps_total, sizeof(double)); s->trajT = (double *)calloc((size_t)s->nsweeps_total, sizeof(double));
    s->vals = (double *)calloc((size_t)s->P + 1, sizeof(double));
    cnt = (size_t *)calloc((size_t)s->K + (size_t)s->P + 2, sizeof(size_t));
    if (!s->theta || !s->thu || !s->pclass || !s->uloc || !s->occ_off || !s->occ || !s->epoch || !s->bpar_off || !s->bvalid || !s->bb_off ||
        !s->bb || !s->bitems || !s->rdeg || !s->rbase || !s->Dre || !s->Dim || !s->fval || !s->trajE || !s->trajT || !s->vals || !cnt) goto fail;
    if (s->P) memcpy(s->theta, theta0, (size_t)s->P * sizeof(double));
    bv_lower_theta(s);
    /* occurrence locations */
    for (i = 0, u = 0; i < lc->nops && u < s->U; ++i) {
        if (lc->ops[i].a[0].param < 0) continue;
        s->uloc[u] = s->plan->opblock[i];
        ++u;
    }
    for (u = 0; u < s->U; ++u) s->occ_off[s->low.occ[u].p + 1]++;
    for (p = 0; p < s->P; ++p) s->occ_off[p + 1] += s->occ_off[p];
    for (u = 0; u < s->U; ++u) { const int32_t pp = s->low.occ[u].p; s->occ[s->occ_off[pp] + cnt[pp]++] = u; }
    for (p = 0; p < s->P; ++p) {
        int32_t loc = -100;
        int cls = BV_UNUSED;
        for (i = s->occ_off[p]; i < s->occ_off[p + 1]; ++i) {
            const int32_t l = s->uloc[s->occ[i]];
            if (loc == -100) { loc = l; cls = l >= 0 ? l : BV_COEFF; }
            else if (l != loc) cls = BV_TIEDC;
        }
        s->pclass[p] = cls;
    }
    /* params with local occurrences per block (cache keys) */
    memset(cnt, 0, ((size_t)s->K + (size_t)s->P + 2) * sizeof(size_t));
    {
        size_t tot = 0;
        unsigned char *seen = (unsigned char *)hyq__cu_calloc2((size_t)s->K + 1, (size_t)s->P + 1, 1);
        if (!seen) goto fail;
        for (u = 0; u < s->U; ++u) if (s->uloc[u] >= 0) seen[(size_t)s->uloc[u] * (size_t)s->P + (size_t)s->low.occ[u].p] = 1;
        for (k = 0; k < s->K; ++k) for (p = 0; p < s->P; ++p) if (seen[(size_t)k * (size_t)s->P + (size_t)p]) { s->bpar_off[k + 1]++; ++tot; }
        for (k = 0; k < s->K; ++k) s->bpar_off[k + 1] += s->bpar_off[k];
        s->bpar = (size_t *)calloc(tot + 1, sizeof(size_t)); s->bsnap = (uint64_t *)calloc(tot + 1, sizeof(uint64_t));
        if (!s->bpar || !s->bsnap) { free(seen); goto fail; }
        for (k = 0; k < s->K; ++k) { size_t c = s->bpar_off[k]; for (p = 0; p < s->P; ++p) if (seen[(size_t)k * (size_t)s->P + (size_t)p]) s->bpar[c++] = (size_t)p; }
        free(seen);
    }
    /* bodies per block */
    for (b = 0; b < s->ev.nbody; ++b) { s->bb_off[s->ev.body[b].k + 1]++; s->bitems[s->ev.body[b].k] += s->ev.body[b].ms.C; }
    for (k = 0; k < s->K; ++k) s->bb_off[k + 1] += s->bb_off[k];
    memset(cnt, 0, ((size_t)s->K + (size_t)s->P + 2) * sizeof(size_t));
    for (b = 0; b < s->ev.nbody; ++b) { const int32_t kk = s->ev.body[b].k; s->bb[s->bb_off[kk] + cnt[kk]++] = b; }
    free(cnt); cnt = NULL;
    if (s->b.inner_opt_kind == HYQ_CUT_INNER_OPT_ROTOSOLVE) {
        hyq_param_spectrum *sp = (hyq_param_spectrum *)calloc((size_t)s->P + 1, sizeof(hyq_param_spectrum));
        if (!sp || hyq_inspect_param_spectrum(hyq_owned_circuit_get(s->orig), sp) < 0) { free(sp); goto fail; }
        for (p = 0; p < s->P; ++p) {
            if (s->pclass[p] < 0) continue;
            if (!sp[p].is_commensurate || sp[p].fourier_degree < 1 || sp[p].fourier_degree > 8 || !(sp[p].base_scale > 0.0)) { free(sp); goto fail; }
            s->rdeg[p] = sp[p].fourier_degree; s->rbase[p] = sp[p].base_scale;
        }
        free(sp);
        { /* fval must hold [U + 1] scratch + 17 samples */
            double *f = (double *)realloc(s->fval, (s->U + 1 + 64 + 2 * (size_t)s->P + 4 * (s->U + (size_t)s->P)) * sizeof(double));
            if (!f) goto fail;
            s->fval = f;
        }
    }
    s->phase = BV_SWEEP;
    s->base.abi = HYQ_ABI; s->base.self = s; s->base.next = bv_next; s->base.feed = bv_feed; s->base.report = bv_report;
    s->base.error = bv_error; s->base.destroy = bv_destroy;
    return &s->base;
fail:
    free(cnt);
    bv_destroy(s);
    return NULL;
}
