# `r021a-sim-gpu-cuda-py` — Carbon (High) `03_polemos` Audit Report (`0f1e81e..1e45488`)

- **Audited Commit:** `1e45488` (13 files, +4,075 / -57 lines; strike by Claude Opus Hitman)
- **Auditor:** Carbon (High) (`732c349b`) + Live 3-Host Fleet Verification by `Helium Fleet Runner` (`748c075e`) + idle `bench-gpu` (`task-3444`)
- **Verdict:** **`FAIL`** (`1 BLOCKER`, `1 MEDIUM`, `2 NON-BLOCKING`)
- **Frozen ABI & Scope:** Zero edits to `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa}.h` or `py/hyq/_abi.py`. `check_boundaries.py` (`pass`), `links.py` (`907 files, 1807 links, 0 broken`).

---

## 0. Live 3-Host Verification Matrix (`1e45488`, clean `git archive` at `/tmp/hyq_r021a_audit`)

| Suite | Air (macOS CPU stub) | `laptop-02` (macOS CPU stub) | `laptop-01` (RTX 3050 Ti `sm_86`, CUDA 12.4.99) |
|---|---|---|---|
| `make clean && make all && make test` | **PASS** | **PASS** | **PASS** CUDA |
| `make -C sim test` | **`48552/0`** | **`48552/0`** | *(covered by `test-gpu`)* |
| `make -C sim test-gpu` | **`10/0`** stub | **`10/0`** stub | **`29029/0`** (`69.1 s`, 26Q GHZ `1.336 s`) |
| `make -C sim bench-gpu` (idle GPU) | n/a | n/a | **`R021A G5 BENCH: PASS`** (`exit 0`, all 9 gates!) |
| `make -C sim test-gpu-memcheck` | n/a | n/a | **`6050/0`** (`21.2 s`, `0 bytes leaked`, `0 errors`) |
| `make test-py` / `test-draw` / `test-cal` / `test-qaoa` | `149/0` / `184/0` / `517+67` / `591+59` | `149/0` / `184/0` / `517+67` / `591+59` | `149/0` / `184/0` / `517+67` / `591+59` |
| `py/tests/test_gpu.py` | **`7/0`** stub | **`7/0`** stub | **`83/0`** CUDA (`scqt_again`) |
| `HYQ_CUDA=0` portability | n/a | n/a | **PASS** + **`7/0`** stub |

### Highlight `bench-gpu` Results (`NVIDIA GeForce RTX 3050 Ti Laptop GPU`, `sm_86`, `3895 MiB`, idle)
- **`NATIVE_SV`:** 22Q **`0.1265 s` GPU vs `10.4828 s` CPU (`82.86×` >= 8.0×)** · 26Q **`2.3029 s` (< 2.5 s)** (crossover ~9Q)
- **`PTM_PAULI`:** 12Q noisy twirled **`0.1622 s` vs `0.8557 s` (`5.27×` >= 1.8×)** · 13Q clean **`0.5907 s` vs `3.0127 s` (`5.10×` >= 1.8×)** · 13Q noisy **`0.6911 s` (`4.62×`)**
- **`SUPEROP_2N`:** 11Q **`0.0738 s` vs `47.486 s` `DENSITY_MAT` (`643.4×` >= 15×)** · 12Q noisy twirled **`0.2863 s` vs `0.8225 s` (`2.87×` >= 1.8×)** · `fold 5 / fold 1 = 1.017 <= 1.60` · 13Q **`1.2572 s` (`2.88×`)**
- **`TRAJECTORIES`:** 18Q 128-shot **`0.0331 s` (< 0.50 s, `6.02×`)** · 18Q 1024-shot **`0.3077 s` vs `0.7214 s` (`2.34×` >= 1.8×)** · 21Q **`0.2911 s` (`9.68×`)** · 24Q **`2.8448 s` (`3.83×`)** (crossover ~16Q)

