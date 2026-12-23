# r003 `02_strike` — strike report (`libhyq_sim`)

**Striker:** Claude Opus Hitman · **Date:** 2026-12-23 · **Auditor next:** Carbon (`03_polemos`)

## Deliverables (all inside `sim/`)

| File | What |
|---|---|
| `sim/src/hyq_sim.cpp` | C++17. Implements `hyq_sim_options_init`, `hyq_sim_noiseless_new` and `hyq_sim_noisy_new`.<br>Struct `Sim { hyq_backend base; Impl *impl; }` with `static_assert(offsetof(Sim, base) == 0)`, `abi = HYQ_ABI (3)` and `base.self = sim`.<br>`run` and `quote` catch every C++ exception and map it to `HYQ_E_MEMORY` or `HYQ_E_BACKEND`. |
| `sim/tests/test_sim.c` | C99 kill gate through the frozen ABI. Mock `hyq_compile_fn` (no `compile/` include) on a 5-qubit device with all pairs in mixed orientation and permuted layout `k → (3k+2) mod 5` |
| `sim/tests/bench_sim.c` | `PTM_PAULI` walltime vs fold and threads (12–13-qubit line, twirled CZ layers) |
| `sim/Makefile` | `test`, `test-asan`, `test-ubsan`, `bench`. The `-fopenmp` probe falls back to 1 thread on Apple clang. |
| `sim/CMakeLists.txt` | `hyq_sim` → `hyq_core` (+ `OpenMP::OpenMP_CXX` if found); ctest `sim_kill_gate`. `enable_testing()` is local because the root enables it only after the loader. |

**Implemented methods:**
- `PTM_PAULI` (4): noisy and noiseless.
- `DENSITY_MAT` (6): noisy and noiseless, used as the referee.
- `NATIVE_SV` (1): noiseless only.

**Deferred, returning `NULL`:** `SCALUQ_SV`, `QULACS_SV`, `SUPEROP_2N` and `TRAJECTORIES`. `noisy_new` also returns `NULL` for `NATIVE_SV` and when `!compile_cb`.

## Two independent noise derivations (the referee is not a copy)

- **`PTM_PAULI`.**
  - Uses the closed-form composed `(u,d,c)` table for both orders.
  - Builds the Pauli-basis PTM `[[1,0,0,0],[0,c,0,0],[0,0,c,0],[d−u,0,0,1−u−d]]`.
  - 2Q correlated: `(R_j⊗R_k)·diag(1,λ₂…)` in the requested order. 2Q local: `C_j⊗C_k`.
  - Exact twirl is `diag(diag(N))`, giving `kind=2` monomials `M = diag(N)·G`. Contiguous same-pair monomials compose `src`/`coef` in place.
  - Runs on the seed's k-qubit cache-blocked engine, 8-wide `vector_size(64)` through an `alignas(64)` wrapper with no pointer punning, and `#ifdef _OPENMP`.
- **`DENSITY_MAT`.**
  - Separate relaxation channels (the identity-first Kraus set of noise-math §1) and depolarizing Kraus sets.
  - Composed as computational-basis superoperators in the requested order, applied unfused, gate by gate.
  - Twirl is the **brute-force average over all 16 two-qubit Pauli conjugations** of the superoperator.
  - `DIRECT_PTM` goes through the PTM → superoperator map.
  - Unitaries are applied as `U` on the row bits and `U*` on the column bits of `vec(ρ)`.
- **Shared between both paths** (it is not itself a derivation): calibration (p, λ, κ), readout and the marginalisation onto `nat->layout`.

**Anchoring check.** The `1 − p` formulas were re-derived from `F_avg = (d·F_pro + 1)/(d + 1)` with `Tr R = 1 + λ(a + 2b)` (1Q) and `1 + λ₂((1+s_j)(1+s_k) − 1)` (2Q correlated). They match `_shared/noise-math.md` §2 exactly.

## Measured results

