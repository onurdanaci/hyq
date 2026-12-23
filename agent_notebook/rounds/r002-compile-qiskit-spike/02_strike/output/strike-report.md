# r002 `02_strike` — strike report (`libhyq_compile`)

**Striker:** Claude Opus Hitman · **Date:** 2026-12-23 · **Auditor next:** Carbon (`03_polemos`)

## Deliverables (all inside `compile/`)

| File | What |
|---|---|
| `compile/src/hyq_compile.c` | Every symbol in `compile.h`. Pure C99. Dual Pass 1: `-DHYQ_HAVE_QISKIT_C=1` → real `qk_transpile`, else built-in router |
| `compile/tests/test_compile.c` | Kill gate: error contracts, fold counts, tail, QASM3/DD, twirl keys, Pass 1 cache, full state sweep |
| `compile/Makefile` | `test`, `test-asan`, `test-ubsan`, `spike` (Qiskit C + `otool -L`/`ldd` libpython check), `qiskit-probe` |
| `compile/CMakeLists.txt` | `hyq_compile` → `hyq_core`; ctest `compile_kill_gate` |

## Pass order as implemented

1. **Optimize & route.**
   - Logical lowering: `PAULI_ROT` becomes a basis change, a CX ladder, `RZ` and the un-ladder.
   - Routing: Dijkstra SWAP insertion. Edge weight is `-ln(1-eps2)` when `noise_aware`, else hop count.
   - 2Q lowering: an exhaustive 24×24 local-Clifford search maps every CX/CZ/ECR/SWAP onto the native entangler in either direction. This covers reversed CX/ECR on one-way edges.
   - `RZZ` with `pauli_twirl_2q=1` becomes `CX·RZ·CX` even when RZZ is native. With no Clifford 2Q gate native the run returns `HYQ_E_UNSUPPORTED`.
   - Merge: constant 1Q runs are re-synthesised in SU(2). Every re-synthesis is multiplied back and checked to 1e-10, or `HYQ_E_NUMERIC`. Parametric `RZ` chains fuse affinely. 2Q inverse pairs cancel when `opt≥1`.
   - Caching: Pass 1 is cached per compiler on `(body->id, has_tail, tail->id, FNV content hash)`, with 4 entries. It never sees `fold` or `twirl_instance`, so `layout[]` is invariant by construction.
2. **Fold.** Each odd `fold` emits `G (G† G)^{(fold-1)/2}`, and copies `1..fold-1` are tagged `FOLDED`.
   - 1Q gates are folded when `fold_one_qubit=1`. Virtual `RZ` is skipped.
   - `SX†` becomes `RZ(π) SX RZ(π)`: one physical pulse.
   - Every fold copy gets its own segment id.
3. **Twirl.** Clifford 2Q ops are tagged `TWIRL_2Q`.
   - `twirl_instance 0` leaves them undressed.
   - `≥1` applies a uniform 2Q Pauli from SplitMix64 keyed on `(seed, body id, has_tail, tail id, fold, twirl_instance, gate_idx)`.
   - The output Pauli comes from numerically built conjugation tables for CX, CZ, ECR and SWAP.
4. **Merge 1Q only.** Merges are segment-local, so nothing merges across a `FOLDED` boundary, and no 2Q cancellation happens here.
5. **ALAP schedule.** Durations are `t1[q]`, `t2[pair]`, and 0 for virtual RZ. `idle_before` is filled on both wires.
6. **DD.** Idle windows `≥ dd_min_idle_us` are tagged `DD_PULSE`. Initial ground-state idles are excluded.
   - When only one wire of a 2Q op qualifies and `virtual_rz=1`, a preceding `RZ(0)` tagged `DD_PULSE` carries the idle.
   - CPMG (`X X`) and XY4 (`X Y X Y`) pulses and delays are emitted only in `export_qasm3`. That export defines `ecr` as Qiskit's `rzx(π/4); x; rzx(-π/4)`, plus `rzz` and `prx`.

Angles stay affine throughout: there is no `acos` or `atan2` on symbolic angles. ZYZ decomposition is used only on constant matrices.

## Measured results

