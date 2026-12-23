/* alg/src/rtqkls.c - Real-Time Quantum Krylov Linear Solver (RT-QKLS) stub.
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

hyq_alg *hyq_rtqkls_new(const hyq_observable *A_pauli, const hyq_circuit *b_prep,
                        const hyq_rtqkls_options *opts) {
    (void)A_pauli; (void)b_prep; (void)opts;
    return NULL;
}
