# `r020b-pedagogy-docs-visuals` — `01_brief`

- **Disjoint Parallelism with `r020a` (Opus):**
  - **Wave 1** MUST NOT touch `py/` or `Makefile` or any `.ipynb` file. Allowed paths: `README.md`, `CONTEXT.md`, `alg/CONTEXT.md`, `cal/CONTEXT.md`, `examples/`, `wiki/CONTEXT.md`, `wiki/0*.md`, `wiki/assets/`, `wiki/jupyter_tutorials/CONTEXT.md` (header fix only), `glossary/`.
  - **Wave 2** runs *after* `r020a` passes Carbon audit and closes, upgrading `wiki/jupyter_tutorials/01`–`08` and `glossary/python-api.md` to use `hyq.draw` / `hyq.CircuitTap` / `Compiler.compile_snapshot` / `Backend.eval_*`.

## Wave 1 Deliverables (3 Parallel Helium Workers)
1. **Worker A (Onboarding & Examples):** New root `README.md`, root `CONTEXT.md` table update, `alg/CONTEXT.md` (`QAOA` + `qaoa.h`), `cal/CONTEXT.md` (Mermaid + Python snippet), new `examples/README.md`, new runnable `examples/py_quickstart.py`, `examples/CONTEXT.md` links.
2. **Worker B (Wiki Figures & Diagrams):** New `wiki/assets/generate_wiki_figures.py` + 3 verified PNGs (`bloch_t1_t2_cp_floor.png`, `sim_memory_scaling.png`, `zne_trap41_bias_variance.png`), plus circuit diagrams, Mermaid flowcharts, worked 1Q hand calculations (`(u, d, c)`, Trap `#11`, Trap `#42`), Trap `#45`/`#40` visuals, and tutorial/example links across `wiki/{CONTEXT,01..07}.md`.
3. **Worker C (Glossary & Header Polish):** Lean quick-reference additions (7-alg decision table, 6-line "Hello `hyq`", `State Size`, `Best For`, `promote_log` snippet, `CalBundle` snippet, `4.1`–`4.8` pointer table, companion `wiki/` column) across `glossary/*.md` + fix stale header in `wiki/jupyter_tutorials/CONTEXT.md:1,3`.

## Kill Gates
1. `examples/py_quickstart.py` and `wiki/assets/generate_wiki_figures.py` run cleanly (`exit 0`).
2. Cold Carbon (`2afcebac`) verifies all 3 figures, equations, hand calculations, Mermaid diagrams, Honesty Rules, and zero stale `6 algorithms` / `4.1–4.6` labels.
3. Zero edits to `py/` or `Makefile` during Wave 1.
4. `python3 -I _tools/links.py` `0 broken` and `python3 _tools/check_boundaries.py` `pass`.
