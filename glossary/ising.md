# Glossary Card — `qising` (`QISING_ABI = 1`)

Source-verified reference card for the standalone sibling Ising / QUBO / HUBO annealing library (`QISING_ABI = 1`, zero `hyq` coupling, `43/43` exported symbols strictly `qising_*`).

**Primary sources:** [include/qising/core.h](../include/qising/core.h) · [include/qising/solvers.h](../include/qising/solvers.h) · [py/qising/__init__.py](../py/qising/__init__.py) · [py/qising/_abi.py](../py/qising/_abi.py) · [py/qising/core.py](../py/qising/core.py) · [py/qising/solvers.py](../py/qising/solvers.py) · [py/qising/providers/__init__.py](../py/qising/providers/__init__.py) · [wiki/12](../wiki/12-ising-qubo-hubo-and-dwave-annealing.md)

---

## 1. Status Codes (`include/qising/core.h:39-46`)

| Macro | Value | Meaning |
|---|---:|---|
| `QISING_OK` | `0` | Success (`>= 0`) |
| `QISING_E_ARG` | `-1` | Invalid argument / malformed input / bad `struct_size` |
| `QISING_E_UNSUPPORTED` | `-2` | Backend or feature not available (e.g., CUDA on `USE_CUDA=0`) |
| `QISING_E_NUMERIC` | `-3` | Overflow, non-finite intermediate, or non-positive curvature/diagonal |
| `QISING_E_BACKEND` | `-4` | Backend, callback, or internal failure |
| `QISING_E_BUDGET` | `-5` | Time / iteration budget exhausted |
| `QISING_E_MEMORY` | `-6` | Allocation failure, size overflow, or VRAM guard exceeded |
| `QISING_E_EMBED` | `-7` | Minor-embedding failure |

## 2. Provenance Flags (`include/qising/core.h:49-56`)

| Macro | Bit | Meaning |
|---|---|---|
| `QISING_FLAG_PRESOLVED` | `1u << 0` | QPBO roof-duality presolve ran |
| `QISING_FLAG_QUADRATIZED` | `1u << 1` | HUBO reduced by Rosenberg quadratization |
| `QISING_FLAG_EMBEDDED` | `1u << 2` | Minor-embedded on hardware graph |
| `QISING_FLAG_AUTOSCALED` | `1u << 3` | Coefficients rescaled to `h_range` / `j_range` (0-ULP clamped) |
| `QISING_FLAG_FP32_DYNAMICS` | `1u << 4` | Inner SB dynamics ran in FP32 (final energies always FP64) |
| `QISING_FLAG_IC0_SHIFTED` | `1u << 5` | `IC(0)` needed a Manteuffel diagonal shift |
| `QISING_FLAG_EXACT_REF` | `1u << 6` | FP64 Krylov reference result (`REF_KRYLOV_FP64`) |
| `QISING_FLAG_LINE_SEARCH` | `1u << 7` | Opt-in continuous line search was used (`use_line_search = 1`) |

## 3. Enums (`include/qising/core.h:59-78`, `include/qising/solvers.h:16-38`)

| Enum | Values |
|---|---|
| `qising_backend_e` | `QISING_BACKEND_CPU_SA = 0`, `CPU_TABU = 1`, `CPU_SQA_PIMC = 2`, `CUDA_BSB = 3`, `CUDA_DSB = 4`, `CUDA_PT = 5`, `EXT_PHYSICAL_QPU = 6`, `REF_KRYLOV_FP64 = 7` |
| `qising_exec_mode_e` | `QISING_MODE_OPTIMIZE = 0`, `QISING_MODE_SAMPLE_DIST = 1` (bypasses presolve & polish) |
| `qising_vartype_e` | `QISING_VARTYPE_SPIN = 0` (`-1/+1`), `QISING_VARTYPE_BINARY = 1` (`0/1`) |
| `qising_matrix_type_e` | `QISING_MATRIX_GENERAL = 0` ($\frac{1}{2}\|Ax - b\|^2$), `QISING_MATRIX_SPD = 1` ($\frac{1}{2}x^T A x - b^T x$) |
| `qising_precond_e` | `QISING_PRECOND_NONE = 0`, `JACOBI = 1`, `IC0 = 2` (`REF_KRYLOV_FP64` only; Ising path uses Jacobi) |
| `qising_encoding_e` | `QISING_ENC_BALANCED_BINARY = 0` ($2 \le B \le 53$, exact `0.0` at all `-1`), `QISING_ENC_EQUAL_WEIGHT = 1` ($B \ge 1$, exact ternary `{-1, 0, +1}` at `B = 2`) |

