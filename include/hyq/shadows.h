/* hyq/shadows.h - local-Clifford (random Pauli basis) classical shadows: keyed basis sampling, a universal
   hyq_backend collector, bare-bitstring estimators (Pauli / observable median-of-means, 1-RDM, k-RDM) and factored
   2x2 snapshot estimators (purity, Renyi-2, overlap, dense reconstruction). Additive to HYQ_ABI = 3: includes
   core.h only, pure C99, no mutable global state.

   Conventions
   - bases[s * nqubits + q] in {HYQ_SHADOW_X, HYQ_SHADOW_Y, HYQ_SHADOW_Z}; any other value is HYQ_E_ARG.
     Measurement tails: X -> H; Y -> SDG then H; Z -> none (bit q of every key = logical qubit q).
   - Snapshot s holds `reps` shots in that one basis setting, stored as a CSR histogram row (strictly ascending keys,
     counts summing to reps). Single-shot snapshot of shot b: mu_q = 3 U_q^dag |b_q><b_q| U_q - I = (I + 3 s_q P_q) / 2,
     s_q = (-1)^{b_q}, P_q the basis Pauli; the setting's snapshot is the average over its reps shots.
   - Subsystem matrices (k-RDM, dense reconstruction): subsystem qubit list entry k <-> bit k of the row / column
     index; output is 2 * d * d doubles, row-major, (re, im) interleaved.
   - Free functions return HYQ_OK or a negative HYQ_E_*; hyq_shadow_status_text() names the failure class. The
     collector is a hyq_alg and reports detailed text through its error() slot. */
#ifndef HYQ_SHADOWS_H
#define HYQ_SHADOWS_H

#include "core.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HYQ_SHADOW_X = 1,
    HYQ_SHADOW_Y = 2,
    HYQ_SHADOW_Z = 3
};

enum { HYQ_SHADOW_MAX_QUBITS = 62 };

/* hyq_shadow_overlap shared_bases_policy */
enum {
    HYQ_SHADOW_BASES_AUTO        = 0, /* shared iff both data hold the same S and byte-identical bases */
    HYQ_SHADOW_BASES_SHARED      = 1, /* setting s of rho and of sigma used one basis draw: omit pairs s == t */
    HYQ_SHADOW_BASES_INDEPENDENT = 2  /* independent basis draws: every pair (s, t) is used */
};

/* Stateless SplitMix64 keyed on (seed, s, q) with rejection of u == UINT64_MAX (exact 1/3 each):
   bases_out[s * nqubits + q] = 1 + (u % 3). 1 <= nqubits <= 62, n_snapshots >= 1. */
int hyq_shadow_sample_bases(int32_t nqubits, size_t n_snapshots, uint64_t seed, uint8_t *bases_out);

/* ---- Shadow data (opaque, creator-owned: free with hyq_shadow_data_destroy) ---- */
typedef struct hyq_shadow_data hyq_shadow_data;

typedef struct {
    size_t   struct_size;
    int32_t  nqubits;
    uint32_t flags;        /* OR of the result flags of the ingested shots (caller-given for direct ingestion) */
    size_t   n_snapshots;  /* S */
    uint64_t reps;         /* shots per basis setting */
    size_t   nnz;          /* stored (key, count) pairs over all rows */
} hyq_shadow_info;

/* bits[s * reps + r]: shot r of setting s, any order within a row. (bits >> nqubits) == 0. reps <= UINT64_MAX / S
   and S * reps must fit in size_t. */
int hyq_shadow_from_bitstrings(int32_t nqubits, size_t n_snapshots, uint64_t reps, const uint8_t *bases,
                               const uint64_t *bits, uint32_t flags, hyq_shadow_data **out);
/* Row s: keys[row_ptr[s] .. row_ptr[s+1]-1] strictly ascending, (key >> nqubits) == 0, counts >= 1 summing to reps
   (overflow-checked). row_ptr[0] == 0, non-decreasing, each row non-empty. */
int hyq_shadow_from_counts(int32_t nqubits, size_t n_snapshots, uint64_t reps, const uint8_t *bases,
                           const size_t *row_ptr, const uint64_t *keys, const uint64_t *counts, uint32_t flags,
                           hyq_shadow_data **out);
