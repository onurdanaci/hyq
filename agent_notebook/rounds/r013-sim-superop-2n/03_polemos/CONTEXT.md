# r013 · `03_polemos` — Cross-Vendor Red-Team Audit

Owner: Carbon (High) — cold, independent audit of Claude Opus Hitman's `r013` strike. Never edit `sim/src/*`.

## Inputs
- Reference: `../01_brief/output/brief.md`
- Reference: `../../../../include/hyq/sim.h`
- Target: `../../../../sim/` (plus 02_strike output strike-report.md once written)

## Process
1. Audit `sim/src/superop_2n.hpp` and `sim/src/hyq_sim.cpp` diffs adversarially (Hermiticity under `DIRECT_PTM`, `k_eff` & pre-allocated OpenMP scratch, sparse-real 2-rail bit ordering, `HYQ_COUNTS` determinism across threads/batches, `MAX_SUPEROP_Q = 13` / `HYQ_E_MEMORY`, zero UB / leaks).
2. Run `test_sim`, `test_polemos_sim`, and new adversarial `SUPEROP_2N` probes under UBSan (Air) and ASan+UBSan+LSan (`laptop-01`, `laptop-02`), plus DelftBlue OpenMP scaling check if relevant.
3. Verify zero edits outside `sim/`, `links.py` `0 broken`, `check_boundaries.py` `pass`.

## Outputs
- `output/audit.md`
- `output/check.md` (`pass` or `fail: <why>`)
