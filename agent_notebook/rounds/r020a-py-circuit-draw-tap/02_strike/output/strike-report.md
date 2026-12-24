# r020a · `02_strike` report — Python circuit draw, tap and eval helpers

- **Strike:** Claude Opus Hitman.
- **Code commit:** `e74f761`. 8 files changed, +1701 / −9, all inside the brief's write scope.
- **Brief:** [01_brief/output/brief.md](../../01_brief/output/brief.md).
- **Frozen surfaces:** zero C/C++ edits. Zero diff to `include/hyq/*.h`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/hyq/_abi.py`, wiki, glossary, examples and README.

## 1. What was built

| File | Contents |
|---|---|
| `py/hyq/draw.py` (new) | Frozen dataclasses `AngleExpr`, `AffineAngle`, `OpRecord`, `CircuitSnapshot`, `NativeSnapshot`. Shared scheduler `_schedule_columns` and `_Grid`. Renderers `draw_text`, `draw_svg`, `draw_mpl` (lazy matplotlib) and `draw` (`auto` returns an `SvgDrawing` inside IPython, else text). Module load imports the standard library only. |
| `py/hyq/tap.py` (new) | `CircuitTap(inner, *, compiler, sample, max_circuits, seed, include_qasm3)` on top of `PythonQpuBackend` + `forward_to(inner)`. `peek_circuits(alg, ...)`. |
| `py/hyq/algorithms.py` | `Circuit.snapshot()`, `.draw()`, `._repr_svg_()`. `Circuit._content_id()`: the `.ptr` id hash, factored out so a snapshot never freezes the circuit. |
| `py/hyq/backends.py` | `Compiler.compile_snapshot / layout / to_qasm3 / draw`. `Backend.eval_averages / eval_counts`. Helpers `_circuit_ptr`, `_theta_values`, `_check_fold`. |
| `py/hyq/__init__.py` | Re-exports `AngleExpr`, `OpRecord`, `CircuitSnapshot`, `NativeSnapshot`, `CircuitTap`, `draw`, `draw_text`, `draw_svg`, `draw_mpl`, `peek_circuits`. |
| `py/tests/test_draw.py` (new) | 150 checks covering kill gates K1–K6 (148 when matplotlib is absent). |
| `py/CONTEXT.md`, `Makefile` | Module map and a 5-line snippet. New `test-draw` target, added to `.PHONY`. |

### Key mechanisms
- **Snapshots are deep copies.**
  - `CircuitSnapshot.from_hyq_circuit_ptr` copies every op. It reads `theta[:nparams]` only when nparams > 0, so the dummy theta pointers of SKQD and HHL are never read, and it reads the tail only when it is non-NULL.
  - `NativeSnapshot.from_native_ptr` copies `gate`, `q0`, `q1`, `op_flags`, `idle_before` (NULL reads as 0.0) and `layout`. It turns `ang_base` plus the CSR arrays `ptr/idx/coef/off` into one immutable `AffineAngle` per angle, summed in CSR order like the C evaluator.
  - Each copy happens inside the call that produced the pointer, before any further compile.
- **`CircuitSnapshot.to_c()` rebuilds a `hyq_circuit` with the original circuit id.**
  - `Compiler.*` and `Backend.eval_*` accept a hyq `Circuit`, a raw `POINTER(HyqCircuit)`, or a snapshot.
  - Because the id is preserved, id-keyed compiler routing and backend randomness replay a captured item exactly.
- **`CircuitTap` is a transparent pass-through.**
  - It captures before forwarding, while the request's pointers are still valid. It returns the inner reply bit-for-bit and forwards the inner `quote`, so budgets behave as without the tap.
  - It borrows `inner` like the C wrappers do: closing `inner` first defers its destroy and makes the tap unusable.
  - Sampling modes:
    - `unique`: one capture per distinct `(circuit_id, tail_id, fold)`.
    - `first`: the first N items in order.
    - `random`: Algorithm R reservoir with `random.Random(seed)`.
  - It also keeps deep copies of each captured item's inner result (`.results`) and of its observables (`.observables`).
- **`Compiler.to_qasm3`** exports in two passes: a size query with `buf = NULL, cap = 0`, then a buffer of `written + 1` bytes. A missing or wrong-length theta raises `ValueError` before any compile; a non-finite theta comes back as `HYQ_E_ARG` from C.
- **`Backend.eval_*`** keep every ctypes buffer pinned until the reply is copied, check the reply's id and item count, and raise on `status < 0` without reading the payload (Trap #20).

## 2. Kill gates

Run records `runs/20261224T192740Z-local-strike-air` and `runs/20261224T192903Z-{laptop-01-strike-gcc,laptop-02-strike-appleclang}-r2`, all `pass` at commit `e74f761`.

| Gate | Result |
|---|---|
| **K1** all 18 gates render | Text shows every gate label. SVG parses with `ElementTree` and uses all six palette colours. A title containing `<a&"b'>` escapes and reads back intact. `max_cols` truncation and `fold_width` wrapping (every line ≤ 60 columns) work. Random circuits (20 × 60 ops on 6 qubits) never get overlapping spans in one column. The mpl tier renders `(fig, ax)` and returns a caller-supplied `ax` on the Air. Bad arguments are rejected. |
| **K2** no hard matplotlib | In a subprocess with `sys.modules["matplotlib"] = None`: text, SVG, `CircuitTap` and `compile_snapshot` (with QASM3) all work, and `draw("mpl")` raises an `ImportError` that says "requires matplotlib". A plain `import hyq` followed by SVG drawing leaves `matplotlib` out of `sys.modules`. |
| **K3** NativeSnapshot deep copy | The baseline compile (fold 3, twirl, XY4 DD) has idle time, DD pulses, folded ops and twirled ops. After 24 more compiles (varied circuit, fold, twirl instance and QASM3) and `Compiler.close()`, `repr(ns0)` is unchanged. It also equals a fresh compile with the same options. A hand-built `hyq_native` with NULL `idle_before` / `op_flags` reads as zeros, and an angle index past `nangles` is rejected. |
| **K4** `to_qasm3` | Header `OPENQASM 3`; output > 16 KiB from a 400-op circuit; equals `compile_snapshot(include_qasm3=True).qasm3`; theta is bound into the text. Missing theta, short theta and `include_qasm3` without theta raise `ValueError`; NaN theta raises `HYQ_E_ARG`; parameter-free circuits need no theta; a closed compiler refuses. |
| **K5** `CircuitTap` on real algorithms | Covered: VQE, QAOA, SKQD, HHL and QKernel × {unique, first, random} × {`run`, `run_python_loop`}.<br>Transparency: every report is identical to the run without the tap, and so are the cost counters (circuits, shots, two-qubit gates). `seconds` is excluded because it is wall time.<br>Sampling: unique keys stay distinct; first-N keep their order; the random reservoir is seed-deterministic (same seed gives the same picks, a new seed differs).<br>ZNE: inside `ZNE` the tap sees folds {1, 3}, outside it sees {1}, and the reports are identical.<br>Also checked: `tap.native` compiles only captured items, lazily and cached; `peek_circuits`, plain and with a compiler; the lifecycle borrow. |
| **K6** `eval_*` agreement | **Exact (shots = 0, every item position):** VQE `eval_averages(best θ)` equals E_best; QAOA ⟨H_C⟩ at the best (γ, β) equals E_best; every captured QAOA and QKernel item re-evaluates < 1e-13, on both RefStatevector and NoiselessSim.<br>**Shots:** every position-0 item of all five algorithms replays bit-identically (0.0) with the same seed and request id, on both backends. |
| **K7** three hosts | `make test`, `test-py` 149/0, `test-draw`, `test-cal` (C 517/0 + Py 67/0), `test-qaoa` (C 591/0 + Py 59/0) and `check_boundaries.py` pass on the Air (Apple clang 15, Python 3.12, matplotlib 3.9.2: **150/0**), laptop-01 (GCC 11.4, Python 3.10.12: 148/0) and laptop-02 (Apple clang 21, Python 3.9.6: 148/0). `links.py` is 0 broken on the Air; on the laptops see D-10. |

