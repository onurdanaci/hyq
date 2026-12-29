---
title: "r028a: Phase 18A Stdlib hyq_doctor.py, Offline hyq_portal.py & UX Security Suite"
description: "Stdlib-only _tools/hyq_doctor.py (-I isolated probes, LIB_ABI=3), offline _tools/hyq_portal.py (H1-H17 allowlists, lazy .js index, Host-guarded serve), _tools/tests/test_onboarding_ux.py (G1-G8), and additive Makefile targets"
status: done
phase: "18"
target_dir: "_tools"
strike_agent: "claude-opus-hitman"
polemos_agent: "carbon"
---

# r028a-ux-portal-doctor — Stdlib `_tools/hyq_doctor.py`, Offline `_tools/hyq_portal.py` & UX Security Suite

One job: run the 4-stage Polemos cycle (`01_brief` -> `02_strike` -> `03_polemos` -> `04_aufhebung`) on `_tools` (plus minimal bottom-appended `.PHONY` targets in root `Makefile`; frozen `HYQ_ABI = 3` and `QISING_ABI = 1` untouched; zero `.github/` files).

| Stage | Owner | Gate Artifact |
|---|---|---|
| [01_brief](01_brief/CONTEXT.md) | Orchestrator (Neon) + Carbon | [01_brief/output/check.md](01_brief/output/check.md) |
| [02_strike](02_strike/CONTEXT.md) | `claude-opus-hitman` | [02_strike/output/check.md](02_strike/output/check.md) |
| [03_polemos](03_polemos/CONTEXT.md) | `carbon` (cross-vendor reciprocal!) | [03_polemos/output/check.md](03_polemos/output/check.md) |
| [04_aufhebung](04_aufhebung/CONTEXT.md) | Orchestrator (Neon) + Carbon | [04_aufhebung/output/check.md](04_aufhebung/output/check.md) |
