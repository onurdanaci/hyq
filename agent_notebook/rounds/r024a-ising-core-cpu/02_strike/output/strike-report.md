# r024a strike report — qising core CPU (`QISING_ABI = 1`)

Author: Claude Opus (Hitman). Code commit: `543c151`. Auditor: Carbon (`03_polemos`); this stage does not audit itself.

## What was delivered

| Path | Content |
|---|---|
| `include/qising/core.h` | Public C99 ABI. Includes `<stddef.h>` and `<stdint.h>` only. `struct_size` + explicit `reserved` padding; LP64 sizes static-asserted (options 152, hw_schedule 56, hardware_graph 80, gpu_info 304, sampleset 80). |
| `ising/src/bqm_hubo.cpp` | Upper COO + symmetric CSR IR; `topology_hash` over `(n, row_ptr, col_ind)` only (Trap #49); lossless QUBO↔Ising with exact `offset_E0` (Neumaier sums); duplicate/diagonal merge (`x²=x`, `s²=1`); HUBO IR; Rosenberg quadratization (`penalty_safety <= 0` → `QISING_E_ARG`); context, last_error(NULL) guard, QPU-callback registration (validated deep copy); embedding stub (`E_UNSUPPORTED`). |
| `ising/src/presolve_qpbo.cpp` | Boros–Hammer–Sun roof duality: posiform implication network, Dinic max-flow (iterative DFS), symmetrized residual, strong persistency (reachable from S) + weak persistency (iterative Tarjan SCC, self-complementary components skipped). Exact fold-back of the fixed part into `offset_E0`; `M == 0` and `n_rem == 0` short-circuits. |
| `ising/src/samplers_cpu.cpp` | `CPU_SA` (auto β ladder from 64 random states, 5th/95th percentile |ΔE|; O(deg) local fields), `TABU` (OPTIMIZE only; MST2-style restarts, aspiration), `CPU_SQA_PIMC` (Swendsen–Wang worldline segments + Metropolis at β/P; `P == 1` → classical). `SAMPLE_DIST` uses chains with burn-in/thin and strictly bypasses presolve and polish. Native k-local HUBO sampling in `SAMPLE_DIST`; OPTIMIZE goes through Rosenberg, then a native HUBO polish. Energies are always recomputed exactly on the caller's original model. |
| `ising/src/gpu_stub.c`, `qising_gpu_iface.h` | Hidden C interface for r024c; the stub returns `QISING_E_UNSUPPORTED`, and the probe reports `available = 0`. |
| `ising/src/qising.map`, `ising/Makefile`, `ising/CMakeLists.txt` | Standalone build. Only `qising_*` is exported: a GNU version script on Linux and `-exported_symbol,_qising_*` on macOS. `exports-check` counts every defined symbol type, including weak `W`/`V`. |
| root `Makefile`, root `CMakeLists.txt` | Appended `qising`, `test-qising`, `test-qising-ubsan`, `test-qising-asan`, `qising-header-check` and `add_subdirectory(ising)`. libhyq targets untouched. |

Firewall: zero edits to `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/` and `py/hyq/`. No `hyq/*`, `Python.h` or third-party includes. `HYQ_ABI` remains 3. `_tools/check_boundaries.py` → `pass`.

## Kill gates (brief §3) — measured

All gates are in `ising/tests/test_ising_core.c`: **480 passed, 0 failed** on every host and build.

| # | Gate | Brief tolerance | Measured |
|---|---|---|---|
| 1 | Brute-force 2ⁿ ground-state parity, including `offset_E0`: frustrated Ising n=18 and QUBO n=14 across SA, TABU and SQA; HUBO d∈{3,4} (native + Rosenberg, `min_y` equality); `penalty_safety <= 0` → `E_ARG` | exact | exact (`==` on energies) |
| 2 | QPBO tests: a planted autarky is fixed (h₃=40 → −1, h₇=−40 → +1); 60 random persistency + fold-back trials; 2500 degenerate integer/zero-field instances; `n_rem == 0` (E = −14); `M == 0`; `vars_fixed_presolve == 0` in `SAMPLE_DIST` | exact | exact. A stress run outside the suite: 20,000 random instances vs brute force → 0 persistency violations. |
| 3 | SQA-PIMC `SAMPLE_DIST` TVD vs exact diag(e^{−βH})/Z (Jacobi), 6Q TFIM, P=32, 160k reads | < 0.02 | Γ=0: 0.0050 · Γ=0.5: 0.0048 · Γ=2.0: 0.0083 · P=1: 0.0056 · Γ=1e−300: 0.0054 · NaN: 0 |
| 4 | SA `SAMPLE_DIST` KL at N=12, β=0.7, 400k reads; `greedy_polish=1` has no effect (memcmp) | < 0.02 | 0.00376; memcmp identical |
| 5 | Bitwise identity at `OMP_NUM_THREADS` = 1/4/16 (`digest-check`) | identical | one digest per host: Macs `21208e56de9a7947`, laptop-01 `cbb42c61b8d5cefd` |
| 6 | Builds and sanitizers on three hosts; boundaries; links | clean | see the fleet table below |

Extra gates beyond the brief:
- native-HUBO `SAMPLE_DIST` TVD, spin 0.0088 and binary 0.0109 (250k reads);
- power-of-two scale invariance (2^±600) for SA, TABU, SQA and QPBO;
- full ABI misuse surface: struct_size, reserved, NaN, TABU in `SAMPLE_DIST`, CUDA/EXT/KRYLOV → `E_UNSUPPORTED`, and a 1e308+1e308 merge → `E_NUMERIC`.

## Fleet runs (dispatched at `543c151`)

| Run | Host / toolchain | Steps | Result |
|---|---|---|---|
| [air](../../../../../runs/20261227T094940Z-local-qising-core-air/CONTEXT.md) | Air, Apple clang | clean, test (+header, exports, digest), test-ubsan, root `qising-header-check` | pass, 13.0 s |
| [laptop-01](../../../../../runs/20261227T094940Z-laptop-01-qising-core-laptop01/CONTEXT.md) | gcc 11.4 + OpenMP, 16 cores | clean, test, test-ubsan, test-asan (ASan + UBSan + LSan), standalone CMake build + test + `nm -D` (only the `QISING_1` version node besides `qising_*`) | pass, 28.0 s |
| [laptop-02](../../../../../runs/20261227T094940Z-laptop-02-qising-core-laptop02/CONTEXT.md) | Apple clang 21 | clean, test, test-asan (ASan + UBSan) | pass, 12.9 s |

Pre-flight on scratch copies: laptop-01 gcc at -O0, -O1, -O2 and -O3 built without warnings under `-Werror`. Wall time of a full test run on Air: ~1.9 s.

## Mutation testing (scratch harness, not committed)

**Killed: 24 mutants.**
- QPBO: `fold_twice`, `qpbo_drop_antiferro`, `qpbo_strong_flip`, `qpbo_weak_flip`, `qpbo_no_selfcomp`.
- SQA: `sqa_pbond_tanh`, `sqa_dist_argmin`, `sqa_cluster_beta`.
- `SAMPLE_DIST` bypass: `dist_polish`, `presolve_in_dist`.
- SA: `sa_metro_2beta`.
- HUBO: `hubo_bin_delta`, `hubo_spin_delta`, `hubo_dist_quadratize`.
- Rosenberg: `ros_small_penalty`, `ros_spin_sign`, `ros_penalty_zero_guard`.
- IR and energy: `qubo_half`, `hash_no_ci`, `diag_drop`, `energy_no_offset`, `export_qubo_lin`, `spin_hubo_parity`.
- Threads: a thread-keyed RNG mutant (laptop-01, killed by `digest-check`).

Three survivors led to new tests that now kill them:
- `qpbo_weak_flip` → the 2500 degenerate-instance test;
- `ros_penalty_zero_guard` → the zero-coefficient cubic penalty test;
- `hash_no_ci` → the same-degree-sequence hash test.

**Equivalent survivors (documented, not killable by a black-box test):**
- `qpbo_no_sym`: drops the residual symmetrization. The fixings changed in 16 of 200k random instances, and every one of the 16 remained a correct persistency under both variants. Symmetrization is kept because Boros–Hammer guarantee weak persistency for the symmetrized residual.
- `sqa_p1_as_ring`: a one-slice ring is exactly classical Metropolis.

## Honesty: what was NOT tested

- No CUDA (`CUDA_BSB`/`DSB`/`PT` go to the stub and return `E_UNSUPPORTED`; that is r024c). `EXT_PHYSICAL_QPU` sampling is not wired: callback registration is validated, but sampling returns `E_UNSUPPORTED` (r024d). Embedding is a stub (r024d). `REF_KRYLOV_FP64` returns `E_UNSUPPORTED` (r024b).
- CMake was built and tested on laptop-01 only. The Macs have no CMake, so the CMake macOS `exported_symbol` path is untested; the Makefile macOS path is tested.
- Air has no ASan (Trap #23); there it ran UBSan only. LSan ran on laptop-01 only (Apple clang has no LSan).
- Bitwise identity is claimed within a host across thread counts, not across hosts: digests differ between macOS libm and glibc libm.
- No ALICE/DelftBlue runs (not required by the brief). No performance or throughput gates; timings are wall-clock for the full suite only.
- No 32-bit or Windows builds. The struct layouts are asserted for LP64 only.
