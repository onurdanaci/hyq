---
title: "qising CUDA Backends & CPU Stub"
description: "Stream-isolated CUDA_BSB, CUDA_DSB, factored SpMM, Welsh-Powell colored CUDA_PT, 128 MiB VRAM guard, and USE_CUDA=0 stub"
type: object
cluster: ising
universe: live
status: verified
entity: ising/src/gpu_ising.cu
---

# `gpu_ising.cu` & `gpu_stub.c`

Optional CUDA annealing backends (`r024c`) compiled only when `USE_CUDA=1`; CPU-only builds link `ising/src/gpu_stub.c` with zero CUDA dependencies.

## Why this shape
Using a dedicated `cudaStreamNonBlocking` stream (never legacy stream `0`), checking VRAM with a `128 MiB` reserve before allocation, and keeping `cusparse.h`/`cublas_v2.h` strictly inside `ising/src/gpu_ising.cu` lets `libqising.so` coexist in the same process as `libhyq.so` without interference.

## Shape
- **Stream isolation & VRAM guard:** `Session` creates a non-blocking stream via `cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking)` (`ising/src/gpu_ising.cu:121`, `ising/src/gpu_ising.cu:150`). `kReserve = 128ull << 20` (`ising/src/gpu_ising.cu:104`) enforces pre-flight `cudaMemGetInfo` + `cusparseSpMM_bufferSize` (`ising/src/gpu_ising.cu:558-562`).
- **Exponent window & operator-norm `c0`:** `exp2` scaling keeps coefficients in `[-960, 960]` (`ising/src/gpu_ising.cu:228-233`). `spectral_c0` (`ising/src/gpu_ising.cu:311`) drives 12-step FP64 power iteration for both explicit (`c0_explicit`, `ising/src/gpu_ising.cu:336`) and factored (`c0_factored`, `ising/src/gpu_ising.cu:350`) SB.
- **SB kernels (`CUDA_BSB` / `CUDA_DSB` / factored SpMM):** `sb_init`, `sb_update_explicit`, `sb_update_factored`, `sb_contract_U`, `sb_update_aux` (`ising/src/gpu_ising.cu:384-465`); deterministic `CUSPARSE_SPMM_CSR_ALG1` (`ising/src/gpu_ising.cu:501`); host FP64 1-flip `polish` / `polish_factored` (`ising/src/gpu_ising.cu:630`, `ising/src/gpu_ising.cu:659`).
- **Welsh–Powell `CUDA_PT`:** Host `welsh_powell` greedy coloring (`ising/src/gpu_ising.cu:822`) builds independent sets and per-color pull CSRs (`ising/src/gpu_ising.cu:952-967`). Kernels `pt_init`, `pt_fields`, `pt_sweep_color` (Glauber heat-bath conditional Gibbs flips, `ising/src/gpu_ising.cu:719-724`), `pt_pull` (`ising/src/gpu_ising.cu:742`), `pt_energy` (`ising/src/gpu_ising.cu:758`), `pt_swap` (`ising/src/gpu_ising.cu:773`), `pt_collect` (`ising/src/gpu_ising.cu:791`), `pt_best` (`ising/src/gpu_ising.cu:802`) use stateless Philox-4x32-10 (`ising/src/gpu_ising.cu:180`).
- **Internal dispatch & stub:** `qisingi_gpu_sample`, `qisingi_gpu_sample_factored`, `qisingi_gpu_probe` (`ising/src/gpu_ising.cu:1078`, `ising/src/gpu_ising.cu:1139`, `ising/src/gpu_ising.cu:1218`). CPU-only fallback `gpu_stub.c` returns `available = 0` and `QISING_E_UNSUPPORTED` (`ising/src/gpu_stub.c:27`, `ising/src/gpu_stub.c:35`).

Citations: `ising/src/gpu_ising.cu:104`, `ising/src/gpu_ising.cu:150`, `ising/src/gpu_ising.cu:180`, `ising/src/gpu_ising.cu:233`, `ising/src/gpu_ising.cu:311`, `ising/src/gpu_ising.cu:384`, `ising/src/gpu_ising.cu:427`, `ising/src/gpu_ising.cu:501`, `ising/src/gpu_ising.cu:558`, `ising/src/gpu_ising.cu:630`, `ising/src/gpu_ising.cu:719`, `ising/src/gpu_ising.cu:822`, `ising/src/gpu_ising.cu:1078`, `ising/src/gpu_ising.cu:1139`, `ising/src/gpu_ising.cu:1218`, `ising/src/gpu_stub.c:27`, `ising/src/gpu_stub.c:35`

## Connected to
- **called by:** [bqm-hubo](bqm-hubo.md) (`qising_sample_bqm`/`hubo`), [solvers-lns](solvers-lns.md) (`factored_cuda_sb`)
- **looks-like-but-is-not:** `sim/src/gpu_sim.cu` (gate-model FP64 simulation kernels in `hyq`)

## If you change this
- **Hits:** `ising/src/gpu_ising.cu`, `ising/src/gpu_stub.c`, `ising/tests/test_ising_cuda.c`, `ising/tests/test_coexist_hyq_qising.c`.
- **Does not hit:** `include/qising/*.h` (no CUDA headers leak into public ABI), `sim/`.

## Surfaces
| Surface | Role |
|---|---|
| `ising/src/gpu_ising.cu` | CUDA kernels (`nvcc -arch=sm_86`) |
| `ising/src/gpu_stub.c` | `USE_CUDA=0` fallback |
| `ising/tests/test_ising_cuda.c` | verifies SB/factored/PT/VRAM/TVD |

## See
- Sources: [ising/src/gpu_ising.cu](../../../ising/src/gpu_ising.cu), [ising/src/gpu_stub.c](../../../ising/src/gpu_stub.c), [wiki/12](../../../wiki/12-ising-qubo-hubo-and-dwave-annealing.md)
