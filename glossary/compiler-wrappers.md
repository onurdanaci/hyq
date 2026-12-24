# Compiler & Core Wrappers (`compile.h` & `core.h`)

Sources: [compile.h](../include/hyq/compile.h), [core.h](../include/hyq/core.h), [device.h](../include/hyq/device.h). Companion chapters: [wiki/02 — Compilation & Routing](../wiki/02-compilation-and-routing.md) · [wiki/05 — Error Mitigation (ZNE, DD, Twirl, RO)](../wiki/05-error-mitigation-zne-dd-twirl-ro.md).

## 1. Mandatory 6-Step Pass Order

Both [compile.h](../include/hyq/compile.h) and [device.h](../include/hyq/device.h) enforce the exact pass ordering below so the transpiler cannot cancel folded gates:

```mermaid
flowchart LR
    P1["1. Optimize & Noise-Aware Route"] --> P2["2. Fold"]
    P2 --> P3["3. Twirl"]
    P3 --> P4["4. Merge 1Q Gates Only"]
    P4 --> P5["5. Schedule"]
    P5 --> P6["6. DD"]
```

- `compile` **must** lower `HYQ_PAULI_ROT`; it never appears in `hyq_native.gate`.
- `seed` in `hyq_compile_options` seeds Pass 1 routing (keyed on `seed`, `body->id`, `tail_id` only) and Pass 3 finite Pauli twirling (keyed with `fold`, `twirl_instance`, `gate_idx`).

## 2. Compiler Enums & Options (`compile.h`)

### `backend_kind`

| Name | Value |
|---|---:|
| `HYQ_COMPILER_QISKIT_C` | `1` |
| `HYQ_COMPILER_TKET_CPP` | `2` |

### `dd_kind`

| Name | Value |
|---|---:|
| `HYQ_DD_NONE` | `0` |
| `HYQ_DD_CPMG` | `1` |
| `HYQ_DD_XY4` | `2` |

### `hyq_compile_options` (LP64: `48` bytes)

| Field | Type | Default (`hyq_compile_options_init`) & Notes |
|---|---|---|
| `struct_size` | `size_t` | Initialized by `hyq_compile_options_init` |
| `backend_kind` | `int32_t` | `HYQ_COMPILER_QISKIT_C` (`1`) |
| `opt_level` | `int32_t` | `1` (`0..3` algebraic gate cancellation/fusion & routing effort) |
| `noise_aware` | `int32_t` | `1` => weight placement/routing by calibration `eps2`, `T1`/`T2`, readout |
| `fold_one_qubit` | `int32_t` | `1` => fold both 1Q and 2Q native gates; `0` => 2Q only |
| `pauli_twirl_2q` | `int32_t` | `0`; `1` => decompose non-Clifford 2Q (e.g. `RZZ`) to Clifford+1Q & tag `HYQ_OP_FLAG_TWIRL_2Q` |
| `dd_kind` | `int32_t` | `HYQ_DD_NONE` (`0`); `HYQ_DD_*` on scheduled idle windows `>= dd_min_idle_us` |
| `dd_min_idle_us` | `double` | `0.0`: minimum idle window duration (us) for DD insertion |
| `seed` | `uint64_t` | `0`: RNG seed for Pass 1 routing and Pass 3 finite Pauli twirling |

## 3. Compiler API (`compile.h`)

```c
typedef struct hyq_compiler hyq_compiler;

void          hyq_compile_options_init(hyq_compile_options *opts);
hyq_compiler *hyq_compiler_new(const hyq_hardware *hw, const hyq_compile_options *opts);
int           hyq_compiler_run(void *compiler_self, const hyq_circuit *body, const hyq_circuit *tail,
                               int32_t fold, uint64_t twirl_instance, const hyq_native **out);
int           hyq_compiler_export_qasm3(const hyq_compiler *comp, const hyq_native *nat,
                                        const double *theta, char *buf, size_t buf_cap, size_t *written);
const char   *hyq_compiler_error(const hyq_compiler *comp);
void          hyq_compiler_destroy(hyq_compiler *comp);
```

Note: `hyq_compiler_run` matches the `hyq_compile_fn` signature in [device.h](../include/hyq/device.h) and can be passed directly to `hyq_sim_noisy_new`.

## 4. Core Execution Loop & Backend Wrappers (`core.h`)

### `hyq_run`

```c
int hyq_run(hyq_alg *alg, hyq_backend *backend, const hyq_budget *budget, hyq_cost *total);
```

Main execution loop driving `alg->next` -> (optional `backend->quote` + budget check) -> `backend->run` -> reply/cost validation -> `alg->feed`. Stops **before** issuing a request that would exceed `budget`. If `backend->quote` is `NULL`, default quote is `circuits = req->nitems`, overflow-checked `shots = sum(items[i].shots)`, `seconds = 0.0`.

### Core Backend Wrappers

| Constructor | Role | Key Notes from Headers / Python Bindings |
|---|---|---|
| `hyq_record_new(inner, log_path)` | Logging wrapper | Borrows `inner`; opens `log_path` with `"w"` (truncates existing file) and flushes every completed request ([backends.py](../py/hyq/backends.py)). |
| `hyq_replay_new(log_path, fallback_inner)` | Replay / resume wrapper | Serves logged requests from `log_path`; unmatched requests go to `fallback_inner` (may be `NULL`). Resume pattern: `Record(Replay(log, fallback=live), log + ".part")` then `promote_log`. |
| `hyq_zne_new(inner, folds, nfolds, extrap_kind)` | Zero-noise extrapolation | Borrows `inner`; sorts `folds` ascending; `extrap_kind` is `HYQ_ZNE_LINEAR` (`1`), `HYQ_ZNE_RICHARDSON` (`2`), `HYQ_ZNE_EXPONENTIAL` (`3`), or `HYQ_ZNE_EXP_ASYMPTOTIC` (`4`, requires `nfolds == 3` with equal spacing). Refuses non-`HYQ_AVERAGES` items with `HYQ_E_UNSUPPORTED` whenever any `fold > 1`. Sets `HYQ_FLAG_MITIGATED`; may set `HYQ_FLAG_ZNE_FALLBACK` when exponential models fall back to linear weights. |
| `hyq_readout_fix_new(inner, ro_u, ro_d, nqubits)` | Readout error mitigation | Borrows `inner`; arrays `ro_u` (`P(1\|0)`) and `ro_d` (`P(0\|1)`) have length `nqubits`. Mitigates `HYQ_AVERAGES` only; `HYQ_COUNTS` and `HYQ_EXACT_STATE` pass through unmitigated (Trap #42). When used with a compiled non-identity layout, pass physical rates ordered by logical qubit (`ro_u[layout[l]]`, `ro_d[layout[l]]`) as verified in [run_acceptance.py](../acceptance/run_acceptance.py). Sets `HYQ_FLAG_MITIGATED`. |
| `hyq_ref_statevector_new(seed)` | Pure-C99 reference simulator | Built into `core`; pure-C99 single-thread reference statevector backend supporting `1..16` qubits (`HYQ_REF_MAX_QUBITS = 16`) and up to `2^30` shots per item (`HYQ_REF_MAX_SHOTS = 2^30`; supports `EXACT_STATE`, `AVERAGES`, `COUNTS`). |

```python
from hyq import Record, Replay, promote_log, run
with Replay(log, fallback=live) as rep, Record(rep, log + ".part") as rec: run(alg, rec)
promote_log(log + ".part", log)  # atomic os.replace only if .part is strictly larger
```
