/* hyq/cut.h - Horizontal Circuit Cutting & Entanglement Forging (Phase 17, r027a, v2 pre-freeze reconciled):
   Track (a): IBM Entanglement Forging (Eddins et al., PRX Quantum 3, 010309, 2022 / arXiv:2104.10220)
              Schrodinger (SM.3 entangling & 4^d product init) + Heisenberg (SM.2 stratified) + SM.10 Jacobi solver.
   Track (b): Leiden Multi-Block Gate Cutting (Marshall-Gyurik-Dunjko arXiv:2203.13739, Marshall-Tura-Dunjko
              arXiv:2303.13422, Murris 2023) for 2 <= K <= 32 blocks, cut-local Hadamard tests (App. A),
              CPM/SPM trace-operator PSD violation detector (Ch. 3), and Sub/Sign/Homotopy optimizers (Ch. 4).
   Additive to HYQ_ABI = 3: includes core.h, opt.h and primitives.h only; pure C99, zero mutable global state.

   Pinned Operator-Schmidt Decomposition & Branch-Index Contract (H5):
   - Cut ops g = 0 .. ncut_ops - 1 are ordered by ascending op index in circuit->ops. Global branch index
     branch in 0 .. T - 1 decodes in mixed-radix little-endian order: i_g = (branch / stride_g) % S_g with
     stride_0 = 1, stride_{g+1} = stride_g * S_g (and analogously for block k's local index i|_k in 0 .. T_k - 1).
   - Every cuttable gate G = sum_{r=0}^{S_g - 1} c_r (A_{r,0} (x) A_{r,1} ...) uses the exact branch order below
     (branch r = 0 is ALWAYS the identity / identity-dressed branch):
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | Gate                 | S_g | r     | Coeff c_r   | Local 1Q ops  | A_r A_s^dag = i^p P (r != s) & C_a(i^pP) |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_CZ(q0, q1)       |  2  | r = 0 | (1 - i) / 2 | q0:S,   q1:S  | q0:+Z, q1:+Z (1Q S dressing cancels);    |
     |                      |     | r = 1 | (1 + i) / 2 | q0:SDG, q1:SDG| CZ(a, q0) / CZ(a, q1), 0 anc phase ops   |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_CX(q0, q1)       |  2  | r = 0 | (1 - i) / 2 | q0:S,   q1:SX | q0:+Z, q1:+X ((S,SX) dressing cancels;   |
     | (rank-2 unitary,     |     | r = 1 | (1 + i) / 2 | q0:SDG,       | SX^dag emitted as native HYQ_SX; HYQ_X); |
     | identity-dressed r=0)|     |       |             | q1:SX;X       | CZ(a, q0) / CX(a, q1), 0 anc phase ops   |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_RZZ(q0, q1, th)  |  2  | r = 0 | cos(th / 2) | q0:I,   q1:I  | q0:+Z, q1:+Z;                            |
     |                      |     | r = 1 | -i sin(th/2)| q0:Z,   q1:Z  | CZ(a, q0) / CZ(a, q1), 0 anc phase ops   |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_ECR(q0, q1)      |  2  | r = 0 | +1 / sqrt(2)| q0:X,   q1:I  | q0: A_0 A_1^dag = +i Z (S(a);CZ(a,q0)),  |
     |                      |     | r = 1 | -1 / sqrt(2)| q0:Y,   q1:X  |     A_1 A_0^dag = -i Z (SDG(a);CZ(a,q0));|
     |                      |     |       |             |               | q1: +X (CX(a, q1))                       |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_SWAP(q0, q1)     |  4  | r = 0 | 1 / 2       | q0:I,   q1:I  | sigma_r sigma_s = i^p P (p in 0..3,      |
     |                      |     | r = 1 | 1 / 2       | q0:X,   q1:X  | P in {X,Y,Z}); 1Q phase {I,S,Z,SDG} on a |
     |                      |     | r = 2 | 1 / 2       | q0:Y,   q1:Y  | + CX(a,q) / SDG(q);CX(a,q);S(q) / CZ(a,q)|
     |                      |     | r = 3 | 1 / 2       | q0:Z,   q1:Z  |                                          |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
     | HYQ_PAULI_ROT(th,x,z)|  2  | r = 0 | cos(th / 2) | B_k: I        | P_k = (x)_{q in supp(P) cap B_k} sigma_q |
     | (across >= 2 blocks) |     | r = 1 | -i sin(th/2)| B_k: P_k      | (eta = +1): w = |supp_{B_k}(P)| C_a(P_q) |
     +----------------------+-----+-------+-------------+---------------+------------------------------------------+
   - In hyq_cut_plan_subcircuit_new (Murris App. A, intra-circuit pairs), the 1Q phase {I, S, Z, SDG} for i^p is
     applied directly on ancilla a = n_k inside C_a(A_{i_g} A_{j_g}^dag) (0 extra 2Q gates, alpha_ij = a_i a_j*
     unmodified, 0 Toffoli gates). By contrast, hyq_cut_eval_matrix_element across two distinct block circuits
     builds each block factor via hyq_prim_matrix_element_pauli_new (HYQ_OVERLAP_CTRL_BOTH, n_k + 1 qubits), whose
     2Q gate count includes controlled body gates (CCX/CCZ Toffoli class for internal 2Q gates, 2 CX per C-rot). */
