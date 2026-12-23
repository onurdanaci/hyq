/* hyq/core.h - the only header every library shares. Plain C99, zero dependencies. */
#ifndef HYQ_CORE_H
#define HYQ_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HYQ_ABI 2

/* >= 0: normal control flow. < 0: failure; call obj->error(obj->self) for text. */
enum {
    HYQ_DONE          =  0,
    HYQ_OK            =  0,
    HYQ_NEED_DATA     =  1,
    HYQ_E_ARG         = -1,
    HYQ_E_UNSUPPORTED = -2,
    HYQ_E_NUMERIC     = -3,
    HYQ_E_BACKEND     = -4,
    HYQ_E_BUDGET      = -5,
    HYQ_E_MEMORY      = -6,
    HYQ_E_CALIBRATION = -7
};

/* ---- Logical gates: hardware-free, symbolic affine parameters ---- */
enum {
    HYQ_H = 0,
    HYQ_X = 1,
    HYQ_Y = 2,
    HYQ_Z = 3,
    HYQ_S = 4,
    HYQ_SDG = 5,
    HYQ_SX = 6,          /* sqrt(X) = 0.5 * [[1+i, 1-i], [1-i, 1+i]] */
    HYQ_RX = 7,          /* exp(-i a[0]/2 X) */
    HYQ_RY = 8,          /* exp(-i a[0]/2 Y) */
    HYQ_RZ = 9,          /* exp(-i a[0]/2 Z) */
    HYQ_PRX = 10,        /* RZ(a[1]) RX(a[0]) RZ(-a[1]) */
    HYQ_U3 = 11,         /* RZ(a[1]) RY(a[0]) RZ(a[2]) fused 1Q gate */
    HYQ_CX = 12,         /* q[0] control, q[1] target */
    HYQ_CZ = 13,
    HYQ_ECR = 14,        /* IBM echoed cross-resonance on (q[0], q[1]): (X_{q[0]} - Y_{q[0]} X_{q[1]}) / sqrt(2) (= Qiskit ECRGate) */
    HYQ_SWAP = 15,
    HYQ_RZZ = 16,        /* exp(-i a[0]/2 Z_{q[0]} Z_{q[1]}) */
    HYQ_PAULI_ROT = 17   /* exp(-i a[0]/2 P), P encoded by (x, z) bitmasks */
};

typedef struct {
    int32_t param;     /* >= 0: theta[param]; < 0: constant shift only */
    int32_t reserved;
    double  scale;
    double  shift;     /* effective angle = (param >= 0 ? scale * theta[param] : 0.0) + shift */
} hyq_angle;

typedef struct {
    int32_t   gate;
    int32_t   q[2];      /* any qubit index >= nqubits or < 0 MUST return HYQ_E_ARG (never masked) */
    int32_t   reserved;
    hyq_angle a[3];
    uint64_t  x;       /* HYQ_PAULI_ROT: bit q set in x/z => X/Z on q, both => Y; bit >= nqubits MUST return HYQ_E_ARG */
    uint64_t  z;
} hyq_op;

typedef struct {
    uint64_t      id;      /* immutable & unique per alg object; backends cache by id */
    int32_t       nqubits;
    int32_t       nparams;
    size_t        nops;
    const hyq_op *ops;
} hyq_circuit;

typedef struct {
    uint64_t x;        /* bit q >= nqubits in (x | z) MUST return HYQ_E_ARG (never silently masked) */
    uint64_t z;
    double   coeff;
} hyq_pauli;

typedef struct {
    size_t           nterms;
    const hyq_pauli *terms;
} hyq_observable;

/* ---- Request batch ---- */
enum {
    HYQ_AVERAGES    = 1, /* mean and variance of each observable */
    HYQ_COUNTS      = 2, /* Z-basis bitstring histogram (bit q = logical qubit q) */
    HYQ_EXACT_STATE = 3, /* simulator oracle only: 2 * 2^n interleaved re, im doubles */
    HYQ_QUBO        = 4, /* reserved for D-Wave / annealing adapters */
    HYQ_ANALOG      = 5  /* reserved for neutral-atom / analog adapters (e.g. Pasqal) */
};

typedef struct {
    const hyq_circuit    *circuit;
    const double         *theta;
    const hyq_circuit    *tail;  /* parameter-free basis tail; NULL = none. Adjacent items sharing
                                    (circuit, theta) evolve the body once in simulators */
    int32_t               kind;
    int32_t               fold;  /* odd >= 1: 1 = unmitigated; 3, 5, ... = native gate folding */
    uint64_t              shots; /* AVERAGES: 0 => direct <H> (HYQ_FLAG_EXACT). COUNTS: must be > 0 */
    size_t                nobs;
    const hyq_observable *obs;
} hyq_item;

typedef struct {
    uint64_t        id;
    size_t          nitems;
    const hyq_item *items;
} hyq_request;

