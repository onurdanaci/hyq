# 02_strike - implement libhyq_compile (Claude Opus Hitman)

One job: build and test `libhyq_compile` inside `compile/` until every numeric and sanitizer gate in `brief.md` passes.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/device.h`
- Reference (every run): `../../../../include/hyq/compile.h`
- Reference (every run): `../../../../_shared/abi-rules.md`
- Reference (every run): `../../../../seed/qiskit_frontend.c`

Do NOT load: `_shared/blueprint.md`, `_shared/traps.md`, `_shared/noise-math.md`, `sim/`, `opt/`, `alg/`, `py/`, `core/src/`, or other rounds.

## Process
1. Verify `../01_brief/output/check.md` starts with `pass` and pull latest `origin/main` per `_shared/git-sync.md`.
2. Implement code, unit tests, `compile/CMakeLists.txt`, and `compile/Makefile` strictly inside `compile/` per `brief.md`. Never edit `include/hyq/*.h`, root `CMakeLists.txt`, or root `Makefile`.
3. Run `make -C compile test`, `make -C compile test-asan` (on `laptop-01`, `laptop-02`, or `alice3`), and `python3 _tools/check_boundaries.py`.

## Outputs
- Code, tests, `CMakeLists.txt`, and `Makefile` inside `compile/`
- `strike-report.md` -> `output/` (measured errors, gate counts, Qiskit C probe status, `runs/` links)
- `check.md` -> `output/`

## Check
All gates exit 0 and rebound unitaries match logical statevectors to `<= 1e-10`. Write `output/check.md` (`pass` or `fail: <why>`), commit owned files as `r002(strike): ... [claude-opus]`, and push.
