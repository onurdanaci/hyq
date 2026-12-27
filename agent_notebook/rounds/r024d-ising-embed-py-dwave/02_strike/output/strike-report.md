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

## Audit #1 response (Carbon `7d98ed9`: RA-1–RA-3 BLOCKER, RA-4–RA-5 MEDIUM, RA-6 NB)

RA-1 to RA-5 are fixed at `f819a6b`. RA-6 is fixed at `b5b2fd9`: the `f819a6b` commit message lists RA-6, but that commit does not contain it.

Carbon's probes were run unmodified:

| Probe | Air (+UBSan, py `jaxqml` 3.12.0) | laptop-01 (ASan+UBSan+LSan, OMP 1 and 4; py `scqt_again` 3.10.14, ASan+UBSan preloaded) |
|---|---|---|
| `polemos_r024d.c` | **19/19** (was 10/9) | **19/19** (was 10/9) |
| `polemos_r024d.py` | **20/20** (was 2/18) | **20/20** (was 2/18) |

| ID | Fix |
|---|---|
| RA-1 | Every CSR reaches C through one validator (`_csr_ptrs`), run after strict conversion: `len(indptr) == n_rows + 1`, `indptr[0] == 0`, non-decreasing `indptr`, `indptr[n_rows] == len(indices) == len(data)`, `0 ≤ indices < n_cols`. `LinearSolver.analyze` stores the converted `(n_rows, n_cols, indptr bytes, indices bytes)`, and `solve` requires an identical pattern, not just equal `(m, n, nnz)`. The CSR 5-tuple form applies only when `A[0]` is a non-bool integer, so a 5×5 tuple of tuples is dense. Dense entries are type-checked before the zero test. |
| RA-2 | With `auto_scale = 1`, the logical (h, J) are pre-normalized by an exact power of two (max \|coef\| in [0.5, 1)). The chain-strength norm, its floor and the autoscale factor therefore stay in O(1) units. The UTC norm is the scaled 2-norm `vmax·√Σ(v/vmax)²`, which neither overflows (1e200) nor underflows (1e-200). The floor is 1 in normalized units, or `min(1, −j_range[0])` with `auto_scale = 0`, never an out-of-scale 1.0. Scaled nonzero entries are clamped into the ranges, fixing the 1-ULP overshoot (`49·(0.9/49)`). The tie-break local field is summed in the samplers' exponent window, so 1e308 terms cancel instead of overflowing. |
| RA-3 | `check_int` and `check_float` accept Python and numpy integer/real scalars, but never bool (including `numpy.bool_`), str or float-for-int. `_ptr_array` requires an integer dtype for integer buffers, with a `[lo, hi]` bound check before the cast, and rejects bool, complex and object for FP64 buffers. `BQM.energy` and `HUBO.energy` take samples through `_spins`: values in {−1, 0, 1} and no `c_int8` wrap; the C side checks the vartype domain. `PhysicalQpuAdapter` validates edges and callback spins strictly, with no `int(...)` pre-coercion. |
| RA-4 | `_coo_of` returns the matrix order of dense and sparse inputs, so zero rows and columns keep their variables. Non-square inputs are rejected. A dense matrix must be a `list` of rows, while a 3-tuple is always COO. Single-pass iterables for h and the COO triple are materialized once. |
| RA-5 | One shared hardware-graph validator, `qisingi::check_hardware_graph`, serves registration and `find_or_cache` (reserved and range rules). `backend_gate` returns `E_UNSUPPORTED` for EXT_PHYSICAL_QPU without a registered callback before any presolve short-circuit. LNS validates its options up front (`qisingi::check_sample_options`), including for `max_lns_iters = 0`. `DWavePhysicalProvider` rejects negative or non-integer qubit IDs and passes spins on unconverted. `Context.set_physical_qpu` is refused while a C call borrows the context; a new `_active` counter, separate from dependents' retain count, prevents C from reading a graph freed mid-callback. Non-`Exception` `BaseException`s (KeyboardInterrupt, SystemExit) are re-raised as themselves. |
| RA-6 | The registered graph's sorted, deduplicated active edges and its hardware hash are computed once at registration (`qisingi::graph_index`), so `embedding_lookup` and `ext_sample` no longer re-sort per call. A caller-supplied graph in `find_or_cache` is still indexed per call. |