*(Parity in `test-gpu`: `NATIVE_SV <= 6.495e-15`, `PTM_PAULI <= 2.220e-16`, `SUPEROP_2N <= 8.882e-16`, `276` noisy `COUNTS` bitwise equal, `TRAJECTORIES` worst `2.75 sigma` across `258` comparisons, `0` beyond `3.5 sigma`.)*

---

## 1. Findings Requiring Re-Strike #1

### `BLOCKER-01` — `hyq_gpu_accumulate` & `simulate()` / `gpu_traj_item()` / `traj_item()` fail to validate consistent active-qubit sets & layouts across `twirl_samples > 1` (CUDA global-memory heap buffer overflow + host OOB read + silent basis corruption)
- **Citations:** `sim/src/gpu_kernels.cu:937-958, 1326-1343`; `sim/src/hyq_sim.cpp:1354-1391, 1464-1481`; `sim/src/trajectories.hpp:611-626`.
- **Root Cause:**
  1. `hyq_gpu_accumulate` grows `g->acc` ONLY when `smp == 0`, while `m` on `smp > 0` is computed from the **new** `g->n` / `g->kind` written by the preceding `hyq_gpu_ptm_run` / `hyq_gpu_superop_run`. `hyq_gpu_ctx` tracks neither `acc_kind`, `acc_n`, nor `acc_smp`, and never checks `g->acc.cap >= m * sizeof(double)`.
  2. An untrusted `hyq_compile_fn` that varies active qubits or layout across `twirl_instance`s (e.g. `smp == 0` on 3 physical qubits `{0,1,2}` and `smp == 1` on 4 physical qubits `{0,1,2,3}`) passes 100% of `get_plan()` validation and launches `k_add` reading/writing **1,536 bytes out-of-bounds** in CUDA global memory (`Invalid __global__ read/write`).
  3. On CPU `simulate()`, `smp == 0` (`n=4`) + `smp == 1` (`n=3`) reads `192` complex128 entries past `one.v`. Even when `n` matches, differing `p->act` or `p->layout` across `smp > 0` silently sums misaligned qubit bases in `simulate()`, `gpu_traj_item()`, and `traj_item()`.
- **Minimal Fix:**
  1. Track `acc_kind, acc_n, acc_smp, acc_ns` in `hyq_gpu_ctx` (reset `acc_kind = 0` on `cufail` and after `smp == ns - 1`); on `smp > 0`, require `g->acc_kind == kind && g->acc_n == n && g->acc_ns == ns && g->acc_smp == smp && g->acc.p && g->acc.cap >= m * sizeof(double)`, else fail with `HYQ_E_ARG`.
  2. In `simulate()`, `gpu_traj_item()`, and `traj_item()`, save `act0 = p->act, lay0 = p->layout` at `smp == 0` and enforce `p->act == act0 && p->layout == lay0` for `smp > 0` (else return `HYQ_E_BACKEND`).
  3. Add a regression test in `sim/tests/test_gpu.c` using a mock `hyq_compile_fn` that varies active qubits / layout across `twirl_instance`s when `twirl_samples = 2`, asserting clean `HYQ_E_BACKEND` without corruption on both `PTM_PAULI`/`SUPEROP_2N` and `TRAJECTORIES`.

### `MEDIUM-01` — `sim/tests/test_gpu.c` live `26Q` exhaustion test `G4(b)` hardcodes `bs[8]` (`8 GiB` cap)
- **Citation:** `sim/tests/test_gpu.c:601, 611-627`.
- **Root Cause:** On any GPU with `>= 9 GiB` free VRAM (e.g., 12/16/24 GiB RTX, ALICE/DelftBlue A100/H100), all 8 `1 GiB` `26Q` backends succeed and `first_fail` stays `-1`, causing a false test failure.
- **Minimal Fix:** Query `hyq_gpu_query(0, &inf)` and dynamically size `max_b = (int)(inf.free_vram_bytes >> 30) + 3` (or fall back to `hyq_gpu__set_vram_limit_for_test` when `free_vram_bytes > 16 GiB`).

