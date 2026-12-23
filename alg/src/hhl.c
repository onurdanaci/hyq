/* alg/src/hhl.c - HHL Quantum Linear Solver stub.
   Pure C99 against frozen include/hyq/{core,opt,alg}.h (HYQ_ABI = 3). */
#include "hyq/alg.h"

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

hyq_alg *hyq_hhl_new(const hyq_observable *A_pauli, const hyq_circuit *b_prep,
                     const hyq_hhl_options *opts) {
    (void)A_pauli; (void)b_prep; (void)opts;
    return NULL;
}
