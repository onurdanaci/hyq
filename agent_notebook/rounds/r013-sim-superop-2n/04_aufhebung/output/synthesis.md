# r013 · `04_aufhebung` Synthesis — Fast Computational-Basis `vec(rho)` Superoperator Engine

- **Status:** `done` (2026-12-24)
- **Targets:** [`sim/src/superop_2n.hpp`](../../../../../sim/src/superop_2n.hpp), `sim/src/hyq_sim.cpp` (`HYQ_SIM_SUPEROP_2N = 5`; `include/hyq/sim.h` untouched at `HYQ_ABI = 3`)
- **Final commit verified:** `44f410c` (strike by Claude Opus Hitman; cold `03_polemos` `PASS` by Carbon + Neon; owner-delegated Roofline ruling upheld)

## Results

- **Accuracy:** `|S-DM| <= 4.219e-15`, `|S-PTM| <= 1.577e-14`, readout probs `<= 1.443e-15` (312 configs × fold 1/3/5 × 30 obs); noiseless vs `NATIVE_SV` `<= 1.044e-14`; `HYQ_COUNTS` (200k shots) $\chi^2\ p = 0.505–0.743$ and identical-seed TV **`0` shots**.
- **Performance:** `10Q` speedup **`17.1–23.2x` (1 thr)**, **`78.7x` (`laptop-01` 16 thr)**, **`183.1x` (`delftblue` 24 thr)**; `12Q` fused `t5/t1 = 1.001–1.011`; `12Q` unfused 1-thr `2.85–3.04x`.
- **Verification:** `42,875/0` `test_sim`, `13/0` `polemos_sim`, `27/0` [`polemos_r013_probes.c`](../../../../../sim/tests/polemos_r013_probes.c), `149/0` `test-py` across Air (UBSan+GM), `laptop-01` (GCC+OpenMP+ASan+UBSan+LSan), and `laptop-02` (AppleClang+ASan+UBSan).
- **Traps promoted:** `#43`, `#44` in [`_shared/traps.md`](../../../../../_shared/traps.md).
- **Next round:** `r014-sim-trajectories` (`HYQ_SIM_TRAJECTORIES = 7` for `n > 14Q`, already Carbon pre-vetted).
