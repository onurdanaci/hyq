# r024b-ising-linear-lns — `03_polemos` Adversarial Audit Log

## RE-AUDIT #3 (Final Verdict: **`PASS`** — `0 BLOCKER / 0 MEDIUM / 0 NON-BLOCKING`)

- **Auditor:** Carbon (High) (`7167c462`, cold cross-vendor `research` review) + dynamic verification by Orchestrator (Neon)
- **Target commit:** `07e6eb1` (removing `qb`/`aqb` classical subspace solver introduced in `3d4fe24`)
- **Verdict:** **`pass`** — All findings across Audit #1 (`F1`–`F10`), Re-Audit #1 (`R1`–`R5`), and Re-Audit #2 (`RA2-1`) are cleanly closed.

### Dynamic Verification Matrix (`07e6eb1` via `git archive`)

| Host / Config | `polemos_r024b.c` | `polemos_r024b_reaudit1.c` | `polemos_r024b_reaudit2.c` | Sanitizers / Determinism |
|---|---|---|---|---|
| Air (Apple Clang `15.0.0`, `+UBSan`) | **52/0** (`0x451d3648131aee39`) | **11/2** (`R2.bidiag35` `2.01e-08` `status=1`, `R2.b12_is` `0.998` `status=1`) | **6/1** (`RA2.spd8_ctl` `9.89e-06` vs `7.72e-10` = `1.28e4x`; `RA2.gen8_ctl` `4.19e-03` vs `1.57e-09` = `2.67e6x`) | 0 UBSan errors |
| `laptop-01` (GCC `11.4.0`, OpenMP, `ASan+UBSan+LSan`) | **52/0** (`OMP 1==4` `0x7c64286724469943`) | **11/2** (`R2.bidiag35` `7.45e-09` `status=1`, `R2.b12_is` `0.998` `status=1`) | **6/1** (`RA2.spd8_ctl` `9.89e-06` vs `7.72e-10` = `1.28e4x`; `RA2.gen8_ctl` `4.19e-03` vs `1.57e-09` = `2.67e6x`) | 0 ASan/UBSan/LSan errors |

### Closure Summary
- **`RA2-1` (Trap `#2`) — CLOSED (`linsolver.cpp:684-815`):** Entire `qb`/`aqb` Gram-Schmidt subspace projection deleted (`-71` lines). `use_line_search == 0` is strictly discrete trust-region spin acceptance (`flags == 0`); `use_line_search == 1` is 1-D exact line search along the single sampled step (`flags |= QISING_FLAG_LINE_SEARCH`). Exact pre-subspace digests restored (`0x451d3648131aee39` Air / `0x7c64286724469943` `laptop-01`).
- **`RA2.spd8_ctl` Adjudication (`PASS`):** Random control jumped 11 orders of magnitude (`4.70e-17 -> 9.89e-06`, **`12,810x` worse** than SA `7.72e-10`; pure memoryless random-descent contraction across `96,000` draws in `2^8=256` orthants, zero history mixing). Refusing to answer-tune around the probe's `1e-5` hairline complies with `_shared/honesty-rules.md` Rule 5.
- **`R1`–`R5` & `F1`–`F10` — CLOSED:** `Precond::n` (`F1`), NaN-safe norms + safeguarded `x0`-frame warm start (`F2`/`R1`), underdetermined `GENERAL` zero-curvature skip (`F3`), Paige-Saunders `64*DBL_EPSILON` floor + verified `2^-27` `bidiag35` FP64 lower bound -> honest `status=1` (`F4`/`R2`), `b=0` validation (`F5`), offset-free LNS splice & `KSum` polish (`F6`/`R5`), `discrete_ls` scaling incl. `l0_penalty` exponent (`F7`/`R4`), column equilibration & `frexp`/`ldexp` PCG/CGLS dots (`F8`/`R3`), `decode` `n==0` & `unscale` atomicity (`F9`–`F10`), and `EXT_PHYSICAL_QPU` null-callback guard (`linsolver.cpp:369-373`).

---

## Audit History (superseded)
- **RE-AUDIT #2 (`3d4fe24` / `d017324`):** `FAIL` (`be17d41`, 1 `BLOCKER`: `RA2-1`).
- **RE-AUDIT #1 (`35e7599` / `4169748`):** `FAIL` (`0426ca0`, 3 `BLOCKER` `R1`–`R3`, 2 `MEDIUM` `R4`–`R5`).
- **AUDIT #1 (`def0616` / `1c0e2c9`):** `FAIL` (`eb1bd27`, 6 `BLOCKER` `F1`–`F6`, 2 `MEDIUM` `F7`–`F8`, 2 `NB` `F9`–`F10`).
