# 03_polemos - adversarial cross-vendor red-team audit of py/hyq (Carbon)

One job: cold-audit `py/hyq` for ABI/sizeof bugs, callback UAF/GC traps, swallowed Python exceptions, JSON validation bypasses, credential leaks, resume corruption, and Honesty Rule compliance.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Confirm `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `py/hyq/*.py` for `sizeof` mismatch, `ERR_FN` dangling `bytes`, `CFUNCTYPE` exception returning `0`, borrowed-handle premature GC, `bool` accepted as `int`, `native_mask` mismatch, `hyq_record_new` truncation during resume, and banned words.
3. Run adversarial probes across Air, `laptop-01` (Linux x86_64), and `laptop-02` (macOS Clang).

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero ABI, lifetime, security, parity, or honesty violations survive; otherwise `fail: <reproducer>`.
