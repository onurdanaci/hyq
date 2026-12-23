# r003 · `04_aufhebung` Synthesis — `libhyq_sim` Accepted

**Date:** 2026-12-23 · **Owner:** Orchestrator (Neon) + Carbon (High) · **Commits:** `f103022` -> `7152dd0` -> `78e0dfc` (Claude Opus Hitman `02_strike`) · `03_polemos` **`pass`**

## Thesis / Antithesis / Synthesis
- **Thesis (`02_strike`):** Built `libhyq_sim` (`sim/src/hyq_sim.cpp`) with `PTM_PAULI` ($k$-qubit cache-blocked, monomial twirled/folded 2Q ops), `DENSITY_MAT` referee, and `NATIVE_SV`, matching `PTM` vs `DM` to `<= 1.243e-14` (`8,977` checks, `0` failures) and `WHT` readout sampling (`chi2 p = 0.544..0.808`).
- **Antithesis (`03_polemos`, Carbon):** Wave-1 (`54e7c34`, `3/7`) caught Kraus `T2=2*T1` cancellation, over-rotation `denom<=0`, `twirl_samples` underbilling, `O(shots)` allocation, CSR/`layout` validation, non-finite `angle`/`temperature_k`, and diagonal variance cancellation. Wave-2 (`05b8599`, `10/3`) caught a new `expm1(+tau*(2/t2-1/T1))` overflow regression on dephasing idles (`tau=370/400 us`), `ang_base=INT32_MAX` signed 32-bit overflow, and 2Q `calibrate` `x/0` & `0/0=NaN` when `s0==0` or `s1==0`.
- **Synthesis (`RE-AUDIT #2`, `78e0dfc`):** All 13 adversarial probes (`sim/tests/test_polemos_sim.c`) and 8,977 striker checks pass identically across MacBook Air, `laptop-01` (GCC 11.4 OpenMP ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

## Lessons Promoted to `_shared/traps.md`
- **Trap #24:** Kraus `delta_ac = a - c^2` must factor out `exp(-tau / T1)` (NOT `exp(-2*tau / t2)`) so `expm1(-tau*(2/t2 - 1/T1))` stays bounded in `[-1, 0]`, avoiding `subnormal * +Inf = NaN` and `0 * +Inf = NaN -> trace loss`.
- **Trap #25:** 2Q depolarizing `calibrate()` must check reachability `(1+s0)(1+s1)-1 >= 15 - 20*eps` *before* dividing and use Citardauq's root for `LOCAL_DEPOL` when `s0==0` or `s1==0`.

## Deferred / Open (Non-Blocking)
- `NATIVE_SV` adjacent `(circuit, theta)` body-sharing deferred (performance-only; permitted by `include/hyq/core.h:118`).
- `alice3` SSH gateway timed out during Phase 1; include in Phase 2/HPC verification when reachable.
- `sim/tests/test_polemos_sim.c` retained in `sim/tests/` as permanent regression guard (`13 hold, 0 broken`).
