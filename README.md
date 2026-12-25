# hyq

`hyq` is a standalone C/C++ hybrid quantum algorithm engine built around a frozen C99 ABI (`HYQ_ABI = 3`) with 7 hybrid algorithms (`VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `QKernel`, `QAOA`), 5 simulator backends (`SV`, `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, `TRAJECTORIES`), and a pure-C99 calibration and noisy-gate superoperator cache (`cal/`). It ships with thin stdlib-only Python `ctypes` bindings (`py/hyq`) and 8 executed, verified Jupyter tutorials (`4.1`–`4.8`).

## Architecture & Module Firewalls

```mermaid
flowchart LR
    CORE["core (core.h)"]
    DEV["device.h (device contract)"]
    OPT["opt (opt.h: SPSA, GN, CMA-ES, COBYLA)"]
    COMPILE["compile (compile.h: routing, twirl, DD)"]
    SIM["sim (sim.h: SV, PTM_PAULI, SUPEROP_2N, DM, TRAJ)"]
    CAL["cal (cal.h: 4-format parser, DIRECT_PTM cache)"]
    ALG["alg (alg.h + qaoa.h: 7 algorithms)"]
    PY["py/hyq (stdlib ctypes bindings)"]

    OPT --> CORE
    COMPILE --> CORE
    COMPILE --> DEV
    SIM --> CORE
    SIM --> DEV
    CAL --> CORE
    CAL --> DEV
    CAL --> SIM
    ALG --> CORE
    ALG --> OPT
    PY --> CORE
    PY --> OPT
    PY --> COMPILE
    PY --> SIM
    PY --> CAL
    PY --> ALG
```

`alg/` only depends on `core.h` and `opt.h` (never on `compile/`, `sim/`, `cal/`, or `py/`), so the same algorithm state machine runs unchanged on noiseless simulators, noisy PTM/superoperator/trajectory backends, and remote QPUs.

## Build & Test Quickstart

```sh
make all && make test
make test-py
make test-cal
make test-qaoa
```

## Hello `hyq` (Python)

```python
import hyq
c = hyq.Circuit(2, 2).ry(0, hyq.param(0)).cx(0, 1).ry(1, hyq.param(1))
H = hyq.Observable([("IZ", -0.5), ("ZI", -0.5), ("ZZ", 0.3)])
r = hyq.run(hyq.VQE(c, H, hyq.SPSA([0.1, 0.1], max_evals=60, seed=1)), hyq.NoiselessSim())
print(f"E = {r.values[0]:.6f}, flags = {r.flag_names}, cost = {r.cost}")
```

## GPU Acceleration (Optional CUDA FP64, `r021a`)

`hyq` ships an additive CUDA FP64 backend ([include/hyq/gpu.h](include/hyq/gpu.h), [py/hyq/gpu.py](py/hyq/gpu.py)) that leaves the frozen `HYQ_ABI = 3` headers untouched:

- **macOS / CPU-only Linux (`HYQ_CUDA=0`):** builds cleanly against a stub (`hyq.gpu_available() == False`) with zero CUDA dependencies.
- **Linux CUDA (`nvcc` auto-probed, e.g. `laptop-01` `RTX 3050 Ti sm_86`, 4 GiB VRAM):** runs `NATIVE_SV` (`<= 26Q`), `PTM_PAULI` / `SUPEROP_2N` (`<= 13Q`), and `TRAJECTORIES` (`<= 24Q`) on GPU with a `128 MiB` VRAM safety reserve (`HYQ_E_MEMORY`).

```python
import hyq
sim = hyq.GpuNoiselessSim(hyq._abi.HYQ_SIM_NATIVE_SV) if hyq.gpu_available() else hyq.NoiselessSim()
print(hyq.gpu_info())  # reports device/VRAM on CUDA hosts, available=False on CPU-only builds
```

**Live `RTX 3050 Ti` headline numbers** (idle hot medians, [bench2-idle](runs/20261225T000200Z-laptop-01-bench2-idle-laptop01/summary.md)): `NATIVE_SV 22Q` **`51.76×`** vs. 1T CPU (`26Q` in **`2.291 s`**), `PTM_PAULI 12Q` noisy **`2.61×`** vs. 16T CPU (`13Q` clean **`2.84×`**), `SUPEROP_2N 12Q` noisy **`2.75×`** vs. 16T CPU (`11Q` **`364.9×`** vs. `DENSITY_MAT`, `fold 5 / fold 1 = 1.016`), `TRAJECTORIES 18Q` 1024-shot **`2.31×`** vs. 16T CPU (128-shot in **`0.0331 s` = `5.88×`**).

## Learn & Explore

- **Concept Wiki:** [wiki/CONTEXT.md](wiki/CONTEXT.md) (GPU roofline & benchmarks: [wiki/08](wiki/08-gpu-acceleration-and-benchmarks.md))
- **Glossary:** [glossary/CONTEXT.md](glossary/CONTEXT.md)
- **Runnable Examples:** [examples/README.md](examples/README.md) (start with [examples/py_quickstart.py](examples/py_quickstart.py); GPU quickstart in [examples/py_gpu_quickstart.py](examples/py_gpu_quickstart.py))
- **Jupyter Tutorials (`4.1`–`4.8`):** [wiki/jupyter_tutorials/CONTEXT.md](wiki/jupyter_tutorials/CONTEXT.md)
