# r024d-ising-embed-py-dwave — `03_polemos` Adversarial Audit #1

- **Auditor:** Carbon (High) (`81a893bd`, cold cross-vendor `research` review) + dynamic verification by Orchestrator (Neon)
- **Target commits:** code `f397a2e` (+ harness fixes `07e6eb1`), strike report & 3-host run records `84a72de`
- **Verdict:** **`fail`** — **3 BLOCKER (`RA-1`–`RA-3`)**, **2 MEDIUM (`RA-4`–`RA-5`)**, **1 NON-BLOCKING (`RA-6`)**
- **Reproducers:**
  - `polemos_r024d.c` (`/Users/odanaci/.gemini/antigravity/brain/22fb4b84-a5a3-42a8-a1ca-fe0a3137d83c/scratch/polemos_r024d.c`)
  - `polemos_r024d.py` (`/Users/odanaci/.gemini/antigravity/brain/22fb4b84-a5a3-42a8-a1ca-fe0a3137d83c/scratch/polemos_r024d.py`)

## Dynamic Test Matrix (`84a72de` via `git archive`)

| Host / Config | `polemos_r024d.c` | `polemos_r024d.py` | Sanitizers / Hygiene |
|---|---|---|---|
| Air (Apple Clang `15.0.0`, `+UBSan`, Python `3.12.0` `jaxqml` `numpy`/`scipy`) | **10 passed, 9 failed** (`RC=1`) | **2 passed, 18 failed** (`RC=1`) | 0 UBSan errors; `43/43 qising_*` exports; `check_boundaries.py pass`; `links.py 1534/2925/0`; `0` `hyq` files touched |
| `laptop-01` (GCC `11.4.0`, OpenMP, `ASan+UBSan+LSan`, Python `3.10.14` `scqt_again` `LD_PRELOAD` ASan+UBSan) | **10 passed, 9 failed** (`RC=1`) | **2 passed, 18 failed** (`RC=1`) | 0 ASan/UBSan/LSan errors |

Every single static finding (`RA-1`–`RA-5`) reproduced identically across both hosts (`27/27` failing assertions).

## Findings Ledger

