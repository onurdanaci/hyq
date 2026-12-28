---
title: "r027c: Phase 17C Four 8Q Multi-Cut & Forging Workflows + RTX 3050 Ti GPU Parity"
description: "8Q VQE (Tutorial 4.1 blocked-JW), 8Q VQLS, 8Q RT-QK/QKD, 8Q multi-cluster QAOA Max-Cut (K=3,4), Ourense ReadoutFix, and laptop-01 CUDA parity"
status: done
phase: "17"
target_dir: "examples"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r027c-cut-workflows-gpu — 4 × 8Q Multi-Cut Workflows & GPU Parity

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `examples` (depends on `r027b` `02_strike` passing).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
