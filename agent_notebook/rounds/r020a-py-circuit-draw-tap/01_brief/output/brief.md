# `r020a-py-circuit-draw-tap` — `01_brief` (Assigned to Claude Opus Hitman)

- **Owner:** Orchestrator (Neon) · **Strike (`02_strike`):** Claude Opus Hitman · **Auditor (`03_polemos`):** Carbon (High)
- **Frozen ABI constraint:** **ZERO edits** to `include/hyq/*.h`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `wiki/`, `glossary/`, `examples/`, or `README.md`.
- **Allowed write scope (disjoint from parallel `r020b` Wave 1!):**
  - `py/hyq/draw.py` (new)
  - `py/hyq/tap.py` (new)
  - `py/hyq/algorithms.py`
  - `py/hyq/backends.py`
  - `py/hyq/__init__.py`
  - `py/tests/test_draw.py` (new)
  - `py/CONTEXT.md`
  - `Makefile` (`test-draw` target + `.PHONY`)
  - `agent_notebook/rounds/r020a-py-circuit-draw-tap/02_strike/output/`
  - `runs/` + `runs/_index.md`
- **Hard Rules:**
  - `py/hyq` core MUST import **only Python stdlib** at module load (`matplotlib` is strictly a lazy optional import inside `draw_mpl()` with a clean `ImportError` message if absent).
  - Zero banned domain words (`_tools/check_boundaries.py` must pass).
  - Do NOT touch prose/wiki/tutorials/README (`r020b` owns pedagogy). Pure clean code, docstrings concise and factual, rigorous tests.

---

## 1. Deliverable 1 — `py/hyq/draw.py` (Immutable Snapshots & 3-Tier Renderer)

- **Frozen dataclasses (must survive `Compiler` reuse, `Circuit` close, and `alg.destroy()`):**
  - `AngleExpr(param: int, scale: float, shift: float)`: `.eval(theta=None)` returning numeric radians (when constant or `theta` supplied) or compact symbolic string (e.g., `0.5*θ[2]+π/4`, `θ[0]`, `π/2`).
  - `OpRecord(gate: int, name: str, qubits: Tuple[int, ...], angles: Tuple[AngleExpr, ...], x: int = 0, z: int = 0, op_flags: int = 0, idle_before: Tuple[float, float] = (0.0, 0.0))`:
    - Properties: `.twirled` (`op_flags & 1`), `.is_dd` (`op_flags & 2`), `.is_folded` (`op_flags & 4`).
    - Decodes `HYQ_PAULI_ROT` `(x, z)` uint64 bitmasks into sorted active qubit tuple.
  - `CircuitSnapshot(circuit_id, nqubits, nparams, ops, tail=None, theta=None, fold=1, kind=None, shots=None, req_id=None, item_idx=None, alg_step=None, label="")`:
    - Properties/methods: `.depth`, `.gate_counts() -> dict[str, int]`, `.two_qubit_count`, `from_circuit(circ, *, theta=None, tail=None, ...)`, `from_hyq_circuit_ptr(ptr, *, theta=None, tail_ptr=None, ...)`, `.draw(output="auto", **kw)`, `.draw_text(**kw)`, `.draw_svg(**kw)`, `.draw_mpl(**kw)`, `._repr_svg_()`.
    - When `tail` is attached, include tail ops visually after a vertical dashed barrier/divider.
  - `NativeSnapshot(nphysical, nlogical, nparams, ops, layout, fold, twirl_instance, body_id, tail_id=None, theta=None, qasm3=None)`:
    - Immediately deep-copies `gate`, `q0`, `q1`, `ang_base`, `op_flags`, `idle_before`, affine CSR angles (`ptr/idx/coef/off`), and `layout` from `HyqNative*` (remember `hyq_compiler_run` overwrites its internal buffer on the next compile call!).
    - Handles `idle_before == NULL` safely as `0.0`.
    - For `NativeSnapshot`, angles may carry full affine expressions (or bound float when `theta` supplied).
    - Properties/methods: `.total_idle_us`, `.dd_count`, `.folded_count`, `.twirled_count`, `.two_qubit_count`, `.gate_counts()`, `.depth`, `.draw()`, `.draw_text()`, `.draw_svg()`, `.draw_mpl()`, `._repr_svg_()`.
- **Shared topological column scheduler `_schedule_columns(ops, nqubits)`:**
  - Multi-qubit (`2Q` and `PAULI_ROT`) ops reserve contiguous wire spans `[min(q), max(q)]` so boxes never cross.
- **Three-tier renderers:**
  - `draw_text(snap, *, fold_width=80, show_params=True, show_idle=False) -> str`
  - `draw_svg(snap, *, show_params=True, show_idle=False, max_cols=None) -> str` — valid XML SVG (properly escaped `<>&"'`). Palette: `#4C72B0` 1Q Clifford, `#8172B3` 1Q parametric, `#C44E52` `RZZ`/`ECR`, `#55A868`/`#222222` `CX`/`CZ`/`SWAP`, `#DD8452` `PAULI_ROT`, `#CCB974` `DD` badge, `#64B5CD` `FOLDED` highlight, `T` corner badge for `TWIRL_2Q`, wire labels `q0 -> P4` for `NativeSnapshot` (using inverse `layout`).
  - `draw_mpl(snap, *, ax=None, figsize=None, show_params=True, show_idle=False, max_cols=None, title=None)` — lazy `matplotlib` import; returns `(fig, ax)` when `ax is None`, else `ax`.
  - `draw(snap, output="auto", **kw)` — `"text"`, `"svg"`, `"mpl"`, or `"auto"` (returns SVG-displayable object with `_repr_svg_()` in IPython/Jupyter, else `draw_text()`).

