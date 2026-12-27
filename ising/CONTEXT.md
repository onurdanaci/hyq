# ising — standalone C99/C++17 + CUDA Ising, QUBO, HUBO & D-Wave library

One job: provide a self-contained, zero-`hyq`-coupling solver library (`QISING_ABI = 1`) for Ising/QUBO/HUBO optimization, exact Boltzmann/TFIM sampling, Ising-encoded linear systems ($Ax = b$), discrete/$L_0$ least squares, Large Neighborhood Search (LNS), stream-isolated CUDA Simulated Bifurcation & Parallel Tempering, and native minor-embedding onto physical annealing topologies.

## Inputs

- Boundary & firewall rules: [check_boundaries.py](../_tools/check_boundaries.py)
- Known numerical & ABI traps: [traps.md](../_shared/traps.md)
- Phase 14 briefs: [r024a](../agent_notebook/rounds/r024a-ising-core-cpu/01_brief/output/brief.md) · [r024b](../agent_notebook/rounds/r024b-ising-linear-lns/01_brief/output/brief.md) · [r024c](../agent_notebook/rounds/r024c-ising-cuda-kernels/01_brief/output/brief.md) · [r024d](../agent_notebook/rounds/r024d-ising-embed-py-dwave/01_brief/output/brief.md)

Do NOT load: `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/hyq/`, run logs, or calibration JSONs. Stay under ~8,000 tokens per step.

## Sibling Firewall & Build Contract

- **ABI version:** `QISING_ABI = 1` (independent of `HYQ_ABI = 3`).
- **Bidirectional `hyq` firewall (enforced by `_tools/check_boundaries.py`):**
  - `ising/` must NEVER include any `hyq/*` header, bare `"core.h"` (always use `"qising/core.h"`), gate-model headers (`device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`, `cal.h`, `qaoa.h`, `gpu.h`, `shadows.h`, `primitives.h`, `ansatz.h`, `excited.h`, `adaptive.h`), `Python.h`, `qiskit.h`, `tket`, `qulacs`, or `scaluq`.
  - Gate-model libraries (`core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`) and `include/hyq/` must NEVER include `qising/*`, `solvers.h`, `cusparse.h`, or `cublas_v2.h`.
  - Python tracks are symmetrically isolated: no `import/from hyq` in `py/qising/`, and no `import/from qising` in `py/hyq/`.
  - Application-domain firewall: domain-specific application nouns listed in `_tools/check_boundaries.py` are forbidden across `ising/` and `include/`.
- **Toolchain & build:** Self-contained POSIX `Makefile` + `CMakeLists.txt` compiling strict `-std=c99` / `-std=c++17` (`-Wall -Wextra -Werror -pedantic`, `-fvisibility=hidden` exporting only `qising_*`). No `meson`, `ninja`, C++23, `nanobind`, `dimod`, or `dwave-samplers` required.
- **CUDA isolation:** Only `ising/src/gpu_ising.cu` (and `sim/`) may include `cuda_runtime.h`; `cusparse.h` and `cublas_v2.h` are allowed in `ising/` only (never in `include/qising/*.h`).

## Planned Source Layout (`r024a`–`r024d`)

> **Status (`r024e` Wave 1):** Source files below are owned by active Opus rounds `r024a`–`r024d` and will be linked here once those strikes land.

