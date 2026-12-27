# `r024a-ising-core-cpu` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute **`r024a` FIRST**, commit & push as soon as `r024a/02_strike/output/check.md` starts with `pass:`, then proceed directly to `r024b` -> `r024c` -> `r024d` while Carbon audits behind you.
- **Sibling Track Firewall (MANDATORY, enforced by `_tools/check_boundaries.py`):** **ZERO edits** to `include/hyq/*.h`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/hyq/`, or `libhyq`. `ising/` and `include/qising/` must NEVER include any `hyq/*` header, bare `"core.h"` (always use `"qising/core.h"`), `Python.h`, `qiskit.h`, `tket`, `qulacs`, or `scaluq`. ZERO banned words (`epanet|wntr|pump|molecule|orbital`). Never stage the 6 dirty `.gitkeep`s; never touch `snellius`.
- **Self-Contained Pure C99/C++17:** Verified fleet has NO `meson`, `ninja`, C++23 (`laptop-01` GCC `11.4.0`), `nanobind`, `dimod`, or `dwave-samplers`. Build standalone `build/libqising.{dylib,so}` via POSIX `Makefile` + `CMakeLists.txt` (`-std=c99` / `-std=c++17`, `-Wall -Wextra -Werror -pedantic`, `-fvisibility=hidden` exporting only `qising_*`).
- **Owned Deliverables:**
  - `include/qising/core.h` (`#include <stddef.h>` and `<stdint.h>` ONLY; compiles clean under strict C99 and C++17!)
  - `ising/src/bqm_hubo.cpp`, `ising/src/presolve_qpbo.cpp`, `ising/src/samplers_cpu.cpp`, `ising/src/gpu_stub.c`
  - `ising/Makefile`, `ising/CMakeLists.txt`, `ising/tests/test_ising_core.c`
  - Sibling `libqising.{dylib,so}` targets + `include/qising/*.h` header-syntax check in root `Makefile` and `CMakeLists.txt` (do NOT modify `libhyq` build targets!)
- **Inputs (<= 4):** `_tools/check_boundaries.py`, root `Makefile`, root `CMakeLists.txt`, `_shared/traps.md` (`#30/#32/#33/#35/#38/#47/#49`).

## 1. Exact C99 ABI (`include/qising/core.h`, `QISING_ABI = 1`)
- Canonical Hamiltonian & bijection:
  $$E(s) = E_0 + \sum_{i=0}^{n-1} h_i s_i + \sum_{0 \le i < j < n} J_{ij} s_i s_j, \qquad s_i = 2 x_i - 1 \in \{-1, +1\}, \quad x_i = \frac{1 + s_i}{2} \in \{0, 1\}.$$
- Version, errors, and flags:
  - `#define QISING_ABI 1`, `int32_t qising_abi_version(void);`
  - `QISING_OK=0`, `QISING_E_ARG=-1`, `QISING_E_UNSUPPORTED=-2`, `QISING_E_NUMERIC=-3`, `QISING_E_BACKEND=-4`, `QISING_E_BUDGET=-5`, `QISING_E_MEMORY=-6`, `QISING_E_EMBED=-7`.
  - `QISING_FLAG_PRESOLVED (1u<<0)`, `QUADRATIZED (1u<<1)`, `EMBEDDED (1u<<2)`, `AUTOSCALED (1u<<3)`, `FP32_DYNAMICS (1u<<4)`, `IC0_SHIFTED (1u<<5)`, `EXACT_REF (1u<<6)`, `LINE_SEARCH (1u<<7)`.
- `struct_size` + explicit LP64 8-byte alignment padding (`int32_t reserved;`) on `qising_sample_options_t`, `qising_hw_schedule_t`, `qising_hardware_graph_t`, `qising_gpu_info_t`, with `qising_*_init()` defaults; reject `struct_size not in {0, sizeof(T)}` with `QISING_E_ARG`.
- Backends (`qising_backend_e`): `CPU_SA=0`, `CPU_TABU=1`, `CPU_SQA_PIMC=2`, `CUDA_BSB=3`, `CUDA_DSB=4`, `CUDA_PT=5`, `EXT_PHYSICAL_QPU=6`, `REF_KRYLOV_FP64=7`. Modes (`qising_exec_mode_e`): `QISING_MODE_OPTIMIZE=0`, `QISING_MODE_SAMPLE_DIST=1`.
- Functions: `qising_context_{create,destroy,last_error,set_physical_qpu_callback,set_vram_limit}`, `qising_bqm_{create_ising_coo,create_qubo_coo,update_linear_and_offset,eval_energy,destroy}`, `qising_hubo_{create,eval_energy,to_bqm_rosenberg,destroy}`, `qising_embedding_find_or_cache` (stub returning `QISING_E_UNSUPPORTED` until `r024d`), `qising_sample_{bqm,hubo}`, `qising_sampleset_free`, `qising_gpu_probe`.
- Note: Overflow-guard all `a * b` allocations (`b > SIZE_MAX / a -> QISING_E_MEMORY`), enforce `n_vars <= (INT32_MAX - 2) / 2`, catch all C++ exceptions inside `extern "C"`, guard `qising_context_last_error(NULL)`, store `flags`, `vars_fixed_presolve`, `chain_break_fraction`, `mean_accept_rate`, `min_energy`, `wall_time_sec` on `qising_sampleset_t`, and always preserve exact FP64 `offset_E0`! Never mutate caller `const` buffers.

## 2. Exact Math & Algorithmic Contracts
1. **BQM / HUBO IR (`bqm_hubo.cpp`):** Upper-triangular COO + symmetric CSR + canonical 64-bit `topology_hash` over `(n, row_ptr, col_ind)` (no `(h, J)` magnitudes, no heap pointers, Trap `#49`). Lossless QUBO↔Ising conversion accumulating exact `offset_E0`. Merge duplicate couplers/monomials (`q_i^2=q_i` binary, `s_i^2=1` Ising); reject non-finite values & out-of-range indices. Rosenberg quadratization: require `penalty_safety > 0` (reject `<= 0` with `QISING_E_ARG`, **never** `strength=0`), $\Lambda_{uv} = \text{penalty\_safety} \sum_{t \ni \{u,v\}} |c_t| + \epsilon$ (default `1.25`), stamp `QISING_FLAG_QUADRATIZED`.
2. **Boros–Hammer–Sun QPBO Roof-Duality Presolve (`presolve_qpbo.cpp`):**
   - $(2n+2)$-node directed flow network $V = \{S, T\} \cup \{v_i, \bar{v}_i\}_{i=0}^{n-1}$ with exact skew-symmetric arcs ($h_i > 0$: $S \to v_i, \bar{v}_i \to T$; $h_i < 0$: $v_i \to T, S \to \bar{v}_i$; $J_{ij} < 0$: $v_i \leftrightarrow v_j, \bar{v}_i \leftrightarrow \bar{v}_j$; $J_{ij} > 0$: $\bar{v}_i \leftrightarrow v_j, v_i \leftrightarrow \bar{v}_j$).
   - **Mandatory post-Dinic residual symmetrization:** $c_f^{\text{sym}}(u \to w) = \frac{1}{2}(c_f(u \to w) + c_f(\bar{w} \to \bar{u}))$ before extracting strong persistence / Tarjan SCCs! Pre-scale by $M = \max(|h|, |J|)$ (short-circuit `0` fixed if $M == 0$); threshold open arcs at `64 * DBL_EPSILON * M`.
   - Exact fold-back counting fixed–fixed pairs **once** into $E_0'$, handle $n_{\text{rem}} == 0$ cleanly without sweeps.
   - **STRICT `QISING_MODE_SAMPLE_DIST` BYPASS:** unconditionally skip QPBO (`vars_fixed_presolve = 0`, `QISING_FLAG_PRESOLVED` unset) even if `use_presolve == 1`, and evaluate native $k$-local hypergraph energy directly for HUBO in `SAMPLE_DIST`.
3. **Deterministic CPU Samplers (`samplers_cpu.cpp`):**
   - **`CPU_SA`:** Auto-calibrated geometric $\beta$-ladder from 64 random states' 5th/95th nonzero single-flip $|\Delta E|$ percentiles when `beta_min/beta_max <= 0`; $O(\text{deg})$ incremental local field $F_k = h_k + \sum_\ell J_{k\ell} s_\ell$.
   - **`CPU_TABU`:** MST2-style multi-start tabu search with tenure + aspiration.
   - **`CPU_SQA_PIMC`:** $P \ge 1$ periodic Trotter slices (`trotter_slices`, default `16`); **1D Swendsen–Wang worldline cluster updates** along each spin's Trotter ring with $p_{\text{bond}} = 1 - \tanh(\beta\Gamma/P) = \frac{2}{e^{2x}+1}$ (zero $\ln\tanh$ singularity as $\Gamma \to 0^+$, guard $P == 1 \Rightarrow K_\perp = 0$!). In `OPTIMIZE`: anneal $\Gamma \to 0$ and take $\arg\min_\tau E_{\text{cl}}(s_{:,\tau})$. In **`SAMPLE_DIST`**: hold $(\beta, \Gamma)$ constant across burn-in + thinning and read out **fixed slice $\tau = 0$** (never $\arg\min_\tau$!).
   - **Mode-gated 1-flip greedy polish:** run ONLY when `mode == QISING_MODE_OPTIMIZE && greedy_polish == 1` (never in `SAMPLE_DIST`).
   - **Thread-count-invariant RNG:** SplitMix64 keyed per `(base_seed, read_id)` so outputs are bitwise identical across `OMP_NUM_THREADS=1, 4, 16`.
   - **`gpu_stub.c`:** Clean pure-C99 stub returning `QISING_E_UNSUPPORTED` for `CUDA_BSB`/`CUDA_DSB`/`CUDA_PT` and zeroed `qising_gpu_info_t` (`available = 0`) until `r024c`.

## 3. Kill Gates & 3-Host Verification (`ising/tests/test_ising_core.c`)
1. Brute-force $2^n$ exact ground-state parity ($n \le 18$, including exact `offset_E0`) across frustrated Ising, QUBO, and $d \in \{3, 4\}$ HUBO (both native hypergraph and Rosenberg quadratization; confirm `penalty_safety <= 0` rejected with `QISING_E_ARG`).
2. QPBO roof-duality fixes planted strong-autarky spins, preserves exact ground energy after fold-back, handles $n_{\text{rem}} == 0$ and $M == 0$, and enforces `vars_fixed_presolve == 0` in `SAMPLE_DIST`.
3. `CPU_SQA_PIMC` `SAMPLE_DIST` TVD `< 0.02` against exact $2^n \times 2^n$ $\mathrm{diag}(e^{-\beta\hat{H}})/Z$ on 6Q TFIM across $\Gamma \in \{0.0, 0.5, 2.0\}$ (including $P = 1$ and $\Gamma \to 0^+$ limit, zero `NaN`).
4. `CPU_SA` `SAMPLE_DIST` Boltzmann KL `< 0.02` at $N = 12$ (confirming greedy polish is skipped even if `greedy_polish == 1`).
5. Bitwise invariance across `OMP_NUM_THREADS=1, 4, 16` at identical seed.
6. Build & ASan/UBSan/LSan clean on **Air** (UBSan), **`laptop-01`** (GCC 11.4 + ASan/UBSan/LSan + OpenMP), and **`laptop-02`** (Apple Clang 21 + ASan/UBSan); `_tools/check_boundaries.py` `pass`; `_tools/links.py` `0 broken`.
