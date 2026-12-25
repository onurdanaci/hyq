---
title: "r021a: Phase 11A CUDA GPU Simulator Backend & Python Wrapper"
description: "Additive include/hyq/gpu.h, host-shared POD kernel iface, 4 FP64 CUDA engines on laptop-01 RTX 3050 Ti (sm_86), clean macOS CPU stub, and py/hyq/gpu.py"
status: done
phase: "11"
target_dir: "sim"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r021a-sim-gpu-cuda-py — CUDA GPU Backend & Python Wrapper

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) to build additive `include/hyq/gpu.h`, all 4 FP64 CUDA simulator engines (`NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `TRAJECTORIES`) for `laptop-01` (`RTX 3050 Ti`, `sm_86`, `4 GiB`), clean CPU-only stub for macOS (`Air`, `laptop-02`), and `py/hyq/gpu.py` — **zero edits** to frozen `HYQ_ABI = 3` headers or `py/hyq/_abi.py`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon (`84518e48`) | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (High) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
