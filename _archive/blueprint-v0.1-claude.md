# Blueprint: a standalone C/C++ engine for hybrid quantum algorithms

Version 0.1, 2026-12-22. Working name and prefix: `hyq` (rename once, before phase 0 ends).

**For the agents building this.** You start in an empty folder and need no other project. Section 5 holds the shared contracts, section 6 the task for each library, section 8 who builds what and when. Measured or uncertain claims carry one of three labels:

- **[tested]** ran in our design experiments on Linux, with the numbers shown.
- **[seed]** comes from the engine in `seed/`, whose tests pass on Linux and on an Apple Silicon Mac.
- **[expected]** is a design judgement nobody has measured yet. Verify it before relying on it.

---

## 1. What we are building

An engine that takes a **problem**, a **hardware description** and a **budget**, and returns an **answer, an error estimate and a bill** (circuits, shots, time).

- All heavy work is C or C++: algorithms, compilation, simulation, optimisers.
- Python is a thin layer for configuration, plotting, and access to real QPUs and D-Wave, which are only reachable from Python.
- It targets NISQ-style algorithms on CPU, up to 14 qubits when noise is simulated.
- It is general. A linear system from hydraulics, a molecule and a kernel matrix are all just callers.

**Not in scope:** any application code, hooks inside other people's software, GPUs, analog (pulse-level) control, error correction, mid-circuit measurement.

## 2. Settled decisions

Do not reopen these. If one blocks you, write a proposal (section 9).

1. **Algorithms never call anything.** They ask for circuits to be run and are fed the results. No callback, no simulator, no Python inside an algorithm.
2. **No fork of Scaluq or Qulacs.** We write our own small kernels. Scaluq and Qulacs stay unmodified: Scaluq as an optional backend, both as referees in tests.
3. **Bitstrings are sampled, never modelled as additive noise.** Averages are computed from drawn samples too. A Gaussian shortcut for averages may exist, but it is opt-in and labelled in the result.
4. **One repository** with separately linkable libraries. Split it only after the generality test (section 8, phase 3) has passed.
5. **The generality test is VQLS and SKQD through the same unchanged `core.h`.** VQE is the small third case, because it is the only one of the three that uses averages.
6. **Only `compile` may see Qiskit or TKET.** Only `py` may see Python.
7. **Zero-noise extrapolation applies to averages only.** For sampling algorithms the error budget goes to suppression, mainly dynamical decoupling.

## 3. The libraries

| Library | Job | May include | Must not know about |
|---|---|---|---|
| `core` | shared types, the loop, wrappers, a small reference simulator | C standard library | everything else |
| `compile` | logical circuit to native circuit | `core.h`, `device.h`, Qiskit C, TKET C++ | algorithms, simulators |
| `sim` | noiseless and noisy simulation, sampling | `core.h`, `device.h` | algorithms, Qiskit, TKET |
| `opt` | classical optimisers in ask/tell form | `core.h` (status codes only) | circuits, qubits, shots |
| `alg` | VQE, VQLS, SKQD, then RT-QK, kernels, HHL | `core.h`, `opt.h` | simulators, hardware, Python |
| `py` | configs, plots, QPU and D-Wave adapters | all public headers | numerics |

```
include/hyq/   core.h  device.h  compile.h  sim.h  opt.h  alg.h
core/ compile/ sim/ opt/ alg/ py/        one library per folder, each with its own tests/
acceptance/                              the end-to-end tests of section 8
examples/                                callers: a linear system, a molecule
seed/                                    read-only reference code (section 10)
proposals/                               requests to change a contract
```

**Automatic boundary check in CI:** each library builds and passes its own tests with only the headers in the "may include" column. Application words (`epanet`, `wntr`, `pump`, `molecule`, `orbital`) appear nowhere outside `examples/` and `acceptance/`.

## 4. The loop

```c
while ((s = alg->next(alg->self, &request)) == HYQ_NEED_DATA) {
    backend->run(backend->self, request, &reply);
    alg->feed(alg->self, reply);
}
alg->report(alg->self, &answer);
```

`hyq_run` is this loop in C, plus error checks and the budget. With a simulator nothing leaves C. With a real QPU, Python runs the same loop, or supplies a backend whose `run` is a Python function. A caller that wants full control steps the loop itself.

**[tested]** VQE, VQLS and SKQD all ran through this interface in three ways: C loop with C simulator, Python loop with C simulator, Python loop with a backend written in Python on top of Qulacs. The first two agreed bit for bit.

