pass

Re-audit 1 of Helium strike v2 `7e416f9` (audit.md §6). Both blockers are resolved:
- B1: 08 branches on `gpu["available"]`. It runs `cuda_bsb` live on the RTX 3050 Ti CUDA `libqising` (−15.0) and uses a CUDA-safe failure case. 0 errors with GPU unset and `=1`.
- B2: 06 adds the RBF KRR baseline (γ 0.1 / 0.5 → 100% / 100%, matching my referee). The text and panel (d) state plainly that the quantum kernel matches RBF and does not outperform it.

All 05–08 notebooks re-executed cold on laptop-01 and Air. `--require-manuals` passes with 0 errors. N4 (TOC scope) is left for Neon at aufhebung.
