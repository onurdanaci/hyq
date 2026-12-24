# `r021a-sim-gpu-cuda-py` — `01_brief` (Assigned to Claude Opus Hitman)

- **Architect:** Carbon (High, `84518e48`) · **Strike (`02_strike`):** Claude Opus Hitman · **Auditor (`03_polemos`):** Carbon (High)
- **Target GPU Host (Tailscale, NEVER `snellius`!):** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`):
  - **GPU:** `NVIDIA GeForce RTX 3050 Ti Laptop GPU`, **Ampere `sm_86`**, **`4096 MiB` VRAM (`3889 MiB` free)**, Driver `550.144.03`.
  - **CUDA:** `/usr/local/cuda/bin/nvcc` `12.4.99`, `/usr/local/cuda/lib64` (`libcudart`, `libcublas`, `libcufft`), `/usr/local/cuda/bin/compute-sanitizer` (NO cuQuantum).
  - **CPU/Python:** 16 threads, 15 GiB RAM, `g++ 11.4.0` + OpenMP (no `cmake`, no `clang++`), `~/miniconda3/envs/scqt_again/bin/python` (`Python 3.10.14`, `numpy 1.24.2`, `scipy 1.10.1`).
- **Frozen ABI:** **ZERO edits** to `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa}.h` or `py/hyq/_abi.py`.
- **Allowed write scope (disjoint from parallel `r021b` Wave 1!):**
  - `include/hyq/gpu.h` (new additive header)
  - `sim/src/{sim_gpu_iface.h, gpu_stub.c, gpu_kernels.cu, hyq_sim.cpp}`
  - `Makefile`, `sim/Makefile`, `_tools/check_boundaries.py`
  - `py/hyq/{gpu.py, __init__.py}`
  - `sim/tests/{test_gpu.c, bench_gpu.c}`, `py/tests/test_gpu.py`
  - `agent_notebook/rounds/r021a-sim-gpu-cuda-py/02_strike/output/`, `runs/` + `runs/_index.md`

---

## 1. Public Additive Header (`include/hyq/gpu.h`, includes ONLY `"sim.h"`)

```c
#ifndef HYQ_GPU_H
#define HYQ_GPU_H
#include "sim.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    size_t   struct_size;       /* sizeof(hyq_gpu_info) == 176 on LP64 */
    int32_t  available;         /* 1 if CUDA enabled & device_id usable, else 0 */
    int32_t  device_count;      /* >= 0 (0 on CPU-only build) */
    int32_t  device_id;
    int32_t  compute_major;
    int32_t  compute_minor;
    int32_t  reserved;          /* explicit LP64 pad at offset 28 (always 0) */
    uint64_t total_vram_bytes;  /* offset 32 */
    uint64_t free_vram_bytes;   /* offset 40 */
    char     name[128];         /* offset 48, NUL-terminated */
} hyq_gpu_info;

int32_t      hyq_gpu_available(void);
int          hyq_gpu_query(int32_t device_id, hyq_gpu_info *out);
hyq_backend *hyq_sim_gpu_noiseless_new(int32_t method, int32_t device_id, uint64_t seed);
hyq_backend *hyq_sim_gpu_noisy_new(const hyq_hardware *hw, const hyq_sim_options *opts,
                                   hyq_compile_fn compile_cb, void *compiler,
                                   int32_t device_id, uint64_t seed);
