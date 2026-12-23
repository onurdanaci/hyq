/* alg/src/vqe.c - placeholder stub for r006-alg-vqe-skqd (02_strike replaces this file). */
#include "hyq/alg.h"

void hyq_vqe_options_init(hyq_vqe_options *opts) {
    if (!opts) return;
    opts->struct_size = sizeof(*opts);
    opts->shots_per_group = 0;
    opts->group_commuting = 1;
    opts->seed = 0;
}

hyq_alg *hyq_vqe_new(const hyq_circuit *ansatz, const hyq_observable *H,
                     hyq_opt *opt, const hyq_vqe_options *opts) {
    (void)ansatz; (void)H; (void)opt; (void)opts;
    return NULL;
}
