# 08 — GPU Acceleration & Honest Roofline Benchmarks

Why does a consumer laptop GPU with a **1:64 FP64:FP32 throughput ratio** still beat a 16-thread CPU on noisy quantum simulation? The answer is **memory bandwidth**, not raw flops. This chapter explains how `hyq` adds an optional CUDA FP64 backend alongside the frozen `HYQ_ABI = 3` surface, how the hardware roofline governs every kernel, why qubit-padding order matters for GDDR6 coalescing, and how the Python bindings expose GPU execution cleanly with automatic CPU fallback.

> **Status note:** The CUDA backend (`r021a-sim-gpu-cuda-py`) is currently in active strike (`02_strike`). All C/Python signatures below match the frozen [r021a brief](../agent_notebook/rounds/r021a-sim-gpu-cuda-py/01_brief/output/brief.md). Measured `RTX 3050 Ti` benchmark cells are intentionally left pending until `r021b` Wave 2 records live `laptop-01` runs.

## Inputs

- [ABI and C99 Interface Rules](../_shared/abi-rules.md)
- [Pre-Simulation Gate & Noise-Channel Fusion Algebra](../_shared/noise-math.md)
- [Scientific Honesty & Benchmark Control Rules](../_shared/honesty-rules.md)
- [Known Traps Ledger](../_shared/traps.md)
- [sim.h](../include/hyq/sim.h), [core.h](../include/hyq/core.h)
- [r021a Design Brief](../agent_notebook/rounds/r021a-sim-gpu-cuda-py/01_brief/output/brief.md)

---

## 1. Additive Design on Frozen `HYQ_ABI = 3`

