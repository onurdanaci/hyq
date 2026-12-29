pass

Re-audit 1 of Helium strike v2 `f631458` (audit.md §6). B1 is resolved: lesson 03 routes only GPU-supported methods to `GpuNoisySim`. On laptop-01 RTX 3050 Ti with `HYQ_USE_GPU=1`, the GPU path runs with 0 errors, and parity vs CPU `DENSITY_MAT` is ≤ 6.7e-16.

All 00–04 notebooks re-executed cold on laptop-01 (GPU unset and `=1`, 10/10 ok) and on Air. `--require-manuals` passes with 0 errors. N1–N4 are non-blocking.