#ifndef HYQ_CUT_H
#define HYQ_CUT_H

#include "core.h"
#include "opt.h"
#include "primitives.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HYQ_CUT_MAX_QUBITS        = 62,
    HYQ_CUT_MAX_BLOCKS        = 32,
    HYQ_CUT_MAX_SCHMIDT_K     = 64,
    HYQ_CUT_DEFAULT_MAX_TERMS = 1024
};

/* Disclosed in hyq_forge_eval_result.flags when shots_per_group > 0 && lambda_mode == JACOBI && k > 1:
   E[lambda_min(h_hat)] <= lambda_min(E[h_hat]) (concave winner's-curse downward bias on noisy k x k matrices). */
enum {
    HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS = 1u << 16
};

/* ---- Track (a): Entanglement Forging enums ---- */
enum {
    HYQ_FORGE_PICTURE_SCHRODINGER = 1, /* Eddins Eqs. 2-3: N-qubit HYQ_AVERAGES, ZNE + ReadoutFix(N) safe (def) */
    HYQ_FORGE_PICTURE_HEISENBERG  = 2  /* Eddins SM.2: N-qubit U^dag W U Born transitions (real U, V == U only) */
};

enum {
    HYQ_FORGE_PREP_ENTANGLING = 1, /* SM.3 ladder-CX prep of |phi^p_{bn,bm}> (d - 1 CXs, <= 4 phases, def) */
    HYQ_FORGE_PREP_PRODUCT    = 2  /* SM.3 Eqs. 22-26 zero-CX 1Q product prep (4^d circuits per sector)    */
};

enum {
    HYQ_FORGE_LAMBDA_JACOBI = 1, /* SM.10 Eq. 32 exact scale-normalized k x k Jacobi eigensolver (default) */
    HYQ_FORGE_LAMBDA_FIXED  = 2  /* Use caller-supplied fixed_lambdas[0..k-1] (L2-normalized in C)         */
};

enum {
    HYQ_FORGE_HOP_EDDINS_CZ = 1, /* Eddins Eq. 5 hop gate Givens(phi)*CZ (-1 on |11>, full SO(C(N,Ne)), def) */
    HYQ_FORGE_HOP_GIVENS    = 2  /* Pure 1-body Givens rotation (+1 on |11>, free-fermion SO(N) subgroup)    */
};