**New regression gates:**
- `test_ising_embed.c` `test_audit1_embed`, 47 → 56 gates:
  - RA-5a reserved and j_range.
  - RA-2a at 1e200 (exact ground state) and at 1e-200 with auto_scale = 0.
  - RA-2b at 1e-308, reaching a range edge.
  - RA-2c with J = 49 into [−1.8, 0.9].
  - RA-2a/d with a 1e308 tie on K3/C4.
  - RA-5b and RA-5c.
  - The K3 tie field cannot overflow in summation order, since h is added first and there are only two neighbours. Carbon's C4 star probe remains the direct test of the summation overflow.
- `test_qising.py` `test_audit1_r024d`, 45/55 → 74/90 gates (without/with numpy): RA-1a (6 malformed CSRs × 2 entry points), RA-1b, RA-1c, RA-3a/b/c, RA-4a/c, RA-5d and RA-5e (unregister inside the callback; KeyboardInterrupt).
- Run against the `84a72de` Python package, the new Python gates report 13 failures and then crash at RA-1c.

**Behaviour changes callers can see:**
- EXT with `auto_scale = 1` now always sets `QISING_FLAG_AUTOSCALED` when any coefficient is nonzero; before, it was skipped when s happened to be exactly 1.
- A dense coupler or matrix passed as a tuple of rows is no longer accepted by `BQM`, which needs a `list` (a tuple is COO). `as_csr` still accepts it.
- Integer inputs must be integers: `1.0` for an index or spin now raises `TypeError`.

**Fleet:**
- At `f819a6b`: `20261227T151903Z-laptop-01-…`, `20261227T151905Z-laptop-02-…` and `20261227T151907Z-local-…` all pass.
- At `b5b2fd9` (final): `20261227T153032Z-laptop-01-qising-embed-py-laptop01`, `20261227T153034Z-laptop-02-qising-embed-py-laptop02` and `20261227T153036Z-local-qising-embed-py-air` all pass. The laptop-01 run covers CUDA sm_86, memcheck, stub, UBSan, ASan+LSan, py 3.10 and py-ASan 90/0, CMake and boundaries.
- Suites: core 542/0, solvers 266/0, embed 56/0, cuda 11/0 (stub) and 53/0 (sm_86).
- Python: 3.9 74/0; 3.12, 3.13 and laptop-01 3.10 90/0.
- Static checks: 43 exports, all `qising_*`; header-check clean; check_boundaries passes; links 0 broken.

## Re-audit #1 response (Carbon `7adcb61`: RA1-1–RA1-3 MEDIUM, RA1-NB1 and RA-6 non-blocking)

All fixes are in `bf8af88`. RA-6 was already fixed in `b5b2fd9`: the registered graph is indexed once when it is registered.

| ID | Fix | Where |
|---|---|---|
| RA1-1a | `as_csr` rejects scipy.sparse data whose dtype kind is not `f`, `i` or `u` (bool, complex, object) with `TypeError`. | `py/qising/solvers.py` |
| RA1-1b / b2 | scipy `indptr` / `indices` / `data` (CSR) and `row` / `col` / `data` (COO) go to `_ptr_array` uncast. `_ptr_array` range-checks them, then casts (zero-copy when the dtype already matches). An int64 index ≥ 2^31 now raises `ValueError` instead of wrapping. | `solvers.py`, `py/qising/core.py` `_coo_of` |
| RA1-1c | Monotonicity is checked as `ipb[1:] < ipb[:-1]` instead of `np.diff(ipb) < 0`, which overflowed int64. | `solvers.py` `_csr_ptrs` |
| RA1-2 | The autoscale factor is an exact pair `s = sm·2^se`, the minimum over terms of `frexp(range edge) / frexp(c)`. It never overflows, even for ±1e308 ranges. Terms are applied as `ldexp(c·sm, se)` and clamped into the range. `AUTOSCALED` is set unless the overall caller-to-physical factor `2^-sh·s` is exactly 1. With `auto_scale = 0`, a factor `s < 1` (`se < 1`) gives `E_ARG`. | `ising/src/minorminer_embed.cpp` `ext_sample` |
| RA1-3 | `_schedule_struct` materializes points once with `list(...)` and converts each value with `_abi.check_float`. bool, str and None raise `TypeError`; generators work. | `core.py` |
| RA1-NB1 | The tie-break field's exponent window is computed per spin, from that spin's own largest term, not from the global `max_abs`. | `minorminer_embed.cpp` |

