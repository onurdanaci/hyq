# r014 · `01_brief` — `HYQ_SIM_TRAJECTORIES` Specification

Owner: Orchestrator (Neon) + Carbon (High)

## Inputs
- Reference: `../../../../include/hyq/core.h`
- Reference: `../../../../include/hyq/device.h`
- Reference: `../../../../include/hyq/sim.h`
- Reference: `../../../../_shared/noise-math.md`
- Reference: `../../../../_shared/honesty-rules.md`

Do NOT load: `_shared/blueprint.md`, other libraries (`compile/`, `opt/`, `alg/`, `py/`).

## Outputs
- `output/brief.md`
- `output/check.md`

## Check
Carbon pre-vetted cancellation-free identity-first 1Q Kraus, right-whitened `DIRECT_PTM` Choi Kraus, Honesty Rule #1 contracts, bitwise OpenMP reductions, and 18Q gate; `output/check.md` starts with `pass`.
