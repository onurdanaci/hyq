/* alg/src/alg_stubs.c - Phase-3 option defaults and clean NULL stubs (RT-QKLS, HHL, QKernel).
   Pure C99 against frozen include/hyq/{core,opt,alg}.h (HYQ_ABI = 3). */
#include "hyq/alg.h"

void hyq_rtqkls_options_init(hyq_rtqkls_options *opts) {
    if (!opts) return;
    opts->struct_size = sizeof(*opts);
    opts->krylov_dim = 6;
    opts->trotter_steps = 2;
    opts->dt = 0.25;
    opts->svd_reg_cutoff = 1e-3;
    opts->assume_toeplitz = 0;
    opts->shots_per_circuit = 0;
    opts->seed = 1;
}

void hyq_hhl_options_init(hyq_hhl_options *opts) {
    if (!opts) return;
    opts->struct_size = sizeof(*opts);
    opts->clock_qubits = 4;
    opts->trotter_steps = 4;
    opts->evolution_time = 1.0;
    opts->inv_scale_c = 0.1;
    opts->shots = 0;
    opts->seed = 1;
}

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

hyq_alg *hyq_rtqkls_new(const hyq_observable *A_pauli, const hyq_circuit *b_prep,
                        const hyq_rtqkls_options *opts) {
    (void)A_pauli; (void)b_prep; (void)opts;
    return NULL;
}

hyq_alg *hyq_hhl_new(const hyq_observable *A_pauli, const hyq_circuit *b_prep,
                     const hyq_hhl_options *opts) {
    (void)A_pauli; (void)b_prep; (void)opts;
    return NULL;
}

hyq_alg *hyq_qkernel_new(const hyq_circuit *feature_map, const double *X_row_major,
                         size_t nsamples, size_t nfeatures, const double *y_optional,
                         const hyq_qkernel_options *opts) {
    (void)feature_map; (void)X_row_major; (void)nsamples; (void)nfeatures;
    (void)y_optional; (void)opts;
    return NULL;
}
