# `r021b-gpu-examples-tutorials-docs` — `02_strike` Report (Wave 1 + Wave 2)

## 1. Wave 1 Summary (Closed & Pushed `0f1e81e`, Carbon `PASS`)
- `_shared/fleet/laptop-01.md` — Tailscale RTX 3050 Ti Laptop (`sm_86`, `4 GiB`, CUDA `12.4.99`, `scqt_again`) fleet card.
- `wiki/08-gpu-acceleration-and-benchmarks.md`, `wiki/assets/{generate_gpu_figure.py, gpu_roofline_sm86.png}`, `wiki/CONTEXT.md`.

## 2. Wave 2 Deliverables (After `r021a` `done` `00e3803`)
- **Examples (`examples/`):**
  - `examples/c_gpu_bench.c` — strict C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`), Trap #39 `a[k].param = -1` hygiene, graceful CPU-only skip (`exit 0`), GPU vs CPU `NATIVE_SV` (`12, 16, 18Q`) and `PTM_PAULI` (`4Q`) parity (`|GPU - CPU| < 1e-12`).
  - `examples/py_gpu_quickstart.py` — stdlib-only quickstart (`gpu_available`, `gpu_info`, `GpuNoiselessSim`, `GpuNoisySim`, `cc[0] == cg[0] and cc[1] == cg[1]`, `HyqError(-6)` note).
  - `examples/py_gpu_all_algorithms.py` — stdlib-only smoke runner across all 7 algorithms (`VQLS`, `VQE`, `SKQD`, `RTQKLS`, `HHL`, `QKernel`, `QAOA`) on `GpuNoiselessSim`.
  - Updated `examples/{Makefile, README.md, CONTEXT.md}` (`ASAN_OPTS` auto-sets `detect_leaks=0:protect_shadow_gap=0` only when `ldd` sees `libcudart`, keeping CPU-only ASan intact).
- **Tutorial Helper (`wiki/jupyter_tutorials/_tutorial_utils.py:53-148`):**
  - Added `_resolve_use_gpu`, `use_gpu`, `describe_compute_target`, `make_noiseless_sim`, `make_noisy_sim` (`HYQ_USE_GPU` = `0|auto|1`; default `"0"` CPU; `"1"` without GPU raises `RuntimeError`; invalid raises `ValueError`; CPU-only `HYQ_SIM_DENSITY_MAT` falls back cleanly to `NoisySim`).
- **All 8 Tutorials (`wiki/jupyter_tutorials/01..08_*.ipynb`):**
  - Wired `tu.make_noiseless_sim` / `tu.make_noisy_sim` / `tu.describe_compute_target()` + `HYQ_USE_GPU` markdown notes across all 8 notebooks (`0` raw `hyq.NoiselessSim(` / `hyq.NoisySim(` remaining).
  - Fixed 3 real bugs caught by cross-hardware testing:
    1. `07` & `08` imported `hyq` before `_tutorial_utils` (broke standalone runs without `PYTHONPATH=../../py`); swapped so `_tutorial_utils` loads first.
    2. `07` & `08` asserted `== 0.0` against `SUPEROP_2N`, failing by 1 ULP (`1.11e-16`) on RTX 3050 Ti; relaxed to `< 1e-14`.
    3. `04_vqls_8q_linear_system.ipynb` cells `11` & `13` leaked GPU backend/compiler handles across loop iterations; added `try/finally .close()` cleanup.
- **Docs (`wiki/08`, `wiki/CONTEXT.md`, `glossary/`, `README.md`):**
  - Populated canonical idle `bench2-idle` `RTX 3050 Ti` `sm_86` scaling table (`n = 6..26`, all 9 `G5` gates + honest caveats: 1T CPU `NATIVE_SV` baseline, `SV ~9Q` / `TRAJ ~16Q` / `PTM+SO` from `6Q` crossovers, `~8%` `26Q` margin, `6Q` PTM `9 ms` init spike, Trap `#50`).
  - Updated `glossary/{CONTEXT,simulators,python-api,examples-acceptance}.md` and root `README.md` with clickable links to `examples/{c_gpu_bench.c, py_gpu_quickstart.py, py_gpu_all_algorithms.py}`, `include/hyq/gpu.h`, `py/hyq/gpu.py`, and `wiki/08`.

## 3. Dual-Host Verification Matrix

### `examples/`
| Host | `make -C examples clean all test` | `make -C examples test-asan` | Key Numbers |
|---|---|---|---|
| **Air** (`HYQ_CUDA=0` stub) | **PASS** (exit `0`) | n/a (Trap #23) | All 3 GPU examples print clean skip message, exit `0`; 4 existing examples PASS |
| **`laptop-01`** (`RTX 3050 Ti sm_86` CUDA) | **PASS** (exit `0`) | **PASS** (exit `0`) | `c_gpu_bench`: `|GPU-CPU| = 0.00e+00` all 4 rows (`18Q NATIVE_SV 33.99 ms -> 2.29 ms`, `4Q PTM 9.53 ms -> 0.26 ms`); `py_gpu_quickstart`: `NATIVE_SV |d|=0.00e+00`, `counts_match=True`, `PTM_PAULI/SUPEROP_2N |d|=1.11e-16`; `py_gpu_all_algorithms`: 7/7 PASS |

### All 8 Tutorials (`01`..`08`)
| Notebook | Air CPU (`HYQ_USE_GPU=0`) | Air PNGs | `laptop-01` GPU (`HYQ_USE_GPU=1`) | GPU Highlight |
|---|---:|---:|---:|---|
| `01_vqe_h2o_8q_np_fabric.ipynb` | `55 s` (`0` err, `0` NaN) | `5` | `116.5 s` (`0` err, `0` NaN) | `|diff|=0.000e+00 Ha`, PL `-73.504352 Ha` |
| `02_qaoa_8q_maxcut_sat.ipynb` | `7 s` (`0` err, `0` NaN) | `6` | `7.6 s` (`0` err, `0` NaN) | DD `M_8 0.8652`, Trap #48/#49 PASS |
| `03_hhl_8q_linear_system.ipynb` | `86 s` (`0` err, `0` NaN) | `7` | `82.4 s` (`0` err, `0` NaN) | 15Q HHL `F=0.95633`, 15Q TRAJ `0.103 s` |
| `04_vqls_8q_linear_system.ipynb` | `41 s` (`0` err, `0` NaN) | `5` | `894.1 s` (`0` err, `0` NaN, `5` PNGs) | Winner `DD` `fid=0.98732` (8-arm `8Q` tomography launch-bound on GPU; CPU preferred below crossover) |
| `05_rtqkls_8q_linear_system.ipynb` | `65 s` (`0` err, `0` NaN) | `4` | `76.3 s` (`0` err, `0` NaN) | `cond(S_exact)=1.63e+06`, Trap #32 clean |
| `06_qkd_skqd_vqe_h2o_8q.ipynb` | `85 s` (`0` err, `0` NaN) | `4` | `91.2 s` (`0` err, `0` NaN) | SKQD `TRAJ -74.995430 Ha` (`0.000 mHa`) |
| `07_qml_pqk_kriging_voronoi_bo.ipynb` | `37 s` (`0` err, `0` NaN) | `7` | `34.5 s` (`0` err, `0` NaN, `7` PNGs) | No `PYTHONPATH`; parity `< 1e-14`; RBF `RMSE@20=0.0480` |
| `08_qml_pqk_mnist_pca_svm.ipynb` | `36 s` (`0` err, `0` NaN) | `6` | `26.1 s` (`0` err, `0` NaN, `6` PNGs) | No `PYTHONPATH`; `bias RMSE=0.0007`; `1.38×` faster on GPU |

*Air total embedded PNGs: **`44`** (`errs=0`, `nan_hits=0`).*
*Honest note:* `04_vqls_8q_linear_system.ipynb` executes thousands of small `8Q` tomography circuits per arm across 8 arms, which sits below the GPU launch-overhead crossover (`894 s` on RTX 3050 Ti vs `41 s` on Air CPU). Handle cleanup (`try/finally .close()`) eliminated VRAM buildup.
