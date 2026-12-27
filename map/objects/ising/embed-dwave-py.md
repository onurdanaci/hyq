---
title: "qising Minor-Embedding, Python ctypes & D-Wave Providers"
description: "Deterministic CMR embedder, (topology, hardware) cache, frexp/ldexp autoscale with 0-ULP clamp, stdlib py/qising/, and lazy D-Wave adapters"
type: object
cluster: ising
universe: live
status: verified
entity: ising/src/minorminer_embed.cpp
---

# Minor-Embedding, `EXT_PHYSICAL_QPU` & `py/qising/`

Native hardware mapping (`r024d`), stdlib-only Python `ctypes` bindings, and lazy-imported D-Wave / mock providers.

## Why this shape
Caching embeddings per `(topology_hash, hardware_id_hash)` in C avoids recomputing expensive minor embeddings across outer `Ax=b` and fixed-size LNS iterations, while keeping D-Wave SDKs lazily imported keeps core `py/qising/` zero-dependency and strictly isolated from `hyq`.

## Shape
- **CMR embedder & cache:** `Cmr` (`ising/src/minorminer_embed.cpp:72`) uses deterministic `SplitMix` (`ising/src/minorminer_embed.cpp:38`) and saturates overlap weights at `kWeightCap = 1e150` (`ising/src/minorminer_embed.cpp:34`, `ising/src/minorminer_embed.cpp:137`). `embedding_lookup` (`ising/src/minorminer_embed.cpp:306`) serves the per-context cache exposed via `qising_embedding_find_or_cache`, `qising_embedding_stats`, `qising_embedding_get_info`, `qising_embedding_get_chain` (`ising/src/minorminer_embed.cpp:558-586`).
- **UTC chain strength & `0`-ULP autoscale:** `ext_sample` (`ising/src/minorminer_embed.cpp:373`) computes scaled UTC 2-norm chain strength (`ising/src/minorminer_embed.cpp:431`), calculates exact `(mantissa, exp2)` autoscale factors via `frexp`/`ldexp` for asymmetric `h_range`/`j_range` (`ising/src/minorminer_embed.cpp:407-408`, `ising/src/minorminer_embed.cpp:458-470`), and clamps nonzero entries to prevent 1-ULP edge overshoot (`ising/src/minorminer_embed.cpp:476-479`). Unembedding resolves broken chains with windowed logical local fields (`ising/src/minorminer_embed.cpp:510-542`).
- **Python `ctypes` bindings (`py/qising/`):** `_abi.py` mirrors all structs/prototypes and enforces import-time `_layout_check()` (`py/qising/_abi.py:176`) plus strict Trap `#47` guards (`check_int`/`check_float`/`check_choice`/`fill_struct`, `py/qising/_abi.py:206-261`). `core.py` implements borrow-counted `Handle` (`py/qising/core.py:48`), `Context` (`py/qising/core.py:253`), `BQM` (`py/qising/core.py:337`), `HUBO` (`py/qising/core.py:415`), `SampleSetResult` (`py/qising/core.py:466`), and `PhysicalQpuAdapter` with exception firewall (`py/qising/core.py:558`). `solvers.py` provides `Csr`, `as_csr`, `LinearSolver`, `solve_linear`, `binary_least_squares`, and `lns`.
- **D-Wave providers (`py/qising/providers/`):** `DWavePhysicalProvider` (`py/qising/providers/dwave_physical.py:38`) registers raw `sample_ising` without `EmbeddingComposite`; `LeapHybridProvider` (`py/qising/providers/leap_hybrid.py:44`) wraps `bqm`/`cqm`/`nl` one-shot calls; `MockDWaveTransport` (`py/qising/providers/mock_dwave.py:86`) supplies deterministic defective `ZephyrGraph` (`py/qising/providers/mock_dwave.py:21`) enforcing asymmetric `j_range = [-2.0, 1.0]`.

Citations: `ising/src/minorminer_embed.cpp:34`, `ising/src/minorminer_embed.cpp:72`, `ising/src/minorminer_embed.cpp:137`, `ising/src/minorminer_embed.cpp:306`, `ising/src/minorminer_embed.cpp:373`, `ising/src/minorminer_embed.cpp:431`, `ising/src/minorminer_embed.cpp:470`, `ising/src/minorminer_embed.cpp:479`, `ising/src/minorminer_embed.cpp:558`, `ising/src/minorminer_embed.cpp:570`, `py/qising/_abi.py:176`, `py/qising/_abi.py:206`, `py/qising/core.py:48`, `py/qising/core.py:558`, `py/qising/providers/dwave_physical.py:38`, `py/qising/providers/leap_hybrid.py:44`, `py/qising/providers/mock_dwave.py:86`

## Connected to
- **uses:** [bqm-hubo](bqm-hubo.md), [solvers-lns](solvers-lns.md)
- **looks-like-but-is-not:** `py/hyq/providers/` (gate-model cloud QPU providers)

## If you change this
- **Hits:** `include/qising/core.h`, `ising/src/minorminer_embed.cpp`, `py/qising/`, `ising/tests/test_ising_embed.c`.
- **Does not hit:** `py/hyq/`, `include/hyq/`.

## Surfaces
| Surface | Role |
|---|---|
| `ising/src/minorminer_embed.cpp` | CMR embedding & `EXT_PHYSICAL_QPU` pipeline |
| `py/qising/*.py`, `py/qising/providers/*.py` | Python bindings & lazy D-Wave adapters |

## See
- Sources: [ising/src/minorminer_embed.cpp](../../../ising/src/minorminer_embed.cpp), [py/qising/__init__.py](../../../py/qising/__init__.py), [glossary/ising.md](../../../glossary/ising.md)
