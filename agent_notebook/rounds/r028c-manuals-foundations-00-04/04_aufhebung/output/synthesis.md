# r028c Aufhebung — Synthesis (`PASS`)

- **Closed:** `2026-12-29` (`r028c-manuals-foundations-00-04`: `manual/00_install_and_doctor/` .. `manual/04_error_mitigation_and_inspection/`)
- **Final Strike Commit:** `f631458` (re-strike 1 by `helium_writer` `W3` answering `fa91313`)
- **Final Polemos Verdict:** `pass` by **`claude-opus-hitman`** (reciprocal cross-vendor re-audit `2830935`)
- **ABI & Scope:** Strictly `manual/00`–`04` (ownership transferred from `r028b` `45402c0` per `Q6`); frozen `HYQ_ABI = 3` and `QISING_ABI = 1` untouched.

## Closed Findings
- **`B1` (`CLOSED`):** `manual/03_noiseless_vs_noisy_simulators/lesson.ipynb` guards `GpuNoisySim` with `GPU_NOISY_METHODS = (PTM_PAULI, SUPEROP_2N, TRAJECTORIES)`, keeping `DENSITY_MAT` on CPU `NoisySim` (+ warm 17-word sentence in `lesson.md` §4). Verified live on Air CPU (`0.83 s`, `0` errors) and `laptop-01` RTX 3050 Ti (`HYQ_USE_GPU=1`: `<= 6.7e-16` parity vs CPU `DENSITY_MAT`, `0` errors).
- **Verified Across All `5/5` Manuals (`00`–`04`):** Cold execution on Air + `laptop-01` (both `HYQ_USE_GPU` unset and `=1`), `56/56` `ExitStack` handles closed, `8/8` PNGs visually inspected, `"qising" not in sys.modules`, `0` banned words, `0` condescending phrases, `hyq_portal.py check --strict --require-manuals` `pass`.