**Wrappers** are backends that contain another backend. They live in `core` and compose freely:

| Wrapper | What it does |
|---|---|
| `record(inner, file)` | writes every reply to a log |
| `replay(file, inner)` | answers from the log, then continues on `inner` |
| `zne(inner, folds, model)` | multiplies items by fold, extrapolates the averages, sets `HYQ_FLAG_MITIGATED`; refuses `COUNTS` with folds above 1 |
| `readout_fix(inner, u, d)` | corrects averages for readout error and enlarges the variance to match |

**Checkpointing is replay.** Algorithms do not serialise their state. To resume, rebuild the algorithm from the same configuration and seed, and feed it the log. **[tested]** A VQLS run resumed after 4 logged replies matched the uninterrupted run exactly. This only works if algorithms are deterministic given their seed and replies, which is therefore a hard rule.

## 5. Contracts

### 5.1 Rules for every interface

- C99 headers, opaque handles, no exceptions or C++ types across a boundary. **[tested]** `core.h` and `device.h` compile without warnings under `-std=c99 -pedantic -Wall -Wextra`.
- Real numbers are `double`. Data passes in memory, never through files.
- No global or thread-local state. One object is used by one thread at a time; different objects are independent.
- The side that creates memory owns it. A request stays valid until `feed`, a reply until the next `run`.
- Every failure returns a negative status and a readable reason. **Never return success with a doubtful result.**
- Qubit `q` is bit `q` of every mask, index and bitstring (qubit 0 is the lowest bit). Bitstrings refer to logical qubits; the backend undoes any layout.
- `RX(t) = exp(-i t X / 2)`, likewise for RY, RZ and Pauli rotations. `PRX(t, f) = RZ(f) RX(t) RZ(-f)`.
- **Random numbers are keyed** by run seed, request id and item index. Results then do not depend on thread count, batch splitting or driver language, and no two evaluations share noise by accident.

### 5.2 `core.h` (tested; frozen at the end of phase 0)