### Non-Blocking Notes (`NON-BLOCKING-01..02`)
1. `NON-BLOCKING-01` (`py/hyq/gpu.py:111-118, 124-139`): validate `device_id`, `method`, `seed`, and `**sim_options` *before* calling `_require_device` so bad Python arguments raise `ValueError`/`TypeError` on CPU-only builds too.
2. `NON-BLOCKING-02` (`sim/src/sim_gpu_iface.h:59-125`): optionally mark the 17 internal `hyq_gpu_*` declarations `__attribute__((visibility("hidden")))`.

---

## 2. Re-Strike #1 Pass Gate
Fix `BLOCKER-01` and `MEDIUM-01` (plus `NON-BLOCKING-01/02` optionally), add the cross-twirl regression test in `sim/tests/test_gpu.c`, re-verify `test-gpu`, `test-gpu-memcheck`, `test_gpu.py`, `HYQ_CUDA=0`, and CPU-only macOS builds.

---

## RE-AUDIT #1 (`128ccc5..b96c14f`) — **`PASS`**

- **Auditor:** Carbon (High) (`732c349b`) — cold read-only code audit
- **Fleet Verification:** Helium Fleet Runner (`748c075e`) — clean `git archive b96c14f` across `Air`, `laptop-02`, and `laptop-01` (`HYQ_CUDA=0` + RTX 3050 Ti CUDA)
- **Findings Remaining:** `0 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING`

| ID | Resolution in `b96c14f` | Status |
|---|---|---|
| `BLOCKER-01` | `TwirlShape` (`act == act0 && layout == layout0`) in `cost_of`, `simulate`, `gpu_traj_item`, and `traj_item` (`hyq_sim.cpp:1105-1111, 1360-1367, 1425-1432, 1483-1490`; `trajectories.hpp:613-620`) + `hyq_gpu_accumulate` state machine (`gpu_kernels.cu:918-920, 940-941, 1330-1363`) + `R1` tests (`test_gpu.c:662-754`, verified under `compute-sanitizer`). | **RESOLVED** |
| `MEDIUM-01` | `G4(b)` dynamically sizes `maxb = (int)(inf.free_vram_bytes >> 30) + 3` (`test_gpu.c:616-660`), skipping physical exhaustion cleanly above `60 GiB` free VRAM with zero leaks. | **RESOLVED** |
| `NON-BLOCKING-01` | `py/hyq/gpu.py:99-140` validates `device_id`, `method`, `seed`, and `**sim_options` before `_require_device` (`test_gpu.py:130-136`, `12/12` stub checks + adversarial probes). | **RESOLVED** |
| `NON-BLOCKING-02` | `HYQ_GPU_INTERNAL` hidden visibility in `sim/src/sim_gpu_iface.h:25-31, 46-130`; `nm -D` on `laptop-01` (`libhyq.so`) and `nm -gU` on `Air` (`libhyq.dylib`) export zero internal `sim_gpu_iface.h` C API symbols. | **RESOLVED** |

### Independent 3-Host Verification (`b96c14f`)

| Host | `make test` | `test-gpu` | `memcheck` | `test-asan` | `py` / `draw` / `cal` / `qaoa` | `py/tests/test_gpu.py` |
|---|---|---|---|---|---|---|
| `Air` (`HYQ_CUDA=0`) | PASS | `10/0` | n/a | n/a | `149/0` / `184/0` / `517+67` / `591+59` | `12/0` |
| `laptop-02` (`HYQ_CUDA=0`) | PASS | `10/0` | n/a | n/a | `149/0` / `184/0` / `517+67` / `591+59` | `12/0` |
| `laptop-01` (`HYQ_CUDA=0`) | PASS | `10/0` | n/a | n/a | `149/0` / `184/0` / `517+67` / `591+59` | `12/0` |
| `laptop-01` **CUDA `sm_86`** | PASS | **`29,092/0`** (`35.1 s`) | **`6,112/0`, 0 errors, 0 leaks** | **`48,552/0`** | `149/0` / `184/0` / `517+67` / `591+59` | **`83/0`** (`scqt_again`) |
