/* hyq/dqe.h - Dissipative Quantum Eigensolver (Phase 16, r026a): Ding-Chen-Lin (2024, arXiv:2308.15676)
   quadrature-filtered single-ancilla Lindbladian cooling and Cubitt (2023, arXiv:2303.11962) weak-measurement
   local-projector cooling via unrolled Stinespring bath ancillas.
   Additive to HYQ_ABI = 3: includes core.h and primitives.h only; pure C99, zero mutable global state. */
#ifndef HYQ_DQE_H
#define HYQ_DQE_H

#include "core.h"
#include "primitives.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HYQ_DQE_MAX_QUBITS     = 62,
    HYQ_DQE_MAX_QUAD_ORDER = 512
};

/* Mode A spectral filter family */
enum {
    HYQ_DQE_FILTER_ERF      = 1, /* Soft-box difference of erfs on [-a, -b] smoothed by sigma (default) */
    HYQ_DQE_FILTER_GAUSSIAN = 2  /* Gaussian bandpass exp(-(omega + omega_0)^2 / (2 sigma^2))           */
};

/* Mode A quadrature dilation splitting order */
enum {
    HYQ_DQE_SPLIT_FIRST  = 1, /* 1st-order forward time-walk (O(tau) Lamb-shift error)                  */
    HYQ_DQE_SPLIT_STRANG = 2  /* 2nd-order symmetric Strang time-walk (O(tau^2) reduced error, default) */
};

/* Checkpoint evaluation schedule for hyq_alg::next / feed */
enum {
    HYQ_DQE_EVAL_PROGRESSIVE = 1, /* One request per checkpoint r = 0..K (budget + energy_tol stop, def) */
    HYQ_DQE_EVAL_BATCH_ALL   = 2, /* Single batched request evaluating all checkpoints r = 0..K at once  */
    HYQ_DQE_EVAL_FINAL_ONLY  = 3  /* Single request evaluating only final cooled circuit r = K           */
};

/* Mode B local anti-commuting Pauli kick selection on supp(P_b) */
enum {
    HYQ_DQE_KICK_CYCLE_SUPPORT = 1, /* Deterministically cycle qubit q across supp(P_b) per sweep (def) */
    HYQ_DQE_KICK_FIRST_QUBIT   = 2  /* Always kick lowest-index qubit q = ctz(x_b | z_b)                */
};

/* LP64 layout: 8 + 14*4 + 6*8 + 2*8 = 128 bytes exact, zero implicit compiler padding */
typedef struct {
    size_t   struct_size;           /* offset 0:   sizeof(hyq_dqe_lindblad_options) == 128 on LP64      */
    int32_t  rounds;                /* offset 8:   R >= 1 cooling rounds (default 4; n + R <= 62)       */
    int32_t  filter_kind;           /* offset 12:  HYQ_DQE_FILTER_* (default HYQ_DQE_FILTER_ERF)        */
    int32_t  quad_order;            /* offset 16:  N_q in 0..512 (0 => auto Nyquist >= 4; default 0)    */
    int32_t  split_order;           /* offset 20:  HYQ_DQE_SPLIT_* (default HYQ_DQE_SPLIT_STRANG)       */
    int32_t  trotter_order;         /* offset 24:  1 | 2 for coherent H steps (default 2)               */
    int32_t  trotter_steps_ds;      /* offset 28:  >= 1 sub-steps per delta_s increment (default 1)     */
    int32_t  dilation_substeps;     /* offset 32:  m_G >= 1 sub-steps for exp(-i sqrt(tau) G) (def 1)   */
    int32_t  coherent_drift;        /* offset 36:  0 | 1 append exp(-i H tau) per round (default 1)     */
    int32_t  eval_schedule;         /* offset 40:  HYQ_DQE_EVAL_* (default HYQ_DQE_EVAL_PROGRESSIVE)    */
    int32_t  group_commuting;       /* offset 44:  0 | 1 QWC cliques when shots_per_group > 0 (def 1)   */
    int32_t  fold;                  /* offset 48:  odd >= 1 native gate-folding factor (default 1)      */
    int32_t  stall_rounds;          /* offset 52:  >= 1 consecutive tol hits to stop early (default 2)  */
    int32_t  measure_ancilla_jumps; /* offset 56:  0 (def, ReadoutFix(n_sys)-safe) | 1 (<(I-Z_anc)/2>)  */
    int32_t  reserved;              /* offset 60:  explicit LP64 pad (always 0)                         */
    double   tau;                   /* offset 64:  dissipative step size tau > 0 (default 1.0)          */
    double   gap_est;               /* offset 72:  Delta > 0 (0.0 => auto max(0.1, 0.25 * ||H_nid||_1)) */
    double   spec_bound;            /* offset 80:  ERF a or GAUSS omega_0 > 0 (0.0 => auto 2*||H_nid||_1)*/
    double   filter_sigma;          /* offset 88:  sigma > 0 (0.0 => auto 0.22*Delta ERF, 0.35*Delta G) */
    double   quad_s_max;            /* offset 96:  S_max > 0 (0.0 => auto 3.0 / sigma)                  */
    double   energy_tol;            /* offset 104: PROGRESSIVE rel tol >= 0 (default 0.0 = disabled)    */
    uint64_t shots_per_group;       /* offset 112: 0 => exact HYQ_AVERAGES; > 0 => QWC shot sampling    */
    uint64_t seed;                  /* offset 120: SplitMix64 request_id seed (default 1)               */
} hyq_dqe_lindblad_options;