/* ---- Reply batch ---- */
typedef struct {
    uint64_t circuits;
    uint64_t shots;
    uint64_t two_qubit_gates; /* 2Q gate executions performed (includes fold factor; simulators sharing (circuit, theta, fold) body across adjacent tail items bill the shared body once; QPUs running each item independently bill per item) */
    double   seconds;         /* elapsed backend execution time in seconds; must be finite and >= 0.0 (wall-clock where available, or single-thread process time in pure-C99 ref_sim) */
} hyq_cost;

enum {
    HYQ_FLAG_EXACT           = 1u << 0, /* exact state / direct <H>: unavailable on QPU */
    HYQ_FLAG_NOISELESS       = 1u << 1, /* simulated without device noise               */
    HYQ_FLAG_MITIGATED       = 1u << 2, /* ZNE or readout mitigation applied            */
    HYQ_FLAG_SYNTHETIC_SHOTS = 1u << 3, /* moments computed analytically + noise draw   */
    HYQ_FLAG_ZNE_FALLBACK    = 1u << 4  /* ZNE EXPONENTIAL/EXP_ASYMPTOTIC fell back to linear weights */
};

/* When status < 0, mean, var, keys, counts, and state may be NULL (nkeys == 0);
   callers and wrappers MUST check status >= 0 before dereferencing payload pointers. */
typedef struct {
    int32_t         status;
    uint32_t        flags;
    const double   *mean;   /* AVERAGES: nobs values */
    const double   *var;    /* AVERAGES: nobs variance estimates of the mean */
    size_t          nkeys;  /* COUNTS: distinct observed bitstrings */
    const uint64_t *keys;   /* COUNTS: ascending logical bitstrings */
    const uint64_t *counts; /* COUNTS: frequency per key, sum == shots */
    const double   *state;  /* EXACT_STATE: 2 * 2^n doubles (re, im interleaved) */
} hyq_result;

typedef struct {
    uint64_t          request_id;
    size_t            nitems;
    const hyq_result *results;
    hyq_cost          cost;
} hyq_reply;

/* ---- Role vtables (C, C++, or Python ctypes callers) ---- */
typedef struct hyq_backend {
    uint32_t abi;
    void    *self;
    int        (*run)(void *self, const hyq_request *req, const hyq_reply **out);
    const char *(*error)(void *self);
    void       (*destroy)(void *self);
    /* Optional pre-execution cost quote for hyq_run budget enforcement.
       NULL => circuits = req->nitems, overflow-checked shots = sum(items[i].shots), seconds = 0.0. */
    int        (*quote)(void *self, const hyq_request *req, hyq_cost *out);
} hyq_backend;

typedef struct {
    int32_t       converged;
    uint32_t      flags;        /* OR of all consumed replies */
    size_t        nvalues;
    const double *values;
    double        error;        /* algorithm's own residual / std error estimate */
    uint64_t      problem_size; /* caller's problem dimension */
    uint64_t      quantum_size; /* dimension handled by quantum circuits */
} hyq_report;

typedef struct hyq_alg {
    uint32_t abi;
    void    *self;
    int        (*next)(void *self, const hyq_request **out);
    int        (*feed)(void *self, const hyq_reply *rep);
    int        (*report)(void *self, hyq_report *out);
    const char *(*error)(void *self);
    void       (*destroy)(void *self);
} hyq_alg;

typedef struct {
    uint64_t max_circuits; /* 0 = unlimited */
    uint64_t max_shots;    /* 0 = unlimited */
    double   max_seconds;  /* 0.0 = unlimited */
} hyq_budget;

/* Main execution loop. Stops BEFORE issuing a request that would exceed budget. */
int hyq_run(hyq_alg *alg, hyq_backend *backend, const hyq_budget *budget, hyq_cost *total);

/* Zero-noise extrapolation models for hyq_zne_new.
   hyq_zne_new sorts folds ascending; HYQ_ZNE_EXP_ASYMPTOTIC requires nfolds == 3 with equally spaced folds. */
enum {
    HYQ_ZNE_LINEAR         = 1, /* ordinary linear fit over folds */
    HYQ_ZNE_RICHARDSON     = 2, /* polynomial Lagrange/Richardson extrapolation over nfolds */
    HYQ_ZNE_EXPONENTIAL    = 3, /* log-linear exponential decay mu(x) = +-exp(a - c*x) (twirled Paulis) */
    HYQ_ZNE_EXP_ASYMPTOTIC = 4  /* 3-point Prony/Aitken a + b*exp(-c*x) (shifted Hamiltonians; nfolds == 3, equal spacing) */
};

/* Core backend wrappers & reference statevector simulator */
hyq_backend *hyq_record_new(hyq_backend *inner, const char *log_path);
hyq_backend *hyq_replay_new(const char *log_path, hyq_backend *fallback_inner);
hyq_backend *hyq_zne_new(hyq_backend *inner, const int32_t *folds, size_t nfolds, int32_t extrap_kind);
hyq_backend *hyq_readout_fix_new(hyq_backend *inner, const double *ro_u, const double *ro_d, int32_t nqubits);
hyq_backend *hyq_ref_statevector_new(uint64_t seed);

#ifdef __cplusplus
}
#endif
#endif /* HYQ_CORE_H */
