# examples — domain callers (chemistry, linear systems, ML datasets)

One job: hold thin example callers demonstrating molecules, hydraulic/engineering linear systems, and ML kernel datasets calling public `hyq` APIs. Domain vocabulary (`molecule`, `orbital`, `epanet`, etc.) is permitted here and in `acceptance/`, nowhere else.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/alg.h`

## Process
1. Keep examples small, self-contained, and strictly consumer-side (public headers only).

## Outputs
- [Examples Guide](README.md) — catalog mapping each example to run commands, wiki chapters, and tutorials `4.1`–`4.8`
- [py_quickstart.py](py_quickstart.py) — minimal 2-qubit VQE starter on `NoiselessSim` and `NoisySim`
- [vqa_optimizer_shootout.py](vqa_optimizer_shootout.py) — r025 optimizer shootout at an equal circuit budget, with an untrained random control (CPU vs GPU)
- [dqe_cooling_demo.py](dqe_cooling_demo.py) — r026 6-section Dissipative Quantum Eigensolver demo (zero-overlap 2Q TFIM, frustrated 3Q XXZ triangle, Mode A vs Mode B, ASCII drawing, noisy Ourense resilience, CPU vs GPU parity; `HYQ_USE_GPU=0|1`)
- [cut_forge_workflows.py](cut_forge_workflows.py) — r027c four 8Q workflows on 4Q-and-smaller registers via circuit cutting & entanglement forging (W1 VQE forging + multi-cut, W2 VQLS, W3 real-time Krylov, W4 QAOA Max-Cut), noisy Ourense `ReadoutFix`/`ZNE`/`MuxBackend`, CPU vs GPU parity (`HYQ_USE_GPU=0|1`)
- [c_gpu_bench.c](c_gpu_bench.c), [py_gpu_quickstart.py](py_gpu_quickstart.py), [py_gpu_all_algorithms.py](py_gpu_all_algorithms.py) — CUDA GPU examples (graceful exit `0` skip on CPU-only builds; live on CUDA e.g. `laptop-01` RTX 3050 Ti)
- Runnable C and Python example programs inside `examples/`

## Check
Examples compile cleanly against `build/libhyq_*` and `python3 _tools/check_boundaries.py` confirms zero domain leakage into core libraries.
