# r024c strike report: qising CUDA backends (CUDA_BSB, CUDA_DSB, CUDA_PT, factored SB)

Code: `726dc60`, re-verified at `d017324` after the r024b RE-AUDIT #1 solver fixes.
Hardware: laptop-01 RTX 3050 Ti Laptop (sm_86, 3895 MiB, CUDA 12 / nvcc, gcc 11.4); stub builds on Air and laptop-02 (Apple clang).
The GPU was idle (0 %, 8 MiB) before every benchmark.

## What was delivered

- **`ising/src/gpu_ising.cu`** (`USE_CUDA=1` only), with these pieces:
  - **Session RAII.** Each call uses its own `cudaStreamNonBlocking` stream, or `opts->cuda_stream` when the caller gives one. Both cuSPARSE and cuBLAS are bound to that stream. The caller's `cudaGetDevice()` is saved and restored, and all copies are async on the session stream.
  - **Simulated bifurcation (BSB and DSB).**
    - Integration: symplectic Euler, a0 = 1, dt = 0.5, a(t) = t/steps, inelastic walls at |x| > 1.
    - Linear field: homogenized into one auxiliary spin per replica. G = Φᵀh runs through cuBLAS gemv, and the aux kernel uses a double-buffered Φ_aux.
    - Output: s_i = sgn(x_aux)·sgn(x_i).
    - Scaling: c0 = 0.5/max(σ, 1e-12), where σ = ‖J_hom v⁽¹²⁾‖/‖v⁽¹¹⁾‖ from 12 FP64 host power steps (an operator norm, not a Rayleigh quotient). A zero norm gives c0 = 0.
    - Per step: `cusparseSpMM` (CSR_ALG1), then one fused update kernel.
    - Dynamics run in FP32 and stamp `QISING_FLAG_FP32_DYNAMICS`. Reported energies are FP64 on the host. FP64 dynamics are reachable only through the internal test hook `qisingi_gpu_sb_trajectory`.
  - **Factored SB** (`factored_cuda_sb = 1`).
    - The fused kernel computes U = WΦ per variable, then Y = M U via SpMM.
    - force_pa = −(w_a·Y_p − M_pp·w_a²·φ_pa + h_pa·φ_aux). The hollow-diagonal correction makes parity with the explicit J hold identically.
    - `linsolver.cpp` analyzes coupler counts without building J. It builds sym(M) once (an asymmetric pattern gives `E_BACKEND`) and recomputes only h for each outer step.
  - **CUDA_PT.**
    - Colouring: host Welsh–Powell greedy colouring, one kernel per colour class, with per-colour pull-CSRs giving deterministic incremental local fields.
    - Randomness: Philox-4x32-10 keyed by (seed, sweep, replica, vertex).
    - Every 10 sweeps: an exact field refresh, a block-tree energy reduction, then even/odd β-index swaps through tmap/tinv, so no states are copied.
    - The β-ladder is auto-calibrated when `pt_num_replicas <= 0`.
    - SAMPLE_DIST collects the replica at β = `o.beta` and skips presolve and greedy polish. OPTIMIZE tracks each chain's best state, then applies host polish with exact re-verification.
    - The model is normalized exactly by a power of two 2^-e, with β scaled by 2^e.
  - **VRAM guard.**
    - It sums overflow-checked byte counts, plus `cusparseSpMM_bufferSize` on descriptors created with null pointers.
    - The total must fit min(free − 128 MiB, `vram_limit`) **before any allocation**; otherwise it returns `QISING_E_MEMORY`.
    - The context stays usable afterwards.
- **`ising/src/qising_gpu_iface.h`**: internal C interface, with `qisingi_factored_view`, `qisingi_gpu_sample_factored` and `qisingi_gpu_sb_trajectory`.
- **`ising/src/gpu_stub.c`**: every entry point returns `QISING_E_UNSUPPORTED` with "…unavailable (library built with USE_CUDA=0)".
- **`ising/Makefile`**:
  - `USE_CUDA=1` builds with nvcc `-arch=sm_86 -Werror all-warnings` and links cuSPARSE, cuBLAS and cudart.
  - Targets: `test-cuda`, `test-cuda-memcheck` and `test-coexist`.
  - The root `Makefile` adds `test-qising-cuda` and `test-qising-coexist`.
- **Tests**:
  - `ising/tests/test_ising_cuda.c`: 39 gates on the GPU, 7 stub gates.
  - `ising/tests/test_coexist_hyq_qising.c`: `dlopen` of both libraries with no compile-time header coupling.
- **Firewall**:
  - `include/qising/*.h` has no CUDA headers.
  - `gpu_ising.cu` includes only the CUDA runtime, `cusparse.h`, `cublas_v2.h`, `"qising/core.h"`, `"qising/solvers.h"` and the internal interface.
  - Exports: 40, all `qising_*`; CMake extra-symbols = 0. HYQ_ABI is untouched.

## Kill gates (brief §2), laptop-01, run `20261227T132743Z-laptop-01-qising-cuda-laptop01`

### 1. Factored vs explicit trajectory parity (64 steps, 8 replicas)

Bounds: FP32 < 1e-5, FP64 < 1e-12. Measured max |Δx|:

| System | bSB FP32 | bSB FP64 | dSB FP32 | dSB FP64 |
|---|---|---|---|---|
| SPD, N = 32 | 1.19e-6 | 2.1e-15 | 0 | 0 |
| AᵀA (general), N = 30 | 4.17e-7 | 7.8e-16 | 6.56e-7 | 1.08e-15 |