## 2. Deliverable 2 — `py/hyq/tap.py` (Zero-C-Change Interception)

- `CircuitTap(inner: Backend, *, compiler: Optional[Compiler] = None, sample: str = "unique", max_circuits: int = 8, seed: int = 42, include_qasm3: bool = False)` wrapping `PythonQpuBackend` + `forward_to(inner)`:
  - `sample == "unique"`: deduplicate by `(circuit_id, tail_id, fold)` up to `max_circuits`, tracking `seen_items`, `seen_requests`, and per-key hit counts.
  - `sample == "first"`: capture first `max_circuits` items unconditionally.
  - `sample == "random"`: deterministic Algorithm-R reservoir sampling (`random.Random(seed)`) over the full stream.
  - Deep-copies `HyqCircuit`, `tail`, and `theta[:nparams]` **ONLY when `nparams > 0`** (never dereference dummy pointers on parameter-free `SKQD`/`RT-QKLS`/`HHL`!).
  - When `compiler` is provided, compiles **only captured items** into `tap.native` (`list[NativeSnapshot]`).
  - Works cleanly both *outside* and *inside* `ZNE(...)`, with both `hyq.run()` and `hyq.run_python_loop()`, with `.close()` context manager lifecycle.
  - Methods/properties: `.circuits`, `.native`, `.summary() -> dict`, `.show(output="auto", native=False, **kw)`.
- `peek_circuits(alg: Algorithm, *, compiler: Optional[Compiler] = None, max_circuits: int = 4, include_qasm3: bool = False) -> list`:
  - Calls `alg->next()` once to snapshot up to `max_circuits` items without running simulation. Clearly document in docstring that it advances `alg` by one `next()` step.

## 3. Deliverable 3 — High-Level Handle Methods & Exports

- **`Circuit` (`py/hyq/algorithms.py`):** `.snapshot(theta=None, tail=None)`, `.draw(output="auto", theta=None, tail=None, **kw)`, `._repr_svg_()`.
- **`Compiler` (`py/hyq/backends.py`):**
  - `.compile_snapshot(circ, *, tail=None, fold=1, twirl_instance=0, theta=None, include_qasm3=False) -> NativeSnapshot`
  - `.layout(circ, *, tail=None) -> List[int]`
  - `.to_qasm3(circ, *, tail=None, fold=1, twirl_instance=0, theta=None) -> str` (two-pass sizing on already-bound `lib.hyq_compiler_export_qasm3`, NUL-terminated buffer `written + 1`, clear `HyqError`/`ValueError` if `theta` missing when `nparams > 0`).
  - `.draw(circ, *, tail=None, fold=1, twirl_instance=0, theta=None, output="auto", **kw)`
- **`Backend` (`py/hyq/backends.py`):**
  - `.eval_averages(circ, observables, *, theta=None, tail=None, fold=1, shots=0, req_id=1) -> Tuple[List[float], List[float], int, Cost]`
  - `.eval_counts(circ, *, theta=None, tail=None, fold=1, shots=1024, req_id=1) -> Tuple[Dict[int, int], int, Cost]`
  - Pin all `ctypes` buffers across `run_raw()`, validate `len(theta) == circ.nparams` when `nparams > 0`, check `r.status < 0` (Trap #20), return `(means, vars, flags_or, cost)` / `(counts_dict, flags_or, cost)`.
- **`py/hyq/__init__.py`:** re-export `AngleExpr`, `OpRecord`, `CircuitSnapshot`, `NativeSnapshot`, `CircuitTap`, `draw`, `draw_text`, `draw_svg`, `draw_mpl`, `peek_circuits`.
- **`py/CONTEXT.md`:** add `draw.py`, `tap.py`, `QAOA`, `CalBundle`, and a 5-line snippet.

## 4. Kill Gates (`py/tests/test_draw.py` + `Makefile` `test-draw` + 3-Host Runs)

1. All 18 `HYQ_*` gate types render cleanly in `text`, `svg` (`xml.etree.ElementTree.fromstring` valid), and `mpl` (if installed).
2. Zero hard `matplotlib` dependency: `draw_svg` / `draw_text` / `CircuitTap` / `compile_snapshot` pass with `sys.modules["matplotlib"] = None`.
3. `NativeSnapshot` deep-copy immunity: compile 20+ different circuits & close `Compiler`, assert the first `NativeSnapshot`'s `ops`, `layout`, `idle_before`, and `qasm3` are unchanged.
4. `Compiler.to_qasm3` returns valid OpenQASM 3.0 header (`OPENQASM 3;`), handles >default buffer sizes via two-pass sizing, and rejects missing `theta` when `nparams > 0`.
5. `CircuitTap` verified on **real C algorithms** (`VQE`, `QAOA`, `SKQD`, `HHL`, `QKernel`): `sample="unique"`, `sample="first"`, `sample="random"` (seed-deterministic), **inside `ZNE`** capturing `fold in {1, 3}`, plus `peek_circuits`.
6. `Backend.eval_averages` & `Backend.eval_counts` match `VQE`/`QAOA`/`QKernel` outputs to `< 1e-13` (noiseless) and `0.0` (exact same seed/req_id).
7. Pass across **Air**, **`laptop-01`**, and **`laptop-02`**: `make test`, `make test-py` (`149/0`), `make test-draw`, `make test-cal`, `make test-qaoa`, `python3 _tools/check_boundaries.py`, `python3 -I _tools/links.py`. Zero edits outside allowed scope.
