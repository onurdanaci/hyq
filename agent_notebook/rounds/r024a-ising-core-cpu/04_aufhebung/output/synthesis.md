# r024a Aufhebung Synthesis — `qising` Core C99 ABI, QPBO Presolve & CPU Samplers

- **Status:** `done` (`543c151` -> `5ff778e`/`2c28518` -> `ddbb73a`/`d7451c1`).
- **Delivered:** `include/qising/core.h` (`QISING_ABI = 1`, `<stddef.h>`/`<stdint.h>` only), `ising/src/{bqm_hubo,presolve_qpbo,samplers_cpu}.cpp`, `ising/src/gpu_stub.c`, `ising/Makefile`, `ising/CMakeLists.txt`, `ising/tests/test_ising_core.c` (`28` `_qising_*`-only exports, `0` bytes touched in `hyq`).
- **Polemos Cycle:** Initial audit (`aa269d5`) caught `2 BLOCKER`, `1 MEDIUM`, `1 NB`; `RE-AUDIT #1` (`a39b3df`) closed `MEDIUM-1` & `224/224` probes and caught multi-scale `ldexp` underflow & `beta_units` `DBL_MAX` clamp; Re-Strike #2 (`ddbb73a`) resolved both with per-component QPBO scaling, `ESum` `hi`/`lo` split, and factored `Temp = m * 2^e`; `RE-AUDIT #2` returned **`PASS`** (`0/0/0`).
- **3-Host Verification:** Air (`542/0` + UBSan), `laptop-01` (GCC 11.4 + OpenMP + ASan/UBSan/LSan + CMake `extra-symbols=0`), `laptop-02` (Clang 21 + ASan), `0` QPBO violations in `520k` multi-scale models, `OMP 1/4/16` bitwise identical.