`hyq` freezes its core C99 ABI (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`, plus additive `cal.h` and `qaoa.h`). Adding GPU support **does not modify a single line** of those headers or `py/hyq/_abi.py`. Instead, the design introduces one small additive public header (`include/hyq/gpu.h`, including only `"sim.h"`) with:

- `hyq_gpu_info` (`struct_size == 176` on LP64, explicit `reserved` pad at offset 28)
- `hyq_gpu_available(void)` and `hyq_gpu_query(int32_t device_id, hyq_gpu_info *out)`
- `hyq_sim_gpu_noiseless_new(method, device_id, seed)` for `{NATIVE_SV, PTM_PAULI, SUPEROP_2N}`
- `hyq_sim_gpu_noisy_new(hw, opts, compile_cb, compiler, device_id, seed)` for `{PTM_PAULI, SUPEROP_2N, TRAJECTORIES}`

Both constructors return a standard `hyq_backend *`, so every existing optimizer, algorithm, readout mitigator, and ZNE wrapper works without knowing whether the state lives in CPU RAM or GPU VRAM.

### Zero Noise-Math Duplication

A common source of subtle scientific bugs is maintaining two copies of Lindblad/Kraus/CP-floor math—one in C++ for CPU and one in CUDA for GPU. `hyq` forbids that completely:

- **Host (`sim/src/hyq_sim.cpp`):** Runs all calibration checks (`HYQ_E_CALIBRATION`), CP-floor enforcement, `Plan` construction, AOT gate/noise fusion (`ptm_build`, `so_build` / `so_compress`, `traj_build`), readout error mitigation (`expect_ro`), `Sampler`, and honesty flag bookkeeping.
- **POD Boundary (`sim/src/sim_gpu_iface.h`):** Pure-C99 Plain Old Data structs cross between `g++`, `nvcc`, and `c99` (no `std::vector` or C++ ABI leaks).
- **Device (`sim/src/gpu_kernels.cu`) vs. Stub (`sim/src/gpu_stub.c`):** On macOS Apple Silicon (`Darwin`) or CPU-only Linux builds (`HYQ_CUDA=0`), the build links `gpu_stub.c`, which compiles cleanly and reports `available = 0`. On `laptop-01` with `nvcc 12.4`, the build links `gpu_kernels.cu` with `-Wl,-rpath` so Python's `ctypes.CDLL` needs no manual `LD_LIBRARY_PATH`.

```mermaid
flowchart LR
    H["Host build (Makefile)"] --> Q{"nvcc found & HYQ_CUDA != 0?"}
    Q -->|"No (Darwin / HYQ_CUDA=0)"| STUB["sim/src/gpu_stub.c (available = 0)"]
    Q -->|"Yes (laptop-01, sm_86)"| CU["sim/src/gpu_kernels.cu (nvcc + -Wl,-rpath)"]
    STUB --> LIB["libhyq_sim (same hyq_backend * ABI)"]
    CU --> LIB
    ASAN["test_sim_asan"] --> STUB
```

Notice `test_sim_asan` intentionally links `gpu_stub.c` to avoid GCC AddressSanitizer shadow-gap clashes with NVIDIA Unified Virtual Addressing (UVA).

---

## 2. The Consumer-GPU FP64 Roofline & VRAM Budget

The target GPU on `laptop-01` is an **NVIDIA GeForce RTX 3050 Ti Laptop GPU** (Ampere `sm_86`, 20 SMs, `4096 MiB` GDDR6 VRAM). Like all consumer GeForce parts, it throttles FP64 arithmetic to a **1:64 ratio** relative to FP32 (~`100 GFLOPS` FP64 peak), while keeping full GDDR6 memory bandwidth (~`155 GB/s` sustained, `192 GB/s` nominal).

![RTX 3050 Ti FP64 roofline and VRAM budget](assets/gpu_roofline_sm86.png)

### Reading Panel (a) — Why Bandwidth Beats Peak Flops

The **ridge point** is the operational intensity where memory bandwidth meets compute peak:

$$I_{\text{ridge}} = \frac{P_{\text{peak}}}{B_{\text{sustained}}} = \frac{100\text{ GFLOPS}}{155\text{ GB/s}} \approx 0.645\text{ FLOP/byte}.$$

Every kernel **left of the ridge** is **memory-bandwidth bound**:

- **Twirled `PTM_PAULI` monomial (`kind 2`):** `~0.0625 FLOP/B` — strongly bandwidth bound.
- **CSR `SUPEROP_2N`:** `~0.15 FLOP/B` — strongly bandwidth bound.
- **Unfused `NATIVE_SV`:** `~0.25 FLOP/B` — strongly bandwidth bound.
- **Dense untwirled $16 \times 16$ `PTM`:** `~0.9–1.0 FLOP/B` — crosses into the FP64 compute ceiling.

Compare against `laptop-01`'s dual-channel DDR4 CPU (`~40 GB/s` sustained bandwidth, `~400 GFLOPS` 16T AVX2 FP64 ceiling shown as the dashed reference line):

- For **bandwidth-bound kernels** at large $n$ (states that spill out of CPU L2/L3 cache into DDR4), the GPU's `~155 GB/s` GDDR6 gives a structural **`2–4.5×` speedup** over 16-thread CPU engines and **`12–35×`** over single-thread `NATIVE_SV`.
- For **small-$n$ circuits**, the entire state vector or Pauli table fits inside the CPU's L1/L2 cache (far faster than DDR4), and GPU kernel launch latency dominates. Expect CPU to **win** at small $n$—that crossover is normal physics, not a bug.

### Reading Panel (b) — `4096 MiB` VRAM Budget

Out of `4096 MiB` physical VRAM, `hyq` reserves **`128 MiB`** for the CUDA driver and runtime context, leaving **`3968 MiB` usable**. Peak device buffer footprints stay comfortably under that ceiling:

- `NATIVE_SV 26Q`: `1024 MiB` ($2^{26} \times 16\text{ B}$ complex FP64).
- `PTM_PAULI 13Q`: `512 MiB` ($4^{13} \times 8\text{ B}$ real FP64), `1024 MiB` when `twirl_samples > 1` needs an accumulator.
- `SUPEROP_2N 13Q`: `1024 MiB` ($4^{13} \times 16\text{ B}$ complex FP64), `2048 MiB` when `twirl_samples > 1`.
- `TRAJECTORIES`: `18Q × 128` uses `512 MiB` batch + `4 MiB` walker; `20Q × 64` uses `1024 MiB` batch + `16 MiB` walker.

---

## 3. Critical GPU Memory-Coalescing Rule (Qubit Padding Order)

Both CPU SIMD fusion and GPU shared-memory fusion group active qubits `act` into a small block of size $k$ (so each thread block or vector pass touches $2^k$ or $4^k$ amplitudes/entries at once). If a gate touches fewer than $k$ qubits, we **pad** `act` with unused spectator qubits.

The optimal padding order is **opposite** on CPU vs. GPU:

```text
CPU (high-bit SIMD padding: q = n-1, n-2, ...)
  Goal: maximize stride-1 cache lines per thread inside a single core's L1/L2.
  active qubits: [ gate qubits ... |  q = n-1, n-2, ... (highest unused) ]
  Result: outer loop sweeps contiguous slices cleanly per CPU thread.

GPU (low-bit warp-coalesced padding: q = 0, 1, 2, ...)
  Goal: make threads 0..31 in a warp read 32 adjacent addresses -> 1x 128B GDDR6 transaction!
  active qubits: [ q = 0, 1, 2, ... (lowest unused) | gate qubits ... ]
  Thread tid:      0    1    2    3  ...  31
  VRAM index:    [base+0][base+1][base+2][base+3] ... [base+31]   (COALESCED!)

  If you padded high bits instead on GPU:
  Thread tid:      0         1         2         31
  VRAM index:    [base+0] ... [base+2^k] ... [base+31*2^k]        (STRIDED -> 32x memory traffic!)
```

Padding from the **lowest unused qubits `q = 0, 1, 2, ...` ascending** guarantees contiguous 128-byte GDDR6 warp loads in every kernel block.

---

## 4. Overview of the Four FP64 CUDA Engines

All four engines reuse persistent device buffers (`d_main`, `d_acc`, `d_scratch`) and a single CUDA stream across calls.

| Engine | Mode | Max $n$ | Peak VRAM | Shared-Memory / Batch Design | Special Notes |
|---|---|---|---|---|---|
| `NATIVE_SV` | noiseless | `26Q` | `<= 1024 MiB` | `k = 10` state-vector block | Chunked `key4` binary-search CDF sampling (`hyq_gpu_sv_sample_chunk`) |
| `PTM_PAULI` | noiseless & noisy | `13Q` | `<= 512 MiB` (`1024 MiB` w/ twirl) | `k = 5` / `k = 6` Pauli-table block | Streams `smp in [0, ns)`; `<= 64 KiB` D2H readout |
| `SUPEROP_2N` | noiseless & noisy | `13Q` | `<= 1024 MiB` (`2048 MiB` w/ twirl) | `k = 5` upper-triangle CSR + `16×16` Hermitian mirror | `<= 64 KiB` D2H readout; Hermitian symmetry halves matrix work |
| `TRAJECTORIES` | noisy | `24Q` | Dynamic (`B` sized from live VRAM) | Walker + batch `B in [1, 256]` | Host-identical `__device__` SplitMix64 `key6`/`u01`; lazy 1Q `d_pend[B][24][4]` flushes non-unitary jumps immediately (`r014` BLOCKER-01) |

### Two-Layer `128 MiB` VRAM Safety Guard

Before every buffer growth, `hyq` checks **live `cudaMemGetInfo`** (plus an internal test hook `hyq_gpu__set_vram_limit_for_test` used to verify OOM recovery without exhausting system memory):

1. Compute required bytes for `d_main`, `d_acc`, and `d_scratch`.
2. Require `required + 128 MiB <= free_vram`.
3. If the check fails (or a CUDA allocation fails), clear sticky CUDA errors, leave existing persistent state intact or cleanly released, and return **`HYQ_E_MEMORY (-6)`** instead of crashing the process.

---

## 5. Measured `RTX 3050 Ti` Benchmark Table

> **Pending `r021a` closure — populated with live `laptop-01` `bench_gpu` numbers in `r021b` Wave 2.**
> Per [honesty-rules.md](../_shared/honesty-rules.md), no projected or estimated timings are entered here. Target kill gates (`G5`) from the [r021a brief](../agent_notebook/rounds/r021a-sim-gpu-cuda-py/01_brief/output/brief.md) are shown in the rightmost column for reference.

| Engine | Workload | `n` | CPU Baseline (hot median) | GPU `RTX 3050 Ti` (hot median) | Speedup vs. CPU | `r021a` Gate (`G5`) |
|---|---|---|---|---|---|---|
| `NATIVE_SV` | noiseless | `6Q–16Q` (crossover) | *pending* | *pending* | *pending* | Report small-$n$ crossover |
| `NATIVE_SV` | noiseless | `22Q` | *pending* | *pending* | *pending* | `>= 8.0×` vs. CPU |
| `NATIVE_SV` | noiseless | `26Q` | *pending* | *pending* | *pending* | `< 2.5 s` |
| `PTM_PAULI` | noisy twirled | `12Q` | *pending* | *pending* | *pending* | `>= 1.8×` vs. 16T CPU |
| `PTM_PAULI` | noisy | `13Q` | *pending* | *pending* | *pending* | Clean completion within VRAM |
| `SUPEROP_2N` | noisy twirled | `12Q` | *pending* | *pending* | *pending* | `>= 1.8×` vs. 16T CPU (`>= 15×` vs. `DENSITY_MAT`) |
| `SUPEROP_2N` | fold scaling | `12Q` | *pending* | *pending* | *pending* | `t(fold=5) / t(fold=1) <= 1.60` |
| `TRAJECTORIES` | noisy, 1024 shots | `18Q` | *pending* | *pending* | *pending* | `>= 1.8×` vs. 16T CPU |
| `TRAJECTORIES` | noisy, 128 shots | `18Q` | *pending* | *pending* | *pending* | `< 0.50 s` |

---

## 6. Plug-and-Play Python Preview

The stdlib-only wrapper (`py/hyq/gpu.py`, re-exported from `py/hyq/__init__.py`) mirrors the CPU simulator classes and enforces the Trap `#38` borrow-counting contract on `compiler` handles via `_abi.COMPILER_RUN_ADDR`.

```python
import hyq
from hyq._abi import HYQ_SIM_NATIVE_SV, HYQ_SIM_PTM_PAULI

if hyq.gpu_available():
    info = hyq.gpu_info(0)  # frozen GpuInfo dataclass
    print(f"{info.name} (sm_{info.compute_major}{info.compute_minor}), "
          f"{info.free_vram_bytes // (1024**2)} MiB free")

    # Noiseless GPU simulator
    sv = hyq.GpuNoiselessSim(method=HYQ_SIM_NATIVE_SV, device_id=0, seed=1)

    # Noisy GPU simulator (all calibration/CP/noise math still runs on host)
    noisy = hyq.GpuNoisySim(
        hw,
        compiler=comp,
        device_id=0,
        seed=1,
        method=HYQ_SIM_PTM_PAULI,
    )
```

For the hands-on notebooks (`4.1`–`4.8` in [jupyter_tutorials/](jupyter_tutorials/CONTEXT.md)), `r021b` Wave 2 wires an opt-in environment switch **`HYQ_USE_GPU=1`**: when set on a CUDA host (`hyq.gpu_available() == True`), notebooks transparently instantiate `GpuNoiselessSim` / `GpuNoisySim`; on macOS or CPU-only Linux hosts, they fall back to the CPU backends with zero code changes.

---

## Quick Check

1. Why can a consumer RTX 3050 Ti (1:64 FP64:FP32) beat a 16-thread DDR4 CPU on `SUPEROP_2N` and `PTM_PAULI` at `12Q`, yet **lose** at `6Q`?
2. Which qubit indices do you pad into an active block `act` on a GPU, and how does that differ from CPU SIMD padding?
3. What error code does `hyq` return when a requested GPU allocation would leave less than `128 MiB` of free VRAM?

*(Answers: 1. Bandwidth-bound kernels left of $I_{\text{ridge}} \approx 0.645$ FLOP/B benefit from `155 GB/s` GDDR6 vs. `40 GB/s` DDR4 once states spill CPU cache; at `6Q` states fit in L1/L2 cache and launch latency dominates. 2. Lowest unused qubits `q = 0, 1, 2, ...` ascending for contiguous 128B warp coalescing, opposite to CPU's highest unused qubits `q = n-1, n-2, ...`. 3. `HYQ_E_MEMORY (-6)`.)*