```c
/* hyq/core.h - the only header that every library shares. Plain C99, no dependencies. */
#ifndef HYQ_CORE_H
#define HYQ_CORE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define HYQ_ABI 1

/* >= 0: fine.  < 0: error, and the object's error() returns the reason as text. */
enum { HYQ_DONE = 0, HYQ_NEED_DATA = 1, HYQ_OK = 0,
       HYQ_E_ARG = -1, HYQ_E_UNSUPPORTED = -2, HYQ_E_NUMERIC = -3,
       HYQ_E_BACKEND = -4, HYQ_E_BUDGET = -5, HYQ_E_MEMORY = -6 };

/* ---- circuits: logical, hardware-free, parameters stay symbolic ---- */

enum { HYQ_H, HYQ_X, HYQ_Y, HYQ_Z, HYQ_S, HYQ_SDG, HYQ_SX,          /* fixed, one qubit   */
       HYQ_RX, HYQ_RY, HYQ_RZ, HYQ_PRX,                              /* angles a[0], a[1]  */
       HYQ_CX, HYQ_CZ, HYQ_SWAP,                                     /* fixed, two qubits  */
       HYQ_PAULI_ROT };                                              /* exp(-i a[0]/2 P), P from x and z */

typedef struct { int32_t param; int32_t reserved; double scale, shift; } hyq_angle;
                                       /* scale * theta[param] + shift; param < 0: shift only */
typedef struct {
    int32_t gate, q[2], reserved;      /* CX: q[0] controls */
    hyq_angle a[2];
    uint64_t x, z;                     /* PAULI_ROT only: bit q of x / z set = X / Z on qubit q, both = Y */
} hyq_op;

typedef struct {                       /* immutable once shared; backends compile it once and cache by id */
    uint64_t id;                       /* unique within one algorithm object, never reused */
    int32_t nqubits, nparams;
    size_t nops; const hyq_op *ops;
} hyq_circuit;

typedef struct { uint64_t x, z; double coeff; } hyq_pauli;           /* Hermitian Pauli string */
typedef struct { size_t nterms; const hyq_pauli *terms; } hyq_observable;

/* ---- request: a batch of circuits to run ---- */

enum { HYQ_AVERAGES = 1,               /* mean and variance of each observable                  */
       HYQ_COUNTS = 2,                 /* measured bitstrings, all qubits in Z                  */
       HYQ_EXACT_STATE = 3,            /* amplitudes; simulators only, always flagged as oracle */
       HYQ_QUBO = 4 };                 /* reserved */

typedef struct {
    const hyq_circuit *circuit; const double *theta;
    const hyq_circuit *tail;           /* parameter-free, appended before measuring; NULL = none. Items that share
                                          circuit and theta are adjacent, so a simulator evolves them once */
    int32_t kind, fold;                /* fold: odd, 1 = as is; 3, 5, .. = amplified noise */
    uint64_t shots;                    /* AVERAGES: 0 = exact. COUNTS: must be > 0 */
    size_t nobs; const hyq_observable *obs;
} hyq_item;

typedef struct { uint64_t id; size_t nitems; const hyq_item *items; } hyq_request;

/* ---- reply: same order as the items ---- */

typedef struct { uint64_t circuits, shots, two_qubit_gates; double seconds; } hyq_cost;

enum { HYQ_FLAG_EXACT = 1,             /* no sampling error: not available on hardware */
       HYQ_FLAG_NOISELESS = 2, HYQ_FLAG_MITIGATED = 4 };

typedef struct {
    int32_t status; uint32_t flags;
    const double *mean, *var;                       /* AVERAGES: nobs values each */
    size_t nkeys; const uint64_t *keys, *counts;    /* COUNTS: distinct bitstrings, ascending; bit q = logical qubit q */
    const double *state;                            /* EXACT_STATE: 2 * 2^n doubles, re and im interleaved */
} hyq_result;

typedef struct { uint64_t request_id; size_t nitems; const hyq_result *results; hyq_cost cost; } hyq_reply;

/* ---- the two roles. Whoever fills these tables can be C, C++ or Python ---- */

typedef struct hyq_backend {
    uint32_t abi; void *self;
    int (*run)(void *self, const hyq_request *, const hyq_reply **);  /* reply is valid until the next run or destroy */
    const char *(*error)(void *self);
    void (*destroy)(void *self);
} hyq_backend;

typedef struct {
    int32_t converged; uint32_t flags;              /* flags of all replies used, OR-ed: EXACT here = not a hardware result */
    size_t nvalues; const double *values;           /* meaning is documented per algorithm */
    double error;                                   /* the algorithm's own estimate: residual, standard error, .. */
    uint64_t problem_size, quantum_size;            /* what was asked, and what the circuits actually handled */
} hyq_report;

typedef struct hyq_alg {
    uint32_t abi; void *self;
    int (*next)(void *self, const hyq_request **);  /* NEED_DATA, DONE or error; request is valid until feed */
    int (*feed)(void *self, const hyq_reply *);
    int (*report)(void *self, hyq_report *);        /* best answer so far; valid until the next feed or destroy */
    const char *(*error)(void *self);
    void (*destroy)(void *self);
} hyq_alg;

typedef struct { uint64_t max_circuits, max_shots; double max_seconds; } hyq_budget;   /* 0 = no limit */

/* The loop, in C. Refuses a request that would exceed the budget before running it. */
int hyq_run(hyq_alg *, hyq_backend *, const hyq_budget *, hyq_cost *total);

#ifdef __cplusplus
}
#endif
#endif
```

What the prototype taught us:

- **`tail`** exists because algorithms often measure one state in many bases. It cut a VQLS run from 1,360 state evolutions to 170 **[tested]**. On hardware a backend simply appends the tail.
- **`PAULI_ROT`** keeps time evolution as Pauli rotations until `compile` sees it, which leaves the compiler room to optimise.
- **`error` in the report** must say what it covers. In the VQE test the statistical error was 0.045 while the energy was 0.31 above the exact value, because the optimiser and ansatz fell short.

### 5.3 `device.h` (compiles; field set proven in the seed engine)

