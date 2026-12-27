# r024c-ising-cuda-kernels — `03_polemos` Adversarial Audit Log

## RE-AUDIT #1 (Final Verdict: **`PASS`** — `0 BLOCKER / 0 MEDIUM / 0 NON-BLOCKING`)

- **Auditor:** Carbon (High) (`0e9a6a33`, cold cross-vendor `research` review) + live dynamic verification by Orchestrator (Neon)
- **Target commits:** code `0f478de`, 3-host strike verification `8eccd41`
- **Verdict:** **`pass`** — All 9 Audit #1 findings (`RA-C1`–`RA-C9`) verified closed statically and dynamically with zero surviving ABI, memory, stream-0, numerical, or honesty violations.

### Dynamic Verification Matrix (`0f478de` via `git archive`)

| Host / Config | `polemos_r024c` (`P7.5=500k`) | `test_ising_*` | Sanitizers / Hygiene |
|---|---|---|---|
| Air (Apple Clang `15.0.0`, `USE_CUDA=0` stub + UBSan) | **2 passed, 0 failed** (`RC=0`) | `test_ising_cuda` stub `11/0` (`8eccd41`) | `0` UBSan errors; `header-check` clean; `43/43 qising_*` exports |
| `laptop-01` (RTX 3050 Ti `sm_86`, CUDA `12.4.99`, `USE_CUDA=1`) | **17 passed, 0 failed** (`RC=0`; `P7.5 TVD=0.0125 < 0.02`) | `core 542/0`, `solvers 266/0`, `cuda 53/0`, `embed 47/0` (`Max-Cut N=800`: BSB `30.1 ms`, DSB `33.3 ms`, `DIGEST cbb42c61b8d5cefd`) | `memcheck`: `0 errors, 0 bytes leaked`; `racecheck`: `0 hazards` (`8eccd41` run `20261227T145322Z`); `check_boundaries.py pass`; `0` `hyq` files touched |

### Closure Summary (`RA-C1`–`RA-C9`)
- **`RA-C1` (`BLOCKER` -> `CLOSED`):** `CUDA_PT` runs on `[-960, 960]` exponent window (`window_exp`) with `(mantissa, exp2)` `log2`-space beta ladder, swap-difference pairs, and Glauber heat-bath conditional Gibbs flips (exact `beta*dE -> 0` uniform limit `P3a TVD=0.0078`, `+Inf` zero-T limit `P3b 1000/1000`, `P2a`/`P2b TVD=0.0098`, `P2c` exact).
- **`RA-C2` (`BLOCKER` -> `CLOSED`):** Division-guarded `n*C*Rt <= INT32_MAX` & `C <= reads` (`P4 rc=-2 E_UNSUPPORTED`).
- **`RA-C3` (`BLOCKER` -> `CLOSED`):** `nr == 0` presolve-emptied models always enter `run_gpu` (`Air P1a`/`P1b rc=-2`, `laptop-01 P1c rc=-6 E_MEMORY`).
- **`RA-C4` (`BLOCKER` -> `CLOSED`):** `load_factored` normalizes by exact hollow coupler max (`P5`: explicit & factored both `status=0, iters=2, rel=0.000e+00`).
- **`RA-C5` (`MEDIUM` -> `CLOSED`):** FP64 window model `Hw` for `CUDA_PT` & host `polish()` (`P6a`/`P6b` both `16/16` vs `CPU_SA 16/16`).
- **`RA-C6` (`MEDIUM` -> `CLOSED`):** All host staging buffers declared before `Session S;` so `~Session()` synchronizes `S.stream` before any vector destructor runs.
- **`RA-C7` (`MEDIUM` -> `CLOSED`):** `test_gauge` runs pure GPU (`greedy_polish=0`) with random-spin control (`P7.2 exact=-139.7888` vs `rand64=-126.3181`).
- **`RA-C8` & `RA-C9` (`NB` -> `CLOSED`):** `Makefile` `test-qising` forwards `USE_CUDA=$(USE_CUDA)`; `qising_sample_hubo` enables CUDA in `OPTIMIZE` (Rosenberg quadratization); `std::lower_bound` transpose lookup.
- **Note on `qising_context_last_error`:** Retains prior error text across `QISING_OK`, matching POSIX-`errno` ABI contract in `include/qising/core.h:12-13`.

---

## Audit #1 History (`726dc60` / `9473bd4` — superseded)
- `FAIL` (`b88ab0f`): `4` `BLOCKER` (`RA-C1`–`RA-C4`), `3` `MEDIUM` (`RA-C5`–`RA-C7`), `2` `NB` (`RA-C8`–`RA-C9`); Air stub `0/2`, `laptop-01 sm_86` `9/8`.
