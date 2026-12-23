# 02_strike - implement CMA-ES and COBYLA in opt/src/cmaes_cobyla.c (Claude Opus Hitman)

One job: implement and verify `hyq_cmaes_new` and `hyq_cobyla_new` in `opt/src/cmaes_cobyla.c` and `opt/tests/test_cmaes_cobyla.c` until every numeric and sanitizer gate in `brief.md` passes.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/opt.h`
- Reference (every run): `../../../../_shared/abi-rules.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`

Do NOT load: `opt/src/hyq_opt.c`, `opt/tests/test_opt.c`, `_shared/blueprint.md`, `_shared/traps.md`, `device.h`, `compile/`, `sim/`, `alg/`, `py/`, or other rounds.

## Process
1. Confirm `../01_brief/output/check.md` starts with `pass` and pull latest `origin/main` per `_shared/git-sync.md`.
2. Implement pure-C99 code strictly in `opt/src/cmaes_cobyla.c` and `opt/tests/test_cmaes_cobyla.c` (do NOT touch `opt/src/hyq_opt.c`, `opt/tests/test_opt.c`, `opt/CMakeLists.txt`, `opt/Makefile`, `py/`, or `include/hyq/*.h`). Avoid all banned domain words (`epanet`, `wntr`, `pump`, `molecule`, `orbital`).
3. Run `make -C opt test`, `make -C opt test-asan` (on `laptop-01` & `laptop-02`), and `python3 _tools/check_boundaries.py`.

## Outputs
- `opt/src/cmaes_cobyla.c`, `opt/tests/test_cmaes_cobyla.c`
- `strike-report.md` -> `output/` (ellipsoid/Rosenbrock convergence vs SPSA & random, tie-break determinism, `runs/` links)
- `check.md` -> `output/`

## Check
All gates exit 0 and meet `brief.md` thresholds. Write `output/check.md` (`pass` or `fail: <why>`), commit owned files as `r011(strike): ... [claude-opus]`, and push.
