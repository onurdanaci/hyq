# r028d Strike Report — Cozy Practitioner-to-Researcher Manuals `05`–`08` & Full Portal Build (`Wave 2B`)

- **Wave / Round:** `Wave 2B`, `r028d-manuals-algorithms-05-08` (`status: ready for claude-opus-hitman reciprocal 03_polemos audit`)
- **Agents:** `4` strictly disjoint parallel `helium_writer`s (`W5`–`W8`), orchestrated & verified by Neon
- **Scope / ABI:** `manual/05_optimizers_and_config_files/` .. `manual/08_sibling_ising_qubo_dwave/` (ownership transferred from `r028b` `45402c0` per `Q6`), plus updated `manual/TOC.md` (live `status: verified` table) and regenerated `manual/_index.md` (`10` notes). Frozen `HYQ_ABI = 3` and `QISING_ABI = 1` untouched.

## 1. Per-Folder Execution Receipts (Air CPU, `HYQ_USE_GPU=0` / `USE_CUDA=0`, `0` Errors, `0` Stderr)

| Folder | Writer | `lesson.md` | `lesson.ipynb` | Runtime | Handles Closed (`ExitStack`) | PNGs Inspected | Key Highlights |
|---|---|---:|---:|---:|---:|---:|---|
| `05_optimizers_and_config_files` | `W5` | `239` L | `12` cells | `0.63 s` | `27+` | `2` (2 passes) | JSON config factory, equal-budget `3Q` TFIM shootout (`<= 180` circ, `shots=0` & `256`, winner's curse caught by `E_true`), `Trap #52` `HYQ_PSR_STRICT` |
| `06_your_first_algorithms` | `W6` | `241` L | `19` cells | `1.89 s` | `29/29` | `1` (2 passes) | `VQE`/`VQD`/`QSE`/`SKQD`, `ShadowAdapt`/`VarQITE`, `QAOA(p=2)`, `VQLS`/`HHL`/`RTQKLS`, `QKernel` SVM (all with equal-budget/random controls!), `HyqBudget` `HYQ_E_BUDGET` |
| `07_advanced_dqe_cutting_and_cloud` | `W7` | `274` L | `15` cells | `0.31 s` | `19/19` | `1` | `DQELocal`/`DQELindblad` cooling, `4Q->2Q+2Q` `CutPlan` (`5.55e-17`) & `2Q` `forge_eval_energy`, `shadow_collect` (`512` snaps), crash-safe SQLite `CloudQpuAdapter` resume (`0` dupes) |
| `08_sibling_ising_qubo_dwave` | `W8` | `168` L | `15` cells | `0.89 s` | `11/11` | `2` (2 passes) | Standalone `qising` (`"hyq" not in sys.modules`, `QISING_ABI == 1`), `QUBO<->Ising` (`0.0`), `HUBO`, `solve_linear` (`3.873 -> 8.289e-09`), `MockDWaveTransport` `embedding_stats() == (1, 1)` |

## 2. Full 9-Manual Portal & Closeout Verification
- **`python3 -I _tools/index.py manual`:** `wrote manual/_index.md: 10 notes`
- **`python3 -I _tools/hyq_portal.py check --strict --require-manuals`:** **`pass (31 files, 0 errors)`** (`0` `status: stub`, `0` zero-cell notebooks, `0` broken links, `0` banned nouns!)
- **`make docs-build` (`build/portal/`):** **`79` pages, `90` files in `0.96 s`** (`search_index.js = 1,468,137 B < 2.0 MiB`, `graph.js = 18,129 B < 512 KiB`, `portal.js = 15,461 B < 30 KiB`)
- **`python3 -B _tools/check_boundaries.py`:** `pass`
- **`python3 -I _tools/links.py`:** `2141 files, 4537 links and inputs checked, 0 broken`
- **Banned-word & voice scans across `05`–`08` + `TOC.md`:** `0` banned domain words, `0` condescending phrases, `0` sentences `> 28` words, `0` paragraphs `> 4` sentences, `0` `import hyq` in `08_sibling_ising_qubo_dwave`.

## 3. Re-Strike 1 (Answering `claude-opus-hitman` Reciprocal Audit `fa91313`: `B1`, `B2`, `N1`, `N3`)
- **`B1` (`manual/08_sibling_ising_qubo_dwave/{lesson.md,lesson.ipynb}`):** Conditionalized Cell 1, Cell 7, Cell 9, and Cell 13 status/error logic on `gpu["available"]` (`not gpu["available"]` checks `cuda_bsb` `E_UNSUPPORTED` on CPU stub; `gpu["available"]` checks `num_reads=0` `E_ARG` on CUDA build!).
  - **Air CPU (`USE_CUDA=0`):** `0.86 s`, `0` errors, `0` stderr, `11/11` handles closed, `"hyq" not in sys.modules`.
  - **`laptop-01` Live CUDA (`RTX 3050 Ti`, `/tmp/r028d_reexec_08/`):** unset `2.10 s` / `HYQ_USE_GPU=1` `1.02 s`, `0` errors, `11/11` handles closed, live `cuda_bsb` `min_E = -15.0 | flags = ['FP32_DYNAMICS']`, `num_reads=0` caught (`E_ARG`), firewall PASS.
- **`B2` + `N1` + `N3` (`manual/06_your_first_algorithms/{lesson.md,lesson.ipynb}`):**
  - **`B2` (Honesty Rule 2):** Added classical **RBF KRR** (`gamma = 0.1` and `gamma = 0.5`, both **`100.0% (8/8)`**) on the exact same `16/8` concentric-rings split (`lam = 0.05`) alongside `QKernel SVM (2Q)` (`100.0%`) and `Linear KRR` (`37.5%`). Updated Panel (d) of `algorithm_postcard.png` (visually re-inspected, crisp, zero overlap) and `lesson.md` §Family 4 prose stating plainly that classical RBF also achieves `100.0%`.
  - **`N1`:** Labeled all `5/5` notebook-dependent code blocks in `lesson.md` as excerpts from `lesson.ipynb`.
  - **`N3`:** Added equal-count random symmetry-preserving bitstring control for `2Q` `SKQD` (`popcount == 1`, `rand_sym_2 = -3.000`), and renamed receipt column to `Control / Diagnostic` (`VQD`/`QSE` marked as diagnostics).
  - **Air CPU:** `0.473 s`, `0` errors, `0` stderr, `29/29` handles closed, `"qising" not in sys.modules`.
- **Checks:** `hyq_portal.py check --strict --require-manuals` `pass (31 files, 0 errors)`, `make docs-build` clean, `check_boundaries.py` `pass`, `links.py` `0` broken, `0` banned words, `0` `import hyq` in `08`.
- **Note for `04_aufhebung` (`N4`):** Neon will explicitly ratify the `manual/TOC.md` `stub -> verified` status update at `r028d/04_aufhebung`.
