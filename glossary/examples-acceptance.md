# Examples & Acceptance Suite

Sources: [examples/CONTEXT.md](../examples/CONTEXT.md), [acceptance/CONTEXT.md](../acceptance/CONTEXT.md), [run_acceptance.py](../acceptance/run_acceptance.py).

## 1. Example Programs (`examples/`)

| File | Language | What It Demonstrates | Pass Criteria (in source) |
|---|---|---|---|
| [py_quickstart.py](../examples/py_quickstart.py) | Python (`hyq`) | Minimal end-to-end "Hello `hyq`" quickstart (VQE on `NoiselessSim`) | Runnable starter script |
| [c_hydraulic_vqls.c](../examples/c_hydraulic_vqls.c) | C99 (`core.h`, `alg.h`) | 8-junction (3Q), non-symmetric EPANET-style linearized water network with booster pump on pipe `2 -> 3`. Compares VQLS raw (`refine_passes=0`) and refined (`refine_passes=8`, `2000` shots/setting, `hyq_ref_statevector_new`) against equal-circuit untrained controls (`max_iters=0`) and Gaussian elimination. | `raw <= 0.05`, `refined <= 1e-6`, raw beats every untrained draw. |
| [c_molecule_vqe_skqd.c](../examples/c_molecule_vqe_skqd.c) | C99 (`core.h`, `alg.h`) | H2 / STO-3G (`R = 0.7414` A, Jordan-Wigner, 4Q). (1) VQE with `hyq_cmaes_new` (exact `<H>` and `2000`-shot QPU-equivalent arms) vs HF start and 7 random angles. (2) SKQD (`K=4`, `1000` shots/step) with `N=2` (`mask=0xF`) and `S_z=0` (`mask=0x5`) symmetries vs random symmetry-matched subspaces. Reference computed via cyclic Jacobi. | VQE exact & shot-trained within `1.6 mHa` and below all controls; SKQD within `1.0 mHa` and `<=` median of 21 random controls. |
| [py_fault_tolerant_vqe.py](../examples/py_fault_tolerant_vqe.py) | Python (`hyq`) | 4Q VQE (`SPSA`, `shots_per_group=1000`) against a flaky `PythonQpuBackend` (`forward_to` noisy Ourense `PTM_PAULI`, `CP_CLIP_AER`) dropping every 5th call with `TransientBackendError` (`max_retries=2`). Cuts off at `40%` shot budget (`HYQ_E_BUDGET`), resumes via `Record(Replay(log, fallback=qpu), log + ".part")` + `promote_log`, and verifies permanent failures surface as `HYQ_E_BACKEND`. | Resumed and replayed `values` bitwise equal to uninterrupted reference, `promote_log` True, total shots paid equal to reference, `qpu_equivalent` True. |
| [py_ourense_qkernel.py](../examples/py_ourense_qkernel.py) | Python (`hyq`) | Blank et al. (arXiv:1909.02611) 5Q swap-test classifier (`HYQ_KERNEL_SWAP_CLASSIFIER` + `HYQ_KERNEL_TASK_HELSTROM`) on `ibmq-ourense-2019-09-29` (2 train, 8 test). Compares exact statevector, `CP_STRICT` failure, noisy `PTM_PAULI` (`CP_CLIP_AER`), twirled ZNE `EXPONENTIAL` `(1, 3, 5)`, `8192` shots/entry, and classical 1-NN control. | `CP_STRICT` returns `HYQ_E_CALIBRATION`, exact accuracy `1.0`, shots arm `qpu_equivalent` True, analytic noisy False, ZNE contrast closer to `1` than raw. |
| [`examples/c_gpu_bench.c`](../examples/c_gpu_bench.c) *(r021b)* | C99 (`gpu.h`) | Standalone C99 GPU vs. CPU query & benchmark caller (`hyq_gpu_available`, `hyq_gpu_query`, `hyq_sim_noiseless_new`, `hyq_sim_gpu_noiseless_new`) | Prints clean skip (`exit 0`) on CPU-only builds; GPU timings on CUDA hosts |
| [`examples/py_gpu_quickstart.py`](../examples/py_gpu_quickstart.py) *(r021b)* | Python (`hyq`) | Minimal `hyq.gpu_available()` / `hyq.gpu_info()` / `GpuNoiselessSim` / `GpuNoisySim` starter | Prints clean skip (`exit 0`) on CPU-only builds; parity checks on CUDA hosts |
| [`examples/py_gpu_all_algorithms.py`](../examples/py_gpu_all_algorithms.py) *(r021b)* | Python (`hyq`) | Runs all 7 algorithms (`VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `QKernel`, `QAOA`) on `GpuNoiselessSim` | Prints clean skip (`exit 0`) on CPU-only builds; drop-in `Backend` parity on CUDA hosts |

## 2. Verified Jupyter Tutorials (`wiki/jupyter_tutorials/`)

| ID | Notebook | Focus |
|---|---|---|
| `4.1` | [01_vqe_h2o_8q_np_fabric.ipynb](../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb) | 8Q H2O CAS(4e,4o) VQE, `CalBundle` cache & `DIRECT_PTM` |
| `4.2` | [02_qaoa_8q_maxcut_sat.ipynb](../wiki/jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb) | 8Q Max-Cut & Exact-Cover QAOA (`XY_RING`, `RZZ->CZ`) |
| `4.3` | [03_hhl_8q_linear_system.ipynb](../wiki/jupyter_tutorials/03_hhl_8q_linear_system.ipynb) | 8Q (+15Q `TRAJECTORIES`) HHL linear system & Nyquist bound |
| `4.4` | [04_vqls_8q_linear_system.ipynb](../wiki/jupyter_tutorials/04_vqls_8q_linear_system.ipynb) | 8Q VQLS PDE & per-item routed `ReadoutFix` |
| `4.5` | [05_rtqkls_8q_linear_system.ipynb](../wiki/jupyter_tutorials/05_rtqkls_8q_linear_system.ipynb) | 8Q/9Q RT-QKLS TFIM resolvent & Trap #32/#9 |
| `4.6` | [06_qkd_skqd_vqe_h2o_8q.ipynb](../wiki/jupyter_tutorials/06_qkd_skqd_vqe_h2o_8q.ipynb) | 8Q H2O HF vs VQE vs SKQD vs QKD |
| `4.7` | [07_qml_pqk_kriging_voronoi_bo.ipynb](../wiki/jupyter_tutorials/07_qml_pqk_kriging_voronoi_bo.ipynb) | 6Q PQK Kriging + Voronoi-IVR Bayesian optimization |
| `4.8` | [08_qml_pqk_mnist_pca_svm.ipynb](../wiki/jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb) | 6Q PQK MNIST PCA-6 SVM (`C SMO == sklearn`) |
| `4.9` | [09_shadows_hadamard_ansatz_library.ipynb](../wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb) | Classical shadows, Hadamard/SWAP primitives, ansatz & extended kernel library (`r022a`+`r022b`) |
| `4.10` | [10_cpu_vs_gpu_fair_benchmark.ipynb](../wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb) | Fair CPU vs. CUDA GPU benchmark (`NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `TRAJECTORIES`) |
| `4.11` | [11_cloud_qpu_warmstart_and_resume.ipynb](../wiki/jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb) | Cloud QPU orchestration, `CostEstimator`, crash-mid-batch `JobManifest` resume & `WarmStartPipeline` (`r023a`) |
| `4.12` | [12_excited_states_varqite_shadow_adapt.ipynb](../wiki/jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb) | Excited states (`QSE`, `NO-QKD`, `VQD`, `SSVQE`), `QNG`, `VarQITE` & `ShadowAdapt` (`r023b`+`r023c`) |

