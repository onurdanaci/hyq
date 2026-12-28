# r027a Brief — C99 Circuit Cutting & Entanglement Forging Core (`include/hyq/cut.h`)

- **Assigned Strike Agent (`02_strike`):** `claude-opus-hitman`
- **Assigned Polemos Auditor (`03_polemos`):** `carbon` (fresh cold Gemini Carbon High — reciprocal!)
- **Header Pre-Flight Status:** **READY TO FREEZE** — `p027` **v2** accepts ALL `H1`–`H8`, §2 answers `1`–`8`, and §4 kill-gate pins from `p027-opus-redteam-review.md` verbatim (`22` C99 exports, `7` zero-pad LP64 structs: `72/80/48/80/88/104/72 B`, `clang -Wpadded -Werror` clean!).
- **Writable Scope:**
  - `include/hyq/cut.h` (additive; `#include`s `"core.h"`, `"opt.h"`, `"primitives.h"` only)
  - `alg/src/forge.c`, `alg/src/cut.c`, `alg/tests/test_cut.c`
  - `alg/Makefile`, `alg/CMakeLists.txt`, `Makefile`, `CMakeLists.txt` (wiring only; add `include/hyq/cut.h` to `Makefile` `header_check.stamp`!)
  - `runs/<run_id>/` and `agent_notebook/rounds/r027a-alg-cut-forge/02_strike/output/{strike-report.md,check.md}`
- **Read-Only / Frozen:** `include/hyq/{core,device,opt,compile,sim,alg}.h`, `py/hyq/_abi.py`, `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `ising/`, `py/`, `wiki/`.

## Authoritative Inputs (<= 5 files)
1. `agent_notebook/proposals/p027-circuit-cutting-forging-blueprint.md` (v2, authoritative spec — **exact `include/hyq/cut.h` header, pinned Schmidt table, `H1`–`H8`, kill gates `G1`–`G5`, `G8`**)
2. `include/hyq/core.h`, `include/hyq/opt.h`, `include/hyq/primitives.h`
3. `_shared/honesty-rules.md` & `_shared/traps.md`
4. `_tools/check_boundaries.py` (already updated to firewall `cut.h`)

*Do NOT load:* `ising/`, `py/qising/`, `wiki/`, or old round folders.

## Key Requirements (`H1`–`H8` + Multi-Cut `K >= 3`, `k_cuts >= 2`)
1. Implement `include/hyq/cut.h` verbatim from `p027` v2 (`22` exports, `0` implicit padding, pinned per-gate Schmidt decomposition table with `r = 0` identity-dressed branch order).
2. Implement `alg/src/forge.c` (Track a): Schrödinger (`SM.3` entangling + `4^d` product-state, odd-`p` & single-subsystem skip, `bitstrings_B_optional` per `H3`, duplicate bitstring rejection per `H8`), classical Jacobi solver (`SM.10`, noisy winner's-curse flag `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS`), `SM.2` Heisenberg forging (`H7`: NO `shots == 0` when `shots_per_group > 0`; deterministic largest-remainder proportional stratification default + `copysamples` opt-in), and `hyq_forge_vqe_new`.
3. Implement `alg/src/cut.c` (Track b + mux): arbitrary `K`-block partitions (`2 <= K <= n`), integer `sum log2(S_g)` exact `hyq_cut_auto_partition` (`S(n, K) <= 2^20`, else `HYQ_E_UNSUPPORTED`), Phased-Pauli Appendix A cut-local Hadamard tests (`0` Toffolis in `hyq_cut_plan_subcircuit_new`), `hyq_cut_eval_matrix_element` via `hyq_prim_matrix_element_pauli_new` (`CTRL_BOTH`, `H6`), exact body-width QWC tails + `(k, i|_k, j|_k, O_k, REAL/IMAG)` dedup + contiguous body-tail runs, covariance-aware `variance`, `hyq_cut_check_trace_psd` (`104 B` `H4` report, relative `-1e-13 * gram_max_eigval` exact check, tri-state `is_psd`), Murris Ch. 4 3-class param block-coordinate optimizer (`Sub`, `Sign`, `Homotopy`, per-param version-counter cache invalidation), and `hyq_cut_mux_backend_new` (summed `quote()`, whole body-group routing per `H2`, partial spend logged in `error()`).
4. Write `alg/tests/test_cut.c` covering kill gates `G1`, `G2`, `G2'`, `G3.1`–`G3.3`, `G4.1`–`G4.3`, `G5` (8Q `K=4, k_cuts=3` `Vanilla`/`Sub`/`Sign`/`Homotopy`), `G8` (sanitizers, scale invariance, traps, hostile replies, mux atomicity & partial spend, `check_boundaries.py`, `links.py`, `0` banned words), multi-cut `k = 1, 2, 3` / `K = 2, 3, 4` exact parity (`<= 1e-12`), and run across `Air` (UBSan + Guard Malloc), `laptop-01` (GCC ASan+UBSan+LSan + `compute-sanitizer`), and `laptop-02` (clang ASan+UBSan). Never touch `snellius`.

## Outputs
- `agent_notebook/rounds/r027a-alg-cut-forge/02_strike/output/{strike-report.md,check.md}` (`pass` or `fail: <why>`).
- Commit and push to `origin/main` (do NOT touch pre-existing dirty `.gitkeep`s).
