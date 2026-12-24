# r016 · `03_polemos` — Cross-Vendor Red-Team Audit

Owner: Carbon (High) — cold, independent audit of Claude Opus Hitman's `r016` strike. Never edit `alg/src/*`.

## Inputs
- Reference: `../01_brief/output/brief.md`
- Reference: `../../../../include/hyq/core.h`
- Reference: `../../../../include/hyq/opt.h`
- Reference: `../../../../_shared/honesty-rules.md`
- Reference: `../../../../_shared/traps.md`

## Process
1. Adversarially audit `include/hyq/qaoa.h`, `alg/src/qaoa.c`, and `py/hyq/algorithms.py` (`XY_RING` Hamming weight conservation, `Z_S` CNOT ladder sign, `HYQ_COUNTS`/`var` validation Traps #20/#31/#35, Trap #38 borrow-counting, classical controls).
2. Run `alg`, `cal`, `sim`, `py` suites + adversarial probes across Air (UBSan), `laptop-01` (GCC+ASan+UBSan+LSan), and `laptop-02` (AppleClang+ASan+UBSan).

## Outputs
- `output/audit.md`
- `output/check.md` (`pass` or `fail: <why>`)
