# 02_strike - implement py/hyq stdlib ctypes layer (Claude Opus Hitman)

One job: implement and verify the `py/hyq` package and `py/tests/test_py_bindings.py` until every parity, resume, JSON, and full-stack gate in `brief.md` passes.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/device.h`
- Reference (every run): `../../../../include/hyq/compile.h`
- Reference (every run): `../../../../include/hyq/sim.h`
- Reference (every run): `../../../../include/hyq/alg.h`

Do NOT load: C/C++ `src/` files, `_shared/blueprint.md`, `_shared/traps.md`, `opt.h` (inlined in `brief.md`), or other rounds.

## Process
1. Confirm `../01_brief/output/check.md` starts with `pass` and pull latest `origin/main` per `_shared/git-sync.md`.
2. Implement stdlib-only Python `>= 3.9` strictly inside `py/` (do NOT touch `CMakeLists.txt`, `Makefile`, `include/hyq/*.h`, `core/`, `compile/`, `sim/`, `opt/`, or `alg/`). Avoid all banned domain words (`epanet`, `wntr`, `pump`, `molecule`, `orbital`).
3. Run `make all && make test-py` on Air, `laptop-01`, and `laptop-02`, plus `python3 _tools/check_boundaries.py`.

## Outputs
- `py/hyq/{__init__,_abi,hardware,backends,algorithms,report}.py`, `py/tests/test_py_bindings.py`
- `strike-report.md` -> `output/` (30-struct sizeof table, 6-alg parity table, crash/resume log proof, `ibmq_ourense` 5Q `SWAP_CLASSIFIER` contrast, `runs/` links)
- `check.md` -> `output/`

## Check
All gates exit 0 across Air, `laptop-01`, and `laptop-02`. Write `output/check.md` (`pass` or `fail: <why>`), commit owned files as `r010(strike): ... [claude-opus]`, and push.
