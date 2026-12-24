---
title: "r010: Phase 4A Python Bindings, Hardware JSON Loader & Fault-Tolerant QPU Adapter"
description: "Build stdlib-only py/hyq ctypes package against unified libhyq.{dylib,so} with 6-alg parity and record/replay resume"
status: in-polemos
phase: "4"
target_dir: "py"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r010-py-bindings-qpu — Thin Python Control Layer & QPU Adapter

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `py/`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Claude Opus Hitman | `02_strike/output/check.md` |
| [03_polemos](03_polemos/CONTEXT.md) | Carbon (cross-vendor!) | `03_polemos/output/check.md` |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
