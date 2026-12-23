---
title: "r001: Phase 0 ICM Walk Test, C99 Core, and ABI Freeze"
description: "Bootstrap ICM workspace + libhyq_core; cross-vendor cold Walk Test & red-team audit by Claude Opus"
status: done
phase: "0"
target_dir: "core"
strike_agent: "antigravity-carbon"
polemos_agent: "claude-opus-hitman"
---

# r001-phase0-polemos-freeze — Phase 0 core & ABI freeze

| Stage | Assigned Agent | Verdict File |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | Antigravity (Carbon + Helium) | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | Claude Opus ("The Hitman") — `pass` at `6ade1a6` (4-machine 33/33) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon + Owner Freeze (`HYQ_ABI = 3`) | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
