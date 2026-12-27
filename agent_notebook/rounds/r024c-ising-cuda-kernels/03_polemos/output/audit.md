# r024c-ising-cuda-kernels — `03_polemos` Adversarial Audit #1

- **Auditor:** Carbon (High) (`0e9a6a33`, cold cross-vendor `research` review) + live dynamic verification by Orchestrator (Neon)
- **Target commits:** code `726dc60` (re-verified post-`r024b` at `d017324`), strike report & 3-host run records `9473bd4`
- **Verdict:** **`fail`** — **4 BLOCKER (`RA-C1`–`RA-C4`)**, **3 MEDIUM (`RA-C5`–`RA-C7`)**, **2 NON-BLOCKING (`RA-C8`–`RA-C9`)**
- **Reproducer:** `polemos_r024c.c` (1,070 lines, strict C99, `/Users/odanaci/.gemini/antigravity/brain/22fb4b84-a5a3-42a8-a1ca-fe0a3137d83c/scratch/polemos_r024c.c`)

## Dynamic Test Matrix (`9473bd4` via `git archive`)

| Host / Config | `polemos_r024c.c` Result | Hygiene / Determinism |
|---|---|---|
| Air (Apple Clang `15.0.0`, `USE_CUDA=0` stub + UBSan) | **0 passed, 2 failed** (`RC=1`, 0 UBSan errors: `P1a`, `P1b`) | `header-check` clean; `40/40 qising_*` exports |
| `laptop-01` (RTX 3050 Ti `sm_86`, CUDA `12.4.99`, `USE_CUDA=1`) | **9 passed, 8 failed** (`RC=1`: `P1c`, `P3a`, `P3b`, `P4`, `P5`, `P6a`, `P6b`, `P7.5`*) | `40/40 qising_*` exports; `check_boundaries.py pass`; `links.py 1498/2892/0`; `0` `hyq` files touched |

\*`P7.5` (`TVD=0.0210` at `N=10, beta=0.85, chains=37, Rt=7, reads=200k`) is **NOT** a `CUDA_PT` bug — exact IID finite-sample floor for that weakly coupled 10-spin model is `E[TVD_iid] = 0.0205` (`tau_int ~ 1.05`); raise `reads` to `500k` on re-audit (`~0.013`).

## Confirmed Findings Ledger

| ID | Severity | Location (`path:line`) | Live Reproducer & Measured Discrepancy | Required Fix |
|---|---|---|---|---|
| **`RA-C1`** | **`BLOCKER`** | `ising/src/gpu_ising.cu:847-860, 751-754` | `P3a` (`J=+-1e-320, beta=1e-10`): `CPU_SA rc=0` vs `CUDA_PT rc=-3 (E_NUMERIC)`; `P3b` (`J=-1e307, beta=100`): `CPU_SA rc=0` vs `CUDA_PT rc=-3` (`"CUDA_PT beta ladder is not finite in FP64 at this coefficient scale"`). Also wide finite `(blo, bhi)` overflows `bhi/blo` to `+Inf` (`betas[1..Rt-2]=+Inf` or `0*Inf=NaN`), killing/inverting swaps (`P2a=0.0067`/`P2b=0.0056` only passed because isolated 4-spin top replica `Rt-1` equilibrated alone!). | Window-scale `CUDA_PT` (`[-960, 960]` per `samplers_cpu.cpp:scale_exp`), build geometric ladder in `log2` space (`samplers_cpu.cpp:261`), handle underflowed/overflowed effective $\beta \Delta E$ cleanly (`0` -> uniform, `+Inf` -> $\Delta E \le 0$) with finite monotonic `betas`. |
| **`RA-C2`** | **`BLOCKER`** | `ising/src/gpu_ising.cu:837-840, 903` | `P4` (`n=16384, reads=1, chains=2^30, Rt=2^20` in `SAMPLE_DIST`): `n * M = 2^64` triggers signed `int64_t` overflow UB and wraps to `0 <= INT32_MAX` right past the `E_UNSUPPORTED` guard (`got rc=-6 E_MEMORY` instead of `-2 E_UNSUPPORTED`). | Clamp `C <= reads` in `SAMPLE_DIST` (matching `samplers_cpu.cpp:477`) and guard `Rt > INT32_MAX / C \|\| n > INT32_MAX / (C * Rt)` via division before multiplying. |
| **`RA-C3`** | **`BLOCKER`** | `ising/src/samplers_cpu.cpp:749-751`, `ising/src/gpu_ising.cu:1005` | **Air (`USE_CUDA=0`):** `P1a` (`qising_sample_bqm`, `CUDA_DSB`, `use_presolve=1`) & `P1b` (`qising_solve_binary_least_squares_csr`, `CUDA_DSB`) both returned `rc=0 (QISING_OK)` with `reported_backend=4 (CUDA_DSB)` instead of `E_UNSUPPORTED (-2)`! **`laptop-01` (`USE_CUDA=1`):** `P1c` with `vram_limit=64B` returned `rc=0, flags=0x1` instead of `E_MEMORY (-6)`. | Never short-circuit `nr == 0` around `run_gpu`; validate device presence, backend/mode options, and `vram_check` before returning on `n == 0`. |
| **`RA-C4`** | **`BLOCKER`** | `ising/src/gpu_ising.cu:249-258, 285` | `P5` (`8x8` identity, `SPD`, `PRECOND_NONE`, `EQUAL_WEIGHT`, `B=1`, `use_line_search=1`, `CUDA_DSB`, `polish=0`): `explicit` converged (`status=0, iters=2, rel=3.039e-16`) while `factored` stalled (`status=1, iters=4, rel=5.477e-01`) because `load_factored` normalized by un-hollowed `M_pp w_0^2` instead of hollow `J=0`, flushing `fh` (`2.04e-49`) to `0.0f` on GPU. | Normalize `H.w` by `ew = exp2_of(mw)` and compute `mj` strictly from the **hollow** coupler max (zeroing `H.v`/`H.diag` when `mj_hollow == 0` so `e = exp2_of(mh)` matches `load_model` identically). |
| **`RA-C5`** | **`MEDIUM`** | `ising/src/gpu_ising.cu:219-225, 1013, 1030` | `P6a`/`P6b` (`offset=+1e200, J_01=-1e200, h_2=+1e-130`, `E_min=-1e-130`): `CPU_SA=16/16` vs `CUDA_PT=9/16` and `CUDA_DSB(polish=1)=6/16` because unconditional `ldexp(..., -exp2_of(mx))` flushed `H.h[2]` to `0.0` in FP64. | Keep FP64 `CUDA_PT` and host `polish` in the `[-960, 960]` exponent window (`scale_exp`), reserving `[0.5, 1)` scaling for FP32 `run_sb<float>` only. |
| **`RA-C6`** | **`MEDIUM`** | `ising/src/gpu_ising.cu:433 vs 464/475`, `895 vs 928` | Static RAII lifetime bug: `Session S` is constructed before pageable host staging vectors (`tv, th, tw, td`; `tinv, tmap`) passed to `cudaMemcpyAsync(..., S.stream)`, so an early error exit frees host vectors before `~Session()` calls `cudaStreamSynchronize(S.stream)`. | Declare all host staging vectors before `Session S;`. |
| **`RA-C7`** | **`MEDIUM`** | `ising/tests/test_ising_cuda.c:96-105, 306-312` | `test_gauge` left host CPU `greedy_polish = 1` on across 64 reads of `N=16`. *(Verified live in `P7.2` that pure-GPU `greedy_polish=0` passes: `exact=-139.7888` vs `rand64_ctrl=-126.3181`.)* | Add `o.greedy_polish = 0` + random-spin control assertion to `test_gauge`. |
| **`RA-C8`** | **`NON-BLOCKING`** | `Makefile:61, 216-226` | `make HYQ_CUDA=1` (`all:`) does not build `libqising.so`, and `test-qising:` omits `USE_CUDA=$(USE_CUDA)`. | Forward `USE_CUDA=$(USE_CUDA)` in `test-qising` (and wire `qising` into `all` or align comment). |
| **`RA-C9`** | **`NON-BLOCKING`** | `ising/src/samplers_cpu.cpp:784`, `ising/src/linsolver.cpp:660-668` | `qising_sample_hubo` rejects CUDA backends even in `OPTIMIZE`; `linsolver.cpp:660-668` uses $O(d^2)$ linear scan on sorted `P.mci`. | Optional cleanup: gate `samplers_cpu.cpp:784` on `SAMPLE_DIST` / stub error, and use `std::lower_bound` in `linsolver.cpp:662`. |

