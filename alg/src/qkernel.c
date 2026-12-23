/* alg/src/qkernel.c - Quantum Kernel (Fidelity, Projected, Swap-Test Helstrom) stub.
   Pure C99 against frozen include/hyq/{core,opt,alg}.h (HYQ_ABI = 3). */
#include "hyq/alg.h"

void hyq_qkernel_options_init(hyq_qkernel_options *opts) {
    if (!opts) return;
    opts->struct_size = sizeof(*opts);
    opts->kernel_kind = HYQ_KERNEL_FIDELITY;
    opts->task_kind = HYQ_KERNEL_TASK_GRAM_ONLY;
    opts->fidelity_copies = 1;
    opts->clip_psd = 1;
    opts->rbf_gamma = 1.0;
    opts->reg_lambda = 1e-3;
    opts->sample_weights = NULL;
    opts->shots_per_entry = 0;
    opts->n_train = 0;
    opts->seed = 1;
}

hyq_alg *hyq_qkernel_new(const hyq_circuit *feature_map, const double *X_row_major,
                         size_t nsamples, size_t nfeatures, const double *y_optional,
                         const hyq_qkernel_options *opts) {
    (void)feature_map; (void)X_row_major; (void)nsamples; (void)nfeatures;
    (void)y_optional; (void)opts;
    return NULL;
}