/* ---- Track (b): Leiden Circuit Cutting & Partitioning enums ---- */
enum {
    HYQ_CUT_MODEL_CPM        = 1, /* Full Circuit Partition Model I = [T] x [T] (exact uncut == cut, def) */
    HYQ_CUT_MODEL_SPM_DIAG   = 2, /* Diagonal subset {(i, i)}: PSD principal union, 0 ancillas, >= E_0    */
    HYQ_CUT_MODEL_SPM_CROSS  = 3, /* Cross subset {(i, j): i != j}: Tr(M) == 0, indefinite counterexample */
    HYQ_CUT_MODEL_SPM_CUSTOM = 4  /* Caller-supplied pairs (custom_pair_i[m], custom_pair_j[m])           */
};

enum {
    HYQ_CUT_NORM_NONE  = 0, /* Unnormalized Tr(M^{tilde I} O) (exact for CPM; required when Tr(M) == 0, def) */
    HYQ_CUT_NORM_TRACE = 1  /* Murris Thm. 3 Tr(M^{tilde I} O) / Tr(M^{tilde I}); HYQ_E_NUMERIC if |Tr|<=1e-15 */
};

enum {
    HYQ_CUT_SURROGATE_SUB      = 1, /* Murris Eq. 4.2 Sub-Cost (t == 1 fixed)                                  */
    HYQ_CUT_SURROGATE_SIGN     = 2, /* Murris Eq. 4.3 Sign-Cost (t == 0 fixed; phi* != Theta* when T > 1)      */
    HYQ_CUT_SURROGATE_HOMOTOPY = 3  /* Murris Eq. 4.4 Homotopy Cost (warmup at t_start, ramp to t_end, def)    */
};

enum {
    HYQ_CUT_INNER_OPT_ROTOSOLVE = 1, /* Coordinate 3-pt / DFT Rotosolve on block alpha (commensurate params) */
    HYQ_CUT_INNER_OPT_PSR_GD    = 2, /* Exact untied PSR gradient descent on cached block surrogate (def)    */
    HYQ_CUT_INNER_OPT_COBYLA    = 3  /* Derivative-free trust-region steps on cached block surrogate         */
};

enum {
    HYQ_CUT_MUX_BODY_ROUND_ROBIN  = 1, /* Route whole (circuit, theta, fold) body groups round-robin (default) */
    HYQ_CUT_MUX_BODY_TIGHTEST_FIT = 2  /* Route whole body groups to tightest width-eligible backend, RR ties  */
};

/* LP64 layout: 8 + 8*4 + 3*8 + 8 = 72 bytes exact, zero implicit compiler padding.
   Shot contract (H7): when shots_per_group > 0, NEVER emit an HYQ_AVERAGES or HYQ_COUNTS item with shots == 0;
   in HEISENBERG mode, copysamples == 0 uses deterministic largest-remainder proportional stratified allocation
   across active strata (n_i >= 1 for every lambda_i != 0, re-weighted by p_i = lambda_i^2), while copysamples >= 1
   enables SM.6 random importance draws keyed on Trap #8 SplitMix64 streams. */
typedef struct {
    size_t        struct_size;           /* offset 0:  sizeof(hyq_forge_options) == 72 on LP64            */
    int32_t       picture;               /* offset 8:  HYQ_FORGE_PICTURE_* (default SCHRODINGER)          */
    int32_t       prep_kind;             /* offset 12: HYQ_FORGE_PREP_* (default ENTANGLING)              */
    int32_t       lambda_mode;           /* offset 16: HYQ_FORGE_LAMBDA_* (default JACOBI)                */
    int32_t       spin_symmetric;        /* offset 20: 0 | 1 share V == U & b_B == b_A (default 1)        */
    int32_t       skip_pauli_symmetries; /* offset 24: 0 | 1 1-sector + real odd-p selection (default 1)  */
    int32_t       group_commuting;       /* offset 28: 0 | 1 QWC cliques when shots_per_group > 0 (def 1) */
    int32_t       fold;                  /* offset 32: odd >= 1 native gate folding factor (default 1)    */
    int32_t       max_product_hamming;   /* offset 36: 1..8 max d_{n,m} in PREP_PRODUCT (default 4)       */
    uint64_t      shots_per_group;       /* offset 40: 0 => exact; > 0 => QWC / stratified shots (def 0)  */
    uint64_t      copysamples;           /* offset 48: 0 => deterministic batch; >= 1 => SM.6 draws (0)   */
    uint64_t      seed;                  /* offset 56: SplitMix64 seed (default 1)                        */
    const double *fixed_lambdas;         /* offset 64: [k] weights when LAMBDA_FIXED (default NULL)       */
} hyq_forge_options;

