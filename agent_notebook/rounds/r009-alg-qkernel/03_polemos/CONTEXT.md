# 03_polemos - adversarial cross-vendor red-team audit of alg/src/qkernel.c (Carbon)

One job: cold-audit `hyq_qkernel` for gate-adjoint errors, Toffoli T-angle/CSWAP signs, `y_optional` OOB reads, `(kernel_kind, task_kind)` validation, PSD/KRR/SMO edge cases, and `hyq_alg` ABI safety.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Confirm `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `alg/src/qkernel.c` for `SX`/`PRX`/`U3`/`ECR` adjoint exactness, `SWAP_CLASSIFIER` contrast & non-uniform weights, ASan-tested `n_train`-length `y_optional`, `status < 0` payload deref (Trap #20), SMO degeneracy, and `error(NULL)`.
3. Run adversarial probes on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero ABI, memory, numerical, or honesty violations survive; otherwise `fail: <reproducer>`.
