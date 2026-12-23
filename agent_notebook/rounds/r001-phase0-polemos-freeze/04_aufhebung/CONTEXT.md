# 04_aufhebung - freeze Phase 0 headers and spawn Phase 1 rounds

One job: resolve Claude Opus Hitman's `03_polemos` findings, freeze `include/hyq/*.h`, and stamp Phase 1 rounds (`r002-compile-qiskit-spike`, `r003-sim-ptm-fusion`, `r004-opt-spsa-gn`).

## Inputs
- Working (this run): `../02_strike/output/strike-report.md`
- Working (this run): `../03_polemos/output/audit.md`
- Reference (every run): `../../../../_shared/polemos-protocol.md`

## Process
1. Confirm `../03_polemos/output/check.md` starts with `pass` (if `fail:`, iterate `02_strike` -> `03_polemos` first).
2. Obtain human project-owner confirmation to freeze `include/hyq/*.h`.
3. Update `_shared/traps.md` and `map/` with any audit lessons, mark `../CONTEXT.md` `status: done`, and run `python3 -I _tools/index.py agent_notebook/rounds`.

## Outputs
- `synthesis.md` -> `output/`
- `check.md` -> `output/`

## Check
`make test-asan` and `python3 -I _tools/links.py` exit 0; `output/check.md` starts with `pass`.
