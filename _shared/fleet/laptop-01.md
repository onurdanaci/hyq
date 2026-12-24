---
title: laptop-01 (Tailscale Sanitizer, Fast CI & CUDA GPU Node)
type: fleet-target
status: active
---

# laptop-01 — Tailscale sanitizer, fast CI, and CUDA GPU node

- **Confirmed Machine:** Linux GPU laptop, Ubuntu 22.04 (owner-approved at `r001/04_aufhebung`, 2026-12-23; GPU/CUDA live-probed for `r021b`)
- **Transport:** Tailscale SSH (`HYQ_HOST_LAPTOP_01`, `odanaci@odanaci-creator-m16-a11ud`, alias `laptop-01`; **NEVER** `snellius`)
- **Workspace Path:** `~/hyq_work/qiskit_scaluq_c`

## Hardware & Compilers

- **GPU:** `NVIDIA GeForce RTX 3050 Ti Laptop GPU` (Ampere `sm_86`, `4096 MiB` VRAM / `3889 MiB` free at probe, Driver `550.144.03`)
- **CPU / RAM / Disk:** `16` threads, `15 GiB` RAM, `52 GiB` free disk
- **Host Compilers:** `g++ 11.4.0` + OpenMP (working `-fsanitize=address,undefined -fno-omit-frame-pointer`; no `cmake`, no `clang++`)

## CUDA Toolchain

- **Toolkit:** `nvcc 12.4.99` at `/usr/local/cuda/bin/nvcc`
- **Libraries:** `/usr/local/cuda/lib64` (`libcudart`, `libcublas`, `libcufft`) — **NO** cuQuantum installed
- **Memcheck Tool:** `/usr/local/cuda/bin/compute-sanitizer`
- **Non-login SSH Note:** Non-login SSH shells often omit `/usr/local/cuda/bin` from `$PATH`; the `Makefile` auto-probes `/usr/local/cuda/bin/nvcc` and links with `-Wl,-rpath,/usr/local/cuda/lib64`.

## Python / Jupyter Environments

- `~/miniconda3/envs/scqt_again/bin/python` — `Python 3.10.14`, `numpy 1.24.2`, `scipy 1.10.1`, `matplotlib 3.8.4`, `sklearn 1.5.1`, `nbformat 5.10.4`, `nbconvert 7.16.4`, `jupyter` *(recommended for running all 8 tutorials on GPU with `HYQ_USE_GPU=1`)*
- `~/venvs/hyq-dev/bin/python` — stdlib dev/CI
- `/usr/bin/python3` — `3.10.12`, `numpy 1.24.2`, `scipy 1.10.1`

## Sanitizer / CUDA Note

NVIDIA UVA `cuInit()` collides with GCC ASan's shadow gap unless `protect_shadow_gap=0` is set:

- `sim/Makefile`'s `test-asan` links `src/gpu_stub.c` (full ASan+LSan).
- CUDA kernels are checked via `/usr/local/cuda/bin/compute-sanitizer --tool memcheck` (`make -C sim test-gpu-memcheck`).
- GPU-linked consumer executables under ASan require `ASAN_OPTIONS=protect_shadow_gap=0:detect_leaks=0`.

## Assigned Workloads

- **Phase 0–10:** Fast compiles, C99 pedantic checks, and ASan/UBSan test suites (`r001`: `make test-asan` pass, `run_polemos.sh` 33/33 hold).
- **Phase 11 (`r021`):** CUDA GPU builds, `compute-sanitizer`, benchmarks, and `HYQ_USE_GPU=1` Jupyter tutorial execution.