## Verified Clean Controls (`sm_86` + Air)
- **Stream-0 & device isolation:** Zero legacy stream-`0` launches, `cudaMemcpy`, or `cudaMemset`; all 14 kernels, 5 `cudaMemcpyAsync`, 2 `cudaMemsetAsync`, cuSPARSE, and cuBLAS bind explicitly to owned non-blocking stream (or caller's `opts->cuda_stream`); `cudaGetDevice()` restored in `~Session()`.
- **`P7.1a`/`P7.1b`:** `nnz == 0` (`N=1`, odd `N=9` pure linear field `polish=0`, `J=0, h=0`) clean across `CUDA_BSB`, `CUDA_DSB`, `CUDA_PT` on CUDA 12 cuSPARSE.
- **`P7.2`:** Pure-GPU (`greedy_polish=0`) local & global gauge invariance passes (`exact=-139.7888`, `rand64_ctrl=-126.3181`, gap `13.47`).
- **`P7.3`:** Uniform `1e200` / `1e-200`, duplicate COO + diagonal self-terms, and QUBO `{0,1}` binary domain clean across all 3 CUDA backends.
- **`P7.4`:** Factored vs explicit linear solves at `BALANCED_BINARY B=53` (`1e120`) and rectangular `3x5` `GENERAL` (`EQUAL_WEIGHT B=10`) pass.
- **`P7.5`:** `K_16` 16-color graph, `Rt=1/5/7`, `beta_min==beta_max`, `num_sweeps=1`, `chains=37` non-divisor, presolve/polish bypass in `SAMPLE_DIST`, near-IID Boltzmann mixing (`TVD=0.0210` vs `0.0205` exact IID floor at `200k` draws).
- **`P7.6`:** Factored `vram_limit=4 KiB -> E_MEMORY -> recovery` (`rel=1.87e-16`) and caller non-blocking `cudaStream_t` (`stream_ok=1`).

## Re-Strike Gate
1. `polemos_r024c.c` (with `P7.5` `reads=500k`) passes **2/2** on Air (`USE_CUDA=0` stub + UBSan) and **17/17** on `laptop-01` (`USE_CUDA=1`, `sm_86`).
2. `test_ising_cuda`, `test_coexist_hyq_qising`, `compute-sanitizer memcheck`/`racecheck`, `exports-check`, `header-check`, and `check_boundaries.py` all pass.
