/* hyq/compile.h - circuit compilation, noise-aware routing, folding, twirling, scheduling, and DD.
   Mandatory pass ordering (prevents transpiler from cancelling folded gates):
     1. Optimize & Noise-Aware Route -> 2. Fold -> 3. Twirl -> 4. Merge 1Q Gates Only -> 5. Schedule -> 6. DD. */
#ifndef HYQ_COMPILE_H
#define HYQ_COMPILE_H

#include "device.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HYQ_COMPILER_QISKIT_C = 1,
    HYQ_COMPILER_TKET_CPP = 2
};

enum {
    HYQ_DD_NONE = 0,
    HYQ_DD_CPMG = 1,
    HYQ_DD_XY4  = 2
};

typedef struct {
    size_t   struct_size;
    int32_t  backend_kind;
    int32_t  opt_level;        /* 0..3 algebraic gate cancellation/fusion & routing effort */
    int32_t  noise_aware;      /* 1 => weight placement/routing by calibration eps2, T1/T2, readout */
    int32_t  fold_one_qubit;   /* 1 (default) => fold both 1Q and 2Q native gates (H4 ZNE: 0.0004 vs 0.015 [R]); 0 => 2Q only */
    int32_t  pauli_twirl_2q;   /* 1 => decompose non-Clifford 2Q (e.g. RZZ) to Clifford+1Q & tag TWIRL_2Q */
    int32_t  dd_kind;          /* HYQ_DD_* on scheduled idle windows >= dd_min_idle_us */
    double   dd_min_idle_us;
    uint64_t seed;             /* RNG seed for Pass 1 routing (keyed on seed, body->id, tail_id only)
                                  and Pass 3 finite Pauli twirling (keyed with fold, twirl_instance, gate_idx) */
} hyq_compile_options;

typedef struct hyq_compiler hyq_compiler;

void          hyq_compile_options_init(hyq_compile_options *opts);
hyq_compiler *hyq_compiler_new(const hyq_hardware *hw, const hyq_compile_options *opts);
int           hyq_compiler_run(void *compiler_self, const hyq_circuit *body, const hyq_circuit *tail,
                               int32_t fold, uint64_t twirl_instance, const hyq_native **out);
int           hyq_compiler_export_qasm3(const hyq_compiler *comp, const hyq_native *nat,
                                        const double *theta, char *buf, size_t buf_cap, size_t *written);
const char   *hyq_compiler_error(const hyq_compiler *comp);
void          hyq_compiler_destroy(hyq_compiler *comp);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_COMPILE_H */
