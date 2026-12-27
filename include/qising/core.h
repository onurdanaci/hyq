/*
 * qising/core.h -- sibling Ising / QUBO / HUBO annealing library, public C99 ABI.
 *
 * QISING_ABI = 1. Standalone: depends on <stddef.h> and <stdint.h> only and
 * shares nothing with the gate-model hyq headers.
 *
 * Canonical Hamiltonian (spin domain), s_i in {-1,+1}:
 *     E(s) = E_0 + sum_i h_i s_i + sum_{i<j} J_ij s_i s_j
 * Binary domain bijection: s_i = 2 x_i - 1,  x_i = (1 + s_i) / 2 in {0,1}.
 *
 * Conventions
 *   - Status >= 0 is success (QISING_OK); < 0 is a hard failure and
 *     qising_context_last_error(ctx) returns a NUL-terminated explanation.
 *   - All reals crossing the boundary are IEEE-754 binary64 (double).
 *   - Creator owns memory: every *_create has a matching *_destroy / *_free.
 *     Caller buffers passed as `const` are never modified.
 *   - Versioned option / descriptor structs begin with `size_t struct_size`
 *     (accepted values: 0 or sizeof(T); anything else -> QISING_E_ARG) and
 *     carry explicit `int32_t reserved` padding so the LP64 layout has no
 *     implicit holes. Always call the matching *_init() first.
 *   - One handle is used by one caller thread at a time; distinct handles are
 *     independent. Randomness is keyed (SplitMix64 on (seed, read/chain id)),
 *     so results do not depend on the OpenMP thread count.
 */
#ifndef QISING_CORE_H
#define QISING_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define QISING_ABI 1
int32_t qising_abi_version(void);

/* ---- status codes -------------------------------------------------------- */
#define QISING_OK              0
#define QISING_E_ARG          (-1) /* invalid argument / malformed input          */
#define QISING_E_UNSUPPORTED  (-2) /* backend or feature not available            */
#define QISING_E_NUMERIC      (-3) /* overflow / non-finite intermediate          */
#define QISING_E_BACKEND      (-4) /* backend, callback or internal failure       */
#define QISING_E_BUDGET       (-5) /* time / iteration budget exhausted           */
#define QISING_E_MEMORY       (-6) /* allocation failure or size overflow         */
#define QISING_E_EMBED        (-7) /* minor-embedding failure                     */

/* ---- provenance flags (qising_sampleset_t.flags) ------------------------ */
#define QISING_FLAG_PRESOLVED      (1u << 0) /* QPBO roof-duality presolve ran     */
#define QISING_FLAG_QUADRATIZED    (1u << 1) /* HUBO reduced by Rosenberg          */
#define QISING_FLAG_EMBEDDED       (1u << 2) /* minor-embedded on hardware graph   */
#define QISING_FLAG_AUTOSCALED     (1u << 3) /* coefficients rescaled to h/j range */
#define QISING_FLAG_FP32_DYNAMICS  (1u << 4) /* inner dynamics ran in FP32         */
#define QISING_FLAG_IC0_SHIFTED    (1u << 5) /* IC(0) needed a diagonal shift      */
#define QISING_FLAG_EXACT_REF      (1u << 6) /* FP64 Krylov reference result       */
#define QISING_FLAG_LINE_SEARCH    (1u << 7) /* continuous line search was used    */

/* ---- enums --------------------------------------------------------------- */
typedef enum qising_backend_e {
    QISING_BACKEND_CPU_SA           = 0, /* simulated annealing (Metropolis)      */
    QISING_BACKEND_CPU_TABU         = 1, /* multi-start tabu search (OPTIMIZE)    */
    QISING_BACKEND_CPU_SQA_PIMC     = 2, /* path-integral simulated quantum ann.  */
    QISING_BACKEND_CUDA_BSB         = 3, /* ballistic simulated bifurcation       */
    QISING_BACKEND_CUDA_DSB         = 4, /* discrete simulated bifurcation        */
    QISING_BACKEND_CUDA_PT          = 5, /* graph-colored parallel tempering      */
    QISING_BACKEND_EXT_PHYSICAL_QPU = 6, /* external annealer via callback        */
    QISING_BACKEND_REF_KRYLOV_FP64  = 7  /* FP64 Krylov reference (linear solves) */
} qising_backend_e;

typedef enum qising_exec_mode_e {
    QISING_MODE_OPTIMIZE    = 0, /* minimise E: presolve / polish allowed       */
    QISING_MODE_SAMPLE_DIST = 1  /* sample exp(-beta H)/Z: no presolve, polish */
} qising_exec_mode_e;

typedef enum qising_vartype_e {
    QISING_VARTYPE_SPIN   = 0, /* values -1 / +1 */
    QISING_VARTYPE_BINARY = 1  /* values  0 /  1 */
} qising_vartype_e;

