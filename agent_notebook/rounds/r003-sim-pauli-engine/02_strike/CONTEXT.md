# 02_strike - implement libhyq_sim PTM_PAULI, DENSITY_MAT, NATIVE_SV (Claude Opus Hitman)

One job: build and test `libhyq_sim` inside `sim/` until every numeric and sanitizer gate in `brief.md` passes.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/device.h`
- Reference (every run): `../../../../include/hyq/sim.h`
- Reference (every run): `../../../../_shared/noise-math.md`
- Reference (every run): `../../../../seed/pauli_engine.cpp`

Do NOT load: `_shared/blueprint.md`, `_shared/traps.md`, `_shared/abi-rules.md`, `seed/composed_noise.py`, `compile/`, `opt/`, `alg/`, `py/`, `core/src/`, or other rounds.

## Process
1. Verify `../01_brief/output/check.md` starts with `pass` and pull latest `origin/main` per `_shared/git-sync.md`.
2. Implement code, unit tests, `sim/CMakeLists.txt`, and `sim/Makefile` strictly inside `sim/` per `brief.md`. Never edit `include/hyq/*.h`, root `CMakeLists.txt`, or root `Makefile`.
3. Run `make -C sim test`, `make -C sim test-asan` (on `laptop-01`, `laptop-02`, or `alice3`), and `python3 _tools/check_boundaries.py`.

## Outputs
- Code, tests, `CMakeLists.txt`, and `Makefile` inside `sim/`
- `strike-report.md` -> `output/` (measured tolerances, fused op counts, OpenMP timings, `runs/` links)
- `check.md` -> `output/`

## Check
All gates exit 0 and `PTM_PAULI` matches `DENSITY_MAT` to `<= 1e-12`. Write `output/check.md` (`pass` or `fail: <why>`), commit owned files as `r003(strike): ... [claude-opus]`, and push.
