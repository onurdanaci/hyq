# r026c Brief — DQE Wiki Ch. 14, Glossary, ICM Map & Tutorial `4.16`

- **Assigned Strike Agent (`02_strike`):** `helium_writer` (Gemini Helium writers)
- **Assigned Polemos Auditor (`03_polemos`):** `claude-opus-hitman` (**reciprocal red-team audit** shredding Carbon-High's blueprint/derivations, `wiki/14`, `glossary/`, `map/` citations, and Tutorial `4.16` live execution until `PASS (0/0/0)`!)
- **Two-Wave Writable Scope:**
  - **Wave 1 (parallel with Opus `r026a`–`r026b`):** Draft `wiki/14-dissipative-quantum-eigensolver.md` ONLY, clearly marking live-output/benchmark slots awaiting `r026b`. Do NOT touch `alg/`, `py/`, `include/`, or other wiki files yet.
  - **Wave 2 (after `r026a` & `r026b` close):** Finalize `wiki/14` with live verified outputs; update `wiki/06`, `wiki/CONTEXT.md`, `glossary/dissipative-quantum-eigensolver.md`, `glossary/{algorithms,python-api,CONTEXT}.md`, `map/objects/abi/hyq-dqe.md`, `map/{objects,effects}/CONTEXT.md`, `{alg,include/hyq,py}/CONTEXT.md`, `README.md`, `AGENTS.md`, `CONTEXT.md`; author & execute **Tutorial `4.16`** (`wiki/jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb`) live on Air CPU + `laptop-01` RTX 3050 Ti (`HYQ_USE_GPU=1`) with `ExitStack` 100% explicit handle closure and visually inspected PNGs.

## Authoritative Inputs
1. `agent_notebook/rounds/r026a-alg-dqe/01_brief/dqe_blueprint.md`
2. `wiki/13-gradients-and-quantum-aware-optimizers.md` (pedagogical style template)
3. `wiki/CONTEXT.md` & `wiki/jupyter_tutorials/CONTEXT.md`
4. `include/hyq/dqe.h` & `py/hyq/dqe.py` (Wave 2 only, after `r026a`/`r026b` land)
5. `_shared/honesty-rules.md` & `_tools/check_boundaries.py`

## Acceptance Gates (checked by Opus in `03_polemos`!)
1. Undergrad-level pedagogical clarity with exact math matching `dqe_blueprint.md` and actual `alg/src/dqe.c` (no hand-waving, no overclaiming unconditional poly-time convergence on QMA-hard Hamiltonians, honest frustration-floor & `N = n + M` width discussion).
2. Live Tutorial `4.16`: `0` cell errors, `0` unexpected stderr, `100%` explicit handle closure (`ExitStack`), visually inspected high-DPI figures (no clipped labels/overlaps), CPU + `laptop-01` RTX 3050 Ti (`HYQ_USE_GPU=1`) executed results matching prose word-for-word.
3. Exact `path:line` citations in `map/objects/abi/hyq-dqe.md`.
4. `check_boundaries.py` `pass`, `links.py` `0 broken`, `0` banned words (`epanet|wntr|pump|molecule|orbital`), frozen `HYQ_ABI = 3` untouched.