## 4. Opaque Handles & Versioned LP64 Structs

**Opaque handles:** `qising_context_t`, `qising_bqm_t`, `qising_hubo_t`, `qising_embedding_t` (`include/qising/core.h:81-84`), `qising_linsolver_t` (`include/qising/solvers.h:40`).

**Verified LP64 sizes** (checked at runtime by `py/qising/_abi.py:_layout_check()`):

| Struct | LP64 bytes | Key fields & defaults |
|---|---:|---|
| `qising_sample_options_t` | `152` | `struct_size`, `backend=0`, `mode=0`, `num_reads=10`, `num_sweeps=1000`, `seed=0`, `beta_min=0`, `beta_max=0`, `beta=1`, `gamma=1`, `gamma_start=0`, `gamma_end=0`, `penalty_safety=1.25`, `chain_kappa=1.0`, `trotter_slices=16`, `use_presolve=0`, `greedy_polish=1`, `tabu_tenure=0`, `tabu_restarts=4`, `num_threads=0`, `burn_in_sweeps=256`, `thin_sweeps=4`, `num_chains=0`, `auto_scale=1`, `pt_num_replicas=0`, `reserved=0`, `cuda_stream=NULL` |
| `qising_hw_schedule_t` | `56` | `struct_size`, `num_points=0`, `reserved=0`, `time_us`, `s_frac`, `annealing_time_us=20.0`, `programming_thermalization_us=1000.0`, `readout_thermalization_us=0.0` |
| `qising_hardware_graph_t` | `80` | `struct_size`, `num_qubits`, `num_edges`, `edges`, `qubit_active`, `h_range=[-4, 4]`, `j_range=[-1, 1]`, `hardware_id_hash=0`, `topology_family` (`0` generic, `1` chimera, `2` pegasus, `3` zephyr), `reserved=0` |
| `qising_gpu_info_t` | `304` | `struct_size`, `available`, `device_count`, `device_id`, `cc_major`, `cc_minor`, `reserved=0`, `total_vram_bytes`, `free_vram_bytes`, `name[256]` |
| `qising_sampleset_t` | `80` | `num_reads`, `num_vars`, `vartype`, `backend`, `mode`, `vars_fixed_presolve`, `flags`, `reserved`, `samples`, `energies`, `min_energy`, `chain_break_fraction`, `mean_accept_rate`, `wall_time_sec` |
| `qising_linsolve_options_t` | `208` | `struct_size`, `inner_sample_opts`, `matrix_type=0`, `precond=1`, `encoding=0`, `bits_per_var=8`, `max_outer_iters=20`, `use_line_search=0`, `factored_cuda_sb=0`, `reserved=0`, `rel_tol=1e-10`, `atol=0.0` |
| `qising_linsolve_stats_t` | `72` | `struct_size`, `status` (`0` converged, `1` budget/collapse, `< 0` error), `outer_iters`, `flags`, `num_logical_spins`, `num_couplers`, `rel_residual`, `final_box_delta`, `min_ising_energy`, `mean_accept_rate`, `wall_time_sec` |

**Callback typedef (`include/qising/core.h:154-163`):** `qising_physical_qpu_fn(user, n_phys, h_phys, n_couplers, coupler_uv, j_phys, schedule, num_reads, seed, spins_out) -> int32_t` (caller thread only, never inside OpenMP).

## 5. All 43 Exported C99 Functions (`nm -gU build/libqising.dylib`)

### `include/qising/core.h` (31 functions)

