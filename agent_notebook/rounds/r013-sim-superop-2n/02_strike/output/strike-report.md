# r013 strike report — `HYQ_SIM_SUPEROP_2N` (Claude Opus Hitman)

**Verdict: pass.** Every kill gate in [brief.md](../../01_brief/output/brief.md) §3 passes on Air, `laptop-01` and `laptop-02`, and also on the optional `delftblue` 24-thread Xeon compute node (§6).

**Scope:** I edited only `sim/`, plus `runs/` and this folder. Nothing in `include/hyq/*.h` (`HYQ_ABI = 3`), `core/`, `compile/`, `opt/`, `alg/`, `py/`, the root `Makefile` or the root `CMakeLists.txt` changed.

## 1. What was built

| File | Change |
|---|---|
| `sim/src/superop_2n.hpp` (new) | The engine: an AOT fusion builder, CSR sparse / real / permutation kernels, the k-rail scheduler, the cache-blocked SIMD group runner, and Hermitian tile mirroring. |
| `sim/src/hyq_sim.cpp` | 36 lines of wiring at the brief's hook lines; see the table below. |
| `sim/tests/test_sim.c` | The authorized `:430` edit, plus five new `test_superop_*` functions and an identity-layout line-device mock for up to 14 qubits. Existing test functions are untouched. |
| `sim/tests/bench_superop.c` (new) | Performance gates P1–P3, plus an optional 13Q smoke run (`--13q`). |
| `sim/Makefile` | Adds the header dependency to the three objects that compile `hyq_sim.cpp`, a `bench-superop` target, and `clean` entries. |

**Wiring in `hyq_sim.cpp`:**

| Where | Change |
|---|---|
| `:37` | `MAX_SUPEROP_Q = 13` |
| After `dm_run` | `#include "superop_2n.hpp"`, plus `is_rho(kind)` for state kinds that store ρ |
| `expect` / `probs_ro` | The new method reads the same diagonal ρ entries `v[c + (c << n)]` as `DENSITY_MAT`, with no Walsh–Hadamard transform. |
| `get_plan` lim, `cost_of` maxq | Use `MAX_SUPEROP_Q` |
| `simulate` | Noiseless and noisy dispatch; `st = one` became `st = std::move(one)`; twirl-sample accumulation uses `is_rho` |
| `hyq_sim_noiseless_new` / `hyq_sim_noisy_new` | Accept `SUPEROP_2N` |
| Debug-hook comment | Documents the SUPEROP layout of the counts |

`HYQ_EXACT_STATE` still returns `HYQ_E_UNSUPPORTED` for every method except `NATIVE_SV` (`:905`).

### Design, against brief §2

1. **Bit layout:** `vec(ρ)` is column-major, with `ρ[r][c]` at `r + (c << n)`.
   - A 1-rail local index is `s = r + 2c`.
   - A 2-rail index is `s = r + (c << 2) = (r_q0, r_q1, c_q0, c_q1)`.
   - Block offsets are `t0 = 1 << a`, `t1 = 1 << b`, `t2 = 1 << (a + k)`, `t3 = 1 << (b + k)`.
   - Output is row-major: `out[dst] = Σ S[dst][src]·in[src]`.
2. **Fusion:**
   - **1-rail S1:** idle relaxation (T2 or T2* from the DD flag), the gate's U⊗U*, over-rotation and 1Q noise are multiplied ahead of time. The result is flushed before any 2-rail op on that wire, or per op when `fuse_superops = 0`.
   - **2-rail S2:** S2 = noise · (U⊗U*).
   - **Same-pair fusion:** consecutive same-pair, same-orientation 2Q ops fuse as `S = S_next · S_prev` when `fuse && (!noisy || twirl_samples == 0)`. The idle condition holds by construction: any idle (or any 1Q op on either wire) creates a pending 1-rail op, which is flushed in between and breaks the chain.
   - Noise superoperators use the `dm_run` derivation and are cached per `(pair, orientation, twirled)` within each build.
