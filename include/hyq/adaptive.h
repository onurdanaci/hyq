/* hyq/adaptive.h - quantum natural gradient (QNG), McLachlan variational imaginary-time evolution (VarQITE) and
   shadow-pool ADAPT-VQE (r023c). Additive to HYQ_ABI = 3: includes core.h, opt.h, shadows.h and primitives.h only;
   pure C99, no mutable global state.

   Conventions
   - Untied occurrences. Every active parameterized angle occurrence u of the ansatz (param >= 0, scale != 0) is
     lowered to one Pauli rotation exp(-i theta~_u / 2 P_u), theta~_u = s_u theta_{p(u)} + b_u:
     - RX / RY / RZ / RZZ / PAULI_ROT map directly.
     - PRX(a0, a1) becomes, in time order, RZ(-a1); RX(a0); RZ(+a1).
     - U3(a0, a1, a2) becomes RZ(a2); RY(a0); RZ(a1).
     This preserves the state up to a global phase. Constant angles stay constants. The lowered circuit is
     content-hashed (Trap #35 / #39 / #49).
   - Gradient by the exact parameter shift (+-pi/2) per occurrence, with chain rule dE/dtheta_p = sum_{u: p(u) = p}
     s_u dE/dtheta~_u. Fubini-Study metric g_pq = sum_{u in p, v in q} s_u s_v g~_uv, where:
       DIAG        g~_uu = (1 - F(theta~, theta~ + pi e_u)) / 4                       (overlap_mode circuits)
       BLOCK_DIAG  ASAP layers of qubit-disjoint occurrences; for u, v in one layer
                   g~_uv = (<P_u P_v> - <P_u><P_v>) / 4 in the layer's prefix state (one QWC item per layer);
                   0 across layers
       FULL        DIAG on the diagonal; off-diagonal g~_uv = -(1/8)[F++ - F+- - F-+ + F--] at shifts +-pi/2
   - Step: g is symmetrized, scaled by max |g_ij| (g == 0 => pure damping, Trap #30) and diagonalized by Jacobi.
     Negative eigenvalues are clipped to 0 when clip_psd. The solve is (g_PSD + lambda I) dtheta = -alpha grad E,
     with alpha = step_size for QNG and alpha = step_size / 2 for VarQITE (McLachlan: g dtheta/dtau = -grad E / 2).
     Every theta and every bound angle is checked finite (HYQ_E_NUMERIC, Trap #48).
   - Iteration k measures E_k, grad E_k and g_k at theta_k in ONE request. The run stops when
     ||grad E_k||_inf <= grad_tol or k == max_steps; otherwise theta_{k+1} = theta_k + dtheta.
     enforce_monotonic: if E_{k+1} > E_k, theta_{k+1} is retried with half the step, up to max_backtracks times.
     Report values = [E_final, theta_final[0..P-1]]. error = ||grad E||_inf at the final point.
     problem_size = quantum_size = 2^n.
   - shots_per_group == 0 asks for direct expectation values (HYQ_FLAG_EXACT on simulators). Otherwise:
     - <H> uses QWC tails;
     - fidelities use overlap_mode circuits with metric_shots: ADJOINT is COUNTS key 0, DESTRUCTIVE_SWAP is COUNTS
       parity, SWAP_TEST is <Z_anc>;
     - BLOCK_DIAG layers are measured in their QWC basis.
   - Shadow-pool ADAPT-VQE. The pool A_k are Hermitian Pauli sums whose terms commute pairwise, so that
     exp(-i theta / 2 A_k) = prod_t PAULI_ROT(c_t theta). Gradients are g_k = <C_k> with C_k = (i/2)[A_k, H],
     precomputed by Pauli algebra.
     - Each macro-step screens all M gradients from ONE request: either one HYQ_COUNTS classical-shadow batch
       (n_snapshots settings keyed on seed ^ m, Trap #8; median-of-means with mom_k blocks; optional readout
       inverse), or one exact HYQ_AVERAGES item (use_exact_gradients).
     - k* = argmax_k |g_k| (k* != k_prev unless allow_repeat_adjacent or pool_size == 1). It stops if
       |g_{k*}| < grad_tol or max_ops operators are already appended. Otherwise it appends
       A_{k*} and re-optimizes every angle with the inner optimizer, warm-started at [theta_prev, 0].
     - Inner optimizers: COBYLA / SPSA / CMA-ES through hyq_vqe, or QNG with BLOCK_DIAG (inner_max_evals is then
       its max_steps and inner_rhobeg its step size; enforce_monotonic with 8 backtracks).
     - Pool terms must be non-identity, with finite non-zero coefficients.
     - Report values = [E_final, theta_0 .. theta_{m-1}]: E_final is the last inner-optimizer energy (the screened
       reference energy when nothing was appended); error = max_k |g_k| at the last screening.
   - Constructors return NULL on invalid arguments. */
#ifndef HYQ_ADAPTIVE_H
#define HYQ_ADAPTIVE_H

#include "core.h"
#include "opt.h"
#include "shadows.h"
#include "primitives.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HYQ_METRIC_DIAG       = 1, /* O(P): exact 1-shift diagonal g_uu = (1 - F(theta + pi e_u)) / 4     */
    HYQ_METRIC_BLOCK_DIAG = 2, /* O(layers): commuting qubit-disjoint layer covariance Cov(P_a,P_b)/4 */
    HYQ_METRIC_FULL       = 3  /* O(P^2): exact 4-shift Mari-Bromley-Killoran overlap Hessian         */
};