void hyq_shadow_data_destroy(hyq_shadow_data *d);
int hyq_shadow_data_info(const hyq_shadow_data *d, hyq_shadow_info *out);
const uint8_t *hyq_shadow_data_bases(const hyq_shadow_data *d); /* [S * nqubits], owned by d */
int hyq_shadow_data_row(const hyq_shadow_data *d, size_t snap_idx, size_t *nkeys, const uint64_t **keys,
                        const uint64_t **counts);
const char *hyq_shadow_status_text(int status);

/* ---- Universal collector: a hyq_alg emitting adjacent HYQ_COUNTS items sharing (circuit, theta, fold) ---- */
typedef struct {
    size_t   struct_size;
    size_t   n_snapshots;           /* S >= 1 (default 1000) */
    uint64_t reps;                  /* shots per basis setting >= 1 (default 1) */
    int32_t  fold;                  /* odd >= 1 (default 1) */
    int32_t  reserved;
    uint64_t seed;                  /* hyq_shadow_sample_bases seed when bases_optional == NULL (default 1) */
    size_t   max_items_per_request; /* 0 => all S settings in one request (default 1024) */
} hyq_shadow_collect_options;

void hyq_shadow_collect_options_init(hyq_shadow_collect_options *o);
/* circuit (nparams > 0 needs theta) and theta are deep-copied; bases_optional ([S * nqubits]) too. Returns NULL on
   invalid arguments. Each item: kind = HYQ_COUNTS, shots = reps, tail = the setting's basis tail (NULL for all-Z)
   with a content-hashed id (no heap address). next() fails HYQ_E_NUMERIC on a non-finite bound angle. */
hyq_alg *hyq_shadow_collector_new(const hyq_circuit *circuit, const double *theta, const uint8_t *bases_optional,
                                  const hyq_shadow_collect_options *opts);
/* Borrowed view of the collected data once the collector reported HYQ_DONE, else NULL (also after _take). */
const hyq_shadow_data *hyq_shadow_collector_data(const hyq_alg *collector);
/* Ownership transfer of the collected data (caller frees it); NULL if not done or already taken. */
hyq_shadow_data *hyq_shadow_collector_take(hyq_alg *collector);
/* new + hyq_run + take + destroy. *out is NULL on failure; total may be NULL. */
int hyq_shadow_collect(const hyq_circuit *circuit, const double *theta, const uint8_t *bases_optional,
                       const hyq_shadow_collect_options *opts, hyq_backend *backend, const hyq_budget *budget,
                       hyq_cost *total, hyq_shadow_data **out);

/* ---- Path (a): bare-bitstring estimators (1 <= n <= 62, no 2^n x 2^n memory) ---- */
typedef struct {
    size_t        struct_size;
    int32_t       mom_k;   /* median-of-means blocks K, 1 <= K <= S (default 1 = plain mean) */
    int32_t       reserved;
    double        alpha;   /* two-sided level of [ci_low, ci_high], 0 < alpha < 1 (default 0.05) */
    const double *ro_u;    /* optional [nqubits] P(read 1 | 0); with ro_d: local readout inverse */
    const double *ro_d;    /* optional [nqubits] P(read 0 | 1); ro_u[q] + ro_d[q] < 1 */
} hyq_shadow_est_options;

typedef struct {
    double   mean;      /* median of the K block means of the per-snapshot estimate */
    double   var_mean;  /* sample variance of the per-snapshot estimate / S (U-statistics: first-order Hoeffding) */
    double   ci_low;    /* mean -+ z_{1 - alpha/2} sqrt(var_mean) */
    double   ci_high;
    uint64_t hits;      /* path (a): settings matching a term's basis; path (b): setting pairs used */
    uint32_t flags;     /* data flags, | HYQ_FLAG_MITIGATED when the readout inverse was applied */
    uint32_t reserved;
} hyq_shadow_estimate;

void hyq_shadow_est_options_init(hyq_shadow_est_options *o);
/* Unbiased <P> with P = (x, z) (x & z bit => Y): per snapshot prod_q 3 [basis_q == P_q] m_q, m_q = (-1)^{b_q} or
   its readout inverse ((-1)^{b_q} - (ro_d - ro_u)) / (1 - ro_u - ro_d). opts may be NULL (defaults). */
