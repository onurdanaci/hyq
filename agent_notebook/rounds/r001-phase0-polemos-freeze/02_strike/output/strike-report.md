# Phase 0 Strike Report (`r001`) — C99 Public Headers & `libhyq_core`

## Measured Results (`runs/20261223T121356Z-local-core-c99-ubsan-ctypes`)

- **Header Purity:** All 6 headers in `include/hyq/*.h` compiled with zero warnings under both `clang -std=c99 -pedantic -Wall -Wextra -Werror` and `clang++ -std=c++17 -Wall -Wextra -Werror`.
- **Budget & ID Guards (`core/src/hyq_run.c`):** Pre-request circuit and shot budgets halted execution *prior* to exceeding requests (`HYQ_E_BUDGET` at 3/6 circuits and 500/600 shots); wrong `request_id` rejected immediately (`HYQ_E_BACKEND`).
- **Deterministic Checkpointing (`core/src/wrappers.c`):** 6-step shot-sampled hybrid run interrupted after 4 steps (`HYQ_LOG_V2` `%a` hex-float format) and resumed via `hyq_replay_new` matched uninterrupted 6-step trajectory **bit for bit** (`memcmp == 0`).
- **Mitigation Wrappers (`zne` & `readout_fix`):** 3-fold (`1, 3, 5`) Richardson ZNE recovered exact quadratic zero-noise limit to `< 1e-12` and refused `HYQ_COUNTS` (`HYQ_E_UNSUPPORTED`). Asymmetric 2-qubit readout tensor inversion (`u = [0.03, 0.05]`, `d = [0.08, 0.02]`) recovered exact `<1.2 Z0 Z1 - 0.5 Z0>` to `< 1e-12` while inflating variance.
- **Reference Simulator (`core/src/ref_sim.c`):** All 18 logical gates (`HYQ_H`..`HYQ_PAULI_ROT`, including 3-angle `HYQ_U3`, `HYQ_ECR`, `HYQ_RZZ`) preserved unitarity (`|<psi|psi> - 1| < 1e-13`), shared body evolution across adjacent `tail` items (`5` 2Q equivalents billed once across 3 items), and passed 40,000-shot chi-squared goodness-of-fit.
- **C vs. Python `ctypes` Driver Parity:** Bitwise equal IEEE-754 binary64 outputs across 8 feedback steps x 2,048 shots/step (`core/tests/test_ctypes_parity.py`).
- **Sanitizers & Boundaries:** UBSan (`-fsanitize=undefined`) clean exit `0`; `_tools/check_boundaries.py` verified zero forbidden `#include`s and zero domain words.
- **Calibration Profiles:** `synthetic-heron-14q` (`CZ, SX, RZ, X, RZZ`) and `synthetic-eagle-14q` (`ECR, SX, RZ, X`) stamped and verified CP-positive (`L1 <= 1`, `L2 <= 1`) in [runs summary](../../../../../runs/20261223T121356Z-local-core-c99-ubsan-ctypes/summary.md).