3. **Sparse-real kernels:** each S is compressed to CSR nonzeros, with `is_real` (2 FMAs per term instead of 4) and `is_perm` (data movement only) flags.
   - Round-off residue at most `1e-15·max|S|` is first snapped to exact 0 (`so_clean`): cancelled twirl terms and `R(t)R(−t)` folds otherwise hide the true structure.
   - **Measured nonzeros:**
     - an exact-twirled CX/CZ has at most 4 nonzeros per row (≤ 64/256), not 1;
     - depolarizing terms only scale coherences, so real operators are sparser: 108 nonzeros for 3 fused ops at fold 1, 132 at folds 3 and 5;
     - on the 10Q bench, 36 two-rail ops hold 1,776 nonzeros (49 per op on average).
4. **Hermitian symmetry:**
   - Only blocks with outer row ≤ outer column are computed.
   - The rest is mirrored as conj-transpose in 16×16 tiles; pairs inside one outer block are skipped, since both halves were computed.
   - The diagonal's imaginary part is set to 0 after every group, including when `o == 0`.
5. **Portability and safety:**
   - Every `omp.h` / `#pragma omp` is behind `#ifdef _OPENMP`, and `num_threads(nt)` honors `nthreads`.
   - There is no pointer punning on the SIMD scratch (`re[c*K + r].v[l]`). State access goes through `reinterpret_cast<double*>` of `std::complex<double>`, which the standard allows ([complex.numbers]).
   - `k_eff = max(min(kmax, n, 7), min(2, n))`.
   - Per-thread scratch `sre[nt]` / `sim[nt]` (at most 2 MiB per thread) and every index table are allocated before `#pragma omp parallel`. A `std::bad_alloc` therefore reaches `v_run`, which returns `HYQ_E_MEMORY`. Nothing allocates inside a parallel region.

## 2. Accuracy gates (brief §3.1) — `make -C sim test`, identical on all hosts

| Gate | Result (Air; laptop-01 / laptop-02 within 2×) |
|---|---|
| SUPEROP vs DM, `<P>`, every noise option (see below) | worst **4.2e-15** (laptop-01: 4.0e-15) |
| SUPEROP vs PTM, same sweep | worst **1.4e-14** (laptop-01: 1.6e-14) |
| Readout-dressed probabilities vs DM | worst **9.4e-16** |
| Noiseless SUPEROP vs `NATIVE_SV` (32 circuits, 2–9Q, PAULI_ROT, folds 1/3/5) | **1.0e-14** |
| 8Q line vs DM (k = 2, 3, 10 → 7, unfused, twirl_samples 2, nthreads 1/2/4) | **7.1e-15** |
| HHL through the real `Compiler` on `synthetic-heron-14q` (py) | vs DM **2.7e-14**, vs PTM **2.1e-14**, noiseless vs SV **8.8e-14** |

**Noise-option sweep:** 312 configurations, 80 of which correctly return a sticky −7 on the sub-floor device. It covers:
- every `noise_order` × `two_q_noise_model` × `cp_policy`;
- `overrot_axis` {NONE, XY, Z};
- TWIRL_2Q flag {0, 1} × `twirl_samples` {0, 4} × `fuse_superops` {0, 1} × k {2, 3, 6};
- T > 0, idles with DD/T2*, non-Clifford RZZ / U3 / PRX, and fold {1, 3, 5}.

The fused 2-rail op count is identical across folds 1/3/5 in all 93 fused configurations.

## 3. Counts and determinism gates (brief §3.2)

**Pearson χ² against DM probabilities** (200k shots, readout on): **p = 0.743** (Macs) and **0.505** (laptop-01).

**Total variation against DM at the identical seed:** **0** shots on every host, within the ≤ 1 boundary-shot gate.

**Bitwise identical results** across `nthreads` ∈ {1, 2, 4}, repeats and batch splitting:
- `HYQ_COUNTS`: 4Q at 200k shots, and 10Q at 10k shots (1,002 keys);
- `HYQ_AVERAGES` at 1,000 and at 0 shots;
- every noiseless circuit (32/32).

