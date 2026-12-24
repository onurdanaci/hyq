# `03_polemos` Cold Cross-Vendor Audit Report — `r013-sim-superop-2n` (`44f410c`)

**Verdict: `PASS` (`0 BLOCKER`, `1 MEDIUM` non-blocking, `2 NON-BLOCKING`).**
**Auditor:** Carbon (High, cold read-only) + Neon (3-host independent verification + 27 extra adversarial C99 probes).
**Target:** commit `44f410c` archived cleanly to `/tmp/hyq_r013_audit` (`sim/` only; zero edits to `include/hyq/*.h` at `HYQ_ABI = 3` or any other library).
**Extra Probe:** [`sim/tests/polemos_r013_probes.c`](../../../../../sim/tests/polemos_r013_probes.c).

## Owner-Delegated Ruling (12Q Unfused `fold=5 / fold=1 >= 2.5`)

**UPHELD (`PASS`).** Gating the unfused compute-amplification contrast at `nthreads = 1` (`2.85x–3.04x` across Air, `laptop-02`, `laptop-01`, `delftblue`) while gating fused `t5/t1 <= 1.60` at **both** default threads and `nthreads = 1` (`1.001–1.012`) and reporting multi-thread unfused (`2.42–2.43x` @ 16 thr, `1.93x` @ 24 thr) is physically mandated by the Roofline model: at 12Q (`256 MiB` `vec(rho)`), all three folds execute `passes = 3` DRAM sweeps plus a serial `256 MiB` zero-fill, so extra L2 FMA work scales down as $1/N_{\text{thr}}$ while DRAM bandwidth saturates.

## Empirical Cross-Host Verification (`44f410c`)

| Host / Toolchain | `test_sim` | `polemos_sim` | `polemos_r013_probes` | `test-py` | `P1 10Q` Speedup | `P2 12Q` Fused `t5/t1` | Unfused `t5/t1` |
|---|---|---|---|---|---|---|---|
| Air (clang 15, UBSan+GM) | `42,875/0` | `13/0` | **`27/0`** | `149/0` | `22.7x` | `1.002` | `2.85x` (1 thr) |
| `laptop-01` (GCC 11.4+OMP+ASan+UBSan+LSan) | `42,875/0` | `13/0` | **`27/0`** | `149/0` | **`78.72x`** (`23.20x` @ 1) | **`1.001`** (`1.007` @ 1) | `2.420` (`3.044` @ 1) |
| `laptop-02` (AppleClang 21+ASan+UBSan) | `42,875/0` | `13/0` | **`27/0`** | `149/0` | `17.1x` | `1.004` | `2.85x+` (1 thr) |
| `delftblue` (Xeon 32-core, 24 thr, strike record) | `42,875/0` | — | — | — | **`183.1x`** (`22.7x` @ 1) | **`1.006`** (`1.011` @ 1) | `1.93` (`3.011` @ 1) |

- Parity across 312 noise configs × fold `{1, 3, 5}` × 30 obs: worst `|S-DM| = 4.219e-15` (Air/L2) / `3.997e-15` (L1), `|S-PTM| <= 1.577e-14`, readout probs `<= 1.443e-15`.
- `HYQ_COUNTS` (200k shots, readout on): $\chi^2\ p = 0.743$ (Macs) / `0.505` (Linux); identical-seed TV **`0` shots** (`0/2`).
- Bitwise self-determinism verified across `nthreads in {1, 2, 4, 16, 24}`, repeats, and batch splits.

## Structured Findings

- **`BLOCKER`:** None (`0`).
- **`MEDIUM-1` (non-blocking, `sim/src/superop_2n.hpp:35-39, 45, 102`):** `so_clean` snaps entries `<= 1e-15 * max|S|` to `0.0` before CSR compression. Preserves consecutive tiny 1Q rotations when fused (`pend[w]` multiplies first), and is exact to `<= 1e-12` at depths `<= 1,000`, but `4,000` unfused `[RZ(9e-16), CZ]` steps snap to `0.0` (`SV <Y0> = 3.600e-12` vs `SO <Y0> = 0.000e+00`, reproduced identically on all 3 hosts). Promoted as **Trap #43**.
- **`NB-1`:** `strike-report.md` §7.1 noted root `Makefile` lacked `superop_2n.hpp` dep (already fixed to `$(wildcard sim/src/*.hpp)` in `f6a626b`).
- **`NB-2`:** Reversed-orientation consecutive 2Q ops (`CX(0,1); CX(1,0)`) remain unfused (`superop_2n.hpp:158`) yet share the same `k`-rail L2 block — safe and exact.

## Traps Promoted to `_shared/traps.md`

- **Trap #43:** `so_clean` `1e-15 * max|S|` zero-snapping vs deep unfused sub-`1e-15` coherent rotations.
- **Trap #44:** Multi-thread Roofline compression of unfused fold ratios in $k$-blocked simulators & DelftBlue `compute-p1` `3,996 MB/CPU` Slurm ceiling.