| Planned file | Round | Responsibility |
|---|---|---|
| `src/bqm_hubo.cpp` | `r024a` | Upper-triangular COO + symmetric CSR, canonical 64-bit `topology_hash`, lossless QUBO/Ising conversion preserving exact FP64 `offset_E0`, duplicate merging, Rosenberg quadratization (`penalty_safety > 0`, default `1.25`). |
| `src/presolve_qpbo.cpp` | `r024a` | Boros–Hammer–Sun $(2n+2)$-node roof-duality flow network, mandatory post-Dinic residual symmetrization, exact fold-back into $E_0'$, strict bypass in `QISING_MODE_SAMPLE_DIST`. |
| `src/samplers_cpu.cpp` | `r024a` | Deterministic `CPU_SA`, `CPU_TABU` (MST2-style), `CPU_SQA_PIMC` (1D Swendsen–Wang worldline clusters; fixed slice $\tau = 0$ in `SAMPLE_DIST`), mode-gated 1-flip greedy polish, SplitMix64 RNG keyed per `(base_seed, read_id)`. |
| `src/gpu_stub.c` | `r024a` / `r024c` | Pure-C99 CPU fallback returning `QISING_E_UNSUPPORTED` for CUDA backends and zeroed `qising_gpu_info_t` (`available = 0`) when built with `USE_CUDA=0`. |
| `src/krylov_ref.cpp` | `r024b` | `QISING_BACKEND_REF_KRYLOV_FP64` honesty control: FP64 PCG (SPD) and CGLS (General) sharing Jacobi / `IC(0)` preconditioner (Manteuffel shift retry, stamps `QISING_FLAG_IC0_SHIFTED` and `QISING_FLAG_EXACT_REF`). |
| `src/linsolver.cpp` | `r024b` | Continuous $Ax = b$ solver: SPD Ritz vs. General LS, invariant-$J$ trust-region defect correction (`BALANCED_BINARY` $2 \le B \le 53$, `EQUAL_WEIGHT` $B \ge 1$), zero-RHS short-circuit, discrete acceptance by default (`use_line_search = 0`). |
| `src/discrete_ls.cpp` | `r024b` | Exact QUBO/Ising assembly of $\frac{1}{2}\|Ax - b\|_2^2 + \lambda\|x\|_0$ with QPBO roof-duality presolve. |
| `src/lns.cpp` | `r024b` | Large Neighborhood Search decomposer: frustrated-spin / high-gain BFS neighborhood selection, complement fold-back into $(\tilde{h}, \tilde{E}_0)$, single polish when `OPTIMIZE`. |
| `src/gpu_ising.cu` | `r024c` | Stream-isolated CUDA `CUDA_BSB` / `CUDA_DSB` (homogenized auxiliary spin, 12-step operator-norm $c_0$, factored SpMM diagonal correction, `128 MiB` VRAM guard) and Welsh–Powell colored `CUDA_PT` with Philox-4x32-10 (`nvcc -std=c++17 -arch=sm_86 -lcudart -lcusparse -lcublas`). |
| `src/minorminer_embed.cpp` | `r024d` | Deterministic Cai–Macready–Roy (CMR) minor-embedder, `(topology_hash, hardware_id_hash)` cache, UTC chain strength with asymmetric `j_range` autoscaling, majority + greedy-$\Delta E_i$ tie-break unembedding, main-thread callback dispatch. |
| `tests/` | `r024a`–`r024d` | Planned suites: `test_ising_core.c` (`r024a`), `test_ising_solvers.c` (`r024b`), `test_ising_cuda.c` + optional `dlopen` coexistence test `test_coexist_hyq_qising.c` (`r024c`), `test_ising_embed.c` (`r024d`). |
| `Makefile`, `CMakeLists.txt` | `r024a`–`r024d` | Standalone sibling build definitions exporting `qising_*` only. |

## Outputs

- Standalone shared library `build/libqising.{dylib,so}` (zero link dependency on `libhyq`).

## Check

1. `python3 -B _tools/check_boundaries.py` exits `0` (`pass`).
2. Strict `-std=c99` / `-std=c++17` build with `-Wall -Wextra -Werror -pedantic` and ASan/UBSan/LSan clean on Air (UBSan), `laptop-01` (GCC 11.4 + CUDA `sm_86`), and `laptop-02` (Apple Clang 21).
3. All round kill gates pass in `r024a`–`r024d` (`2^n` brute-force parity, QPBO `SAMPLE_DIST` bypass, SQA/PT TVD `< 0.02`, bitwise OpenMP invariance, invariant-$J$ identity `< 1e-12`, `REF_KRYLOV_FP64` comparison, factored SpMM parity, CMR cache hit `embed_calls == 1`).
