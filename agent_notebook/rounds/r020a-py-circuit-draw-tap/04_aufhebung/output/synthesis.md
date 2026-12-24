# `r020a-py-circuit-draw-tap` — `04_aufhebung` Synthesis & Closure

- **Status:** **`PASS` (`done`)**
- **Final Code Commit:** `423cfcd` (report & run records: `3227c08`)
- **Strike Agent:** Claude Opus Hitman (`02_strike`)
- **Auditor:** Carbon (High) (`732c349b`, `RE-AUDIT #1` **`PASS`**, `31/31` adversarial probes)
- **Fleet Verifier:** Helium Fleet Runner (`748c075e`, Air / `laptop-01` / `laptop-02`)

## Deliverables Shipped (Zero C/C++ or Frozen `HYQ_ABI = 3` Edits)
- [`py/hyq/draw.py`](../../../../../py/hyq/draw.py) — immutable `AngleExpr`, `AffineAngle`, `OpRecord`, `CircuitSnapshot`, `NativeSnapshot`, topological column scheduler, 3-tier `draw_text` / `draw_svg` / lazy `draw_mpl`, and callable `_DrawModule`.
- [`py/hyq/tap.py`](../../../../../py/hyq/tap.py) — zero-C-change `CircuitTap` (`unique`/`first`/`random` Algorithm-R sampling, eager native compile, Trap `#38` borrow-counting, `.compile_errors`, `.summary()`, `.show()`) and `peek_circuits()`.
- [`py/hyq/backends.py`](../../../../../py/hyq/backends.py) & [`py/hyq/algorithms.py`](../../../../../py/hyq/algorithms.py) & [`py/hyq/__init__.py`](../../../../../py/hyq/__init__.py) — `Circuit.{snapshot, draw, _repr_svg_}`, `Compiler.{compile_snapshot, layout, to_qasm3, draw}`, `Backend.{eval_averages, eval_counts}`, Trap `#48` finite/overflow guards, and `HyqError.rc` passthrough in `PythonQpuBackend`.
- [`py/tests/test_draw.py`](../../../../../py/tests/test_draw.py) — `186/0` on Air (with `matplotlib 3.9.2`), `184/0` stdlib-only on Air / `laptop-01` / `laptop-02`.

## Verified Matrix
- `make test`: PASS (all 3 hosts) · `make test-py`: `149/0` · `make test-draw`: `186/0` (Air mpl) / `184/0` (all 3 stdlib) · `make test-cal`: `517/0 + 67/0` · `make test-qaoa`: `591/0 + 59/0` · `check_boundaries.py`: `pass` · `links.py`: `0 broken` (Air).

## Handoff to `r020b` Wave 2
- Refresh `glossary/python-api.md` with the new `draw`/`tap`/`eval_*`/`compile_snapshot`/`to_qasm3` API.
- Upgrade all 8 Jupyter tutorials (`4.1`–`4.8`) to render real `hyq` circuit diagrams, eliminate raw `ctypes`, and add the high-impact analytical plots identified by Agent 3.
