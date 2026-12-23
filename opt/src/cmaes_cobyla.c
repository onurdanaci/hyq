/* opt/src/cmaes_cobyla.c - CMA-ES and COBYLA option defaults and clean NULL stubs (r011).
   Pure C99 against frozen include/hyq/{core,opt}.h (HYQ_ABI = 3). */
#include "hyq/opt.h"

#include <string.h>

void hyq_cmaes_options_init(hyq_cmaes_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 1000;
    o->pop_size = 0;
    o->sigma0 = 0.3;
    o->tol = 1e-8;
    o->seed = 1;
}

void hyq_cobyla_options_init(hyq_cobyla_options *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->max_evals = 1000;
    o->rhobeg = 0.5;
    o->rhoend = 1e-6;
}

hyq_opt *hyq_cmaes_new(size_t nparams, const double *x0, const hyq_cmaes_options *opts) {
    (void)nparams; (void)x0; (void)opts;
    return NULL;
}

hyq_opt *hyq_cobyla_new(size_t nparams, const double *x0, const hyq_cobyla_options *opts) {
    (void)nparams; (void)x0; (void)opts;
    return NULL;
}