/* ---- opaque handles ------------------------------------------------------ */
typedef struct qising_context   qising_context_t;
typedef struct qising_bqm       qising_bqm_t;
typedef struct qising_hubo      qising_hubo_t;
typedef struct qising_embedding qising_embedding_t;

/* ---- sampling options ---------------------------------------------------- */
typedef struct qising_sample_options_t {
    size_t   struct_size;     /* sizeof(qising_sample_options_t) or 0             */
    int32_t  backend;         /* qising_backend_e            (default CPU_SA)      */
    int32_t  mode;            /* qising_exec_mode_e          (default OPTIMIZE)    */
    int32_t  num_reads;       /* samples returned, >= 1      (default 10)          */
    int32_t  num_sweeps;      /* OPTIMIZE sweeps / tabu iterations per restart,
                                 >= 1                        (default 1000)        */
    uint64_t seed;            /* base seed of the keyed RNG  (default 0)           */
    double   beta_min;        /* SA hot end;  <= 0 -> auto-calibrated (default 0)  */
    double   beta_max;        /* SA/SQA cold end; <= 0 -> auto       (default 0)   */
    double   beta;            /* SAMPLE_DIST inverse temperature > 0 (default 1)   */
    double   gamma;           /* SQA SAMPLE_DIST transverse field >= 0 (default 1) */
    double   gamma_start;     /* SQA OPTIMIZE initial field; <= 0 -> auto
                                 (2 * max(|h|,|J|))           (default 0)           */
    double   gamma_end;       /* SQA OPTIMIZE final field >= 0       (default 0)   */
    double   penalty_safety;  /* Rosenberg penalty factor > 0        (default 1.25)*/
    double   chain_kappa;     /* EXT_PHYSICAL_QPU UTC chain-strength factor > 0
                                 (default 1.0)                                     */
    int32_t  trotter_slices;  /* SQA Trotter slices P >= 1   (default 16)          */
    int32_t  use_presolve;    /* 0/1: QPBO presolve in OPTIMIZE only (default 0)   */
    int32_t  greedy_polish;   /* 0/1: 1-flip descent in OPTIMIZE only (default 1)  */
    int32_t  tabu_tenure;     /* tabu tenure; 0 -> max(1, min(20, n/4)) (default 0)*/
    int32_t  tabu_restarts;   /* tabu multi-start restarts >= 1      (default 4)   */
    int32_t  num_threads;     /* OpenMP threads; 0 -> runtime default (default 0)  */
    int32_t  burn_in_sweeps;  /* SAMPLE_DIST burn-in per chain >= 0  (default 256) */
    int32_t  thin_sweeps;     /* SAMPLE_DIST sweeps between samples >= 1 (def. 4)  */
    int32_t  num_chains;      /* SAMPLE_DIST Markov chains; 0 -> min(reads, 64)    */
    int32_t  auto_scale;      /* 0/1: EXT_PHYSICAL_QPU autoscale     (default 1)   */
    int32_t  pt_num_replicas; /* CUDA_PT temperatures; 0 -> auto     (default 0)   */
    int32_t  reserved;        /* LP64 padding, must be 0                           */
    void    *cuda_stream;     /* CUDA backends: caller cudaStream_t, NULL = own    */
} qising_sample_options_t;

void qising_sample_options_init(qising_sample_options_t *opts);

/* ---- physical annealer descriptors (EXT_PHYSICAL_QPU) -------------------- */
typedef struct qising_hw_schedule_t {
    size_t        struct_size;
    int32_t       num_points;              /* anneal-schedule points (0 = default) */
    int32_t       reserved;
    const double *time_us;                 /* num_points times in microseconds      */
    const double *s_frac;                  /* num_points normalised s in [0, 1]     */
    double        annealing_time_us;       /* default 20.0                          */
    double        programming_thermalization_us; /* default 1000.0                  */
    double        readout_thermalization_us;     /* default 0.0                     */
} qising_hw_schedule_t;

void qising_hw_schedule_init(qising_hw_schedule_t *sched);

typedef struct qising_hardware_graph_t {
    size_t         struct_size;
    int32_t        num_qubits;       /* physical index range [0, num_qubits)        */
    int32_t        num_edges;        /* number of couplers                          */
    const int32_t *edges;            /* 2 * num_edges endpoints (u0,v0,u1,v1,...)   */
    const uint8_t *qubit_active;     /* optional yield mask (NULL = all active)     */
    double         h_range[2];       /* default [-4, 4]                             */
    double         j_range[2];       /* default [-1, 1] (Zephyr-like: [-2, 1])      */
    uint64_t       hardware_id_hash; /* caller id, 0 = derive from topology         */
    int32_t        topology_family;  /* 0 generic, 1 chimera, 2 pegasus, 3 zephyr   */
    int32_t        reserved;
} qising_hardware_graph_t;

