# `r019-qml-tutorials` — Independent Cold Carbon (High) `03_polemos` Audit (`2afcebac`)

- **Architect:** Carbon (High, `8db210fe`) · **Auditor (independent):** Carbon (High, `2afcebac`)
- **Initial Audit:** `_tutorial_utils.py` **`PASS`** · `4.7` **`FAIL`** (`1 BLOCKER`, `2 MEDIUM`) · `4.8` **`FAIL`** (`1 BLOCKER`, `2 MEDIUM`, `1 NON-BLOCKING`)
- **RE-AUDIT #1:** **`PASS`** on all three deliverables (`0` open `BLOCKER` or `MEDIUM` findings)

## Findings Resolved Before `PASS`
- **`_tutorial_utils.py:1224`:** Updated docstring line reference `alg/src/qkernel.c:758-780`.
- **Tutorial `4.7`:**
  - `BLOCKER-4.7-01`: Switched `np.meshgrid(gx, gy, indexing="ij")` → `indexing="xy"` (restoring `RMSE 0.41433→0.08537 = 4.85x`, `J_N 10.63x`, `2.56x` vs Random Infill, `SUPEROP_2N DD+Twirl+RO 0.1113 <= 0.14`); added `TRAJECTORIES (DD+Twirl+RO)` (`0.1027 <= 0.14`); wrapped `make_routed_readout_fix` in `with` blocks.
  - `MEDIUM-4.7-01` & `02`: Added `eq-shot` (`1024`/fold, `2,709,504` total) vs `2x-shot` ZNE arms transparently; fixed raw string `r"..."` removing `\Phi` `SyntaxWarning`.
- **Tutorial `4.8`:**
  - `BLOCKER-4.8-01`: Fixed `reg_lambda = 1.0 / SVC_C` → `0.5 / SVC_C` (`alg/src/qkernel.c:446-447`), achieving `100.0%` (`20/20`) C SMO vs `sklearn` agreement (`95.0%` vs `95.0%`, `max|margin_diff| = 6.37e-4`).
  - `MEDIUM-4.8-01`: Fixed `alg/src/qkernel.c:685` citation; ran `SUPEROP_2N` parity at `shots=2048, req_id=1, twirl_samples=0` → `max|K_py - K_c| = 0.000e+00` (`qpu_equivalent=True`).
  - `MEDIUM-4.8-02` & `NON-BLOCKING-4.8-01`: Corrected Trap `#41` ($5.0\times$ / $\sqrt{5}$ equal-shot 2-fold `(1,3)`) vs Trap `#39` ($15.66\times$ 3-fold Richardson) algebra; added `eq-shot` (`1024`/fold) vs `2x-shot` (`2048`/fold) ZNE arms; closed all `Compiler` and `ReadoutFix` handles.

## Kill Gate Matrix (`K1`–`K5`)
- **K1:** `4.7` `38.43 s` / `4` PNGs; `4.8` `38.93 s` / `3` PNGs; `0` errors / `0` warnings. **`PASS`**
- **K2:** Shared IDs (`8893000401598565564` / `3632899364196310744`, `75` ops, `15` `CZ`, `0` `RZZ`), `rbf_gamma = gamma_F / 2`, `2.22e-16` noiseless & `0.000e+00` noisy parity. **`PASS`**
- **K3 (`4.7`):** `|sum(areas) - 1.0| < 1e-12` for all `N = 9..20`; full progress table + `N = 9, 12, 16, 20` snapshots; `4.85x` RMSE drop, `10.63x` $\mathcal{J}_N$ drop, `2.56x` vs Random Infill, mitigated `SUPEROP_2N` (`0.1113`) & `TRAJECTORIES` (`0.1027`). **`PASS`**
- **K4 (`4.8`):** Strictly `X_train`-only `PCA(6)` & `StandardScaler`; `93.0%` noiseless (`> 89.0%` linear SVC); `100%` `SVC(precomputed) == SVC(rbf)` and `100%` binary `C SMO == sklearn`. **`PASS`**
- **K5:** `format_flags` & `hyq_cost` printed on every quantum arm; `make_routed_readout_fix` wrapped inside `ZNE`. **`PASS`**
