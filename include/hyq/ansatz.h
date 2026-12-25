/* hyq/ansatz.h - variational ansatz, feature-map and extended quantum-kernel library (r022b).
   Additive to HYQ_ABI = 3: includes core.h, alg.h, shadows.h and primitives.h only; pure C99, no mutable global state.

   Conventions
   - Every circuit builder returns a new hyq_owned_circuit (primitives.h; free with hyq_owned_circuit_destroy) whose
     id is a content hash (no heap address, Trap #35 / #49) and whose unused angle slots are param = -1.
   - Qubit q <-> bit q of a basis index; fermionic mode p <-> qubit p under the Jordan-Wigner (JW) map
     a_p = (X_p + i Y_p)/2 Z_{<p}. Spin orders: HYQ_SPIN_INTERLEAVED (alpha_k = 2k, beta_k = 2k + 1) and
     HYQ_SPIN_BLOCKED (alpha_k = k, beta_k = n_spatial + k).
   - Excitation exponentials use the half-angle convention exp((theta / 2) (T - T^dagger)) for the NP fabric and
     exp(theta (T - T^dagger)) for UCCSD. T - T^dagger = i sum_P c_P P is formed by multiplying the JW factors in C
     (no sign tables); its strings commute, so each P becomes one exact HYQ_PAULI_ROT.
   - Parameter layouts are stated per builder; hyq_*_nparams return the exact count (or < 0 on bad arguments).

   Trap #1 (reachability): simultaneous full CZ layers between RY layers are NOT expressive on 3- and 4-qubit lines
   (<Y_0 Y_2> stays conserved at any depth on 3 qubits). HYQ_ROT_RY + HYQ_CZ HEA layers are provided for
   compatibility only; use hyq_ansatz_ry_cz_new (one CZ bond at a time, dressed by RY on both qubits) when real-state
   reachability matters. */
#ifndef HYQ_ANSATZ_H
#define HYQ_ANSATZ_H

#include "core.h"
#include "alg.h"
#include "shadows.h"
#include "primitives.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================== VQE ansaetze */
enum { HYQ_ROT_RY = 1, HYQ_ROT_RY_RZ = 2, HYQ_ROT_RX_RZ = 3, HYQ_ROT_U3 = 4 };
enum {
    HYQ_TOPO_LINEAR = 1, /* (0,1), (1,2), ..., (n-2,n-1)                                      */
    HYQ_TOPO_RING   = 2, /* LINEAR + (n-1, 0) when n >= 3                                       */
    HYQ_TOPO_BRICK  = 3, /* even bonds (0,1), (2,3), ... then odd bonds (1,2), (3,4), ...       */
    HYQ_TOPO_FULL   = 4, /* all (i, j), i < j, in lexicographic order                           */
    HYQ_TOPO_CUSTOM = 5  /* caller pairs[2 * npairs]                                            */
};

typedef struct {
    size_t         struct_size;
    int32_t        layers;          /* >= 1 (default 1)                                         */
    int32_t        rot_kind;        /* HYQ_ROT_* (default HYQ_ROT_RY_RZ)                        */
    int32_t        entangler_gate;  /* HYQ_CX | HYQ_CZ | HYQ_ECR (default HYQ_CX)                */
    int32_t        topology;        /* HYQ_TOPO_* (default HYQ_TOPO_LINEAR)                     */
    int32_t        final_rot_layer; /* 0 | 1 (default 1)                                        */
    int32_t        reserved;
    size_t         npairs;          /* HYQ_TOPO_CUSTOM only                                     */
    const int32_t *pairs;           /* HYQ_TOPO_CUSTOM only: [2 * npairs] distinct in-range qubits */
} hyq_hea_options;

void    hyq_hea_options_init(hyq_hea_options *opts);
/* layer l = rotations on every qubit (arity 1 RY, 2 RY;RZ, 2 RX;RZ, 3 U3; params l*n*arity + q*arity + k), then the
   entangler on every topology pair; final_rot_layer appends one more rotation layer.
   nparams = (layers + final_rot_layer) * nqubits * arity. */
int32_t hyq_ansatz_hea_nparams(int32_t nqubits, const hyq_hea_options *opts);
int     hyq_ansatz_hea_new(int32_t nqubits, const hyq_hea_options *opts, hyq_owned_circuit **out);

