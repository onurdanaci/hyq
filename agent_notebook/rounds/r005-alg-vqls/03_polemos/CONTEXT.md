# 03_polemos - adversarial cross-vendor red-team audit of alg/src/vqls.c (Carbon)

One job: cold-audit `hyq_vqls` for Trap #1 reachability, Trap #2 history mixing, tomography sign/FWHT errors, CSR validation, purification, and `hyq_alg` ABI safety.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Confirm `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `alg/src/vqls.c` for bad CSR/NaN inputs, `N=1,2,3,5,6`, `b=0`, `status < 0` payload deref, `purify_state` eigenvector sign alignment, `refine_passes` memorylessness, and `zne`/`readout_fix` composition.
3. Run adversarial probes on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero ABI, memory, numerical, or honesty violations survive; otherwise `fail: <reproducer>`.
