pass

r028c-manuals-foundations-00-04 re-strike 1 complete (answers `claude-opus-hitman` audit `fa91313` B1; ready for re-audit of lesson 03):
- B1: `manual/03_noiseless_vs_noisy_simulators/lesson.ipynb` guards `GpuNoisySim` with `GPU_NOISY_METHODS = (PTM_PAULI, SUPEROP_2N, TRAJECTORIES)`, keeping `DENSITY_MAT` on CPU `NoisySim` (+ 17-word sentence in `lesson.md` §4).
- Verified live: Air CPU `0.83 s` (`0` errors, `0` stderr, `19/19` handles); `laptop-01` RTX 3050 Ti `HYQ_USE_GPU=1` `2.91 s` (`SUPEROP_2N` `1.110e-16`, `PTM` `6.661e-16` vs `DENSITY_MAT`) and unset `1.85 s` (`2.220e-16` / `6.661e-16`).
- `hyq_portal.py check --strict --require-manuals` pass (31 files, 0 errors); `check_boundaries.py` pass; `links.py` 0 broken; 0 banned words.