| Gate (brief) | Measured | Requirement |
|---|---|---|
| `PTM_PAULI` vs `DENSITY_MAT`. 108 noise configs over {DEPOL, THERMAL, DIRECT} × {CORRELATED, LOCAL} × {CLIP_AER, RESCALE_TIME} × {OVERROT NONE, XY, Z (δ=0.07)} × twirl tag on/off × nominal and sub-floor devices, with T=60 mK (p_e≈0.02), `idle_before` with T2 (DD) / T2star, `cache_block_qubits` ∈ {2,6} and `fuse_superops` ∈ {0,1}. × fold {1,3,5} × 30 observables (all 16 Z-strings plus 14 random X/Y/Z mixes) | worst **1.75e-14** (Air, laptop-02), **1.43e-14** (laptop-01) | ≤ 1e-12 |
| Fused `kind=2` count identical for fold 1, 3, 5 (twirled) | 4/4/4 (7/19/31 native ops); bench 44/44/44 at 12 qubits | identical |
| `hyq_readout_fix_new(sim)` vs readout-free sim (PTM and DM, AVERAGES) | **4.4e-16** to 1.3e-15 | ≤ 1e-12 |
| `CP_STRICT` sub-floor calibration | `-7`, sticky on `quote()` and `run()`: `HYQ_E_CALIBRATION: Q1 eps1=1.000e-05 below relaxation floor 7.037e-03 (CP_STRICT); Q4 eps1=2.000e-05 below relaxation floor 5.674e-03 (CP_STRICT)` | names Q1/Q4 |
| `NATIVE_SV` vs `ref_sim` (40 random circuits of 2–7 qubits, all 18 gates including `PAULI_ROT`) | **5.6e-16** | ≤ 1e-13 |
| Noiseless SV/PTM/DM ⟨P⟩ vs `ref_sim` | 6.0e-15 | — |
| WHT `COUNTS` (noisy PTM, readout on, 200k shots) vs DM probabilities: χ² | p = 0.65 (Air), 0.81 (laptop-02); DM and SV counts also pass | p > 1e-3 |
| `quote()==run()` | circuits, shots and `two_qubit_gates` equal for 3 mixed items (AVERAGES, tail, COUNTS) and for the noiseless backend | equal |

**Contracts tested:**
- Structural problems return `NULL`: NULL hw/opts/cb, `struct_size`, enum ranges, NaN over-rotation, noisy `NATIVE_SV`, deferred methods, negative nthreads.
- Request-level errors:
  - `EXACT_STATE` on a noisy backend returns `HYQ_E_UNSUPPORTED`.
  - COUNTS with 0 shots, even fold, observable or qubit out of range, NULL theta, and NULL req/out return `HYQ_E_ARG`.
  - An empty batch returns OK.
- Shot handling: shared Z-batch for diagonal observables (real draws); `SYNTHETIC_SHOTS` for non-diagonal Bernoulli and for `analytic_shots=1`.
- The keyed RNG `(seed, req_id, item_idx, draw_idx)` is deterministic.
- `twirl_samples>0` calls `compile_cb` with `twirl_instance ≥ 1`.
- Flags and error semantics mirror `ref_sim`, which I probed as a black box: request-level failure with no reply, and `EXACT|NOISELESS` etc.

## Sanitizers, builds and runs