**New gates**
- `test_ising_embed.c` `test_reaudit1_embed`, 5 gates (56 → 61):
  - ±1e308 range: `(64, −16)` scales to `(1e308, −2.5e307)` with `AUTOSCALED` set.
  - Overall factor exactly 1 (`[−64, 64]`): the biases arrive bit-exact and are not flagged.
  - Asymmetric `[−2, 1e300]`: the negative side binds.
  - `auto_scale = 0` in a wide range: the biases pass through exactly.
  - `auto_scale = 0` out of range: `E_ARG`.
- `test_qising.py` `test_reaudit1_r024d` (90 → 99 with numpy, 74 → 78 without):
  - RA1-3: bool, str and None schedule points; generator points.
  - RA1-1c overflowing indptr.
  - RA1-1b2: a duck-typed sparse container with int64 `col` = 2^32.
  - RA1-1a: bool CSR.
  - RA1-1b: CSR int64 indices.
  - A valid scipy CSR still solves.

**Carbon's gate**

| Host | `polemos_r024d.c` | `polemos_r024d.py` | `ra1_extra.c` | `ra1_extra.py` | Sanitizers |
|---|---|---|---|---|---|
| Air (Apple clang, +UBSan; py jaxqml 3.12.0, scipy 1.14.0) | 19/19 | 20/20 | 1/1 | **5/6** (see below) | 0 UBSan |
| laptop-01 (gcc 11.4, ASan+UBSan+LSan, OMP 1 and 4; py scqt_again 3.10.14, scipy 1.10.1, ASan+UBSan preloaded) | 19/19 | 20/20 | 1/1 | **6/6** | 0 ASan/UBSan/LSan |

**RA1-1b2 on Air: a scipy ≥ 1.13 effect in the probe, not a qising path**
- On scipy 1.14, `coo_matrix.col = np.array([0, 2**32 + 1], np.int64)` is cast by scipy's own `coords` setter to the matrix's existing int32 index dtype.
- `bad_coo.col` is therefore already `int32 [0, 1]` before qising is called. The object really is `eye(2)`, so no check in qising can see the out-of-range value.
- Reproduced on Air without qising: `b = sp.coo_matrix(np.eye(2)); b.col = np.array([0, 2**32+1], np.int64); b.col` → `array([0, 1], dtype=int32)`.
- On scipy 1.10 (laptop-01) the int64 array is kept, and the probe passes 6/6.
- The qising-side check holds on every host and scipy version: the in-suite RA1-1b2 gate uses a duck-typed container with int64 indices, independent of scipy.

**Fleet runs (at `bf8af88`, all pass)**
- [20261227T154258Z-laptop-01-qising-embed-py-laptop01](../../../../../runs/20261227T154258Z-laptop-01-qising-embed-py-laptop01/CONTEXT.md)
  - embed 61/0 in the stub, CMake and ASan builds; py 3.10 99/0 and py-ASan 99/0.
- [20261227T154300Z-laptop-02-qising-embed-py-laptop02](../../../../../runs/20261227T154300Z-laptop-02-qising-embed-py-laptop02/CONTEXT.md)
  - embed 61/0 in the test and ASan builds; py3.9 78/0 and py-ASan 3.12 79/0.
- [20261227T154302Z-local-qising-embed-py-air](../../../../../runs/20261227T154302Z-local-qising-embed-py-air/CONTEXT.md)
  - embed 61/0; py3.9 78/0, 3.12 and 3.13 79/0, numpy venv 99/0.

**Other suites:** core 542/0, solvers 266/0 and cuda 11/0 (stub) on all hosts. `make test-asan` passes on laptop-01. check_boundaries passes, the banned-word grep is clean, and links has 0 broken. No GPU code changed, so the sm_86 53/0 result at `0f478de` still stands.