The state sweep covers:
- 3 topologies: synthetic Heron `CZ,RZZ,SX,RZ,X` (6q), Eagle `ECR,SX,RZ,X` (6q) and ourense `CX,U3,SX,RZ,X` (5q). Edges are directed, with one-way and reversed edges.
- `pauli_twirl_2q` ∈ {0,1}, `opt_level` 0..3, `dd_kind` cycling through NONE, CPMG and XY4.
- 4 random 4-logical-qubit bodies using all 18 gates, with affine multi-parameter angles, `PAULI_ROT`, `SWAP`, `RZZ` and `ECR`.
- For each body, all 16 computational prep states plus 4 Clifford prep states.
- `fold` ∈ {1,3,5}, `twirl_instance` ∈ {0,1,2}, and 2 θ bindings per compile, one of them random in [-4,4].

That makes **11,520 compiles** per host. Each compiled and rebound `hyq_native` runs on `hyq_ref_statevector_new` over `nphysical` qubits and is compared, global-phase aligned, through `layout[]`.

| Host / toolchain | Pass 1 | Checks | Worst ‖Δψ‖∞ | Worst ancilla leak | Run |
|---|---|---|---|---|---|
| Air, Apple clang 15, UBSan + Guard Malloc | built-in | 18,905,329 / 0 fail | 1.4e-14 | 6.1e-14 | local |
| laptop-01, gcc 11.4, ASan+UBSan+LSan | built-in | 18,905,329 / 0 fail | 1.7e-14 | 6.2e-14 | [run](../../../../../runs/20261223T174721Z-laptop-01-strike-final-asan-gcc/CONTEXT.md) |
| laptop-02, Apple clang 21, ASan+UBSan | built-in | 0 fail | 1.4e-14 | 6.1e-14 | [run](../../../../../runs/20261223T174637Z-laptop-02-strike-test-asan-clang21/CONTEXT.md) |
| laptop-02, Apple clang 21, ASan+UBSan | **Qiskit C 2.6.3 `qk_transpile`** | 12,796,165 / 0 fail | 1.6e-12 | 2.4e-14 | same run |
| laptop-02 spike, `-O2` | **Qiskit C 2.6.3** | 12,796,165 / 0 fail | 1.6e-12 | 2.4e-14 | [run](../../../../../runs/20261223T174632Z-laptop-02-strike-qiskit-c-spike/CONTEXT.md) |

All rows meet the gate of ‖Δψ‖ ≤ 1e-10 and ancilla ≤ 1e-12.
- **Qiskit residual.** The Qiskit path's 1.6e-12 comes from round-tripping angles through `qk_param_str` text. It is still 60× inside the gate.
- **Qiskit check count.** The Qiskit path runs fewer checks because it emits fewer ops.

**Fold counts.** These are exact multiples (asserted for every topology, `fold_one_qubit` ∈ {0,1} and both twirl settings). Representative body of 20 random gates, `opt=1`, `twirl_instance=0`:

| Topology | Built-in: non-virtual 1/3/5 | Built-in: 2Q 1/3/5 | Qiskit C: non-virtual 1/3/5 | Qiskit C: 2Q 1/3/5 |
|---|---|---|---|---|
| Heron | 98 / 294 / 490 | 30 / 90 / 150 | 62 / 186 / 310 | 18 / 54 / 90 |
| Eagle | 43 / 129 / 215 | 11 / 33 / 55 | 26 / 78 / 130 | 5 / 15 / 25 |
| ourense | 77 / 231 / 385 | 27 / 81 / 135 | 50 / 150 / 250 | 16 / 48 / 80 |

**Also asserted in every sweep compile:**
- no `PAULI_ROT` in the output;
- every gate is in `native_mask`;
- every 2Q op matches a directed `hw->pairs` edge;
- no `RZZ` under twirl;
- every 2Q op is tagged `TWIRL_2Q` under twirl;
- `layout[]` is identical across fold and twirl.

