# `r024c-ising-cuda-kernels` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute immediately after pushing `r024b` (while Carbon audits `r024b`), commit & push when `pass:`, then proceed directly to `r024d`.
- **Sibling Track Firewall:** Zero edits to `include/hyq/*`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/hyq/`, or `libhyq`. `ising/src/gpu_ising.cu` may include CUDA runtime + `cusparse.h` + `cublas_v2.h` + `"qising/core.h"` + `"qising/solvers.h"`; **NEVER** include `cuda_runtime.h`/`cusparse.h`/`cublas_v2.h` inside `include/qising/*.h`! Zero banned words (`epanet|wntr|pump|molecule|orbital`). Never touch `snellius` or the 6 dirty `.gitkeep`s.
- **Owned Deliverables:**
  - `ising/src/gpu_ising.cu` (`nvcc -std=c++17 -arch=sm_86 -lcudart -lcusparse -lcublas`)
  - `ising/src/gpu_stub.c` (clean macOS/CPU stub returning `QISING_E_UNSUPPORTED` when `USE_CUDA=0`)
  - `ising/tests/test_ising_cuda.c` (+ optional standalone `ising/tests/test_coexist_hyq_qising.c` linked dynamically against BOTH `libhyq.so` and `libqising.so` via `dlopen` so zero compile-time header coupling!)
  - CUDA build rules in `ising/Makefile` and root `Makefile` (`HYQ_CUDA=1` builds both `libhyq.so` and `libqising.so`).
- **Inputs (<= 4):** `include/qising/core.h`, `include/qising/solvers.h`, `ising/src/gpu_stub.c`, `_tools/check_boundaries.py`.

## 1. Exact CUDA Runtime & Kernel Contracts (`sm_86`, `3895 MiB` VRAM)
1. **Explicit Stream & Device Isolation:** Create a dedicated non-blocking stream via `cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking)` (or use caller-provided `opts->cuda_stream`), bind BOTH `cusparseSetStream` and `cublasSetStream` to it, NEVER run on legacy default stream `0`, and save/restore caller's `cudaGetDevice()`.
2. **`CUDA_BSB` & `CUDA_DSB` (Simulated Bifurcation):**
   - **Homogenized auxiliary spin $x_{\text{aux},r}$:** represent linear bias $h$ via one auxiliary spin per replica $r \in [0, R)$ (adding $+h_i \phi(x_{\text{aux},r})$ in Euler update and evolving $y_{\text{aux},r}$ with $\sum_i h_i \phi(x_{i,r})$ — zero CSR rebuild!), gauge-inverting output spins $s_{i,r} = \operatorname{sgn}(x_{\text{aux},r})\operatorname{sgn}(x_{i,r})$.
   - **12-step operator-norm spectral scaling:** compute $\sigma_{\max} = \|J_{\text{hom}} v^{(12)}\|_2 / \|v^{(12)}\|_2$ (never Rayleigh $v^T J v$!), set $c_0 = 0.5 / \max(\sigma_{\max}, 10^{-12})$ (guard $\|J_{\text{hom}} v\|_2 == 0 \Rightarrow c_0 = 0$).
   - **Factored SpMM Mode (`factored_cuda_sb == 1`):** contract $U = W \phi(X) \in \mathbb{R}^{m \times R}$, run `cusparseSpMM` $Y = A U$, and **subtract $-A_{pp} w_a^2 \phi(X_{\alpha(p,a),r})$** in the fused broadcast+Euler kernel so hollow-diagonal Ising parity matches explicit $J_{\text{mat}}$ identically!
   - Always compute final reported energies $E(s)$ in **FP64** on host/device; stamp `QISING_FLAG_FP32_DYNAMICS` when inner SB dynamics run in FP32.
3. **`CUDA_PT` (Graph-Colored Parallel Tempering):**
   - Host Welsh–Powell greedy graph coloring partitions independent spin sets; launch one kernel per color class on `ctx->stream` with keyed **Philox-4x32-10** `(seed, sweep, chain, vertex)`, $O(1)$ incremental local-field cache, zero-copy `beta`-index replica swaps every 10 sweeps, auto-calibrated $\beta$-ladder when `<= 0`.
   - Strictly bypass presolve & greedy polish when `mode == QISING_MODE_SAMPLE_DIST`!
4. **Pre-Flight VRAM Guard:** Query `cudaMemGetInfo` + `cusparseSpMM_bufferSize` and verify overflow-checked total bytes `<= min(free_vram - 128 MiB, vram_limit_bytes)` before allocating; return **`QISING_E_MEMORY`** cleanly without poisoning `ctx` or leaking memory.

## 2. Kill Gates (`laptop-01` RTX 3050 Ti `sm_86` + CPU-stub Air/`laptop-02`)
1. Factored $W^T A (W \phi(X))$ vs explicit hollow $J_{\text{mat}}$ trajectory parity: `< 1e-5` (FP32) / `< 1e-12` (FP64) on multi-replica SPD & general test systems.
2. Strong-field homogenized-$h$ gauge invariance: flipping $s_i \to -s_i$ (and $h_i \to -h_i$) yields identical ground energies on frustrated instances where $\|h\|_\infty > 5\|J\|_2$.
3. `CUDA_PT` `SAMPLE_DIST` Boltzmann TVD `< 0.02` vs exact $2^n$ distribution at $N = 12$ + bitwise determinism at equal seed.
4. Synthetic `qising_context_set_vram_limit` triggers clean `QISING_E_MEMORY` with full recovery on the next valid call.
5. **Live coexistence test (`dlopen`):** Run `libhyq.so` `GpuNoiselessSim` AND `libqising.so` `CUDA_DSB` concurrently in the same process on `laptop-01` with zero stream deadlock, zero errors, and exact reference outputs for both!
6. Gset-style Max-Cut benchmark (`G1`–like 800-node sparse graph or generated planted graph): reports solution quality and wall time (`< 50 ms` target for 800-node `CUDA_DSB`).
7. Clean `QISING_E_UNSUPPORTED` CPU stub on Air and `laptop-02`; `compute-sanitizer` (if installed on `laptop-01`) + ASan/UBSan/LSan clean; `check_boundaries.py` `pass`; `links.py` `0 broken`.
