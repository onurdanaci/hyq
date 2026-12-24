# `r019-qml-tutorials` — `01_brief` (Carbon Architectural Specification)

- **Architect:** Carbon (High, `8db210fe`) · **Authors (`02_strike`):** Parallel `Gemini Helium (Medium)` writers · **Auditor (`03_polemos`):** Carbon (High, `2afcebac` — strictly independent of architect)
- **Frozen Core ABI:** `HYQ_ABI = 3` untouched. Zero edits to `include/hyq/*.h`, `alg/src/qkernel.c`, `sim/`, `compile/`, `core/`, `opt/`, `cal/`, or `py/hyq/`.

## 1. Shared 6Q 3-Layer Data-Reuploading Ansatz & 1-RDM PQK
- **Exact factor-of-2 identity:** For $\rho_q(u) = \frac{1}{2}(I_2 + \vec{v}_q(u)\cdot\vec{\sigma})$, $\|\rho_q(u) - \rho_q(u')\|_F^2 = \frac{1}{2}\|\vec{v}_q(u) - \vec{v}_q(u')\|_2^2$. Therefore `HYQ_KERNEL_PROJECTED` (`alg/src/qkernel.c:526-532`) matches Huang–Kueng–Torlai–Albert–Preskill (Nature Comms 2021) with **`rbf_gamma = gamma_F / 2`**.
- **Shared circuit:** `tu.build_pqk_reuploading_ansatz(n_qubits=6, n_features=d, n_layers=3, omega0=0.35)` (`H -> RZ -> RY -> CZ(even) -> RX -> CZ(odd)`, harmonic scales `[1.0, 1.5, 2.0] * 0.35`, `nops = 75`, `15` Clifford `CZ` gates, zero `RZZ`, zero routing SWAPs on `synthetic-heron-14q`).
  - `4.7` (`nf = 2`): `c.ptr.contents.id == 8893000401598565564`
  - `4.8` (`nf = 6`): `c.ptr.contents.id == 3632899364196310744`
- **Direct 1-RDM extraction & Trap #49:** `tu.extract_pqk_bloch_features(backend, fmap, X, shots=..., req_id=1)` submits one `HyqRequest` matching `alg/src/qkernel.c:721-732` (`[3*i+0 (X), 3*i+1 (Y), 3*i+2 (Z)]`), guarantees Schoenberg PSD ($K \succeq 0$), and avoids `alg/src/qkernel.c:663`'s `(uintptr_t)s` hash under `twirl_samples > 0`. Keep **`twirl_samples = 0`** (exact 15-rate twirl) so `hyq.QKernel` and `extract_pqk_bloch_features` match bit-for-bit on `NoisySim` (`0.0` diff) and to `< 1e-13` noiseless.

## 2. Tutorial `4.7` — `07_qml_pqk_kriging_voronoi_bo.ipynb`
- **Ground truth ($[0, 1]^2 \to u = (2x-1, 2y-1) \in [-1, 1]^2$):**
  $$f(x, y) = \sin(\pi x)\sin(\pi y) + 0.55\cos(2\pi x - \pi y + \pi/6) + 0.35\sin(2\pi y)\cos(\pi x)$$
- **Noise & lattice:** $\sigma_n = 0.04$ (`seed = 42`), $21 \times 21 = 441$ candidate/eval grid $\mathcal{G}$, **`N = 9` initial noisy samples** (`np.random.default_rng(2026).choice(441, 9, replace=False)`) -> **`11` sequential Voronoi-IVR acquisition steps (`N = 9 -> 20`)**.
- **PQK Kriging:** `rbf_gamma = 0.25` ($\gamma_F = 0.50$), constant-mean GP Kriging ($\mu_0 = \bar{y}_N$), nugget $\lambda = 0.004$ noiseless / `0.012` noisy.
- **Exact mirror-clipped Voronoi-IVR:** Mirror sites across $[0, 1]^2$ walls (skip wall reflection within `1e-8` to avoid `QhullError`), far corners `[(-4,-4), (5,-4), (5,5), (-4,5)]`, `scipy.spatial.Voronoi` + CCW sort + Sutherland–Hodgman clipping; assert `|sum(areas) - 1.0| < 1e-12` at every step `N = 9..20`.
- **Progress reporting:** Step-by-step table for **all `N = 9, 10, ..., 20`** (`N, x_N, y_N, y_obs, max_cell_area, J_N, RMSE`), multi-panel visual snapshots at **`N = 9, 12, 16, 20`** (mean, std + next point, Voronoi tessellation colored by $E_i$), and convergence curves across `NoiselessSim`, `HYQ_SIM_SUPEROP_2N`, `HYQ_SIM_TRAJECTORIES`, mitigated arms (`none, DD, Twirl, DD+Twirl, DD+Twirl+Routed ReadoutFix, ZNE(make_routed_readout_fix, folds=(1,3))`), 20-seed Random Infill, and Classical 2D RBF Kriging.

