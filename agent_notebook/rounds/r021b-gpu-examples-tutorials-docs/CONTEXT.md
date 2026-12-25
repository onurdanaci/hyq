---
title: "r021b: Phase 11B GPU Fleet Card, Wiki, Examples & 8-Tutorial Enablement"
description: "laptop-01 CUDA fleet card, wiki/08 GPU roofline chapter (Wave 1 parallel with Opus r021a), then GPU consumer examples, HYQ_USE_GPU across all 8 tutorials, live GPU runs, and doc refresh (Wave 2)"
status: done
phase: "11"
target_dir: "wiki"
strike_agent: "helium-writer"
polemos_agent: "carbon"
---

# r021b-gpu-examples-tutorials-docs — GPU Examples, Tutorials & Docs

One job: make `hyq`'s GPU acceleration accessible, honest, and plug-and-play across docs, `examples/`, and all 8 Jupyter tutorials (`4.1`–`4.8`) in two zero-conflict waves:
- **Wave 1 (parallel with Opus `r021a`):** `_shared/fleet/laptop-01.md`, `wiki/08-gpu-acceleration-and-benchmarks.md`, `wiki/assets/generate_gpu_figure.py`, `wiki/assets/gpu_roofline_sm86.png`, `wiki/CONTEXT.md`.
- **Wave 2 (after `r021a` closes):** `examples/{c_gpu_bench.c, py_gpu_quickstart.py, py_gpu_all_algorithms.py, Makefile, README.md}`, `_tutorial_utils.py` (`HYQ_USE_GPU`), all 8 tutorials executed on `laptop-01` RTX 3050 Ti GPU & Air CPU, live `bench_gpu` numbers into `wiki/08`, plus `glossary/`/`map/`/`README.md`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Helium Writers (`helium_writer`) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (High, `2afcebac`) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
