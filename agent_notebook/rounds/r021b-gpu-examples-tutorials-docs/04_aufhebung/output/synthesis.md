# `r021b-gpu-examples-tutorials-docs` — `04_aufhebung` Synthesis

- **Outcome:** **`done`** — All **`23/23` rounds (`r001`–`r021b`)** are complete (`HYQ_ABI = 3` frozen, `50` traps).
- **Wave 1 (`0f1e81e`, Carbon `2afcebac` `PASS`):** `_shared/fleet/laptop-01.md`, `wiki/08-gpu-acceleration-and-benchmarks.md`, `wiki/assets/{generate_gpu_figure.py, gpu_roofline_sm86.png}`, `wiki/CONTEXT.md`.
- **Wave 2 (Carbon `2afcebac` `RE-AUDIT #1` **`PASS`**, `0/0/0`):**
  - `examples/{c_gpu_bench.c, py_gpu_quickstart.py, py_gpu_all_algorithms.py, Makefile, README.md, CONTEXT.md}` — clean CPU-only skip on Air (`exit 0`), live RTX 3050 Ti GPU + `ASan+UBSan` pass on `laptop-01` (`c_gpu_bench` `|GPU-CPU| = 0.00e+00` all 4 rows, `18Q NATIVE_SV 33.99 ms -> 2.29 ms`, `py_gpu_quickstart` `counts_match=True` / `PTM+SO |d|=1.11e-16`, `py_gpu_all_algorithms` `7/7` PASS).
  - `wiki/jupyter_tutorials/_tutorial_utils.py:53-148` — `HYQ_USE_GPU` (`0|auto|1`), `use_gpu`, `describe_compute_target`, `make_noiseless_sim`, `make_noisy_sim`.
  - All 8 notebooks (`01`–`08`): `0` raw `hyq.NoiselessSim`/`NoisySim`, `0` errors, `0` `NaN`s, `44` embedded PNGs on Air CPU (`HYQ_USE_GPU=0`), and **8/8 PASS** on `laptop-01` RTX 3050 Ti (`HYQ_USE_GPU=1`; honest note: `04_vqls` `894.1 s` GPU vs `41 s` Air CPU due to small-`8Q` 8-arm tomography launch overhead below crossover; `07`/`08` fixed standalone import order & `< 1e-14` parity asserts, `08` `26.1 s` vs `36 s` Air = `1.38×`).
  - Docs: canonical `bench2-idle` RTX 3050 Ti scaling table (`n = 6..26`, 9/9 `G5` gates + honest caveats) in `wiki/08`, `wiki/CONTEXT.md`, `glossary/{CONTEXT,simulators,python-api,examples-acceptance}.md`, and root `README.md`.
- **Frozen ABI Preserved:** Zero edits to `include/hyq/*.h`, `py/hyq/_abi.py`, `sim/`, `py/`, `core/`, `compile/`, `opt/`, `alg/`, or `cal/`.