/* LP64 layout: 8 + 10*4 + 3*8 + 2*8 = 88 bytes exact, zero implicit compiler padding */
typedef struct {
    size_t   struct_size;           /* offset 0:  sizeof(hyq_dqe_local_options) == 88 on LP64           */
    int32_t  sweeps;                /* offset 8:  >= 1 passes over B non-id terms (def 2; if max_steps=0)*/
    int32_t  max_steps;             /* offset 12: 0 => sweeps * B; > 0 => exact S ancillas (n + S <= 62)*/
    int32_t  kick_kind;             /* offset 16: HYQ_DQE_KICK_* (default HYQ_DQE_KICK_CYCLE_SUPPORT)   */
    int32_t  weight_proportional;   /* offset 20: 0 | 1 eps_b = strength * |c_b|/max|c| (default 1)     */
    int32_t  sort_by_weight;        /* offset 24: 0 | 1 descending |c_b| order (default 1)              */
    int32_t  eval_schedule;         /* offset 28: HYQ_DQE_EVAL_* (default HYQ_DQE_EVAL_PROGRESSIVE)     */
    int32_t  group_commuting;       /* offset 32: 0 | 1 QWC cliques when shots_per_group > 0 (def 1)    */
    int32_t  fold;                  /* offset 36: odd >= 1 native gate-folding factor (default 1)       */
    int32_t  stall_rounds;          /* offset 40: >= 1 consecutive tol hits to stop early (default 2)   */
    int32_t  measure_ancilla_jumps; /* offset 44: 0 (def, ReadoutFix(n_sys)-safe) | 1 (<(I-Z_anc)/2>)   */
    double   strength;              /* offset 48: weak-measurement click prob in (0, 1] (default 0.5)   */
    double   cooling_decay;         /* offset 56: >= 0 per-sweep decay (default 0.0)                    */
    double   energy_tol;            /* offset 64: PROGRESSIVE rel tol >= 0 (default 0.0 = disabled)     */
    uint64_t shots_per_group;       /* offset 72: 0 => exact HYQ_AVERAGES; > 0 => QWC shot sampling     */
    uint64_t seed;                  /* offset 80: SplitMix64 request_id seed (default 1)                */
} hyq_dqe_local_options;

typedef struct {
    double   energy;        /* <H x I_anc> expectation value */
    double   energy_var;    /* variance of <H x I_anc> (0.0 when shots_per_group == 0) */
    double   anc_jump_rate; /* <(I - Z_{N-1})/2> in [0, 1] if measured, else -1.0 */
    int32_t  total_qubits;  /* circuit->nqubits (n_sys + ancillas_used) */
    uint32_t flags;         /* OR of consumed hyq_result.flags */
    hyq_cost cost;          /* backend cost of the single request */
} hyq_dqe_round_value;

