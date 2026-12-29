fail: 2 blocking defects (audit.md §2).

- B1: notebook 08 unconditionally expects `cuda_bsb` to raise. On a CUDA-built `libqising` (laptop-01, the `make qising` default when `nvcc` is present) it succeeds, and the cell fails with `AssertionError: Expected cuda_bsb on USE_CUDA=0 to raise!`. The status prints also hard-code "USE_CUDA=0" while the GPU is available.
- B2 (honesty Rule 2): 06 reports QKernel 100% against linear KRR 37.5% only. The required RBF baseline on the identical split scores 100% (γ = 0.1 and 0.5), so the headline implies a quantum advantage that does not exist.

Everything else passes:
- Cold re-exec on Air and laptop-01: 05–07 with GPU unset and with `=1`.
- Reproducible values; all 5 PNGs inspected; Max-Cut baseline verified analytically.
- 07 size/forging honesty; 08 firewall asserts; `--require-manuals` pass with 0 errors.

N1–N4 are non-blocking. N4 asks Neon to ratify the `manual/TOC.md` edit at aufhebung.
