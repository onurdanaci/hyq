/* hyq/primitives.h - Hadamard-test and copy-based (SWAP-test) circuit primitives with exact controlled-gate
   lowering, as owned, content-hashed hyq_circuit builders plus one-request evaluators on any hyq_backend.
   Additive to HYQ_ABI = 3: includes core.h only, pure C99, no mutable global state.

   Conventions
   - Inputs are borrowed only for the duration of a call; every builder returns a new hyq_owned_circuit (free with
     hyq_owned_circuit_destroy) whose hyq_circuit is valid until then. Its id is a content hash of (nqubits,
     nparams, every op field) - no heap address (Trap #35 / #49) - and unused angle slots are scrubbed to
     param = -1, scale = shift = 0 (Trap #35 / #39).
   - Parameter layout of combined circuits: the operands' parameters are concatenated in argument order
     (theta = [theta_a..., theta_b..., ...]); each operand's angles are re-indexed by its offset.
   - Controlled lowering (control c, exact including the phase between the control branches; only a global phase
     of the whole circuit may differ): X -> CX, Z -> CZ, Y -> SDG;CX;S, H -> RY(-pi/4);CZ;RY(+pi/4),
     S / SDG -> CP(+-pi/2) = RZ(c, +-pi/4) RZ(t, +-pi/4) RZZ(c, t, -+pi/4), SX -> C(RX(pi/2)); RZ(c, +pi/4),
     RX / RY / RZ -> halving sandwich R(t/2); CZ|CX|CX; R(-t/2); CZ|CX|CX, PRX -> RZ(-a1); C(RX(a0)); RZ(+a1),
     U3 -> C(RZ(a2)); C(RY(a0)); C(RZ(a1)), RZZ / PAULI_ROT -> P(+a0/2) then (Z_c P)(-a0/2), CX -> CCX (6 CX),
     CZ -> H;CCX;H, SWAP -> CSWAP = CX;CCX;CX, ECR -> C(PAULI_ROT(+pi/2; x = 1 << q1, z = 1 << q0)); CX(c, q0).
   - imag_part: HYQ_PRIM_REAL measures X on the ancilla (<Z_anc> = Re), HYQ_PRIM_IMAG measures Y (SDG;H, <Z_anc> =
     Im), HYQ_PRIM_BODY_ONLY stops after the controlled body (for caller-supplied tails). */
#ifndef HYQ_PRIMITIVES_H
#define HYQ_PRIMITIVES_H

#include "core.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { HYQ_PRIM_MAX_QUBITS = 62 };

enum {
    HYQ_PRIM_BODY_ONLY = -1,
    HYQ_PRIM_REAL      = 0,
    HYQ_PRIM_IMAG      = 1
};

/* overlap Hadamard test wiring */
enum {
    HYQ_OVERLAP_CTRL_BOTH  = 0, /* H; X; C(U_a); X; C(U_b)          (anc branch 0: psi_a, branch 1: psi_b) */
    HYQ_OVERLAP_CTRL_UDAG_U = 1 /* H; C(U_b); C(U_a^dagger)  (time order: U_b first, then U_a^dagger)    */
};

/* ---- Owned circuit handle ---- */
typedef struct hyq_owned_circuit hyq_owned_circuit;
const hyq_circuit *hyq_owned_circuit_get(const hyq_owned_circuit *c);
void hyq_owned_circuit_destroy(hyq_owned_circuit *c);
/* deep copy of a valid circuit (r022b): unused angle slots scrubbed, PAULI_ROT q[0] = lowest acted-on qubit, id =
   content hash (the source id is NOT kept). HYQ_E_ARG on an invalid circuit (gate, qubit, mask, param, non-finite). */
int hyq_owned_circuit_new(const hyq_circuit *src, hyq_owned_circuit **out);

/* ---- Generic transforms ---- */
/* U on qubits 0..n-1 controlled by qubit n (n + 1 qubits, same parameters). */
int hyq_prim_controlled_new(const hyq_circuit *U, hyq_owned_circuit **out);
/* Exact adjoint U^dagger (reverse order; S <-> SDG, SX -> SX;X, rotations negated, PRX(-a0, a1),
   U3(-a0, -a2, -a1); H, X, Y, Z, CX, CZ, SWAP, ECR self-inverse). */