int hyq_shadow_estimate_pauli(const hyq_shadow_data *d, uint64_t x, uint64_t z, const hyq_shadow_est_options *opts,
                              hyq_shadow_estimate *out);
/* Median-of-means taken over the per-snapshot linear sum O_s = c_0 + sum_t c_t o_s(P_t) (never term-wise). */
int hyq_shadow_estimate_observable(const hyq_shadow_data *d, const hyq_observable *obs,
                                   const hyq_shadow_est_options *opts, hyq_shadow_estimate *out);
/* bloch_xyz_out[3 q + {0,1,2}] = <X_q>, <Y_q>, <Z_q>; rho1_out_opt (may be NULL) [8 q ..] = 2x2 (I + r.sigma)/2. */
int hyq_shadow_1rdm(const hyq_shadow_data *d, const hyq_shadow_est_options *opts, double *bloch_xyz_out,
                    double *rho1_out_opt);
/* k-RDM on distinct qubits[0..k-1], 1 <= k <= 4: 2^-k sum_P <P> P over all 4^k Paulis; project_cptp = 1 returns the
   nearest unit-trace PSD matrix (Smolin-Gambetta-Smith eigenvalue projection). rho_out [2 * 4^k]. */
int hyq_shadow_krdm(const hyq_shadow_data *d, const int32_t *qubits, int32_t k, int32_t project_cptp,
                    const hyq_shadow_est_options *opts, double *rho_out);

/* ---- Path (b): factored 2x2 snapshots, bitwise U-statistics, dense reconstruction ---- */
/* factors_2x2_out [8 n]: mu_q of shot rep_idx (0 <= rep_idx < reps, ascending-key order) of setting snap_idx. */
int hyq_shadow_snapshot_factors(const hyq_shadow_data *d, size_t snap_idx, uint64_t rep_idx,
                                double *factors_2x2_out);
/* Tr(rho_A^2) on subsys_mask (non-empty, bits < nqubits): U-statistic over strictly distinct settings s < t inside
   each of the mom_k contiguous blocks (S >= 2 mom_k), never two shots of one setting; median over blocks.
   Tr(mu_s mu_t) per qubit: 5 (same basis, same bit), -4 (same basis, other bit), 1/2 (other basis).
   Path (b) confidence intervals use alpha = 0.05. */
int hyq_shadow_purity(const hyq_shadow_data *d, uint64_t subsys_mask, int32_t mom_k, hyq_shadow_estimate *out);

typedef struct {
    double              s2_bits;     /* -log2(purity_used) */
    double              purity_raw;  /* the U-statistic estimate */
    double              purity_used; /* purity_raw, or clamped to [2^-|A|, 1] when clamp_physical */
    int32_t             was_clamped;
    int32_t             reserved;
    hyq_shadow_estimate purity;      /* full estimate of purity_raw */
} hyq_shadow_renyi2_result;

/* clamp_physical = 0 and purity_raw <= 0 => HYQ_E_NUMERIC (out still filled, s2_bits = +inf). */
int hyq_shadow_renyi2(const hyq_shadow_data *d, uint64_t subsys_mask, int32_t mom_k, int32_t clamp_physical,
                      hyq_shadow_renyi2_result *out);
/* Tr(rho_A sigma_A) from two shadows: mean of Tr(rho_s sigma_t) over the pairs of block k of each (median over
   mom_k blocks). Shared bases (policy, or AUTO detection) omit s == t and need S_rho == S_sigma >= 2 mom_k. */
int hyq_shadow_overlap(const hyq_shadow_data *d_rho, const hyq_shadow_data *d_sigma, uint64_t subsys_mask,
                       int32_t mom_k, int32_t shared_bases_policy, hyq_shadow_estimate *out);
/* (1/S) sum_s (1/reps) sum_r (x)_k mu_{s,r,subsys_qubits[k]} on 1 <= n_subsys <= 10 distinct qubits by Pauli-moment
   accumulation and a fast per-qubit Pauli -> matrix transform; project_cptp as in hyq_shadow_krdm. */
int hyq_shadow_reconstruct_dense(const hyq_shadow_data *d, const int32_t *subsys_qubits, int32_t n_subsys,
                                 int32_t project_cptp, double *rho_out);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_SHADOWS_H */