#ifdef __cplusplus
}
#endif
#endif
```
- **`hyq_gpu_query`:** Reject `out == NULL`, `(struct_size != 0 && struct_size != sizeof(hyq_gpu_info))`, or `device_id < 0` with `HYQ_E_ARG`. If `device_count == 0` and `device_id == 0`: zero `*out`, set `struct_size`, return **`HYQ_OK`** (`available = 0`); if `device_id > 0`, return `HYQ_E_ARG`. If `device_count > 0`, save & restore caller's current CUDA device (`cudaGetDevice` / `cudaSetDevice`), clear sticky errors.
- **Constructors:** `noiseless` accepts `{NATIVE_SV, PTM_PAULI, SUPEROP_2N}`; `noisy` accepts `{PTM_PAULI, SUPEROP_2N, TRAJECTORIES}`. Return `NULL` on CPU-only build, bad `device_id`, or unsupported method/args. Sticky calibration checks (`HYQ_E_CALIBRATION`) match CPU.

## 2. Host/GPU Architecture (Zero Noise-Math Duplication)
- Keep ALL calibration, CP floor math, `Plan`, `ptm_build`, `so_build`/`so_compress`, `traj_build`, `expect_ro`, `Sampler`, and honesty flags on the **host** (`sim/src/hyq_sim.cpp`).
- Define pure-C99 POD interface **`sim/src/sim_gpu_iface.h`** (no `std::vector` across `g++`/`nvcc`/`c99`!) implemented by `sim/src/gpu_kernels.cu` (`USE_CUDA=1`) or `sim/src/gpu_stub.c` (macOS / `HYQ_CUDA=0` / no `nvcc`):
  - `hyq_gpu_ctx_create`, `hyq_gpu_ctx_destroy`, `hyq_gpu_ctx_set_vram_limit` (test hook exported as `hyq_gpu__set_vram_limit_for_test` — not in public header)
  - `hyq_gpu_sv_run` + `hyq_gpu_sv_sample_chunk` (`1..26Q`, `<= 1024 MiB`, chunked `key4` binary-search CDF)
  - `hyq_gpu_ptm_run` (`1..13Q`, `<= 512 MiB`, streams `smp in [0, ns)`, `<= 64 KiB` D2H readout)
  - `hyq_gpu_superop_run` (`1..13Q`, `<= 1024 MiB`, upper-triangle CSR `k=5` + `16x16` Hermitian mirror, `<= 64 KiB` D2H)
  - `hyq_gpu_traj_chunk` (`1..24Q`, host-identical `__device__` SplitMix64 `key6`/`u01`, walker + dynamic batch `B in [1, 256]` sized from live VRAM, lazy 1Q `d_pend[B][24][4]` flushing non-unitary jumps immediately per `r014` BLOCKER-01)
- **CRITICAL coalescing rule:** Pad active-qubit groups `act` from the **lowest unused qubits `q = 0, 1, 2, ...` ascending** on GPU (contiguous 128B GDDR6 warp loads!).
- **Persistent workspace & VRAM guard:** Reuse `d_main`, `d_acc`, `d_scratch`, CUDA stream across calls. Before every growth check live `cudaMemGetInfo` (or test limit override) with **`128 MiB` reserve**; return **`HYQ_E_MEMORY (-6)`** cleanly (and clear sticky CUDA errors) instead of crashing.

## 3. Build System & Firewalls
- **`_tools/check_boundaries.py`:** Add `.cu`, `.cuh` to `CODE_EXTS`; forbid `gpu.h` and `cuda_runtime.h` in `core`, `opt`, `alg`, `compile`, `cal` (only `sim/` may include them).
- **`Makefile` & `sim/Makefile`:** Add `include/hyq/gpu.h` to `build/header_check.stamp`. Auto-probe `nvcc`:
  ```makefile
  NVCC ?= $(shell command -v nvcc 2>/dev/null || ([ -x /usr/local/cuda/bin/nvcc ] && echo /usr/local/cuda/bin/nvcc))
  HYQ_CUDA ?= auto
  CUDA_ARCH ?= -arch=sm_86
  ```
  - Link CUDA builds with **`-L$(CUDA_LIBDIR) -Wl,-rpath,$(CUDA_LIBDIR) -lcudart`** so `ctypes.CDLL` needs no `LD_LIBRARY_PATH`.
  - `test_sim_asan` links `src/gpu_stub.c` (avoids GCC ASan shadow-gap clash with NVIDIA UVA).
  - Add targets: `test-gpu`, `bench-gpu`, `test-gpu-memcheck` (`/usr/local/cuda/bin/compute-sanitizer --tool memcheck`).

## 4. Python Wrapper (`py/hyq/gpu.py`, re-exported in `py/hyq/__init__.py`)
- Stdlib-only. Local `HyqGpuInfo(ctypes.Structure)` asserting `sizeof == 176` at import.
- Public API: `GpuInfo` (frozen dataclass), `gpu_available() -> bool`, `gpu_info(device_id=0) -> GpuInfo`, `GpuNoiselessSim(method=HYQ_SIM_NATIVE_SV, device_id=0, seed=1)`, `GpuNoisySim(hw, compiler=None, device_id=0, seed=1, **sim_options)` (Trap `#38` borrow-counting on `compiler`, `_abi.COMPILER_RUN_ADDR` direct callback).

## 5. Hard Kill Gates (`G1`–`G6`)
- **G1 (Portability & Firewalls):** `make clean && make all && make test && make test-py && make check-icm` passes on macOS `Air` (`laptop-02` too) AND on `laptop-01` with `HYQ_CUDA=0`. `check_boundaries.py` `pass`.
- **G2 (FP64 Parity `<= 1e-12`):** On `laptop-01` RTX 3050 Ti, GPU vs CPU `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N` agree within `<= 1e-12` across all 18 gates, folds `{1, 3, 5}`, `DEPOL_FIRST`/`THERMAL_FIRST`/`DIRECT_PTM`, `CORRELATED`/`LOCAL` 2Q depol, `OVERROT_XY/Z`, `TWIRL_2Q` (`twirl_samples` 0 & 4), `DD_PULSE`, asymmetric readout.
- **G3 (Deterministic Sampling & Trajectories):** GPU `PTM_PAULI` & `SUPEROP_2N` `HYQ_COUNTS` **bitwise equal** to CPU; GPU `NATIVE_SV` & `TRAJECTORIES` bitwise deterministic across repeats; GPU `TRAJECTORIES` matches `DENSITY_MAT`/`SUPEROP_2N` within `3.5 sigma` at `4096` shots.
- **G4 (VRAM Safety & `compute-sanitizer`):** `hyq_gpu__set_vram_limit_for_test` + live `26Q` prove `HYQ_E_MEMORY (-6)` + clean recovery; `/usr/local/cuda/bin/compute-sanitizer --tool memcheck` reports **`0` errors** across all 4 engines.
- **G5 (Honest `RTX 3050 Ti` Benchmarks, hot median):** `NATIVE_SV` 22Q `>= 8.0x` vs CPU (26Q `< 2.5 s`); `SUPEROP_2N` 12Q noisy twirled `>= 1.8x` vs 16T CPU (`>= 15x` vs `DENSITY_MAT`), `t(fold=5)/t(fold=1) <= 1.60`; `PTM_PAULI` 12Q noisy twirled `>= 1.8x` vs 16T CPU (13Q clean); `TRAJECTORIES` 18Q 1024-shot `>= 1.8x` vs 16T CPU (128-shot `< 0.50 s`). Print full `n = 6..26` table incl. small-`n` crossover.
- **G6 (Python Stack):** `py/tests/test_gpu.py` verifies all 7 algorithms + `ZNE` + `ReadoutFix` + `CircuitTap` + `Record`/`Replay` + `CalBundle` + Trap `#38` lifecycle.
