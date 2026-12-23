# 03_polemos - adversarial cross-vendor red-team audit of opt/src/cmaes_cobyla.c (Carbon)

One job: cold-audit `hyq_cmaes_new` and `hyq_cobyla_new` for scale/NaN safety, tie-break determinism, Jacobi subnormal unitarity, simplex degeneracy, state-machine bugs, and `hyq_opt` ABI safety.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Confirm `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `opt/src/cmaes_cobyla.c` for bad inputs, `n = 1`, `lambda = 2`, flat plateau ties, `max_evals % lambda != 0`, `NaN`/`Inf` values/variances, extreme `sigma0`/`rhobeg`/`x0`, singular simplex, `error(NULL)`, `destroy(NULL)`.
3. Run adversarial probes on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero ABI, memory, numerical, or honesty violations survive; otherwise `fail: <reproducer>`.
