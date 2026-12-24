# ABI Types (`core.h` & `device.h`)

Frozen C99 ABI version: `#define HYQ_ABI 3` ([core.h](../include/hyq/core.h)).
[core.h](../include/hyq/core.h) is the only header every library shares (plain C99, zero dependencies).
[device.h](../include/hyq/device.h) is included **only** by `compile`, `sim`, and QPU adapters; it is forbidden in `core`, `opt`, and `alg`.

LP64 struct sizes below are asserted at import time in [_abi.py](../py/hyq/_abi.py).

## 1. Status Codes (`core.h`)

`>= 0` indicates normal control flow; `< 0` indicates failure (call `obj->error(obj->self)` for text).

| Name | Value | Meaning |
|---|---:|---|
| `HYQ_DONE` | `0` | Normal completion (alias of `HYQ_OK`) |
| `HYQ_OK` | `0` | Success |
| `HYQ_NEED_DATA` | `1` | Algorithm/optimizer needs another batch evaluated |
| `HYQ_E_ARG` | `-1` | Invalid argument |
| `HYQ_E_UNSUPPORTED` | `-2` | Unsupported operation/feature |
| `HYQ_E_NUMERIC` | `-3` | Numerical failure |
| `HYQ_E_BACKEND` | `-4` | Backend/executor failure |
| `HYQ_E_BUDGET` | `-5` | Budget exceeded or would be exceeded |
| `HYQ_E_MEMORY` | `-6` | Memory allocation failure |
| `HYQ_E_CALIBRATION` | `-7` | Hardware calibration error (e.g. CP violation under `HYQ_CP_STRICT`) |

## 2. Logical Gates (`core.h`)

Hardware-free gates with symbolic affine angle parameters:

| Name | Value | Notes |
|---|---:|---|
| `HYQ_H` | `0` | Hadamard |
| `HYQ_X` | `1` | Pauli-X |
| `HYQ_Y` | `2` | Pauli-Y |
| `HYQ_Z` | `3` | Pauli-Z |
| `HYQ_S` | `4` | Phase gate |
| `HYQ_SDG` | `5` | Inverse phase gate |
| `HYQ_SX` | `6` | `sqrt(X) = 0.5 * [[1+i, 1-i], [1-i, 1+i]]` |
| `HYQ_RX` | `7` | `exp(-i a[0]/2 X)` |
| `HYQ_RY` | `8` | `exp(-i a[0]/2 Y)` |
| `HYQ_RZ` | `9` | `exp(-i a[0]/2 Z)` |
| `HYQ_PRX` | `10` | `RZ(a[1]) RX(a[0]) RZ(-a[1])` |
| `HYQ_U3` | `11` | `RZ(a[1]) RY(a[0]) RZ(a[2])` fused 1Q gate |
| `HYQ_CX` | `12` | `q[0]` control, `q[1]` target |
| `HYQ_CZ` | `13` | Controlled-Z |
| `HYQ_ECR` | `14` | IBM echoed cross-resonance on `(q[0], q[1])`: `(X_{q[0]} - Y_{q[0]} X_{q[1]}) / sqrt(2)` |
| `HYQ_SWAP` | `15` | Swap |
| `HYQ_RZZ` | `16` | `exp(-i a[0]/2 Z_{q[0]} Z_{q[1]})` |
| `HYQ_PAULI_ROT` | `17` | `exp(-i a[0]/2 P)`, `P` encoded by `(x, z)` bitmasks; lowered by `compile` |

## 3. Request Kinds & Reply Flags (`core.h`)

### Request Kinds (`hyq_item.kind`)

| Name | Value | Meaning |
|---|---:|---|
| `HYQ_AVERAGES` | `1` | Mean and variance of each observable |
| `HYQ_COUNTS` | `2` | Z-basis bitstring histogram (bit `q` = logical qubit `q`) |
| `HYQ_EXACT_STATE` | `3` | Simulator oracle only: `2 * 2^n` interleaved `re, im` doubles |
| `HYQ_QUBO` | `4` | Reserved for D-Wave / annealing adapters |
| `HYQ_ANALOG` | `5` | Reserved for neutral-atom / analog adapters (e.g. Pasqal) |

### Reply Flags (`hyq_result.flags`, `hyq_report.flags`)

| Name | Value | Meaning |
|---|---:|---|
| `HYQ_FLAG_EXACT` | `1u << 0` (`1`) | Exact state / direct `<H>`: unavailable on QPU |
| `HYQ_FLAG_NOISELESS` | `1u << 1` (`2`) | Simulated without device noise |
| `HYQ_FLAG_MITIGATED` | `1u << 2` (`4`) | ZNE or readout mitigation applied |
| `HYQ_FLAG_SYNTHETIC_SHOTS` | `1u << 3` (`8`) | Moments computed analytically + noise draw |
| `HYQ_FLAG_ZNE_FALLBACK` | `1u << 4` (`16`) | ZNE `EXPONENTIAL` / `EXP_ASYMPTOTIC` fell back to linear weights |

