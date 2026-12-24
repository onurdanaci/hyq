# 01 — Architecture & Frozen C99 ABI (`HYQ_ABI = 3`)

Hybrid quantum computing mixes fast classical code (optimizers, linear algebra, compilers) with expensive quantum execution (real QPUs or classical simulators). In research prototypes, those pieces are often tangled together in one giant Python script—making it impossible to swap a simulator for a real QPU without rewriting the algorithm.

`hyq` solves this by putting a **frozen C99 Application Binary Interface (ABI)** (`#define HYQ_ABI 3` in [core.h](../include/hyq/core.h)) at the center of the workspace.

## 1. Why a Frozen C99 ABI?

Every public header in `include/hyq/*.h` must compile cleanly under:

```sh
-std=c99 -pedantic -Wall -Wextra -Werror
```

Why C99 instead of C++ or Python?

1. **Universal calling convention:** C99 structs and function pointers can be called directly from C, C++ (e.g., TKET and Qulacs backends), and Python (`ctypes`) with zero name mangling or C++ standard-library mismatches.
2. **Binary64 precision:** Every floating-point value crossing a public boundary is IEEE-754 `double`—never `float` or rounded text ([abi-rules.md](../_shared/abi-rules.md)).
3. **Opaque handles & exception walls:** Public APIs pass `void *self` inside role vtables (`hyq_alg`, `hyq_backend`, `hyq_opt`) or forward-declared opaque handles (`hyq_compiler`). Any C++ exception thrown inside `compile` (TKET) or `sim` (Qulacs) must be caught and turned into a negative `HYQ_E_*` status code before returning.
4. **Forward-compatible options structs:** Every options struct (such as `hyq_sim_options`, `hyq_compile_options`, `hyq_spsa_options`) begins with `size_t struct_size` and ships an `*_init()` helper that fills safe defaults.

