# r015 · `02_strike` — Implementation Strike

Owner: Claude Opus Hitman

## Inputs
- Reference: `../01_brief/output/brief.md`
- Reference: `../../../../include/hyq/device.h`
- Reference: `../../../../include/hyq/sim.h`
- Reference: `../../../../_shared/noise-math.md`
- Reference: `../../../../_shared/traps.md`

## Process
1. Implement additive `include/hyq/cal.h`, `cal/{src/,tests/,Makefile,CMakeLists.txt}`, `py/hyq/cal.py` (+ export in `py/hyq/__init__.py` and `py/tests/test_cal.py`), and root `Makefile` / `CMakeLists.txt` wiring.
2. Zero edits to frozen `HYQ_ABI = 3` headers (`include/hyq/{core,device,opt,compile,sim,alg}.h`) or existing `core/`/`compile/`/`sim/`/`opt/`/`alg/` sources.
3. Verify all §6 kill gates on Air (UBSan, no ASan), `laptop-01` (GCC+ASan+UBSan+LSan), and `laptop-02` (AppleClang+ASan+UBSan); never use `snellius`.

## Outputs
- `output/strike-report.md`
- `output/check.md` (`pass` or `fail: <why>`)
