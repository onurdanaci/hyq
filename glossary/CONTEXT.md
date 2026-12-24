# glossary — hyq Symbol & API Reference (`HYQ_ABI = 3`)

One job: provide concise, source-verified reference cards covering every frozen C99 ABI symbol, compiler/wrapper helper, simulator, optimizer, algorithm, public Python binding, example program, and acceptance gate.

## Inputs
- C99 ABI headers: [core.h](../include/hyq/core.h), [device.h](../include/hyq/device.h), [compile.h](../include/hyq/compile.h), [sim.h](../include/hyq/sim.h), [opt.h](../include/hyq/opt.h), [alg.h](../include/hyq/alg.h), [cal.h](../include/hyq/cal.h), [qaoa.h](../include/hyq/qaoa.h)
- Python bindings: [_abi.py](../py/hyq/_abi.py), [algorithms.py](../py/hyq/algorithms.py), [backends.py](../py/hyq/backends.py), [cal.py](../py/hyq/cal.py), [hardware.py](../py/hyq/hardware.py), [report.py](../py/hyq/report.py)
- Examples & acceptance: [examples/CONTEXT.md](../examples/CONTEXT.md), [acceptance/CONTEXT.md](../acceptance/CONTEXT.md), [run_acceptance.py](../acceptance/run_acceptance.py)

Do NOT load: all 8 glossary cards simultaneously unless auditing the entire ABI; load only the card needed for your current task to stay well under the `< 8,000`-token ICM context budget.

## Routing Table

| Card | Scope | Primary Sources |
|---|---|---|
| [abi-types.md](abi-types.md) | Status codes, gates, flags, request/reply, vtables, `hyq_hardware`, `hyq_native`, `hyq_compile_fn` | [core.h](../include/hyq/core.h), [device.h](../include/hyq/device.h) |
| [compiler-wrappers.md](compiler-wrappers.md) | `hyq_compiler`, mandatory 6-step pass order, ZNE/Record/Replay/ReadoutFix/RefStatevector wrappers, `hyq_run` | [compile.h](../include/hyq/compile.h), [core.h](../include/hyq/core.h) |
| [simulators.md](simulators.md) | All 7 `HYQ_SIM_*` backends, noise ordering, 2Q models, CP policy, over-rotation knobs, `hyq_sim_options` | [sim.h](../include/hyq/sim.h) |
| [optimizers.md](optimizers.md) | `hyq_opt` ask/tell vtable, `SPSA`, `CMA-ES`, `COBYLA`, `hyq_gauss_newton_step` | [opt.h](../include/hyq/opt.h) |
| [algorithms.md](algorithms.md) | `VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `QKernel`, `QAOA` (`qaoa.h`) options, `hyq_csr`, `hyq_report.values` layouts, controls | [alg.h](../include/hyq/alg.h), [qaoa.h](../include/hyq/qaoa.h) |
| [cal.md](cal.md) | `cal` parser, 4 auto-detected formats, 2-file cache, pre-fused noisy-gate tables, `CalBundle` / `CalHardware` | [cal.h](../include/hyq/cal.h), [cal.py](../py/hyq/cal.py) |
| [python-api.md](python-api.md) | Public `py/hyq` classes (`QAOA`, `qaoa_eval_cost`), functions, `Handle` ownership, `_abi.py` LP64 struct assertions, `Hardware` loader | [py/hyq/](../py/hyq/) |
| [examples-acceptance.md](examples-acceptance.md) | All 4 `examples/` callers and the `acceptance/run_acceptance.py` benchmark/gate suite (`A1`, `A2`, `A4`) | [examples/](../examples/), [acceptance/run_acceptance.py](../acceptance/run_acceptance.py) |

## Check
Every relative link resolves to an existing file, every symbol matches its declared header/source verbatim, and each card stays concise for targeted `< 8,000`-token loading.
