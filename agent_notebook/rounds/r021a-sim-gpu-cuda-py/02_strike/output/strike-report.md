# r021a · 02_strike · strike report: CUDA GPU backend and Python wrapper

Striker: Claude Opus Hitman. Code commit **`1e45488`**, and every run record below is stamped with it. Brief: [brief.md](../../01_brief/output/brief.md).

**Summary:** G1–G6 hold. The frozen headers (`core/device/opt/compile/sim/alg/cal/qaoa.h`) and `py/hyq/_abi.py` have zero edits. `HYQ_ABI` stays 3. GPU work is additive: one new public header, `include/hyq/gpu.h`.

## 1. Deliverables

| File | What |
|---|---|
| [include/hyq/gpu.h](../../../../../include/hyq/gpu.h) | The brief's header exactly (includes only `sim.h`). `hyq_gpu_info` is 176 B (offset asserts in Python). |
| [sim/src/sim_gpu_iface.h](../../../../../sim/src/sim_gpu_iface.h) | Private C99 POD interface; no STL crosses `g++`/`nvcc`/`c99`. |
| [sim/src/gpu_kernels.cu](../../../../../sim/src/gpu_kernels.cu) | nvcc device engines: 43 kernels, persistent workspace, VRAM guard. |
| [sim/src/gpu_stub.c](../../../../../sim/src/gpu_stub.c) | CPU-only build: `available() = 0`, the brief's `query` contract, everything else `HYQ_E_UNSUPPORTED`. |
| [sim/src/hyq_sim.cpp](../../../../../sim/src/hyq_sim.cpp) | Host glue, only under `HYQ_SIM_GPU_GLUE`, so the standalone compiles (cal/, `run_polemos_sim.sh`) are unchanged. |
| [sim/Makefile](../../../../../sim/Makefile), [Makefile](../../../../../Makefile) | nvcc auto-probe (`HYQ_CUDA=auto\|1\|0`, `CUDA_ARCH ?= -arch=sm_86`), cudart linked with rpath. `gpu.h` is in `header_check.stamp`. Targets `test-gpu`, `bench-gpu`, `test-gpu-memcheck`. |
| [_tools/check_boundaries.py](../../../../../_tools/check_boundaries.py) | `.cu`/`.cuh` scanned; `gpu.h`/`cuda_runtime.h` forbidden in core, opt, alg, compile, cal. |
| [sim/tests/test_gpu.c](../../../../../sim/tests/test_gpu.c) | G0, G2, G3 and G4 (C99); the `memcheck` argument selects reduced sizes. |
| [sim/tests/bench_gpu.c](../../../../../sim/tests/bench_gpu.c) | G5 tables and gates (exits 1 on any gate failure). The `sv26` argument is a profiling hook. |
| [py/hyq/gpu.py](../../../../../py/hyq/gpu.py), [py/tests/test_gpu.py](../../../../../py/tests/test_gpu.py) | Stdlib-only `GpuInfo`, `gpu_available`, `gpu_info`, `GpuNoiselessSim`, `GpuNoisySim` (re-exported from `hyq`); G6. |

## 2. Architecture (no noise math is duplicated)

The host keeps calibration, CP floors, `Plan`, `ptm_build`, `so_build`/`so_compress`, `traj_build`, `expect_ro`, the keyed `Sampler`, sticky `-7` checks and the honesty flags. The device holds only state and runs the passes. Persistent `main/acc/scr/red/aux` buffers and one stream are reused across calls. Every growth checks live `cudaMemGetInfo` (or the test limit) against a 128 MiB reserve and returns `HYQ_E_MEMORY` cleanly.

**Engines:**
- **NATIVE_SV (1–26Q):**
  - Host gate fusion: each 1Q gate is folded into the next 2Q unitary. A diagonal 2Q gate keeps its diagonal form by pushing the pending 1Q gate back into the previous dense op on that qubit; this is valid because every op emitted since acts on other qubits. Consecutive 2Q gates on the same pair are merged.
  - Every diagonal 2Q gate rides inside the nearest dense pass on disjoint qubits it commutes to (`k == 3`).
  - Diagonal fast paths for exact-zero off-diagonals.
  - Sampling uses a device CDF: chunks of 1024, a fixed-order single-block scan, `key4` binary search.
