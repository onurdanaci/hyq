# 03_polemos - adversarial cross-vendor red-team audit of alg/src/{vqe,skqd}.c (Carbon)

One job: cold-audit `hyq_vqe` and `hyq_skqd` for QWC/basis-tail signs, identity-term double counting, `HYQ_PAULI_ROT` factor-of-2, odd-`Y` Hermitian bugs, empty-`S` crashes, and Honesty Rule #1/#2 controls.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Confirm `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `alg/src/vqe.c` (opt borrow, `Y -> [SDG, H]` order, identity stripping, `zne`/`readout_fix` flags, `status < 0`) and `alg/src/skqd.c` (`2*tau*c_t`, complex odd-`Y`, Lanczos ghost eigenvalues, symmetry filter, empty-`S`).
3. Run adversarial probes on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero ABI, memory, numerical, or honesty violations survive; otherwise `fail: <reproducer>`.