/* Trap #1 single-bond RY-CZ: X on init_bitstring bits, RY(theta_q) on every qubit, then nbonds bonds alternating
   even / odd parity, each CZ(q, q+1) followed immediately by RY(q), RY(q+1). nbonds == 0 => default
   (n == 1 ? 0 : n == 2 ? 1 : 2^(n-1) + n - 3), nbonds < 0 => HYQ_E_ARG. nparams = n + 2 nbonds. */
int32_t hyq_ansatz_ry_cz_default_bonds(int32_t nqubits);
int     hyq_ansatz_ry_cz_new(int32_t nqubits, int32_t nbonds, uint64_t init_bitstring, hyq_owned_circuit **out);

/* Number-preserving fabrics (arXiv:2104.05695), X on init_bitstring first:
   HYQ_NP_QUBIT_GIVENS (n >= 2): brick-wall (even then odd bonds) of 2-qubit Givens
     exp(-i (theta/4)(X_q Y_{q+1} - Y_q X_{q+1})) = 2 commuting HYQ_PAULI_ROT (scale +-0.5); nparams = layers (n - 1).
   HYQ_NP_SPIN_ADAPTED_QNP (even n = 2 M >= 4, INTERLEAVED): brick-wall over spatial pairs (m, m+1) (even m then odd m)
     of the 4-wire gate on (2m, 2m+1, 2m+2, 2m+3) with params (phi_k, theta_k): pair exchange
     exp((phi/2)(a+_{2m+2} a+_{2m+3} a_{2m+1} a_{2m} - h.c.)) (8 commuting 4-wire strings, scale +-0.125) then the
     spin-equal hoppings exp((theta/2)(a+_{2m+2} a_{2m} - h.c.)) exp((theta/2)(a+_{2m+3} a_{2m+1} - h.c.)) (4 strings
     with the interior JW parity Z, scale +-0.5). Conserves N_alpha, N_beta and S^2. nparams = layers (n - 2). */
enum { HYQ_NP_QUBIT_GIVENS = 1, HYQ_NP_SPIN_ADAPTED_QNP = 2 };
int32_t hyq_ansatz_np_fabric_nparams(int32_t nqubits, int32_t kind, int32_t layers);
int     hyq_ansatz_np_fabric_new(int32_t nqubits, int32_t kind, int32_t layers, uint64_t init_bitstring,
                                 hyq_owned_circuit **out);

/* UCCSD (Trotterized, JW). Excitations and parameter order:
   SPIN_CONSERVING: singles alpha (i occ, a virt; i outer, a inner), singles beta, doubles alpha-alpha (i<j, a<b),
     beta-beta, alpha-beta (i_alpha, a_alpha, j_beta, b_beta); one parameter each, T = a+_a a_i or a+_a a+_b a_j a_i.
     nparams = Oa Va + Ob Vb + C(Oa,2) C(Va,2) + C(Ob,2) C(Vb,2) + Oa Va Ob Vb.
   SINGLET (Oa == Ob = O, V = n_spatial - O; spin-adapted sharing): t1[(a,i)] (both spins), t2_1[(a,i)]
     (a+_{a s} a_{i s} a+_{a s'} a_{i s'}, s' = other spin, both s), t2_2[pairs of (a,i)] (all 4 spin combinations,
     skipping equal modes); nparams = 2 O V + C(O V, 2).
   Circuit: X on the reference (hf_override, or the lowest Oa alpha and Ob beta modes), then trotter_steps steps of
   prod_k exp((theta_k / r) G_k) (order 1) or the symmetric forward / reverse half steps (order 2), excitation by
   excitation in the order above. One excitation's JW strings commute (one exact PAULI_ROT each); a SINGLET t2_2
   parameter owns up to 4 spin combinations that do NOT commute with each other, so its exp is itself Trotter-split
   (exact only as trotter_steps -> infinity; spin contamination O(theta^2 / r) at order 1). A reference with no
   excitation (fully occupied or empty spin sectors) gives a valid 0-parameter circuit. */
