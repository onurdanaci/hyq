---
title: "Manual 01: Qubits, Gates & Your Very First Quantum Circuit"
description: "Build intuition for superposition, phase, and Bell entanglement with hyq.Circuit and hyq.draw."
status: verified
level: 0
owner: "r028c (W1)"
---

# 01_qubits_gates_and_first_circuit (`status: verified`)

One job: Teach superposition, phase, and entanglement using `hyq.Circuit`, `hyq.draw`, and a 2-qubit Bell pair.

## Inputs

- [Master TOC](../TOC.md)
- [abi-types.md](../../glossary/abi-types.md)
- [python-api.md](../../glossary/python-api.md)
- [wiki/01 — Architecture & ABI](../../wiki/01-architecture-and-abi.md)
- [wiki/09 — Shadows, Primitives & Ansatz](../../wiki/09-shadows-hadamard-ansatz-library.md)
- [Tutorial 4.9](../../wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb)
- [traps.md](../../_shared/traps.md) (`Trap #8`, `Trap #48`)
- [honesty-rules.md](../../_shared/honesty-rules.md)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: verified` cozy Level 0 walkthrough, depth-2 nav bars, Trap `#48` checkpoint, Jump Box)
- [lesson.ipynb](lesson.ipynb) (live-executed on Air CPU, `HYQ_USE_GPU=0`, `0` errors, `0` stderr, 2-panel `dpi=140` PNG)

## Verification Summary

- Live CPU execution (`HYQ_USE_GPU=0`): `1.484 s` wall time (`0.162 s` inside notebook), `0` errors, `0` stderr.
- Handles & firewall: `4` handles opened and closed (`all closed: True`), `"qising" not in sys.modules`.
- Honesty flags verified: `shots=0` `eval_averages` -> `['EXACT', 'NOISELESS']` (`qpu_equivalent=False`); `shots=1024` `eval_counts` -> `['NOISELESS']` (`qpu_equivalent=True`); `shots=1024` `eval_averages` -> `['NOISELESS', 'SYNTHETIC_SHOTS']` (`qpu_equivalent=False`).
- Plot check: `/tmp/r028_figs_01/manual01_cos_and_bell.png` visually inspected (`dpi=140`, zero clipped text or overlapping labels).

## Check

Verify links with `python3 -I _tools/links.py`, boundaries with `python3 -B _tools/check_boundaries.py`, and zero banned domain words across `lesson.md` and `lesson.ipynb`.
