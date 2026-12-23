# 01_brief - spec hyq_qkernel (Fidelity, Projected, Helstrom) & kill-gate

One job: write `< 8,000`-token Carbon-vetted `output/brief.md` and `output/check.md` for `r009-alg-qkernel`.

## Inputs
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/opt.h`
- Reference (every run): `../../../../include/hyq/alg.h`
- Reference (every run): `../../../../_shared/abi-rules.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`

Do NOT load: `device.h`, `compile/`, `sim/`, `py/`, or other rounds.

## Outputs
- `brief.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon vets formulas, ABI invariants, and kill-gates; `output/check.md` starts with `pass`.