- **Expectations:** Z-only strings, after readout expansion, are batched at 32 per read pass (`hyq_gpu_expect_z`) and cached on the `State`. Other strings use per-term reductions.
- **PTM_PAULI (1–13Q):** k = 6 groups in 32 KiB of shared memory; the active group is padded from the lowest qubits, ascending. Twirl samples accumulate on the device. Readout is a gather of at most 8192 entries (64 KiB).
- **SUPEROP_2N (1–13Q):** k = 5 rail groups computing the upper-triangle (R ≤ C) pairs, then a mirror kernel and a zeroed imaginary diagonal.
- **TRAJECTORIES (1–24Q):**
  - The host builds the TOp; the device prescans the first event; slots are sorted by (plan, f, j).
  - A walker plus lock-step batches; B ≤ 256, sized from live VRAM.
  - Lazy 2x2 pendings per slot are flushed before non-unitary jumps (r014 BLOCKER-01).
  - Channel and Kraus decisions are fixed-order device reductions.
  - Results are independent of B; G3 checks this with full batches and a few-slot budget.

**Deviations from the brief, for the auditor:**
1. The SUPEROP Hermitian mirror works on 32x32 tiles, not 16x16. The result is identical; the tile size is a kernel detail.
2. SV fusion, diagonal pairing and Z-batching are additions the brief doesn't name. They were needed for 26Q < 2.5 s (§4).
3. `libhyq_sim.a` always carries `gpu_stub.o`. CUDA builds link `hyq_sim.o + gpu_kernels.o` instead, and `test_sim_asan`/`ubsan` link the stub, as the brief says.

## 3. Kill gates

| Gate | Evidence | Result |
|---|---|---|
| **G1** | `HYQ_CUDA=0 make clean all test test-py check-icm` + stub `test-gpu` (C 10/0, Py 7/0) on the [Air](../../../../../runs/20261224T234537Z-local-g1-air/CONTEXT.md) (clang 15, Py 3.12), [laptop-02](../../../../../runs/20261224T234537Z-laptop-02-g1-laptop02/CONTEXT.md) (clang 21, **Py 3.9.6**) and [laptop-01](../../../../../runs/20261224T234537Z-laptop-01-g1-laptop01/CONTEXT.md) (gcc 11.4). Each: phase-0 PASSED, py_bindings 149/0, boundaries clean. | **pass** |
| **G2** | [laptop-01 CUDA run](../../../../../runs/20261224T234604Z-laptop-01-cuda-laptop01/CONTEXT.md). Noiseless SV / PTM / SO: 21 circuits × 30 observables plus tails, all 18 gates, worst \|d\| 6.5e-15 / 2.2e-16 / 6.7e-16. Noisy PTM + SO: 324 configs (DEPOL_FIRST / THERMAL_FIRST / DIRECT_PTM × CORRELATED / LOCAL × CLIP / RESCALE × OVERROT_XY / Z × TWIRL_2Q with twirl_samples 0 and 4, plus DD_PULSE and asymmetric readout) × folds {1, 3, 5}, worst 6.7e-16; 48 sticky −7 results matched. PTM 12Q and SO 10Q large runs ≤ 8.9e-16. | **pass** |
| **G3** | PTM / SO COUNTS **bitwise equal** to the CPU (noiseless, plus 276 noisy runs). SV and TRAJ deterministic across repeats. TRAJ 4096 shots vs exact SO: 258 comparisons, worst 2.75σ, 0 beyond 3.5σ. 14Q × 600 shots identical across batch sizes. | **pass** |
| **G4** | VRAM hook → −6 then clean recovery on all 4 engines. Live 26Q: 3 resident 1 GiB states, and the 4th gets −6 ("needs 1024.0 MiB, device has 711.4 MiB free (128 MiB reserve)"); recovery works after one is freed. GHZ 26Q 0.60 s cold. `compute-sanitizer --tool memcheck --leak-check full` reports **0 errors, 0 bytes leaked**. nsys confirms all 43 kernels launch under the memcheck workload. | **pass** |
| **G5** | Canonical run on an idle laptop-01: [bench2-idle](../../../../../runs/20261225T000200Z-laptop-01-bench2-idle-laptop01/CONTEXT.md) (table in §4). All 9 sub-gates pass. | **pass** |
| **G6** | `py/tests/test_gpu.py` **83/0** (in the CUDA run): 7 algorithms × 3 GPU methods; noisy ourense through PTM / SO; ZNE(1,3,5); ReadoutFix; CircuitTap; Record → Replay with no fallback; TRAJ; CalBundle DIRECT_PTM view; Trap #38 lifecycle; HyqError(−6) and recovery. | **pass** |

