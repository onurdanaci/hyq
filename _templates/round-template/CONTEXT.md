---
title: "{round-id}: {short-title}"
description: "{five-to-ten word objective}"
status: briefed
phase: "{0..5}"
target_dir: "{library-folder}"
strike_agent: "{claude-opus-hitman | helium | carbon}"
polemos_agent: "{carbon | claude-opus-hitman}"
---

# {round-id} — {short-title}

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `{library-folder}`.

| Stage | Owner | Gate Artifact |
|---|---|---|
| `01_brief/` | Orchestrator (Neon) + Carbon | `01_brief/output/check.md` |
| `02_strike/` | `{strike_agent}` | `02_strike/output/check.md` |
| `03_polemos/` | `{polemos_agent}` (cross-vendor!) | `03_polemos/output/check.md` |
| `04_aufhebung/` | Orchestrator (Neon) + Carbon | `04_aufhebung/output/check.md` |