```c
/* hyq/device.h - hardware table and native circuits. For compile, sim and QPU adapters; alg and opt never include it. */
#ifndef HYQ_DEVICE_H
#define HYQ_DEVICE_H
#include "core.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Times in microseconds. Errors are average gate infidelities, as calibration reports give them. */
typedef struct {
    int32_t nqubits, npairs;
    uint32_t native;                       /* bit g set = gate g of core.h is native, e.g. 1u << HYQ_PRX | 1u << HYQ_CZ */
    int32_t virtual_rz;                    /* 1: RZ costs no time and has no error */
    const double *T1, *T2, *T2star;        /* T2 = echo, T2star = free */
    const double *eps1, *t1;               /* one-qubit gate error and duration */
    const double *ro_u, *ro_d;             /* P(read 1 | prepared 0), P(read 0 | prepared 1) */
    const int32_t *pairs;                  /* 2 * npairs coupled qubits */
    const double *eps2, *t2;               /* two-qubit gate error and duration, per pair */
} hyq_hardware;

/* Compiled circuit. Angles stay affine in the parameters: angle j = off[j] + sum over k in ptr[j] .. ptr[j+1]-1 of
   coef[k] * theta[idx[k]]. ang[i] is the first angle of gate i (PRX uses ang[i] and ang[i] + 1), -1 = none. */
typedef struct {
    int32_t nphysical, nlogical, nparams, nangles; size_t nops;
    const int32_t *gate, *q0, *q1, *ang;
    const int32_t *ptr, *idx; const double *coef, *off;
    const int32_t *layout;                 /* layout[logical] = physical, where each qubit is at the END of the circuit */
} hyq_native;

typedef int (*hyq_compile_fn)(void *self, const hyq_circuit *body, const hyq_circuit *tail, const hyq_native **out);

#ifdef __cplusplus
}
#endif
#endif
```

### 5.4 `opt.h` (draft; freeze in phase 0)

```c
/* Optimisers never see a function, only points and values. */
typedef struct hyq_opt {
    uint32_t abi; void *self;
    int (*ask)(void *self, size_t *npoints, const double **points);       /* NEED_DATA, DONE or error; row-major */
    int (*tell)(void *self, const double *values, const double *variances); /* one per point; variances may be NULL */
    int (*best)(void *self, double *x, double *value);
    const char *(*error)(void *self);
    void (*destroy)(void *self);
} hyq_opt;

/* One damped Gauss-Newton step for m residuals and n parameters, J row-major m * n. For algorithms that know their Jacobian. */
int hyq_gauss_newton_step(size_t m, size_t n, const double *J, const double *residual, double damping, double *step);
```

### 5.5 `alg.h`, `sim.h`, `compile.h`

These hold constructors only; behaviour comes from the tables above. Shapes to follow:

```c
hyq_alg *hyq_vqe_new (const hyq_circuit *ansatz, const hyq_observable *H, hyq_opt *opt, const hyq_vqe_options *);
hyq_alg *hyq_vqls_new(const hyq_csr *A, const double *b, const hyq_vqls_options *);
hyq_alg *hyq_skqd_new(const hyq_observable *H, const hyq_circuit *reference, const hyq_skqd_options *);

hyq_backend *hyq_statevector_new(uint64_t seed);
hyq_backend *hyq_noisy_new(const hyq_hardware *, const hyq_noise_options *, hyq_compile_fn, void *compiler, uint64_t seed);
```

`sim` receives the compiler as a function pointer, so the two libraries never link to each other. Every options struct starts with its own size and has a function that fills in the defaults.

## 6. Library specifications

### 6.1 `core`

Build the headers, `hyq_run`, the four wrappers, and a **reference simulator**: plain loops, no threads, no optimisation, about 150 lines. It is the backend `alg` develops against, and a referee for `sim`.

**Accept when:** the budget stops a run *before* the request that would exceed it; a reply with the wrong id is refused; `record` then `replay` reproduces a run exactly; the same run from C and from Python `ctypes` is bitwise equal.

### 6.2 `compile`

Logical circuit in, `hyq_native` out. Compile a circuit once, cache it by id, and rebind angles afterwards.

- **Main route: Qiskit's C API, pinned to 2.6.3.** **[seed]** Symbolic angles survive its transpiler as affine expressions, so rebinding is arithmetic. There is no bind function in C, so we keep the expressions ourselves.
- **Second route: TKET through its C++ library.** Its C API covers only part of TKET and carries no stability promise.
- Qiskit announces a stable C interface for 2.7. Until then, no Qiskit type may leave this library.
- **Ours, because the Qiskit C API lacks it:** scheduling, dynamical decoupling, Pauli twirling and gate folding.
- Folding happens on native gates, after all optimisation, or the optimiser cancels it. Fold one-qubit gates as well as two-qubit gates.
- Also export native circuits in a form QPU adapters can submit.

**Accept when:** compiled and rebound circuits match the uncompiled ones to 1e-10 on random circuits, at every optimisation level, including circuits whose layout changes (the seed reaches 3e-15).

