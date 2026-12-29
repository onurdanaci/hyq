---
title: "Manual 04: Error Mitigation, Circuit Inspection & Replay"
description: "Compose ReadoutFix, DD, Pauli twirling, ZNE, CircuitTap, and Record/Replay deterministically."
type: context-contract
status: verified
level: 2
owner: "r028c (W4)"
---

# 04_error_mitigation_and_inspection (`status: verified`)

One job: teach readers how to fight real superconducting chip noise and inspect compiled runs using `ReadoutFix`, `DD(XY4)`, Pauli twirling, `ZNE`, `CircuitTap`, and `Record`/`Replay`.

## Inputs

- [Master TOC](../TOC.md)
- [compiler-wrappers.md](../../glossary/compiler-wrappers.md)
- [abi-types.md](../../glossary/abi-types.md)
- [wiki/05 — Error Mitigation](../../wiki/05-error-mitigation-zne-dd-twirl-ro.md)
- [wiki/07 — Honesty & Reproducibility](../../wiki/07-honesty-and-reproducibility.md)
- [traps.md](../../_shared/traps.md) (`Trap #14`, `#15`, `#20`, `#38`, `#41`, `#42`)
- [examples/py_ourense_qkernel.py](../../examples/py_ourense_qkernel.py)
- [ibmq-ourense-2019-09-29/hardware.json](../../hardware_configs/ibmq-ourense-2019-09-29/hardware.json)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: verified`, cozy high-school-level guide, ~16 min read)
- [lesson.ipynb](lesson.ipynb) (live-executed CPU notebook, `HYQ_USE_GPU=0`, `< 10 s`, `0` errors, `0` stderr)

## Check

Verified in `r028c (W4)`:

- Relative links pass `python3 -I _tools/links.py`.
- Boundaries and zero banned domain nouns pass `python3 -B _tools/check_boundaries.py`.
- Notebook executes cleanly on CPU (`HYQ_USE_GPU=0`) with `ExitStack` handle closure (`closed is True`), `"qising" not in sys.modules`, honesty flag receipts, and visually inspected `dpi=140` matplotlib PNGs.
