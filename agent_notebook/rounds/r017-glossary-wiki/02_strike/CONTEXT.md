# r017 · `02_strike` — Parallel Helium Documentation Strike

Owner: Gemini Helium writers (`helium_writer`)

## Inputs
- Reference: `../01_brief/output/brief.md`

## Process
1. Worker A (`Glossary Author`) writes only inside `glossary/`.
2. Worker B (`Wiki Author`) writes only inside `wiki/`.
3. Helium fleet worker runs `links.py` and `check_boundaries.py`.

## Outputs
- `output/strike-report.md`
- `output/check.md`