**Open risk:** the seed loads Qiskit's library from inside a Python process. Running it in a pure C program is unproven. Test this first.

### 6.3 `sim`

**Noiseless:** a state-vector simulator from plain C loops. For small circuits, parallelise across items, not inside one circuit. **[tested]** on one cloud Intel core, with RX, RZ and CZ gates, no fusion, times in milliseconds:

| Qubits (gates) | Plain C | Qulacs 0.6.14 | Scaluq 0.2.0 |
|---|---|---|---|
| 8 (230) | 0.11 | 0.13 | 0.17 |
| 10 (290) | 0.30 | 0.46 | 0.43 |
| 14 (410) | 5.8 | 9.0 | 6.6 |
| 20 (590) | 596 | 881 | 801 |

With two threads, Scaluq was faster at 14 qubits (4.0 against 5.6 ms, where the plain C still used one thread). Speed comes from the next layer: gate fusion, shared prefixes and batching.

**Noisy:** evolve the density matrix in the Pauli basis, `r_P = Tr(P rho)`. That is 4^n real numbers, 2.1 GB at 14 qubits. All of the following is **[seed]**.

- *One-qubit noise* is depolarizing with factor `L`, then thermal relaxation over the gate time `t`. In the basis (I, X, Y, Z) its matrix is diagonal, `(1, L*e2, L*e2, L*e1)`, plus one entry `1 - e1` from I to Z, with `e1 = exp(-t/T1)` and `e2 = exp(-t/T2)`.
- *Matching the measured gate error* `eps` (average infidelity), with `s = e1 + 2*e2` per qubit:
  - one qubit: `L = 3*(1 - 2*eps) / s`
  - two qubits, correlated depolarizing: `L = 5*(3 - 4*eps) / ((1 + s_a)*(1 + s_b) - 1)`
  - `L > 1` means the reported error is below what T1 and T2 alone cause. Refuse the calibration and name the qubit; clip only on request.
- *Twirling* keeps only the diagonal of the two-qubit noise matrix. Times a Clifford gate this has one nonzero per row, and folding just multiplies such matrices. **Folded and unfolded circuits then cost the same.**
- *Fusion:* merge everything between two-qubit gates, once per circuit and fold, before any parameters arrive.
- *Idling* uses T2* without decoupling. With decoupling it uses T2 plus the errors of two extra pulses.
- *Readout* scales each measured Pauli factor by `1 - u - d` and adds a shift of `d - u`.
- *Sampling:* the outcome probabilities are a Walsh-Hadamard transform of the I/Z entries. Apply readout error, then draw bitstrings.

Seed timings per evaluation on two cloud cores: 8 qubits 0.8 ms, 10 qubits 18 ms, 12 qubits 0.47 s, 14 qubits 9.3 s.

**To add beyond the seed:** two-qubit gates other than CZ and CX (trapped ions need `exp(-i t ZZ / 2)`), a finite number of twirl samples, and the request/reply interface.

**Accept when:** noiseless states match Qulacs and Scaluq to 1e-10; noisy density matrices match Qiskit Aer to 1e-9 on the same model; folded, twirled and idling circuits match a gate-by-gate reference to 1e-10; sampled frequencies pass a chi-squared test against exact probabilities; and it is no slower than the seed on the same machine.

### 6.4 `opt`

SPSA, CMA-ES and COBYLA in ask/tell form, batched where the method allows it, plus one helper for damped Gauss-Newton steps. Deliver SPSA first, because VQE waits for it.

- **COBYLA:** most libraries insist on calling your function. OptimPack (C, MIT) offers it in ask/tell form as `cobyla_iterate` **[expected: not yet run by us]**. It descends from the old Fortran code, whose known bugs were fixed in PRIMA, so test it against PRIMA and prefer PRIMA's algorithm where they differ.
- **CMA-ES and SPSA:** write them; both are short and naturally ask/tell.
- **Gauss-Newton helper:** the algorithm supplies the Jacobian, because circuits give exact derivatives. On ill-conditioned systems, updating one angle at a time crawled where gradient methods kept improving **[tested]**.

**Accept when:** each method reaches the reference optimum on standard test functions (Python `cma`, SciPy, PRIMA as referees), with and without added noise, and gives identical results for identical seeds.

### 6.5 `alg`

**VQE.** Averages of a Pauli sum plus any `hyq_opt`. The smallest algorithm; build it first to exercise the interface.

