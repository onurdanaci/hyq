# py — thin Python control layer, QPU/D-Wave adapters, and reporting

One job: parse configs and `hardware_configs/` JSON tables into C structs, adapt cloud Python-only QPUs to `hyq_backend`, and plot `hyq_report` outputs with zero numerical loops in Python.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/device.h`
- Reference (every run): `../_shared/abi-rules.md`
- Reference (every run): `../_shared/honesty-rules.md`

Do NOT load: C/C++ implementation sources inside `core/src/`, `sim/src/`, `compile/src/`, `opt/src/`, or `alg/src/`.

## Process
1. Bind public C99 headers via `ctypes` (or `nanobind`); reject unknown config keys immediately; never log or serialize API credentials.
2. Implement fault-tolerant QPU `hyq_backend` adapter paired with `hyq_record_new` / `hyq_replay_new`.

## Outputs
- Thin Python package inside `py/`

## Check
C loop vs Python loop is bitwise equal across all 6 algorithms, and a simulated timeout/crash QPU run resumed via `replay` matches an uninterrupted run bitwise.
