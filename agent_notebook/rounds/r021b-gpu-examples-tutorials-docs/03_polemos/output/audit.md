# `r021b-gpu-examples-tutorials-docs` — `03_polemos` Audit (Wave 2)

- **Auditor:** Carbon (High) (`2afcebac`) — cold read-only audit + `RE-AUDIT #1`
- **Final Verdict:** **`PASS`** (`0` `BLOCKER`, `0` `MEDIUM`, `0` `NON-BLOCKING` remaining)

## 1. Initial Audit (`FAIL`) & Resolution (`RE-AUDIT #1` **`PASS`**)

| ID | Severity | Location | Finding | Resolution & Verification |
|---|---|---|---|---|
| `BLOCKER-01` | `BLOCKER` | `wiki/08-gpu-acceleration-and-benchmarks.md:191-195` | Python snippet accessed `info.compute_major` / `info.compute_minor` instead of `GpuInfo.compute_capability` (`py/hyq/gpu.py:65`). | Unpacks `maj, min_ = info.compute_capability` (`(sm_{maj}{min_})`); smoke-tested against `hyq.gpu.GpuInfo` (`exit 0`). **RESOLVED** |
| `MEDIUM-01` | `MEDIUM` | `wiki/jupyter_tutorials/04_vqls_8q_linear_system.ipynb` Cell `11` | Eager `configs = [...]` instantiated all 3 `make_noisy_sim` handles up front, holding 3 concurrent GPU contexts and risking leaks on exception. | Switched to zero-arg `lambda:` factories consumed via `with make_be() as be:` inside the loop; re-executed on Air CPU (`rc=0`, `errs=0`, `pngs=5`). **RESOLVED** |
| `NB-01` | `NON-BLOCKING` | `glossary/examples-acceptance.md:14-16` | Listed `hyq_sim_gpu_noisy_new` on `c_gpu_bench.c` and said "automatic CPU fallback" instead of clean skip (`exit 0`). | Aligned symbol list and wording with `examples/README.md`. **RESOLVED** |
| `NB-02` | `NON-BLOCKING` | `wiki/08-gpu-acceleration-and-benchmarks.md:181` | Caveat `#3` omitted `r021a`'s 3/4 `G5` fragility note (`2.617 s` / `1.45×` on 4th supplementary run). | Added exact disclosure sentence in Caveat `#3`. **RESOLVED** |
| `NB-03` | `NON-BLOCKING` | `wiki/CONTEXT.md:5, 14`; `glossary/python-api.md:19` | Said "two additive libraries" and omitted GPU examples from runnable examples line. | Updated to "three additive libraries" (`cal`, `qaoa`, `gpu`) with `[gpu.h]` / `[gpu.py]` links and added `[py_gpu_quickstart.py]` / `[py_gpu_all_algorithms.py]`. **RESOLVED** |
| `NB-04` | `NON-BLOCKING` | `07` Cells `5, 16`; `08` Cell `18` | Markdown parity prose still said `== 0.0` / `0.0 pairwise exact diff` after relaxing code assertions to `< 1e-14`. | Aligned prose to `< 1e-14` (`0.0` CPU, `<= 1.11e-16` CUDA). **RESOLVED** |

## 2. Clean Gates
- `examples/`: strict C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`), Trap `#39` `a[k].param = -1`, `Makefile` `ASAN_OPTS` preserves CPU-only Linux `detect_leaks=1`, graceful CPU-only skip (`exit 0`), `py_gpu_quickstart.py` checks `cc[0] == cg[0] and cc[1] == cg[1]`.
- `_tutorial_utils.py:53-148`: `HYQ_USE_GPU` (`0|auto|1`, `RuntimeError` / `ValueError`), `HYQ_SIM_DENSITY_MAT` CPU fallback, exact `GpuNoiselessSim`/`GpuNoisySim` signatures.
- All 8 `.ipynb` files: valid JSON, `0` raw `NoiselessSim`/`NoisySim`, `44` embedded PNGs, `0` errors, `0` unexecuted cells.
- Frozen `include/hyq/*.h`, `py/hyq/_abi.py`, `sim/`, `py/`, `core/`, `compile/`, `opt/`, `alg/`, `cal/`: **0 edits**.