/* LP64 layout: 4*8 + 8 + 2*4 + 32 = 80 bytes exact, zero implicit compiler padding */
typedef struct {
    double   energy;               /* offset 0:  forged <H> (see HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS)     */
    double   energy_var;           /* offset 8:  propagated fixed-lambda variance of <H> (0 if exact)  */
    double   lambda_l1_norm;       /* offset 16: ||lambda||_1 = sum_n |lambda_n|                       */
    double   sampling_l1_overhead; /* offset 24: executed channel L1 weight sum ||mu||_1               */
    size_t   unique_subcircuits;   /* offset 32: distinct N-qubit circuits evaluated                   */
    uint32_t flags;                /* offset 40: OR of reply flags | HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS  */
    uint32_t reserved;             /* offset 44: explicit 0 pad                                        */
    hyq_cost cost;                 /* offset 48: aggregated backend execution cost (32 bytes)          */
} hyq_forge_eval_result;

/* Opaque validated K-block horizontal circuit partition plan */
typedef struct hyq_cut_plan hyq_cut_plan;

/* LP64 layout: 4*4 + 8 + 2*8 + 8 = 48 bytes exact, zero implicit compiler padding */
typedef struct {
    int32_t  nqubits;                  /* offset 0:  global circuit qubit count n (2..62)                 */
    int32_t  nblocks;                  /* offset 4:  horizontal partition blocks K (2..min(n, 32))        */
    int32_t  max_block_qubits;         /* offset 8:  max_k n_k                                            */
    int32_t  max_exec_qubits;          /* offset 12: max_k (n_k + (T_k > 1 ? 1 : 0)) required QPU width   */
    size_t   ncut_ops;                 /* offset 16: number of cut cross-block multi-qubit ops            */
    uint64_t total_branches;           /* offset 24: T = prod_g S_g (UINT64_MAX if saturated)             */
    uint64_t full_cpm_terms;           /* offset 32: T^2 (UINT64_MAX if saturated)                        */
    size_t   deduplicated_subcircuits; /* offset 40: sum_k T_k*(T_k + 1)/2 distinct block circuits        */
} hyq_cut_plan_info;

/* LP64 layout: 8 + 6*4 + 8 + 2*8 + 8 + 2*8 = 80 bytes exact, zero implicit compiler padding */
typedef struct {
    size_t        struct_size;       /* offset 0:  sizeof(hyq_cut_options) == 80 on LP64                   */
    int32_t       model;             /* offset 8:  HYQ_CUT_MODEL_* (default HYQ_CUT_MODEL_CPM)             */
    int32_t       norm_mode;         /* offset 12: HYQ_CUT_NORM_* (default HYQ_CUT_NORM_NONE)              */
    int32_t       group_commuting;   /* offset 16: 0 | 1 QWC cliques when shots_per_group > 0 (default 1)  */
    int32_t       fold;              /* offset 20: odd >= 1 native gate folding factor (default 1)         */
    int32_t       deduplicate_local; /* offset 24: 0 | 1 block-local signature + conj dedup (default 1)    */
    int32_t       reserved;          /* offset 28: explicit 0 pad (must be 0; mux_policy lives on mux)     */
    size_t        max_cut_terms;     /* offset 32: cap on |tilde I| (0 => 1024; > cap => HYQ_E_BUDGET)     */
    uint64_t      shots_per_group;   /* offset 40: 0 => exact HYQ_AVERAGES; > 0 => QWC shots (default 0)   */
    uint64_t      seed;              /* offset 48: SplitMix64 request_id seed (default 1)                  */
    size_t        ncustom_pairs;     /* offset 56: number of pairs when SPM_CUSTOM (default 0)             */
    const size_t *custom_pair_i;     /* offset 64: [ncustom_pairs] row indices in 0..T-1 (default NULL)    */
    const size_t *custom_pair_j;     /* offset 72: [ncustom_pairs] col indices in 0..T-1 (default NULL)    */
} hyq_cut_options;

