# r014 · `03_polemos` — Cross-Vendor Red-Team Audit

Owner: Carbon (High) — cold, independent audit of Claude Opus Hitman's `r014` strike. Never edit `sim/src/*`.

## Inputs
- Reference: `../01_brief/output/brief.md`
- Reference: `../../../../include/hyq/sim.h`
- Reference: `../../../../_shared/honesty-rules.md`
- Target: `../../../../sim/` (plus 02_strike output strike-report.md once written)

## Process
1. Audit `sim/src/trajectories.hpp` and `hyq_sim.cpp` hook diffs adversarially (`dac_p`/`omc` stability, right-whitened `DIRECT_PTM` Choi Kraus TP check, Honesty Rule #1 flags for `shots==0`, QWC vs non-QWC, `analytic_shots`, bitwise cross-thread reductions, `MAX_TRAJ_Q = 24` & pre-OpenMP OOM safety).
2. Run `test_sim`, `test_polemos_sim`, and new adversarial trajectory probes across Air (UBSan), `laptop-01` (GCC+OpenMP+ASan), and `laptop-02` (AppleClang+ASan).
3. Verify zero edits outside `sim/`, `links.py` `0 broken`, `check_boundaries.py` `pass`.

## Outputs
- `output/audit.md`
- `output/check.md` (`pass` or `fail: <why>`)