## 3. Deviations and decisions
- **D-1 Native angles stored per op.** `NativeSnapshot` keeps one `AffineAngle(terms, off)` per angle instead of the raw `ang_base/ptr/idx/coef/off` arrays. The information is the same, but immutable and per op. `nangles` is kept.
- **D-2 Additive extras beyond the brief's list:**
  - `AffineAngle`, `CCircuit` / `CircuitSnapshot.to_c()`, `SvgDrawing`;
  - `OpRecord.raw_q` (the original `q[2]`, so a rebuilt op matches the original exactly) and `OpRecord.pauli`;
  - `CircuitTap.results` / `.observables`;
  - a `title=` option on `draw_svg` / `draw_mpl`, which defaults to the snapshot label.
- **D-3 Replay limit of `eval_*`.** `eval_*` send a one-item request, at position 0. Seeded simulators key shot noise on request id *and* item position. A probe showed position-0 items replay at 0.0 while later positions differ. So K6's "0.0" claim is asserted on position-0 items, and exact-mode agreement (< 1e-13) on every position. Both docstrings say so.
- **D-4 Lazy tap compile.** The tap compiles on first `.native` access after a change. Items evicted from the random reservoir are never compiled.
- **D-5 `peek_circuits` return type.** It returns `(CircuitSnapshot, NativeSnapshot)` pairs when a compiler is given, otherwise a list of snapshots.
- **D-6 Depth vs drawing width.** `.depth` is the true depth over the qubits actually acted on. The drawing can use more columns because multi-qubit spans are reserved.
- **D-7 `two_qubit_count` definition.** It counts ops acting on two or more qubits, including PAULI_ROT of weight ≥ 2.
- **D-8 Name shadowing.** The brief's re-export makes `hyq.draw` the function, which shadows the submodule attribute. `from hyq.draw import ...` still works.
- **D-9 Wall time excluded.** K5 transparency compares the cost counters only.
- **D-10 Laptop link check.** On the laptops, `links.py` reports 1 broken link: `blueprint.md` links an absolute `/Users/odanaci/.gemini/...` image that exists only on the Air. That file is outside the r020a scope and was not touched.
  - The first laptop records (`runs/20261224T192740Z-laptop-0{1,2}-*`) failed on that alone; all their tests passed. They are kept as history.
  - The `-r2` reruns accept exactly that one host-local link and fail on any other.