void qising_hardware_graph_init(qising_hardware_graph_t *graph);

/* Physical annealer callback (invoked on the caller thread, never inside an
 * OpenMP region). Writes num_reads * n_phys spins (+-1) row-major to spins_out
 * and returns QISING_OK or a negative status. */
typedef int32_t (*qising_physical_qpu_fn)(void *user,
                                          int32_t n_phys,
                                          const double *h_phys,
                                          int32_t n_couplers,
                                          const int32_t *coupler_uv,
                                          const double *j_phys,
                                          const qising_hw_schedule_t *schedule,
                                          int32_t num_reads,
                                          uint64_t seed,
                                          int8_t *spins_out);

/* ---- GPU probe ----------------------------------------------------------- */
typedef struct qising_gpu_info_t {
    size_t   struct_size;
    int32_t  available;        /* 1 when a usable CUDA device was found         */
    int32_t  device_count;
    int32_t  device_id;
    int32_t  cc_major;
    int32_t  cc_minor;
    int32_t  reserved;
    uint64_t total_vram_bytes;
    uint64_t free_vram_bytes;
    char     name[256];
} qising_gpu_info_t;

void    qising_gpu_info_init(qising_gpu_info_t *info);
int32_t qising_gpu_probe(qising_gpu_info_t *info);

/* ---- sample set (library-owned, free with qising_sampleset_free) --------- */
typedef struct qising_sampleset_t {
    int32_t  num_reads;
    int32_t  num_vars;
    int32_t  vartype;             /* qising_vartype_e of `samples`                */
    int32_t  backend;
    int32_t  mode;
    int32_t  vars_fixed_presolve; /* variables fixed by QPBO (0 in SAMPLE_DIST)   */
    uint32_t flags;               /* QISING_FLAG_* provenance bits                */
    int32_t  reserved;
    int8_t  *samples;             /* num_reads * num_vars, row-major              */
    double  *energies;            /* num_reads exact FP64 energies (incl. E_0)    */
    double   min_energy;
    double   chain_break_fraction;
    double   mean_accept_rate;
    double   wall_time_sec;
} qising_sampleset_t;

void qising_sampleset_free(qising_sampleset_t *set);

/* ---- context ------------------------------------------------------------- */
int32_t     qising_context_create(qising_context_t **out);
void        qising_context_destroy(qising_context_t *ctx);
/* Never returns NULL; a NULL ctx yields a static message. */
const char *qising_context_last_error(const qising_context_t *ctx);
/* bytes == 0 removes the limit. */
int32_t     qising_context_set_vram_limit(qising_context_t *ctx, uint64_t bytes);
/* fn == NULL unregisters. graph / sched are copied; sched may be NULL. */
int32_t     qising_context_set_physical_qpu_callback(qising_context_t *ctx,
                                                     qising_physical_qpu_fn fn,
                                                     void *user,
                                                     const qising_hardware_graph_t *graph,
                                                     const qising_hw_schedule_t *sched);

/* ---- binary quadratic models --------------------------------------------- */
/* Spin model. h: n_vars entries (NULL = zeros). Couplers in COO form, any order
 * and orientation; duplicates are summed and diagonal entries (s_i^2 = 1) move
 * into the offset. Indices must lie in [0, n_vars). */
int32_t qising_bqm_create_ising_coo(qising_context_t *ctx, int32_t n_vars,
                                    const double *h, int64_t n_terms,
                                    const int32_t *row, const int32_t *col,
                                    const double *j, double offset,
                                    qising_bqm_t **out);
/* Binary model E(x) = offset + sum q_i x_i + sum_k Q_k x_row x_col, with
 * diagonal entries folded into the linear part (x_i^2 = x_i). Stored in the
 * canonical spin form; the conversion keeps the exact FP64 offset. */
int32_t qising_bqm_create_qubo_coo(qising_context_t *ctx, int32_t n_vars,
                                   const double *q_linear, int64_t n_terms,
                                   const int32_t *row, const int32_t *col,
                                   const double *q, double offset,
                                   qising_bqm_t **out);
/* Replace the spin-domain linear biases (h may be NULL: keep) and the offset
 * E_0, leaving J and topology_hash untouched. */
int32_t qising_bqm_update_linear_and_offset(qising_bqm_t *bqm, const double *h,
                                            double offset);
/* Energy of one sample given in `vartype` (spins +-1 or bits 0/1). */
int32_t qising_bqm_eval_energy(const qising_bqm_t *bqm, int32_t vartype,
                               const int8_t *sample, double *energy_out);
/* Any output pointer may be NULL. vartype = vartype the model was created in. */
int32_t qising_bqm_get_info(const qising_bqm_t *bqm, int32_t *n_vars,
                            int64_t *n_couplers, double *offset,
                            uint64_t *topology_hash, int32_t *vartype);
