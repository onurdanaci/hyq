# r013 · `01_brief` — `HYQ_SIM_SUPEROP_2N` Specification

Owner: Orchestrator (Neon) + Carbon (High)

## Inputs
- Reference: `../../../../include/hyq/core.h`
- Reference: `../../../../include/hyq/device.h`
- Reference: `../../../../include/hyq/sim.h`
- Reference: `../../../../_shared/noise-math.md`
- Reference: `../../../../seed/superop_engine.cpp`

Do NOT load: `_shared/blueprint.md`, other libraries (`compile/`, `opt/`, `alg/`, `py/`).

## Outputs
- `output/brief.md`
- `output/check.md`

## Check
Carbon vetted Hermiticity, `MAX_SUPEROP_Q = 13`, OpenMP scratch cap, sparse-real 2-rail kernel, `HYQ_COUNTS` contracts, and performance kill gates; `output/check.md` starts with `pass`.
