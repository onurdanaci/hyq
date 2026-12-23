/* hyq/opt.h - classical optimizers in ask/tell form plus damped Gauss-Newton helper. */
#ifndef HYQ_OPT_H
#define HYQ_OPT_H

#include "core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hyq_opt {
    uint32_t abi;
    void    *self;
    int        (*ask)(void *self, size_t *npoints, const double **points_row_major);
    int        (*tell)(void *self, const double *values, const double *variances); /* variances may be NULL */
    int        (*best)(void *self, double *x_out, double *value_out);
    const char *(*error)(void *self);
    void       (*destroy)(void *self);
} hyq_opt;

typedef struct {
    size_t   struct_size;
    size_t   max_evals;
    double   a;
    double   c;
    double   alpha;
    double   gamma;
    double   A;
    uint64_t seed;
} hyq_spsa_options;

typedef struct {
    size_t   struct_size;
    size_t   max_evals;
    size_t   pop_size; /* 0 => 4 + floor(3 * ln(n)) */
    double   sigma0;
    double   tol;
    uint64_t seed;
} hyq_cmaes_options;

typedef struct {
    size_t struct_size;
    size_t max_evals;
    double rhobeg;
    double rhoend;
} hyq_cobyla_options;

void     hyq_spsa_options_init(hyq_spsa_options *opts);
void     hyq_cmaes_options_init(hyq_cmaes_options *opts);
void     hyq_cobyla_options_init(hyq_cobyla_options *opts);

hyq_opt *hyq_spsa_new(size_t nparams, const double *x0, const hyq_spsa_options *opts);
hyq_opt *hyq_cmaes_new(size_t nparams, const double *x0, const hyq_cmaes_options *opts);
hyq_opt *hyq_cobyla_new(size_t nparams, const double *x0, const hyq_cobyla_options *opts);

/* Solves (J^T J + damping * I) step = -J^T residual for m residuals and n parameters (J row-major m*n). */
int hyq_gauss_newton_step(size_t m, size_t n, const double *J_row_major,
                          const double *residual, double damping, double *step_out);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_OPT_H */