**Error contracts:**
- `hyq_compiler_new` returns NULL on: NULL `hw`/`opts`, bad `struct_size`, `opt_level` of 4 or -1, TKET, `nqubits=0`, mask bit 17 or 20, out-of-range pairs, negative or NaN `t1`, NaN `eps2`.
- `hyq_compiler_run` returns `HYQ_E_ARG` on: NULL `body`/`out`, `fold` of 0, 2 or -3, `nqubits > hw`, a qubit that is out of range or negative, `param ≥ nparams`, `PAULI_ROT` bits ≥ nqubits (including bit 63), a tail with params, and a tail `nqubits` mismatch.
- QASM3:
  - the sizing query works;
  - NULL theta, NaN theta and NULL `written` return `HYQ_E_ARG`;
  - `buf_cap == len` returns `HYQ_E_MEMORY`;
  - `buf_cap == len+1` returns OK.
- DD tags are absent for `NONE` and present for CPMG/XY4, and the pulses are emitted.

**Build gates:**
- `make -C compile test`, `test-asan` (laptop-01, laptop-02) and `test-ubsan` all exit 0.
- `check_boundaries.py` passes and `links.py` reports 0 broken.
- Root CMake: `ctest` passes 5/5, including `compile_kill_gate`.

## Qiskit C probe status

- **Spike passes.**
  - `test_qiskit_c_spike` links `libqiskit_cext.dylib` only. **`otool -L` shows zero libpython**: the dependencies are `libqiskit`, `libSystem` and nothing else.
  - The full kill gate passes with Pass 1 running through `qk_transpile`.
  - There is one `QkParam` symbol per index `0..nparams-1`, never deduplicated by name. Output angles are parsed back as affine, and any non-affine output fails loudly with `HYQ_E_NUMERIC`.
- **laptop-02 fleet card was inaccurate.**
  - `_shared/fleet/laptop-02.md` claims a `~/venvs/hyq-compile` venv with Qiskit 2.6.3 and a Qiskit C library. Neither existed.
  - I built Qiskit C 2.6.3 there, user-local with no sudo:
    - `rustup` (minimal) went into `~/.cargo`.
    - `uv` provided Python 3.12, because the pyo3 build needs Python ≥3.10 and the system Python is 3.9.6.
    - Build command: `git clone --branch 2.6.3 … ~/hyq_work/deps/qiskit-2.6.3 && PYO3_PYTHON=… make c`, which took about 2 minutes.
  - Use it with `QISKIT_C_ROOT=$HOME/hyq_work/deps/qiskit-2.6.3/dist/c`. The dylib's install name is the absolute `target/release/deps` path, which is fine for the spike.
  - **Neon: please correct the fleet card.** It is not mine to edit.
- **New trap (proposed for `_shared/traps.md`, Neon-owned).**
  - `qk_transpile` is **not bit-reproducible between calls**, even with a fixed `seed` and `RAYON_NUM_THREADS=1`.
  - Over the same sweep, 201–234 bodies came back with a different `final_layout` on ourense. The likely cause is Rust `HashMap` per-instance hash randomisation in layout/routing tie-breaks.
  - Fix in place: the Pass 1 cache. One `qk_transpile` runs per `(body id, has_tail, tail id, content)` per compiler, so layout is invariant across fold and twirl.
  - Across compiler instances or processes, the Qiskit Pass 1 is reproducible only up to that randomisation. The built-in Pass 1 is fully deterministic.
- **The built-in Pass 1 is the default** whenever `QISKIT_C_ROOT` is unset. The Air, laptop-01 and alice have no Qiskit C.

## Gaps and limits (for the auditor)

- **alice3 ASan was not run.** `ssh-gw.alice.universiteitleiden.nl:22` timed out repeatedly at strike time, and alice4 did too. The brief lists laptop-01, laptop-02 and alice3 for `test-asan`. Two of the three passed, and I will add alice3 when the gateway returns.
- **TKET:** `HYQ_COMPILER_TKET_CPP` returns `NULL`, as the brief says (deferred).
- **Initial layout** is the identity in the built-in router; there is no SABRE-style layout search yet. The Qiskit path uses Qiskit's own layout.
- **1Q parametric fusion** covers co-axial affine RZ addition and constant-run re-synthesis. Pauli/Clifford pull-through of constants across parametric rotations is not implemented. That is a missed optimisation, not a correctness issue.
- **Qiskit-path limits.** When `nparams > 64` the Qiskit path falls back to the built-in router, because the parser holds 64 symbols. Each affine angle holds at most 8 θ terms; overflow just stops fusion.
- **`hyq_compiler_error`** is per compiler and not thread-safe. A compiler instance must not be shared across threads.

