/* alg/src/qk_internal.h - private (alg-internal) access to the hardened hyq_qkernel Gram post-processing for
   alg/src/qkernel_ext.c (r022b). Not part of the public ABI; definitions are thin wrappers at the end of qkernel.c. */
#ifndef HYQ_ALG_QK_INTERNAL_H
#define HYQ_ALG_QK_INTERNAL_H

#include <stddef.h>

/* eigen-decompose the leading n x n block of K (row stride ld): lambda_min; clip => negative spectrum removed */
int hyq__qk_psd(double *K, size_t ld, size_t n, int clip, double *lmin);
/* (K + lam I) a = y by symmetric eigen-decomposition (pseudo-inverse limit on numerically null directions) */
int hyq__qk_ridge(const double *K, size_t ld, size_t n, double lam, const double *y, double *a);
/* dual SVM by SMO: f(x) = sum a_m y_m K(x, x_m) + b; *conv = 0 when the iteration cap is hit */
int hyq__qk_smo(const double *K, size_t ld, size_t n, const double *y, double C, double *a, double *b, int *conv);

#endif
