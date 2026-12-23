# 03_polemos - adversarial cross-vendor red-team audit of sim/ (Carbon)

One job: cold-audit `sim/` for noise-math errors, CP-floor leaks, alignment/aliasing UB, double-folding, readout/WHT bugs, and quote mismatches.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../_shared/honesty-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: the builder agent's conversation transcript or `_shared/blueprint.md`.

## Process
1. Verify `../02_strike/output/check.md` starts with `pass`; otherwise stop.
2. Audit `sim/src/` against `_shared/noise-math.md`, checking `p_e` (`hf` not `2hf`), local vs correlated 2Q, over-rotation axis, sticky `HYQ_E_CALIBRATION`, 64-byte alignment, and `#ifdef _OPENMP`.
3. Run adversarial probes (sub-floor Q1/Q4, non-trivial `layout[]`, `fold=1,3,5` monomial count invariance, `twirl_samples > 0`, `quote == run`, `readout_fix` inversion) on macOS + Linux ASan (`laptop-01` / `alice3`).

## Outputs
- `audit.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon writes `output/check.md`: `pass` only if zero noise-math, ABI, memory, or honesty violations survive; otherwise `fail: <reproducer>`.
