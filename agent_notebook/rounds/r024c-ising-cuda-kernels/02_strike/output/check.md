pass: r024c kill gates 1–7 met on laptop-01 (RTX 3050 Ti, sm_86) at 726dc60, re-verified at d017324.

1. **Factored vs explicit parity:** FP32 max 1.19e-6 (< 1e-5); FP64 max 2.1e-15 (< 1e-12); SPD and AᵀA, bSB and dSB.
2. **Gauge invariance:** 3/3 trials × BSB and DSB equal the exact ground energy.
3. **PT:** TVD 0.0137 (< 0.02) over 300k samples; bitwise determinism; no presolve; OPTIMIZE reaches the exact ground energy.
4. **VRAM guard:** E_MEMORY on all 3 backends, recovery passes, no leak.
5. **dlopen coexistence:** hyq GHZ-12 12/12 and qising DSB ring-96 12/12, run concurrently.
6. **Max-Cut, N = 800 G1-like:** BSB 11429 in 28.7 ms and DSB 11396 in 31.3 ms (< 50 ms, ≥ 0.98 × SA 11480).
7. **Stub, sanitizers, boundaries:**
   - stub returns E_UNSUPPORTED on Air (+UBSan), laptop-02 (+ASan) and laptop-01 (+UBSan, ASan/LSan);
   - compute-sanitizer memcheck: 0 errors, 0 leaks; racecheck: 0 hazards;
   - check_boundaries passes; links 0 broken.

Factored CUDA linear solve matches explicit (BSB 4.44e-9 in 12 steps, DSB 7.81e-9 in 21 steps; amended at 07e6eb1 after the r024b RA2-1 subspace removal, previously quoted 10/14 steps came from that removed step).

Runs: 20261227T132743Z-laptop-01-qising-cuda-laptop01, 20261227T132745Z-laptop-02-qising-cuda-stub-laptop02, 20261227T132747Z-local-qising-cuda-stub-air (all pass).

NOT tested: proof that legacy stream 0 is never used (by construction only), multi-GPU, the public FP64 SB path, the published Gset G1 file, and PT TVD under quick/sanitizer mode (waived). See strike-report.md.