Pass.

### 2. Strong-field gauge invariance

- 3 frustrated trials, with ‖h‖∞/‖J‖₂ > 5, for each of BSB and DSB.
- E(model) equals E(gauge-flipped s → −s, h → −h), and both equal the brute-force ground energy.
- Pass.

### 3. CUDA_PT SAMPLE_DIST at N = 12, β = 1

- TVD is **0.0137** over 300 000 samples in 0.75 s (flip acceptance 0.565), against the gate's < 0.02.
- Equal seeds give bitwise-identical sample sets.
- The returned set is not presolved (`vars_fixed_presolve` = 0, no `PRESOLVED` flag).
- OPTIMIZE reaches the exact ground energy.
- Pass.

### 4. VRAM guard

- With a 4 KiB `vram_limit`, all 3 backends return `E_MEMORY`.
- The next valid call recovers on each backend.
- Free VRAM is 3801.4 MiB before and after, so nothing leaks.
- Pass.

### 5. Live coexistence (`dlopen`, concurrent threads)

- hyq: exact GHZ-12 state, 12/12.
- qising: CUDA_DSB ring-96 ground state, 12/12.
- No deadlock and no errors. Pass.

### 6. Max-Cut, G1-like random graph (N = 800, |E| = 18925, 16 replicas × 1000 steps)

| Backend | Cut | Time |
|---|---|---|
| CUDA_BSB | 11429 | 28.7 ms |
| CUDA_DSB | 11396 | 31.3 ms |
| CPU_SA | 11480 | 98.6 ms |

- Both GPU backends meet the < 50 ms target and the ≥ 0.98 × CPU_SA quality gate.
- The cut is not a published G1 optimum: the graph is generated, not the Gset file.

### 7. Stub, sanitizers and boundaries

- **Stub, Air** (run `…local-qising-cuda-stub-air`): core 542/0, solvers 264/0, cuda 7/0, plus UBSan and the header check.
- **Stub, laptop-02** (`…laptop-02-qising-cuda-stub-laptop02`): the same counts, plus ASan.
- **Stub, laptop-01**: the same counts, plus UBSan and ASan/LSan.
- **compute-sanitizer memcheck** (`--leak-check full`, quick mode): 0 errors, 0 bytes leaked, 35/35.
- **compute-sanitizer racecheck** (quick mode): 0 hazards, 35/35.
- `check_boundaries.py` passes; `links.py` reports 0 broken.
- Digests are unchanged: laptop-01 cbb42c61b8d5cefd, Macs 21208e56de9a7947.

### Extra: factored linear solve

2D Poisson 4×4, rel_tol 1e-8, inner backend CUDA SB:

| Path | BSB | DSB |
|---|---|---|
| explicit | 4.44e-9 in 12 steps | 7.81e-9 in 21 steps |
| factored | 4.44e-9 in 12 steps | 7.81e-9 in 21 steps |

- Factored matches explicit exactly.
- Amended at `07e6eb1`. The first version of this report quoted 1.55e-9 in 10 steps and 4.17e-9 in 14 steps. Those counts came from the r024b subspace step that Carbon rejected (RE-AUDIT #2 RA2-1); it has been removed. The table now shows pure sampled-step refinement, the same step counts as at `726dc60`. Re-verified on the fleet at `07e6eb1`: `20261227T141639Z-laptop-01-qising-cuda-laptop01` (CUDA, memcheck, racecheck, coexistence), `20261227T141641Z-laptop-02-qising-cuda-stub-laptop02` and `20261227T141643Z-local-qising-cuda-stub-air` all pass.
- Other gates:
  - On the caller's stream, DSB gives bitwise-identical results to the own-stream run.
  - The caller's stream is left intact and idle, and the device is restored.

## Deviations (intentional)

- **SB in SAMPLE_DIST** returns `E_UNSUPPORTED`. SB is a deterministic heuristic and does not sample a Boltzmann distribution; only CUDA_PT supports SAMPLE_DIST.
- **The CUDA tests declare 5 cudart prototypes themselves** rather than include `cuda_runtime.h`, because the CUDA headers fail `-std=c99 -pedantic`.
- **Factored DSB** gets a host 1-flip descent (`polish_factored`) in OPTIMIZE before the result is accepted. Without it, factored DSB stalled the linear solve at rel 3.8e-6.

## Honesty: what was NOT tested

- **Legacy stream 0.** No test proves it is never touched. It is avoided by construction: every launch, copy and library handle uses the session stream. The caller-stream gate checks only that the caller's stream is idle and intact afterwards.
- **Single device only.** Multi-GPU device selection and restore were checked only in the trivial one-device case.
- **FP64 SB dynamics** run only through the test hook; the public path is FP32.
- **PT field refresh.** Fields are refreshed exactly only every 10 sweeps; in between, incremental FP64 updates accumulate rounding.
- **PT noise floor.** TVD measures about 0.014–0.02 at 300k samples. In quick mode (3000 samples, under the sanitizers) TVD was 0.118, and the gate is waived there. The run checks memory safety only, not the distribution.
- **Max-Cut timing** comes from a 3050 Ti Laptop on battery or AC, as found. There is no comparison against the published Gset G1 optimum (11624), and no other GPUs were tested.
- **Not run:** the ALICE and DelftBlue GPU partitions (not used without the owner's permission) and the `snellius` cluster (forbidden).