**VQLS**, for `A x = b` with any real square `A`. Complex systems come later.
- *Neither `A` nor `b` enters a circuit.* For a real trial state, 2^n measurement settings give the full real density matrix `R`. Then `cost = 1 - (b' A R A' b) / Tr(A R A')`, the squared relative residual at the best scale.
- *Settings:* setting 0 measures in Z. Setting `m` applies CX from the lowest set bit `f` of `m` to its other set bits, then H on `f`. For `i` with bit `f` clear, `R[i, i^m] = (p(i) - p(i | 1<<f)) / 2`. Use `tail` for these.
- *Purify:* take the leading eigenvector of `R` as the measured state. This removes most incoherent noise.
- *Train with the Gauss-Newton helper on measured states:* `dv/dt = (v(t + pi/2) - v(t)/sqrt(2)) / sqrt(2)`, after fixing the sign so the two states overlap positively.
- *Ansatz:* RY on every qubit, then CZ on **one bond at a time**, alternating, each followed by RY on both its qubits. Minimum 3 CZ on 3 qubits and 7 on 4; use 4 and 9.
- *Refine:* solve again for the remaining residual and add the result with the best step length, so a poor answer never makes things worse.
- *Padding* to 2^n must use a value inside the spectrum, `norm_F(A) / sqrt(N)`, or it worsens conditioning. Return zeros for `b = 0`.
- *Limits:* 2^n settings are fine while the full solution is wanted anyway. In the seed runs (0.57% CZ error, 2,000 shots) all 294 systems with condition number below 300 converged, and 4 of 6 above it stalled.
- Any classical reduction of the system is a separate, optional stage, off by default, and shows up as `quantum_size < problem_size`.

**SKQD**, for the lowest eigenvalue of a Pauli-sum Hamiltonian.
- Run `reference`, then Trotterised evolution for 1 to K-1 steps. Request `COUNTS` for all K circuits at once.
- Keep strings that satisfy the caller's symmetry rules, given as (mask, number of ones) pairs. `alg` never learns what they mean.
- Build the Hamiltonian in the span of the distinct strings, and find the lowest eigenvalue with a sparse Lanczos solver.
- If no string survives, return an error.

**Next, in this order:** quantum kernels, real-time Krylov for linear systems, HHL. Keep zero-noise extrapolation off by default for Krylov: it lost in 9 of 12 toy settings **[tested]**. Treat HHL as a noiseless reference **[expected]**: its circuits are too deep for noisy hardware.

### 6.6 `py`

- Reads `config` and `hardware_config`, fills C structs, starts runs, plots reports.
- Each setting lives in exactly one place. Unknown keys are errors.
- QPU adapters implement `hyq_backend` in Python. Batch submission, queueing and retries stay in the adapter.
- D-Wave uses the reserved `HYQ_QUBO` request later, through the same loop.
- Credentials are never written to logs, pickles or config files.

**Accept when:** no numerical loop exists in Python, and a fake "slow QPU" adapter that fails, times out and resumes gives the same answer as an uninterrupted run.

## 7. Honesty rules

These are features of the product.

1. **Label every shortcut.** Anything that uses exact states or exact averages sets `HYQ_FLAG_EXACT`, and it travels into the report.
2. **Ship controls with each algorithm**, using the same circuits and budget:
   - VQE and VQLS: random parameters, no training.
   - SKQD: the same number of random strings that obey the same symmetry rules, plus the reference.
   - All: noiseless run and exact classical answer.
3. **Report who did the work:** `problem_size` against `quantum_size`.
4. **State the full cost**, including circuits spent on training and mitigation.
5. **Never tune on the answer:** no starting points, ranges or signs taken from the known solution.

## 8. Order of work

| Phase | Agents | Output | Gate |
|---|---|---|---|
| 0 | 1 | `core`, all headers, boundary check in CI | section 6.1; a second agent reviews the headers before the freeze |
| 1 | 3 in parallel | `sim`, `compile`, `opt` | each library's own acceptance list |
| 2 | 2 in parallel | `alg`: VQE and VQLS, then SKQD, against the reference simulator | table below |
| 3 | 1 | `py`, full stack, **generality test** | table below on the full stack, `core.h` unchanged since phase 0 |
| 4 | open | kernels, Krylov, HHL, QUBO, first real QPU adapter | new proposals |

Phase 2 may start as soon as phase 0 ends and `opt` has delivered SPSA and the Gauss-Newton helper.

