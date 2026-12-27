# r024d strike report — minor embedding, EXT_PHYSICAL_QPU pipeline, stdlib-only `py/qising`, D-Wave providers

Code: `f397a2e`, plus test-harness fixes in `07e6eb1`. Measured on Air, laptop-01 and laptop-02. `QISING_ABI` stays 1 and `HYQ_ABI` stays 3. There are zero edits to `include/hyq/`, `libhyq` or `py/hyq/`.

## What was delivered

**C side**
- **`ising/src/minorminer_embed.cpp`** (new) contains the following:
  - **Embedder:** a deterministic Cai–Macready–Roy embedder. Node weights are α^occ with α = max(2, #active logical variables), saturated at 1e150 so Dijkstra never forms Inf − Inf. It uses multi-source node-weighted Dijkstra and runs 4 tries × 96 rounds, with patience 8.
  - **Validation:** `valid_embedding` checks chains for non-empty, active, disjoint and connected. It also checks that each logical coupler has a physical coupler.
  - **Cache:** each context keeps a cache keyed only on `(bqm topology hash, hardware hash or caller hardware_id_hash)`. The key holds no h/J magnitudes and no heap pointers (Trap #49).
  - **`ext_sample`:**
    - Chain strength is UTC: `J_chain,i = max(κ·√ΣJ², 0.5|h_i|)`, with a floor of 1.0 when both are 0 and |C_i| ≥ 2.
    - h_i is split as h_i/|C_i| over the chain; J is split as J/#couplers over the inter-chain couplers.
    - Autoscale is `s = min(range/coef)` over every coefficient, with the asymmetric h_range/j_range respected (`QISING_FLAG_AUTOSCALED`).
    - Unembedding is by majority vote. 50/50 ties are broken in ascending index by −sgn(local field), with a keyed RNG on an exact 0.0 field.
    - `chain_break_fraction` is reported, and every reported energy is recomputed on the logical (E₀, h, J).
  - **Callback:** the physical-QPU callback is invoked on the caller thread, outside any OpenMP region and with no lock held.
- **`include/qising/core.h`** gains `qising_embedding_stats`, `qising_embedding_get_info` and `qising_embedding_get_chain`, and documents `qising_embedding_find_or_cache`. The library now has 43 exports, all `qising_*`.
- **Wiring:**
  - `samplers_cpu.cpp` adds an EXT backend path (OPTIMIZE adds a greedy polish). HUBO with EXT in SAMPLE_DIST returns `E_UNSUPPORTED`.
  - The `linsolver.cpp` analyze hook returns `E_UNSUPPORTED` when no callback is registered.
  - `lns.cpp` pads sub-models to K_k with zero couplers, so one embedding serves every round.

**Python side (`py/qising/`)**
- **`_abi.py`:**
  - Loads `QISING_LIB` through `ctypes.CDLL`, which releases the GIL on every call.
  - Runs an import-time `_layout_check()` (`struct_size == sizeof`).
  - Provides `check_int`/`check_float`/`check_choice`, which reject `bool`, `float` and `str` (Trap #47).
- **`core.py`:**
  - `Handle` and `_Borrow` borrow counting covers Context, BQM, HUBO and LinearSolver (Trap #38).
  - Zero-copy numpy/scipy CSR: `indptr`, `indices` and `data` are pinned in a local tuple across the C call. The pure-Python sequence/dict path is the fallback.
  - The `CFUNCTYPE` firewall catches `BaseException`, stores it on the adapter and returns `QISING_E_BACKEND`. It is re-raised as `QisingCallbackError` after C returns.
- **`solvers.py`:** `LinearSolver`, `solve_linear`, `binary_least_squares` and `lns`.
- **`providers/`:**
  - `dwave_physical.py`: lazy `dwave.system`. It reads nodelist/edgelist once and calls raw `sample_ising` with no `EmbeddingComposite`.
  - `leap_hybrid.py`: lazy one-shot BQM/CQM/NL passthrough.
  - `mock_dwave.py`: a deterministic Zephyr(m, t) generator with a defect mask. `MockDWaveTransport` enforces h_range/j_range and the edge set, counts `sample_calls`, and offers backends `cpu_sa` and `random` (infinite temperature, for forced breaks).
  - Missing SDKs raise `ImportError` with the hint `pip install qising[dwave]`.
- **Tests:** `ising/tests/test_ising_embed.c` (47 gates) and `py/tests/test_qising.py` (45 gates without numpy and scipy, 55 with them).

## Kill gates (brief §4), measured

| # | Gate | Measured |
|---|---|---|
| 1 | CMR on Zephyr(3) with 2% defects | K12: 31 qubits, max chain 6, 94–101 ms (Air, laptop-02). 3-regular N=24: 28 qubits, max chain 2, 49–60 ms. Deterministic across reruns and hosts. |
| 1 | cache O(1) | Ax=b over the mock QPU, 4×4 Laplacian, B=3, rel_tol 0, 15 steps: embed_calls 1, hits 15. LNS N=40, k=10, 20 rounds with K10 padding: embed_calls 1, hits 19 (the first round embeds). |
| 1 | infeasible input | K3 on a path and K80 on star(100) both return `E_EMBED`. K80 takes 3.0–4.8 s (16.8 s under sanitizers), and the weights saturate at 1e150 with no NaN. |
| 2 | end-to-end mock pipeline, Zephyr [-2, 1] | C: K12 min E −28.75 = exact ground state, J in [−2, 0.603]. Python: K12 min E −39.500 = exact −39.500. Every reported energy equals the logical energy of its sample. |
| 2 | forced chain breaks | The `random` backend gives chain_break_fraction > 0.2, and the energies are still exact. |
| 2 | chain-strength / distribution / tie rules | Exact checks on K3 and C4 with j_range [−2, 1] and κ = 1.25. |
| 3 | callback exception | A Python exception in the callback becomes `QisingCallbackError`, never `QISING_OK`. A C-side callback error propagates as `E_BACKEND`. |
| 3 | GIL released | A watchdog thread ticks 624–1183 times during a 0.45–0.73 s `CPU_SA` call; the largest gap is 0.6–0.8 ms. |
| 4 | zero-copy vs fallback | numpy/scipy CSR and the pure-Python path match bitwise. Covered by the Air numpy venv run (55/0) and laptop-01 py3.10 (55/0, and 55/0 under ASan). |
| 4 | stdlib-only | A child interpreter that blocks numpy, scipy, dimod, dwave and hyq imports `qising` and runs the mock pipeline. It loads only stdlib modules plus qising, and all 4 lazy SDK hints are verified. |
| 5 | 3-host | See Fleet runs. |

Linear-solve accuracy over the mock QPU is 1.13e-4 after the fixed 15 steps (rel_tol 0). It was 3.47e-16 at `f397a2e`, when r024b still had the subspace step that Carbon rejected (RA2-1, removed in `07e6eb1`). The gate concerns the cache, not accuracy: embed_calls stays 1 and hits stays 15.

## Fleet runs

| Run | Host | Result |
|---|---|---|
| `20261227T142904Z-local-qising-embed-py-air` | Air | **pass**: make test, UBSan, header-check, py3.9 44/0, py3.12 45/0, py3.13 45/0, py3.13 + numpy 2.5.5/scipy 1.18.1 55/0, boundaries |
| `20261227T142902Z-laptop-02-qising-embed-py-laptop02` | laptop-02 | **pass**: make test, UBSan, ASan, py3.9 44/0, py-ASan (uv 3.12.16 + `DYLD_INSERT_LIBRARIES`) 45/0 |
| `20261227T143533Z-laptop-01-qising-embed-py-laptop01` | laptop-01 | **pass**: CUDA sm_86 (RTX 3050 Ti) cuda 39/0 + embed 47/0; py3.10 on the CUDA lib 55/0; compute-sanitizer memcheck 0 errors / 0 leaks; stub; UBSan; ASan+LSan; py 55/0; py-ASan (LD_PRELOAD libasan) 55/0; CMake extra-symbols=0; boundaries |

The digest is 21208e56de9a7947 on both Macs and cbb42c61b8d5cefd on laptop-01 (the known gcc/clang FP difference, unchanged since r024b). The embedding results are identical on all three hosts: 31/6 and 28/2, embed_calls 1 with hits 15 and 19. Suites: core 542, solvers 266, cuda 7 (stub), embed 47. All pass.

Earlier failed records are kept as an honest history. None was a library defect:
- `20261227T140058Z` laptop-01: GCC `-Werror=alloc-size-larger-than` in the embed test's union-find `calloc`. Fixed with an `n > 0` guard in `07e6eb1`.
- `20261227T140100Z` laptop-02: macOS dyld consumes `DYLD_INSERT_LIBRARIES`, so the stdlib-probe child ran without the ASan runtime. Fixed: the harness forwards it through `QISING_ASAN_PRELOAD` (`07e6eb1`).
- `20261227T142900Z` laptop-01: the dispatch script's `pyasan()` exported `LD_PRELOAD=libasan` into the later CMake step, and gcc's own leaks then failed CMake's compiler check. Fixed by running `pyasan` in a subshell. This was in the scratch dispatch script, not the repo.

## Deviations from the brief

- **Mock backends:** the mock transport is exercised with `cpu_sa` and `random` only. It forwards any libqising backend name, but `CPU_SQA_PIMC` was not run through it.
- **EXT in OPTIMIZE mode:** the logical samples get the same greedy polish as other backends. SAMPLE_DIST returns raw unembedded samples.
- **HUBO over EXT** is supported in OPTIMIZE only (it is quadratized first). SAMPLE_DIST returns `E_UNSUPPORTED`.

## Honesty: what was NOT tested

- **No real hardware:** no real D-Wave QPU and no Leap hybrid solver (no credentials were used). `DWavePhysicalProvider` and `LeapHybridProvider` are tested only through fakes and the mock transport. NL/CQM result normalization is checked against fake samplers only.
- **Zephyr generator:** not cross-checked against `dwave-networkx`, which is not installed. It follows the published Zephyr(m, t) coordinate convention, but equality of the edge sets is unverified.
- **`dwave-cloud-client`:** never imported.
- **Cache keys:** `hardware_id_hash` collisions between different caller-supplied graphs are the caller's responsibility, as documented in `core.h`.
- **Embedding quality:** compared with nothing (no minorminer was available). The only quality evidence is chain lengths on K12 and 3-regular N=24.
- **Without numpy/scipy:** the zero-copy path is skipped on py3.9/3.12/3.13 and on laptop-02. It runs on Air's numpy venv and on laptop-01.
