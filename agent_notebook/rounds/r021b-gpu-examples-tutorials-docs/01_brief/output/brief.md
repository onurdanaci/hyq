# `r021b-gpu-examples-tutorials-docs` — `01_brief`

- **Disjoint Parallelism with `r021a` (Opus):**
  - **Wave 1** touches ONLY `_shared/fleet/laptop-01.md`, `wiki/08-gpu-acceleration-and-benchmarks.md`, `wiki/assets/generate_gpu_figure.py`, `wiki/assets/gpu_roofline_sm86.png`, `wiki/CONTEXT.md` (zero edits to `include/`, `sim/`, `py/`, `Makefile`, `_tools/`, or `.ipynb`).
  - **Wave 2** runs after `r021a` closes: `examples/{c_gpu_bench.c, py_gpu_quickstart.py, py_gpu_all_algorithms.py, Makefile, README.md}`, `_tutorial_utils.py` (`HYQ_USE_GPU` = `0|auto|1`), all 8 tutorials (`4.1`–`4.8`) run under `HYQ_USE_GPU=1` on `laptop-01` and CPU on Air, live `bench_gpu` numbers into `wiki/08`, plus `glossary/`/`map/`/`README.md`.

## Kill Gates
1. **Wave 1:** `generate_gpu_figure.py` exits `0`; Carbon `2afcebac` verifies roofline math, VRAM numbers, Mermaid syntax, exact `r021a` API signatures, and zero overlap with `r021a`.
2. **Wave 2:** `make test-examples` passes on Air (CPU stub) AND `laptop-01` (live RTX 3050 Ti GPU); all 8 tutorials execute cleanly under `HYQ_USE_GPU=1` on `laptop-01` (`~/miniconda3/envs/scqt_again/bin/python`) and CPU on Air.
3. `python3 -I _tools/links.py` `0 broken`, `python3 _tools/check_boundaries.py` `pass`.
