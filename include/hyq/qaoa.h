/* hyq/qaoa.h - additive QAOA constructor (r016) on the frozen HYQ_ABI = 3 surface.
   Includes only core.h and opt.h; pure C99 and C++17 clean. Never includes device.h, compile.h, sim.h or cal.h. */
#ifndef HYQ_QAOA_H
#define HYQ_QAOA_H
#include "core.h"
#include "opt.h"
#ifdef __cplusplus
extern "C" {
#endif

#define HYQ_QAOA_MAX_DEPTH 65536 /* keeps 2 p and the op count far from int32 / size_t overflow */

enum {
    HYQ_QAOA_MIXER_X       = 1, /* |+>^n init, mixer prod_q RX(2 beta_l) = exp(-i beta_l sum_q X_q) */
    HYQ_QAOA_MIXER_XY_RING = 2  /* X-prepared init_bitstring, mixer prod over even-then-odd ring bonds (a, b) of
                                   exp(-i beta_l (X_a X_b + Y_a Y_b) / 2): conserves Hamming weight; nqubits >= 2 */
};

typedef struct {
    size_t   struct_size;
    int32_t  depth_p;            /* 1 <= p <= HYQ_QAOA_MAX_DEPTH (default 2); nparams = 2 p: theta = (gamma_0..gamma_{p-1}, beta_0..beta_{p-1}) */
    int32_t  mixer_kind;         /* HYQ_QAOA_MIXER_* (default X) */
    uint64_t init_bitstring;     /* XY_RING initial computational state (bit q = qubit q); ignored for X */
    uint64_t shots_per_eval;     /* 0 => exact <H_C> per point (HYQ_FLAG_EXACT); > 0 => shot-sampled mean + variance */
    uint64_t final_sample_shots; /* 0 => no decode; > 0 => one HYQ_COUNTS item at the best angles, best bitstring decoded */
    uint64_t seed;               /* mixed into circuit ids */
} hyq_qaoa_options;

/* Defaults: depth_p 2, MIXER_X, init_bitstring 0, shots_per_eval 0, final_sample_shots 0, seed 0. */
void hyq_qaoa_options_init(hyq_qaoa_options *opts);

/* cost_H must be diagonal (every term x == 0, z bits < nqubits, finite coeff); 1 <= nqubits <= 62.
   The optimizer is borrowed (never destroyed) and must ask points of dimension 2 * depth_p.
   report(): nvalues = 3 + 2 p;
     values[0]            best expected cost <H_C> (identity offset included)
     values[1]            best sampled bitstring as a double (-1.0 when final_sample_shots == 0; exact for nqubits <= 53)
     values[2]            its classical cost C(z) (0.0 when final_sample_shots == 0)
     values[3 .. 3+p-1]   gamma at the best point; values[3+p .. 3+2p-1] beta at the best point
   error = 0.0 (exact) or sqrt(var) of the best expected cost (shots_per_eval > 0). Returns NULL on invalid input. */
hyq_alg *hyq_qaoa_new(int32_t nqubits, const hyq_observable *cost_H, const hyq_qaoa_options *opts, hyq_opt *opt);

/* Classical C(z) = sum_t c_t (-1)^popcount(z & z_t); NAN on invalid input (non-diagonal, out-of-range bits,
   non-finite coefficients, bitstring >= 2^nqubits, nqubits outside [1, 62]). */
double hyq_qaoa_eval_cost(int32_t nqubits, const hyq_observable *cost_H, uint64_t bitstring);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_QAOA_H */
