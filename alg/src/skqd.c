/* alg/src/skqd.c - placeholder stub for r006-alg-vqe-skqd (02_strike replaces this file). */
#include "hyq/alg.h"

void hyq_skqd_options_init(hyq_skqd_options *opts) {
    if (!opts) return;
    opts->struct_size = sizeof(*opts);
    opts->krylov_dim = 6;
    opts->trotter_steps = 2;
    opts->dt = 0.25;
    opts->shots_per_step = 1000;
    opts->nsymmetries = 0;
    opts->symmetries = NULL;
    opts->seed = 0;
}

hyq_alg *hyq_skqd_new(const hyq_observable *H, const hyq_circuit *ref_prep,
                      const hyq_skqd_options *opts) {
    (void)H; (void)ref_prep; (void)opts;
    return NULL;
}
