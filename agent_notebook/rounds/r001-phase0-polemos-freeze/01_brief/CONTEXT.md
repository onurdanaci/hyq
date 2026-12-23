# 01_brief - Phase 0 headers, core library, and ICM bootstrap specification

One job: define the Phase 0 contracts and numeric acceptance gates for `include/hyq/*.h` and `core/`.

## Inputs
- Reference (every run): `../../../../_shared/polemos-protocol.md`
- Reference (every run): `../../../../_shared/abi-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

## Process
1. Specify the 6 C99 public headers (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) and `libhyq_core` (`hyq_run`, `record`, `replay`, `zne`, `readout_fix`, `ref_statevector`).
2. Require strict C99/C++17 header compilation, ASan/UBSan clean pass, C-vs-Python `ctypes` bitwise equality, `links.py` zero broken links, and `check_boundaries.py` clean pass.

## Outputs
- `brief.md` -> `output/`
- `check.md` -> `output/`

## Check
All referenced paths resolve via `python3 -I _tools/links.py`; `output/check.md` line 1 is `pass`.