enum { HYQ_SPIN_INTERLEAVED = 1, HYQ_SPIN_BLOCKED = 2 };
enum { HYQ_UCCSD_SPIN_CONSERVING = 1, HYQ_UCCSD_SINGLET = 2 };
typedef struct {
    size_t   struct_size;
    int32_t  n_modes;       /* even, 4..62                                     */
    int32_t  n_alpha;       /* Oa, 0..n_modes/2                                */
    int32_t  n_beta;        /* Ob                                              */
    int32_t  spin_order;    /* HYQ_SPIN_* (default INTERLEAVED)                */
    int32_t  variant;       /* HYQ_UCCSD_* (default SPIN_CONSERVING)           */
    int32_t  trotter_steps; /* >= 1 (default 1)                                */
    int32_t  trotter_order; /* 1 | 2 (default 1)                               */
    int32_t  reserved;
    uint64_t hf_override;   /* 0 => canonical reference; else in (Oa, Ob)      */
} hyq_uccsd_options;

void    hyq_uccsd_options_init(hyq_uccsd_options *opts);
int32_t hyq_ansatz_uccsd_nparams(const hyq_uccsd_options *opts);
int     hyq_ansatz_uccsd_new(const hyq_uccsd_options *opts, hyq_owned_circuit **out);

/* ================================================================== feature maps */
enum { HYQ_FMAP_ANGLE = 1, HYQ_FMAP_REUPLOAD = 2, HYQ_FMAP_ZZ = 3, HYQ_FMAP_IQP = 4, HYQ_FMAP_PAULI = 5 };
typedef struct {
    size_t        struct_size;
    int32_t       kind;         /* HYQ_FMAP_*                                                                   */
    int32_t       nqubits;      /* ANGLE / ZZ / IQP / PAULI: == nfeatures; REUPLOAD: >= 1                      */
    int32_t       nfeatures;    /* raw width d >= 1                                                            */
    int32_t       reps;         /* >= 1 (default 1): repetitions (ZZ / IQP / PAULI) or layers (REUPLOAD)       */
    int32_t       rot_gate;     /* ANGLE: HYQ_RX | HYQ_RY | HYQ_RZ (default HYQ_RY)                            */
    int32_t       entanglement; /* pairs: HYQ_TOPO_LINEAR | RING | FULL (default FULL; REUPLOAD CZs: LINEAR)  */
    int32_t       trainable;    /* REUPLOAD: 1 => trainable RY offset + RZ per qubit and layer after features  */
    int32_t       reserved;
    const double *weights;      /* REUPLOAD: optional [reps * nqubits] fixed data weights (NULL => all 1)      */
    const char   *paulis;       /* PAULI: comma-separated 1- or 2-letter X/Y/Z templates (NULL => "Z,ZZ")      */
} hyq_fmap_spec;

/* Angles (x = raw row, expanded params p = [x_0..x_{d-1}, pair features...]):
   ANGLE:    rot_gate(q, x_q) once.
   ZZ:       reps x [H all; RZ(q, 2 x_q); RZZ(j, k, 2 (pi - x_j)(pi - x_k)) over the pairs]   (Havlicek et al.)
   IQP:      reps x [H all; RZ(q, 2 x_q); RZZ(j, k, 2 x_j x_k) over the pairs]
   PAULI:    reps x [H all; per template P: exp(-i x_q P_q) on every qubit (1-letter) or
             exp(-i (pi - x_j)(pi - x_k) P_j Q_k) on every pair (2-letter)]; "Z,ZZ" == ZZ.
   REUPLOAD: layer l: RY(q, w_{l,q} x_f), f = (l nqubits + q) mod d; trainable: RY(q, t), RZ(q, t'); then CZ on the
             entanglement pairs (nqubits >= 2). Weights multiply data only (affine hyq_angle); trainable parameters
             are additive offsets / extra rotations at params d + 2 (l nqubits + q) + {0, 1}.
   The pair features are bilinear, so circuits take the EXPANDED row: hyq_fmap_expand_features writes
   [x, f_pairs] (pair k in topology order; ZZ / PAULI: (pi - x_j)(pi - x_k), IQP: x_j x_k). X_raw and X_exp_out
   must not overlap, except X_exp_out == X_raw when npairs == 0 or nsamples == 1 (else HYQ_E_ARG); a size that
   would wrap size_t is HYQ_E_ARG; a non-finite input or pair feature is HYQ_E_NUMERIC. */
void    hyq_fmap_spec_init(hyq_fmap_spec *spec);
int32_t hyq_fmap_npairs(const hyq_fmap_spec *spec);  /* pair features appended by the expander (0 if none) */
int32_t hyq_fmap_nfeatures_expanded(const hyq_fmap_spec *spec); /* d + npairs                             */
int32_t hyq_fmap_nparams(const hyq_fmap_spec *spec); /* expanded width (+ 2 reps nqubits if trainable)     */
int     hyq_fmap_expand_features(const hyq_fmap_spec *spec, const double *X_raw, size_t nsamples, size_t d,
                                 double *X_exp_out /* [nsamples * (d + npairs)] */);
