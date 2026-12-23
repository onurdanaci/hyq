# 02_strike - implement hyq_vqe & hyq_skqd inside alg/src/{vqe,skqd}.c (Claude Opus Hitman)

One job: implement and verify `hyq_vqe` and `hyq_skqd` in `alg/src/vqe.c`, `alg/src/skqd.c`, and `alg/tests/test_vqe_skqd.c` until every numeric and sanitizer gate in `brief.md` passes.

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
2. Implement pure-C99 code strictly in `alg/src/vqe.c`, `alg/src/skqd.c`, and `alg/tests/test_vqe_skqd.c` (do NOT touch `alg/CMakeLists.txt`, `alg/Makefile`, `alg/src/alg_stubs.c`, `alg/src/vqls.c`, or `include/hyq/*.h`). Avoid all banned domain words (`epanet`, `wntr`, `pump`, `molecule`, `orbital`).
3. Run `make -C alg test-vqe-skqd`, `make -C alg test-vqe-skqd-asan` (on `laptop-01` & `laptop-02`), and `python3 _tools/check_boundaries.py`.

## Outputs
- `alg/src/vqe.c`, `alg/src/skqd.c`, `alg/tests/test_vqe_skqd.c`
- `strike-report.md` -> `output/` (VQE QWC/ZNE/readout + random control, SKQD 8Q/12Q + symmetry control, `runs/` links)
- `check.md` -> `output/`

## Check
All gates exit 0 and meet `brief.md` thresholds. Write `output/check.md` (`pass` or `fail: <why>`), commit owned files as `r006(strike): ... [claude-opus]`, and push.
