# 04_aufhebung - synthesize r002 compiler findings and close round

One job: resolve Thesis/Antithesis outcome, log new traps/map updates, and close `r002`.

## Inputs
- Working (this run): `../02_strike/output/strike-report.md`
- Working (this run): `../03_polemos/output/audit.md`
- Reference (every run): `../../../../_shared/polemos-protocol.md`

Do NOT load: unrelated rounds.

## Process
1. Confirm `../03_polemos/output/check.md` starts with `pass` (else bounce to `02_strike`).
2. Confirm adversarial tests are folded into `compile/tests/`.
3. Update `_shared/traps.md` and `map/` if needed, set `../CONTEXT.md` `status: done`, run `python3 -I _tools/index.py agent_notebook/rounds`, and push.

## Outputs
- `synthesis.md` -> `output/`
- `check.md` -> `output/`

## Check
`python3 -I _tools/links.py` and `python3 _tools/check_boundaries.py` exit 0; `output/check.md` starts with `pass`.
