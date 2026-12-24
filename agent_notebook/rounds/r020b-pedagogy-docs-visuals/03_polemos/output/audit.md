# `r020b-pedagogy-docs-visuals` — Cold Carbon (High) `03_polemos` Audit (`2afcebac`)

## Wave 1 (`1afe51a`) — **`PASS`** (`RE-AUDIT #1`)
- Caught & resolved `BLOCKER-01` (5 hallucinated kwargs/string enums in `wiki/01`–`05` Python snippets + `hyq_compiler_new` typo), `BLOCKER-02` (`Hardware` non-context-manager in `glossary/simulators.md`, `_abi.` prefixes in `glossary/cal.md`), `MEDIUM-01` (`bloch_t1_t2_cp_floor.png` legend overlap + Option A exact $\epsilon_1$ vs $\epsilon_{\mathrm{floor},q}$ $45^\circ$ CP boundary placing `Q1, Q4` inside red non-CP zone), `MEDIUM-02` (`README.md` Mermaid separating `core.h` from `device.h`), and 3 `NON-BLOCKING` nits.
- All worked 1Q hand calculations (`wiki/03`, `wiki/05`), `sim_memory_scaling.png`, `zne_trap41_bias_variance.png`, `examples/py_quickstart.py`, `README.md`, and `cal/CONTEXT.md` verified exact.

## Wave 2 (`glossary/python-api.md` + Tutorials `4.1`–`4.8`) — **`PASS`** (`RE-AUDIT #1`)
- **Signatures:** `glossary/python-api.md` matched `inspect.signature` 100% across `py/hyq/{__init__.py, backends.py, algorithms.py, draw.py, tap.py}`.
- **Notebooks (`142` cells, `73` code, `44` embedded PNGs verified non-empty, `0` errors, `0` `NaN`):**
  - Caught & resolved `BLOCKER-01` (`06` Cell `17` Trap `#42` wording — `SKQD` discrete counts use `DD+Twirl` only, neither ZNE nor `ReadoutFix` applies to `HYQ_COUNTS`).
  - Resolved 3 pure-Markdown nits: `01` Cell `18` `2.280× → 2.314×`, `04` Cell `16` stale `r015`/`r016` bullet, `05` Cell `14` Trap `#42` clarification.
- **Workspace gates:** `links.py`: `877 files, 1,733 links and inputs checked, 0 broken`; `check_boundaries.py`: `pass`.
