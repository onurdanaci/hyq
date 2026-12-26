# Polemos `RE-AUDIT #1` — `r023d-phase13-docs-tutorials` Wave 1 & Wave 2
**Auditor:** `Gemini Carbon (High)` (`ab1ef2cd` Wave 1, `4a969b3d` Wave 2, read-only against repo)
**Verdict:** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING`)

## Wave 1 (Committed as `c49295b`)
- `189/189` `path:line` citations verified exact across `CONTEXT.md` and `map/` (`hyq-{qaoa,shadows,primitives,ansatz,cal-bundle,gpu-backend}.md`, `hyq-run-loop.md`, `map/AGENTS.md`, `map/effects/CONTEXT.md`, regenerated `_index.md`s). `RE-AUDIT #1`: **`PASS`** (`0/0/0`).

## Wave 2 (`RE-AUDIT #1` — `8 / 8` Prior Findings Verified Resolved)
- **`BLOCKER-1`:** Tutorial `4.11` Cells 3/5/7 wrap `ansatz`/`ansatz3` in `with hyq.hea(...) as ...:` with fresh `req_q` inside Cell 7 (eliminating cross-cell UAF caught on Linux GPU); instrumented check: **`29/29`** (`4.11`) and **`103/103`** (`4.12`) `Handle`s closed cleanly (`bad_direct = 0`). **RESOLVED**
- **`BLOCKER-2`:** `02_strike/output/{strike-report.md, check.md}` (`pass:`) record verified Air CPU & `laptop-01` RTX 3050 Ti GPU runs for both `4.11` and `4.12`. **RESOLVED**
- **`MEDIUM-1`:** Tutorial `4.12` Cells 8 & 11 state $|g_k| = \frac{1}{2}|\langle\psi|[H, P_k]|\psi\rangle|$ and $C_k = \frac{i}{2}[P_k, H] = -\frac{i}{2}[H, P_k]$. **RESOLVED**
- **`MEDIUM-2`:** `map/AGENTS.md:18` cites `py/hyq/tap.py:48` (`96/96` Wave 2 `map/` citations exact). **RESOLVED**
- **`NB-1..4`:** `Local flags: ['EXACT'] | qpu_equivalent=False` printed in `4.11`; `4.12` labeled `2Q–4Q`; `glossary/python-api.md:4` `Sources:` complete; `README.md:15` Mermaid `ALG` node updated to 14 algorithms. **RESOLVED**

## Automated Gates (`HYQ_ABI == 3` frozen)
- `nbformat` v4 valid, `errs=0`, `stderr=0`, `nans=0`, `3` valid PNGs each (`4.11` & `4.12`) on both Air CPU & `laptop-01` RTX 3050 Ti GPU.
- `check_boundaries.py`: `pass`; `links.py`: `1363 files, 2680 links and inputs checked, 0 broken`; banned words: `0` hits; `_index.md` parity: `0` mismatches.
