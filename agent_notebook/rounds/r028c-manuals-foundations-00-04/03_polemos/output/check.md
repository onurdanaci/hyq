fail: B1 — lesson 03 notebook's `HYQ_USE_GPU=1` helper routes `DENSITY_MAT` to `GpuNoisySim`, which supports only PTM, SUPEROP and TRAJECTORIES. On laptop-01 (RTX 3050 Ti) cell 6 raises `HyqError HYQ_E_UNSUPPORTED (-2)`.

The one-condition fix is verified: with it the run completes, and GPU vs CPU parity is 1.1e-16 for SUPEROP and 6.7e-16 for PTM. See audit.md §2.

Everything else passes:
- Cold re-exec on Air and on laptop-01 (CUDA build, GPU unset): 0 errors, all physics values reproduced.
- All 7 PNGs inspected and the ZNE variance figures re-derived.
- Source facts verbatim (CP_STRICT message, Heron 68 ns, Ourense layout and readout values).
- `--require-manuals` passes with 0 errors.
- Firewall, `ExitStack`, honesty flags and voice all hold.

N1–N4 are non-blocking.
