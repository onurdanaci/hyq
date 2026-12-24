# r014 · `04_aufhebung` Synthesis — Identity-First Kraus Trajectory Simulator (`n > 14Q`)

- **Status:** `done` (2026-12-24)
- **Targets:** [`sim/src/trajectories.hpp`](../../../../../sim/src/trajectories.hpp), `sim/src/hyq_sim.cpp` (`HYQ_SIM_TRAJECTORIES = 7`; `include/hyq/sim.h` untouched at `HYQ_ABI = 3`)
- **Final commit verified:** `666e12a` (strike & Re-Strike #1 by Claude Opus Hitman; cold `03_polemos` `FAIL` on `6c0ecce` -> **`RE-AUDIT #1` `PASS`** on `666e12a` by Carbon + Neon)

## Results

- **Correctness & parity:** `test_sim` **`48,552/0`** (including permanent `test_traj_bell_jumps()` $O(1)$ jump-rate regression guard, `min chi2 p = 0.670`), `test_polemos_sim` **`13/13`**, [`polemos_r014_probes.c`](../../../../../sim/tests/polemos_r014_probes.c) **`PASS (0/4 failed)`** (exact parity across QWC, Bernoulli, `HYQ_COUNTS`, `analytic_shots == 1`, 1Q `DIRECT_PTM`, and subnormal complex Jacobi Trap #33), `test-py` **`149/0`** across Air (UBSan), `laptop-01` (GCC 11.4 + OpenMP + ASan+UBSan+LSan), and `laptop-02` (AppleClang 21 + ASan+UBSan).
- **Performance (`bench-traj`, 18Q 60 gates, 128 trajectories, gate `< 2.0 s`):** Air **`0.109 s`** (`0.85 ms/traj`), `laptop-01` **`0.209 s`** (`1.63 ms/traj`), `laptop-02` **`0.061 s`** (`0.47 ms/traj`); bitwise identical across `nthreads` (`1/2/4` and `1 vs default`).
- **Defects caught & closed by Polemos:**
  1. `BLOCKER-01` (`tj_chan` & `tj_kraus` `d == 2` unflushed non-unitary 1Q Kraus jumps -> `O(1)` Bell bias and dead `||psi||^2 == 0` trajectories).
  2. `BLOCKER-02` (Trap #33 subnormal complex Jacobi non-unitarity regression in `herm_eig` -> `>60σ` `DIRECT_PTM` bias).
  3. `NON-BLOCKING-02` (`MAX_TRAJ_Q` macro consistency and `std::max(1e-15, se[m])` whitening guard).
- **Traps promoted:** `#45` in [`_shared/traps.md`](../../../../../_shared/traps.md).
- **Next round:** `r015-cal-parser-noisy-gates` (Roadmap v2 Phase 7A: standalone `cal/` + additive `include/hyq/cal.h` + `py/hyq/cal.py`, IBM-Q JSON/CSV parser + pre-fused noisy-gate superoperator cache).
