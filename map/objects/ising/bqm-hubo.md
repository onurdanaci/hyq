---
title: "qising BQM, HUBO, QPBO & CPU Samplers"
description: "Canonical Ising/QUBO/HUBO models, Rosenberg quadratization, Boros-Hammer-Sun QPBO presolve, and deterministic CPU SA/Tabu/SQA-PIMC"
type: object
cluster: ising
universe: live
status: verified
entity: include/qising/core.h
---

# `qising_bqm_t`, `qising_hubo_t`, QPBO & CPU Samplers

Core data structures and deterministic CPU solvers of the standalone `qising` library (`QISING_ABI = 1`, `r024a`).

## Why this shape
Storing both spin and binary inputs in a single canonical upper-triangular Ising representation with exact FP64 `offset` and a value-independent `topology_hash` eliminates conversion drift and lets downstream linear solvers, LNS, and minor-embedding caches reuse graph structure in $O(1)$.

## Shape
- **Canonical Hamiltonian & `ESum`:** `bqm_from_canonical` builds sorted symmetric CSR (`ising/src/bqm_hubo.cpp:131`, `ising/src/bqm_hubo.cpp:154`). `ESum` splits terms $\ge 2^{900}$ into `hi`/`lo` buckets scaled by powers of two (`frexp`/`ldexp`) whenever `e > 960` (`ising/src/bqm_hubo.cpp:189-202`).
- **HUBO & Rosenberg quadratization:** `qising_hubo_create` (`ising/src/bqm_hubo.cpp:552`) keeps native hypergraph terms for `SAMPLE_DIST`; `qising_hubo_to_bqm_rosenberg` (`ising/src/bqm_hubo.cpp:653`, `ising/src/bqm_hubo.cpp:676`) introduces auxiliary variables with $\Lambda_{uv} = \text{penalty\_safety}\sum|c_t| + \epsilon$ (`ising/src/bqm_hubo.cpp:739`).
- **QPBO roof-duality presolve:** `qpbo_fix` (`ising/src/presolve_qpbo.cpp:70`) applies per-component `frexp`/`ldexp` scaling into $[2^{959}, 2^{960})$ (`ising/src/presolve_qpbo.cpp:103-108`), runs Dinic max-flow with per-arc `64.0 * DBL_EPSILON * cap` threshold (`ising/src/presolve_qpbo.cpp:60-61`), and symmetrizes the residual (`ising/src/presolve_qpbo.cpp:216-220`) before folding fixed spins via `qpbo_reduce` (`ising/src/presolve_qpbo.cpp:347`). Unconditionally skipped in `QISING_MODE_SAMPLE_DIST` (`ising/src/samplers_cpu.cpp:825`).
- **CPU samplers & keyed RNG:** SplitMix64 keyed on `(seed, first read id, purpose tag)` (`ising/src/samplers_cpu.cpp:5`) guarantees OpenMP thread-count invariance. Windowed `[-960, 960]` scaling (`ising/src/samplers_cpu.cpp:43-44`) and factored `Temp = m * 2^e` (`ising/src/samplers_cpu.cpp:50-69`) prevent `beta * dE` overflow/underflow.
- **`CPU_SQA_PIMC`:** 1D Swendsen–Wang worldline bond probability $p_{\text{bond}} = 2/(e^{2x}+1)$ (`ising/src/samplers_cpu.cpp:400`); `SAMPLE_DIST` reads fixed slice $\tau = 0$ (`ising/src/samplers_cpu.cpp:515`).

Citations: `include/qising/core.h:220`, `include/qising/core.h:267`, `ising/src/bqm_hubo.cpp:154`, `ising/src/bqm_hubo.cpp:189`, `ising/src/bqm_hubo.cpp:676`, `ising/src/presolve_qpbo.cpp:60`, `ising/src/presolve_qpbo.cpp:103`, `ising/src/presolve_qpbo.cpp:216`, `ising/src/samplers_cpu.cpp:50`, `ising/src/samplers_cpu.cpp:400`, `ising/src/samplers_cpu.cpp:515`, `ising/src/samplers_cpu.cpp:825`

## Connected to
- **feeds:** [solvers-lns](solvers-lns.md), [cuda-backends](cuda-backends.md), [embed-dwave-py](embed-dwave-py.md)
- **looks-like-but-is-not:** `hyq_observable` (gate-model Pauli sum in `include/hyq/core.h`)

## If you change this
- **Hits:** `include/qising/core.h`, `py/qising/_abi.py`, `py/qising/core.py`, `ising/tests/test_ising_core.c`.
- **Does not hit:** `include/hyq/`, `core/`, `sim/`, `alg/`, `py/hyq/`.

## Surfaces
| Surface | Role |
|---|---|
| `ising/src/bqm_hubo.cpp`, `presolve_qpbo.cpp`, `samplers_cpu.cpp` | implements core ABI & CPU samplers |
| `ising/tests/test_ising_core.c` | verifies brute-force parity, QPBO, OpenMP invariance |

## See
- Sources: [include/qising/core.h](../../../include/qising/core.h), [glossary/ising.md](../../../glossary/ising.md), [wiki/12](../../../wiki/12-ising-qubo-hubo-and-dwave-annealing.md)
