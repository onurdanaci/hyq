# acceptance — end-to-end generality and noisy/noiseless benchmark gates

One job: verify all six algorithms across the full linked stack (`alg` + `opt` + `compile` + `sim` + `py`) on noiseless and daily-IBM-calibrated noisy targets, without modifying `core.h`.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/alg.h`
- Reference (every run): `../_shared/honesty-rules.md`
- Reference (every run): `../hardware_configs/CONTEXT.md`

Do NOT load: internal library private headers.

## Process
1. Execute noiseless generality suite (`VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `PQC Kernels` + equal-budget controls).
2. Execute noisy benchmark matrix using validated snapshots in `hardware_configs/` via `python3 _tools/dispatch.py`.

## Outputs
- Stamped benchmark records -> `../runs/`

## Check
All Table 10.1 pass criteria hold and every stamped record in `../runs/` has `check.md` starting with `pass`.
