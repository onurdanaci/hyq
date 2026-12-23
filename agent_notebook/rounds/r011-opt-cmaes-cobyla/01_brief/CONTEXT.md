# 01_brief - spec hyq_cmaes_new & hyq_cobyla_new in opt/src/cmaes_cobyla.c

One job: write `< 8,000`-token Carbon-vetted `output/brief.md` and `output/check.md` for `r011-opt-cmaes-cobyla`.

## Inputs
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/opt.h`
- Reference (every run): `../../../../_shared/abi-rules.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`

Do NOT load: `opt/src/hyq_opt.c`, `opt/tests/test_opt.c`, `device.h`, `compile/`, `sim/`, `alg/`, `py/`, or other rounds.

## Outputs
- `brief.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon vets CMA-ES/COBYLA math, state machines, cross-OS tie-breaks, and kill-gates; `output/check.md` starts with `pass`.
