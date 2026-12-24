# `r019-qml-tutorials` — `04_aufhebung` Synthesis & Closure

- **Status:** **`PASS` (`done`)**
- **Round:** `r019-qml-tutorials` (Phase 9 — QML Tutorial Expansion `4.7` & `4.8`)
- **Frozen Core ABI:** `HYQ_ABI = 3` untouched.

## Deliverables Shipped
- Shared PQK helpers in [`wiki/jupyter_tutorials/_tutorial_utils.py`](../../../../../wiki/jupyter_tutorials/_tutorial_utils.py) (`build_pqk_reuploading_ansatz`, `extract_pqk_bloch_features`, `pqk_gram_from_features`).
- **Tutorial `4.7`:** [`07_qml_pqk_kriging_voronoi_bo.ipynb`](../../../../../wiki/jupyter_tutorials/07_qml_pqk_kriging_voronoi_bo.ipynb) — 2D non-separable trig $f(x,y)$ + 6Q 3-layer PQK Kriging + exact mirror-clipped Voronoi-IVR active sampling (`N = 9 → 20`, full step table & `N = 9, 12, 16, 20` multi-panel snapshots) across `NoiselessSim`, `HYQ_SIM_SUPEROP_2N`, `HYQ_SIM_TRAJECTORIES`, mitigation arms, Random Infill, and Classical 2D RBF.
- **Tutorial `4.8`:** [`08_qml_pqk_mnist_pca_svm.ipynb`](../../../../../wiki/jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb) — 10-digit offline `load_digits` (`250/100`), zero-leakage `X/16→PCA(6)→StandardScaler`, identical 6Q 3-layer PQK, `sklearn.svm.SVC` (`precomputed` vs `rbf` + binary `C SMO` parity) across `NoiselessSim`, `HYQ_SIM_SUPEROP_2N`, `HYQ_SIM_TRAJECTORIES`, mitigation arms, exact-channel bias diagnostic, and classical equal-feature baselines.

## Repository Totals
- **`19/19` rounds `done`** (`r001`–`r019`).
- **`8/8` verified Jupyter tutorials** (`4.1`–`4.8`) in `wiki/jupyter_tutorials/`.
- **`49` promoted traps** in `_shared/traps.md`.
