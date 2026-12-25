/* alg/src/adaptive_internal.h - test hooks for qng_varqite.c (r023c); not part of the public ABI. */
#ifndef HYQ_ADAPTIVE_INTERNAL_H
#define HYQ_ADAPTIVE_INTERNAL_H

#include "hyq/core.h"

/* Borrowed P x P metric g (row-major, before symmetrization / clipping) and gradient [P] measured at the last
   accepted iterate of a QNG / VarQITE object. HYQ_E_ARG otherwise. */
int hyq__qng_last(const hyq_alg *alg, size_t *nparams_out, const double **metric_out, const double **grad_out);

#endif
