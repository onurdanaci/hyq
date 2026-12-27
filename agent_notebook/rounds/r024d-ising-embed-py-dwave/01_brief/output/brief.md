# `r024d-ising-embed-py-dwave` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute immediately after pushing `r024c` (while Carbon audits `r024c`), commit & push when `pass:`.
- **Sibling Track Firewall (MANDATORY):** Zero edits to `include/hyq/*`, `libhyq`, or `py/hyq/`. **NO `import hyq`** anywhere inside `py/qising/`! Core `py/qising/` must remain **100% stdlib-only** (lazy optional imports for `numpy`, `scipy`, `dwave-system`, `dwave-cloud-client`, `dwave-optimization`, `dimod`). Zero banned words (`epanet|wntr|pump|molecule|orbital`). Never touch `snellius` or the 6 dirty `.gitkeep`s.
- **Owned Deliverables:**
  - `ising/src/minorminer_embed.cpp`, `ising/tests/test_ising_embed.c` (registered in `ising/Makefile`, `ising/CMakeLists.txt`, root `Makefile`, root `CMakeLists.txt`)
  - `py/qising/__init__.py`, `py/qising/_abi.py`, `py/qising/core.py`, `py/qising/solvers.py`
  - `py/qising/providers/__init__.py`, `py/qising/providers/dwave_physical.py`, `py/qising/providers/leap_hybrid.py`, `py/qising/providers/mock_dwave.py`
  - `py/tests/test_qising.py`
- **Inputs (<= 5):** `include/qising/core.h`, `include/qising/solvers.h`, `py/hyq/_abi.py` (style reference only — zero imports!), `py/hyq/backends.py` (Handle borrow-count pattern reference only!), `_tools/check_boundaries.py`.

## 1. Native C++17 Minor-Embedder & Cache (`ising/src/minorminer_embed.cpp`)
- Implement deterministic **Cai–Macready–Roy (CMR)** heuristic minor-embedding onto arbitrary `qising_hardware_graph_t` (Pegasus/Zephyr/synthetic yield defects). Saturate overlap weights $\alpha^{\text{occ}(q)}$ below `1e150` (prevent `Inf - Inf = NaN` inside Dijkstra!).
- Cache `qising_embedding_t` inside `qising_context_t` keyed strictly on `(topology_hash, hardware_id_hash)` (zero `(h, J)` magnitudes, zero raw heap pointers per Trap `#49`!) so repeated $Ax=b$ & fixed-size LNS calls hit in $O(1)$ (`embed_count == 1`). Expose `qising_embedding_stats(ctx, &cache_hits, &embed_calls)` if helpful (or testable counter).
- **UTC chain strength & asymmetric `j_range`:**
  $$J_{\text{chain},i} = \max\!\left(\kappa_{\text{utc}}\sqrt{\sum_{j \sim i} J_{ij}^2},\; 0.5 |h_i|\right)$$
  (floor `1.0` when both are `0` and $|C_i| \ge 2$!). Respect asymmetric `j_range` (e.g., `[-2.0, +1.0]` on Zephyr) during `auto_scale` (`QISING_FLAG_AUTOSCALED`).
- **Unembedding & logical energy honesty:** majority vote, breaking 50/50 even-chain ties by ascending-index greedy logical $\Delta E_i$ minimization (keyed RNG on exact `0.0` tie); record `chain_break_fraction` per read; **always compute reported `energies` on the logical `(E_0, h, J)`**.
- **Callback thread safety:** invoke `qising_physical_qpu_fn` strictly on the **main thread outside OpenMP regions and C++ mutexes**.

## 2. Stdlib-Only `ctypes` Python Layer (`py/qising/`)
- Load `QISING_LIB` (default `build/libqising.{dylib,so}`) via `ctypes.CDLL` (releases GIL automatically on every C call!).
- Import-time `_layout_check()` asserting `struct_size == ctypes.sizeof(T)` for every struct!
- Trap `#38` `Handle` borrow counting on `Context`, `BQM`, `HUBO`, `LinearSolver`; Trap `#47` strict `bool` guards (`check_int` rejects `bool`/`float`/`str`).
- Zero-copy `numpy` / `scipy.sparse.csr_matrix` fast path (pinning contiguous `indptr`/`indices`/`data` arrays in a local Python tuple across the C call to prevent inline GC UAF!) **plus** pure-Python sequence/dict fallback (must match bitwise!).
- `CFUNCTYPE` exception firewall: wrap callback body in `try ... except Exception:`, store `_last_exc` on the adapter, return `QISING_E_BACKEND` (never let Python exceptions escape across `ctypes`, which silently returns `0 == QISING_OK`!). Re-raise stored Python exception with clear context after C returns.

## 3. Cloud Provider Adapters (`py/qising/providers/`)
- **`dwave_physical.py` (`DWavePhysicalProvider`):** lazy `dwave.system` import (`ImportError` hint: `pip install qising[dwave]`), reads `nodelist`/`edgelist` once, registers `qising_context_set_physical_qpu_callback`, invokes raw `sampler.sample_ising(h_phys, J_phys, ...)` (ZERO `EmbeddingComposite` inside the inner loop!).
- **`leap_hybrid.py` (`LeapHybridProvider`):** lazy `dwave.system` / `dwave.optimization` import, one-shot passthrough for `BQM` (`LeapHybridSampler`), `CQM` (`LeapHybridCQMSampler`), and `NL` (`LeapHybridNLSampler`), returning normalized `SampleSetResult`.
- **`mock_dwave.py` (`Zephyr(m)` + `MockDWaveTransport`):** deterministic `Zephyr(m)` graph generator (optional yield defect mask) + offline physical-graph transport backed by `libqising` `CPU_SA`/`CPU_SQA_PIMC` respecting asymmetric `j_range=[-2, 1]` and counting `embed_calls` / `sample_calls`!

## 4. Kill Gates & 3-Host Verification (`ising/tests/test_ising_embed.c`, `py/tests/test_qising.py`)
1. CMR embeds $K_{12}$ and 3-regular graphs onto synthetic `Zephyr(3)` with 2% yield defects; **embedding cache hits in $O(1)$ (`embed_calls == 1`) across a 15-iteration $Ax=b$ solve and a 20-step fixed-size LNS run**.
2. End-to-end `MockDWaveTransport` pipeline (`embed -> Zephyr [-2, 1] autoscale -> sample -> majority/energy-tie unembed`) matches exact logical energies and reports non-trivial `chain_break_fraction` when forced.
3. `CFUNCTYPE` exception injection raises cleanly in Python without leaking `QISING_OK`; concurrent Python watchdog thread proves **GIL is released** during long C++ `CPU_SA` calls.
4. Zero-copy `scipy.sparse.csr_matrix` and pure-Python fallback match **bitwise**; stdlib-only import check passes with non-stdlib packages blocked; lazy cloud SDK `ImportError` hints verified.
5. Full 3-host verification: Air (UBSan + py3.9/3.12/3.13), `laptop-01` (CUDA `sm_86` + ASan/UBSan/LSan + py-ASan), `laptop-02` (ASan/UBSan + py-ASan); `check_boundaries.py` `pass`; `links.py` `0 broken`.
