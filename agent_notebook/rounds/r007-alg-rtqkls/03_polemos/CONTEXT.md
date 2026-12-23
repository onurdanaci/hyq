# 03_polemos - adversarial cross-vendor red-team audit of alg/src/rtqkls.c (Carbon)

One job: cold-audit `hyq_rtqkls` for identity-term phase, Hadamard-test signs, `SYNTHETIC_SHOTS`, indefinite-`A` singularity, scale/overflow safety, and `hyq_alg` ABI safety.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Confirm `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `alg/src/rtqkls.c` for bad `A_pauli`/`b_prep`/`opts`, `c_0 != 0` relative phase, `Z_0` on `|+>` indefinite solve, `assume_toeplitz = 0/1`, `shots > 0` QWC tails (zero `SYNTHETIC_SHOTS`), `status < 0` payload deref, extreme scaling, and `error(NULL)`.
3. Run adversarial probes on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero ABI, memory, numerical, or honesty violations survive; otherwise `fail: <reproducer>`.