/* LP64 layout: 4*8 + 2*8 + 2*4 + 32 = 88 bytes exact, zero implicit compiler padding.
   variance includes shared-measurement covariance across product terms reusing deduplicated block estimates. */
typedef struct {
    double   value;            /* offset 0:  reconstructed <O> (or Re <0|U_a^dag O U_b|0>)         */
    double   value_im;         /* offset 8:  0.0 for Hermitian <O>, Im for cross matrix elements   */
    double   variance;         /* offset 16: covariance-aware shot variance of value (0 if exact)  */
    double   trace_m;          /* offset 24: Re Tr(M^{tilde I}(theta)) (1.0 for CPM / SPM_DIAG)    */
    size_t   terms_evaluated;  /* offset 32: |tilde I| active branch pairs                         */
    size_t   subcircuits_run;  /* offset 40: distinct block sub-circuits executed                  */
    uint32_t flags;            /* offset 48: OR of consumed hyq_result.flags                       */
    int32_t  variational_safe; /* offset 52: 1 if subset is algebraically PSD (App. B.2), else 0   */
    hyq_cost cost;             /* offset 56: aggregated backend execution cost (32 bytes)          */
} hyq_cut_eval_result;

/* LP64 layout: 6*8 + 4*4 + 8 + 32 = 104 bytes exact, zero implicit compiler padding (H4) */
typedef struct {
    double   min_eigval;      /* offset 0:  lambda_min(M^{tilde I}_sym(theta)); < 0 => bound broken    */
    double   max_eigval;      /* offset 8:  lambda_max(M^{tilde I}_sym(theta))                         */
    double   trace_m;         /* offset 16: Tr(M^{tilde I}_sym(theta)) = Tr(tilde_A G)                 */
    double   neg_mass;        /* offset 24: sum_{lambda_a < 0} |lambda_a|                              */
    double   gram_min_eigval; /* offset 32: unclipped lambda_min(G) before G_+ projection              */
    double   gram_max_eigval; /* offset 40: unclipped lambda_max(G)                                    */
    int32_t  is_psd;          /* offset 48: 1 PSD, 0 violated, -1 undetermined (|min_eigval|<=z*sigma) */
    int32_t  algebraic_psd;   /* offset 52: 1 iff tilde_A >= 0 state-independently, else 0             */
    int32_t  gram_clipped;    /* offset 56: count of negative Gram eigenvalues clipped to 0 in G_+     */
    int32_t  reserved;        /* offset 60: explicit 0 pad                                             */
    size_t   gram_dim;        /* offset 64: T (dimension of subsystem-factored Gram matrix G)          */
    hyq_cost cost;            /* offset 72: backend cost to measure subsystem overlaps (32 bytes)      */
} hyq_cut_psd_report;

