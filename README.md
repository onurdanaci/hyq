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

## Learn & Explore

- **Concept Wiki:** [wiki/CONTEXT.md](wiki/CONTEXT.md)
- **Glossary:** [glossary/CONTEXT.md](glossary/CONTEXT.md)
- **Runnable Examples:** [examples/README.md](examples/README.md) (start with [examples/py_quickstart.py](examples/py_quickstart.py))
- **Jupyter Tutorials (`4.1`–`4.8`):** [wiki/jupyter_tutorials/CONTEXT.md](wiki/jupyter_tutorials/CONTEXT.md)
