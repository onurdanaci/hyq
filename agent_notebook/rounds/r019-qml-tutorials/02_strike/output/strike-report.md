# `r019-qml-tutorials` — `02_strike` Report

- **Authors:** Parallel `Gemini Helium (Medium)` writers (`a7af84a0` Tutorial `4.7`, `7aab17b5` Tutorial `4.8`)
- **Scope:** `_tutorial_utils.py` (shared 6Q 3-layer PQK helpers) + `07_qml_pqk_kriging_voronoi_bo.ipynb` + `08_qml_pqk_mnist_pca_svm.ipynb`. Zero edits to frozen `HYQ_ABI = 3` headers or C/Python library code.

## Deliverables Executed & Verified

| ID | File | Runtime / Size | Highlights |
|---|---|---|---|
| Shared | [`_tutorial_utils.py`](../../../../../wiki/jupyter_tutorials/_tutorial_utils.py) | lines `1176–1318` | `build_pqk_reuploading_ansatz` (`id 8893000401598565564` / `3632899364196310744`, `75` ops, `15` `CZ`, `0` `RZZ`), `extract_pqk_bloch_features` (`2.22e-16` noiseless, `0.0` noisy `SUPEROP_2N`), `pqk_gram_from_features` (`rbf_gamma = gamma_F / 2`) |
| `4.7` | [`07_qml_pqk_kriging_voronoi_bo.ipynb`](../../../../../wiki/jupyter_tutorials/07_qml_pqk_kriging_voronoi_bo.ipynb) | `38.43 s`, `13` cells, `4` PNGs, `0` err/warn | 2D trig $f(x,y)$, mirror-clipped Voronoi-IVR `N=9→20` (`sum(areas)=1.0`), noiseless RMSE `0.4143→0.0854` (`4.85x`), `J_N 0.1467→0.0138` (`10.63x`), `2.56x` vs 20-seed Random Infill (`0.2184±0.0949`), Classical RBF `0.0480`, `SUPEROP_2N DD+Twirl+RO 0.1113`, `TRAJECTORIES DD+Twirl+RO 0.1027`, eq-shot ZNE (`0.04840`) vs `2x`-shot (`0.03439`) |
| `4.8` | [`08_qml_pqk_mnist_pca_svm.ipynb`](../../../../../wiki/jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb) | `38.93 s`, `15` cells, `3` PNGs, `0` err/warn | 10-digit `load_digits` (`250/100`), zero-leakage `X/16→PCA(6)→StandardScaler` (`61.69%`), `SUPEROP_2N` `shots=2048` parity `0.000e+00`, `SVC(precomputed)==SVC(rbf)` `100%` (`93.0%` ideal), binary `3 vs 8` `C SMO==sklearn` `100%` (`95.0%`), `DD+Twirl+RO 94.0%` (`BlochRMSE 0.0237`), eq-shot ZNE (`0.0491`, `86.0%`) vs `2x`-shot (`0.0348`, `90.0%`) vs exact bias `0.0007` |
