# r004 · `04_aufhebung` Synthesis — `libhyq_opt` Accepted

**Date:** 2026-12-23 · **Owner:** Orchestrator (Neon) + Carbon (High) · **Commits:** `100f602` -> `8eecb5e` -> `a3393a8` -> `b96dd8d` -> `a150770` (Claude Opus Hitman `02_strike`) · `03_polemos` **`pass`**

## Thesis / Antithesis / Synthesis
- **Thesis (`02_strike`):** Built `libhyq_opt` (`opt/src/hyq_opt.c`) with ask/tell `SPSA` (8D noisy bowl `2.260e-2 <= 5e-2`, 20/20 seeds, bitwise determinism) and Householder-QR + refined damped `Gauss-Newton` (worst NE `9.931e-12 <= 1e-11`, `<= 0.50 ulp`). `CMA-ES` and `COBYLA` constructors return `NULL` as scoped (deferred to `r004b`).
- **Antithesis (`03_polemos`, Carbon):** Wave-1 (`54e7c34`, `2/8`) caught reflector `vtv` overflow, extreme-scale failures, damped rank rejection, CSNE divergence (`Kahan 61x60`), `J^T e` overflow, SPSA midpoint/`2*ck`/`ask` overflow, and byte-overflow order. Wave-2 (`05b8599`, `10/2`) caught `isinf(lam)` returning `-inf` with `HYQ_OK` and global `ej` + `nextafter(0,1)` damping inflation. Wave-3 (`5cd72e4`, `12/1`) caught undamped per-column `ec[k]` bypassing Brief §3's rank check and 330-decade `r` underflow.
- **Synthesis (`RE-AUDIT #3`, `a150770`):** All 13 adversarial probes (`opt/tests/test_polemos_opt.c`) and full striker suites pass identically across MacBook Air, `laptop-01` (GCC 11.4 ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

## Lessons Promoted to `_shared/traps.md`
- **Trap #26:** Per-column equilibration on *undamped* QR (`lambda == 0`) rescales dead columns to `[0.5, 1)` and bypasses the rank check (`ne_rel ~ 0.12` `HYQ_OK`); use uniform matrix-wide `ej` when `lambda == 0`, per-column `ec[k]` only when `lambda > 0`, and midpoint `er` for wide-dynamic-range residuals.

## Deferred / Open (Non-Blocking)
- `r004b` will adopt the approved Higham backward-error Gauss-Newton gate (recorded in `03_polemos/output/audit.md`) and implement `CMA-ES` / `COBYLA`.
- `alice3` SSH gateway timed out during Phase 1; include when reachable.
- `opt/tests/test_polemos_opt.c` retained in `opt/tests/` as permanent regression guard (`13 hold, 0 broken`).