## What Was Not Tested Here (Handed to `03_polemos`)
- Full `-fsanitize=address` (`make test-asan`) outside the macOS Seatbelt malloc-zone sandbox (run directly in VS Code terminal or on `laptop-01`).
- Hostile malformed log files, 16-qubit max-capacity boundary, and 0-item empty batch edge cases (left for Claude Opus Hitman's adversarial `03_polemos` strike).

---

## Re-Strike Addendum (2026-12-23 — Post-Opus `03_polemos` `fail:`)

Resolved every finding from [audit.md](../../03_polemos/output/audit.md) (**H1–H3**, **C1–C13**, minor findings) plus Carbon (High)'s 7 additional ABI/math traps:

### Public Header Changes (Pre-Freeze — Needs Owner + Opus Sign-Off)
- **`include/hyq/core.h`:**
  - **H1:** Appended `int (*quote)(void *self, const hyq_request *req, hyq_cost *out);` at the end of `hyq_backend` (offset 40; `NULL` defaults to `nitems` circuits + overflow-checked shot sum).
  - **H3 / C9:** Added `HYQ_FLAG_ZNE_FALLBACK = 1u << 4`; pinned `HYQ_ECR` matrix, out-of-range qubit/`(x|z)` -> `HYQ_E_ARG`, `hyq_result.status < 0` NULL-payload contract, `hyq_cost.two_qubit_gates` / `seconds` definitions, and `hyq_zne_new` sorted-fold / 3-point equal-spacing rules.
- **`include/hyq/device.h` & `include/hyq/compile.h`:**
  - **H2:** Added `uint64_t seed;` to `hyq_compile_options` (offset 40, 48 bytes total, zero padding) and `uint64_t twirl_instance` parameter to `hyq_compile_fn` and `hyq_compiler_run` (`0` = identity dressing for exact 15-rate PTM; `>= 1` = keyed random twirl realization).
  - **H3:** Forbidden bit `HYQ_PAULI_ROT` (17) and bits `>= 18` in `hyq_hardware.native_mask`; pinned `hyq_native` lowering and `*out` lifetime.

### `core/` Fixes & Carbon-Vetted Traps
- **`core/src/hyq_run.c`:** Pre-request `backend->quote` (H1), reject `isnan`/`< 0` `max_seconds` and `!isfinite`/`< 0` `cost.seconds` (C11), overflow-safe subtraction budget checks and accumulator overflow guards (C10).
- **`core/src/wrappers.c`:**
  - `record`: delegated `quote`; validates `rep` shape/id; logs `0 0 0` payload counts for `status < 0` items without dereferencing payload pointers (C1).
  - `replay`: 1-record `REQ` peek buffer so `replay_quote` preserves exact budget boundaries on logged and fallback steps; strict `kind`/shape validation (C8); overflow-safe `replay_grow_*` and `nobs`/`nkeys`/`nstate` checks (C3); failed items stay NULL-payload.
  - `zne`: sorts `folds` ascending before spacing/weight calculation; rejects `EXP_ASYMPTOTIC` unless `nfolds == 3` equally spaced (C9); replaced finite-difference Prony with cancellation-free closed-form `phi`/`dphi` (with Taylor branch for `eps < 1e-3`) + analytical Jacobian + exact noiseless constant case; sets `HYQ_FLAG_ZNE_FALLBACK` on fallback; overflow-safe fold multiplication (C5); composed `zne_quote`.
  - `readout_fix`: rejects non-finite/NaN calibrations (C12); rejects out-of-range Pauli bits with `HYQ_E_ARG` (C7, no `1ULL << 64` UB); propagates `status < 0` sub-items without dereferencing `mean`/`var` (C2); factored `ro_build_subreq` so `ro_quote` expands non-diagonal sub-terms identically to `ro_run`.
- **`core/src/ref_sim.c`:**
  - Unified `ref_validate_item_and_shots` shared by `ref_quote` and `ref_run` with `#define HYQ_REF_MAX_SHOTS (1ULL << 30)` and strict range checking (no silent bit masking, C6).
  - Replaced `malloc(shots * 8) + qsort` in `HYQ_COUNTS` with $O(2^n)$ histogram `calloc(dim, sizeof(uint64_t))` (C4).
  - Single shared Z-basis Welford draw loop across all all-Z observables (`1x` shots, no synthetic flag); non-diagonal non-identity terms draw Bernoulli samples, bill per term, and set `HYQ_FLAG_SYNTHETIC_SHOTS` (C13).
  - Nested `splitmix64(splitmix64(seed) ^ req_id)` RNG mixing.
- **Tests & Docs:** Added `("quote", QUOTE_FN)` to `core/tests/test_ctypes_parity.py` (`HyqBackend._fields_`); added 4 re-strike regression tests in `core/tests/test_core.c` (including `record(zne)`/`replay(zne)` quote budget boundaries, `HYQ_FLAG_ZNE_FALLBACK`, tiny-`|d1|` Prony analytical variance, and `readout_fix(ref_sim)` `quote == run` shot billing). Updated `_shared/abi-rules.md` and `map/` cards.

### Measured Re-Strike Verification
- `make test` (Apple clang 15, macOS arm64): exit `0` — all 6 headers C99 & C++17 clean, `test_core` & `test_core_ubsan` passed, `ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step)`, `_tools/check_boundaries.py`: `pass`.
- `sh core/tests/run_polemos.sh` (UBSan `-fno-sanitize-recover=all` + macOS Guard Malloc): exit `0` — **`polemos probes: 24 hold, 0 broken`**.
- `python3 -I _tools/links.py`: exit `0` — `92 files, 166 links and inputs checked, 0 broken`.
- `python3 _tools/check_boundaries.py`: exit `0` — `pass`.
- *Linux ASan (`alice3`, `module load ALICE/default GCC/14.3.0`, real `-fsanitize=address,undefined`):*
  - `make CC=gcc CXX=g++ test-asan`: exit `0` — `ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.`, `ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step)`, `_tools/check_boundaries.py`: `pass` ([run summary](../../../../../runs/20261223T153434Z-alice-restrike-test-asan-gcc14/summary.md)).
  - `CC=gcc POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh`: exit `0` — **`polemos probes: 24 hold, 0 broken`** ([run summary](../../../../../runs/20261223T153446Z-alice-restrike-polemos-asan-gcc14/summary.md)).
- *macOS note:* Apple clang 15 ASan runtime still aborts at init on Darwin 27 even on an empty `int main(){}`; Linux ASan gate is now satisfied on `alice3`.

---

## Re-Strike #2 Addendum (2026-12-23 — Post-Opus Re-Audit #1 `59545a3`: R1 + R2)

- **R1 (`core/src/hyq_run.c`):** Added post-run billed budget check (`acc.circuits > max_circuits`, `acc.shots > max_shots`, `acc.seconds > max_seconds` → `HYQ_E_BUDGET` before `alg->feed`), preserving exact budget-edge runs (`1200 == 1200`).
- **R2 (`include/hyq/core.h`, `core/tests/test_ctypes_parity.py`, `_shared/blueprint.md`):** Bumped `HYQ_ABI` from `2` to `3` after `hyq_backend::quote` and `hyq_compile_fn::twirl_instance` layout changes.
- **Regression (`core/tests/test_core.c`):** Verified `HYQ_ABI == 3` and that a stale `abi = 2` backend is rejected by `hyq_run` with `HYQ_E_ARG`.

### Measured Re-Strike #2 Verification
- **macOS (Apple clang 15):** `make test` exit `0` (`test_core`, `test_core_ubsan`, `ctypes parity: BITWISE EQUAL`, `check_boundaries.py: pass`); `sh core/tests/run_polemos.sh` exit `0` — **`polemos probes: 33 hold, 0 broken`** (`run_lying_quote` → `status -5`).
- **`alice3` (`module load ALICE/default GCC/14.3.0`, ASan + UBSan):**
  - `make CC=gcc CXX=g++ test-asan`: exit `0` ([run summary](../../../../../runs/20261223T154420Z-alice-restrike2-test-asan-gcc14/summary.md)).
  - `CC=gcc POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh`: exit `0` — **`polemos probes: 33 hold, 0 broken`** ([run summary](../../../../../runs/20261223T154426Z-alice-restrike2-polemos-asan-gcc14/summary.md)).
