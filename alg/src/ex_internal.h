/* alg/src/ex_internal.h - helpers shared by qse.c and vqd.c (r023b); not part of the public ABI. */
#ifndef HYQ_EX_INTERNAL_H
#define HYQ_EX_INTERNAL_H

#include "hyq/excited.h"

/* P(x1, z1) P(x2, z2) = i^e P(x, z); returns e in 0..3 */
int hyq__ex_pmul(uint64_t x1, uint64_t z1, uint64_t x2, uint64_t z2, uint64_t *x, uint64_t *z);
int hyq__ex_nangles(int32_t gate);
/* 1 if every bound angle scale * theta[param] + shift of c is finite (theta may be NULL when nparams == 0) */
int hyq__ex_angles_finite(const hyq_circuit *c, const double *theta);
/* qubit-wise-commuting greedy grouping (group == 0 => one Pauli per group): gof[k] = group of Pauli k, gx / gz = union
   masks; returns the number of groups */
size_t hyq__ex_qwc(const uint64_t *x, const uint64_t *z, size_t n, int group, uint64_t *gx, uint64_t *gz, size_t *gof);
/* content-hashed basis tail on nq qubits: system X -> H, Y -> SDG then H on (gx, gz); anc_basis 1 => H on anc,
   2 => SDG, H on anc (anc < 0: none). *out = NULL (HYQ_OK) when the tail has no gates. */
int hyq__ex_tail(int32_t nq, uint64_t gx, uint64_t gz, int32_t anc, int32_t anc_basis, hyq_owned_circuit **out);
/* 1 if the reply item is usable: status >= 0, nobs finite means, variances finite >= 0 (required when sampled) */
int hyq__ex_result_ok(const hyq_result *r, size_t nobs, int sampled);

/* <H> measurement plan on nq-qubit circuits (identity split into e_const, duplicate terms merged) */
typedef struct {
    int32_t nq;
    int32_t fold;
    uint64_t shots;
    double e_const;
    double l1;                 /* sum |c| over non-identity terms */
    size_t nterm;
    hyq_pauli *terms;          /* merged non-identity terms */
    hyq_observable direct;     /* shots == 0: one observable of every non-identity term */
    size_t C;                  /* shots > 0: groups */
    hyq_owned_circuit **tails; /* [C] (NULL entries: all-Z group) */
    hyq_pauli *gterms;         /* rotated diagonal terms */
    hyq_observable *gobs;      /* [C] */
    uint64_t *gmx, *gmz;       /* [C] clique basis masks (union of the group's x / z) */
} hyq__ex_hplan;

int    hyq__ex_hplan_init(hyq__ex_hplan *p, const hyq_observable *H, int32_t nq, int group_commuting, uint64_t shots,
                          int32_t fold);
void   hyq__ex_hplan_free(hyq__ex_hplan *p);
size_t hyq__ex_hplan_nitems(const hyq__ex_hplan *p);
void   hyq__ex_hplan_fill(const hyq__ex_hplan *p, hyq_item *items, const hyq_circuit *c, const double *theta);
/* E = e_const + sum of the plan's items, V = sum of their variances; HYQ_E_NUMERIC on a bad / non-finite reply */
int    hyq__ex_hplan_sum(const hyq__ex_hplan *p, const hyq_result *res, double *E, double *V, uint32_t *flags);

#endif /* HYQ_EX_INTERNAL_H */
