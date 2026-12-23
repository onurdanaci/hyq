# 03_polemos - adversarial cross-vendor red-team audit of opt/ (Carbon)

One job: cold-audit `opt/` for ask/tell state-machine bugs, noisy `best()` overfitting, QR conditioning loss, overflow/NaN handling, and stub symbol linkage.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Verify `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `opt/src/` for protocol-error corruption, non-Rademacher draws, RNG global state, normal-equation squaring, rank-check edge cases, and `CMA-ES`/`COBYLA` symbol exports.
3. Run adversarial probes on macOS + Linux ASan (`laptop-01` / `alice3`) including ill-conditioned `kappa(J) = 1e5`, extreme damping, odd `max_evals`, and non-finite `tell()` recovery.

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero ABI, memory, numerical, or protocol violations survive; otherwise `fail: <reproducer>`.
