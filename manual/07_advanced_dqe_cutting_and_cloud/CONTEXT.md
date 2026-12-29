---
title: "Manual 07: DQE, Circuit Cutting, Shadows & Cloud QPUs"
description: "Explore parameter-free bath cooling, CutPlan/ForgedVQE/MuxBackend, shadow_collect, and JobManifest resume."
status: verified
level: 3
owner: "r028d (W7)"
---

# 07_advanced_dqe_cutting_and_cloud (`status: verified`)

One job: guide readers through parameter-free bath cooling (`DQELocal`, `DQELindblad`), horizontal cutting and forging (`CutPlan`, `MuxBackend`, `forge_eval_energy`), reusable Pauli shadows (`shadow_collect`, `ShadowData`), and crash-safe cloud resumes (`CloudQpuAdapter`, `MockCloudTransport`, `JobManifest`).

## Inputs

- [Master TOC](../TOC.md)
- [dissipative-quantum-eigensolver.md](../../glossary/dissipative-quantum-eigensolver.md)
- [circuit-cutting-and-forging.md](../../glossary/circuit-cutting-and-forging.md)
- [wiki/10 — Cloud QPU Blueprint](../../wiki/10-cloud-qpu-orchestration-blueprint.md)
- [wiki/14 — DQE](../../wiki/14-dissipative-quantum-eigensolver.md)
- [wiki/15 — Circuit Cutting & Forging](../../wiki/15-circuit-cutting-and-entanglement-forging.md)

Do NOT load: other `manual/0X_*/` folders or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: verified`, cozy Level 3 research bridge lesson)
- [lesson.ipynb](lesson.ipynb) (live-executed CPU notebook, `HYQ_USE_GPU=0`, `0.31 s`, `0` errors, `0` stderr, inline PNG)

## Check

Run `python3 -I _tools/links.py` and `python3 -B _tools/check_boundaries.py`. Confirm `lesson.ipynb` holds `0` error cells, `0` stderr streams, `19/19` handles closed, and `"qising" not in sys.modules`.