enum {
    HYQ_ADAPT_INNER_COBYLA = 1,
    HYQ_ADAPT_INNER_SPSA   = 2,
    HYQ_ADAPT_INNER_CMAES  = 3,
    HYQ_ADAPT_INNER_QNG    = 4  /* QNG with HYQ_METRIC_BLOCK_DIAG */
};

typedef struct {
    size_t   struct_size;
    int32_t  metric_kind;       /* default BLOCK_DIAG for QNG, FULL for VarQITE                        */
    int32_t  overlap_mode;      /* 1=ADJOINT (default), 2=DESTRUCTIVE_SWAP, 3=SWAP_TEST                */
    int32_t  group_commuting;   /* 1 => QWC cliques on <H> (default 1)                                 */
    int32_t  clip_psd;          /* 1 => clip negative noisy metric eigenvalues before +lambda I (def 1)*/
    int32_t  enforce_monotonic; /* 1 => halve step up to max_backtracks if E rises (default 0)         */
    int32_t  max_backtracks;    /* >= 0 (default 4 when enforce_monotonic == 1)                        */
    size_t   max_steps;         /* >= 1 (default 100)                                                  */
    double   step_size;         /* QNG: eta > 0 (def 0.1); VarQITE: dtau > 0 (def 0.05)                */
    double   reg_lambda;        /* Tikhonov damping lambda >= 1e-12 (default 1e-3)                     */
    double   grad_tol;          /* stop when ||grad E||_inf <= grad_tol (default 1e-6)                 */
    uint64_t shots_per_group;   /* 0 => exact; > 0 => sampled QWC + overlap shots                      */
    uint64_t metric_shots;      /* 0 => follows shots_per_group                                        */
    uint64_t seed;
} hyq_qng_options;

typedef struct {
    size_t   struct_size;
    size_t   max_ops;               /* max appended pool operators >= 1 (default 12)                   */
    int32_t  use_exact_gradients;   /* 0 => 1 shadow batch/step (def); 1 => shots=0 exact <i[A_k,H]/2> */
    int32_t  allow_repeat_adjacent; /* 0 => forbid k* == k_prev when pool_size > 1 (default 0)         */
    int32_t  mom_k;                 /* shadow median-of-means blocks >= 1 (default 5)                  */
    int32_t  inner_opt_kind;        /* 1=COBYLA (def), 2=SPSA, 3=CMAES, 4=QNG_BLOCK_DIAG               */
    size_t   inner_max_evals;       /* optimizer budget per macro-step (default 250)                   */
    size_t   n_snapshots;           /* shadow settings S per macro-step (default 1024)                 */
    uint64_t shadow_reps;           /* shots per shadow setting >= 1 (default 1)                       */
    uint64_t inner_shots_per_group; /* inner VQE shots per QWC group (0 => exact)                      */
    int32_t  group_commuting;       /* inner VQE QWC grouping (default 1)                              */
    int32_t  fold;                  /* odd >= 1 (default 1)                                            */
    double   grad_tol;              /* stop when max_k |g_k| < grad_tol (default 1e-3)                 */
    double   inner_rhobeg;          /* COBYLA rhobeg / SPSA a / CMAES sigma0 / QNG lr (0 => default)   */
    const double *ro_u;             /* optional [nqubits] shadow readout inverse                       */
    const double *ro_d;             /* optional [nqubits] shadow readout inverse                       */
    uint64_t seed;
} hyq_shadow_adapt_options;

void hyq_qng_options_init         (hyq_qng_options *opts);
void hyq_varqite_options_init     (hyq_qng_options *opts);
void hyq_shadow_adapt_options_init(hyq_shadow_adapt_options *opts);

/* ansatz with nparams >= 1; theta0 [nparams] finite. */
hyq_alg *hyq_qng_new         (const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0,
                              const hyq_qng_options *opts);
hyq_alg *hyq_varqite_new     (const hyq_circuit *ansatz, const hyq_observable *H, const double *theta0,
                              const hyq_qng_options *opts);
/* ref_circuit parameter-free (n <= 62); pool [pool_size >= 1] of commuting-term Hermitian Pauli sums
   (non-identity terms, each coefficient c != 0 with 2c finite). */
hyq_alg *hyq_shadow_adapt_new(const hyq_circuit *ref_circuit, const hyq_observable *H,
                              const hyq_observable *pool, size_t pool_size,
                              const hyq_shadow_adapt_options *opts);

/* Energies E_0 .. E_K at every accepted iterate (borrowed, valid until the next feed or destroy: the array
   grows by realloc). HYQ_E_ARG if alg is not a
   QNG / VarQITE object. */
int hyq_qng_trajectory(const hyq_alg *alg, size_t *nsteps_out, const double **energies_out);
/* Owned copy of the current ADAPT circuit (ref + appended rotations; nparams = appended count); free with
   hyq_owned_circuit_destroy. HYQ_E_ARG if alg is not a shadow-ADAPT object. */
int hyq_shadow_adapt_circuit(const hyq_alg *alg, hyq_owned_circuit **out);
/* Per macro-step m (borrowed arrays of nsteps):
   - pool_indices_out[m]: chosen operator, -1 when the run stopped at that screening;
   - max_grads_out[m]: max_k |g_k|;
   - energies_out[m]: energy after the inner re-optimization; at the stopping screening, the last inner energy
     (or the screened reference energy when nothing was appended). */
int hyq_shadow_adapt_history(const hyq_alg *alg, size_t *nsteps_out, const int32_t **pool_indices_out,
                             const double **max_grads_out, const double **energies_out);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_ADAPTIVE_H */
