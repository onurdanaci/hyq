# glossary — hyq Symbol & API Reference (`HYQ_ABI = 3`)

One job: provide concise, source-verified reference cards covering every frozen C99 ABI symbol, compiler/wrapper helper, simulator, optimizer, algorithm, public Python binding, example program, and acceptance gate.

## Inputs
- C99 ABI headers: [core.h](../include/hyq/core.h), [device.h](../include/hyq/device.h), [compile.h](../include/hyq/compile.h), [sim.h](../include/hyq/sim.h), [gpu.h](../include/hyq/gpu.h), [opt.h](../include/hyq/opt.h), [alg.h](../include/hyq/alg.h), [cal.h](../include/hyq/cal.h), [qaoa.h](../include/hyq/qaoa.h)
- Python bindings: [_abi.py](../py/hyq/_abi.py), [algorithms.py](../py/hyq/algorithms.py), [backends.py](../py/hyq/backends.py), [cal.py](../py/hyq/cal.py), [gpu.py](../py/hyq/gpu.py), [hardware.py](../py/hyq/hardware.py), [report.py](../py/hyq/report.py)
- Examples & acceptance: [examples/CONTEXT.md](../examples/CONTEXT.md), [acceptance/CONTEXT.md](../acceptance/CONTEXT.md), [run_acceptance.py](../acceptance/run_acceptance.py)

Do NOT load: all 8 glossary cards simultaneously unless auditing the entire ABI; load only the card needed for your current task to stay well under the `< 8,000`-token ICM context budget.

## Routing Table

| Card | Scope | Primary Sources | Companion Wiki / Tutorials |
|---|---|---|---|
| [abi-types.md](abi-types.md) | Status codes, gates, flags, request/reply, vtables, `hyq_hardware`, `hyq_native`, `hyq_compile_fn` | [core.h](../include/hyq/core.h), [device.h](../include/hyq/device.h) | [wiki/01](../wiki/01-architecture-and-abi.md), [wiki/07](../wiki/07-honesty-and-reproducibility.md) |
| [compiler-wrappers.md](compiler-wrappers.md) | `hyq_compiler`, mandatory 6-step pass order, ZNE/Record/Replay/ReadoutFix/RefStatevector wrappers, `hyq_run` | [compile.h](../include/hyq/compile.h), [core.h](../include/hyq/core.h) | [wiki/02](../wiki/02-compilation-and-routing.md), [wiki/05](../wiki/05-error-mitigation-zne-dd-twirl-ro.md) |
| [simulators.md](simulators.md) | All 7 `HYQ_SIM_*` backends, additive CUDA GPU backend ([gpu.h](../include/hyq/gpu.h)), noise ordering, 2Q models, CP policy, over-rotation knobs, `hyq_sim_options` | [sim.h](../include/hyq/sim.h), [gpu.h](../include/hyq/gpu.h) | [wiki/03](../wiki/03-noise-physics-and-cp.md), [wiki/04](../wiki/04-simulators-sv-ptm-superop-traj.md), [wiki/08](../wiki/08-gpu-acceleration-and-benchmarks.md) |
| [optimizers.md](optimizers.md) | `hyq_opt` ask/tell vtable, `SPSA`, `CMA-ES`, `COBYLA`, `hyq_gauss_newton_step` | [opt.h](../include/hyq/opt.h) | [wiki/06](../wiki/06-optimizers-and-algorithms.md) |
| [algorithms.md](algorithms.md) | `VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `QKernel`, `QAOA` (`qaoa.h`) options, `hyq_csr`, `hyq_report.values` layouts, controls | [alg.h](../include/hyq/alg.h), [qaoa.h](../include/hyq/qaoa.h) | [wiki/06](../wiki/06-optimizers-and-algorithms.md), [4.1](../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb)–[4.8](../wiki/jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb) |
| [cal.md](cal.md) | `cal` parser, 4 auto-detected formats, 2-file cache, pre-fused noisy-gate tables, `CalBundle` / `CalHardware` | [cal.h](../include/hyq/cal.h), [cal.py](../py/hyq/cal.py) | [wiki/03](../wiki/03-noise-physics-and-cp.md), [4.1](../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb) |
| [python-api.md](python-api.md) | Public `py/hyq` classes (`QAOA`, `qaoa_eval_cost`, `GpuInfo`, `GpuNoiselessSim`, `GpuNoisySim`), functions, `Handle` ownership, `_abi.py` LP64 struct assertions, `Hardware` loader | [py/hyq/](../py/hyq/) | [wiki/01](../wiki/01-architecture-and-abi.md), [wiki/07](../wiki/07-honesty-and-reproducibility.md), [wiki/08](../wiki/08-gpu-acceleration-and-benchmarks.md) |
| [examples-acceptance.md](examples-acceptance.md) | All `examples/` callers and the `acceptance/run_acceptance.py` benchmark/gate suite (`A1`, `A2`, `A4`) | [examples/](../examples/), [acceptance/run_acceptance.py](../acceptance/run_acceptance.py) | [wiki/07](../wiki/07-honesty-and-reproducibility.md), [4.1](../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb)–[4.8](../wiki/jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb) |

## Check
Every relative link resolves to an existing file, every symbol matches its declared header/source verbatim, and each card stays concise for targeted `< 8,000`-token loading.