**No regressions:**
- **laptop-01** ([regress](../../../../../runs/20261224T235316Z-laptop-01-regress-laptop01/CONTEXT.md)): test-cal 517/0 + 67/0, test-qaoa 591/0 + 59/0, test-draw 184/0, `sim test-asan` 48552/0, R003 KILL GATE PASS. That record's exit code covers only its trailing `echo`, so read the explicit counts.
- **Air** ([regress](../../../../../runs/20261224T235755Z-local-regress-air/CONTEXT.md)): the same counts, with test-draw 186/0 (matplotlib) and `sim test` 48552/0; no ASan on the Air (Trap #23).

## 4. G5 benchmarks: RTX 3050 Ti Laptop (sm_86, 4 GB) vs 16-core host, hot median of 5 after 1 warm-up

**Workloads, fixed before any measurement:**
- **SV / PTM / SO:** brick circuits with 10·n gates: a random 1Q layer, then alternating CX / CZ / ECR / RZZ nearest-neighbour layers.
- **Noisy:** the r014 heron-like line device with exact 2Q twirl, idles, DD and readout, CP_CLIP_AER.
- **TRAJ:** the r014 `bench_traj` 60-gate circuit.
- **AVERAGES:** n Z + ZZ observables.

**Baselines:** the CPU NATIVE_SV engine is **single-threaded** (`apply_dense` has no OpenMP). PTM, SO, DENSITY_MAT and TRAJ use the default OpenMP threads (16).

| n | SV GPU | SV CPU | × | PTM clean GPU / × | PTM noisy GPU / × | SO noisy GPU / × | TRAJ 128 GPU / × |
|---|---|---|---|---|---|---|---|
| 6 | 0.0001 | < 0.0001 | 0.27 | 0.0007 / 13.0 * | 0.0012 / 2.6 | 0.0020 / 4.5 | 0.0017 / 0.07 |
| 8 | 0.0002 | 0.0001 | 0.78 | 0.0012 / 2.8 | 0.0017 / 2.4 | 0.0032 / 5.9 | 0.0019 / 0.09 |
| 9 | 0.0003 | 0.0003 | 1.14 | 0.0024 / 2.2 | 0.0039 / 2.0 | 0.0067 / 3.6 | 0.0021 / 0.12 |
| 10 | 0.0004 | 0.0006 | 1.50 | 0.0069 / 2.7 | 0.0116 / 2.0 | 0.0192 / 3.0 | 0.0027 / 0.16 |
| 12 | 0.0006 | 0.0031 | 5.3 | 0.113 / 3.3 | **0.162 / 2.61** | **0.285 / 2.75** | 0.0041 / 0.41 |
| 13 | 0.0006 | 0.0068 | 11.1 | **0.588 / 2.84** | 0.688 / 2.66 | 1.251 / 2.76 | 0.0085 / 0.41 |
| 14 | 0.0007 | 0.0148 | 21.4 | | | | 0.0093 / 0.83 |
| 16 | 0.0024 | 0.0685 | 29.1 | | | | 0.0218 / 1.66 |
| 18 | 0.0085 | 0.310 | 36.4 | | | | **0.0331 / 5.88** |
| 20 | 0.0376 | 1.408 | 37.4 | | | | 0.210 / 7.35 |
| 22 | **0.126** | 6.523 | **51.8** | | | | 0.645 / 8.20 |
| 24 | 0.535 | – | | | | | 2.837 / 3.75 |
| 26 | **2.291** | – | | | | | |

\* The 6Q PTM CPU time (9 ms, against 2.4 ms at 7Q) is most likely the CPU engine's first-call OpenMP thread start (inferred, not profiled). Read 6Q as about 2.5×.

**Other G5 rows:**
- SO vs DENSITY_MAT at 11Q (the largest DM size): 26.48 s vs 0.0726 s = **364.9×**.
- SO 12Q GPU t(fold 5) / t(fold 1) = **1.016**.
- TRAJ 18Q at 1024 shots: 0.308 s vs 0.711 s = **2.31×**.
- Full n = 6..26 rows are in the run record.

**Crossovers:**
- SV: the GPU is slower below about 9Q.
- TRAJ: the GPU is slower below about 16Q, because of a fixed launch and transfer floor of about 1.7 ms.
- PTM and SO: the GPU is faster from 6Q.

## 5. Honest notes

1. **SV 26Q needed engine work, not a workload change.** The first measurement on the fixed 260-gate workload was 4.87 s, which failed. nsys showed dense 2Q passes are FP64-bound (consumer Ampere runs FP64 at 1/64 rate: 23 ms per 26Q pass), diagonal passes are memory-bound (11.9 ms at about 180 GB/s), and there were 35 single-term reductions.
   - 1Q fusion: 3.33 s.
   - Diagonal-preserving fusion: 2.86 s.
   - Diagonal pairing plus Z batching: 2.27–2.29 s.
   - The margin is **thin (about 8%)**, and the time depends on circuit structure: a dense-only circuit of the same depth would not make 2.5 s.
2. **Contended benchmark run.** The first dispatched benchmark ([bench](../../../../../runs/20261224T234749Z-laptop-01-bench-laptop01/CONTEXT.md)) also passes all 9 gates (26Q 2.36 s). However, the host was shared with another fleet agent's laptop-01 jobs (load about 12, and a foreign `make -C sim bench-gpu` was seen right after). Its CPU small-n rows show a 9–18 ms floor and its GPU scaling is irregular. bench2 waited for an idle GPU and load below 2. **Use bench2 for numbers and crossovers.**
3. **SV speedups are against a single-threaded CPU engine.** Against an ideal 16-thread SV engine, 51.8× would be about 3×. The SV gate says "vs CPU" without a thread count; the PTM, SO and TRAJ gates use the 16-thread engines as specified.
4. **Free-running exact optimisers.** QAOA-exact on SV and SO ends 0.10 / 0.066 apart, because COBYLA branches on per-evaluation differences of about 1e-14. G6 therefore checks exact-mode loops in **lockstep**: every request goes to both engines and the CPU reply drives the optimiser. Result: 60 requests, worst 1.4e-14. Shot-mode reports are bitwise identical.
5. **SV counts.** Fusion changes amplitudes at the 1e-15 level. SV COUNTS matched the CPU bitwise in every test, but only determinism is claimed, as in G3.
6. **Python semantics (Trap #38).** Closing a compiler that a `GpuNoisySim` borrows defers the C destroy and makes the simulator refuse to run (no raw pointer reaches C). This is the same rule as NoisySim, QAOA and the optimisers. A closed bundle is kept alive by the view the simulator and compiler pin.
7. `links.py` on the laptops: the only broken link is `blueprint.md`'s Air-only absolute `/Users/odanaci/.gemini` path (pre-existing, outside this round; same as r020a D-10). The Air reports 0 broken.

## 6. Re-strike #1 (code `b96c14f`), answering the 03_polemos FAIL on `1e45488`

| Finding | Fix |
|---|---|
| **BLOCKER-01** twirl instances with different active qubits / layout | `TwirlShape` (active physical qubits + logical layout must equal instance 0's) checked in `cost_of` (before any engine runs), `simulate()`, `gpu_traj_item()` and `traj_item()` → `HYQ_E_BACKEND`. The device accumulator tracks the open sum `{kind, n, ns, last smp, m}` and rejects a sample that does not continue it with `HYQ_E_ARG`, before any kernel launch; it also checks buffer capacities and clears the state on completion, failure or a CUDA error. `traj_item()` lives in my r014 file `trajectories.hpp`; the audit cites it, so it gets the minimal guard. |
| **MEDIUM-01** fixed `bs[8]` | Live 26Q array sized `free_vram / 1 GiB + 3`; above 60 GiB free the live step is skipped with a note (the budget test still covers E_MEMORY). |
| **NON-BLOCKING-01** | `hyq.gpu` validates device_id, method, seed and options before the device check; the CPU-only Python suite rose from 7 to 12 checks. |
| **NON-BLOCKING-02** | Internal entry points are `HYQ_GPU_INTERNAL` (hidden). `libhyq.{so,dylib}` exports only `hyq_gpu_available`, `hyq_gpu_query` and the test hook. |

**Regression test R1** (`test_gpu.c`):
- A shape-varying compile_fn (an extra active qubit, or a layout swap) on PTM / SUPEROP / TRAJ × GPU / CPU: 12/12 runs rejected with `HYQ_E_BACKEND`, and 12/12 backends usable afterwards.
- Direct accumulator sequences (qubit change, no open sum, engine switch, ns change, skipped sample, then a valid 3-sample mean): 25/25 steps as expected.
- R1 also runs under compute-sanitizer.

**Verification on `b96c14f`:**
- **G1:** [Air](../../../../../runs/20261225T001516Z-local-rs1-g1-air/CONTEXT.md), [laptop-02](../../../../../runs/20261225T001516Z-laptop-02-rs1-g1-laptop02/CONTEXT.md), [laptop-01](../../../../../runs/20261225T001516Z-laptop-01-rs1-g1-laptop01/CONTEXT.md).
- **CUDA suite** ([run](../../../../../runs/20261225T001544Z-laptop-01-rs1-cuda-laptop01/CONTEXT.md)): test_gpu 29092/0; memcheck 6112/0 with 0 errors and 0 leaks; test_gpu.py 83/0.
- **Regressions:** [Air](../../../../../runs/20261225T001530Z-local-rs1-regress-air/CONTEXT.md) and [laptop-01](../../../../../runs/20261225T002921Z-laptop-01-rs1-regress-laptop01/CONTEXT.md) (test-cal 517/0 + 67/0, test-qaoa 591/0 + 59/0, test-draw, ASan 48552/0).
- Carbon's RE-AUDIT #1 passed on `b96c14f` with 0 findings.

**Supplementary G5 run on the same code: FAILED 2 of 9 gates. Recorded here so nobody reads its record as a pass.** [rs1-bench-idle](../../../../../runs/20261225T002454Z-laptop-01-rs1-bench-idle-laptop01/CONTEXT.md) (stamped `00e3803`, which is code-identical to `b96c14f` in sim/, include/, py/ and the Makefiles) gave:
- NATIVE_SV 26Q **2.617 s**, over the 2.5 s limit;
- TRAJ 18Q 1024 shots **1.45×**, under the 1.8× limit;
- the other 7 gates passed (SV 22Q 57.3×, PTM 3.12× / 3.25×, SO 2.37× / 259× / fold 0.930, TRAJ 128 shots 0.047 s).

The record's `status: pass` is **wrong**: my dispatch command ended with a `cp`, which masked the benchmark's exit code. This is my error. Later runs preserve the exit code.

The slowdown is confined to the long workloads (SV ≤ 20Q timings match the idle runs; SV 26Q and TRAJ 18Q × 1024 are 14–57% slower). The fold ratio below 1 (0.930) also suggests the run was perturbed: clocks or thermal limits, or another GPU client during the 4.5-minute run. The idle check (no GPU process, load < 2) only covered the start, and a fleet Jupyter kernel was on the GPU shortly after. The cause is not proven from this record. A rerun with telemetry for the whole run (temperature, SM clock, foreign GPU processes) is queued for when laptop-01 is idle.

**Until it lands:** of four G5 runs of this engine, three passed all gates (mine idle 2.29 s, Carbon's idle 2.30 s, mine contended 2.36 s) and this one failed two. Treat SV 26Q < 2.5 s and TRAJ 18Q × 1024 ≥ 1.8× as **fragile on this laptop GPU**, sensitive to its thermal and clock state and to co-tenants.

**Telemetry rerun (done):** [rs1-bench-telemetry](../../../../../runs/20261225T010032Z-laptop-01-rs1-bench-telemetry-laptop01/CONTEXT.md), stamped `aa3bd45` (same engine code). It records the benchmark's real exit code.
- Result: **all 9 gates pass**. SV 22Q 54.3×; SV 26Q **2.306 s**; PTM 2.67× / 2.90×; SO 2.75× / 372× / fold 1.020; TRAJ 18Q × 1024 **2.25×**, × 128 0.033 s.
- Telemetry over the whole run: 115 samples, **no foreign GPU process**, GPU 62–84 °C, SM clock up to 1920 MHz.

**Conclusion:** across five G5 runs of this engine, four passed 9/9 (26Q at 2.29–2.36 s) and one failed two gates. The failing run's long workloads were 14–57% slower while its short ones matched, consistent with a perturbation such as a co-tenant or clock/thermal limits, not with the code.
- The margins remain thin on a laptop GPU: about 8% for SV 26Q and about 25% for TRAJ 18Q × 1024.
- For a timing claim, run `bench-gpu` on an idle, cool GPU, and record telemetry with `bench_mon.sh`-style sampling.
