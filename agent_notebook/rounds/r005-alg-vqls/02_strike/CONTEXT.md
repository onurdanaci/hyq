# 02_strike - implement hyq_vqls inside alg/src/vqls.c (Claude Opus Hitman)

One job: implement and verify `hyq_vqls` in `alg/src/vqls.c` and `alg/tests/test_vqls.c` until every numeric and sanitizer gate in `brief.md` passes.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/opt.h`
- Reference (every run): `../../../../include/hyq/alg.h`
- Reference (every run): `../../../../_shared/abi-rules.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`

Do NOT load: `_shared/blueprint.md`, `_shared/traps.md`, `device.h`, `compile/`, `sim/`, `py/`, or other rounds.

## Process
1. Confirm `../01_brief/output/check.md` starts with `pass` and pull latest `origin/main` per `_shared/git-sync.md`.
2. Implement pure-C99 code strictly in `alg/src/vqls.c` and `alg/tests/test_vqls.c` (do NOT touch `alg/CMakeLists.txt`, `alg/Makefile`, `alg/src/alg_stubs.c`, `alg/src/vqe.c`, `alg/src/skqd.c`, or `include/hyq/*.h`). Avoid all banned domain words (`epanet`, `wntr`, `pump`, `molecule`, `orbital`).
3. Run `make -C alg test-vqls`, `make -C alg test-vqls-asan` (on `laptop-01` & `laptop-02`), and `python3 _tools/check_boundaries.py`.

## Outputs
- `alg/src/vqls.c`, `alg/tests/test_vqls.c`
- `strike-report.md` -> `output/` (40-matrix raw/refined residuals, purification gain, random control, `runs/` links)
- `check.md` -> `output/`

## Check
All gates exit 0 and meet `brief.md` thresholds. Write `output/check.md` (`pass` or `fail: <why>`), commit owned files as `r005(strike): ... [claude-opus]`, and push.
