# r026c Aufhebung — Synthesis (`PASS 0B / 0M / 1N`)

- **Closed:** `2026-12-28` (`r026c-dqe-docs-tutorial` — **Phase 16 COMPLETE, `42/42` rounds `done`**)
- **Final Strike Commit:** `c5e6ea4` (Wave 1 `f89d5e0` → Wave 2 `03ca1d8` → Re-Strike 1 `c5e6ea4` by `helium_writer`)
- **Final Polemos Verdict:** `pass` (**`0 BLOCKER, 0 MEDIUM, 1 NIT`**) by cross-vendor **`claude-opus-hitman`** (`1137dad`, answering `2668ed0`'s `0B/4M/9N`!)
- **Frozen ABI:** `HYQ_ABI = 3` untouched.

## Closed Findings (`4/4 MEDIUM`, `9/9 NIT` Resolved)
- **`MEDIUM-01`:** All `7/7` Mode A budget rows in `wiki/14` match Opus's measured 2Q-op counts (auto `N_q = 37`, tuned `106`).
- **`MEDIUM-02`:** Pool-reachability & gap-resolution condition stated in all `7` places across `wiki/14`, `wiki/06`, and Tutorial `4.16`; Probe P1 (`{X0,X1}` stuck at `F_gs = 0.000000`) documented.
- **`MEDIUM-03`:** `E9` quotes exact `6.704e-04` (discrete sum) and `4.105e-04` (library effective) + `<= 1.6e-7` roundoff bound at `N_q = 100`.
- **`MEDIUM-04`:** Scale-invariance claims qualified across `README.md`, `glossary/`, `map/`, and `wiki/14` (auto `gap_est` `0.1` floor; Probe P2 documented).
- **`NIT-01`–`NIT-09`:** All fixed (`73/73` map citations resolve, `128.5 KiB`, `conj(A_{0l})`, exact `step-logs.md` diffs, `erf_auto_params` mirroring `dq_lind_setup`, `|F_init| <= 1e-15`, shared-GPU caveat, per-engine CPU fallback times, tested vs untested backends).

## Live Tutorial `4.16` Verification
- **Air CPU (`HYQ_USE_GPU=0`):** `0` errors, `0` stderr, **`111/111`** handles closed (`100%`).
- **`laptop-01` RTX 3050 Ti GPU (`HYQ_USE_GPU=1`):** `0` errors, `0` stderr, **`141/141`** handles closed (`100%`); speedups reproduced (`1.91x` `PTM_PAULI`, `5.76x` `SUPEROP_2N`).
- **Non-blocking `NIT` noted:** CPU-fallback self-comparison row (`SUPEROP_2N` vs itself) in Tutorial `4.16` cell 9.

## Next Phase Queued
- Phase 17 blueprint ready & pushed (`f0963b2`): `agent_notebook/proposals/p027-circuit-cutting-forging-blueprint.md` (multi-cut Leiden gate cutting + IBM Entanglement Forging + `ffsim` interop).
