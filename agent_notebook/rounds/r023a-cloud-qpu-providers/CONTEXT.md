---
title: "r023a: Phase 13A Cloud QPU Provider Layer & Calibration Fetcher Upgrades"
description: "Stdlib-only py/hyq/providers/ (manifest, translate, base, 4 lazy SDK adapters) and fetch_ibm_cal.py connected-subgraph & Target JSON upgrades"
status: done
phase: "13"
target_dir: "py"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r023a-cloud-qpu-providers — Cloud QPU Provider Layer & Calibration Fetcher

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `py/hyq/providers/` and `_tools/fetch_ibm_cal.py`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
