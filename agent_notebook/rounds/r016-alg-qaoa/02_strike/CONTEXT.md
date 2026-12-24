# r016 · `02_strike` — Implementation Strike

Owner: Claude Opus Hitman

## Inputs
- Reference: `../01_brief/output/brief.md`
- Reference: `../../../../include/hyq/core.h`
- Reference: `../../../../include/hyq/opt.h`
- Reference: `../../../../include/hyq/alg.h`
- Reference: `../../../../_shared/traps.md`

## Process
1. Implement additive `include/hyq/qaoa.h`, `alg/src/qaoa.c`, `alg/tests/test_qaoa.c`, root `Makefile`/`CMakeLists.txt` wiring, and `py/hyq/algorithms.py` (+ export + `py/tests/test_qaoa.py`).
2. Zero edits to frozen `HYQ_ABI = 3` headers or existing `core/`/`compile/`/`sim/`/`opt/`/`cal/` sources.
3. Verify all §4 kill gates on Air (UBSan, no ASan), `laptop-01` (GCC+ASan+UBSan+LSan), and `laptop-02` (AppleClang+ASan+UBSan); never use `snellius`.

## Outputs
- `output/strike-report.md`
- `output/check.md` (`pass` or `fail: <why>`)