## 3. Tutorial `4.8` — `08_qml_pqk_mnist_pca_svm.ipynb`
- **Dataset:** Offline `sklearn.datasets.load_digits()` (all 10 digits `0..9`, $8 \times 8$ pixels), stratified `N_train = 250` / `N_test = 100` (`random_state = 42`).
- **Zero-leakage preprocessing:** Scale by **`X / 16.0`** (do NOT standardize raw pixels before PCA!), fit `PCA(n_components=6, random_state=42)` strictly on `X_train / 16.0` (`61.69%` explained variance), fit `StandardScaler()` strictly on `Z_train`, map `U = 0.55 * sc.transform(Z)`.
- **PQK & SVM:** `build_pqk_reuploading_ansatz(6, 6, 3, 0.35)` (`id == 3632899364196310744`), `rbf_gamma = 0.30` ($\gamma_F = 0.60$), `SVC(C=10.0)`. Prove `hyq.QKernel` vs `extract_pqk_bloch_features` parity AND `SVC(kernel="precomputed")` vs `SVC(kernel="rbf", gamma=0.30)` on 18-D $\Phi(u)$ yield 100% identical predictions; cross-check a binary pair (e.g. `3` vs `8`) against `HYQ_KERNEL_TASK_SVM`.
- **Progression & ablations:** `NoiselessSim` -> `SUPEROP_2N` (`shots=2048`) -> `TRAJECTORIES` (`shots=2048`) on `synthetic-heron-14q`; mitigation ablation (`none, DD, Twirl, DD+Twirl, DD+Twirl+Routed ReadoutFix, Untwirled ZNE(1,3), ZNE(make_routed_readout_fix, folds=(1,3))` + fast `N=60, shots=0` exact-channel diagnostic); classical equal-feature baselines `SVC(linear, C=10)` and `SVC(rbf, gamma="scale", C=10)`.

## 4. Kill Gates (`K1`–`K5`) & Pitfalls
- **K1:** Both notebooks execute end-to-end with `0` errors, embedded PNGs (`>= 3`), and runtime `< 120 s` each.
- **K2:** Exact shared ansatz IDs (`8893000401598565564` / `3632899364196310744`, `nops == 75`, `15` `CZ`, `0` `RZZ`), `rbf_gamma == gamma_F / 2`, `max |K_QKernel - K_Phi| < 1e-13` noiseless and `== 0.0` noisy (`twirl_samples=0`).
- **K3 (`4.7`):** `|sum(areas) - 1.0| < 1e-12` at every step `N = 9..20`; full `N = 9..20` progress table + `N = 9, 12, 16, 20` snapshots; noiseless RMSE drop `>= 3.5x` (`<= 0.11`), $\mathcal{J}_N$ drop `>= 8x`, beats 20-seed Random Infill mean by `>= 1.6x`; noisy mitigated `SUPEROP_2N` & `TRAJECTORIES` `RMSE <= 0.14`.
- **K4 (`4.8`):** Strictly `X_train`-only `PCA(6)` & `StandardScaler`; noiseless 10-digit accuracy `>= 90.0%`, beating 6D `SVC(linear)`; identical predictions for `SVC(precomputed)` vs `SVC(rbf)` on $\Phi(u)$.
- **K5:** `tu.format_flags(flags)` (`is_qpu_equivalent == True` on all `shots = 2048` runs; `HYQ_FLAG_EXACT` labeled on `shots = 0`) + full `hyq_cost` printed; `make_routed_readout_fix` used for every `ReadoutFix` arm and wrapped inside `ZNE(..., folds=(1,3))` when combined.
- **Pitfalls:** Keep `overrot_axis = HYQ_OVERROT_NONE` on `synthetic-heron-14q` (`eps1 = 2.4e-4`); do NOT standardize raw pixels before `PCA`; skip Voronoi wall reflection within `1e-8`; keep `twirl_samples = 0`.