### ZNE Extrapolation Models (`core.h`)

| Name | Value | Model |
|---|---:|---|
| `HYQ_ZNE_LINEAR` | `1` | Ordinary linear fit over folds |
| `HYQ_ZNE_RICHARDSON` | `2` | Polynomial Lagrange/Richardson extrapolation over `nfolds` |
| `HYQ_ZNE_EXPONENTIAL` | `3` | Log-linear decay $\mu(x) = \pm \exp(a - c x)$ (twirled Paulis) |
| `HYQ_ZNE_EXP_ASYMPTOTIC` | `4` | 3-point Prony/Aitken $a + b \exp(-c x)$ (shifted Hamiltonians; requires `nfolds == 3`, equal spacing) |

## 4. Core Structs & Vtables (`core.h`)

| Struct | LP64 Bytes | Fields (`type name`) |
|---|---:|---|
| `hyq_angle` | `24` | `int32_t param` (`>= 0`: `theta[param]`, `< 0`: constant only); `int32_t reserved`; `double scale`; `double shift`. Effective angle = `(param >= 0 ? scale * theta[param] : 0.0) + shift`. |
| `hyq_op` | `104` | `int32_t gate`; `int32_t q[2]` (`< 0` or `>= nqubits` must return `HYQ_E_ARG`); `int32_t reserved`; `hyq_angle a[3]`; `uint64_t x`; `uint64_t z` (`HYQ_PAULI_ROT` bitmasks; bit `>= nqubits` must return `HYQ_E_ARG`). |
| `hyq_circuit` | `32` | `uint64_t id` (immutable & unique per alg object); `int32_t nqubits`; `int32_t nparams`; `size_t nops`; `const hyq_op *ops`. |
| `hyq_pauli` | `24` | `uint64_t x`; `uint64_t z` (bit `q >= nqubits` in `x \| z` must return `HYQ_E_ARG`); `double coeff`. |
| `hyq_observable` | `16` | `size_t nterms`; `const hyq_pauli *terms`. |
| `hyq_item` | `56` | `const hyq_circuit *circuit`; `const double *theta`; `const hyq_circuit *tail` (`NULL` = none); `int32_t kind`; `int32_t fold` (odd `>= 1`); `uint64_t shots` (`AVERAGES`: `0` => direct `<H>` with `HYQ_FLAG_EXACT`; `COUNTS`: must be `> 0`); `size_t nobs`; `const hyq_observable *obs`. |
| `hyq_request` | `24` | `uint64_t id`; `size_t nitems`; `const hyq_item *items`. |
| `hyq_cost` | `32` | `uint64_t circuits`; `uint64_t shots`; `uint64_t two_qubit_gates` (includes fold factor); `double seconds` (finite, `>= 0.0`). |
| `hyq_result` | `56` | `int32_t status` (check `>= 0` before dereferencing pointers); `uint32_t flags`; `const double *mean`; `const double *var`; `size_t nkeys`; `const uint64_t *keys` (ascending logical bitstrings); `const uint64_t *counts` (sum `== shots`); `const double *state` (`2 * 2^n` interleaved `re, im`). |
| `hyq_reply` | `56` | `uint64_t request_id`; `size_t nitems`; `const hyq_result *results`; `hyq_cost cost`. |
| `hyq_backend` | `48` | `uint32_t abi`; `void *self`; `int (*run)(void *self, const hyq_request *req, const hyq_reply **out)`; `const char *(*error)(void *self)`; `void (*destroy)(void *self)`; `int (*quote)(void *self, const hyq_request *req, hyq_cost *out)` (optional, may be `NULL`). |
| `hyq_report` | `48` | `int32_t converged`; `uint32_t flags` (OR of consumed replies); `size_t nvalues`; `const double *values`; `double error`; `uint64_t problem_size`; `uint64_t quantum_size`. |
| `hyq_alg` | `56` | `uint32_t abi`; `void *self`; `int (*next)(void *self, const hyq_request **out)`; `int (*feed)(void *self, const hyq_reply *rep)`; `int (*report)(void *self, hyq_report *out)`; `const char *(*error)(void *self)`; `void (*destroy)(void *self)`. |
| `hyq_budget` | `24` | `uint64_t max_circuits` (`0` = unlimited); `uint64_t max_shots` (`0` = unlimited); `double max_seconds` (`0.0` = unlimited). |