| Host | Toolchain | `make -C sim test` | `test-asan` | Run |
|---|---|---|---|---|
| Air | Apple clang 15 | pass | n/a (Darwin 27 ASan init bug, trap #23). `test-ubsan` + Guard Malloc pass | local |
| laptop-01 | gcc 11.4 + **OpenMP** | pass | **pass** (ASan+UBSan+LSan) | [run](../../../../../runs/20261223T180754Z-laptop-01-strike-test-asan-gcc-omp/CONTEXT.md) |
| laptop-02 | Apple clang 21 | pass | **pass** (ASan+UBSan) | [run](../../../../../runs/20261223T180855Z-laptop-02-strike-final-asan-clang21/CONTEXT.md) |

- **Earlier failing laptop-01 records, kept on purpose:**
  - [180635Z](../../../../../runs/20261223T180635Z-laptop-01-strike-test-asan-gcc-omp/CONTEXT.md): LSan caught a leak **in the test**, which did not destroy the inner backend under `readout_fix` (the wrapper doesn't own it). Fixed.
  - [180723Z](../../../../../runs/20261223T180723Z-laptop-01-strike-test-asan-gcc-omp/CONTEXT.md): `timespec_get` is hidden by glibc under `-std=c99`; the bench now uses `clock_gettime`.
- **Other gates:**
  - Root CMake: `ctest` passes 6/6, including `sim_kill_gate` and `compile_kill_gate`.
  - `check_boundaries.py` passes.
  - Warnings are errors under `-pedantic -Wall -Wextra` for both C++17 and C99, with gcc and clang.

## OpenMP timings (laptop-01, i7 16 threads; 12-qubit line, 8 layers of SX+RZ and twirled CZ; 44/132/220 native 2Q gates at fold 1/3/5)

| threads | fold 1 | fold 3 | fold 5 | fused kind1/kind2/kind3, passes |
|---|---|---|---|---|
| 1 | 1.299 s | 1.301 s | 1.306 s | 90/44/0, 8 |
| 2 | 0.736 s | 0.730 s | 0.740 s | same |
| 4 | 0.506 s | 0.507 s | 0.507 s | same |
| 8 | 0.433 s | 0.436 s | 0.420 s | same |
| 16 | 0.450 s | 0.452 s | 0.451 s | same |

- **13 qubits, all threads:** 2.12 s at every fold (97/48/0, 11 passes).
- **laptop-02, 1 thread (no OpenMP in Apple clang):** 0.53 s at 12 qubits.
- **Fold cost:** fold 3 and fold 5 cost the same walltime as fold 1, because the folded monomials fuse.
- **Comparison with the seed:** the seed's "~0.38 s at 12Q on 2 cores" was measured on a different circuit, so I did not reproduce it one-to-one.

## Decisions and gaps (for the auditor)

- **`quote().seconds = 0`.** This matches `ref_sim`'s convention, which I probed. `run().seconds` is measured steady-clock wall time. "`quote()==run()`" is asserted on circuits, shots and `two_qubit_gates`.
- **Noisy `two_qubit_gates`** counts every 2Q op in the compiled `hyq_native`, folds included. It is not reduced by fusion.
- **Noiseless 2Q cost** is the 2Q gate count × fold, with `PAULI_ROT` of weight w billed as 2(w−1). Note that `ref_sim`'s own quote reports 0 here.
- **Idle windows are never rescaled.** `CP_RESCALE_TIME` rescales only the anchored gate relaxation (κ on `t1`/`t2`).
  - `RESCALE_TIME` combined with over-rotation on a sub-floor qubit is unreachable, because over-rotation alone exceeds ε. It returns sticky `-7` "unreachable by time rescaling", and this is tested.
  - Under STRICT and RESCALE, `T2 > 2·T1` returns `-7`; `CLIP_AER` caps it.
- **`DIRECT_PTM` conventions.** `gst_ptm1` and `gst_ptm2` are used as the gate's noise channel, applied after the gate unitary and after V(δ). `gst_ptm2`'s low base-4 digit is `pairs[2e]`, and reversed ops are digit-swapped.
  - The tables must be trace-preserving (row 0 = e₀) and CP (Choi λ_min ≥ −1e-9, Jacobi), else `-7` naming the qubit or pair.
  - Idles still use T1/T2.
- **Gate relaxation** uses `T2`. Idles use `T2` with `DD_PULSE`, else `T2star` (or `T2` when NULL).
- **`EXACT_STATE`** is available only on noiseless `NATIVE_SV`. Noiseless PTM/DM return `HYQ_E_UNSUPPORTED`.
- **Size limits:** PTM ≤ 13 active qubits, DM ≤ 11, SV ≤ 26, else `HYQ_E_UNSUPPORTED`. Active qubits are those touched by an op or the layout, so spectators cost nothing.
- **Plan cache.** Plans are deep copies, keyed by `(id, has_tail, tail_id, fold, twirl_instance)` and checked against `nqubits`/`nparams`/`nops`, with up to 64 entries. Theta rebinding never recompiles.
- **`twirl_samples>0`** is tested for plumbing only: the mock does not apply Pauli dressings, so sample-average convergence to the exact twirl is not measured here. It needs `compile/`'s real twirl, which is a candidate cross-library test after both rounds land.
- **Extra exported symbol:** `hyq_sim__debug_counts` (test-only introspection of fused-op counts). It is not in any header and does not change the ABI.
- **alice3** was not run: `ssh-gw.alice.universiteitleiden.nl:22` timed out all afternoon. laptop-01 and laptop-02 cover the brief's "`laptop-01`/`laptop-02`/`alice3`".
