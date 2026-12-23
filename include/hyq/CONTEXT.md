# include/hyq — frozen C99 public ABI contracts

One job: hold the minimal C99 headers shared across linkable libraries. **FROZEN at `HYQ_ABI = 3` (2026-12-23, Owner Approved at `r001/04_aufhebung`).** Subsequent edits require an approved file in `agent_notebook/proposals/`.

## Header Visibility Matrix

| Header | Who may include it |
|---|---|
| `core.h` | Every library (`core`, `compile`, `sim`, `opt`, `alg`, `py`) |
| `device.h` | `compile`, `sim`, `py` (forbidden in `core`, `opt`, `alg`) |
| `opt.h` | `opt`, `alg`, `py` (forbidden in `core`, `compile`, `sim`) |
| `compile.h` | `compile`, `py`, `acceptance`, `examples` |
| `sim.h` | `sim`, `py`, `acceptance`, `examples` |
| `alg.h` | `alg`, `py`, `acceptance`, `examples` |

## Check
Run `python3 _tools/check_boundaries.py` and compile every header with `clang -std=c99 -pedantic -Wall -Wextra -Werror`.