### Core Functions (`core.h`)

```c
int          hyq_run(hyq_alg *alg, hyq_backend *backend, const hyq_budget *budget, hyq_cost *total);
hyq_backend *hyq_record_new(hyq_backend *inner, const char *log_path);
hyq_backend *hyq_replay_new(const char *log_path, hyq_backend *fallback_inner);
hyq_backend *hyq_zne_new(hyq_backend *inner, const int32_t *folds, size_t nfolds, int32_t extrap_kind);
hyq_backend *hyq_readout_fix_new(hyq_backend *inner, const double *ro_u, const double *ro_d, int32_t nqubits);
hyq_backend *hyq_ref_statevector_new(uint64_t seed);
```

See [compiler-wrappers.md](compiler-wrappers.md) for wrapper semantics.

## 5. Device Calibration & Native Circuit (`device.h`)

Times are in microseconds (`us`), frequencies in `GHz`, temperature in Kelvin (`K`), and errors are average gate infidelities.

### Native Op Flags (`hyq_native.op_flags`)

| Name | Value | Meaning |
|---|---:|---|
| `HYQ_OP_FLAG_TWIRL_2Q` | `1u << 0` (`1`) | Pauli-twirled Clifford 2Q gate (diagonalizes 15-rate Pauli noise PTM) |
| `HYQ_OP_FLAG_DD_PULSE` | `1u << 1` (`2`) | Dynamical decoupling pulse sequence on QPU export |
| `HYQ_OP_FLAG_FOLDED` | `1u << 2` (`4`) | Part of a post-optimization ZNE gate fold |

### Structs (`device.h`)

| Struct | LP64 Bytes | Fields (`type name`) |
|---|---:|---|
| `hyq_hardware` | `224` | `char device_name[64]`; `char calibration_timestamp[32]` (ISO-8601 UTC); `int32_t nqubits`; `int32_t npairs`; `uint32_t native_mask` (bit `g` = gate `g`; bit `17` / `>= 18` forbidden); `int32_t virtual_rz` (`1` => `RZ` costs 0 duration/error); `double temperature_k` (`<= 0.0` => `T=0`, `p_e=0`); `const double *freq_ghz` (optional `[nqubits]`, `NULL` => `p_e=0`); `const double *T1` (`[nqubits]`, us); `const double *T2` (`[nqubits]`, us, `<= 2*T1`); `const double *T2star` (optional `[nqubits]`, `NULL` => `T2`); `const double *eps1` (`[nqubits]`); `const double *t1` (`[nqubits]`, us); `const double *ro_u` (`[nqubits]`, `P(1\|0)`); `const double *ro_d` (`[nqubits]`, `P(0\|1)`); `const int32_t *pairs` (`[2*npairs]` directed edges); `const double *eps2` (`[npairs]`); `const double *t2` (`[npairs]`, us); `const double *gst_ptm1` (optional `[nqubits*16]`); `const double *gst_ptm2` (optional `[npairs*256]`). |
| `hyq_native` | `112` | `int32_t nphysical`; `int32_t nlogical`; `int32_t nparams`; `int32_t nangles`; `size_t nops`; `const int32_t *gate` (never contains `HYQ_PAULI_ROT`); `const int32_t *q0`; `const int32_t *q1`; `const int32_t *ang_base` (`-1` = fixed; `PRX` uses 2, `U3` uses 3); `const uint32_t *op_flags`; `const double *idle_before` (`[nops*2]` us on `q0, q1`, `NULL` => 0); `const int32_t *ptr`; `const int32_t *idx`; `const double *coef`; `const double *off`; `const int32_t *layout` (`[nlogical]` physical qubit holding logical qubit at end). |

Affine angle formula in `hyq_native`:

$$\text{angle}[j] = \text{off}[j] + \sum_{k=\text{ptr}[j]}^{\text{ptr}[j+1]-1} \text{coef}[k]\,\theta[\text{idx}[k]]$$

### Callback Typedef (`device.h`)

```c
typedef int (*hyq_compile_fn)(
    void              *compiler_self,
    const hyq_circuit *body,
    const hyq_circuit *tail,
    int32_t            fold,
    uint64_t           twirl_instance,
    const hyq_native **out
);
```

- `twirl_instance == 0`: deterministic base/ensemble plan (identity Pauli twirl dressing; used when `pauli_twirl_2q == 0` or simulator `twirl_samples == 0`).
- `twirl_instance >= 1`: concrete keyed random Pauli-twirl realization `#twirl_instance` (used by `twirl_samples > 0` and QPU per-batch twirl refresh).
- Lifetime: `*out` is owned by `compiler_self` and remains valid and immutable until the next compile call or destroy on the same `compiler_self`.
