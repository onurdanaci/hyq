# r012 · `03_polemos` — Cross-Vendor Red-Team Audit

Owner: Carbon (High) — cold, independent audit of Claude Opus Hitman's `r012` strike. Never edit `acceptance/` or `examples/` source files.

## Inputs
- Reference: `../01_brief/output/brief.md`
- Reference: `../../../../_shared/honesty-rules.md`
- Target: `../../../../acceptance/` and `../../../../examples/` (plus 02_strike output strike-report.md once written)

## Process
1. Audit zero library/header edits (`git diff` restricted to `acceptance/`, `examples/`, `runs/`, `r012/02_strike/output/`).
2. Audit scientific honesty (Rules #1–#5): no answer-tuning, equal-budget controls genuinely pure stdlib/C99 with matched budgets, `flags` and `qpu_equivalent` never misrepresented, Trap #14 & Trap #39 verified empirically.
3. Audit C99 examples under `-std=c99 -pedantic -Wall -Wextra -Werror`, UBSan (Air), and ASan+UBSan+LSan (`laptop-01`, `laptop-02`).
4. Check `links.py` (0 broken) and `check_boundaries.py` (`pass`).

## Outputs
- `output/audit.md`
- `output/check.md` (`pass` or `fail: <why>`)
