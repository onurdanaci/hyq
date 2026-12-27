/* alg/src/grad_internal.h - helpers shared by psr_grad.c and qnspsa_rotosolve.c (r025b); not part of the public ABI.
   qng_varqite.c keeps its own copies (test-adaptive stays bit-identical). */
#ifndef HYQ_GRAD_INTERNAL_H
#define HYQ_GRAD_INTERNAL_H

#include "hyq/grad.h"
#include "ex_internal.h"

#include <stdint.h>
#include <stdlib.h>

#define HYQ__GR_PI 3.14159265358979323846

/* M3: size arithmetic that never wraps: an overflow saturates to SIZE_MAX, which no allocation can satisfy */
static inline size_t hyq__gr_mul(size_t a, size_t b) { return (a && b > SIZE_MAX / a) ? SIZE_MAX : a * b; }
static inline size_t hyq__gr_add(size_t a, size_t b) { return (b > SIZE_MAX - a) ? SIZE_MAX : a + b; }
static inline void *hyq__gr_calloc2(size_t a, size_t b, size_t size) {
    const size_t n = hyq__gr_mul(a, b);
    return (n == SIZE_MAX || hyq__gr_mul(n ? n : 1, size) == SIZE_MAX) ? NULL : calloc(n ? n : 1, size);
}
static inline void *hyq__gr_malloc2(size_t a, size_t b, size_t size) {
    const size_t n = hyq__gr_mul(hyq__gr_mul(a, b), size);
    return n == SIZE_MAX ? NULL : malloc(n ? n : 1);
}

/* one lowered occurrence: theta~ = s theta[p] + b on Pauli (x, z); t = ASAP time */
typedef struct { int32_t p; double s, b; uint64_t x, z; size_t t; } hyq__gr_occ;

typedef struct {
    hyq_owned_circuit *low;  /* lowered circuit, nparams = U, content-hashed */
    hyq__gr_occ *occ;        /* [U] */
    size_t U;
    hyq_op *ops;             /* lowered ops [nops] (occurrence u is the u-th op with a[0].param >= 0) */
    size_t nops;
    size_t *tm;              /* ASAP time of each lowered op */
} hyq__gr_lowered;

/* A must be a valid circuit (validate with hyq_owned_circuit_new first) */
int  hyq__gr_lower(const hyq_circuit *A, hyq__gr_lowered *out);
void hyq__gr_lowered_free(hyq__gr_lowered *l);
/* thu[u] = s_u th[p_u] + b_u; 0 if all finite, HYQ_E_NUMERIC otherwise (Trap #48) */
int  hyq__gr_thu(const hyq__gr_lowered *l, const double *th, double *thu);
/* out [P]; degree limit max_degree */
void hyq__gr_spectrum(const hyq__gr_lowered *l, int32_t P, int32_t max_degree, hyq_param_spectrum *out);

/* overlap F(U(a)|0>, U(b)|0>) for circuit L with m parameters; the overlap circuit takes theta = [a (m), b (m)] */
typedef struct {
    int32_t nq, mode;
    uint64_t shots;
    int counts;
    hyq_owned_circuit *c;
    hyq_pauli *terms;
    hyq_observable obs;
} hyq__gr_ov;
int  hyq__gr_ov_init(hyq__gr_ov *ov, const hyq_circuit *L, int32_t mode, uint64_t shots);
void hyq__gr_ov_free(hyq__gr_ov *ov);
void hyq__gr_ov_item(const hyq__gr_ov *ov, hyq_item *I, const double *th2);
/* F and its variance from one result; HYQ_E_NUMERIC / HYQ_E_BACKEND on a malformed one */
int  hyq__gr_ov_value(const hyq__gr_ov *ov, const hyq_result *r, double *F, double *V);

/* d = -alpha (G + lambda I)^-1 v, G = eigen-modified symmetrized g (abs_mode 1: |mu|; 0: max(mu, 0)), Jacobi on the
   max-abs-normalized matrix (g == 0 => pure damping, Trap #30). HYQ_E_NUMERIC on non-finite input / output. */
int  hyq__gr_psd_solve(size_t P, const double *g, const double *v, double alpha, double lambda, int abs_mode, double *d);

uint64_t hyq__gr_mix(uint64_t x);
/* 1 if H is a non-empty Pauli sum on nq qubits with finite coefficients */
int  hyq__gr_obs_ok(const hyq_observable *H, int32_t nq);

/* test hook: borrowed running QN-SPSA metric gbar [P * P] (row-major) of a hyq_qnspsa_new object; HYQ_E_ARG otherwise */
int hyq__qnspsa_metric(const hyq_alg *alg, size_t *nparams_out, const double **gbar_out);

#endif /* HYQ_GRAD_INTERNAL_H */
