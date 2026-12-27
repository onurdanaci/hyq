# r024c-ising-cuda-kernels — `04_aufhebung` Synthesis

- **Closed commit:** `0f478de` (`03_polemos` `RE-AUDIT #1` **`PASS`**, `0 BLOCKER / 0 MEDIUM / 0 NON-BLOCKING`)
- **Public ABI:** `QISING_ABI = 1`, `HYQ_ABI = 3` untouched, `0` bytes modified in `hyq`, `43/43` exported symbols strictly `qising_*`.

## Delivered Capabilities
1. **Stream-Isolated Simulated Bifurcation (`gpu_ising.cu`):** `CUDA_BSB` and `CUDA_DSB` with homogenized-$h$ aux spin, 12-step FP64 operator-norm `c0`, FP32 dynamics / FP64 exact energy evaluation (`QISING_FLAG_FP32_DYNAMICS`), FP64 `[-960, 960]` exponent-window host `polish()`, and zero legacy stream-`0` usage (`cudaStreamNonBlocking` owned stream or caller `cuda_stream`).
2. **Factored SpMM (`W^T M W` SB, `factored_cuda_sb`):** Exact hollow-coupler normalization (`B == 1` diagonal parity `0.000e+00 == 0.000e+00`), `SPD` and `A^T A` linear solves matching explicit (`BSB 4.44e-9 / 12`, `DSB 7.81e-9 / 21`), `B=53` `1e120`, rectangular `3x5`.
3. **Graph-Colored Philox Parallel Tempering (`CUDA_PT`):** `[-960, 960]` window + `(mantissa, exp2)` `log2`-space beta ladder + Glauber heat-bath conditional Gibbs flips (exact `beta*dE -> 0` uniform & `+Inf` zero-T limits), division-guarded `n*C*Rt <= INT32_MAX` & `C <= reads`, `SAMPLE_DIST` `TVD = 0.0125..0.0140`, bitwise seed determinism.
4. **VRAM Guard, Stub & Coexistence:** Presolve-emptied (`nr == 0`) models validate device/stub/VRAM cleanly on both `USE_CUDA=0` and `USE_CUDA=1`; `dlopen` coexistence with `libhyq.so` (`test_coexist_hyq_qising.c`) with zero link coupling; `HUBO` `OPTIMIZE` enabled on CUDA via Rosenberg quadratization.

## Audit Cycle Summary
- `AUDIT #1` (`726dc60` / `9473bd4` -> `FAIL`, `b88ab0f`): caught `4` `BLOCKER` (`RA-C1`–`RA-C4`), `3` `MEDIUM` (`RA-C5`–`RA-C7`), `2` `NB` (`RA-C8`–`RA-C9`); Air stub `0/2`, `laptop-01 sm_86` `9/8`.
- `RE-AUDIT #1` (`0f478de` -> **`PASS`**, `0/0/0`): all `9/9` closed; Air stub `2/2`, `laptop-01 sm_86` `17/17`, `test_ising_cuda 53/0`, `memcheck 0 errors / 0 leaked`.
