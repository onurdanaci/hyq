# r028d Aufhebung — Synthesis (`PASS` & Phase 18 Complete: `50/50` Rounds `done`)

- **Closed:** `2026-12-29` (`r028d-manuals-algorithms-05-08`: `manual/05_optimizers_and_config_files/` .. `manual/08_sibling_ising_qubo_dwave/`, `manual/TOC.md`, `manual/_index.md`)
- **Final Strike Commit:** `7e416f9` (re-strike 1 by `helium_writer` `W6` & `W8` answering `fa91313`)
- **Final Polemos Verdict:** `pass` by **`claude-opus-hitman`** (reciprocal cross-vendor re-audit `2830935`)
- **ABI & Scope:** Frozen `HYQ_ABI = 3` and `QISING_ABI = 1` untouched; `08_sibling_ising_qubo_dwave` strictly isolated (`"hyq" not in sys.modules`).
- **Explicit Coordinator Ratification (`N4`):** Ratifies `r028d`'s `manual/TOC.md` edit (`61deafd`) flipping Table A rows `00`–`08` from `stub` to `verified` and removing the stub-era banner, as planned for the unified Phase 18 closeout once both `r028c` (`00`–`04`) and `r028d` (`05`–`08`) landed.

## Closed Findings (`2/2` Blockers + `N1`/`N3` Resolved)
- **`B1` (`CLOSED`):** `manual/08_sibling_ising_qubo_dwave/{lesson.md,lesson.ipynb}` branches cleanly on `qising.gpu_info()["available"]`: runs live `cuda_bsb` (`min_E = -15.0 | flags = ['FP32_DYNAMICS']`) on `laptop-01` RTX 3050 Ti CUDA `libqising` with CUDA-safe failure case (`num_reads=0` `E_ARG`), while testing `cuda_bsb` `E_UNSUPPORTED` on CPU-stub builds. `0` errors on Air and `laptop-01` (both `HYQ_USE_GPU` unset and `=1`), `"hyq" not in sys.modules`, `QISING_ABI == 1`.
- **`B2` (`CLOSED`, Honesty Rule 2):** `manual/06_your_first_algorithms/{lesson.md,lesson.ipynb}` adds classical **RBF KRR** (`gamma = 0.1, 0.5`: both **`100.0%`**) on the identical `16/8` concentric-rings split alongside `QKernel SVM (2Q)` (`100.0%`) and `Linear KRR` (`37.5%`), updates Panel (d) of `algorithm_postcard.png`, and states plainly that classical RBF matches `QKernel`. Also applied `N1` (`5/5` excerpt labels) and `N3` (`SKQD` symmetry-preserving control + diagnostic column labels).

## Phase 18 Complete (`50/50` Rounds `done`, `0` Active Rounds)
- `r028a-ux-portal-doctor`: `PASS` (`0B/0M`, `aea7d2b`) — `_tools/hyq_doctor.py` (`0.185 s` Air / `1.348 s` `laptop-01`), `_tools/hyq_portal.py` (`79` pages, `0.95 s`), `43/43` UX tests.
- `r028b-install-and-toc`: `PASS` (`45402c0`) — `INSTALL.md` (`488` lines), `manual/TOC.md`, `manual/CONTEXT.md`, `9/9` stubs transferred per `Q6`.
- `r028c-manuals-foundations-00-04`: `PASS` (`2830935`) — `5/5` cozy manuals `00`–`04` live-verified on Air & `laptop-01` RTX 3050 Ti.
- `r028d-manuals-algorithms-05-08`: `PASS` (`2830935`, closed here) — `4/4` cozy manuals `05`–`08` live-verified on Air & `laptop-01` RTX 3050 Ti; **`hyq_portal.py check --strict --require-manuals` `pass (31 files, 0 errors)`**.
