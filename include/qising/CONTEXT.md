# include/qising — sibling C99 public ABI contracts

One job: hold the minimal, standalone C99 public headers for the sibling Ising / QUBO / HUBO / D-Wave annealing library (`QISING_ABI = 1`), strictly isolated from `include/hyq/` (`HYQ_ABI = 3`).

## Inputs

- Boundary & firewall rules: [check_boundaries.py](../../_tools/check_boundaries.py)
- Phase 14 header briefs: [r024a](../../agent_notebook/rounds/r024a-ising-core-cpu/01_brief/output/brief.md) · [r024b](../../agent_notebook/rounds/r024b-ising-linear-lns/01_brief/output/brief.md) · [r024c](../../agent_notebook/rounds/r024c-ising-cuda-kernels/01_brief/output/brief.md) · [r024d](../../agent_notebook/rounds/r024d-ising-embed-py-dwave/01_brief/output/brief.md)

Do NOT load: `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, or `py/hyq/`. Stay under ~8,000 tokens per step.

## Planned Header Visibility & Include Matrix

> **Status (`r024e` Wave 1):** Public headers below are owned by active Opus rounds `r024a` (`core.h`) and `r024b` (`solvers.h`).

| Planned header | Round | Allowed `#include`s | Who may include it |
|---|---|---|---|
| `core.h` | `r024a` | `<stddef.h>` and `<stdint.h>` **only** | `ising/`, `include/qising/solvers.h`, `py/qising/` (via `ctypes`) |
| `solvers.h` | `r024b` | `"qising/core.h"` **only** | `ising/`, `py/qising/` (via `ctypes`) |

## Forbidden Includes & Firewall Rules

Enforced automatically by `_tools/check_boundaries.py`:

- `include/qising/core.h` may include **only** `<stddef.h>` and `<stdint.h>`.
- No header under `include/qising/` may include any `hyq/*` header, `Python.h`, `qiskit.h`, or CUDA headers (`cuda_runtime.h`, `cusparse.h`, `cublas_v2.h`).
- No header under `include/hyq/` or source under `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/` may include `qising/*` or `solvers.h`.
- Application-domain firewall: domain-specific application nouns listed in `_tools/check_boundaries.py` are forbidden in all headers.

## ABI, Struct Layout & Safety Rules

- **Version symbol:** `#define QISING_ABI 1` and `int32_t qising_abi_version(void);`.
- **Symbol visibility:** Compile with `-fvisibility=hidden` and export only `qising_*` symbols inside `extern "C"` blocks (catching all C++ exceptions before crossing the C boundary).
- **`struct_size` + LP64 alignment:** All versioned option/descriptor structs (`qising_sample_options_t`, `qising_hw_schedule_t`, `qising_hardware_graph_t`, `qising_gpu_info_t`, `qising_linsolve_options_t`) carry a leading `struct_size`, explicit `int32_t reserved;` padding for clean LP64 8-byte alignment, and matching `qising_*_init()` default constructors. Reject `struct_size` not in `{0, sizeof(T)}` with `QISING_E_ARG`.
- **Error codes (`core.h`):** `QISING_OK=0`, `QISING_E_ARG=-1`, `QISING_E_UNSUPPORTED=-2`, `QISING_E_NUMERIC=-3`, `QISING_E_BACKEND=-4`, `QISING_E_BUDGET=-5`, `QISING_E_MEMORY=-6`, `QISING_E_EMBED=-7`.
- **Backends & modes (`core.h`):**
  - Backends (`qising_backend_e`): `CPU_SA=0`, `CPU_TABU=1`, `CPU_SQA_PIMC=2`, `CUDA_BSB=3`, `CUDA_DSB=4`, `CUDA_PT=5`, `EXT_PHYSICAL_QPU=6`, `REF_KRYLOV_FP64=7`.
  - Modes (`qising_exec_mode_e`): `QISING_MODE_OPTIMIZE=0`, `QISING_MODE_SAMPLE_DIST=1`.
- **Status/provenance flags (`core.h`):** `QISING_FLAG_PRESOLVED (1u<<0)`, `QUADRATIZED (1u<<1)`, `EMBEDDED (1u<<2)`, `AUTOSCALED (1u<<3)`, `FP32_DYNAMICS (1u<<4)`, `IC0_SHIFTED (1u<<5)`, `EXACT_REF (1u<<6)`, `LINE_SEARCH (1u<<7)`.
- **Memory & numeric guards:** Overflow-check all `a * b` allocations (`b > SIZE_MAX / a -> QISING_E_MEMORY`), enforce `n_vars <= (INT32_MAX - 2) / 2`, never mutate caller `const` buffers, guard `qising_context_last_error(NULL)`, and preserve exact FP64 `offset_E0`.
- **Opaque handles:** Internal C++17 representations (`qising_context_t`, `qising_bqm_t`, `qising_hubo_t`, `qising_linsolver_t`) stay opaque across the C99 boundary so `py/qising/` can bind strictly via `ctypes` with import-time `_layout_check()`.

## Check

1. `python3 -B _tools/check_boundaries.py` exits `0` (`pass`).
2. Once `r024a` and `r024b` create the headers, compile every header standalone with both `clang -std=c99 -pedantic -Wall -Wextra -Werror` and `clang++ -std=c++17 -pedantic -Wall -Wextra -Werror`.