**Acceptance numbers** (prototype results, noiseless unless stated, 10 seeds each; H4 is a 1.0 Å chain, LiH at 1.595 Å, both STO-3G, Jordan-Wigner):

| Test | Prototype result | Pass if |
|---|---|---|
| VQLS, random non-symmetric 8x8, condition number 2 to 32, 20,000 shots, no refinement (40 matrices, one seed each) | worst residual 0.028 | residual at most 0.05 on all 40 |
| VQLS, same, with refinement | not run | residual at most 1e-6 |
| SKQD, H4, 8 qubits, exact -2.166387 Ha; K = 5, step 0.5, one Trotter step each, 10,000 shots per circuit | median 0.00, worst 0.01 mHa | at most 0.1 mHa |
| Same with 2% bit flips at readout | worst 0.03 mHa | at most 0.2 mHa |
| SKQD, LiH, 12 qubits, exact -7.882402 Ha, same settings | median 0.50, worst 0.61 mHa | at most 1 mHa |
| Control for LiH: 16 random strings including the reference | median 20.4 mHa | SKQD at least 10 times better |
| C loop against Python loop, all three algorithms | bitwise equal | bitwise equal |

Then repeat VQLS and SKQD with the noisy simulator and a realistic hardware table, and **record** the results. Do not set thresholds for noisy runs before they have been measured.

## 9. Working rules for agents

- **Own one library.** Read other folders' headers, not their sources. Never edit another agent's folder.
- **Contracts are read-only after phase 0.** To change one, write `proposals/NNN-title.md`: the problem, a failing example, the smallest change, who is affected. Nobody builds on it before the project owner approves.
- **Done means** the acceptance list passes on Linux and macOS (arm64) from a clean checkout, with no warnings, and address and undefined-behaviour sanitizers clean.
- **Referees are independent.** Never test code against itself or against numbers it produced.
- **Report numbers, not adjectives,** and say what you did not test.
- When a result looks too good, or noise appears to help, run the control before believing it.
- Keep it small. No feature without a caller, no abstraction without two users.
- Check the licence of each third-party file you vendor, not only that of its repository, and keep its notice.

## 10. Traps we already hit

| Trap | Consequence |
|---|---|
| RY layers with full CZ layers on a 3-qubit line | a hidden symmetry (`Y0 Y2` is conserved) makes most states unreachable at any depth; test ansatz reachability on random states |
| Combining old answers to speed up a linear solve | even *random* circuits then solved it, so the classical part was doing the work; run the control first |
| Qulacs `RX`, `RY`, `RZ` rotate the opposite way | silent sign errors |
| Qulacs and Scaluq define depolarizing probability as 3p/4 of Qiskit's parameter (Qulacs two-qubit: 15p/16) | wrong noise strength |
| Qulacs 0.6.14's circuit optimiser on circuits with noise gates | corrupts the circuit |
| Two Qiskit C symbols with the same name | they are different parameters; create one object per parameter |
| Passing matrices as rounded text or `float` | broke a classical solver that worked in `double` |
| One fixed random seed for every evaluation | noise becomes a smooth function that an optimiser exploits; impossible on hardware |
| CMake 4 with old third-party `cmake_minimum_required` | configure fails; set `CMAKE_POLICY_VERSION_MINIMUM=3.5` |

**Seed files**, read-only, to be reused or replaced: `noisy_core.cpp`, `noisy_core.py`, `pauli_engine.cpp`, `pauli_engine.py`, `composed_noise.py`, `qiskit_frontend.c`, `test_noisy_core.py`. `qls.cpp`, `qls.py` and `test_qls.py` show a working VQLS, but they assume symmetric positive definite matrices and mix in classical elimination, so use them for ideas only.

**Versions used so far:** Qiskit 2.6.3, Qiskit Aer 0.18.4, Qulacs 0.6.14, Scaluq 0.2.0, pytket 2.18.6. C++17, OpenMP.

## 11. Open points

| Point | Default until decided |
|---|---|
| Final name and licence | `hyq`; licence to be chosen by the project owner before any release |
| Qiskit C without a Python process | test in phase 1; fallback: compile through Python once, then run in C |
| More than 14 noisy qubits | not planned; Pauli trajectories on state vectors would be the route |
| Solutions too large to read out in full | not planned; needs a term-by-term VQLS cost |
| First QPU | one with PRX and CZ gates, since the seed engine already models them |
