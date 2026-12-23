/* hyq/alg.h - constructors for all six hybrid quantum algorithm families.
   Never includes device.h, compile.h, or sim.h. */
#ifndef HYQ_ALG_H
#define HYQ_ALG_H

#include "core.h"
#include "opt.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Compressed Sparse Row real matrix for general linear systems A x = b */
typedef struct {
    size_t         nrows;
    size_t         ncols;
    const size_t  *row_ptr; /* [nrows + 1] */
    const int32_t *col_ind; /* [row_ptr[nrows]] */
    const double  *values;  /* [row_ptr[nrows]] */
} hyq_csr;

typedef struct {
    size_t   struct_size;
    uint64_t shots_per_group; /* 0 => direct <H> (sets HYQ_FLAG_EXACT) */
    int32_t  group_commuting; /* 1 => group QWC Pauli cliques via tail circuits */
    uint64_t seed;
} hyq_vqe_options;

typedef struct {
    size_t   struct_size;
    uint64_t shots_per_setting;
    int32_t  ansatz_bonds;    /* 0 => default (4 on 3Q, 9 on 4Q) */
    int32_t  max_iters;
    int32_t  refine_passes;   /* iterative residual refinement passes */
    int32_t  purify_state;    /* 1 => leading eigenvector of reconstructed R */
    double   gn_damping;
    double   tol;
    uint64_t seed;
} hyq_vqls_options;

typedef struct {
    uint64_t mask;
    int32_t  popcount;        /* keep bitstrings b where popcount(b & mask) == popcount */
    int32_t  reserved;
} hyq_symmetry_rule;

typedef struct {
    size_t                   struct_size;
    int32_t                  krylov_dim;     /* K */
    int32_t                  trotter_steps;  /* steps per dt */
    double                   dt;
    uint64_t                 shots_per_step;
    size_t                   nsymmetries;
    const hyq_symmetry_rule *symmetries;
    uint64_t                 seed;
} hyq_skqd_options;

typedef struct {
    size_t   struct_size;
    int32_t  krylov_dim;       /* K */
    int32_t  trotter_steps;
    double   dt;
    double   svd_reg_cutoff;   /* singular-value threshold on overlap matrix S */
    int32_t  assume_toeplitz;  /* 1 => O(K) overlaps; 0 => full O(K^2) noisy overlaps */
    uint64_t shots_per_circuit;
    uint64_t seed;
} hyq_rtqkls_options;

typedef struct {
    size_t   struct_size;
    int32_t  clock_qubits;     /* m QPE phase bits */
    int32_t  trotter_steps;
    double   evolution_time;   /* t0 */
    double   inv_scale_c;      /* C <= min |lambda| for arcsin(C / lambda_tilde) */
    uint64_t shots;
    uint64_t seed;
} hyq_hhl_options;

enum {
    HYQ_KERNEL_FIDELITY        = 1, /* Gram K_ij = |<0| U^dag(x_i) U(x_j) |0>|^2, O(N^2) */
    HYQ_KERNEL_PROJECTED       = 2, /* RBF over 1-local <X_q, Y_q, Z_q>(x_i), O(N)       */
    HYQ_KERNEL_SWAP_CLASSIFIER = 3  /* Blank et al. arXiv:1909.02611 n-copy swap-test Helstrom <Z_a Z_l> */
};

enum {
    HYQ_KERNEL_TASK_GRAM_ONLY = 0,
    HYQ_KERNEL_TASK_KRR       = 1, /* Kernel Ridge Regression in C */
    HYQ_KERNEL_TASK_SVM       = 2, /* Dual SMO SVM binary classifier in C */
    HYQ_KERNEL_TASK_HELSTROM  = 3  /* Direct sign(<Z_a Z_l>) classification without post-selection */
};

typedef struct {
    size_t        struct_size;
    int32_t       kernel_kind;      /* HYQ_KERNEL_* */
    int32_t       task_kind;        /* HYQ_KERNEL_TASK_* */
    int32_t       fidelity_copies;  /* n >= 1 copies for tailored power kernel |<x~|x_m>|^{2n} */
    int32_t       clip_psd;         /* 1 => project noisy Gram matrix onto PSD cone */
    double        rbf_gamma;        /* used by HYQ_KERNEL_PROJECTED */
    double        reg_lambda;       /* KRR ridge or 1 / (2 C_svm) */
    const double *sample_weights;   /* optional [n_train] w_m weights (sum=1); NULL => uniform 1/M */
    uint64_t      shots_per_entry;  /* 0 => exact simulator kernel (HYQ_FLAG_EXACT) */
    size_t        n_train;          /* first n_train rows train, remaining rows test */
    uint64_t      seed;
} hyq_qkernel_options;

void hyq_vqe_options_init(hyq_vqe_options *opts);
void hyq_vqls_options_init(hyq_vqls_options *opts);
void hyq_skqd_options_init(hyq_skqd_options *opts);
void hyq_rtqkls_options_init(hyq_rtqkls_options *opts);
void hyq_hhl_options_init(hyq_hhl_options *opts);
void hyq_qkernel_options_init(hyq_qkernel_options *opts);

hyq_alg *hyq_vqe_new    (const hyq_circuit *ansatz, const hyq_observable *H,
                         hyq_opt *opt, const hyq_vqe_options *opts);
hyq_alg *hyq_vqls_new   (const hyq_csr *A, const double *b, const hyq_vqls_options *opts);
hyq_alg *hyq_skqd_new   (const hyq_observable *H, const hyq_circuit *ref_prep,
                         const hyq_skqd_options *opts);
hyq_alg *hyq_rtqkls_new (const hyq_observable *A_pauli, const hyq_circuit *b_prep,
                         const hyq_rtqkls_options *opts);
hyq_alg *hyq_hhl_new    (const hyq_observable *A_pauli, const hyq_circuit *b_prep,
                         const hyq_hhl_options *opts);
hyq_alg *hyq_qkernel_new(const hyq_circuit *feature_map, const double *X_row_major,
                         size_t nsamples, size_t nfeatures, const double *y_optional,
                         const hyq_qkernel_options *opts);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_ALG_H */
