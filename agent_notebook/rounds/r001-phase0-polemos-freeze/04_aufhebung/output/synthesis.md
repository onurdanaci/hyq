# r001 `04_aufhebung` Synthesis — Phase 0 Headers Frozen at `HYQ_ABI = 3`

**Date:** 2026-12-23 · **Owners:** Orchestrator (Neon) + Carbon (High) + Human Project Owner (approved all 3 items) · **Closing Commit Audited:** `6ade1a6` (`03_polemos/output/check.md` = `pass`)

## 1. Header Freeze Decision (Owner Approved)
- **`include/hyq/*.h` is FROZEN at `HYQ_ABI = 3`** (`core.h`, `device.h`, `compile.h`, `sim.h`, `opt.h`, `alg.h`).
- Any subsequent change to `include/hyq/*.h` requires an approved proposal in `agent_notebook/proposals/`.

## 2. Resolved Thesis / Antithesis Clash
- **ABI / Header Blockers Closed:**
  - **H1:** Appended `int (*quote)(void *self, const hyq_request *req, hyq_cost *out);` to `hyq_backend` (`NULL` defaults to `nitems` circuits + overflow-checked shot sum).
  - **H2:** Added `uint64_t seed` to `hyq_compile_options` and `uint64_t twirl_instance` to `hyq_compile_fn` / `hyq_compiler_run` (`0` = identity dressing; `>= 1` = keyed random twirl realization).
  - **H3:** Added `HYQ_FLAG_ZNE_FALLBACK = 1u << 4`; pinned `HYQ_ECR` matrix, out-of-range qubit/`(x|z)` → `HYQ_E_ARG`, failed-item NULL-payload contract, `hyq_cost.{two_qubit_gates, seconds}`, `HYQ_PAULI_ROT` banned from `native_mask`/`hyq_native`, and `hyq_native *out` lifetime.
  - **R2:** Bumped `HYQ_ABI` `2 → 3` (stale `abi = 2` rejected with `HYQ_E_ARG`).
- **`core/` Defects Closed:** C1–C13, Carbon's 7 ABI/math traps (`ctypes` `quote` field, `readout_fix` sub-request quote expansion, `record`/`replay` quote delegation + peek buffer, cancellation-free closed-form Prony + analytical Jacobian, `HYQ_REF_MAX_SHOTS`, unified Z-basis Welford batch, nested `splitmix64`), and **R1** (post-run `acc > max_*` budget guard returning `HYQ_E_BUDGET` before `alg->feed`).
- **Permanent Regressions Folded:** `core/tests/test_polemos.c` (33 adversarial probes), `core/tests/run_polemos.sh`, `core/tests/test_core.c` (`test_restrike_regressions`), and `core/tests/test_ctypes_parity.py`.

## 3. Four-Machine Cross-Compiler Verification (`6ade1a6`)

| Machine / Toolchain | Strike Suite | `run_polemos.sh` |
|---|---|---|
| MacBook Air (Apple clang 15, UBSan + Guard Malloc) | `make test` pass | **33 hold, 0 broken** |
| `laptop-01` (Linux GPU laptop, Ubuntu 22.04, GCC 11.4 ASan) | `make test-asan` pass | **33 hold, 0 broken** |
| `laptop-02` (MacBook Pro, Apple clang 21 ASan) | `make test-asan` pass | **33 hold, 0 broken** |
| `alice3` (EasyBuild GCC 14.3.0 ASan) | `make test-asan` pass | **33 hold, 0 broken** |

## 4. Traps, Fleet Roles, Cleanup & Non-Blocking Advisories
- **Traps logged:** Appended **#19–#23** (Opus A3 items) to [_shared/traps.md](../../../../../_shared/traps.md).
- **Fleet cards confirmed:** Updated [_shared/fleet/laptop-01.md](../../../../../_shared/fleet/laptop-01.md) (Linux GPU laptop, Ubuntu 22.04, GCC 11.4 ASan) and [_shared/fleet/laptop-02.md](../../../../../_shared/fleet/laptop-02.md) (MacBook Pro, Apple clang 21 ASan) to `status: active`.
- **Cleanup:** Deleted stray untracked `.yq_work/` directory from workspace root.
- **Root build isolation:** Added `foreach(_hyq_sub compile sim opt alg)` auto-loader to root `CMakeLists.txt` so parallel Phase 1 strikes never touch shared root build files.
- **Non-blocking advisories deferred (no header change):**
  - **A1:** Feed the last paid-for reply before returning `HYQ_E_BUDGET` when `max_seconds` trips (while keeping quote-breaching `max_circuits`/`max_shots` rejected before `feed`).
  - **A2:** Optional `error()` / diagnostic note when a backend under-quotes yet stays within budget.

## 5. Spawned Parallel Phase 1 Rounds (Assigned to Claude Opus Hitman)
- `r002-compile-qiskit-spike` (`compile/` — 6-step pass pipeline, affine CSR angles, QASM3 export, Qiskit C `2.6.3` linkage spike)
- `r003-sim-pauli-engine` (`sim/` — `PTM_PAULI`, `DENSITY_MAT`, `NATIVE_SV`, exact noise math, WHT sampling)
- `r004-opt-spsa-gn` (`opt/` — ask/tell SPSA, augmented Householder QR damped Gauss-Newton, stubbed CMA-ES/COBYLA)
