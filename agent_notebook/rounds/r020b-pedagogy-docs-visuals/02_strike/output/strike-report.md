# `r020b-pedagogy-docs-visuals` — `02_strike` Report (Waves 1 & 2)

- **Wave 1 (pushed `1afe51a`, Carbon `RE-AUDIT #1` `PASS`):**
  - Root [`README.md`](../../../../../README.md), root [`CONTEXT.md`](../../../../../CONTEXT.md), [`alg/CONTEXT.md`](../../../../../alg/CONTEXT.md), [`cal/CONTEXT.md`](../../../../../cal/CONTEXT.md), [`examples/README.md`](../../../../../examples/README.md), runnable [`examples/py_quickstart.py`](../../../../../examples/py_quickstart.py), [`examples/CONTEXT.md`](../../../../../examples/CONTEXT.md).
  - [`wiki/assets/generate_wiki_figures.py`](../../../../../wiki/assets/generate_wiki_figures.py) + 3 PNGs (`bloch_t1_t2_cp_floor.png`, `sim_memory_scaling.png`, `zne_trap41_bias_variance.png`), plus circuit diagrams, Mermaid flowcharts, worked 1Q hand calcs, and live-verified Python snippets across `wiki/{CONTEXT,01..07}.md`.
  - Lean quick-reference upgrades across `glossary/*.md` and `wiki/jupyter_tutorials/CONTEXT.md` header fix.
- **Wave 2 (4 parallel Helium workers + glossary refresh after `r020a` closed at `cc9df29`):**
  - [`glossary/python-api.md`](../../../../../glossary/python-api.md) (`116` lines) refreshed for `hyq.draw`, `CircuitTap`, `peek_circuits`, `Compiler.{compile_snapshot,layout,to_qasm3,draw}`, and `Backend.{eval_averages,eval_counts}`.
  - All 8 Jupyter tutorials (`4.1`–`4.8`) upgraded with real `hyq.draw_mpl` / `CircuitTap` / `Compiler.compile_snapshot` circuit diagrams, high-impact analytical plots, and raw `ctypes` removal:

| ID | Notebook | Cells (Code) | PNGs | `import ctypes` | New Visuals / Key Upgrades |
|---|---|---:|---:|---:|---|
| `4.1` | `01_vqe_h2o_8q_np_fabric.ipynb` | 19 (12) | 5 | 0 | 2Q Givens vs 4Q QNP vs Heron `fold=3` `DD`; `SYNTHETIC_SHOTS` vs `C=70` QWC bar/whisker; `CircuitTap` |
| `4.2` | `02_qaoa_8q_maxcut_sat.ipynb` | 19 (11) | 6 | 1 (`EXACT_STATE`) | `p=1` $(\gamma,\beta)$ landscape heatmap; `RZZ` vs Heron `CZ` `draw_mpl`; 3-engine bar plot |
| `4.3` | `03_hhl_8q_linear_system.ipynb` | 16 (8) | 7 | 0 | 8Q HHL `CircuitTap` `draw_mpl`; $2\arcsin(C/\lambda)$ curve; QPE phase spectrum (`t0=1.50` vs `2.50`) |
| `4.4` | `04_vqls_8q_linear_system.ipynb` | 17 (8) | 5 | 0 | `230L` `ctypes` collapsed to `CircuitTap`/`eval_averages`; logical+routed `RY–CZ` `draw_mpl`; residual curve |
| `4.5` | `05_rtqkls_8q_linear_system.ipynb` | 16 (8) | 4 | 0 | 9Q Hadamard-test `CircuitTap` `draw_mpl`; Gram $S$ singular-value decay; `PTM_PAULI` vs `TRAJECTORIES` plot |
| `4.6` | `06_qkd_skqd_vqe_h2o_8q.ipynb` | 19 (9) | 4 | 0 | Side-by-side `VQE` vs `SKQD` `draw_mpl`; sampled bitstring energy histogram (Trap `#17`); decision table |
| `4.7` | `07_qml_pqk_kriging_voronoi_bo.ipynb` | 17 (8) | 7 | 0 | 6Q PQK `draw_mpl` + Heron `NativeSnapshot`; 1-RDM Bloch trajectory + 3D sphere; 441×441 Gram heatmap/spectrum |
| `4.8` | `08_qml_pqk_mnist_pca_svm.ipynb` | 19 (9) | 6 | 0 | 6Q PQK `draw_mpl` + `CircuitTap` on `QKernel`; digit-sorted 100×100 Gram heatmaps; misclassification gallery |
| **Total** | **`8/8` notebooks** | **142 (73)** | **`44`** | **`0` `AVG`/`CNTS`** | **`0` errors, `0` `NaN`, `0` unexecuted cells** |
