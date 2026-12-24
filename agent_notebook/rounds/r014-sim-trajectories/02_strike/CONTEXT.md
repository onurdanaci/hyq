# r014 · `02_strike` — Implement `HYQ_SIM_TRAJECTORIES` in `sim/`

Owner: Claude Opus Hitman (**strictly `sim/` only**; zero edits to `include/hyq/*.h` at `HYQ_ABI = 3` or any other library).

## Inputs (6 compact files, < 7,100 tokens)
- Working: `output/brief.md` (`../01_brief/output/brief.md`)
- Reference: `../../../../include/hyq/core.h`
- Reference: `../../../../include/hyq/device.h`
- Reference: `../../../../include/hyq/sim.h`
- Reference: `../../../../_shared/noise-math.md`
- Reference: `../../../../_shared/honesty-rules.md`

Do NOT load: `_shared/blueprint.md`, `compile/`, `opt/`, `alg/`, `py/`, or other rounds' `02_strike/`/`03_polemos/` archives.

## Process
1. Add `sim/src/trajectories.hpp` and minimal dispatch wiring in `sim/src/hyq_sim.cpp` (keep `hyq_sim_noiseless_new(HYQ_SIM_TRAJECTORIES, ...)` returning `NULL` so `test_sim.c:430` stays unchanged).
2. Add comprehensive statistical parity, bitwise cross-thread determinism, Honesty Rule #1 flag, ABI rejection, and 18Q noisy benchmark tests in `sim/tests/`.
3. Verify on Air (UBSan, **NO ASan**, Trap #23), `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, OpenMP + ASan+UBSan+LSan), `laptop-02` (`danac001@surf-macbookpro`, AppleClang + ASan+UBSan), and optionally `delftblue` (`login01.delftblue.tudelft.net`, `--mem-per-cpu=3900M` per Trap #44). **NEVER use `snellius`.**
4. Stamp run records in `runs/` and write `output/strike-report.md` + `output/check.md` (`pass`).

## Outputs
- `output/strike-report.md`
- `output/check.md` (`pass` or `fail: <why>`)

## Check
All `brief.md` kill gates pass across Air, `laptop-01`, and `laptop-02`; zero edits outside `sim/`, `runs/`, and `r014/02_strike/output/`; `check_boundaries.py` `pass`; `links.py` `0 broken`.
