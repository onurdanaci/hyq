# 03_polemos - adversarial cross-vendor red-team audit of alg/src/hhl.c (Carbon)

One job: cold-audit `hyq_hhl` for QPE uncomputation, signed eigenvalue inversion, Gray-code `UCR_Y` signs, `HYQ_COUNTS` validation, post-selection reporting, and `hyq_alg` ABI safety.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Confirm `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `alg/src/hhl.c` for bad inputs, negative eigenvalues, `c_0 != 0`, `p_succ == 0`, hostile `HYQ_COUNTS` (Trap #31), `status < 0` payload deref (Trap #20), relative phase accuracy (not just `|x_z|^2`), and `error(NULL)`.
3. Run adversarial probes on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero ABI, memory, numerical, or honesty violations survive; otherwise `fail: <reproducer>`.