/* LP64 layout: 8 + 6*4 + 5*8 = 72 bytes exact, zero implicit compiler padding */
typedef struct {
    size_t  struct_size;            /* offset 0:  sizeof(hyq_cut_block_opt_options) == 72 on LP64     */
    int32_t surrogate_kind;         /* offset 8:  HYQ_CUT_SURROGATE_* (default HOMOTOPY)              */
    int32_t inner_opt_kind;         /* offset 12: HYQ_CUT_INNER_OPT_* (default PSR_GD)                */
    int32_t max_sweeps;             /* offset 16: >= 1 cyclic passes over blocks 0..K-1 (default 12)  */
    int32_t inner_steps;            /* offset 20: >= 1 inner updates per block on cached C (def 6)    */
    int32_t homotopy_warmup_sweeps; /* offset 24: >= 0 sweeps held at homotopy_t_start (default 3)    */
    int32_t polish_true_cost;       /* offset 28: 0 | 1 final t=1 polish + true <H> eval (default 1)  */
    double  homotopy_t_start;       /* offset 32: initial exponent in [0, 1] (default 0.0)            */
    double  homotopy_t_end;         /* offset 40: final exponent in [0, 1] (default 1.0)              */
    double  inner_lr;               /* offset 48: inner PSR_GD step size or COBYLA rhobeg (def 0.30)  */
    double  sign_zero_tol;          /* offset 56: |C| cutoff >= 0 (default 1e-30, Trap #33)           */
    double  ftol;                   /* offset 64: relative sweep stop tol >= 0 (default 1e-9)         */
} hyq_cut_block_opt_options;

/* ---- Option initializers (3 exports) ---- */
void hyq_forge_options_init        (hyq_forge_options *opts);
void hyq_cut_options_init          (hyq_cut_options *opts);
void hyq_cut_block_opt_options_init(hyq_cut_block_opt_options *opts);

/* ---- Track (a): IBM Entanglement Forging builders, Jacobi solver & runners (7 exports) ---- */
/* Brick-wall number-preserving hop/Givens ansatz on nqubits >= 2 (layers >= 1, nparams = layers*(nqubits - 1)). */
int32_t hyq_forge_hop_ansatz_nparams(int32_t nqubits, int32_t layers, int32_t hop_variant);
int     hyq_forge_hop_ansatz_new    (int32_t nqubits, int32_t layers, int32_t hop_variant,
                                     hyq_owned_circuit **out);

/* Owned N-qubit circuit preparing |b_n> (when b_n == b_m, phase_p == 0) or SM.3 |phi^p_{b_n, b_m}> (b_n != b_m,
   phase_p in 0..3), followed optionally by sector unitary U (NULL => state-prep only). */
int hyq_forge_prep_phi_circuit_new(int32_t n_sector_qubits, uint64_t b_n, uint64_t b_m, int32_t phase_p,
                                   const hyq_circuit *sector_U_optional, hyq_owned_circuit **out);

/* Exact scale-normalized k x k real symmetric Jacobi solver for h * lambda = E_0 * lambda (SM.10 Eq. 32). */
int hyq_forge_solve_lambdas_jacobi(size_t k, const double *h_sym_row_major,
                                   double *min_energy_out, double *lambdas_out /* [k], ||lambda||_2 == 1 */);

/* Evaluate forged 2N-qubit <H> (1 <= N <= 31, 1 <= k <= 64; bits 0..N-1 = sector A, bits N..2N-1 = sector B).
   bitstrings_A [k] (and bitstrings_B_optional [k] when non-NULL) must satisfy b_n < 2^N with all entries distinct
   (b_n == b_m for n != m => HYQ_E_ARG, H8). bitstrings_B_optional == NULL uses symmetric b_{n,B} = b_{n,A};
   non-NULL while spin_symmetric == 1 (or in HEISENBERG picture) returns HYQ_E_ARG (H3).
   Multi-QPU execution runs via hyq_cut_mux_backend_new passed as backend (H1). */
