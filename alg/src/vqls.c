/* alg/src/vqls.c - placeholder stub for r005-alg-vqls (02_strike replaces this file). */
#include "hyq/alg.h"

void hyq_vqls_options_init(hyq_vqls_options *opts) {
    if (!opts) return;
    opts->struct_size = sizeof(*opts);
    opts->shots_per_setting = 0;
    opts->ansatz_bonds = 0;
    opts->max_iters = 40;
    opts->refine_passes = 0;
    opts->purify_state = 1;
    opts->gn_damping = 1e-2;
    opts->tol = 1e-6;
    opts->seed = 1;
}

hyq_alg *hyq_vqls_new(const hyq_csr *A, const double *b, const hyq_vqls_options *opts) {
    (void)A; (void)b; (void)opts;
    return NULL;
}
