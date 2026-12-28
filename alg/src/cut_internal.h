/* alg/src/cut_internal.h - private helpers shared by alg/src/cut.c and alg/src/forge.c (r027a); not installed, not ABI. */
#ifndef HYQ_CUT_INTERNAL_H
#define HYQ_CUT_INTERNAL_H

#include "hyq/cut.h"

#include <stddef.h>
#include <stdint.h>

#define HYQ__CU_PI 3.14159265358979323846
#define HYQ__CU_MAX_OPS ((size_t)1 << 26)
#define HYQ__CU_COV_MAX_GROUP 256 /* QWC cliques up to this size also read pairwise product observables */

int      hyq__cu_popc(uint64_t v);
int      hyq__cu_ctz(uint64_t v);
uint64_t hyq__cu_mask(int32_t n);
uint64_t hyq__cu_mix(uint64_t z);              /* SplitMix64 finalizer (Trap #8) */
uint64_t hyq__cu_req_id(uint64_t seed, uint64_t counter); /* in [1, UINT64_MAX - 3] */
size_t   hyq__cu_mul(size_t a, size_t b);       /* saturating */
void    *hyq__cu_calloc2(size_t a, size_t b, size_t sz); /* calloc(a * b, sz); NULL on overflow or > PTRDIFF_MAX bytes */
uint64_t hyq__cu_mul64(uint64_t a, uint64_t b); /* saturating */
uint64_t hyq__cu_add64(uint64_t a, uint64_t b); /* saturating */

/* ---- growable op buffer (first failure sticks in rc) ---- */
typedef struct { hyq_op *o; size_t n, cap; int rc; } hyq__cu_buf;
void    hyq__cu_buf_free(hyq__cu_buf *b);
hyq_op *hyq__cu_push(hyq__cu_buf *b);                       /* zeroed op, angle params = -1, q = {-1, -1} */
void    hyq__cu_g1(hyq__cu_buf *b, int32_t gate, int32_t q);
void    hyq__cu_g2(hyq__cu_buf *b, int32_t gate, int32_t q0, int32_t q1);
/* validated, scrubbed, content-hashed owned circuit; frees the buffer in every case */
int     hyq__cu_finish(hyq__cu_buf *b, int32_t nq, int32_t nparams, hyq_owned_circuit **out);

/* ---- Hermitian eigensolver (complex cyclic Jacobi, scale-normalized by max |a_ij|, Traps #30 / #33) ----
   a = re + i im, n x n row-major, Hermitian part used; im may be NULL (real symmetric). w ascending [n];
   vre / vim (optional, column-major: vector c is v[c * n + r]). HYQ_E_NUMERIC on non-finite input. */
int hyq__cu_herm_eig(size_t n, const double *re, const double *im, double *w, double *vre, double *vim);

/* ---- Pauli measurement set on one nq-qubit body ----
   Values <P> for np distinct Paulis (identity allowed: value 1 exactly, never measured). shots == 0: one HYQ_AVERAGES
   item, one single-term observable per Pauli, no tail (exact). shots > 0: QWC cliques (one Pauli per clique when
   group == 0), each one HYQ_AVERAGES item with an exact-width basis tail and diagonal observables, plus pairwise
   product observables of cliques up to HYQ__CU_COV_MAX_GROUP members (within-item covariances from the same shots). */
typedef struct {
    int32_t nq, fold;
    uint64_t shots;
    size_t np, C;
    uint64_t *px, *pz;        /* [np] */
    size_t *slot;             /* [np]: observable index inside its item; SIZE_MAX for the identity */
    size_t *item;             /* [np]: item of the Pauli */
    hyq_owned_circuit **tails;/* [C] (NULL entries allowed) */
    size_t *nobs;             /* [C] */
    hyq_observable *obs;      /* all observables, item c starts at obs + ooff[c] */
    size_t *ooff;             /* [C] */
    hyq_pauli *terms;         /* backing store */
    size_t *gstart, *gcount, *mem; /* clique members (Pauli indices) */
    size_t *pairoff;          /* [C]: observable index of the first product observable in item c (SIZE_MAX: none) */
} hyq__cu_mset;

int  hyq__cu_mset_init(hyq__cu_mset *m, int32_t nq, const uint64_t *x, const uint64_t *z, size_t np, int group,
                       uint64_t shots, int32_t fold);
void hyq__cu_mset_free(hyq__cu_mset *m);
void hyq__cu_mset_fill(const hyq__cu_mset *m, hyq_item *items, const hyq_circuit *body, const double *theta);
/* res = the C results of this set; mean [np]; cov optional [np * np] (zero across items and in exact mode).
   HYQ_E_NUMERIC on a missing / non-finite value or a sampled item without variances. */
int  hyq__cu_mset_read(const hyq__cu_mset *m, const hyq_result *res, double *mean, double *cov, uint32_t *flags);

/* ---- backend hygiene (Traps #20, #31) ---- */
int  hyq__cu_angles_ok(const hyq_circuit *c, const double *theta); /* Trap #48 incl. bound angles; NULL c: OK */
int  hyq__cu_backend_ok(const hyq_backend *b);
int  hyq__cu_reply_ok(const hyq_reply *rep, const hyq_request *req);
/* run + full reply validation; err receives a message on failure */
int  hyq__cu_run(hyq_backend *b, const hyq_request *req, const hyq_reply **rep, char *err, size_t errcap);
void hyq__cu_cost_add(hyq_cost *acc, const hyq_cost *c);

/* ---- trace-operator spectrum (exposed for the G8 scale-invariance test) ----
   G (T x T Hermitian Gram, re / im row-major) and Atil (T x T real symmetric pattern). exact != 0: HYQ_E_NUMERIC when
   lambda_min(G) < -1e-13 lambda_max(G); eigenvalues in [-1e-13 lambda_max, 0) are clipped. exact == 0: every negative
   eigenvalue is clipped (G -> G_+). Outputs: spectrum of L^dag Atil L (G_+ = L L^dag) min / max / neg_mass, trace
   Re Tr(Atil G), unclipped gram_min / gram_max, clipped count, and the G-normalized min eigenvector x (x^dag G_+ x = 1,
   optional [T] re / im) for first-order sensitivities d lambda_min = lambda_min x^dag dG x. */
typedef struct {
    double min_eig, max_eig, neg_mass, trace, gram_min, gram_max;
    int32_t clipped;
} hyq__cu_spec;
int hyq__cu_psd_spectrum(size_t T, const double *Gre, const double *Gim, const double *Atil, int exact,
                         hyq__cu_spec *out, double *xre, double *xim);

#endif /* HYQ_CUT_INTERNAL_H */
