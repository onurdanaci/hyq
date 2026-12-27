# map/objects/ising — Sibling `qising` ABI and runtime object cluster (`QISING_ABI = 1`)

Standalone Ising / QUBO / HUBO / annealing subsystem kept strictly isolated from `hyq` (`HYQ_ABI = 3`) by `_tools/check_boundaries.py`.

## Cards

| Card | Scope | Primary Sources |
|---|---|---|
| [bqm-hubo.md](bqm-hubo.md) | Canonical BQM/HUBO storage, `ESum` scaling, QPBO roof-duality presolve, CPU SA/Tabu/SQA | `include/qising/core.h`, `ising/src/{bqm_hubo,presolve_qpbo,samplers_cpu}.cpp` |
| [solvers-lns.md](solvers-lns.md) | Two-phase `Ax=b` linear solver, `REF_KRYLOV_FP64`, binary/$L_0$ LS, LNS decomposer | `include/qising/solvers.h`, `ising/src/{linsolver,krylov_ref,discrete_ls,lns}.cpp` |
| [cuda-backends.md](cuda-backends.md) | Stream-isolated `CUDA_BSB`/`CUDA_DSB`/factored SpMM, Welsh–Powell `CUDA_PT`, VRAM guard, CPU stub | `ising/src/{gpu_ising.cu,gpu_stub.c,qising_gpu_iface.h}` |
| [embed-dwave-py.md](embed-dwave-py.md) | CMR minor-embedder, `(topology, hardware)` cache, `EXT_PHYSICAL_QPU`, `py/qising/` & D-Wave providers | `ising/src/minorminer_embed.cpp`, `py/qising/*.py`, `py/qising/providers/*.py` |

## Cross-track boundary
- Zero `#include "hyq/*"` in `include/qising/` or `ising/`.
- Zero `import hyq` in `py/qising/`.
- All `43/43` exported symbols in `libqising.{dylib,so}` match `qising_*` (`ising/src/qising.map:3-6`).