> **Why freeze `HYQ_ABI`?** If a library adds a vtable field (like `hyq_backend::quote` adding 8 bytes) or callback parameter without bumping `HYQ_ABI`, stale compiled binaries pass the ABI check and read out-of-bounds memory ([Trap #22](../_shared/traps.md)). Whenever the binary layout changes, `HYQ_ABI` and Python `ctypes` structs must bump together.

### Status Codes & Explicit Failure

In `hyq`, return values follow a simple sign rule ([core.h](../include/hyq/core.h)):

| Code | Value | Meaning |
|---|---|---|
| `HYQ_OK` / `HYQ_DONE` | `0` | Normal completion |
| `HYQ_NEED_DATA` | `1` | Algorithm emitted a new request and awaits a reply |
| `HYQ_E_ARG` | `-1` | Invalid argument (e.g., qubit index `>= nqubits`) |
| `HYQ_E_UNSUPPORTED` | `-2` | Requested feature not supported by backend |
| `HYQ_E_NUMERIC` | `-3` | NaN, Inf, or numerical breakdown |
| `HYQ_E_BACKEND` | `-4` | Backend/simulator/QPU failure |
| `HYQ_E_BUDGET` | `-5` | Circuit, shot, or time budget would be exceeded |
| `HYQ_E_MEMORY` | `-6` | Allocation failure |
| `HYQ_E_CALIBRATION` | `-7` | Non-CP or invalid hardware calibration |

Whenever a function returns `< 0`, `obj->error(obj->self)` must return a non-NULL NUL-terminated message. And when a single batch item fails (`hyq_result.status < 0`), its payload pointers (`mean`, `var`, `keys`, `counts`, `state`) may be `NULL`—callers must always check `status >= 0` first ([Trap #20](../_shared/traps.md)).

## 2. Ask/Tell Inversion of Control

Rather than letting an algorithm call a simulator directly, `hyq` uses **inversion of control** via two minimal vtables in [core.h](../include/hyq/core.h):

- **`hyq_alg` (the asker):** implements `next()` (emit a `hyq_request`), `feed()` (consume a `hyq_reply`), and `report()` (return the final `hyq_report`).
- **`hyq_backend` (the executor):** implements `run()` (execute a `hyq_request` and return a `hyq_reply`) plus an optional `quote()` for pre-execution budget checks.

The tiny driver loop `hyq_run(alg, backend, budget, total)` connects them:

```mermaid
sequenceDiagram
    participant Alg as "hyq_alg (asker)"
    participant Drv as "hyq_run driver"
    participant Bkd as "hyq_backend (executor)"
    loop while next() == HYQ_NEED_DATA
        Alg->>Drv: "next() → hyq_request"
        Drv->>Bkd: "quote(req) — check hyq_budget"
        Bkd-->>Drv: "estimated circuits / shots / time"
        Drv->>Bkd: "run(req) → hyq_reply"
        Bkd-->>Drv: "hyq_reply (results + flags)"
        Drv->>Alg: "feed(rep)"
    end
    Alg-->>Drv: "report() → hyq_report"
```

```python
import hyq
with hyq.VQE(circ, H, opt, shots_per_group=4096, seed=1) as alg, hyq.NoiselessSim(seed=1) as sim:
    report = hyq.run(alg, sim, budget={"max_circuits": 500, "max_shots": 2_000_000})
    print(report.values[0], report.qpu_equivalent)
```

Why is this so powerful for students and researchers?

- **Same algorithm, any backend:** You can run the exact same `hyq_vqe_new` instance on `hyq_ref_statevector_new`, `HYQ_SIM_PTM_PAULI`, a wrapper chain (`hyq_readout_fix_new` → `hyq_zne_new` → `hyq_record_new`), or a future real QPU adapter—without changing a line of `alg/`.
- **Crash-safe budgets:** `hyq_run` checks `hyq_budget` (`max_circuits`, `max_shots`, `max_seconds`) *before* issuing a request.
- **No global state:** Distinct `hyq_alg`, `hyq_backend`, `hyq_compiler`, and `hyq_opt` instances are 100% independent and thread-safe across OpenMP threads.

The same ask/tell idea powers classical optimization in [opt.h](../include/hyq/opt.h): `hyq_opt` exposes `ask()` (propose candidate parameter vectors), `tell()` (report evaluated energies and optional variances), and `best()`.

## 3. Library Firewalls

`hyq` enforces strict include firewalls so high-level algorithms can never cheat by peeking at hardware noise tables or simulator internals:

```mermaid
flowchart LR
    CORE["core (core.h)"]
    OPT["opt (opt.h)"]
    ALG["alg (alg.h, qaoa.h)"]
    DEV["device.h (internal contract)"]
    COMP["compile (compile.h)"]
    SIM["sim (sim.h)"]
    PY["py (ctypes bindings)"]

    CORE --> OPT
    CORE --> ALG
    OPT --> ALG
    CORE --> DEV
    DEV --> COMP
    DEV --> SIM
    DEV --> CAL["cal (cal.h)"]
    SIM --> CAL
    CORE --> PY
    ALG --> PY
    OPT --> PY
    COMP --> PY
    SIM --> PY
    CAL --> PY
```

| Library | Can include | Forbidden to include | Responsibility |
|---|---|---|---|
| `core` | `core.h` | everything else | ABI types, `hyq_run`, `record`/`replay`, `zne`, `readout_fix`, `ref_statevector` |
| `opt` | `core.h`, `opt.h` | `device.h`, `compile.h`, `sim.h`, `alg.h` | `SPSA`, `CMA-ES`, `COBYLA`, `hyq_gauss_newton_step` |
| `alg` | `core.h`, `opt.h`, `alg.h`, `qaoa.h` | `device.h`, `compile.h`, `sim.h`, `cal.h` | `VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `QKernel`, `QAOA` ([qaoa.h](../include/hyq/qaoa.h)) |
| `compile` | `core.h`, `device.h`, `compile.h` | `sim.h`, `alg.h`, `opt.h`, `Python.h` | Qiskit C / TKET routing, folding, twirling, scheduling, DD |
| `sim` | `core.h`, `device.h`, `sim.h` | `compile.h`, `alg.h`, `opt.h`, `qiskit.h`, `Python.h` | AOT fused SV, PTM, 2n-superop, density matrix, trajectories |
| `cal` | `core.h`, `device.h`, `sim.h`, `cal.h` | `compile.h`, `alg.h`, `opt.h`, `qiskit.h`, `Python.h` | 4-format calibration parser, pre-fused noisy-gate superops, two-file cache ([cal.h](../include/hyq/cal.h), [cal.py](../py/hyq/cal.py)) |
| `py` | Python `ctypes` mirrors | direct C++ linkage | Safe Python wrappers with borrow-counted handle lifetimes ([Trap #38](../_shared/traps.md)) |

Crucially, `compile` and `sim` never `#include` each other—they communicate solely through `device.h` (`hyq_native` + `hyq_compile_fn`). Both `cal` (`r015`, [cal.h](../include/hyq/cal.h)) and `QAOA` (`r016`, [qaoa.h](../include/hyq/qaoa.h)) are additive headers on frozen `HYQ_ABI = 3`: `cal` exposes an opaque `hyq_cal_bundle` whose effective `hyq_hardware` view plugs into `compile` and `sim` unchanged, while `qaoa.h` includes only `core.h` and `opt.h`.

## 4. Bit, Gate, and Memory Ownership Rules

- **Creator owns memory:** A `hyq_request *` from `next()` stays valid until the next `feed()` or `destroy()`; a `hyq_reply *` from `run()` stays valid until the next `run()` or `destroy()`; a `hyq_native *` from `hyq_compile_fn` stays valid until the next compile call or `destroy()`.
- **Little-endian logical qubits:** Logical qubit `q` is bit `q` (`1ULL << q`) in every bitmask, statevector index, Pauli `(x, z)` mask, and `HYQ_COUNTS` bitstring key. Even after physical routing permutes qubits on a chip, returned `keys` must be mapped back to **logical** order sorted ascending.

```text
  Logical qubit:    q2         q1         q0
  Bit weight:    1ULL<<2    1ULL<<1    1ULL<<0
  Mask value:       4          2          1
  Bitstring key:  [ b2 |      b1 |      b0 ]  (e.g. |101> = 4 + 1 = 5)
```
- **No silent masking:** Passing any qubit index or Pauli `(x | z)` bit `>= nqubits` must return `HYQ_E_ARG` ([Trap #19](../_shared/traps.md)).
- **Rotation signs:** $R_X(\theta) = e^{-i\theta X/2}$, $R_Y(\theta) = e^{-i\theta Y/2}$, $R_Z(\theta) = e^{-i\theta Z/2}$ ([abi-rules.md](../_shared/abi-rules.md)). Note that Qulacs uses the opposite sign $+\theta/2$, which `sim` adapts internally ([Trap #4](../_shared/traps.md)).

## Further Reading

- Next: [02 — Compilation & Routing](02-compilation-and-routing.md)
- Primary specs: [core.h](../include/hyq/core.h), [abi-rules.md](../_shared/abi-rules.md), [traps.md](../_shared/traps.md)
