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
