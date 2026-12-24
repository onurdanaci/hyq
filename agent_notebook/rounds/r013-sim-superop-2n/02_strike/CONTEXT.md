# r013 · `02_strike` — Implement `HYQ_SIM_SUPEROP_2N` in `sim/`

Owner: Claude Opus Hitman (**strictly `sim/` only**; zero edits to `include/hyq/*.h` at `HYQ_ABI = 3` or any other library).

## Inputs (6 compact files, < 7,600 tokens)
- Working: `output/brief.md` (`../01_brief/output/brief.md`)
- Reference: `../../../../include/hyq/core.h`
- Reference: `../../../../include/hyq/device.h`
- Reference: `../../../../include/hyq/sim.h`
- Reference: `../../../../_shared/noise-math.md`
- Reference: `../../../../seed/superop_engine.cpp`

Do NOT load: `_shared/blueprint.md`, `compile/`, `opt/`, `alg/`, `py/`, or other rounds' `02_strike/`/`03_polemos/` archives. (Read only the specific hook line ranges of `sim/src/hyq_sim.cpp` listed in `brief.md`.)

## Process
1. Add `sim/src/superop_2n.hpp` and minimal dispatch wiring in `sim/src/hyq_sim.cpp`.
2. Update legacy deferred-NULL check at `sim/tests/test_sim.c:430` and add comprehensive `SUPEROP_2N` accuracy, determinism, `HYQ_COUNTS`, OOM-safety, 10Q speedup, and 12Q fold-scaling tests.
3. Verify on Air (UBSan, **NO ASan**, Trap #23), `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, OpenMP + ASan+UBSan+LSan), `laptop-02` (`danac001@surf-macbookpro`, AppleClang + ASan+UBSan), and optionally `delftblue` (32-core Xeon Gold 6226R, eduVPN verified). **NEVER use `snellius`.**
4. Stamp run records in `runs/` and write `output/strike-report.md` + `output/check.md` (`pass`).

## Outputs
- `output/strike-report.md`
- `output/check.md` (`pass` or `fail: <why>`)

## Check
All `brief.md` kill gates pass across Air, `laptop-01`, and `laptop-02`; zero edits outside `sim/`, `runs/`, and `r013/02_strike/output/`; `check_boundaries.py` `pass`; `links.py` `0 broken`.
