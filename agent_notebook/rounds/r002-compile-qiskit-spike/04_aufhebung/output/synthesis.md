# r002 · `04_aufhebung` Synthesis — `libhyq_compile` Accepted

**Date:** 2026-12-23 · **Owner:** Orchestrator (Neon) + Carbon (High) · **Commits:** `3e448db` -> `77b4434` -> `cfebfc5` (Claude Opus Hitman `02_strike`) · `03_polemos` **`pass`**

## Thesis / Antithesis / Synthesis
- **Thesis (`02_strike`):** Built `libhyq_compile` (`compile/src/hyq_compile.c`) implementing the mandatory 6-step pass order (`Optimize/Route -> Fold -> Twirl -> Merge 1Q Only -> ALAP Schedule -> DD`), affine CSR angle table, native QASM3 export, deterministic built-in fallback router, and pure-C Qiskit C `2.6.3` linkage spike (zero `libpython`).
- **Antithesis (`03_polemos`, Carbon):** Wave-1 (`54e7c34`, `4/8`) caught `hw` cal validation/`npairs` overflow, QASM3 `Inf`/`NaN` emission, dropped trailing spectator idles, `DD` fit-check/native pulse gaps, `vrz=0` `SX` fold scaling & `S/SDG` native checks, `PRX`/reverse `SWAP`, `opt=0` twirl absorption, `path[256]` truncation, and `fold=INT32_MAX` OOM. Wave-2 (`05b8599`, built-in `15/1`, Qiskit C `14/2`) caught `P1_CACHE=4` layout drift under `qk_transpile`, `qk_routable` 3+1 packing false positive, and pure `CZ+PRX` parametric lowering + `qk_pass1:822` reverse `SWAP`. Two probe bugs (`P07` UAF, `P11` `init_dev`+3-chain) were fixed in `compile/tests/test_polemos_compile.c`.
- **Synthesis (`RE-AUDIT #2`, `cfebfc5`):** All 16 adversarial probes and full striker suites pass identically across Air, `laptop-01` (GCC 11.4 ASan+UBSan, `23,966,263` checks), `laptop-02` built-in, and `laptop-02` Qiskit C `2.6.3` (`17,016,685` checks, `worst |dpsi| = 3.539e-14`).

## Lessons Promoted to `_shared/traps.md`
- **Trap #27:** `qk_transpile` (Qiskit C `2.6.3`) is non-deterministic across calls even with fixed `seed` and `RAYON_NUM_THREADS=1` (Rust `HashMap` tie-break randomization); cache Pass 1 per `(body_id, has_tail, tail_id, hash)` in a growable table (65,536 slots) so `layout[]` stays invariant across ZNE folds/twirls.
- **Trap #28:** Trailing spectator idle delays and single-wire 2Q `DD_PULSE` splits require virtual zero-cost `RZ(0)` carriers under `HYQ_ABI = 3` (`virtual_rz == 1`); non-virtual-RZ devices cannot express trailing idles without a future ABI bump.

## Deferred / Open (Non-Blocking)
- Defensive `zyz()` `a00 < a10` branch (`P13` holds on all primitive gates) and `vrz == 0` 2Q `DD_PULSE` flag (`hyq_compile.c:1129`).
- `alice3` SSH gateway timed out during Phase 1; include when reachable.
- `TKET` co-route (`HYQ_COMPILER_TKET_CPP`) deferred as scoped (`NULL`).
- `compile/tests/test_polemos_compile.c` retained in `compile/tests/` as permanent regression guard (`16 hold, 0 broken`).
