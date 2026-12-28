# hyq — Umbrella architecture and context rules

The flow in one line: brief a single-library round, build or break it under sanitizers and independent referees, synthesize into trunk.

## Umbrella structure

| Subsystem | ICM Form | Entry Contract |
|---|---|---|
| Engineering & Polemos audits | Record Library of 4-stage Pipelines | [agent_notebook/CONTEXT.md](agent_notebook/CONTEXT.md) |
| Codebase edit & ABI graph | System Map | [map/AGENTS.md](map/AGENTS.md) |
| Daily QPU calibrations | Record Library | [hardware_configs/CONTEXT.md](hardware_configs/CONTEXT.md) |
| Multi-hardware runs | Record Library | [runs/CONTEXT.md](runs/CONTEXT.md) |
| Public C99 contracts | Frozen Shelf (`HYQ_ABI = 3`) & Sibling Shelf (`QISING_ABI = 1`) | [include/hyq/CONTEXT.md](include/hyq/CONTEXT.md) · [include/qising/CONTEXT.md](include/qising/CONTEXT.md) |
| Linkable C/C++/Python targets | Contract-scoped DAG (+ zero-coupling `qising` sibling) | [core](core/CONTEXT.md) · [compile](compile/CONTEXT.md) · [sim](sim/CONTEXT.md) · [opt](opt/CONTEXT.md) · [alg](alg/CONTEXT.md) · [cal](cal/CONTEXT.md) · [py](py/CONTEXT.md) · [ising](ising/CONTEXT.md) |
| Onboarding & manual ladder | Cozy front door & 9-step Sequence | [INSTALL.md](INSTALL.md) · [manual/CONTEXT.md](manual/CONTEXT.md) · [manual/TOC.md](manual/TOC.md) (`00`–`08` `stub` until `r028c`/`r028d`) |
| Undergrad docs & verified notebooks | Pedagogical Wiki & Tutorials | [wiki](wiki/CONTEXT.md) (incl. [wiki/12](wiki/12-ising-qubo-hubo-and-dwave-annealing.md), [wiki/13](wiki/13-gradients-and-quantum-aware-optimizers.md), [wiki/14](wiki/14-dissipative-quantum-eigensolver.md), [wiki/15](wiki/15-circuit-cutting-and-entanglement-forging.md) & [jupyter_tutorials](wiki/jupyter_tutorials/CONTEXT.md) `4.1`–`4.17`) |
| Symbol & concept definitions | ICM Glossary | [glossary](glossary/CONTEXT.md) (incl. [glossary/ising.md](glossary/ising.md), [glossary/dissipative-quantum-eigensolver.md](glossary/dissipative-quantum-eigensolver.md), [glossary/circuit-cutting-and-forging.md](glossary/circuit-cutting-and-forging.md)) |
| End-to-end & caller suites | Gated test shelves | [acceptance](acceptance/CONTEXT.md) · [examples](examples/CONTEXT.md) |

## Five-layer loading discipline (< 8,000 tokens per task)

1. **L0 (`AGENTS.md`)** + **L1 (local `CONTEXT.md`)**: orient in <= 2 hops.
2. **L2 (stage or library `CONTEXT.md`)**: read exact `## Inputs` and obey `Do NOT load`.
3. **L3 (`_shared/*.md` + `include/hyq/*.h`)**: load only the 1–2 slices named by L2, never `_shared/blueprint.md` during tactical coding.
4. **L4 (target folder's `src/`, `tests/`, or `output/`)**: touch only the assigned library or stage.

## Intentional ICM invariant note

- **Invariant #3 override on C/C++ library folders:** `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/`, and sibling `ising/` (`QISING_ABI = 1`, zero `hyq` coupling; Phase 14 `r024a`–`r024e` closed; Phase 15 `r025a`–`r025d` closed; Phase 16 `r026a`–`r026c` closed; Phase 17 `r027a`–`r027d` closed) are a link-dependency DAG of CMake/Make targets rather than a sequential pipeline, so they keep stable library names while execution order is numbered inside `agent_notebook/rounds/rNNN-*/01_..04_`.