## 3. Acceptance Suite (`acceptance/run_acceptance.py`)

Runs Gates `A1` (noiseless), `A2` (noisy across `ibmq-ourense-2019-09-29`, `synthetic-eagle-14q`, `synthetic-heron-14q`), and `A4` (honesty & JSON round-trip). Writes JSON results to `$HYQ_ACCEPT_OUT` (default `build/acceptance-<host>.json`). Supports filtering via `$HYQ_ACCEPT_ONLY`.

| Function | Gate | Scope |
|---|---|---|
| `a1_vqe` | `A1.1` | 4Q VQE (`SPSA`, `CMAES`, `COBYLA`, untrained control), `shots` `0` and `1000`, vs exact diag and `600`-draw random search. |
| `a1_vqls` | `A1.2` | 8x8 non-symmetric (3Q) VQLS (`raw`, `raw-purify`, `refined`, `refined-purify`, `untrained`, equal-circuit random draws) at `2000` shots/setting. |
| `a1_skqd` | `A1.3` | 8Q number-conserving SKQD (4 particles, 70-state sector, `krylov_dim=8`, `shots` `500` and `2000`) vs exact diag and 20 symmetry-matched random controls. |
| `a1_rtqkls` | `A1.4` | 3Q RT-QKLS (`K=6`, `dt=0.75`, `shots` `0` and `200000`) vs exact classical Krylov and 21 random `K`-dim subspaces. |
| `a1_hhl` | `A1.5` | 5Q HHL (`1` system + `3` clock + `1` ancilla) across 4 1Q systems x 3 `|b>` inputs with signed-QPE Nyquist `t0 = pi / ||A||_1`, plus 2Q non-commuting aliasing check. |
| `a1_qkernel` | `A1.6` | 2Q `FIDELITY` and `PROJECTED` kernels (`KRR`, `SVM`, `shots` `0` and `2000`, 24/16 split) vs RBF/linear/1-NN/majority controls, plus 5Q `SWAP_CLASSIFIER`/`HELSTROM`. |
| `a2_crosscheck` | `A2.1` | `PTM_PAULI` vs `DENSITY_MAT` cross-check (`twirl` `0`/`1`, all 3 configs + `heron-14q` native `RZZ`), `ReadoutFix` with non-identity compiled layout, `Record`/`Replay` bitwise resume. |
| `a2_ourense` | `A2.2` | `ibmq-ourense-2019-09-29` 5Q `SWAP_CLASSIFIER`: `CP_STRICT` -> `HYQ_E_CALIBRATION`, `CLIP_AER`, `ZNE EXPONENTIAL (1,3,5)`, XY over-rotation `0.10 rad`, equal-shot `LINEAR` variance-inflation check across 24 seeds. |
| `a2_devices` | `A2.3` | `synthetic-eagle-14q` (`ECR`) and `synthetic-heron-14q` (`CZ`, `RZZ`): `CP_STRICT`, noisy 10Q VQE (`COBYLA` vs untrained + `ZNE EXPONENTIAL`), and 6Q `PTM_PAULI` vs `DENSITY_MAT` spot check. |
| `a2_fold` | `A2.4` | `PTM_PAULI` fold scaling on `heron-14q` (`10Q`/`12Q` fused `t5/t1 <= 1.55` vs `10Q` unfused `t5/t1 >= 2.5`) across `HOT = 15` interleaved evaluations per fold `(1, 3, 5)`. |
| `arm` (per arm) | `A4` | Checks `Report.to_json()`/`from_json()` round-trip, `qpu_equivalent` honesty, `shots == 0 => EXACT`, `circuits > 0`, positive `problem_size`/`quantum_size`, and finite `values`/`error`. |