| ID | Severity | Location (`path:line`) | Live Reproducer & Discrepancy | Required Fix |
|---|---|---|---|---|
| **`RA-1`** | **`BLOCKER`** | `py/qising/solvers.py:21-28, 54-56, 141-177, 195-208` | `P1a` (`short_indptr_solve`, `short_indices_solve`, **`short_data_bls:returned_ok`**, `short_data_linsolver`): unchecked `Csr` lengths over-read C heap buffers (`Trap #38`). `P1b`: `LinearSolver.solve` accepts a different sparsity pattern with equal `(m, n, nnz)` (`returned ([1.5, 3.0], status=0)` on singular `A2`). `P1c`: `5x5` dense tuple-of-tuples misparsed as CSR 5-tuple (`TypeError`). | Validate `len(indptr) == n_rows + 1`, `indptr[0] == 0`, monotone `indptr`, and `indptr[n_rows] == len(indices) == len(data)` before every C call; snapshot analyzed `(indptr, indices)` and verify equality in `solve()`; gate 5-tuple CSR branch on `isinstance(A[0], int) and not isinstance(A[0], bool)`. |
| **`RA-2`** | **`BLOCKER`** | `ising/src/minorminer_embed.cpp:413-428, 449-465, 482-488` | `C2a` (`|J|=1e200`, `auto_scale=1`): `sq += v*v` overflows (`rc=-3`, `"chain strength overflowed"`). `C2b` (`|J|=1e-200, h=0, auto_scale=0` in `[-0.5, 0.5]`): underflows to `0.0` and injects bogus `c=1.0` floor (`rc=-1`). `C3a` (`h=1e-308, auto_scale=1`): `s = +Inf` silently skips autoscale (`last_h_max=1e-308`). `C3b` / `P6` (`J=49` into `[-1.8, 0.9]`): 1-ULP overshoot `0.90000000000000013 > 0.9` rejected by strict `tol=0.0` transport! `C4` (`1e308` 50/50 tie-break star): `KSum` sticky overflow (`rc=-3`). | Pre-normalize `(h, J)` by `ldexp(., -sh)` when `auto_scale == 1`; compute UTC norm via scaled 2-norm `vmax * sqrt(sum (v/vmax)^2)`; clamp nonzero scaled entries to `[rg[0], rg[1]]` after multiplying by `s`; use `ESum` for tie-break local field `fv`. |
| **`RA-3`** | **`BLOCKER`** | `py/qising/core.py:134-141, 178-188, 360-368, 414-421, 537-538, 566-567, 588`, `py/qising/solvers.py:34-53, 63, 166` | `P2a`/`P2b`: `BQM.energy`/`HUBO.energy` wrap `255/256/257` modulo 256 via `c_int8` and coerce `bool`/`float`/`str` (`Trap #47`). `P2c`/`P2d`: `PhysicalQpuAdapter` strips type checks with `int(...)` on edge endpoints & callback spins `[1.9, -1.9]`. `P3a`/`P3b`/`P3c`: `np.int64` `2**32` wraps mod $2^{32}$ to `0`; `float` & `bool` `ndarray`s silently truncate/coerce. | Reject `bool`/`np.bool_` on all numeric arrays; require `dtype.kind in ("i", "u")` with `[lo, hi]` bounds check before casting to `int32`/`int64`; validate `sample`/callback spins strictly; remove `int(...)` pre-coercion in `PhysicalQpuAdapter`; check float before `if v != 0.0` in `as_csr`. |
| **`RA-4`** | **`MEDIUM`** | `py/qising/core.py:163-207, 319-336` | `P4a`/`P4c`: `BQM` discards 2-D `ndarray`/`scipy.sparse` shape (`5x5` zeros -> `num_variables=0`, isolated vars dropped). `P4b`: accepts non-square `2x3` dense `J`. `P4d`: crashes on single-pass generators (`TypeError`). Also `3x3` tuple-of-tuples misparsed as COO. | Validate squareness & row lengths and return `matrix_n` from `_coo_of`; restrict dense sequence-of-rows to `list`; materialize non-`ndarray` iterables once before `_seq_len`/`_seq_max`. |
| **`RA-5`** | **`MEDIUM`** | `ising/src/minorminer_embed.cpp:45-56`, `ising/src/samplers_cpu.cpp:747-768`, `ising/src/lns.cpp:85-95`, `py/qising/providers/dwave_physical.py:42-50`, `py/qising/core.py:258-282` | `C1i`/`C1j`: `find_or_cache` accepts `reserved=99` and `j_range=[0, 1]`. `C5a`: `use_presolve=1` `nr==0` returns `rc=0` with unregistered `EXT_PHYSICAL_QPU`. `C5b`: `lns(max_lns_iters=0)` accepts `backend=999`. `P5a`: `DWavePhysicalProvider` accepts negative `nodelist` IDs. `P5b`: mid-callback `set_physical_qpu(None)` swallows `QisingCallbackError`. `P5c`: `KeyboardInterrupt` wrapped as `QisingCallbackError`. | Share hardware-graph validation helper; validate backend/callback/options before `nr==0` & `max_lns_iters==0` short-circuits; reject `q < 0` in `DWavePhysicalProvider`; block `set_physical_qpu` while `_borrowers > 0`; re-raise non-`Exception` `BaseException`s directly. |
| **`RA-6`** | **`NON-BLOCKING`** | `ising/src/minorminer_embed.cpp:344-354, 409` | `embedding_lookup` re-sorts hardware edges $O(|E|\log|E|)$ before checking cache (and twice per `ext_sample`). | Precompute deduplicated active edges & `hw_hash` in `set_physical_qpu_callback`. |

## Verified Clean Areas
- All 7 LP64 `ctypes.Structure` mirrors in `py/qising/_abi.py` match `include/qising/{core.h,solvers.h}` byte-for-byte with zero implicit padding; `ctypes.CDLL` releases the GIL; zero `import hyq`; zero top-level third-party imports; lazy D-Wave provider imports.
- `C1a`–`C1h`: `N=0`, `N=1`, `num_active=0 -> E_EMBED`, `N=8` isolated, disconnected `K3+K3`, `K2` on edgeless `-> E_EMBED`, self-loop/OOB edge rejection.
- `C6a`/`C6b`: cached `qising_embedding_t*` & chain pointers survive 32 insertions; 4 concurrent pthreads deterministic & cache-exact.
- `P3d`/`P3e`: Fortran/`float32`/`int32`-indptr/`int64`-indices/sliced/read-only parity bitwise exact; `BQM` survives GC of backing numpy buffers.

## Re-Strike Gate
1. `polemos_r024d.c`: **19/19 PASS** on Air (`+UBSan`) and `laptop-01` (`ASan+UBSan+LSan`).
2. `polemos_r024d.py`: **20/20 PASS** on Air (`jaxqml`) and `laptop-01` (`scqt_again`, ASan+UBSan preloaded).
3. `test_ising_core`, `test_ising_solvers`, `test_ising_embed`, `test_qising.py`, `exports-check`, `header-check`, `check_boundaries.py`, and `links.py` all pass.