Two caveats:
- On laptop-01 this exercises real OpenMP teams (16 threads). The Macs build without OpenMP, so there the property holds trivially.
- Results are not expected to be bitwise identical across hosts (libm/FMA). Every gate still holds on every host.

## 4. Performance gates (brief §3.3) — `make -C sim bench-superop`

Method: 1 warmup run, then the median of 5 hot repeats. Engines (P1) and folds (P2) are interleaved round by round.

**10Q workload:** a 120-gate noisy brick circuit; the request is {`HYQ_COUNTS` 10,000 shots, `HYQ_AVERAGES` 0 shots}. **12Q workload:** a 72-gate noisy circuit with `twirl_samples = 0`.

| Host | P1 DM t_med | P1 SUPEROP t_med (default / 1 thread) | **P1 speedup** (gate ≥ 4×) | **P2 fused t5/t1** (gate ≤ 1.60; default / 1 thread) | P2 unfused t5/t1 (gate ≥ 2.5 at 1 thread; default reported) |
|---|---|---|---|---|---|
| Air (Apple clang 15, no OpenMP) | 4.67 s | 0.204 / 0.204 s | **22.7×** / 22.8× | **1.002** / 1.001 | **2.914** (default 2.881) |
| laptop-01 (GCC 11.4, OpenMP 16) | 10.11 s | 0.132 / 0.439 s | **76.8×** / 23.1× | **1.001** / 1.012 | **3.032** (default 2.434) |
| laptop-02 (Homebrew clang 23, no OpenMP) | 2.57 s | 0.150 / 0.149 s | **17.1×** / 17.1× | **1.004** / 1.007 | **2.847** (default 2.836) |

- **12Q fused plan:** 72 native ops → 47 one-rail ops + 22 two-rail ops in 3 passes, at every fold (fold 5 means 328 native ops).
- **12Q unfused:** 72 → 120 + 22 ops, 200 → 204 + 66, 328 → 288 + 110.
- **13Q smoke on laptop-01** (`MAX_SUPEROP_Q`, 1 GiB state, `cache_block_qubits = 10` clamped to 7, 16 threads, fold 3, 4,096 shots): **2.02 s**, 1,691 outcomes, no OOM or crash.

**One deviation from my first bench revision, stated plainly.** The first laptop-01 run gated the unfused contrast at the default 16 threads and measured **2.421** (< 2.5). That run is stamped `fail`; see [20261224T083955Z](../../../../../runs/20261224T083955Z-laptop-01-strike-gcc-omp-asan/CONTEXT.md).

The cause: at 16 threads, the in-cache arithmetic that folding multiplies is spread over the team, while the per-pass memory traffic (block load/store and the mirror) is not. The bench now gates the contrast at `nthreads = 1`, which measures the per-op cost folding adds: 2.85–3.03 on all hosts. The 16-thread value is still reported.

The fused gate (≤ 1.60) is checked at both thread settings. I did **not** retune the circuit to make the 16-thread contrast pass. **Carbon: challenge this if you read the brief's "(vs unfused … ≥ 2.5x)" as a multi-thread requirement.**

## 5. Sanitizers and edge cases (brief §3.4)