- **ABI & struct initializers (5):** `qising_abi_version`, `qising_sample_options_init`, `qising_hw_schedule_init`, `qising_hardware_graph_init`, `qising_gpu_info_init`
- **GPU probe & sampleset (2):** `qising_gpu_probe`, `qising_sampleset_free`
- **Context (5):** `qising_context_create`, `qising_context_destroy`, `qising_context_last_error`, `qising_context_set_vram_limit`, `qising_context_set_physical_qpu_callback`
- **BQM (9):** `qising_bqm_create_ising_coo`, `qising_bqm_create_qubo_coo`, `qising_bqm_update_linear_and_offset`, `qising_bqm_eval_energy`, `qising_bqm_get_info`, `qising_bqm_export_ising`, `qising_bqm_export_qubo`, `qising_bqm_presolve_qpbo`, `qising_bqm_destroy`
- **HUBO (4):** `qising_hubo_create`, `qising_hubo_eval_energy`, `qising_hubo_to_bqm_rosenberg`, `qising_hubo_destroy`
- **Embedding (4):** `qising_embedding_find_or_cache`, `qising_embedding_stats`, `qising_embedding_get_info`, `qising_embedding_get_chain`
- **Sampling (2):** `qising_sample_bqm`, `qising_sample_hubo`

### `include/qising/solvers.h` (12 functions)

- **Initializers (2):** `qising_linsolve_options_init`, `qising_linsolve_stats_init`
- **Two-phase linear solver (5):** `qising_linsolver_create`, `qising_linsolver_destroy`, `qising_linsolver_analyze_csr`, `qising_linsolver_get_topology`, `qising_linsolver_solve_csr`
- **Encoding helpers (3):** `qising_linsolve_encode_bqm`, `qising_linsolve_reencode_rhs`, `qising_linsolve_decode`
- **Binary LS & LNS (2):** `qising_solve_binary_least_squares_csr`, `qising_solve_bqm_lns`

## 6. Python API (`py/qising/` & `py/qising/providers/`)

**Top-level exports ([py/qising/__init__.py](../py/qising/__init__.py)):**
- Constants & maps: `QISING_ABI`, `BACKENDS`, `MODES`, `VARTYPES`, `MATRIX_TYPES`, `PRECONDS`, `ENCODINGS`, `FLAG_PRESOLVED`, `FLAG_QUADRATIZED`, `FLAG_EMBEDDED`, `FLAG_AUTOSCALED`, `FLAG_FP32_DYNAMICS`, `FLAG_IC0_SHIFTED`, `FLAG_EXACT_REF`, `FLAG_LINE_SEARCH`
- Functions: `abi_version`, `gpu_info`, `sample_options`, `sample`, `embedding`, `as_csr`, `linsolve_options`, `solve_linear`, `binary_least_squares`, `lns`
- Classes: `Handle` (borrow-counted base), `Context`, `BQM`, `HUBO`, `SampleSetResult`, `PhysicalQpuAdapter`, `QisingError`, `QisingCallbackError`, `Csr`, `LinearSolver`, `LinsolveResult`

**CTypes mirrors & guards ([py/qising/_abi.py](../py/qising/_abi.py)):** `SampleOptions`, `HwSchedule`, `HardwareGraph`, `GpuInfo`, `SampleSet`, `LinsolveOptions`, `LinsolveStats`, `PHYSICAL_QPU_FN`, `STATUS_NAMES`, `FLAG_NAMES`, `TOPOLOGY_FAMILIES`, `check_int`, `check_float`, `check_choice`, `fill_struct`.

**Providers ([py/qising/providers/__init__.py](../py/qising/providers/__init__.py)):**
- `DWavePhysicalProvider` (`dwave_physical.py`): wraps raw `dwave.system.DWaveSampler` (or injected mock) behind `EXT_PHYSICAL_QPU`; properties `embed_calls`, `cache_hits`; methods `sample`, `embedding`.
- `LeapHybridProvider` (`leap_hybrid.py`): one-shot passthrough for `kind` in `{"bqm", "cqm", "nl"}`; returns `HybridResult` (`samples`, `energies`, `info`, `raw`, `lowest()`).
- `MockDWaveTransport`, `ZephyrGraph`, `zephyr_graph` (`mock_dwave.py`): deterministic offline Zephyr generator with yield defects and strict `h_range`/`j_range = [-2, 1]` checks backed by `libqising` CPU samplers.
