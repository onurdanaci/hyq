---
title: "r024d: Phase 14D C++ Minor-Embedder, ctypes py/qising/ & D-Wave Cloud Adapters"
description: "Deterministic CMR minor-embedder + topology cache, stdlib ctypes py/qising/, DWavePhysical/LeapHybrid lazy adapters, and MockDWaveTransport"
status: done
phase: "14"
target_dir: "py"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r024d-ising-embed-py-dwave — CMR Embedder, `py/qising/` & D-Wave Providers

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `ising` & `py/qising/`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
