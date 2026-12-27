# r024b-ising-linear-lns — `04_aufhebung` Synthesis

- **Closed commit:** `07e6eb1` (code); `03_polemos` `RE-AUDIT #3` `PASS` (`0 BLOCKER / 0 MEDIUM / 0 NON-BLOCKING`)
- **Public ABI:** Additive `include/qising/solvers.h` (`QISING_ABI = 1`, `HYQ_ABI = 3` untouched, `0` bytes modified in `hyq`).

## Delivered Capabilities
1. **Invariant-$J$ Ising Linear Solver (`linsolver.cpp`):** `BALANCED_BINARY` (`2 <= B <= 53` exact dyadic) and `EQUAL_WEIGHT` (`B >= 1` exact ternary at `B = 2`), column equilibration, `x0`-frame warm-start validation, `SPD` Ritz vs `GENERAL` $A^T A$ least squares (incl. underdetermined $m < n$), pure discrete trust-region spin acceptance (`use_line_search = 0, flags = 0`), opt-in 1-D line search (`QISING_FLAG_LINE_SEARCH`), and `EXT_PHYSICAL_QPU` / `factored_cuda_sb` hooks.
2. **FP64 Reference Solver (`krylov_ref.cpp`):** `frexp`/`ldexp`-scaled PCG/CGLS (`NONE`/`JACOBI`/`IC0` Manteuffel shifts), `64 * DBL_EPSILON` Paige-Saunders floor, rollback divergence guard, honest `status = 1` on FP64-infeasible `bidiag35` (`>= 2^-27`).
3. **Discrete/$L_0$ LS (`discrete_ls.cpp`) & LNS Decomposer (`lns.cpp`):** Power-of-two scaling covering $(A, b, \sqrt{\lambda})$, zero-offset subproblem splice invariance, and `KSum`-verified 1-flip `descend()` polish.

## Audit Cycle Summary
- `AUDIT #1` (`def0616` -> `FAIL`, `eb1bd27`): caught `F1`–`F10` (`33/19`).
- `RE-AUDIT #1` (`35e7599` -> `FAIL`, `0426ca0`): `F1`/`F3`/`F5`/`F8`/`F9`/`F10` closed (`52/0`), caught `R1`–`R5` (`1/12`).
- `RE-AUDIT #2` (`3d4fe24` -> `FAIL`, `be17d41`): `R1`–`R5` closed, caught `RA2-1` Trap `#2` subspace mixing (`5/2`).
- `RE-AUDIT #3` (`07e6eb1` -> **`PASS`**, `0/0/0`): `RA2-1` removed; `52/0`, `0` sanitizer/leak errors across Air (`+UBSan`) and `laptop-01` (`ASan+UBSan+LSan`, `OMP 1==4`).

*(Note: `02_strike/output/check.md` header reflects the prior `3d4fe24` strike summary; `strike-report.md` and code `07e6eb1` carry the authoritative `RE-AUDIT #2` removal verified here.)*