- **D-11 mpl tier coverage.** matplotlib is absent on both laptops, so the mpl tier was exercised on the Air only. K2 covers the absent-matplotlib path on all hosts.

## 4. Process notes
- An early tap test assumed VQE produces three unique circuits; it produces two (the energy circuit with and without its basis tail). The compile test now uses `sample="first"`.
- The `hyq.draw` shadowing (D-8) first surfaced as a test import error. The test now imports module items through `from hyq.draw import ...`.

## 5. Re-strike #1 (answers [03_polemos audit](../../03_polemos/output/audit.md) FAIL on `e74f761`)

- **Code commit:** `423cfcd`.
- **Files changed:** only `py/hyq/{tap.py, backends.py, draw.py, __init__.py}` and `py/tests/test_draw.py`.
- **Frozen surfaces:** zero C/C++ edits; zero diff to the frozen headers and `_abi.py`.

### Fixes
- **BLOCKER-01: `CircuitTap` and its compiler (Trap #38; D-4 withdrawn).**
  - `__init__` calls `compiler._check_usable()`, so a closed compiler is refused at construction. The tap now borrow-counts both dependencies, `(inner, compiler)`. Closing the compiler while the tap is open defers the compiler's C destroy and makes the tap unusable.
  - Each captured item is compiled at the end of the request that captured it, for every slot that still holds that request's item.
    - `unique` and `first` add no extra compiles.
    - Items evicted from the random reservoir within the same request are never compiled.
  - `.native` is a plain aligned list, readable after the compiler and the tap are both closed.
  - A failed compile never fails the algorithm's run. Its entry is `None` and the message is in `.compile_errors[slot]`. Example: a 6-qubit circuit on the 5-qubit ourense device.
- **BLOCKER-02: non-finite theta and overflowing angles (Trap #48).**
  - `_theta_values` raises `HyqError(HYQ_E_ARG)` for any non-finite theta.
  - New `_check_angles` evaluates every active angle of the body and the tail, `scale * theta[param] + shift` or the constant `shift`, exactly as C does. A non-finite result raises `HyqError(HYQ_E_NUMERIC, "... overflows binary64")` before any request or compile.
  - It runs in `eval_averages`, `eval_counts`, `compile_snapshot` (when theta is bound) and `to_qasm3`.
- **MEDIUM-01: status codes kept through Python backends.**
  - `PythonQpuBackend._run` and `._quote` catch `HyqError` first and return its own negative int32 status. Anything else, including a `HyqError` with status ≥ 0, still maps to `HYQ_E_BACKEND`.
  - So `E_CALIBRATION` and `E_UNSUPPORTED` from a wrapped backend survive through `CircuitTap`, with both `run` and `run_python_loop`. The class docstring says so.
- **MEDIUM-02: native gate decoding.**
  - Native qubits are decided by gate type: `(q0, q1)` only for CX, CZ, ECR, SWAP and RZZ.
  - CSR ranges are rejected when `lo < 0`, `hi < lo`, or terms exist while `idx` / `coef` are NULL.
- **MEDIUM-03: `hyq.draw` is the callable submodule (D-8 withdrawn).**
  - `draw.py` installs a `types.ModuleType` subclass with `__call__`. `hyq/__init__.py` imports the submodule rather than the function.
  - `hyq.draw(snap, output)`, `import hyq.draw as hd; hd.CircuitSnapshot`, and `from hyq import draw` all work. `AffineAngle` is re-exported.
- **NON-BLOCKING-01..03 (all done).**
  - `peek_circuits` validates `include_qasm3`, `compiler` (type and open) and `alg` before `next()` advances the algorithm.
  - `compile_snapshot` validates `include_qasm3` and theta before compiling.
  - A parametrized tail is rejected by `CircuitSnapshot.from_circuit` and by every `Compiler` / `eval_*` path.

### Regressions (`test_draw.py` 150 → 186)
The new block has one guarded section per finding, so an unexpected exception counts as a FAIL instead of aborting the run.

| Finding | Checks |
|---|---|
| B1 | Closed compiler refused. Carbon's `with ... as comp, ..., CircuitTap(be, compiler=comp) as tap:` reproducer: after the block, `tap.native` has 3 snapshots aligned with `tap.circuits`, and `show(native=True)` works. Borrow plus deferred destroy. `random` / `unique` stay aligned. A failed compile does not change the report. |
| B2 | NaN / Inf theta → `E_ARG` on `eval_counts` and `eval_averages`. Carbon's `rx(2θ)` with θ = 9e307 → `E_NUMERIC` on RefStatevector **and** NoiselessSim, while 4e307 still evaluates. Constant `rx(inf)` → `E_NUMERIC`. Parametrized tail rejected. `compile_snapshot` with NaN → `E_ARG`. `to_qasm3` with an overflowing angle → `E_NUMERIC`. |
| M1 | Executor `HyqError(-7)` and `(-2)` come back as -7 / -2 through `CircuitTap` with `run` and `run_python_loop`; `HyqError(5)` comes back as -4. A quote `HyqError(-7)` passes through. |
| M2 | `H` / `RZ` with `q1 ≥ 0` decode as 1Q gates (`two_qubit_count` 0). NULL `idx` / `coef`, a decreasing range, and a negative start are all rejected. |
| M3 | `import hyq.draw as hd`; `hd is hyq.draw`; `hd.CircuitSnapshot`; `hyq.draw(snap, "text") == hd.draw(snap, "text")`; `hyq.AffineAngle`. |
| NB1/NB2/NB3 | Bad `include_qasm3` / compiler arguments leave the algorithm un-advanced: the next valid peek sees the same `req_id` as a fresh algorithm. A non-algorithm is a `TypeError`. `compile_snapshot(include_qasm3=1)` is a `TypeError`. A parametrized tail is a `ValueError`. |

**Old code fails the new tests.** `e74f761`, run with the new `test_draw.py` in a scratch worktree, fails 20 checks, at least one in every section: B1, B2, M1, M2, M3, NB1. Among them:
- `B1: closed Compiler refused` and `section b1 raised ValueError: Compiler is closed`;
- B2 returning no error;
- M1 coming back as `HYQ_E_BACKEND (-4)`;
- M3 `'function' object has no attribute 'CircuitSnapshot'`.

### Gates (records `runs/20261224T195228Z-*-restrike1-*`, all `pass`, commit `423cfcd`)
| Host | Python | test_draw | test-py | test-cal | test-qaoa | links |
|---|---|---|---|---|---|---|
| Air (Apple clang 15, matplotlib 3.9.2) | 3.12.0 | 186/0 | 149/0 | 517/0 + 67/0 | 591/0 + 59/0 | 0 broken |
| laptop-01 (GCC 11.4) | 3.10.12 | 184/0 | 149/0 | 517/0 + 67/0 | 591/0 + 59/0 | 1: D-10, outside scope |
| laptop-02 (Apple clang 21) | 3.9.6 | 184/0 | 149/0 | 517/0 + 67/0 | 591/0 + 59/0 | 1: D-10, outside scope |

The laptops run 184 checks because they have no matplotlib, which drops the two mpl checks. On all three hosts the existing Python suites also hold (test_polemos_py: 91 hold), and `check_boundaries.py` passes.
