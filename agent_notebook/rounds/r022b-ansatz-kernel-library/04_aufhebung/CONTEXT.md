# 04_aufhebung - synthesize findings and promote round

One job: resolve the Thesis/Antithesis outcome, record new traps/map updates, and close or bounce the round.

## Inputs
- Working (this run): `../02_strike/output/strike-report.md`
- Working (this run): `../03_polemos/output/audit.md`
- Reference (every run): `../../../../_shared/polemos-protocol.md`

Do NOT load: unrelated rounds.

## Process
1. If `../03_polemos/output/check.md` starts with `fail:`, document the required fix, reset `02_strike` for iteration, and stop.
2. Confirm adversarial tests from `03_polemos` are permanently folded into `{library-folder}/tests/`.
3. Append any newly discovered trap to `_shared/traps.md`, update affected `map/` cards, set `../CONTEXT.md` `status: done`, and run `python3 -I _tools/index.py agent_notebook/rounds`.

## Outputs
- `synthesis.md` -> `output/`
- `check.md` -> `output/`

## Check
`python3 -I _tools/links.py` and `python3 _tools/check_boundaries.py` both exit 0; `output/check.md` starts with `pass`.