int hyq_forge_eval_energy(const hyq_circuit *circuit_A, const hyq_circuit *circuit_B_optional,
                          const double *theta_A, const double *theta_B_optional,
                          const uint64_t *bitstrings_A, const uint64_t *bitstrings_B_optional,
                          size_t k, const hyq_observable *H_2n,
                          hyq_backend *backend, const hyq_forge_options *opts,
                          hyq_forge_eval_result *out, double *lambdas_out, double *h_matrix_out);

/* Variational Entanglement Forging hyq_alg: opt (borrowed) optimizes nparams_A (+ nparams_B when circuit_B != NULL
   or spin_symmetric == 0); inner SM.10 Jacobi updates lambda[0..k-1] at every evaluation.
   Report: values = [E_best, lambda_best[0..k-1], theta_best...], problem_size = 2^(2N), quantum_size = 2^N. */
hyq_alg *hyq_forge_vqe_new    (const hyq_circuit *circuit_A, const hyq_circuit *circuit_B_optional,
                               const uint64_t *bitstrings_A, const uint64_t *bitstrings_B_optional,
                               size_t k, const hyq_observable *H_2n,
                               hyq_opt *opt, const hyq_forge_options *opts);

int      hyq_forge_vqe_lambdas(const hyq_alg *alg, size_t *k_out,
                               const double **lambdas_out, const double **h_matrix_out);

/* ---- Track (b): Leiden Multi-Block Partitioner, Evaluators, PSD Detector & Optimizers (11 exports) ---- */
/* Exact canonical K-way partitioner minimizing integer sum_{g cut} log2(S_g) subject to 1 <= n_k <= max_block_qubits,
   tie-broken lexicographically on (int_log2_cost, max_k n_k, sum_k n_k^2, qubit_block[0..n-1]) with qubit_block[0]==0.
   Enumerates exact canonical partitions when Stirling S(n, K) <= 2^20; returns HYQ_E_UNSUPPORTED otherwise. */
int hyq_cut_auto_partition(const hyq_circuit *c, int32_t nblocks, int32_t max_block_qubits,
                           int32_t *qubit_block_out /* [c->nqubits] */, size_t *ncut_ops_out);

/* Build & validate an immutable K-block horizontal cut plan (qubit_block[q] in 0..nblocks-1; every block non-empty). */
int  hyq_cut_plan_new    (const hyq_circuit *c, int32_t nblocks, const int32_t *qubit_block, hyq_cut_plan **out);
void hyq_cut_plan_destroy(hyq_cut_plan *plan);
int  hyq_cut_plan_inspect(const hyq_cut_plan *plan, hyq_cut_plan_info *info_out,
                          int32_t *block_qubits_out /* optional [nblocks] */,
                          uint64_t *block_branches_out /* optional [nblocks] */);

/* Materialize block k's sub-circuit for global branch pair (branch_i, branch_j) in 0..T-1:
   - when branch_i|_k == branch_j|_k: n_k-qubit unitary circuit (imag_part must be HYQ_PRIM_BODY_ONLY or REAL);
   - when branch_i|_k != branch_j|_k: (n_k + 1)-qubit Appendix A cut-local Hadamard circuit (0 Toffolis; BODY/REAL/IMAG). */
int hyq_cut_plan_subcircuit_new(const hyq_cut_plan *plan, int32_t block_k, size_t branch_i, size_t branch_j,
                                int32_t imag_part, hyq_owned_circuit **out);

/* Reconstruct <O>_theta under CPM or SPM on backend (pass hyq_cut_mux_backend_new for multi-QPU execution).
   Emits exact-width tails (n_k or n_k + 1) grouped contiguously per body and deduplicated on (k,i|_k,j|_k,O_k,basis). */
int hyq_cut_eval_observable(const hyq_cut_plan *plan, const hyq_observable *O, const double *theta,
                            hyq_backend *backend, const hyq_cut_options *opts, hyq_cut_eval_result *out);

