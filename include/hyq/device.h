/* hyq/device.h - hardware calibration table and native compiled circuit representation.
   Included ONLY by compile, sim, and QPU adapters; forbidden in core, opt, and alg. */
#ifndef HYQ_DEVICE_H
#define HYQ_DEVICE_H

#include "core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Times in microseconds (us); frequencies in GHz; temperature in Kelvin;
   errors are average gate infidelities as reported by QPU calibrations. */
typedef struct {
    char          device_name[64];           /* e.g. "ibm_torino", "ibmq_ourense" */
    char          calibration_timestamp[32]; /* ISO-8601 UTC snapshot timestamp */
    int32_t       nqubits;
    int32_t       npairs;
    uint32_t      native_mask;               /* bit g set => gate g of core.h is native; bit HYQ_PAULI_ROT (17) and bits >= 18 are forbidden */
    int32_t       virtual_rz;                /* 1 => RZ costs 0 duration and 0 error */
    double        temperature_k;             /* <= 0.0 => T=0 (p_e = 0); > 0 => p_e = 1/(1 + exp(h*f/(kB*T))) */
    const double *freq_ghz;                  /* optional [nqubits] GHz for thermal excitation p_e; NULL => p_e = 0 */
    const double *T1;                        /* [nqubits] us */
    const double *T2;                        /* [nqubits] us (Hahn echo / DD-protected T2; must be <= 2*T1) */
    const double *T2star;                    /* [nqubits] us (unprotected free-induction T2*; NULL => T2) */
    const double *eps1;                      /* [nqubits] 1Q average gate infidelity */
    const double *t1;                        /* [nqubits] 1Q gate duration (us) */
    const double *ro_u;                      /* [nqubits] P(read 1 | prepared 0) */
    const double *ro_d;                      /* [nqubits] P(read 0 | prepared 1) */
    const int32_t *pairs;                    /* [2 * npairs] directed edges (q0, q1) */
    const double *eps2;                      /* [npairs] 2Q average gate infidelity */
    const double *t2;                        /* [npairs] 2Q gate duration (us) */
    const double *gst_ptm1;                  /* optional [nqubits * 16] GST 1Q PTMs; NULL if unused */
    const double *gst_ptm2;                  /* optional [npairs * 256] GST 2Q PTMs; NULL if unused */
} hyq_hardware;

enum {
    HYQ_OP_FLAG_TWIRL_2Q = 1u << 0, /* Pauli-twirled Clifford 2Q gate (diagonalizes 15-rate Pauli noise PTM) */
    HYQ_OP_FLAG_DD_PULSE = 1u << 1, /* dynamical decoupling pulse sequence on QPU export */
    HYQ_OP_FLAG_FOLDED   = 1u << 2  /* part of a post-optimization ZNE gate fold */
};

/* Compiled native circuit. Mandatory pass order that produced this struct:
     1. Optimize & Noise-Aware Route -> 2. Fold -> 3. Twirl -> 4. Merge 1Q Only -> 5. Schedule -> 6. DD.
   compile MUST lower HYQ_PAULI_ROT; it never appears in hyq_native::gate.
   Angles remain symbolic affine expressions:
     angle[j] = off[j] + sum_{k = ptr[j]}^{ptr[j+1]-1} coef[k] * theta[idx[k]].
   ang_base[i] is the first angle index of op i (-1 = fixed; PRX uses 2, U3 uses 3). */
typedef struct {
    int32_t         nphysical;
    int32_t         nlogical;
    int32_t         nparams;
    int32_t         nangles;
    size_t          nops;
    const int32_t  *gate;
    const int32_t  *q0;
    const int32_t  *q1;
    const int32_t  *ang_base;
    const uint32_t *op_flags;
    const double   *idle_before; /* [nops * 2] scheduled idle delay (us) on q0, q1 before op i; NULL => 0 */
    const int32_t  *ptr;
    const int32_t  *idx;
    const double   *coef;
    const double   *off;
    const int32_t  *layout;      /* [nlogical] physical qubit holding logical qubit at end */
} hyq_native;

/* Compiles (body, tail, fold, twirl_instance) into *out.
   twirl_instance == 0: deterministic base/ensemble plan (identity Pauli twirl dressing;
     used when pauli_twirl_2q == 0 or sim twirl_samples == 0 exact 15-rate PTM).
   twirl_instance >= 1: concrete keyed random Pauli-twirl realization #twirl_instance
     (used by sim twirl_samples > 0 and QPU per-batch twirl refresh).
   Lifetime: *out is owned by compiler_self and remains valid and immutable until the
     next compile call or destroy on the same compiler_self instance. */
typedef int (*hyq_compile_fn)(
    void              *compiler_self,
    const hyq_circuit *body,
    const hyq_circuit *tail,
    int32_t            fold,
    uint64_t           twirl_instance,
    const hyq_native **out
);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_DEVICE_H */
