# 02_strike - implement hyq_qkernel inside alg/src/qkernel.c (Claude Opus Hitman)

One job: implement and verify `hyq_qkernel` in `alg/src/qkernel.c` and `alg/tests/test_qkernel.c` until every numeric and sanitizer gate in `brief.md` passes.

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
2. Implement pure-C99 code strictly in `alg/src/qkernel.c` and `alg/tests/test_qkernel.c` (do NOT touch `alg/CMakeLists.txt`, `alg/Makefile`, `alg/src/vqls.c`, `alg/src/vqe.c`, `alg/src/skqd.c`, `alg/src/rtqkls.c`, `alg/src/hhl.c`, or `include/hyq/*.h`). Avoid all banned domain words (`epanet`, `wntr`, `pump`, `molecule`, `orbital`).
3. Run `make -C alg test-qkernel`, `make -C alg test-qkernel-asan` (on `laptop-01` & `laptop-02`), and `python3 _tools/check_boundaries.py`.

## Outputs
- `alg/src/qkernel.c`, `alg/tests/test_qkernel.c`
- `strike-report.md` -> `output/` (5Q Helstrom exactness, `n_c=1,2`, `FIDELITY` adjoint coverage, `PROJECTED` KRR/SVM vs classical baselines, `runs/` links)
- `check.md` -> `output/`

## Check
All gates exit 0 and meet `brief.md` thresholds. Write `output/check.md` (`pass` or `fail: <why>`), commit owned files as `r009(strike): ... [claude-opus]`, and push.
