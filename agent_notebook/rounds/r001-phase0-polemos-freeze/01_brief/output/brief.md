# Phase 0 Brief (`r001`) — Public C99 Headers & `libhyq_core`

1. **Writable Scope:** `include/hyq/*.h`, `core/src/*.c`, `core/tests/*`, `Makefile`, `CMakeLists.txt`.
2. **Contract Upgrades Required Over v0.1:**
   - `hyq_op.a[3]` + `HYQ_U3` (3 Euler angles for algebraic 1Q gate fusion), `HYQ_ECR` (IBM Eagle), `HYQ_RZZ` (IBM Heron / Ising / ZZFeatureMap), `HYQ_FLAG_SYNTHETIC_SHOTS`.
   - `core.h` ZNE models include `HYQ_ZNE_EXPONENTIAL` (log-linear twirled Pauli decay) and `HYQ_ZNE_EXP_ASYMPTOTIC` (3-point Prony/Aitken shifted decay) alongside `LINEAR` and `RICHARDSON`.
   - `hyq_hardware` carries `device_name`, `calibration_timestamp`, `temperature_k`, `freq_ghz` (for $p_e = 1/(1 + e^{hf/k_B T})$), `native_mask`, directed `pairs`, and optional `gst_ptm1`/`gst_ptm2`.
   - `compile.h` enforces the 6-step pass order (`Optimize/Route -> Fold -> Twirl -> Merge 1Q Only -> Schedule -> DD`); `sim.h` supports correlated vs local 2Q noise, `HYQ_CP_STRICT`/`CLIP_AER`/`RESCALE_TIME`, $k$-qubit L2 cache blocking (`cache_block_qubits = 6`), and offline coherent over-rotation absorption.
   - `alg.h` covers all 6 required algorithm families: `VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, and `Quantum Kernels` (Fidelity Gram, Projected $O(N)$, and Blank et al. `HYQ_KERNEL_SWAP_CLASSIFIER` Helstrom $\langle Z_a Z_l \rangle$ classifier).
3. **Mandatory Kill-Gates:**
   - Every header compiles under `-std=c99 -pedantic -Wall -Wextra -Werror` and `-std=c++17 -Wall -Wextra -Werror`.
   - `hyq_run` halts with `HYQ_E_BUDGET` *before* dispatching an exceeding request and refuses mismatched `request_id` with `HYQ_E_BACKEND`.
   - `record` + partial `replay` matches uninterrupted execution **bit for bit**.
   - `zne` recovers quadratic polynomial zero-noise limit via Richardson extrapolation and refuses `HYQ_COUNTS` when `fold > 1`.
   - `readout_fix` inverts asymmetric 2-qubit assignment errors to `<= 1e-12`.
   - C `hyq_run` vs Python `ctypes` loop is **bitwise identical**.
