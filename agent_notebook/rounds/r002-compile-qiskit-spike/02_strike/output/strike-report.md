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
