/* hyq/cal.h - calibration data parser and pre-fused noisy-gate superoperator cache (r015, additive to HYQ_ABI = 3).
   Includes ONLY device.h and sim.h. Pure C99 and C++17 clean.

   Conventions (identical to sim/: PTM_PAULI, DENSITY_MAT, SUPEROP_2N):
     1Q PTM      16 doubles, row-major, Pauli order (I, X, Y, Z): R[a*4 + b] = Tr(P_a E(P_b)) / 2.
     2Q PTM      256 doubles, row-major, a = a0 + 4*a1 with a0 the digit of q0 = pairs[2*e] (low digit).
     1Q superop  4x4 complex, 32 doubles interleaved [re, im]; vec(rho) index s = r + 2*c (column stacking);
                 entry (s_out, s_in) at 2*(s_out*4 + s_in): vec(E(rho))[s_out] = sum_s_in S[s_out][s_in] vec(rho)[s_in].
     2Q superop  16x16 complex, 512 doubles interleaved; s = r + 4*c = r0 + 2*r1 + 4*c0 + 8*c1 (bit 0 = q0).
   Noise tables: N_j (1Q gate noise of qubit j, after the gate and the coherent over-rotation V) and N_e (2Q gate noise
   of directed pair e, listed orientation); twirled = 1 is the exact Pauli twirl diag(diag(N_e)).
   Pre-fused gates for odd fold f (sequence g, g^dag, g, ..., g of f gates, each followed by its noise):
     1Q  S(g, j, f)     = (N_j V U_g) [ (N_j V U_g^dag) (N_j V U_g) ]^((f-1)/2),   g in {HYQ_SX, HYQ_X} & native_mask
     2Q  S(g, e, tw, f) = (N_e(tw) U_g) [ (N_e(tw) U_g^dag) (N_e(tw) U_g) ]^((f-1)/2),
                                                         g in {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP} & native_mask.
   Error reporting: constructors return NULL (save returns a negative HYQ_E_* code) and write a NUL-terminated
   diagnostic into err_buf[err_cap] when err_buf != NULL and err_cap > 0. */
#ifndef HYQ_CAL_H
#define HYQ_CAL_H

#include "device.h"
#include "sim.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { HYQ_CAL_MAX_FOLDS = 4 };

typedef struct {
    size_t  struct_size;                /* sizeof(hyq_cal_options) */
    int32_t noise_order;                /* HYQ_NOISE_DEPOL_FIRST | HYQ_NOISE_THERMAL_FIRST | HYQ_NOISE_DIRECT_PTM */
    int32_t two_q_noise_model;          /* HYQ_2Q_CORRELATED_DEPOL | HYQ_2Q_LOCAL_DEPOL */
    int32_t cp_policy;                  /* HYQ_CP_STRICT | HYQ_CP_CLIP_AER | HYQ_CP_RESCALE_TIME */
    int32_t overrot_axis;               /* HYQ_OVERROT_NONE | HYQ_OVERROT_XY | HYQ_OVERROT_Z */
    double  overrot_angle_rad;          /* coherent residual angle delta absorbed offline */
    int32_t nfolds;                     /* 1 <= nfolds <= HYQ_CAL_MAX_FOLDS */
    int32_t folds[HYQ_CAL_MAX_FOLDS];   /* strictly unique odd integers >= 1 (entries past nfolds ignored) */
} hyq_cal_options;

typedef struct hyq_cal_bundle hyq_cal_bundle;

/* Defaults: DEPOL_FIRST, CORRELATED_DEPOL, CP_STRICT, no over-rotation, folds {1, 3, 5}. */
void hyq_cal_options_init(hyq_cal_options *opts);

/* Auto-detects: (1) hyq canonical hardware.json, (2) IBM backend_properties JSON, (3) Qiskit v2 Target / Runtime
   JSON (qubit_properties in SI units: seconds, Hz; instruction durations in seconds), (4) IBM Quantum dashboard CSV.
   Files larger than 128 MiB are rejected. */
hyq_cal_bundle *hyq_cal_parse_file(const char *path, const hyq_cal_options *opts, char *err_buf, size_t err_cap);
/* Deep-copies hw; the caller keeps ownership of hw and its arrays. */
hyq_cal_bundle *hyq_cal_from_hardware(const hyq_hardware *hw, const hyq_cal_options *opts, char *err_buf, size_t err_cap);
/* Writes <dir_path>/manifest.json and <dir_path>/gates.hyqcal (the directory must exist). Returns HYQ_OK or < 0. */
int hyq_cal_save_cache(const hyq_cal_bundle *b, const char *dir_path, char *err_buf, size_t err_cap);
hyq_cal_bundle *hyq_cal_load_cache(const char *dir_path, char *err_buf, size_t err_cap);
void hyq_cal_destroy(hyq_cal_bundle *b);  /* safe on NULL */

/* Bundle-owned hardware (valid until hyq_cal_destroy): T2 / T2star hold the effective values (capped at 2*T1 under
   HYQ_CP_CLIP_AER), gst_ptm1 = N_j and gst_ptm2 = untwirled N_e, so it plugs into hyq_sim_noisy_new with
   HYQ_NOISE_DIRECT_PTM (same overrot options) and into hyq_compile_new unchanged. */
const hyq_hardware *hyq_cal_hardware(const hyq_cal_bundle *b);
int32_t hyq_cal_nfolds(const hyq_cal_bundle *b);
int32_t hyq_cal_fold_at(const hyq_cal_bundle *b, int32_t fold_idx);   /* 0 if out of range */
int32_t hyq_cal_cp_clipped_count(const hyq_cal_bundle *b);          /* qubits + pairs clipped / rescaled by the CP policy */
int32_t hyq_cal_find_pair(const hyq_cal_bundle *b, int32_t q0, int32_t q1);  /* directed edge index, -1 if absent */

const double *hyq_cal_noise1_ptm(const hyq_cal_bundle *b, int32_t q);                              /* 16 */
const double *hyq_cal_noise1_superop(const hyq_cal_bundle *b, int32_t q);                          /* 32 */
const double *hyq_cal_noise2_ptm(const hyq_cal_bundle *b, int32_t pair_idx, int32_t twirled);      /* 256 */
const double *hyq_cal_noise2_superop(const hyq_cal_bundle *b, int32_t pair_idx, int32_t twirled);  /* 512 */
/* NULL when the gate is not a native gate of this class, the index is out of range, or fold is not in the bundle. */
const double *hyq_cal_gate1_ptm(const hyq_cal_bundle *b, int32_t gate, int32_t q, int32_t fold);                    /* 16 */
const double *hyq_cal_gate1_superop(const hyq_cal_bundle *b, int32_t gate, int32_t q, int32_t fold);                /* 32 */
const double *hyq_cal_gate2_ptm(const hyq_cal_bundle *b, int32_t gate, int32_t pair_idx, int32_t twirled, int32_t fold);     /* 256 */
const double *hyq_cal_gate2_superop(const hyq_cal_bundle *b, int32_t gate, int32_t pair_idx, int32_t twirled, int32_t fold); /* 512 */

#ifdef __cplusplus
}
#endif

#endif /* HYQ_CAL_H */
