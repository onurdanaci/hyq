/* hyq/sim.h - AOT gate/channel-fused classical simulators (native, Scaluq, Qulacs, PTM, 2n-superop). */
#ifndef HYQ_SIM_H
#define HYQ_SIM_H

#include "device.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HYQ_SIM_NATIVE_SV    = 1, /* pre-fused plain C / OpenMP statevector */
    HYQ_SIM_SCALUQ_SV    = 2, /* unmodified Scaluq 0.2.0 C statevector backend */
    HYQ_SIM_QULACS_SV    = 3, /* unmodified Qulacs 0.6.14 C++ statevector backend */
    HYQ_SIM_PTM_PAULI    = 4, /* 4^n real Pauli-Liouville (k-qubit cache blocked + 8-wide outer SIMD) */
    HYQ_SIM_SUPEROP_2N   = 5, /* 2n-qubit complex vec(rho) (k-rail cache blocked + Hermitian mirror) */
    HYQ_SIM_DENSITY_MAT  = 6, /* 2^n x 2^n complex density matrix referee */
    HYQ_SIM_TRAJECTORIES = 7  /* >14Q option: identity-first Kraus trajectories on statevectors */
};

enum {
    HYQ_NOISE_DEPOL_FIRST   = 1, /* E_relax o E_depol (Qiskit Aer >= 0.2.0 default) */
    HYQ_NOISE_THERMAL_FIRST = 2, /* E_depol o E_relax (Cirq / relaxation-first convention) */
    HYQ_NOISE_DIRECT_PTM    = 3  /* Use empirical gst_ptm1 / gst_ptm2 tables directly */
};

enum {
    HYQ_2Q_CORRELATED_DEPOL = 1, /* 15-Pauli correlated 2Q depol p2 = 1 - 5*(3-4*eps2)/((1+sj)*(1+sk)-1) */
    HYQ_2Q_LOCAL_DEPOL      = 2  /* Factorized per-wire channels solving (1+lam*sj)*(1+lam*sk) = 16-20*eps2 */
};

/* Behavior when reported gate infidelity eps is below the T1/T2 relaxation floor (L > 1, e.g. ibmq_ourense Q1/Q4) */
enum {
    HYQ_CP_STRICT       = 0, /* Return HYQ_E_CALIBRATION naming offending qubit/pair (default) */
    HYQ_CP_CLIP_AER     = 1, /* Cap T2 <= 2*T1 and set p = 0 (L = 1), matching Qiskit Aer (misses eps) */
    HYQ_CP_RESCALE_TIME = 2  /* Shorten effective relaxation time so T1/T2 alone hits eps exactly */
};

enum {
    HYQ_OVERROT_NONE = 0,
    HYQ_OVERROT_XY   = 1, /* 1 - p = 3*(1 - 2*eps) / (b + (a + b)*cos(delta)) */
    HYQ_OVERROT_Z    = 2  /* 1 - p = 3*(1 - 2*eps) / (a + 2*b*cos(delta)) */
};

typedef struct {
    size_t  struct_size;
    int32_t method;               /* HYQ_SIM_* */
    int32_t noise_order;          /* HYQ_NOISE_* (default: HYQ_NOISE_DEPOL_FIRST) */
    int32_t two_q_noise_model;    /* HYQ_2Q_* (default: HYQ_2Q_CORRELATED_DEPOL) */
    int32_t cp_policy;            /* HYQ_CP_* (default: HYQ_CP_STRICT) */
    int32_t fuse_superops;        /* 1 (default) => AOT 4x4 wire fusion & monomial/16x16 lowering */
    int32_t cache_block_qubits;   /* default 6: k-qubit L2 cache blocking group size */
    int32_t twirl_samples;        /* 0 => exact diagonalized 15-rate Pauli PTM; >0 => finite twirl draws */
    int32_t analytic_shots;       /* 0 (default) => real bitstring draws; 1 => moment shortcut + flag */
    int32_t overrot_axis;         /* HYQ_OVERROT_* coherent residual study knob */
    double  overrot_angle_rad;    /* systematic coherent over-rotation angle delta absorbed offline */
    int32_t nthreads;             /* 0 => OpenMP default */
} hyq_sim_options;

void         hyq_sim_options_init(hyq_sim_options *opts);
hyq_backend *hyq_sim_noiseless_new(int32_t method, int32_t nthreads, uint64_t seed);
hyq_backend *hyq_sim_noisy_new(const hyq_hardware *hw, const hyq_sim_options *opts,
                               hyq_compile_fn compile_cb, void *compiler, uint64_t seed);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_SIM_H */