int hyq_prim_adjoint_new(const hyq_circuit *U, hyq_owned_circuit **out);

/* ---- Standard Hadamard test (n + 1 qubits, anc = n, measure Z_anc) ---- */
/* <Z_anc> = Re / Im <psi|P|psi>, psi = prep|0>, P = (x, z) (x & z bit => Y), (x | z) < 2^n. */
int hyq_prim_hadamard_pauli_new(const hyq_circuit *prep, uint64_t x, uint64_t z, int32_t imag_part,
                                hyq_owned_circuit **out);
/* <Z_anc> = Re / Im <psi|exp(-i angle/2 P)|psi>. angle.param (if >= 0) indexes prep's theta vector; the result has
   nparams = max(prep->nparams, angle.param + 1). */
int hyq_prim_hadamard_pauli_rot_new(const hyq_circuit *prep, uint64_t x, uint64_t z, hyq_angle angle,
                                    int32_t imag_part, hyq_owned_circuit **out);
/* <Z_anc> = Re / Im <psi|U|psi>; U->nqubits == prep->nqubits; theta = [theta_prep..., theta_U...]. */
int hyq_prim_hadamard_unitary_new(const hyq_circuit *prep, const hyq_circuit *U, int32_t imag_part,
                                  hyq_owned_circuit **out);

/* ---- Overlap Hadamard test (n + 1 qubits): <X_anc> + i <Y_anc> = +<psi_a|psi_b> (not the conjugate) ---- */
int hyq_prim_overlap_hadamard_new(const hyq_circuit *U_a, const hyq_circuit *U_b, int32_t mode, int32_t imag_part,
                                  hyq_owned_circuit **out);

/* ---- Matrix-element Hadamard test (n + 1 qubits): CTRL_BOTH body, then X_anc / Y_anc (x) P measured directly
   (no controlled P): <X_anc P> = Re <psi_a|P|psi_b>, <Y_anc P> = Im. The returned circuit (REAL / IMAG) ends with
   the basis tail; measure Z_anc prod_{q in supp P} Z_q. ---- */
int hyq_prim_matrix_element_pauli_new(const hyq_circuit *U_a, const hyq_circuit *U_b, uint64_t x, uint64_t z,
                                      int32_t imag_part, hyq_owned_circuit **out);

/* ---- Copy-based tests ---- */
/* Ancilla SWAP test (2n + 1 qubits: U_a on 0..n-1, U_b on n..2n-1, anc = 2n): <Z_anc> = Tr(rho sigma). */
int hyq_prim_swap_test_new(const hyq_circuit *U_a, const hyq_circuit *U_b, hyq_owned_circuit **out);
/* Destructive SWAP test (2n qubits, no ancilla, n <= 31): U_a, U_b, then CX(q, n + q); H(q). Estimator:
   E[(-1)^popcount(a & b)] = Tr(rho sigma), a = key bits 0..n-1, b = key bits n..2n-1. */
int hyq_prim_destructive_swap_new(const hyq_circuit *U_a, const hyq_circuit *U_b, hyq_owned_circuit **out);
/* Parity estimate from a destructive-SWAP histogram (validated like a backend reply): mean and its variance. */
int hyq_prim_destructive_swap_parity(int32_t n, size_t nkeys, const uint64_t *keys, const uint64_t *counts,
                                     double *mean, double *var_mean);
/* Multi-copy controlled SWAP (2 n_copies n + 1 <= 62 qubits): copy k of U_a on k n.., copy k of U_b on
   (n_copies + k) n.., anc last. <Z_anc> = Tr(rho sigma)^n_copies. */
int hyq_prim_multicopy_swap_new(const hyq_circuit *U_a, const hyq_circuit *U_b, int32_t n_copies,
                                hyq_owned_circuit **out);
/* Generalized Helstrom / swap-test classifier (2 n_copies n + 2 <= 62 qubits): label L = 2 n_copies n prepared as
   sqrt(w_+)|0> + sqrt(1 - w_+)|1>; data copies k n.. get U_plus when L = 0, U_minus when L = 1; test copies
   (n_copies + k) n.. get U_test; anc A = L + 1 runs the SWAP test of data vs test. Measure Z_A Z_L:
   <Z_A Z_L> = w_+ |<psi_+|psi~>|^(2 n_copies) - (1 - w_+) |<psi_-|psi~>|^(2 n_copies) (mixed: Tr(rho tau)^n_copies).
   theta = [theta_plus..., theta_minus..., theta_test...]. 0 <= weight_plus <= 1. */