/* Cross-circuit cut matrix element <0^n | U_a(theta_a)^dag O U_b(theta_b) | 0^n> across identical K-block wire maps.
   Each block factor between distinct block circuits A_{i,k} and B_{j,k} is lowered via
   hyq_prim_matrix_element_pauli_new (HYQ_OVERLAP_CTRL_BOTH, n_k + 1 qubits, including controlled body gates / CCZ
   Toffoli class where internal 2Q gates exist, H6). */
int hyq_cut_eval_matrix_element(const hyq_cut_plan *plan_a, const double *theta_a,
                                const hyq_cut_plan *plan_b, const double *theta_b,
                                const hyq_observable *O_optional /* NULL => identity overlap <psi_a|psi_b> */,
                                hyq_backend *backend, const hyq_cut_options *opts, hyq_cut_eval_result *out);

/* Murris Ch. 3 Gram-factorized trace-operator PSD & variational-violation detector (non-exponential in n, polynomial
   O(T^3) in T = prod S_g, capped by max_cut_terms). Exact mode (shots == 0): gram_min_eigval < -1e-13*gram_max_eigval
   => HYQ_E_NUMERIC; psd_tol (<= 0 => 1e-12) is relative to max(|min_eigval|, |max_eigval|). Shot mode (shots > 0):
   projects G -> G_+, reports gram_clipped, and sets is_psd = -1 when |min_eigval| <= z * sigma_hat (z = psd_tol > 0
   ? psd_tol : 2.0). Nonzero spectrum of G_+^{1/2} tilde_A G_+^{1/2} matches the similar matrix tilde_A G_+. */
int hyq_cut_check_trace_psd(const hyq_cut_plan *plan, const double *theta,
                            hyq_backend *backend, const hyq_cut_options *opts,
                            double psd_tol /* <= 0 => 1e-12 exact rel tol, or z = 2.0 in shot mode */,
                            hyq_cut_psd_report *out);

/* Standard hyq_opt-driven cut VQE (report: values = [E_best, theta_best...], quantum_size = 2^max_exec_qubits). */
hyq_alg *hyq_cut_vqe_new(const hyq_cut_plan *plan, const hyq_observable *H,
                         hyq_opt *opt, const hyq_cut_options *opts);

/* Murris Ch. 4 multi-block Sub / Sign / Homotopy coordinate-descent VQE hyq_alg (deep-copies plan, H, theta0).
   Classifies parameters at plan time into (a) block-exclusive (inner coordinate updates on cached C_{l,alpha}),
   (b) coefficient-only cut angles (exact classical closed-form Rotosolve update, 0 extra quantum evals), and
   (c) tied parameters (end-of-sweep global update with per-parameter version-counter cache invalidation). */
hyq_alg *hyq_cut_block_vqe_new      (const hyq_cut_plan *plan, const hyq_observable *H, const double *theta0,
                                     const hyq_cut_options *cut_opts, const hyq_cut_block_opt_options *block_opts);

int      hyq_cut_block_vqe_trajectory(const hyq_alg *alg, size_t *nsweeps_out,
                                      const double **energies_out, const double **homotopy_t_out);

/* ---- Multi-Backend Multiplexing over Frozen HYQ_ABI = 3 (1 export) ---- */
/* Wrap nbackends >= 1 inner backends (borrowed) into a single HYQ_ABI = 3 hyq_backend usable in hyq_run and all
   single-backend evaluators (H1, H2). Routes whole contiguous (circuit, theta, fold) body groups without splitting
   shared bodies; quote() returns the UINT64_MAX-overflow-checked sum of inner quotes on the exact run() split for
   atomic pre-flight HYQ_E_BUDGET enforcement, and error() records incurred partial spend if an inner backend fails
   mid-batch after earlier inner backend(s) ran. */
hyq_backend *hyq_cut_mux_backend_new(hyq_backend *const *backends, size_t nbackends,
                                     const int32_t *max_qubits_optional, int32_t mux_policy);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_CUT_H */