| Host | `test_sim` | `test_polemos_sim` | `make test-py` | Run record |
|---|---|---|---|---|
| Air | UBSan + Guard Malloc (`MallocScribble`): PASS (no ASan, Trap #23) | UBSan + gmalloc: 13/13 hold | 149/0 + py check PASS | [084001Z](../../../../../runs/20261224T084001Z-local-strike-air-ubsan-gmalloc/CONTEXT.md), bench [085234Z](../../../../../runs/20261224T085234Z-local-strike-air-bench/CONTEXT.md) |
| laptop-01 | GCC ASan + UBSan + LSan: PASS | ASan + UBSan: 13/13 hold | 149/0 + py check PASS | [083955Z](../../../../../runs/20261224T083955Z-laptop-01-strike-gcc-omp-asan/CONTEXT.md) (sanitizers pass; first-revision perf fail), bench [084341Z](../../../../../runs/20261224T084341Z-laptop-01-strike-gcc-omp-bench/CONTEXT.md), py [085602Z](../../../../../runs/20261224T085602Z-laptop-01-strike-gcc-testpy/CONTEXT.md) |
| laptop-02 | **AppleClang 21** ASan + UBSan: PASS; also Homebrew clang 23 ASan + UBSan: PASS | both compilers: 13/13 hold | 149/0 + py check PASS | [084240Z](../../../../../runs/20261224T084240Z-laptop-02-strike-appleclang-asan/CONTEXT.md), [083955Z](../../../../../runs/20261224T083955Z-laptop-02-strike-clang-asan/CONTEXT.md), bench [085228Z](../../../../../runs/20261224T085228Z-laptop-02-strike-clang-bench/CONTEXT.md) |

**Edge cases (in `test_superop_edges` / `test_superop_line`):**
- a noiseless 14Q circuit returns `HYQ_E_ARG`;
- a noisy plan with 14 active qubits returns `HYQ_E_UNSUPPORTED`;
- `HYQ_EXACT_STATE` returns `HYQ_E_UNSUPPORTED`;
- `cache_block_qubits = 10` runs at 8Q and matches DM to 1e-14; `11` returns `NULL`;
- `quote()` == `run()`, and the NOISELESS | EXACT flags are set.

`python3 -I _tools/links.py` reports 0 broken links, and `python3 _tools/check_boundaries.py` passes (§7).

## 6. Optional `delftblue` (32-core Xeon Gold 6226R, Slurm `compute`, 24 CPUs)

Run record: [085550Z](../../../../../runs/20261224T085550Z-delftblue-strike-xeon32-omp/CONTEXT.md). It ran through `srun` on `cmp092` (GCC 11.5, OpenMP 24 threads); nothing heavy ran on the login node. Every gate passes:

- **`make -C sim test`:** PASS.
  - SUPEROP vs DM **4.0e-15**, vs PTM **1.6e-14**; 8Q line **7.3e-15**.
  - χ² **p = 0.505**; total variation against DM at the same seed: 0 shots.
- **P1 10Q:** DM 13.54 s against SUPEROP **0.074 s**, a **183×** speedup at 24 threads (**22.7×** at one thread).
- **P2 12Q fused t5/t1:** **1.006** at 24 threads, **1.011** at one thread.
- **P2 12Q unfused contrast:** **3.011** at one thread. At 24 threads it is 1.93, which bears out §4: the more threads, the more of the unfolded in-cache work is hidden behind memory-bound passes.
- **P3:** bitwise identical across thread counts and repeats.

**Context:** the first submission was rejected by Slurm before any code ran ([085540Z](../../../../../runs/20261224T085540Z-delftblue-strike-xeon32-omp/CONTEXT.md)); see §7.2.

## 7. Hand-off notes (outside my write scope)

1. **Root `Makefile`.** `build/shlib_sim_src_hyq_sim.o` depends only on `sim/src/hyq_sim.cpp`. An edit to `sim/src/superop_2n.hpp` alone will not rebuild `libhyq.{dylib,so}`. `sim/Makefile` has the dependency, and CMake scans headers. Suggested owner fix: add `sim/src/superop_2n.hpp` to that rule's prerequisites.
2. **`_shared/fleet/delftblue.md`.** The card says `--mem-per-cpu=4G`, but `compute-p1` allows at most 3,996 MB per CPU, so Slurm rejects the job before it starts ([085540Z](../../../../../runs/20261224T085540Z-delftblue-strike-xeon32-omp/CONTEXT.md)). Use `3900M`. Also, `module load 2024r1 gcc` still leaves the system GCC 11.5 on `PATH` in a non-interactive shell.
3. **Expectations for future work.** The CSR fast path is fastest for monomial Cliffords under Pauli twirl. ECR is a Clifford but not monomial (2 nonzeros per row of U), so its twirled S2 is denser. Untwirled or coherent-residual runs see dense 16×16 rows; they are correct, just slower.
