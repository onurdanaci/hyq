# 01_brief - spec py/hyq stdlib ctypes layer & QPU record/replay adapter

One job: write `< 8,000`-token Carbon-vetted `output/brief.md` and `output/check.md` for `r010-py-bindings-qpu`.

## Inputs
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/device.h`
- Reference (every run): `../../../../include/hyq/compile.h`
- Reference (every run): `../../../../include/hyq/sim.h`
- Reference (every run): `../../../../include/hyq/alg.h`

Do NOT load: C/C++ `src/` files, `_shared/blueprint.md`, or other rounds.

## Outputs
- `brief.md` -> `output/`
- `check.md` -> `output/`

## Check
Carbon vets all 30 LP64 `sizeof` assertions, JSON whitelist, callback lifetime safety, and resume contract; `output/check.md` starts with `pass`.
