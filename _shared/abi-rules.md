# ABI and C99 Interface Rules

Mandatory invariants for every library boundary (`core`, `compile`, `sim`, `opt`, `alg`, `py`).

## 1. Pure C99 Boundary
- Every public header in `include/hyq/*.h` must compile cleanly without warnings under `-std=c99 -pedantic -Wall -Wextra -Werror`.
- Opaque handles (`void *self` or forward-declared `struct`) cross boundaries. No C++ classes, templates, `std::vector`, or C++ exceptions may ever cross a public function signature. Catch all C++ exceptions inside `compile` (TKET) and `sim` (Qulacs) and convert them to negative `HYQ_E_*` status codes.
- All floating-point values across public boundaries are `double` (IEEE-754 binary64). Never pass matrices as rounded text or `float`.

## 2. Memory Ownership & Lifetimes
- **Creator owns memory.** Whoever allocates a buffer frees it.
- In `hyq_alg`: a `hyq_request *` emitted by `next()` stays valid and immutable until the subsequent `feed()` or `destroy()`. A `hyq_report` populated by `report()` stays valid until the next `feed()` or `destroy()`.
- In `hyq_backend`: a `hyq_reply *` emitted by `run()` stays valid until the next `run()` or `destroy()` on that backend object.
- In `hyq_compile_fn`: a `hyq_native *` emitted via `*out` stays valid and immutable until the next compile call or `destroy()` on the same `compiler_self` instance.
- Options structs (e.g., `hyq_spsa_options`, `hyq_sim_options`) begin with `size_t struct_size` for ABI forward-compatibility and provide an `*_init()` helper setting defaults.

## 3. Concurrency & Statelessness
- Zero mutable global or `thread_local` state affecting outputs.
- One instance (`hyq_alg`, `hyq_backend`, `hyq_compiler`, `hyq_opt`) is used by one caller thread at a time; distinct instances are 100% independent and safe to run concurrently across OpenMP threads.

## 4. Bit, Gate & Angle Conventions
- Logical qubit `q` corresponds to bit `q` (`1ULL << q`) in every bitmask, statevector index, Pauli mask `(x, z)`, and sampled bitstring key (`q = 0` is LSB).
- Sampled `keys` in `HYQ_COUNTS` always refer to **logical** qubits sorted ascending; backends/compilers must invert any physical layout permutation before returning counts.
- Rotation sign convention:
  - $R_X(\theta) = \exp(-i \theta X / 2)$, $R_Y(\theta) = \exp(-i \theta Y / 2)$, $R_Z(\theta) = \exp(-i \theta Z / 2)$
  - $\text{PRX}(\theta, \phi) = R_Z(\phi) R_X(\theta) R_Z(-\phi)$
  - $U_3(\theta, \phi, \lambda) = R_Z(\phi) R_Y(\theta) R_Z(\lambda)$ (up to global phase)
  - $\text{ECR}(q_0, q_1) = (X_{q_0} - Y_{q_0} X_{q_1}) / \sqrt{2}$ (= Qiskit `ECRGate(q0, q1)`)
  - $R_{ZZ}(\theta) = \exp(-i \theta (Z \otimes Z) / 2)$, $\text{PAULI\_ROT}(\theta; P) = \exp(-i \theta P / 2)$
- Range invariant: any `hyq_op`, `hyq_pauli`, or readout term referencing a qubit index or `(x | z)` bit `>= nqubits` MUST return `HYQ_E_ARG` (never silently masked).

## 5. Keyed Deterministic Randomness
- Never step a single stateful PRNG stream across OpenMP threads or batch items.
- Derive per-item randomness statelessly via SplitMix64 / Philox hashing of `(run_seed, request_id, item_index, shot_or_twirl_index)`.
- Consequence: results are invariant to OpenMP thread count, batch splitting, and driver language (C `hyq_run` vs Python `ctypes` loop must be bitwise equal), and two optimizer steps never accidentally share identical shot noise.

## 6. Explicit Failure Semantics
- Status `>= 0` (`HYQ_OK = 0`, `HYQ_DONE = 0`, `HYQ_NEED_DATA = 1`) means valid completion.
- Status `< 0` means hard failure, and `obj->error(obj->self)` must return a non-NULL NUL-terminated human-readable explanation. Never return `HYQ_OK` on a NaN, non-CP calibration (`HYQ_E_CALIBRATION`), or exceeded budget (`HYQ_E_BUDGET`).
- On a per-item failure (`hyq_result.status < 0`), `mean`, `var`, `keys`, `counts`, and `state` may be `NULL` (`nkeys == 0`); callers and wrappers MUST check `status >= 0` before dereferencing payload pointers.
- Any runtime fallback from `HYQ_ZNE_EXPONENTIAL` / `HYQ_ZNE_EXP_ASYMPTOTIC` to linear weights MUST set `HYQ_FLAG_ZNE_FALLBACK` (`1u << 4`).