int hyq_prim_helstrom_classifier_new(const hyq_circuit *U_plus, const hyq_circuit *U_minus,
                                     const hyq_circuit *U_test, int32_t n_copies, double weight_plus,
                                     hyq_owned_circuit **out);

/* ---- One-request evaluators ---- */
typedef struct {
    size_t   struct_size;
    uint64_t shots;        /* 0 => direct expectations (HYQ_AVERAGES, shots = 0); > 0 => shot estimates (default 0) */
    int32_t  fold;         /* odd >= 1 (default 1) */
    int32_t  use_averages; /* destructive SWAP: 1 => diagonal-observable path when n <= 6 (default 1) */
    uint64_t request_id;   /* 0 => content-derived (default 0) */
} hyq_prim_eval_options;

typedef struct {
    double   re, im;          /* the estimated (complex) value; im = 0 for real-valued primitives */
    double   var_re, var_im;  /* variance of the estimates (sum over the measured groups) */
    uint32_t flags;           /* OR of the item result flags */
    uint32_t reserved;
    hyq_cost cost;            /* the backend's cost for the one request */
} hyq_prim_value;

void hyq_prim_eval_options_init(hyq_prim_eval_options *o);
/* Each evaluator issues exactly one request through backend->run (theta: the built circuit's parameter layout,
   may be NULL when it has none) and returns HYQ_OK, a validation error, or the backend's / an item's status. */
/* <psi|U|psi>: one body (BODY_ONLY) with two tails (anc X, anc Y) sharing it. */
int hyq_prim_eval_hadamard_unitary(const hyq_circuit *prep, const hyq_circuit *U, const double *theta,
                                   hyq_backend *backend, const hyq_prim_eval_options *opts, hyq_prim_value *out);
/* <psi_a|psi_b> through hyq_prim_overlap_hadamard_new(mode, BODY_ONLY) and two tails. */
int hyq_prim_eval_overlap(const hyq_circuit *U_a, const hyq_circuit *U_b, int32_t mode, const double *theta,
                          hyq_backend *backend, const hyq_prim_eval_options *opts, hyq_prim_value *out);
/* <psi_a|O|psi_b> for a Pauli sum O: qubit-wise-commuting groups of O, 2 C tails (<X_anc O_g>, <Y_anc O_g>). */
int hyq_prim_eval_matrix_element(const hyq_circuit *U_a, const hyq_circuit *U_b, const hyq_observable *O,
                                 const double *theta, hyq_backend *backend, const hyq_prim_eval_options *opts,
                                 hyq_prim_value *out);
/* Tr(rho sigma) by the ancilla SWAP test. */
int hyq_prim_eval_swap_test(const hyq_circuit *U_a, const hyq_circuit *U_b, const double *theta,
                            hyq_backend *backend, const hyq_prim_eval_options *opts, hyq_prim_value *out);
/* Tr(rho sigma) by the destructive SWAP test: HYQ_COUNTS parity when shots > 0 && (n > 6 || !use_averages), else
   the 4^n-term diagonal observable prod_q (I + Z_q + Z_{n+q} - Z_q Z_{n+q}) / 2 as HYQ_AVERAGES (n <= 6). */
int hyq_prim_eval_destructive_swap(const hyq_circuit *U_a, const hyq_circuit *U_b, const double *theta,
                                   hyq_backend *backend, const hyq_prim_eval_options *opts, hyq_prim_value *out);
/* Tr(rho sigma)^n_copies by the multi-copy controlled SWAP. */
int hyq_prim_eval_multicopy_swap(const hyq_circuit *U_a, const hyq_circuit *U_b, int32_t n_copies,
                                 const double *theta, hyq_backend *backend, const hyq_prim_eval_options *opts,
                                 hyq_prim_value *out);
/* <Z_A Z_L> of hyq_prim_helstrom_classifier_new. */
int hyq_prim_eval_helstrom(const hyq_circuit *U_plus, const hyq_circuit *U_minus, const hyq_circuit *U_test,
                           int32_t n_copies, double weight_plus, const double *theta, hyq_backend *backend,
                           const hyq_prim_eval_options *opts, hyq_prim_value *out);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_PRIMITIVES_H */
