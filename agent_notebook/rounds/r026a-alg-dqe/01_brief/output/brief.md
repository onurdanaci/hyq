# r026a Brief — Dissipative Quantum Eigensolver (`include/hyq/dqe.h`, `alg/src/dqe.c`)

- **Assigned Strike Agent (`02_strike`):** `claude-opus-hitman`
- **Assigned Polemos Auditor (`03_polemos`):** `carbon` (fresh cold Gemini Carbon High — reciprocal!)
- **Writable Scope:**
  - `include/hyq/dqe.h` (new additive header; `#include`s `"core.h"` and `"primitives.h"` only)
  - `alg/src/dqe.c`, `alg/tests/test_dqe.c`, `alg/Makefile`, `CMakeLists.txt`, root `Makefile` (wiring `dqe.c` into `libhyq_alg` & `libhyq.{dylib,so}` only)
  - `runs/<run_id>/` and `agent_notebook/rounds/r026a-alg-dqe/02_strike/output/{strike-report.md,check.md}`
- **Read-Only / Frozen (DO NOT EDIT):** `include/hyq/{core,device,opt,compile,sim,alg}.h`, `py/hyq/_abi.py`, `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `ising/`, `py/qising/`, `wiki/`.

## Authoritative Inputs (<= 6 files)
1. `agent_notebook/rounds/r026a-alg-dqe/01_brief/dqe_blueprint.md` — complete mathematical derivations, exact `hyq_op` circuits, exact `include/hyq/dqe.h` (`9` exports, `128 B` & `88 B` LP64 structs), kill gates `G1`–`G7`, and 8 open red-team challenges.
2. `include/hyq/core.h` & `include/hyq/primitives.h`
3. `alg/src/ex_internal.h` (reuse `hyq__ex_tail`, QWC clique helpers, content-hash helpers)
4. `_shared/honesty-rules.md` & `_shared/traps.md`
5. `_tools/check_boundaries.py` (already updated to firewall `dqe.h`)

*Do NOT load:* `ising/`, `py/qising/`, `wiki/`, or old round folders.

## Implementation Order
1. Implement `include/hyq/dqe.h` exactly matching `dqe_blueprint.md` §4.1 (`ABI_BLOCKER_DETECTED: NO`; zero edits to `HYQ_ABI = 3` headers).
2. Implement `alg/src/dqe.c`:
   - **Mode A (`HYQ_DQE_LINDBLAD`):** Ding–Chen–Lin (2024) quadrature-filtered single-ancilla Lindbladian cooling (`ERF` & `GAUSSIAN` filters, auto-Nyquist `ds`, Strang & first-order telescoped time-walks, 3-op ancilla-rotated jump node, unrolled `n + R` bath ancillas, optional `coherent_drift`, turnaround merging).
   - **Mode B (`HYQ_DQE_LOCAL`):** Cubitt (2023) weak-measurement local-projector DQE (zero-Trotter-error 3-op dilation per term, sweep-boundary checkpoints, support-qubit cycling).
   - **Checkpoints & Evaluation:** `PROGRESSIVE` (early-stop + `hyq_run` `quote`), `BATCH_ALL`, `FINAL_ONLY`, QWC tail-width invariant (`tail->nqubits == body->nqubits`), zero-extra-shot `measure_ancilla_jumps` (default `0` for `ReadoutFix(n_sys)` safety), strict validation & Traps `#8`/`#9`/`#19`/`#20`/`#30`/`#31`/`#34`/`#35`/`#38`/`#39`/`#40`/`#42`/`#47`/`#48`/`#49`.
3. Write `alg/tests/test_dqe.c` proving ALL kill gates `G1`–`G7` from `dqe_blueprint.md` §6.1–§6.2:
   - `G1`: 1Q analytic/Strang anchors (`<= 1e-12`), Mode B exact Kraus oracle (`<= 1e-12`, `n = 1..3`), Mode A `SPLIT_STRANG` `O(tau^2)` scaling (`>= 3.7x` per halving of `tau`) vs `SPLIT_FIRST` `O(tau)`.
   - `G2`: 2Q asymmetric TFIM exact zero-overlap excited eigenstate (`F_init <= 1e-30`) -> `F_gs >= 0.80`, `>= 92%` span closed, beats equal-budget unfiltered bath control by `>= 1.40`.
   - `G3`: 3Q frustrated XXZ triangle (`F_gs >= 0.85`, `E_6 <= -1.48`), 4Q frustrated `J1-J2` chain (`E_6 <= -2.45`, `F_gs >= 0.70`), 6Q monotonic run, Mode B frustration-free `|E - E_0| <= 1e-3` & frustrated pre-cooling `>= 70%`.
   - `G4`: `20,000`-shot QWC vs exact within `3.5 * report.error`, `HYQ_FLAG_EXACT == 0`, `hyq_budget` pre-flight stop, `energy_tol` early stop, `FINAL_ONLY == PROGRESSIVE` bitwise on exact backends.
   - `G5`: `NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT` parity (`<= 1e-11`), `TRAJECTORIES` (`<= 4 sigma`), noisy resilience under `hardware_configs/`, `ZNE` + `ReadoutFix(n_sys)` composition, and CUDA `RTX 3050 Ti` parity on `laptop-01` (if reachable; document clearly if skipped).
   - `G6`: `-std=c99 -Wall -Wextra -Werror -pedantic`, ASan/UBSan/LSan clean (`laptop-01` + `laptop-02`), UBSan + Guard Malloc clean (`Air`), CUDA `compute-sanitizer --tool memcheck` clean (`laptop-01`). Never touch `snellius`.
   - `G7`: `python3 -B _tools/check_boundaries.py` (`pass`), `python3 -I _tools/links.py` (`0 broken`), `0` banned words (`epanet|wntr|pump|molecule|orbital`), frozen `HYQ_ABI = 3` diff empty.

## Reciprocal Red-Team Note (Important!)
Challenge every assumption in `dqe_blueprint.md` §6.3 (8 open red-team questions: Trotter vs `O(tau^2)` crossover, conjugation/walk signs, non-commuting multi-term `A^(r)`, Nyquist aliasing, Rabi over-rotation, `N = n + M` overflow messages, frustrated-triangle limit cycles, `PROGRESSIVE` vs `FINAL_ONLY` shot cost). Log any flaw or deviation explicitly in `02_strike/output/strike-report.md` — Carbon-High will shred your code in `r026a/03_polemos`, and you will later shred Carbon-High's blueprint + `wiki/14` + Tutorial `4.16` in `r026c/03_polemos`!

## Outputs
- `agent_notebook/rounds/r026a-alg-dqe/02_strike/output/strike-report.md`
- `agent_notebook/rounds/r026a-alg-dqe/02_strike/output/check.md` (first line `pass` or `fail: <why>`)
- Commit and push to `origin/main` (do NOT touch pre-existing dirty `.gitkeep`s).
