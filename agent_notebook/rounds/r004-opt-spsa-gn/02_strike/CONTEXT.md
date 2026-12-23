# 02_strike - implement libhyq_opt SPSA & Gauss-Newton (Claude Opus Hitman)

One job: build and test `libhyq_opt` inside `opt/` until every numeric and sanitizer gate in `brief.md` passes.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/opt.h`
- Reference (every run): `../../../../_shared/abi-rules.md`

Do NOT load: `_shared/blueprint.md`, `device.h`, `compile/`, `sim/`, `alg/`, `py/`, `core/src/`, or other rounds.

## Process
1. Verify `../01_brief/output/check.md` starts with `pass` and pull latest `origin/main` per `_shared/git-sync.md`.
2. Implement pure-C99 code, unit tests, `opt/CMakeLists.txt`, and `opt/Makefile` strictly inside `opt/` per `brief.md`. Never edit `include/hyq/*.h`, root `CMakeLists.txt`, or root `Makefile`.
3. Run `make -C opt test`, `make -C opt test-asan` (on `laptop-01`, `laptop-02`, or `alice3`), and `python3 _tools/check_boundaries.py`.

## Outputs
- Code, tests, `CMakeLists.txt`, and `Makefile` inside `opt/`
- `strike-report.md` -> `output/` (measured residuals, SPSA convergence, `runs/` links)
- `check.md` -> `output/`

## Check
All gates exit 0 and both SPSA and Gauss-Newton meet `brief.md` tolerances. Write `output/check.md` (`pass` or `fail: <why>`), commit owned files as `r004(strike): ... [claude-opus]`, and push.