int     hyq_fmap_new(const hyq_fmap_spec *spec, hyq_owned_circuit **out);

/* ================================================================== extended kernel runner */
enum {
    HYQ_QKERNEL_EXT_ADJOINT          = 1, /* |<0|U^dag(x_i) U(x_j)|0>|^2: AVERAGES projector (n <= 10, shots = 0),
                                             COUNTS key-0 frequency (shots > 0), EXACT_STATE overlaps (n > 10, shots = 0) */
    HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP = 2, /* 2n-qubit Tr(rho_i rho_j) (Bell-basis parity); normalize_diagonal =>
                                             K_ij / sqrt(P_i P_j) with the measured purities P_i (K_ii = 1)             */
    HYQ_QKERNEL_EXT_SWAP_TEST        = 3, /* (2n+1)-qubit ancilla SWAP test <Z_{2n}> = Tr(rho_i rho_j)                 */
    HYQ_QKERNEL_EXT_PQK_EXACT        = 4, /* 3N AVERAGES items (X / Y / Z tails): exp(-gamma sum_q ||rho_q - rho'_q||_F^2) */
    HYQ_QKERNEL_EXT_PQK_SHADOW       = 5, /* classical-shadow 1-RDM (rdm_order 1) or all-pairs 2-RDM (rdm_order 2) PQK  */
    HYQ_QKERNEL_EXT_HELSTROM         = 6  /* f(x~) = sum_m w_m y_m |<phi(x_m)|phi(x~)>|^(2 n_c) by multi-copy SWAP tests */
};

typedef struct {
    size_t        struct_size;
    int32_t       mode;               /* HYQ_QKERNEL_EXT_*                                                    */
    int32_t       task_kind;          /* HYQ_KERNEL_TASK_GRAM_ONLY | KRR | SVM (modes 1-5); _HELSTROM (mode 6) */
    int32_t       normalize_diagonal; /* DESTRUCTIVE_SWAP: 0 | 1                                              */
    int32_t       clip_psd;           /* 0 | 1 (default 1)                                                    */
    int32_t       fidelity_copies;    /* ADJOINT: K^copies; HELSTROM: n_c (default 1)                         */
    int32_t       rdm_order;          /* PQK_SHADOW: 1 | 2 (default 1; PQK_EXACT: 1)                          */
    int32_t       mom_k;              /* PQK_SHADOW median-of-means groups (default 1)                        */
    int32_t       reserved;
    double        rbf_gamma;          /* PQK (default 1)                                                      */
    double        reg_lambda;         /* KRR ridge / SVM 1/(2C) (default 1e-3)                                */
    const double *sample_weights;     /* HELSTROM [n_train], sum 1 (NULL => uniform)                          */
    uint64_t      shots_per_entry;    /* 0 => exact items                                                     */
    size_t        n_snapshots;        /* PQK_SHADOW settings S (default 1000)                                 */
    uint64_t      shadow_reps;        /* PQK_SHADOW shots per setting (default 1)                             */
    size_t        n_train;            /* first n_train rows train; GRAM_ONLY may leave 0                      */
    uint64_t      seed;               /* PQK_SHADOW basis seed (default 1)                                    */
} hyq_qkernel_ext_options;

void hyq_qkernel_ext_options_init(hyq_qkernel_ext_options *opts);
/* feature_map: nf parameters bound per sample from X_row_major [nsamples * nfeatures] (pass EXPANDED rows for the
   bilinear maps). Diagonal: K_ii = 1 by convention (not measured) in modes 1-5, except DESTRUCTIVE_SWAP with
   normalize_diagonal (purities measured, K_ii = 1 after normalization). Report: GRAM_ONLY values = N x N Gram
   (row-major), error = max(0, -lambda_min); KRR / SVM values =
   predictions for the test rows (or the training rows when n_train == nsamples), error = training RMSE / error rate;
   HELSTROM values = decision values for the test rows (or all rows when n_train == nsamples), error = max SE. */