---

## Re-strike 1 (after Carbon `03_polemos` fail @ `54e7c34`: 4 hold / 8 broken)

All fixes are in `compile/src/hyq_compile.c`, with test-build flags in `compile/Makefile` and `compile/CMakeLists.txt`; no header was touched.

### Carbon's driver gives 10 hold / 2 broken, and both remaining failures are defects in the probe file
These are in `compile/tests/test_polemos_compile.c`, which is Carbon's file; I did not edit it.

- **P07, second half (SWAP):** the probe calls `hyq_compiler_destroy(c)` and *then* reads `nat->nops`. `nat` points into the destroyed compiler. ASan reports `heap-use-after-free` inside the probe on laptop-01 and laptop-02, and MallocScribble gives nops = 0x5555….
- **P11, first half (300q line):** the probe fills `d.pairs[]` *before* `init_dev()`, whose first statement is `memset(d, 0, …)`. Every edge becomes (0,0), and `hyq_compiler_new` correctly rejects self-loops, returning NULL; then `hyq_compiler_run(NULL, …)` = −1. The audit's "path[256] truncation" diagnosis was never reached. The truncation was still a real limit and is fixed (see below).
- **P11, second half on the Qiskit path:** "disconnected CX(0,2) returned 0". On edges (0,1),(2,3), Qiskit's layout can place logical 0 and 2 on one connected pair, so HYQ_OK is correct. Only the built-in router's trivial layout makes this unroutable. Truly unroutable programs are now `HYQ_E_UNSUPPORTED` on both paths (#9 below).
- **Evidence:** with exactly those two probe lines corrected (scratch copy, not committed), P07 and P11 **hold** under ASan+UBSan on laptop-01 (gcc), laptop-02 (clang, built-in and Qiskit) and the Air (UBSan + Guard Malloc). Requested probe fixes: read `nat->nops` before destroy (P07), and move the edge loop after `init_dev` (P11).

### Blockers and fixes
| Blocker | Fix |
|---|---|
| #1 P01: hw validation | `bad_cal()` checks T1 > 0; 0 < T2, T2star ≤ 2·T1; ro_u, ro_d ∈ [0,1] with sum < 1; freq > 0; finite temperature; `native_mask ≠ 0`. It runs before `pairs[]` is read, and `npairs ≤ n(n−1)`. The allocation size is computed in `size_t`. |
| #2 P02: QASM3 inf/nan | `!isfinite(theta)`, plus a pre-pass that binds every angle and rejects non-finite values before anything is emitted. |
| #3 P03: trailing and spectator idles | The scheduler appends a terminal `RZ(0)` carrier per layout qubit that idles before the makespan T, carrying the window in `idle_before`. Touched qubits get DD-tagged when it fits; never-touched ground-state qubits do not. This needs a native virtual RZ, the same rule as the existing 2Q-split DD carrier; otherwise trailing idles are not representable in `hyq_native` (no ABI change). |
| #4 P04: DD physics | DD pulses use native gates only: X = `x`, else `sx; sx`; Y = `y`, else `rz(−π/2); X; rz(π/2)`. Tagging and QASM3 require `dd_fits()`: the window reaches `dd_min_idle_us` **and** the whole sequence fits. Exposed by #3: XY4 on Eagle used to emit a raw `y`. |
| #5 P05: zyz near π | Probe holds; no change. |
| #6 P06: SX fold with `virtual_rz = 0`; S/SDG | If G† needs more physical pulses than G, the fold uses G·(P·P)^k with P a native self-inverse pulse (X, else Y). The unitary is exact and the pulse count scales exactly 3×/5×. `S`↔`SDG` is used only when native; otherwise it is synthesized. |
| #7 P07: PRX, reverse SWAP | PRX lowering, both parametric and constant: U3(t,p,l) ≅ PRX(t, p+π/2)·RZ(p)·RZ(l). Without RZ, RZ(γ) ≅ PRX(π, γ/2)·PRX(π, 0). A native SWAP is placed on a reverse edge. A native SWAP now stays in the Qiskit `QkTarget`, and duplicate directed pairs are skipped there. |
| #8 P08: twirl absorption, flags, RZ fusion | At opt_level 0, `merge_runs` re-synthesizes only runs containing a twirl/Clifford K_C1 (absorption without other optimization). Twirl dressings inherit FOLDED. `fuse_rz` runs again after `merge_runs`. |
| #9 Qiskit C findings | A union-find routability pre-check returns `HYQ_E_UNSUPPORTED` when no layout can route (largest interaction component larger than the largest coupling component; covers npairs = 0). `noise_aware = 0` now passes zero error to the target. P09 (cache thrash) and P10 (10 affine terms, θ = 1e5) already held. **Residual:** the precision of `qk_param_str` is Qiskit's string formatting; the parsed coefficients are covered by the Qiskit-path state sweep (worst 3.5e-14). |
| #10 P11/P12 | `path[256]` is replaced by an nq-sized buffer. `fold × |pass 1| ≤ 2^24` ops is checked before folding (INT32_MAX returns −1 immediately; the segment counter stays in range). `circ_hash` hashes only the fields the gate uses. |
| Makefile/CMake | The test build gets `-DHYQ_HAVE_QISKIT_C=1` when `QISKIT_C_ROOT` is set, so the banner and paths match the library. |

### New regression tests in my suite (each fails on the pre-fix source)
- XY4 pulses native-only (no raw `y` on Heron).
- Reverse-edge native SWAP compiles to 1 op.
- CZ+PRX without RZ is exact.
- CX(0,265) on a 300-qubit line.
- Unroutable programs return UNSUPPORTED on both paths.
- A fourth sweep topology, `synthetic_iqm_prx` (CZ + PRX + virtual RZ): 15,360 compiles in total.

### Re-strike runs (final source)
| Run | Host / Pass 1 | My kill gate | Carbon's driver | P07/P11 with probe defects corrected |
|---|---|---|---|---|
| [20261223T191228Z-laptop-01-restrike-final-asan-gcc](../../../../../runs/20261223T191228Z-laptop-01-restrike-final-asan-gcc/CONTEXT.md) | laptop-01 gcc 11.4, built-in | PASS (test + ASan): 15360 compiles, worst 1.55e-14, 0 failures | 10/2 (probe UAF + probe memset) | both HOLD |
| [20261223T191305Z-laptop-02-restrike-final-asan-clang-builtin](../../../../../runs/20261223T191305Z-laptop-02-restrike-final-asan-clang-builtin/CONTEXT.md) | laptop-02 clang 23, built-in | PASS: worst 1.30e-14 | 10/2 (same) | both HOLD |
| [20261223T191431Z-laptop-02-restrike-final2-asan-clang-qiskit](../../../../../runs/20261223T191431Z-laptop-02-restrike-final2-asan-clang-qiskit/CONTEXT.md) | laptop-02 clang 23, **Qiskit C 2.6.3** | PASS: worst 3.54e-14 | 10/2 (same; P11's Qiskit half is the layout point above) | P07 HOLD |

Earlier runs of this re-strike, superseded by the table above:
- [190948Z laptop-01](../../../../../runs/20261223T190948Z-laptop-01-restrike-asan-gcc/CONTEXT.md)
- [191024Z laptop-02 built-in](../../../../../runs/20261223T191024Z-laptop-02-restrike-asan-clang-builtin/CONTEXT.md)
- [191042Z laptop-02 Qiskit](../../../../../runs/20261223T191042Z-laptop-02-restrike-asan-clang-qiskit/CONTEXT.md)
- [191322Z laptop-02 Qiskit](../../../../../runs/20261223T191322Z-laptop-02-restrike-final-asan-clang-qiskit/CONTEXT.md), before the `noise_aware` fix.

Other checks:
- **Air (clang 15):** `make -C compile test` passes; the driver gives 10/2 (same two). `check_boundaries.py` passes.
- **Open:** alice3 unreachable.

---

## Re-strike 2 (after Carbon re-audit #1 @ `05b8599`: built-in 15/1, Qiskit C 14/2; Wave-2 P14, P15)

| Blocker | Fix (`compile/src/hyq_compile.c`) |
|---|---|
| P14 (Qiskit C): the 4-entry Pass-1 FIFO evicts between ZNE folds once a batch has ≥ 5 (body, tail) pairs, so the non-reproducible `qk_transpile` re-runs and `layout[]` drifts | The Pass-1 cache is now a growable array (doubling from 8, up to `P1_CACHE_MAX = 65536` entries; FIFO eviction only beyond that cap). It is freed in `hyq_compiler_destroy`. |
| P15 part 1 (Qiskit C): `qk_routable` compared only the largest components, so 2+2 logical pairs on a 3+1 map passed the pre-check and `qk_transpile` failed with −4 | Exact bin-packing of the logical component sizes (≥ 2) into the hardware component sizes, by DFS with equal-capacity symmetry pruning and a 2^20-node budget. An undecided search counts as routable, so the pre-check never rejects a routable circuit. |
| P15 part 2 (both): parametric 1Q on pure CZ + PRX (no RZ) returned −2 | New `emit_u3_aff` branch. PRX(π, γ/2)·PRX(π, 0) = −RZ(γ), so U3(t, p, l) = PRX(t, p + π/2)·RZ(p + l) is lowered to PRX(π, 0), PRX(π, (p+l)/2), PRX(t, p+π/2) (time order). Zero constant angles are skipped; if the affine-term budget overflows, it falls back to two RZ lowerings. |
| `qk_pass1` reverse SWAP | A symmetric native SWAP from `qk_transpile` is flipped onto the reverse directed edge, like CZ and RZZ (`|| hg == HYQ_SWAP`). |

**Regressions in `compile/tests/test_compile.c`** (`test_wave2`; 197 new checks; the RNG state is saved and restored, so the audited random sweep is unchanged):
- **CZ+PRX parametric RZ / RY / U3 / RX / RZZ / H:** compiled at opt 0–3 × fold {1, 3}; exact against the reference state vector (err < 1e-12, native-only PRX/CZ).
- **Component packing:**
  - 2+2 on a 3+1 map → HYQ_E_UNSUPPORTED;
  - 3-chain on 3+1 → OK;
  - 2+2 on 2+2 → OK.
- **Pass-1 cache:** 10 tails × folds {1, 3, 5}, run fold-major on ourense; `layout[]` must be invariant per (body, tail).
- **Against the previous source (laptop-02, Qiskit C 2.6.3):**
  - 9 failures: 8 PRX-parametric and 1 packing (2+2 on 3+1).
  - The 10-tail cache check did **not** reproduce the drift there. `qk_transpile`'s HashMap non-determinism is intermittent, so Carbon's P14 (40 bodies × 5 tails) remains the discriminating probe.

| Run | Host | Result |
|---|---|---|
| [20261223T195852Z-laptop-01-restrike2-asan-gcc](../../../../../runs/20261223T195852Z-laptop-01-restrike2-asan-gcc/CONTEXT.md) | laptop-01 gcc 11.4, built-in | test + ASan 23,966,263/0; Carbon driver ASan+UBSan **16/0** |
| [20261223T195939Z-laptop-02-restrike2-asan-clang-builtin](../../../../../runs/20261223T195939Z-laptop-02-restrike2-asan-clang-builtin/CONTEXT.md) | laptop-02 clang 23, built-in | test + ASan 23,966,263/0; driver **16/0** |
| [20261223T195852Z-laptop-02-restrike2-asan-clang-qiskit](../../../../../runs/20261223T195852Z-laptop-02-restrike2-asan-clang-qiskit/CONTEXT.md) | laptop-02 clang 23, Qiskit C 2.6.3 | test + ASan 17,016,685/0; driver **16/0** |

Air (clang 15, UBSan + Guard Malloc, built-in): `make -C compile test` 23,966,263/0; Carbon driver **16/0**.

The non-blocking advisories (`zyz()` near θ = π; 2Q `DD_PULSE` flag with `virtual_rz == 0`) are not changed in this re-strike.
