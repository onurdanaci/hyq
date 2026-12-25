# 03_polemos - adversarial cross-vendor red-team audit

One job: attempt to break `02_strike` with adversarial inputs, referee comparisons, and honesty controls.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Verify `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Start from a cold context; inspect `{library-folder}` against frozen headers, ABI ownership, keyed RNG, and known traps.
3. Add or run adversarial reproducer tests (edge dimensions, non-CP noise, layout swaps, random-circuit controls) against an independent referee.

## Outputs
- `audit.md` -> `output/` (exact pass/fail measurements and reproduction commands)
- `check.md` -> `output/`

## Check
Independent cross-vendor agent writes `output/check.md`: `pass` only if zero ABI, memory, numerical, or honesty violations survive; otherwise `fail: <failing test & discrepancy>`.