/* Export the canonical upper-triangular model (row < col, sorted) in the spin
 * (qising_bqm_export_ising) or binary (qising_bqm_export_qubo) domain. Arrays
 * hold n_vars / n_couplers entries; any may be NULL. */
int32_t qising_bqm_export_ising(const qising_bqm_t *bqm, double *h, int32_t *row,
                                int32_t *col, double *j, double *offset);
int32_t qising_bqm_export_qubo(const qising_bqm_t *bqm, double *q_linear,
                               int32_t *row, int32_t *col, double *q,
                               double *offset);
/* Boros-Hammer-Sun roof-duality presolve. fixed_out[i] receives +1 / -1 for
 * fixed spins and 0 for free ones. Optional: the folded reduced model over the
 * free spins (reduced_out) and free_index_out[i] = position of spin i in it
 * (-1 when fixed). */
int32_t qising_bqm_presolve_qpbo(qising_context_t *ctx, const qising_bqm_t *bqm,
                                 int8_t *fixed_out, int32_t *n_fixed_out,
                                 qising_bqm_t **reduced_out,
                                 int32_t *free_index_out);
void    qising_bqm_destroy(qising_bqm_t *bqm);

/* ---- higher-order models -------------------------------------------------- */
/* Term t covers term_vars[term_ptr[t] .. term_ptr[t+1]); coeffs[t] multiplies
 * the product of its variables in `vartype`. Repeated variables are reduced
 * (x^2 = x, s^2 = 1), duplicate monomials are summed and empty monomials move
 * into the offset. */
int32_t qising_hubo_create(qising_context_t *ctx, int32_t n_vars, int32_t vartype,
                           int64_t n_terms, const int64_t *term_ptr,
                           const int32_t *term_vars, const double *coeffs,
                           double offset, qising_hubo_t **out);
int32_t qising_hubo_eval_energy(const qising_hubo_t *hubo, int32_t vartype,
                                const int8_t *sample, double *energy_out);
/* Rosenberg quadratization in the binary domain: each substituted pair (u, v)
 * gets y_uv with penalty L_uv (x_u x_v - 2 x_u y - 2 x_v y + 3 y),
 * L_uv = penalty_safety * sum_{t containing u,v} |c_t| + eps. penalty_safety
 * must be > 0. Variables [0, n_vars) are the originals, then n_aux auxiliaries;
 * min_y E_bqm(x, y) = E_hubo(x) whenever penalty_safety >= 1. */
int32_t qising_hubo_to_bqm_rosenberg(qising_context_t *ctx,
                                     const qising_hubo_t *hubo,
                                     double penalty_safety, qising_bqm_t **out,
                                     int32_t *n_aux_out);
void    qising_hubo_destroy(qising_hubo_t *hubo);

/* ---- embedding (r024d) --------------------------------------------------- */
/* Deterministic Cai-Macready-Roy minor embedding of the bqm's coupler graph
 * onto graph (NULL = the graph registered with the physical QPU callback;
 * none registered -> E_ARG). Cached in ctx keyed on (bqm topology hash,
 * hardware_id_hash or a hash of the active topology): coefficient values never
 * enter the key, so every model of the same topology hits in O(1). *out is
 * owned by ctx and stays valid until qising_context_destroy. No embedding
 * found -> QISING_E_EMBED. */
int32_t qising_embedding_find_or_cache(qising_context_t *ctx,
                                       const qising_bqm_t *bqm,
                                       const qising_hardware_graph_t *graph,
                                       const qising_embedding_t **out);
/* embed_calls: embeddings computed; cache_hits: lookups served from the
 * cache (both since ctx creation). Either pointer may be NULL. */
int32_t qising_embedding_stats(const qising_context_t *ctx, uint64_t *embed_calls,
                               uint64_t *cache_hits);
/* Any output pointer may be NULL. */
int32_t qising_embedding_get_info(const qising_embedding_t *emb, int32_t *num_logical,
                                  int32_t *num_qubits_used, int32_t *max_chain_length);
/* Chain of logical variable var: *chain_length ascending physical indices. */
int32_t qising_embedding_get_chain(const qising_embedding_t *emb, int32_t var,
                                   int32_t *chain_length, const int32_t **qubits);

/* ---- sampling ------------------------------------------------------------- */
/* opts == NULL uses qising_sample_options_init() defaults. On success *out is
 * a new sample set owned by the caller. */
int32_t qising_sample_bqm(qising_context_t *ctx, const qising_bqm_t *bqm,
                          const qising_sample_options_t *opts,
                          qising_sampleset_t **out);
int32_t qising_sample_hubo(qising_context_t *ctx, const qising_hubo_t *hubo,
                           const qising_sample_options_t *opts,
                           qising_sampleset_t **out);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* QISING_CORE_H */