/* feature_map, X, y and sample_weights are deep-copied: nothing is borrowed after the call returns.
   sample_weights, when non-NULL, must hold exactly n_train values (the caller guarantees the length; C cannot).
   The first next() fails HYQ_E_NUMERIC if any bound angle scale * X[i][param] + shift of the feature map is
   non-finite for any row (finite rows can overflow). Exact noiseless replies only (shots_per_entry == 0 and
   HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS on the items): ADJOINT, SWAP_TEST and DESTRUCTIVE_SWAP entries are
   clamped to [0, 1] and set to exactly 1 for identical rows (as hyq_qkernel); sampled / noisy entries are raw. */
hyq_alg *hyq_qkernel_ext_new(const hyq_circuit *feature_map, const double *X_row_major, size_t nsamples,
                             size_t nfeatures, const double *y_optional, const hyq_qkernel_ext_options *opts);

/* ================================================================== reusable helpers */
/* X on every set bit of mask */
int hyq_prep_bitstring_new(int32_t nqubits, uint64_t mask, hyq_owned_circuit **out);
/* |0> -> sum_k c_k |k> / ||c|| (up to a global phase): Mottonen tree of Gray-code uniformly controlled RY (moduli)
   then RZ (phases, is_complex = 1: vec = [re, im] interleaved, 2^n pairs; 0: real vec of 2^n). nqubits 1..16. */
int hyq_prep_amplitudes_new(int32_t nqubits, const double *vec, int32_t is_complex, hyq_owned_circuit **out);
/* exp(-i H dt) ^ steps: order 1 = prod_t exp(-i c_t dt P_t) per step; order 2 = forward half step then reverse half
   step (symmetric Strang). Identity terms (a global phase) are skipped. */
int hyq_trotter_circuit_new(int32_t nqubits, const hyq_observable *H, double dt, int32_t steps, int32_t order,
                            hyq_owned_circuit **out);

/* QAOA ansatz for hyq_vqe_new: theta = (gamma_0..gamma_{p-1}, beta_0..beta_{p-1}) as in qaoa.h.
   cost layer: prod_t exp(-i gamma c_t P_t) (PAULI_ROT scale 2 c_t; exact for commuting / diagonal cost terms).
   init + mixer: X: |+>^n, RX(2 beta); XY_RING / XY_CUSTOM: X on init_bitstring, exp(-i beta (XX + YY)/2) on the
   ring / custom pairs; WARM_START (Egger et al.): RY(t_q)|0>, t_q = 2 asin(sqrt(c*_q)), mixer RY(t_q) RZ(-2 beta)
   RY(-t_q) (so gamma = beta = 0 prepares P(q = 1) = c*_q exactly). */
enum { HYQ_QAOA_ANSATZ_MIXER_X = 1, HYQ_QAOA_ANSATZ_MIXER_XY_RING = 2, HYQ_QAOA_ANSATZ_MIXER_XY_CUSTOM = 3,
       HYQ_QAOA_ANSATZ_MIXER_WARM_START = 4 };
typedef struct {
    size_t         struct_size;
    int32_t        depth_p;        /* >= 1 (default 1)                                     */
    int32_t        mixer_kind;     /* HYQ_QAOA_ANSATZ_MIXER_* (default X)                  */
    size_t         npairs;         /* XY_CUSTOM pairs[2 * npairs]                          */
    const int32_t *pairs;
    const double  *warm_c_star;    /* WARM_START: [nqubits] in [0, 1]                      */
    uint64_t       init_bitstring; /* XY mixers                                            */
} hyq_qaoa_ansatz_options;
void hyq_qaoa_ansatz_options_init(hyq_qaoa_ansatz_options *opts);
int  hyq_ansatz_qaoa_new(int32_t nqubits, const hyq_observable *cost_H, const hyq_qaoa_ansatz_options *opts,
                         hyq_owned_circuit **out);

/* hyq_vqls on a caller ansatz instead of the built-in RY-CZ: the ansatz must act on n = ceil(log2 N) qubits, keep
   amplitudes real (gates H, X, Z, CX, CZ, SWAP, constant or parametric RY) and use every parameter exactly once with
   scale +-1 (the one-shift Gauss-Newton Jacobian); opts->ansatz_bonds is ignored. NULL on bad arguments. */
hyq_alg *hyq_vqls_ansatz_new(const hyq_csr *A, const double *b, const hyq_circuit *custom_ansatz,
                             const hyq_vqls_options *opts);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_ANSATZ_H */