void hyq_dqe_lindblad_options_init(hyq_dqe_lindblad_options *opts);
void hyq_dqe_local_options_init   (hyq_dqe_local_options *opts);

/* Owned, content-hashed, parameter-free (nparams == 0) circuit builders.
   - init_circuit == NULL prepares |0...0> on qubits 0..nqubits-1; when non-NULL, init_circuit->nqubits must equal
     nqubits, and init_theta (NULL iff init_circuit->nparams == 0) is bound into constant angles (HYQ_E_NUMERIC if
     any bound angle is non-finite, Trap #48).
   - couplings == NULL (with n_couplings == 0) uses the default 3*nqubits interleaved 1-local Pauli pool
     {Z_0, X_0, Y_0, Z_1, X_1, Y_1, ...}. Non-NULL couplings require n_couplings >= 1 valid non-identity Hermitian
     observables on nqubits.
   - round_upto in 0..opts->rounds (0 => nqubits-wide bound init_circuit; r => (nqubits + r)-qubit unrolled circuit).
   - steps_upto in 0..S_total (0 => nqubits-wide bound init_circuit; s => (nqubits + s)-qubit unrolled circuit). */
int hyq_dqe_lindblad_circuit_new(int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                                 const hyq_observable *H, const hyq_observable *couplings, size_t n_couplings,
                                 const hyq_dqe_lindblad_options *opts, int32_t round_upto,
                                 hyq_owned_circuit **out);

int hyq_dqe_local_circuit_new   (int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                                 const hyq_observable *H, const hyq_dqe_local_options *opts, int32_t steps_upto,
                                 hyq_owned_circuit **out);

/* One-request evaluator of <H x I_anc> (and optional last-ancilla jump probability <(I - Z_{N-1})/2> when
   measure_last_ancilla == 1 and cooled_circuit->nqubits > n_sys) on any hyq_backend. */
int hyq_dqe_eval_round          (const hyq_circuit *cooled_circuit, int32_t n_sys, const hyq_observable *H,
                                 hyq_backend *backend, uint64_t shots_per_group, int32_t group_commuting,
                                 int32_t fold, int32_t measure_last_ancilla, uint64_t request_id,
                                 hyq_dqe_round_value *out);

/* Algorithm constructors (all inputs deep-copied; NULL on invalid arguments).
   Report contract: values = [E_final] (nvalues == 1), error = sqrt(Var E_final) when sampled else |E_final - E_prev|
   (0.0 if 1 checkpoint), problem_size = 2^nqubits, quantum_size = 2^(nqubits + max_ancillas_evaluated). */
hyq_alg *hyq_dqe_lindblad_new   (int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                                 const hyq_observable *H, const hyq_observable *couplings, size_t n_couplings,
                                 const hyq_dqe_lindblad_options *opts);

hyq_alg *hyq_dqe_local_new      (int32_t nqubits, const hyq_circuit *init_circuit, const double *init_theta,
                                 const hyq_observable *H, const hyq_dqe_local_options *opts);

/* Borrowed trajectory arrays of length *npoints_out (valid until next feed() or destroy()).
   Optional output pointers (ancillas_out, energies_out, variances_out, jump_rates_out) may be NULL.
   ancillas_out[k] is the number of bath ancillas at checkpoint k (0, 1, ..., R in Mode A; 0, B, 2B, ..., S in Mode B);
   jump_rates_out[k] is <(I - Z_{n + anc - 1})/2> when measure_ancilla_jumps == 1 and anc > 0, else -1.0. */
int hyq_dqe_history             (const hyq_alg *alg, size_t *npoints_out, const int32_t **ancillas_out,
                                 const double **energies_out, const double **variances_out,
                                 const double **jump_rates_out);

/* Owned copy of the cooled circuit at checkpoint_index (0..ncheckpoints-1; -1 => lowest-energy evaluated checkpoint,
   or the final target checkpoint if no feed() has completed yet). Free with hyq_owned_circuit_destroy. */
int hyq_dqe_circuit             (const hyq_alg *alg, int32_t checkpoint_index, hyq_owned_circuit **out);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_DQE_H */
