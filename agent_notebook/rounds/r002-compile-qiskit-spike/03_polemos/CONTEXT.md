# 03_polemos - adversarial cross-vendor red-team audit of compile/ (Carbon)

One job: cold-audit `compile/` for pass-order cancellation, directed-edge bugs, non-affine angle loss, twirl bias, and Qiskit C linkage.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Verify `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `compile/src/` for Pass-4 fold-barrier violations, `twirl_instance == 0` non-identity dressing, `layout[]` drift across folds/twirls, reversed directed pairs, `HYQ_PAULI_ROT` leaks, and `export_qasm3` buffer bugs.
3. Run adversarial probes on macOS + Linux ASan (`laptop-01` / `alice3`) and verify Qiskit C linkage where available (`laptop-02`).

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero ABI, memory, pass-order, or unitary violations survive; otherwise `fail: <reproducer>`.
