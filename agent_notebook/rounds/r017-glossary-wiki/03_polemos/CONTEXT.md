# r017 · `03_polemos` — Cross-Vendor Technical & Pedagogical Audit

Owner: Carbon (High) — cold audit of Helium-authored `glossary/` and `wiki/`.

## Inputs
- Reference: `../01_brief/output/brief.md`
- Reference: `../../../../glossary/CONTEXT.md`
- Reference: `../../../../wiki/CONTEXT.md`

## Process
1. Verify every C/Python symbol, enum integer, struct field, option default, formula, and Trap citation against frozen headers and `_shared/`.
2. Check pedagogical accuracy for undergrad readers, Mermaid syntax, KaTeX escaping, and `links.py` `0 broken`.

## Outputs
- `output/audit.md`
- `output/check.md`
