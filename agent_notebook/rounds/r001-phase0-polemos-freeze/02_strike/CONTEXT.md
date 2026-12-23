# 02_strike - build and sanitize Phase 0 headers and libhyq_core

One job: implement `include/hyq/*.h` and `core/` and pass ASan/UBSan + `ctypes` bitwise parity.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Reference (every run): `../../../../_shared/abi-rules.md`
- Reference (every run): `../../../../core/CONTEXT.md`

Do NOT load: `_shared/blueprint.md` or `seed/` C++ sources.

## Process
1. Confirm `../01_brief/output/check.md` starts with `pass`.
2. Build and run `python3 _tools/dispatch.py --target local --round r001-phase0-polemos-freeze --slug core-asan --cmd "make test-asan"`.
3. Stamp reference Heron (`CZ`) and Eagle (`ECR`) calibration tables in `hardware_configs/` via `_tools/fetch_ibm_cal.py`.

## Outputs
- `strike-report.md` -> `output/`
- `check.md` -> `output/`

## Check
`make test-asan`, `python3 _tools/check_boundaries.py`, and `python3 -I _tools/links.py` exit 0; write `output/check.md`.
