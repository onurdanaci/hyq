# 02_strike - execute single-library implementation and unit proof

One job: build and test the target module in `{library-folder}` until every local and numeric gate passes.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Reference (every run): `../../../../_shared/abi-rules.md`
- Reference (every run): `../../../../include/hyq/core.h`

Do NOT load: `_shared/blueprint.md`, sibling libraries' `src/`, or prior rounds.

## Process
1. Verify `../01_brief/output/check.md` starts with `pass`; otherwise stop.
2. Implement code and unit tests strictly inside `{library-folder}` per `brief.md`.
3. Run `python3 _tools/check_boundaries.py` and the sanitizer/test command named in `brief.md`.

## Outputs
- Code & tests inside `{library-folder}/`
- `strike-report.md` -> `output/` (measured tolerances, timings, and what was NOT tested)
- `check.md` -> `output/`

## Check
Sanitizers exit 0, `check_boundaries.py` exits 0, and unit tests meet `brief.md` tolerances. Write `output/check.md` (`pass` or `fail: <why>`).
